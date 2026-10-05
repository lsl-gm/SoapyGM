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
 
// VITA-49 UDP receiver and decoder.
// Could in future also contain the Tx interface.

#pragma once

#include <arpa/inet.h>
#include <sys/socket.h>
typedef int SOCKET;

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "GmSdrMsg.h"
#include "VITARxFifo.h"
#include "VITATypes.h"

typedef std::lock_guard<std::mutex> Lock;


// a VITA can have one Tx stream and multiple Rx streams.
// All Rx streams come to the same ip:port and are separated by VITA stream ID
// The streamers run in their own threads which are started only when streaming is activated
class VITA
{
public:
    struct GmInfo
    {
        GmInfoGeneral general;
        ChanInfoInternal txChannels[gmMaxTxChannels];
        ChanInfoInternal rxChannels[gmMaxRxChannels];
    }; 

private:
    /** Our control/data socket. */
    SOCKET mSock;
    /** Address of the SDR's UDP control port. */
    sockaddr_in mSdrSockAddr;
    /** True if a local address has been configured (in which case we use that rather than auto-detecting). */
    bool mLocalAddrOverride; // 
    /** Address of our UDP control/data port. */
    sockaddr_in mLocalSockAddr;

    /** Protects mStatusRunning. */
    std::mutex mStatusRunningMutex;
    /** Signals changes to mStatusRunning. Needed so we can perform a timed wait. */
    std::condition_variable mStatusRunningCV;
    /** Controls the status thread. */
    bool mStatusRunning;

    /** Controls the RX thread. */
    std::atomic<bool> mRxRunning;

    /** Sends keepalive pings. */
    std::thread mStatusThread; // Sends status pings
    /** Handles all incoming packets (both VITA49 data and control). */
    std::thread mRxThread;
    /** Number of RX channels within this stream. */
    uint32_t mRxChannels;
    /** Buffer for a single RX stream processing some number of channels */
    VITARxFifo* mRxStream;

    void decodeControlMessage(const in_pktinfo* pktInfo, const MsgHdr* hdr);

    // The info and status for the device update in the rx thread but the info is needed in the main thread.
    // So there's a lock mechanism to expose a const cached copy.
    // All done in here because the SoapySDR::Driver::functions are generally const so I can't do it there
    std::mutex mRxStatusMutex;          // both mGmInfo and mGmStatus are locked here (though Info should never change after boot so is largely unaffected)
    GmInfo mGmInfo;         // static stuff, private version
    GmStatus mGmStatus;     // dynamic stuff, private version 
    std::atomic<uint32_t> mGmInfoWrCounter;   // Write counters
    std::atomic<uint32_t> mGmStatusWrCounter;
    GmInfo mGmInfoPublic;         // static stuff, public version
    GmStatus mGmStatusPublic;     // dynamic stuff, public version
    uint32_t mGmInfoRdCounter;   // Read counters
    uint32_t mGmStatusRdCounter;

    std::atomic<uint8_t> mCommandLastSequence;
    /** Mutex for sending commands and for mCommandLastSequence, to ensure only one command is in-flight */
    std::mutex mCommandMutex;
    /** Mutex for condition variable mCommandResponseSignal */
    std::mutex mCommandResponseMutex;
    /** Condition variable for mCommandLastAck */
    std::condition_variable mCommandResponseSignal;
    RspAck mCommandLastAck;

    std::chrono::seconds mCommandTimeout = COMMAND_TIMEOUT;

    static constexpr auto COMMAND_RETRIES = 3;

    /** Timestamp of the first sample in the most recently received data packet. */
    std::atomic<uint64_t> mTimestampNanosecondsLastPacket;

public:
    static constexpr uint16_t SDR_PORT = 56789;
    static constexpr std::string LOCAL_IP_ADDR = "0.0.0.0";
    static constexpr uint16_t LOCAL_PORT = 0;
    static constexpr int RCVBUF = 16 * 1024 * 1024;

    VITA(
        std::string sdrIpAddr,
        uint16_t sdrPort,
        std::string localIpAddr,
        uint16_t localPort,
        std::chrono::seconds timeout,
        int rcvbuf);
    ~VITA();

    static const uint32_t BLOCK_SAMPLES = 360;   // we expect 360 x IQ16 in a VITA packet

    static constexpr auto COMMAND_TIMEOUT = std::chrono::seconds(1);

    static const uint32_t kBadStream = 99999999;
    uint32_t streamIndex(const void * s) const;
    void* setupRxStream(uint8_t channelMask, uint32_t rxBufferSamples);
    VITAErrors activateStream(void * const stream, TimestampNs timeNs, size_t numElems);
    VITAErrors deactivateStream(const void * stream, TimestampNs timeNs);
    bool closeStream(void * stream);

    int readRxStream(
        void * stream,
        void* const* buffs,
        const size_t numElems,
        int& flags,
        TimestampNs& timestampNanoseconds,
        std::chrono::microseconds timeoutMicroseconds);

    RSP_ACK_RESULT sendControlMessage(const void* buf, uint32_t buflen, bool noResponse);

    uint8_t getControlMessageNextSequence();
    
    // thread bodies
    void statusThread();
    void rxThread();

    // find devices
    static std::vector<std::string> scanForGuardsman(
        const std::string& probeIpAddr,
        uint16_t probePort,
        std::string localIpAddr,
        uint16_t localPort,
        std::chrono::seconds timeout);

    const VITA::GmInfo* getGmInfo();
    const GmStatus* getGmStatus();
    uint64_t getTimestampLastPacket();

    /**
     * If @p result indicates a failure then throws a suitable exception (derived from
     * ::std::exception), otherwise returns @p result.
     */
    static constexpr RSP_ACK_RESULT throwIfError(RSP_ACK_RESULT result)
    {
        if (result & RSP_ACK_RESULT_FLAG_FAIL)
        {
            switch (result)
            {
            case RSP_ACK_RESULT_OUT_OF_RANGE:
                throw std::out_of_range("Parameter out of range");
            case RSP_ACK_RESULT_BAD_CHANNEL:
                throw std::out_of_range("Channel is invalid");
            case RSP_ACK_RESULT_TIMEOUT:
                throw std::runtime_error("Timeout");
            default:
                throw std::runtime_error("Unknown error");
            }
        }
        return result;
    }

    /**
     * If @p result indicates a failure then returns a suitable ::VITAErrors code, otherwise
     * returns ::VITAErrors::VErrOk.
     */
    static constexpr VITAErrors resultToError(RSP_ACK_RESULT result)
    {
        if (result & RSP_ACK_RESULT_FLAG_FAIL)
        {
            switch (result)
            {
            case RSP_ACK_RESULT_OUT_OF_RANGE:
                return VErrUnsupported;
            case RSP_ACK_RESULT_BAD_CHANNEL:
                return VErrUnsupported;
            case RSP_ACK_RESULT_TIMEOUT:
                return VErrTimeout;
            default:
                return VErrStream;
            }
        }
        return VErrOk;
    }
};
