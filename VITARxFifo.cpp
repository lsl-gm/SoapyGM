/**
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

#include "Logger.h"
#include "VITA49.h"
#include "VITATypes.h"
#include <bit>

VITARxFifo::VITARxFifo(
    SampleType libSampleType,
    uint32_t numSamples,
    uint8_t channelMask) :
    mLibSampleType(libSampleType),
    mChannelMask(channelMask),
    mChannels(std::popcount(mChannelMask)),
    mBufLen(numSamples),
    mBuf(std::make_unique<decltype(mBuf)::element_type[]>(mBufLen * mChannels))
{
}

int32_t VITARxFifo::get(
    void* const* const bufs,
    uint32_t const numSamples,
    TimestampNs& timestampNanoseconds,
    std::chrono::microseconds const timeoutMicroseconds)
{
    switch (mLibSampleType)
    {
    case SampleType::CS16:
        return getImpl(
            reinterpret_cast<SampleI16* const*>(bufs),
            numSamples,
            timestampNanoseconds,
            timeoutMicroseconds);
    case SampleType::CF32:
        return getImpl(
            reinterpret_cast<SampleF32* const*>(bufs),
            numSamples,
            timestampNanoseconds,
            timeoutMicroseconds);
    default:
        return VErrUnsupported;
    }
}

template<typename TLibSample>
int32_t VITARxFifo::getImpl(
    TLibSample* const* const bufs,
    uint32_t const numSamples,
    TimestampNs& timestampNanoseconds,
    std::chrono::microseconds const timeoutMicroseconds)
{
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

    if (peekType == Element::Type::SEQUENCE_ERROR ||
        peekType == Element::Type::FIFO_DROPPED)
    {
        // It's an error. Consume it (for all channels) and we'll report it further down.
        tail = (tail + mChannels) % mBufLen;
    }

    uint32_t inputCount = 0; // Count of samples read from FIFO
    uint32_t outputCount = 0; // Count of samples written to each buffer
    if (peekType == Element::Type::SAMPLE)
    {
        // Copy, convert, and deinterleave min(used, mChannels * numSamples) into the output buffers,
        // stopping if we reach an error marker.

        const auto inputLimit = std::min(used, mChannels * numSamples);
        for (; inputCount < inputLimit; outputCount++)
        {
            bool errorDetected = false;

            for (uint32_t channel = 0; channel < mChannels; channel++, inputCount++)
            {
                const auto& input = mBuf[tail];
                auto& output = bufs[channel][outputCount];

                if (input.type == Element::Type::SEQUENCE_ERROR ||
                    input.type == Element::Type::FIFO_DROPPED)
                {
                    // It's an error. Stop copying and do not consume it (as we'll report it on the
                    // next read)
                    errorDetected = true;
                    break;
                }

                // Copy and convert sample
                SampleI16 tempSample = input.sample;
                if constexpr (std::endian::native != std::endian::big)
                {
                    // Convert from VITA49 to native order
                    tempSample.i = std::byteswap(tempSample.i);
                    tempSample.q = std::byteswap(tempSample.q);
                }

                output = {};
                if constexpr (std::is_floating_point_v<decltype(output.i)>)
                {
                    // Scale value to 0.0-1.0
                    output.i = static_cast<decltype(output.i)>(tempSample.i) / std::numeric_limits<int16_t>::max();
                    output.q = static_cast<decltype(output.q)>(tempSample.q) / std::numeric_limits<int16_t>::max();
                }
                else
                {
                    output.i = static_cast<decltype(output.i)>(tempSample.i);
                    output.q = static_cast<decltype(output.q)>(tempSample.q);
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
    case Element::Type::SAMPLE:
        // We converted some number of samples. Return samples read per buffer.
        return outputCount;
    case Element::Type::SEQUENCE_ERROR:
        // Glitch in VITA49 stream. Probably means the network dropped packets, but could also
        // indicate reordering.
        return VErrOverflow;
    case Element::Type::FIFO_DROPPED:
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
        return seconds * static_cast<uint64_t>(1e9) +
            picoseconds / static_cast<uint32_t>(1e3);
    };

    // Check for dropped packets
    uint8_t lostPkts = 0;
    if (mNextPktNum != kNoPacket && pktNum != mNextPktNum)
    {
        lostPkts = (pktNum - mNextPktNum) & V49_DATA_HEADER_PACKET_COUNT_MAX;
        Logger::log(LogLevel::LOG_LEVEL_STREAM_STATUS, STREAM_STATUS_SEQUENCE);
        Logger::logf(LogLevel::LOG_LEVEL_TRACE, "Sequence error detected, %u packet(s) lost", lostPkts);
    }
    mNextPktNum = (pktNum + 1) & V49_DATA_HEADER_PACKET_COUNT_MAX;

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
        // Work out how much is consumed, and from that how much is available. Subtract one so we
        // never completely fill the FIFO (otherwise we would get mHead == mTail and be unable to
        // tell if that means it's empty or full).
        outputCapacity = mBufLen - (((mHead + mBufLen) - mTail) % mBufLen) - 1;
    }

    if (outputCapacity < outputRequired)
    {
        // FIFO is full so return immediately.
        mFifoWasFull = true;
        Logger::log(LogLevel::LOG_LEVEL_STREAM_STATUS, STREAM_STATUS_OVERFLOW);
        return;
    }

    // We have space for our entire packet. Copy numSamples into the FIFO.
    auto head = mHead;

    if (mFifoWasFull || (lostPkts != 0))
    {
        // But first, store an error marker
        for (uint32_t channel = 0; channel < mChannels; channel++)
        {
            auto& output = mBuf[mHead];

            output = {};
            output.type = mFifoWasFull
                ? Element::Type::FIFO_DROPPED
                : Element::Type::SEQUENCE_ERROR;
            output.timestampNanoseconds = fnToNanoseconds(
                timestampSeconds,
                timestampPicoseconds);

            head = (head + 1) % mBufLen;
        }
        mFifoWasFull = false;
    }

    uint32_t inputCount; // Count of samples read from the input buffer
    for (inputCount = 0; inputCount < numSamples; inputCount++)
    {
        const auto& input = buf[inputCount];
        auto& output = mBuf[head];

        // Copy and timestamp sample
        output = {};
        output.type = Element::Type::SAMPLE;
        output.timestampNanoseconds = fnToNanoseconds(
            timestampSeconds,
            timestampPicoseconds);
        output.sample = input;

        timestampPicoseconds += mPicosecondsPerSample;
        if (timestampPicoseconds >= static_cast<uint64_t>(1e12))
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
