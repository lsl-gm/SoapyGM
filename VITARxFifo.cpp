/*
 * VITA receive FIFO implementation.
 *
 * @copyright Copyright (c) 2026 Landguard Systems Limited
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 * 
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 * 
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "VITARxFifo.h"

#include <bit>
#include "Logger.h"
#include "VITATypes.h"

VITARxFifo::VITARxFifo(
    uint32_t streamId,
    uint32_t numSamples,
    uint32_t numChannels) :
    mSid(streamId),
    mChannels(numChannels),
    mBuf(std::make_unique<TimestampedSample[]>(numSamples * numChannels)),
    mBufLen(numSamples),
    mHead(0),
    mTail(0),
    mFifoWasFull(false),
    mNextPktNum(mNoPacket)
{
}

VITARxFifo::~VITARxFifo()
{
}

int32_t VITARxFifo::get(
    SampleI16* const* const bufs,
    uint32_t const numBufs,
    uint32_t const numSamples,
    TimestampNs& timestampNanoseconds,
    std::chrono::microseconds const timeoutMicroseconds)
{
    if (numBufs != mChannels)
    {
        Logger::logf(LOG_LEVEL_ERROR, "Channel count mismatch, expected %u got %u", mChannels, numBufs);
        return VErrUnsupported;
    }
    timestampNanoseconds = 0;

    // Check for available samples, waiting if requested
    uint32_t used = 0;
    {
        std::unique_lock<decltype(mHeadMutex)> headLock(mHeadMutex);
        mHeadCV.wait_for(
            headLock,
            timeoutMicroseconds,
            [&]()
        {
            used = ((mHead + mBufLen) - mTail) % mBufLen;
            return used > 0;
        });
    }

    if (used == 0)
    {
        // FIFO is empty so return immediately
        return 0;
    }

    // We have some number of samples available.
    auto tail = mTail;
    
    // Peek at the first sample
    const auto& peek = mBuf[tail];
    // Set timestamp from first sample
    timestampNanoseconds = peek.timestampNanoseconds;
    // Snapshot type as we need it to work out the return code but the sample can be clobbered once
    // we advance the tail pointer.
    const auto peekType = peek.type;

    if (peekType == TimestampedSample::TYPE_SEQUENCE_ERROR ||
        peekType == TimestampedSample::TYPE_FIFO_DROPPED)
    {
        // It's an error. Consume it (for all channels) and we'll report it further down.
        tail = (tail + numBufs) % mBufLen;
    }

    uint32_t inputCount = 0; // Count of samples read from FIFO
    uint32_t outputCount = 0; // Count of samples written to each buffer
    if (peekType == TimestampedSample::TYPE_SAMPLE)
    {
        // Copy and deinterleave min(used, numBufs * numSamples) into the output buffers, stopping
        // if we reach an error.

        const auto inputLimit = std::min(used, numBufs * numSamples);
        for (; inputCount < inputLimit; outputCount++)
        {
            bool errorDetected = false;

            for (uint32_t channel = 0; channel < mChannels; channel++, inputCount++)
            {
                const auto& input = mBuf[tail];
                auto& output = bufs[channel][outputCount];

                if (input.type == TimestampedSample::TYPE_SEQUENCE_ERROR ||
                    input.type == TimestampedSample::TYPE_FIFO_DROPPED)
                {
                    // It's an error. Stop copying and do not consume it (as we'll report it on the
                    // next read)
                    errorDetected = true;
                    break;
                }

                // Copy and convert sample
                output = {};
                if constexpr (std::endian::native == std::endian::big)
                {
                    output.i = input.sample.i;
                    output.q = input.sample.q;
                }
                else
                {
                    output.i = std::byteswap(input.sample.i);
                    output.q = std::byteswap(input.sample.q);
                }

                tail = (tail + 1) % mBufLen;
            }

            if (errorDetected)
            {
                break;
            }
        }
    }

    // Advance tail pointer.
    {
        std::unique_lock<decltype(mTailMutex)> tailLock(mTailMutex);
        mTail = tail;
    }

    // Work out what to return
    switch (peekType)
    {
    case TimestampedSample::TYPE_SAMPLE:
        // We converted some number of samples. Return samples read per buffer.
        return outputCount;
    case TimestampedSample::TYPE_SEQUENCE_ERROR:
        // Glitch in VITA49 stream. Probably means the network dropped packets, but could also
        // indicate reordering.
        return VErrOverflow;
    case TimestampedSample::TYPE_FIFO_DROPPED:
        // Application is too slow.
        return VErrOverflow;
    default:
        // The first sample was something unexpected.
        return VErrStream;
    }
}


void VITARxFifo::rxPacket(
    const SampleI16* const buf,
    uint32_t const pktNum,
    uint32_t const numSamples,
    uint32_t timestampSeconds,
    uint64_t timestampPicoseconds)
{
    /**
     * Converts a seconds and fractional picoseconds timestamps to nanoseconds.
     *
     * @param seconds count of seconds since epoch
     * @param picoseconds count of picoseconds within the current second
     * @returns nanoseconds since epoch
     */
    constexpr auto fnToNanoseconds = [](
        const uint32_t seconds,
        const uint64_t picoseconds)
        -> uint64_t
    {
        return seconds * (uint64_t)1e9 +
            picoseconds / (uint32_t)1e3;
    };

    // Check for dropped packets
    uint8_t lostPkts = 0;
    if (mNextPktNum != mNoPacket && pktNum != mNextPktNum)
    {
        lostPkts = (pktNum - mNextPktNum) & 0xF;
        Logger::log(LogLevel::LOG_LEVEL_STREAM_STATUS, STREAM_STATUS_SEQUENCE);
        Logger::logf(LogLevel::LOG_LEVEL_TRACE, "Sequence error detected, %u packet(s) lost", lostPkts);
    }
    mNextPktNum = (pktNum + 1) & 0xF;

    // Check if we have enough space
    uint32_t outputRequired = numSamples;
    if (mFifoWasFull || (lostPkts != 0))
    {
        // We need to write a marker saying some samples were dropped
        outputRequired += mChannels;
    }

    uint32_t outputCapacity = 0;
    {
        std::unique_lock<decltype(mTailMutex)> tailLock(mTailMutex);
        // Work out how much is consumed, and from that how much is available.
        auto outputConsumed = ((mHead + mBufLen) - mTail) % mBufLen;
        outputCapacity = (mBufLen - 1) - outputConsumed;
    }

    if (outputCapacity <= outputRequired)
    {
        // FIFO can't fit this packet (or doing so would completely fill the FIFO) so return
        // immediately. 
        mFifoWasFull = true;
        Logger::log(LogLevel::LOG_LEVEL_STREAM_STATUS, STREAM_STATUS_OVERFLOW);
        return;
    }

    // We have space for our entire packet without completely filling the FIFO (otherwise we would
    // get mHead == mTail and be unable to tell if that means it's empty or full).
    auto head = mHead;

    if (mFifoWasFull || (lostPkts != 0))
    {
        // But first, store an error marker
        for (uint32_t channel = 0; channel < mChannels; channel++)
        {
            auto& output = mBuf[mHead];

            output = {};
            output.type = mFifoWasFull
                ? TimestampedSample::TYPE_FIFO_DROPPED
                : TimestampedSample::TYPE_SEQUENCE_ERROR;
            output.timestampNanoseconds = fnToNanoseconds(
                timestampSeconds,
                timestampPicoseconds);

            head = (head + 1) % mBufLen;
        }
        mFifoWasFull = false;
    }

    // Copy numSamples into the FIFO.
    uint32_t inputCount; // Count of samples read from the input buffer
    for (inputCount = 0; inputCount < numSamples; inputCount++)
    {
        const auto& input = buf[inputCount];
        auto& output = mBuf[head];

        // Copy and timestamp sample
        output = {};
        output.type = TimestampedSample::TYPE_SAMPLE;
        output.timestampNanoseconds = fnToNanoseconds(
            timestampSeconds,
            timestampPicoseconds);
        output.sample = input;

        timestampPicoseconds += mPicosecondsPerSample;
        if (timestampPicoseconds >= (uint64_t)1e12)
        {
            timestampSeconds++;
            timestampPicoseconds = 0;
        }

        head = (head + 1) % mBufLen;
    }

    // Advance head pointer
    {
        std::unique_lock<decltype(mHeadMutex)> headLock(mHeadMutex);
        mHead = head;
        mHeadCV.notify_all();
    }
}

void VITARxFifo::setRxOptions(double sampleRate)
{
    mPicosecondsPerSample = 1e12 / sampleRate;
}
