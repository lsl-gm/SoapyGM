/**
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

#pragma once

#include "VITATypes.h"
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>

/**
 * FIFO for incoming VITA streams. This handles conversion from VITA-49 to SoapySDR data.
 */
class VITARxFifo
{
private:
    /** An element in the FIFO. */
    struct Element
    {
        enum class Type : uint8_t
        {
            /** This entry is empty. */
            BLANK = 0,
            /** This entry stores a valid sample. */
            SAMPLE,
            /** This entry indicates a sequence error was detected in the receive stream at this point. */
            SEQUENCE_ERROR,
            /** This entry indicates some packets were dropped at this point because the FIFO was full. */
            FIFO_DROPPED,
        };

        /** The timestamp of this sample. */
        uint64_t timestampNanoseconds;
        /** The actual sample, in big-endian. */
        SampleI16 sample;
        /** Type of this sample. */
        Type type;
    };

public:
    /**
     * @param libSampleType the sample format used when reading from the FIFO
     * @param numSamples the per-channel FIFO length in samples
     * @param channelMask bitmask of channels represented by this FIFO
     */
    VITARxFifo(
        SampleType libSampleType,
        uint32_t numSamples,
        uint8_t channelMask);

    ~VITARxFifo() = default;

    constexpr uint8_t getChannelMask()
    {
        return mChannelMask;
    }

    constexpr uint8_t getChannels()
    {
        return mChannels;
    }

    /**
     * Read samples from the FIFO, deinterleaving and converting to native byte order. If the FIFO
     * is empty, waits for @p timeout for data.
     *
     * @param bufs the buffers to store the samples in. This is an array of mChannels pointers to
     *      arrays of @p numSamples. Samples will be converted to native byte order.
     * @param numBufs the number of buffers to write to, which must be the same as the number of
     *      channels passed in the constructor.
     * @param numSamples the per-channel number of samples in each buffer.
     * @param timestampNanoseconds receives the timestamp of the first sample read. If timestamps
     *      read. If provided and timestamps are unavailable this will be set to zero.
     * @param timeoutMicroseconds timeout to wait for available data. If zero, this returns
     *      immediately.
     * 
     * @return a positive value indicating the per-channel number of samples written to each
     *      buffer. This may be less than @p numSamples.
     * @return zero if the FIFO is empty and the timeout occurred.
     * @return a negative value from ::VITAErrors if an error occurred, or if a discontinuity was
     *      detected.
     */
    int32_t get(
        void* const* bufs,
        uint32_t numSamples,
        TimestampNs& timestampNanoseconds,
        std::chrono::microseconds timeoutMicroseconds);

    /**
     * Write samples to the FIFO. If the FIFO is full then the incoming packet will be dropped and
     * a marker will be stored when space is available.
     *
     * @param buf the interleaved samples from the VITA-49 packet, in big-endian
     * @pktNum the sequence number from the VITA-49 packet, 0x0-0xF
     * @numSamples the total number of samples in the VITA-49 packet
     * @timestampSeconds the seconds portion of the VITA-49 timestamp
     * @timestampPicoseconds the picoseconds portion of the VITA-49 timestamp
     */
    void rxPacket(
        const SampleI16* buf,
        uint32_t pktNum,
        uint32_t numSamples,
        uint32_t timestampSeconds,
        uint64_t timestampPicoseconds);

    /**
     * Set dynamically-configurable options.
     * 
     * @param sampleRate the sample rate. Used to interpolate sample timestamps.
     */
    void setRxOptions(double sampleRate);

private:
    /** The sample format used when reading from the FIFO. */
    const SampleType mLibSampleType;

    /** Bitmask of channels represented by this FIFO. */
    const uint8_t mChannelMask;
    /** Count of channels represented by this FIFO. */
    const uint32_t mChannels;

    /** Total number of elements in mBuf. Must be a multiple of ::mChannels. */
    const uint32_t mBufLen;
    /** Ring buffer of interleaved channels. Size must be a multiple of ::mChannels. */
    const std::unique_ptr<Element[]> mBuf;

    /**
     * Index into the head element in mBuf, i.e. the next element to write. Must be a multiple of
     * ::mChannels. If mHead == mTail, the FIFO is empty.
     */
    uint32_t mHead = 0;
    /** Mutex protecting mHead. */
    std::mutex mHeadMutex;
    /** Condition variable for signalling updates to mHead. */
    std::condition_variable mHeadCV;

    /**
     * Index into the tail element in mBuf, i.e. the next element to read. Must be a multiple of
     * ::mChannels. If mHead == mTail, the FIFO is empty.
     */
    uint32_t mTail = 0;
    /** Mutex protecting mTail. */
    std::mutex mTailMutex;
    // No condition variable needed as if the FIFO is full we drop rather than waiting.

    uint64_t mPicosecondsPerSample = 1;

    /**
     * Set if we dropped an incoming packet because the FIFO was full. Cleared when we next store
     * a packet (and store the TYPE_FIFO_DROPPED marker).
     */
    bool mFifoWasFull = false;

    /**
     * The next expected packet number, or kNoPacket to signal that we've yet to receive a packet.
     */
    uint32_t mNextPktNum = kNoPacket;
    static constexpr uint32_t kNoPacket = 999;

    template<typename TLibSample>
    int32_t getImpl(
        TLibSample* const* const bufs,
        uint32_t numSamples,
        TimestampNs& timestampNanoseconds,
        std::chrono::microseconds timeoutMicroseconds);
};
