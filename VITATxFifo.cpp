/**
 * VITA transmit FIFO implementation.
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

#include "VITATxFifo.h"

#include <bit>
#include "Logger.h"
#include "VITA49.h"
#include "VITATypes.h"
#include <ifaddrs.h>
#include <netinet/udp.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>


static constexpr v49DataHeader toVita49(TimestampEpoch timestampEpoch)
{
    switch (timestampEpoch)
    {
    case TimestampEpoch::Unspecified:
    default:
        return static_cast<v49DataHeader>(V49_TSI_OTHER) | static_cast<v49DataHeader>(V49_TSF_PICOSECONDS);
    case TimestampEpoch::TimeT:
        return static_cast<v49DataHeader>(V49_TSI_UTC) | static_cast<v49DataHeader>(V49_TSF_PICOSECONDS);
    case TimestampEpoch::GPS:
        return static_cast<v49DataHeader>(V49_TSI_GPS) | static_cast<v49DataHeader>(V49_TSF_PICOSECONDS);
    }
}

VITATxFifo::VITATxFifo(
    uint32_t streamId,
    SampleType libSampleType,
    uint32_t numSamples,
    uint8_t channelMask,
    uint32_t fifoCapacity,
    std::chrono::milliseconds fifoDurationTarget,
    double fifoLimit,
    SOCKET socket,
    sockaddr_in sdrTxSockAddr,
    TimestampEpoch timestampEpoch) :
    mStreamId(streamId),
    mLibSampleType(libSampleType),
    mChannelMask(channelMask),
    mChannels(std::popcount(mChannelMask)),
    mBufLen(numSamples),
    mBuf(std::make_unique<decltype(mBuf)::element_type[]>(mBufLen * mChannels)),
    mSamplesCapacity(fifoCapacity),
    mSamplesLimit(mSamplesCapacity * fifoLimit),
    mSamplesDuration(fifoDurationTarget),
    mSamplesReserved(mSamplesCapacity - mSamplesLimit),
    mSamplesAvailable(mSamplesCapacity),
    mVitaTimestampHeader(toVita49(timestampEpoch)),
    mSock(socket),
    mSdrTxSockAddr(sdrTxSockAddr)
{
    // Verify type here to avoid needing VITA49.h in VITATxFifo.h
    static_assert(std::is_same_v<std::remove_cvref_t<decltype(mVitaTimestampHeader)>, v49DataHeader>);

    // Start TX thread
    mTxThread = std::thread(&VITATxFifo::txThread, this);
}

VITATxFifo::~VITATxFifo()
{
    {
        std::unique_lock<decltype(mSamplesAvailableMutex)> samplesAvailableLock;

        // Tell the TX thread to exit now even if the buffer's not empty
        mShutdownNow = true;

        // Wake up the TX thread if it's waiting
        mSamplesAvailableCV.notify_all();
    }

    // Wait for TX thread to exit
    mTxThread.join();
}

int32_t VITATxFifo::put(
    const void* const * const bufs,
    uint32_t numSamplesPerChannel,
    const TimestampNs timestampNanoseconds,
    bool endBurst,
    std::chrono::microseconds timeout)
{
    switch (mLibSampleType)
    {
    case SampleType::CS16:
        return putImpl(
            reinterpret_cast<const SampleI16* const*>(bufs),
            numSamplesPerChannel,
            timestampNanoseconds,
            endBurst,
            timeout);
    case SampleType::CF32:
        return putImpl(
            reinterpret_cast<const SampleF32* const*>(bufs),
            numSamplesPerChannel,
            timestampNanoseconds,
            endBurst,
            timeout);
    default:
        return VErrUnsupported;
    }
}

template<typename TLibSample>
int32_t VITATxFifo::putImpl(
    const TLibSample* const * const bufs,
    uint32_t numSamplesPerChannel,
    const TimestampNs timestampNanoseconds,
    bool endBurst,
    std::chrono::microseconds timeout)
{
    // Extra space needed for markers
    const uint32_t outputExtraRequired = mChannels // Ensure there's always space for a shutdown marker
        + (endBurst ? mChannels : 0); // Ensure there's space for an end-of-burst marker if needed

    // Wait for free space
    const uint32_t outputMinRequired = mChannels + outputExtraRequired;
    uint32_t outputCapacity = 0;
    {
        std::unique_lock<decltype(mTailMutex)> tailLock(mTailMutex);
        mTailCV.wait_for(
            tailLock,
            timeout,
            [&]()
        {
            // Work out how much is consumed, and from that how much is available.
            auto outputConsumed = ((mHead + mBufLen) - mTail) % mBufLen;
            outputCapacity = (mBufLen - 1) - outputConsumed;
            // End wait only if we have space for at least one sample per channel without
            // completely filling the FIFO (otherwise we would get mHead == mTail and be unable to
            // tell if that means it's empty or full).
            return outputCapacity > outputMinRequired;
        });
    }

    if (outputCapacity <= outputMinRequired)
    {
        // FIFO is (almost) full so return immediately. This is not an error as it merely means the
        // app needs to slow down.
        return VErrTimeout;
    }
    // Ensure we don't completely fill the FIFO.
    outputCapacity--;

    // We have space for some number of samples (and space for any extra markers). Copy, convert,
    // and interleave min(capacity, numSamplesPerChannel * mChannels) into the FIFO
    if (timestampNanoseconds != 0)
    {
        // Override stored timestamp
        mTimestampLastSample = timestampNanoseconds;
    }
    uint32_t inputCount; // Count of samples read from each input buffer
    uint32_t outputCount; // Count of samples written to FIFO
    const auto outputLimit = std::min(outputCapacity - outputExtraRequired, numSamplesPerChannel * mChannels);
    auto head = mHead;
    for (inputCount = 0, outputCount = 0; outputCount < outputLimit; inputCount++)
    {
        for (uint32_t channel = 0; channel < mChannels; channel++, outputCount++)
        {
            const auto& input = bufs[channel][inputCount];
            auto& output = mBuf[head];

            SampleI16 tempSample = {};
            if constexpr (std::is_floating_point_v<decltype(input.i)>)
            {
                // Scale value from 0.0-1.0
                tempSample.i = static_cast<int16_t>(input.i * std::numeric_limits<int16_t>::max());
                tempSample.q = static_cast<int16_t>(input.q * std::numeric_limits<int16_t>::max());
            }
            else
            {
                tempSample.i = static_cast<int16_t>(input.i);
                tempSample.q = static_cast<int16_t>(input.q);
            }

            if constexpr (std::endian::native != std::endian::big)
            {
                // Convert from native to VITA49 order
                tempSample.i = std::byteswap(tempSample.i);
                tempSample.q = std::byteswap(tempSample.q);
            }

            output = {};
            output.sample = tempSample;
            output.type = Element::Type::SAMPLE;
            output.timestampNanoseconds = mTimestampLastSample;
            if (mTimestampLastSample != 0)
            {
                // We have a timestamp so increment it
                mTimestampLastSample += mNanosecondsPerSample.count();
            }

            head = (head + 1) % mBufLen;
        }
    }

    // If we wrote the complete buffer and an end-of-burst marker is needed, then add that. If we
    // couldn't fit everything in then don't write the marker - the caller should continue to set
    // endBurst until we've actually added the final sample.
    if (endBurst && (inputCount == numSamplesPerChannel))
    {
        for (uint32_t channel = 0; channel < mChannels; channel++)
        {
            auto& output = mBuf[head];

            output = {};
            output.type = Element::Type::END_OF_BURST;

            // Clear stored timestamp as we've reached end-of-burst
            mTimestampLastSample = 0;

            head = (head + 1) % mBufLen;
        }
    }

    // Advance head pointer
    {
        std::unique_lock<decltype(mHeadMutex)> headLock(mHeadMutex);
        mHead = head;
        mHeadCV.notify_all();
    }

    // Tell the caller how much we actually managed to store
    return inputCount;
}

void VITATxFifo::putShutdown()
{
    // There should always be space for a shutdown marker due to checks in put()
    uint32_t outputMinRequired = mChannels;
    {
        std::unique_lock<decltype(mTailMutex)> tailLock(mTailMutex);
        mTailCV.wait(
            tailLock,
            [&]()
        {
            // Work out how much is consumed, and from that how much is available.
            auto outputConsumed = ((mHead + mBufLen) - mTail) % mBufLen;
            auto outputCapacity = (mBufLen - 1) - outputConsumed;
            // End wait only if we have space for at least one sample per channel without
            // completely filling the FIFO (otherwise we would get mHead == mTail and be unable to
            // tell if that means it's empty or full).
            return outputCapacity > outputMinRequired;
        });
    }

    auto head = mHead;

    // Store the shutdown marker
    for (uint32_t channel = 0; channel < mChannels; channel++)
    {
        auto& output = mBuf[head];

        output = {};
        output.type = Element::Type::SHUTDOWN;

        head = (head + 1) % mBufLen;
    }

    // Advance head pointer
    {
        std::unique_lock<decltype(mHeadMutex)> headLock(mHeadMutex);
        mHead = head;
        mHeadCV.notify_all();
    }
}

int32_t VITATxFifo::txPacket(
    SampleI16* buf,
    uint32_t numSamples,
    uint64_t& timestampNanoseconds,
    bool& endOfBurst,
    bool& shutdown)
{
    timestampNanoseconds = 0;
    endOfBurst = false;
    shutdown = false;

    // Check for available samples, waiting until we get either a complete packet or the head
    // sample indicates EOF
    uint32_t used = 0;
    {
        std::unique_lock<decltype(mHeadMutex)> headLock(mHeadMutex);
        mHeadCV.wait(
            headLock,
            [&]()
        {
            used = ((mHead + mBufLen) - mTail) % mBufLen;
            if (used == 0)
            {
                // FIFO is empty
                return false;
            }
            auto lastHead = (mTail + used - 1) % mBufLen;
            if (mBuf[lastHead].type == Element::Type::END_OF_BURST ||
                mBuf[lastHead].type == Element::Type::SHUTDOWN)
            {
                // FIFO ends with a EOF marker, return even if we don't have a full packet's worth
                return true;
            }
            // Return only if we have a full packet's worth
            return used >= numSamples;
        });
    }

    // We have some number of samples available. Copy min(numSamples, used) into the output
    // buffer, stopping if we reach an EOF sample.
    uint32_t samplesCopied = 0;
    uint32_t tail = mTail;
    // Read timestamp from first sample
    timestampNanoseconds = mBuf[tail].timestampNanoseconds;
    while (samplesCopied < std::min(used, numSamples))
    {
        if (mBuf[tail].type == Element::Type::END_OF_BURST ||
            mBuf[tail].type == Element::Type::SHUTDOWN)
        {
            // EOF reached, stop copying samples. Leave this one and we'll decide later if we want
            // to consume it.
            break;
        }

        for (uint32_t channel = 0; channel < mChannels; channel++, samplesCopied++)
        {
            buf[samplesCopied] = mBuf[tail].sample;
            tail = (tail + 1) % mBufLen;
        }
    }

    if (samplesCopied < used)
    {
        // We didn't completely drain the FIFO, which means we can peek at the next sample
        if (mBuf[tail].type == Element::Type::END_OF_BURST)
        {
            // We've reached the end of a burst. Consume the marker (for all channels).
            tail = (tail + mChannels) % mBufLen;
            endOfBurst = true;
        }
        else if (mBuf[tail].type == Element::Type::SHUTDOWN)
        {
            // Shutdown marker. Do not consume this marker as this is now the end of all TX.
            // Tell the SDR that this is the end of data.
            endOfBurst = true;
            shutdown = true;
        }
    }

    // Advance tail pointer. Note that if the FIFO contained only an EOF sample then samplesCopied
    // will be zero and the tail pointer will be unchanged.
    if (samplesCopied != 0) {
        std::unique_lock<decltype(mTailMutex)> tailLock(mTailMutex);
        mTail = tail;
        mTailCV.notify_all();
    }

    return samplesCopied;
}

/**
 * Checks if space is available in the SDR's FIFO, blocking if necessary. Updates the estimate
 * based on the sample rate and the time since the last update.
 */
bool VITATxFifo::waitForSpace(uint32_t minSamples)
{
    std::unique_lock<decltype(mSamplesAvailableMutex)> samplesAvailableLock(mSamplesAvailableMutex);

    while (true)
    {
        if (mShutdownNow)
        {
            // Stop transmitting even if we've still got data
            return false;
        }

        // Replenish sample estimate
        const auto now = std::chrono::steady_clock::now();
        const auto lastUpdateDelta = now - mSamplesLastIncreased;
        const auto samplesIncrement =
            mSamplesTransmitting
            ? static_cast<uint32_t>(lastUpdateDelta / mNanosecondsPerSample)
            : 0U;
        mSamplesAvailable = std::min<uint32_t>(mSamplesCapacity, mSamplesAvailable + samplesIncrement);
        mSamplesLastIncreased = now;

        // Reduce estimate to account for how much of the SDR FIFO we want to leave unused
        int32_t samplesAvailable = mSamplesAvailable - mSamplesReserved;

        if (samplesAvailable >= static_cast<int32_t>(minSamples))
        {
            // We believe there's enough space for this packet
            Logger::logf(LogLevel::LOG_LEVEL_TRACE, "FIFO %8u inc %8u req %8u ticks %8lu",
                mSamplesAvailable, samplesIncrement, minSamples, lastUpdateDelta.count());
            return true;
        }

        // The SDR's FIFO is full. Estimate how long it'll take the SDR to free up space, then
        // loop back and try again.
        const auto requiredSamples = minSamples - samplesAvailable;
        const auto requiredTime = mNanosecondsPerSample * requiredSamples;
        Logger::logf(LogLevel::LOG_LEVEL_TRACE, "FIFO %8u inc %8u req %8u ticks %8lu delay %8lu",
            mSamplesAvailable, samplesIncrement, minSamples, lastUpdateDelta.count(), requiredTime.count());
        mSamplesAvailableCV.wait_for(samplesAvailableLock, requiredTime);
    }
}

void VITATxFifo::reduceEstimate(uint32_t samplesConsumed)
{
    std::unique_lock<decltype(mSamplesAvailableMutex)> samplesAvailableLock;

    mSamplesAvailable = std::max(0U, mSamplesAvailable - samplesConsumed);
    Logger::logf(LogLevel::LOG_LEVEL_TRACE, "FIFO %8u dec %8u",
        mSamplesAvailable, samplesConsumed);

    // Don't update time or signal CV as we've not increased the estimate
}

void VITATxFifo::setEstimate(uint32_t samplesAvailable, bool sdrTransmitting)
{
    std::unique_lock<decltype(mSamplesAvailableMutex)> samplesAvailableLock;

    mSamplesLastIncreased = std::chrono::steady_clock::now();
    mSamplesAvailable = samplesAvailable;
    mSamplesTransmitting = sdrTransmitting;
    Logger::logf(LogLevel::LOG_LEVEL_TRACE, "FIFO %8u override",
        samplesAvailable);

    // Wake up the TX thread if it's waiting
    mSamplesAvailableCV.notify_all();
}

void VITATxFifo::resetEstimate()
{
    // Assume transmit is active unless told otherwise
    setEstimate(mSamplesCapacity, true);
}

void VITATxFifo::setTxOptions(double sampleRate)
{
    mNanosecondsPerSample = std::chrono::nanoseconds((int64_t)(1e9 / sampleRate)) / mChannels;
    uint32_t samplesDurationCount = (mSamplesDuration.count() / 1e3) * sampleRate * mChannels;
    mSamplesReserved = mSamplesCapacity - std::min(samplesDurationCount, mSamplesLimit);
    Logger::logf(LOG_LEVEL_INFO, "FIFO: duration %u samples, limit %u samples, capacity %u samples",
        samplesDurationCount,
        mSamplesLimit,
        mSamplesCapacity);
}

void VITATxFifo::setSdrOverflow(uint8_t chanMask)
{
    std::unique_lock<decltype(mChanErrorMutex)> chanErrorLock;

    mChanErrorOverflowedMask |= chanMask;
    mChanErrorCV.notify_all();
}

void VITATxFifo::setSdrUnderflow(uint8_t chanMask)
{
    std::unique_lock<decltype(mChanErrorMutex)> chanErrorLock;

    mChanErrorUnderflowedMask |= chanMask;
    mChanErrorCV.notify_all();
}

VITAErrors VITATxFifo::getSdrErrors(uint8_t& chanMask, std::chrono::microseconds timeout)
{
    std::unique_lock<decltype(mChanErrorMutex)> chanErrorLock;

    if (timeout != decltype(timeout)::zero())
    {
        if (!mChanErrorCV.wait_for(
            chanErrorLock,
            timeout,
            [&]
        {
            return mChanErrorOverflowedMask | mChanErrorUnderflowedMask;
        }))
        {
            chanMask = 0;
            return VErrTimeout;
        }
    }

    if (mChanErrorOverflowedMask)
    {
        chanMask = mChanErrorOverflowedMask;
        mChanErrorOverflowedMask = 0;
        return VErrOverflow;
    }
    else if (mChanErrorUnderflowedMask)
    {
        chanMask = mChanErrorUnderflowedMask;
        mChanErrorUnderflowedMask = 0;
        return VErrUnderflow;
    }
    else
    {
        chanMask = 0;
        return VErrOk;
    }
}

void VITATxFifo::txThread()
{
    const size_t txBufSize = 1500; // Maximum Ethernet payload size

    uint32_t pktNum = 0;
    while (true)
    {
        pollfd pollSock = {};
        pollSock.fd = mSock;
        pollSock.events = POLLOUT;
        auto pollResult = poll(&pollSock, 1, 0);
        if (pollResult > 0)
        {
            // A fd was signalled, which must be our socket as that's the only fd

            if (pollSock.revents & POLLOUT)
            {
                // TX buffer space is available, send a packet

                // Wait for space in the SDR's FIFO
                if (!waitForSpace(BLOCK_SAMPLES / mChannels))
                {
                    // Shutdown, exit loop
                    break;
                }

                uint8_t txBuf[txBufSize] = {};
                v49Word* v49Buf = (v49Word*)txBuf;

                // Assume there's a timestamp. If not, we'll shift the header forwards to compensate.
                uint16_t pktHeaderOffset = 0;
                v49DataHeader pktHeader = 0;
                uint16_t pktDataOffset = V49_DATA_HEADER_WORDS
                    + V49_STREAM_ID_WORDS
                    + V49_TIMESTAMP_INTEGER_WORDS
                    + V49_TIMESTAMP_FRACTION_WORDS;

                uint64_t timestampNanoseconds = 0;
                bool endOfBurst = false;
                bool shutdown = false;
                auto samplesSent = txPacket(
                    (SampleI16*)&v49Buf[pktDataOffset],
                    BLOCK_SAMPLES / mChannels * mChannels, // Round down to multiple of channels
                    timestampNanoseconds,
                    endOfBurst,
                    shutdown);

                // Conveniently each sample is one VITA word
                auto pktDataWords = samplesSent;

                // Handle timestamp first as it affects header size
                if (timestampNanoseconds != 0)
                {
                    // Timestamp is present
                    pktHeader |= mVitaTimestampHeader;

                    v49TimestampInteger timestampSeconds = timestampNanoseconds / (uint32_t)1e9;
                    v49TimestampFraction timestampPicoseconds =
                        (timestampNanoseconds % (uint32_t)1e9) * (uint32_t)1e3;
                    uint16_t pktTsiOffset = pktHeaderOffset + V49_DATA_HEADER_WORDS + V49_STREAM_ID_WORDS;
                    v49Buf[pktTsiOffset] = htonl(timestampSeconds);
                    uint16_t pktTsfOffset = pktTsiOffset + V49_TIMESTAMP_INTEGER_WORDS;
                    v49Buf[pktTsfOffset] = htonl((uint32_t)(timestampPicoseconds >> 32));
                    v49Buf[pktTsfOffset + 1] = htonl((uint32_t)timestampPicoseconds);
                }
                else
                {
                    // Timestamp is absent. Adjust header offset to swallow timestamp bytes;
                    pktHeaderOffset += V49_TIMESTAMP_INTEGER_WORDS + V49_TIMESTAMP_FRACTION_WORDS;
                    pktHeader |= V49_TSI_NONE;
                    pktHeader |= V49_TSF_NONE;
                }

                // We now know the packet length (the "+ 1" is for the trailer word)
                uint16_t pktLenWords = (pktDataOffset + pktDataWords + 1 - pktHeaderOffset);

                // Fill in rest of header and stream ID
                pktHeader |= V49_PACKET_TYPE_IF_DATA_STREAM_ID;
                pktHeader |= (pktLenWords << V49_DATA_HEADER_PACKET_SIZE_SHIFT);
                pktHeader |= (pktNum << V49_DATA_HEADER_PACKET_COUNT_SHIFT);
                uint16_t pktStreamIdOffset = pktHeaderOffset + V49_DATA_HEADER_WORDS;
                v49Buf[pktStreamIdOffset] = htonl(getStreamId());

                // Fill in trailer
                pktHeader |= V49_DATA_HEADER_TRAILER;
                v49Trailer pktTrailer = 0;
                // User 1 is assigned as end-of-burst
                pktTrailer |= V49_TRAILER_USER_1_ENABLE;
                if (endOfBurst)
                {
                    pktTrailer |= V49_TRAILER_USER_1_FLAG;
                }

                // Store header and trailer
                v49Buf[pktHeaderOffset] = htonl(pktHeader);
                v49Buf[pktDataOffset + pktDataWords] = htonl(pktTrailer);

                // Transmit!
                uint32_t pktOffset = pktHeaderOffset * sizeof(v49Word);
                uint32_t pktLen = pktLenWords * sizeof(v49Word);
                sendto(mSock, txBuf + pktOffset, pktLen, 0, reinterpret_cast<const sockaddr*>(&mSdrTxSockAddr), sizeof(mSdrTxSockAddr));

                pktNum = (pktNum + 1) & V49_DATA_HEADER_PACKET_COUNT_MAX;

                if (shutdown)
                {
                    // Shutdown, exit loop
                    break;
                }
                else
                {
                    // Consume space from the SDR's FIFO
                    reduceEstimate(samplesSent);
                }
            }

            if (pollSock.revents & POLLERR)
            {
                // An asynchronous socket error occurred, and this thread received it
                int sockErrno = {};
                socklen_t sockErrnoLen = sizeof(sockErrno);
                if (0 == getsockopt(mSock, SOL_SOCKET, SO_ERROR, &sockErrno, &sockErrnoLen))
                {
                    Logger::logf(LOG_LEVEL_WARN, "VITA socket error detected: %s", std::generic_category().message(sockErrno).c_str());
                }
                else
                {
                    auto savedErrno = errno;
                    Logger::logf(LOG_LEVEL_WARN, "Error reading VITA socket error: %s", std::generic_category().message(savedErrno).c_str());
                }
                // Keep polling as the socket is still valid
            }

            if (pollSock.revents & (POLLHUP | POLLNVAL))
            {
                // Socket is disconnected, give up and exit loop
                break;
            }
        }
        else if (pollResult == 0)
        {
            // Timeout, try again
        }
        else
        {
            auto savedErrno = errno;
            if (savedErrno == EINTR)
            {
                // Interrupted by signal, try again
            }
            else
            {
                // Error occurred, give up and exit loop
                Logger::logf(LOG_LEVEL_ERROR, "Error polling VITA socket: %s", std::generic_category().message(savedErrno).c_str());
                break;
            }
        }
    }
}
