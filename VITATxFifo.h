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
#include <thread>
#include <netinet/in.h>

/**
 * FIFO for outgoing VITA streams. This handles conversion from SoapySDR to VITA-49 data.
 */
class VITATxFifo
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
            /** This entry indicates the end of a transmission burst. */
            END_OF_BURST,
            /** This entry indicates the TX stream is being shutdown. */
            SHUTDOWN,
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
     * @param streamId the stream identifier
     * @param libSampleType the sample format used when writing to the FIFO
     * @param numSamples the per-channel FIFO length in samples
     * @param channelMask bitmask of channels represented by this FIFO
     * @param fifoCapacity the capacity of the SDR's FIFO (total for this stream, not per-channel)
     * @param fifoDurationTarget the target utilisation of the SDR's FIFO, in milliseconds
     * @param fifoLimit the maximum percentage utilisation of the SDR's FIFO
     * @param socket the socket to transmit on
     * @param sdrTxSockAddr the address to send VITA49 packets to
     * @param timestampEpoch the timestamp epoch used for samples
     */
    VITATxFifo(
        uint32_t streamId,
        SampleType libSampleType,
        uint32_t numSamples,
        uint8_t channelMask,
        uint32_t fifoCapacity,
        std::chrono::milliseconds fifoDurationTarget,
        double fifoLimit,
        SOCKET socket,
        sockaddr_in sdrTxSockAddr,
        TimestampEpoch timestampEpoch);

    ~VITATxFifo();

    constexpr uint32_t getStreamId()
    {
        return mStreamId;
    }

    constexpr uint8_t getChannelMask()
    {
        return mChannelMask;
    }

    constexpr uint8_t getChannels()
    {
        return mChannels;
    }

    /**
     * Write samples to the FIFO, interleaving and converting to big-endian. If the FIFO is full,
     * waits for @p timeout for space in the FIFO.
     *
     * @param bufs the samples to write to the FIFO. This is an array of @p numBufs pointers to
     *      arrays of @p numSamples. Samples will be converted to big-endian.
     * @param numSamples the per-channel number of samples in each buffer.
     * @param timestampNanoseconds the timestamp of the first sample in the buffer. If zero and a
     *      previous call provided a timestamp then the sample timestamp will be automatically
     *      incremented until a new value is provided or @p endBurst is set.
     * @param endBurst set if this block of samples is the end of a TX burst. If the entire block
     *      is stored in the FIFO, then an end of burst marker will also be stored and the saved
     *      timestamp will be cleared. If fewer than @p numSamples are stored then the marker will
     *      not be stored and this flag must be set again on the next put() call.
     * @param timeout the amount of time to wait for space in the buffer. If zero, this returns
     *      immediately.
     * 
     * @return a positive value indicating the per-channel number of samples written to the FIFO.
     *      This may be less than @p numSamples.
     * @return zero if the FIFO is full and the timeout occurred.
     * @return a negative value from ::VITAErrors if an error occurred.
     */
    int32_t put(
        const void* const * const bufs,
        uint32_t numSamples,
        const TimestampNs timestampNanoseconds,
        bool endBurst,
        std::chrono::microseconds timeout);

    /**
     * Shutdown the FIFO and waits for the FIFO to drain. Reads will continue to return any
     * previously stored samples until the FIFO is emptied.
     */
    void putShutdown();

    /**
     * Read interleaved samples from the FIFO. If shutdown has occurred and all samples have been
     * consumed then returns immediately with zero. Otherwise if the FIFO is empty, blocks waiting
     * for data.
     *
     * @param buf pointer to receive the interleaved samples
     * @param numSamples the maximum number of samples to read. This will block until that many
     *      samples are available, an end-of-burst is set, or shutdown occurred.
     * @param timestampNanoseconds receives the timestamp of the first sample read. If timestamps
     *      are unavailable this will be set to zero.
     * @param endOfBurst will be set to true if this is the final read of a TX burst (including the
     *      final read before shutdown).
     * @param shutdown will be set to true if the shutdown marker has been reached.
     * @return a positive value indicating the number of samples written to the buffer
     * @return zero if shutdown was signalled
     */
    int32_t txPacket(
        SampleI16* buf,
        uint32_t numSamples,
        uint64_t& timestampNanoseconds,
        bool& endOfBurst,
        bool& shutdown);

    /**
     * Checks if space is available in the SDR's FIFO, blocking if necessary. Updates the estimate
     * based on the sample rate and the time since the last update.
     * 
     * @returns true if space is available
     * @return false if the TX thread should exit
     */
    bool waitForSpace(uint32_t minSamples);

    /** Reduces the estimate by the provided number of samples. */
    void reduceEstimate(uint32_t samplesConsumed);

    /**
     * Sets the estimate to the provided number of samples, and notifies any thread blocked on
     * waitForSpace().
     */
    void setEstimate(uint32_t samplesAvailable, bool sdrTransmitting);

    /**
     * Reset the estimate to the SDR's FIFO capacity.
     */
    void resetEstimate();

    /**
     * Set dynamically-configurable options.
     *
     * @param sampleRate the sample rate. Used to interpolate sample timestamps.
     */
    void setTxOptions(double sampleRate);

    /**
     * Records that the SDR has reported an overflow on these channels.
     */
    void setSdrOverflow(uint8_t chanMask);

    /**
     * Records that the SDR has reported an underflow on these channels.
     */
    void setSdrUnderflow(uint8_t chanMask);

    /**
     * Queries whether the SDR has reported an overflow or underflow on any channels, and resets
     * the flags.
     * 
     * @param chanMask receives the channels that reported an error.
     * @param timeout an optional timeout to wait for a status change. If zero this returns
     * immediately.
     * @returns VErrOk if no timeout was provided and no error flags are set.
     * @returns VErrTimeout if a timeout occurred waiting for an error flags to be set.
     * @returns VErrOverflow if a channel reported an overflow. The overflow flag will be cleared.
     * @returns VErrUnderflow if a channel reported an underflow. The underflow flag will be cleared.
     */
    VITAErrors getSdrErrors(uint8_t& chanMask, std::chrono::microseconds timeout);

private:
    /** How many samples to send in each packet. */
    static constexpr auto BLOCK_SAMPLES = 360;

    /** Target utilisation percentage of the SDR's FIFO. */
    static constexpr auto FIFO_TARGET = 0.8;

    /** The stream identifier. */
    const uint32_t mStreamId;

    /** The sample format used when writing to the FIFO. */
    const SampleType mLibSampleType;

    /** Bitmask of channels represented by this FIFO. */
    const uint8_t mChannelMask;
    /** Count of channels represented by this FIFO. */
    const uint32_t mChannels;

    /** Total number of samples in mBuf. Must be a multiple of ::mChannels. */
    const uint32_t mBufLen;
    /** Ring buffer of interleaved channels. Size must be a multiple of ::mChannels. */
    std::unique_ptr<Element[]> const mBuf;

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
    /** Condition variable for signalling updates to mTail. */
    std::condition_variable_any mTailCV;

    /** Actual capacity of SDR's FIFO (total for this stream, not per-channel). */
    const uint32_t mSamplesCapacity;

    /** Maximum usage of SDR's FIFO (to avoid overflows). */
    const uint32_t mSamplesLimit;
    /** Amount to buffer time-wise in SDR's FIFO. */
    const std::chrono::milliseconds mSamplesDuration;
    /**
     * Amount of SDR's FIFO to reserve to achieve both mSamplesLimit and mSamplesDuration
     * constraints.
     */
    uint32_t mSamplesReserved;

    /**
     * Estimated actual number of samples available (total for this stream, not per-channel) in the
     * SDR's FIFO.
     */
    uint32_t mSamplesAvailable;
    /** Whether the SDR is transmitting (i.e. consuming samples from its FIFO) or not. */
    bool mSamplesTransmitting;
    /** Signal to immediately stop the TX thread (instead of attempting to drain our transmit buffer .*/
    bool mShutdownNow = false;
    /**
     * Mutex protecting:
     * - mSamplesAvailable 
     * - mSamplesTransmitting
     * - mShutdownNow
     */
    std::mutex mSamplesAvailableMutex;
    /**
     * Condition variable for signalling updates to:
     * - mSamplesAvailable
     * - mSamplesTransmitting
     * - mShutdownNow
     */
    std::condition_variable mSamplesAvailableCV;
    /** When mSamplesAvailable was last increased or directly set. */
    std::chrono::time_point<std::chrono::steady_clock> mSamplesLastIncreased;

    std::chrono::nanoseconds mNanosecondsPerSample = std::chrono::nanoseconds(1);

    /** The VITA49 TSI and TSF flags to use. */
    const uint32_t mVitaTimestampHeader;

    /**
     * The timestamp of the last sample added to the FIFO. Used to keep the timestamp running if
     * subsequent writes omit the timestamp (which Soapy lets clients do).
     */
    TimestampNs mTimestampLastSample = 0;

    uint8_t mChanErrorOverflowedMask = 0;
    uint8_t mChanErrorUnderflowedMask = 0;
    /** Mutex protecting mChanError*. */
    std::mutex mChanErrorMutex;
    /** Condition variable for signalling updates to mChanError*. */
    std::condition_variable_any mChanErrorCV;

    /** The socket to transmit on. */
    const SOCKET mSock;
    /** The address to send VITA49 packets to. */
    const sockaddr_in mSdrTxSockAddr;

    std::thread mTxThread;

    template<typename TLibSample>
    int32_t putImpl(
        const TLibSample* const* const bufs,
        uint32_t numSamples,
        const TimestampNs timestampNanoseconds,
        bool endBurst,
        std::chrono::microseconds timeout);

    void txThread();
};
