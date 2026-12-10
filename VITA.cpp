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

#include "VITA.h"

#include "Logger.h"
#include "VITA49.h"
#include <algorithm>
#include <exception>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <netinet/udp.h>
#include <poll.h>
#include <pthread.h>
#include <set>
#include <sys/socket.h>

using namespace std::chrono_literals;

VITA::VITA(
    std::string sdrIpAddr,
    uint16_t sdrPort,
    std::string localIpAddr,
    uint16_t localPort,
    std::chrono::seconds timeout,
    std::chrono::milliseconds statusInterval,
    std::chrono::milliseconds keepaliveInterval,
    int rcvbuf) :
    mStatusRunning(true),
    mRxRunning(true),
    mStatusInterval(statusInterval),
    mKeepaliveInterval(keepaliveInterval),
    mGmInfo{},
    mGmStatus{},
    mGmInfoWrCounter(0),
    mGmStatusWrCounter(0),
    mGmInfoRdCounter(0),
    mGmStatusRdCounter(0),
    mCommandTimeout(timeout)
{
    // Convert addresses to native types
    mSdrSockAddr = {};
    mSdrSockAddr.sin_family = AF_INET;
    if (!inet_aton(sdrIpAddr.c_str(), &mSdrSockAddr.sin_addr))
    {
        throw std::logic_error("Invalid GMSDR address");
    }
    mSdrSockAddr.sin_port = htons(sdrPort);

    mLocalAddrOverride = false;
    mLocalSockAddr = {};
    mLocalSockAddr.sin_family = AF_INET;
    if (!inet_aton(localIpAddr.c_str(), &mLocalSockAddr.sin_addr))
    {
        throw std::logic_error("Invalid local address");
    }
    mLocalSockAddr.sin_port = htons(localPort);
    if (mLocalSockAddr.sin_addr.s_addr != 0)
    {
        mLocalAddrOverride = true;
    }

    // Create our control/data socket
    Logger::logf(LOG_LEVEL_INFO, "Using GMSDR IP Address %s port %u", sdrIpAddr.c_str(), sdrPort);
    if (-1 == (mSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)))
    {
        auto savedErrno = errno;
        throw std::system_error(savedErrno, std::generic_category(), "Failed to create socket");
    }

    socklen_t rcvbufLen = sizeof(rcvbuf);
    if (0 != setsockopt(mSock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, rcvbufLen))
    {
        auto savedErrno = errno;
        Logger::logf(LOG_LEVEL_WARN, "Set receive buffer size failed: %s", std::generic_category().message(savedErrno).c_str());
    }
    if (0 != getsockopt(mSock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, &rcvbufLen))
    {
        auto savedErrno = errno;
        Logger::logf(LOG_LEVEL_WARN, "Get receive buffer size failed: %s", std::generic_category().message(savedErrno).c_str());
    }
    Logger::logf(LOG_LEVEL_INFO, "Receive buffer size is %u", rcvbuf);

    if (!mLocalAddrOverride)
    {
        // Enable capturing our IP address of incoming UDP packets, so we can work out which IP address
        // to tell the SDR to stream to
        int pktInfo = true;
        if (0 != setsockopt(mSock, SOL_IP, IP_PKTINFO, &pktInfo, sizeof(pktInfo)))
        {
            auto savedErrno = errno;
            close(mSock);
            throw std::system_error(savedErrno, std::generic_category(), "Failed to configure IP_PKTINFO");
        }
    }

    if (0 != bind(mSock, (sockaddr*)&mLocalSockAddr, sizeof(mLocalSockAddr)))
    {
        auto savedErrno = errno;
        close(mSock);
        throw std::system_error(savedErrno, std::generic_category(), "Failed to bind socket");
    }

    mLocalSockAddr = {};
    mLocalSockAddr.sin_family = AF_INET;
    socklen_t localSockAddrLen = sizeof(mLocalSockAddr);
    if (0 != getsockname(mSock, (sockaddr*)&mLocalSockAddr, &localSockAddrLen))
    {
        auto savedErrno = errno;
        close(mSock);
        throw std::system_error(savedErrno, std::generic_category(), "Failed to get local socket address");
    }
    localIpAddr = inet_ntoa(mLocalSockAddr.sin_addr);
    localPort = ntohs(mLocalSockAddr.sin_port);
    Logger::logf(LOG_LEVEL_INFO, "VITA Bound to IP Address %s port %u", localIpAddr.c_str(), localPort);

    mStatusThread = std::thread(&VITA::statusThread, this);

    mRxThread = std::thread(&VITA::rxThread, this);
    auto threadHandle = mRxThread.native_handle();
    int policy = SCHED_FIFO;
    sched_param param = {};
    param.sched_priority = (sched_get_priority_min(policy) + sched_get_priority_max(policy))/2;
    int r = pthread_setschedparam(threadHandle, policy, &param);
    if (r)
    {
        Logger::logf(LOG_LEVEL_WARN, "Set RxThread priority failed: %s", std::generic_category().message(r).c_str());
    }
}


VITA::~VITA()
{
    // Signal shutdown to keepalive thread to stop keepalive pings
    {
        std::unique_lock<decltype(mStatusRunningMutex)> runningLock;
        mStatusRunning = false;
        mStatusRunningCV.notify_all();
    }
    mStatusThread.join();

    // Try and signal shutdown to SDR
    CmdGetStatus cgs(0ms);
    cgs.hdr.sequenceNumber = getControlMessageNextSequence();
    // Send with retries, but ignore any failures as we're shutting down
    sendControlMessage(&cgs, sizeof(cgs), false);

    // Signal shutdown to RX thread.
    mRxRunning = false;
    mRxThread.join();

    // Close socket now all threads are stopped
    close(mSock);
}

uint32_t VITA::getFreeStreamId()
{
    while (true)
    {
        // Select a random unused stream ID
        uint32_t streamId = rand();
        if (streamId == 0)
        {
            continue;
        }
        if (mRxStreams.find(streamId) != mRxStreams.end())
        {
            continue;
        }
        if (mTxStreams.find(streamId) != mTxStreams.end())
        {
            continue;
        }
        return streamId;
    }
}


uint32_t VITA::setupRxStream(SampleType sampleType, uint8_t channelMask, uint32_t rxBufferSamples)
{
    if (channelMask == 0)
    {
        throw std::out_of_range("No channels selected");
    }

    for (auto& rxStream : mRxStreams)
    {
        if (rxStream.second.getChannelMask() == channelMask)
        {
            Logger::log(LOG_LEVEL_WARN, "RX stream already running");
            return mRxStreams.begin()->first;
        }
        else if ((rxStream.second.getChannelMask() & channelMask) != 0)
        {
            Logger::log(LOG_LEVEL_ERROR, "Some channels already in use");
            throw std::out_of_range("Some channels already in use");
        }
    }

    // The stream doesn't exist so go ahead and create it

    // Select a random stream ID
    auto streamId = getFreeStreamId();

    mRxStreams.try_emplace(streamId, sampleType, rxBufferSamples, channelMask);

    // tell the device
    CmdSetupStream css(DIR_RX, channelMask, mLocalSockAddr.sin_addr.s_addr, ntohs(mLocalSockAddr.sin_port));
    css.hdr.sequenceNumber = getControlMessageNextSequence();
    css.streamId = streamId;
    throwIfError(sendControlMessage(&css, sizeof(css), false));

    return streamId;
}

uint32_t VITA::setupTxStream(
    SampleType sampleType,
    uint8_t channelMask,
    uint32_t txBufferSamples,
    std::chrono::milliseconds txFifoDurationTarget,
    double txFifoLimit)
{
    if (channelMask == 0)
    {
        throw std::out_of_range("No channels selected");
    }

    for (auto& txStream : mTxStreams)
    {
        if (txStream.second.getChannelMask() == channelMask)
        {
            Logger::log(LOG_LEVEL_WARN, "TX stream already running");
            return mTxStreams.begin()->first;
        }
        else if ((txStream.second.getChannelMask() & channelMask) != 0)
        {
            Logger::log(LOG_LEVEL_ERROR, "Some channels already in use");
            throw std::out_of_range("Some channels already in use");
        }
    }

    // The stream doesn't exist so go ahead and create it

    // Select a random stream ID
    uint32_t streamId = getFreeStreamId();

    sockaddr_in sdrTxSockAddr = {};
    sdrTxSockAddr.sin_family = AF_INET;
    {
        Lock lock(mRxStatusMutex);
        sdrTxSockAddr.sin_addr.s_addr = mGmInfoPublic.general.txStreamIpAddr;
        sdrTxSockAddr.sin_port = htons(mGmInfoPublic.general.txStreamPort);
    }

    // Find the smallest FIFO for the selected channels
    uint32_t samplesCapacity = UINT32_MAX;
    for (size_t channel = 0; channel < mTxChannelInfo.size(); channel++)
    {
        if ((1 << channel) & channelMask)
        {
            samplesCapacity = std::min(samplesCapacity, mTxChannelInfo[channel].fifoCapacity);
        }
    }

    TimestampEpoch timestampEpoch;
    switch (mGmInfo.general.flags & GMINFO_FLAG_TIME_MASK)
    {
    case GMINFO_FLAG_TIME_UNK:
    default:
        timestampEpoch = TimestampEpoch::Unspecified;
        break;
    case GMINFO_FLAG_TIME_UTC:
        timestampEpoch = TimestampEpoch::TimeT;
        break;
    case GMINFO_FLAG_TIME_GPS:
        timestampEpoch = TimestampEpoch::GPS;
        break;
    }

    mTxStreams.try_emplace(
        streamId,
        streamId,
        sampleType,
        txBufferSamples,
        channelMask,
        samplesCapacity,
        txFifoDurationTarget,
        txFifoLimit,
        mSock,
        sdrTxSockAddr,
        timestampEpoch);

    // tell the device
    CmdSetupStream css(DIR_TX, channelMask);
    css.hdr.sequenceNumber = getControlMessageNextSequence();
    css.streamId = streamId;
    throwIfError(sendControlMessage(&css, sizeof(css), false));

    return streamId;
}

VITAErrors VITA::activateStream(uint32_t streamId, const TimestampNs timeNs, const size_t numElems)
{
    // Try receive streams first
    auto rxStreamIt = mRxStreams.find(streamId);
    if (rxStreamIt != mRxStreams.end())
    {
        auto& rxStream = rxStreamIt->second;

        if (timeNs || numElems)
        {
            return VErrUnsupported;
        }

        double sampleRate;
        {
            Lock lock(mRxStatusMutex);
            sampleRate = mGmStatusPublic.rxStatus[std::countr_zero(rxStream.getChannelMask())].samplingRateHz;
        }
        rxStream.setRxOptions(sampleRate);

        // tell the device to start
        CmdStartStream css(DIR_RX, 0);
        css.hdr.sequenceNumber = getControlMessageNextSequence();
        return resultToError(sendControlMessage(&css, sizeof(css), false));
    }

    // We didn't find a receive stream, how about a transmit stream?
    auto txStreamIt = mTxStreams.find(streamId);
    if (txStreamIt != mTxStreams.end())
    {
        auto& txStream = txStreamIt->second;

        double sampleRate;
        {
            Lock lock(mRxStatusMutex);
            sampleRate = mGmStatusPublic.txStatus[std::countr_zero(txStream.getChannelMask())].samplingRateHz;
        }
        txStream.setTxOptions(sampleRate);

        // tell the device to start [later]
        CmdStartStream css(DIR_TX, timeNs != 0);
        css.hdr.sequenceNumber = getControlMessageNextSequence();
        return resultToError(sendControlMessage(&css, sizeof(css), false));
    }

    // We didn't find a stream
    return VErrStream;
}

VITAErrors VITA::deactivateStream(uint32_t streamId, const TimestampNs timeNs)
{
    // Try receive streams first
    auto rxStreamIt = mRxStreams.find(streamId);
    if (rxStreamIt != mRxStreams.end())
    {
        if (timeNs)
        {
            return VErrUnsupported;
        }

        CmdStopStream css(DIR_RX);
        css.hdr.sequenceNumber = getControlMessageNextSequence();
        return resultToError(sendControlMessage(&css, sizeof(css), false));
    }

    // We didn't find a receive stream, how about a transmit stream?
    auto txStreamIt = mTxStreams.find(streamId);
    if (txStreamIt != mTxStreams.end())
    {
        if (timeNs)
        {
            return VErrUnsupported;
        }

        auto& txStream = txStreamIt->second;
        txStream.putShutdown();

        CmdStopStream css(DIR_TX);
        css.hdr.sequenceNumber = getControlMessageNextSequence();
        auto result = resultToError(sendControlMessage(&css, sizeof(css), false));

        return result;
    }

    // We didn't find a stream
    return VErrStream;
}

void VITA::closeStream(uint32_t streamId)
{
    // Try receive streams first
    auto rxStreamIt = mRxStreams.find(streamId);
    if (rxStreamIt != mRxStreams.end())
    {
        mTimestampNanosecondsLastPacket = 0;

        mRxStreams.erase(streamId);
        return;
    }

    // We didn't find a receive stream, how about a transmit stream?
    auto txStreamIt = mTxStreams.find(streamId);
    if (txStreamIt != mTxStreams.end())
    {
        mTxStreams.erase(streamId);
        return;
    }

    // We didn't find a stream. Nothing we can do here.
}

int VITA::readRxStream(
    uint32_t streamId,
    void* const* buffs,
    const size_t numElems,
    int& flags,
    TimestampNs& timestampNanoseconds,
    std::chrono::microseconds timeoutMicroseconds)
{
    auto rxStreamIt = mRxStreams.find(streamId);
    if (rxStreamIt == mRxStreams.end())
    {
        return VErrStream;
    }
    auto& rxStream = rxStreamIt->second;

    flags = 0;
    int32_t result = rxStream.get(
        buffs,
        numElems,
        timestampNanoseconds,
        timeoutMicroseconds);

    if (result == 0)
    {
        // Report timeout rather than zero samples, as zero confuses GNU Radio into thinking it has
        // actual data
        return VErrTimeout;
    }

    if (timestampNanoseconds)
    {
        flags |= VSFHasTime;
    }
    return result;
}

int VITA::writeTxStream(
    uint32_t streamId,
    const void* const* buffs,
    const size_t numElems,
    int& flags,
    const TimestampNs timestampNanoseconds,
    std::chrono::microseconds timeoutMicroseconds)
{
    auto txStreamIt = mTxStreams.find(streamId);
    if (txStreamIt == mTxStreams.end())
    {
        return VErrStream;
    }
    auto& txStream = txStreamIt->second;

    return txStream.put(
        buffs,
        numElems,
        (flags & VSFHasTime) ? timestampNanoseconds : 0,
        (flags & VSFEndBurst),
        timeoutMicroseconds);
}


int VITA::readStreamStatus(
    uint32_t streamId,
    uint8_t& chanMask,
    std::chrono::microseconds timeoutMicroseconds)
{
    // Try receive streams first
    auto rxStreamIt = mRxStreams.find(streamId);
    if (rxStreamIt != mRxStreams.end())
    {
        // Async status isn't supported for RX streams.
        return VITAErrors::VErrUnsupported;
    }

    // We didn't find a receive stream, how about a transmit stream?
    auto txStreamIt = mTxStreams.find(streamId);
    if (txStreamIt != mTxStreams.end())
    {
        return txStreamIt->second.getSdrErrors(chanMask, timeoutMicroseconds);
    }

    // We didn't find a stream.
    return VITAErrors::VErrStream;
}

RSP_ACK_RESULT VITA::sendControlMessage(const void* buf, uint32_t buflen, bool noResponse)
{
    if (noResponse)
    {
        // Fire and forget
        if (-1 == sendto(mSock, buf, buflen, 0, (sockaddr*)&mSdrSockAddr, sizeof(mSdrSockAddr)))
        {
            auto savedErrno = errno;
            throw std::system_error(savedErrno, std::generic_category(), "Error sending command");
        }

        return RSP_ACK_RESULT_NO_RESPONSE_EXPECTED;
    }
    else
    {
        // Send with retries
        std::unique_lock<decltype(mCommandMutex)> commandLock(mCommandMutex, std::defer_lock);
        std::unique_lock<decltype(mCommandResponseMutex)> commandResponseLock(mCommandResponseMutex, std::defer_lock);
        std::lock(commandLock, commandResponseLock);

        auto& hdr = *static_cast<const MsgHdr*>(buf);

        for (int i = 0; i < COMMAND_RETRIES; i++)
        {
            mCommandLastAck = {};
            if (-1 == sendto(mSock, buf, buflen, 0, (sockaddr*)&mSdrSockAddr, sizeof(mSdrSockAddr)))
            {
                auto savedErrno = errno;
                throw std::system_error(savedErrno, std::generic_category(), "Error sending command");
            }

            if (mCommandResponseSignal.wait_for(commandResponseLock, mCommandTimeout, [&]()
            {
                return mCommandLastAck.pktIdAck == hdr.pktId
                    && mCommandLastAck.sequenceNumberAck == hdr.sequenceNumber;
            }))
            {
                // Response received
                return mCommandLastAck.result;
            }
        }

        // Timeout
        return RSP_ACK_RESULT_TIMEOUT;
    }
}

void VITA::updateSampleRate(Direction dir, uint32_t channel, double sampleRate)
{
    CmdSetSRate cssr(dir, channel, sampleRate);
    cssr.hdr.sequenceNumber = getControlMessageNextSequence();
    VITA::throwIfError(sendControlMessage(&cssr, sizeof(cssr), false));

    uint8_t channelMask = (1 << channel);
    if (dir == DIR_RX)
    {
        {
            Lock lock(mRxStatusMutex);
            mGmStatusPublic.rxStatus[channel].samplingRateHz = sampleRate;
        }
        for (auto& rxStream : mRxStreams)
        {
            if (rxStream.second.getChannelMask() & channelMask)
            {
                rxStream.second.setRxOptions(sampleRate);
            }
        }
    }
    else // DIR_TX
    {
        {
            Lock lock(mRxStatusMutex);
            mGmStatusPublic.txStatus[channel].samplingRateHz = sampleRate;
        }
        for (auto& txStream : mTxStreams)
        {
            if (txStream.second.getChannelMask() & channelMask)
            {
                txStream.second.setTxOptions(sampleRate);
            }
        }
    }
}

uint8_t VITA::getControlMessageNextSequence()
{
    return ++mCommandLastSequence;
}


// we have a control message reply. This is usually a status
void VITA::decodeControlMessage(const in_pktinfo* pktInfo, const uint8_t* buf, const size_t buflen)
{
    MsgHdr hdr;
    std::copy_n(buf, sizeof(hdr), reinterpret_cast<uint8_t*>(&hdr));
    switch (hdr.pktId)
    {
    case IND_STATUS:
    {
        Lock lock(mRxStatusMutex);

        IndStatus ind = {};
        // Copy buf into ind and then into mGmStatus
        std::copy_n(buf, std::min(buflen, sizeof(ind)), reinterpret_cast<uint8_t*>(&ind));
        mGmStatus = ind.status;

        for (auto& txStream : mTxStreams)
        {
            uint32_t fifoSpace = UINT32_MAX;
            uint8_t sdrOverflowMask = 0;
            uint8_t sdrUnderflowMask = 0;
            bool txOn = false;

            for (auto channelId = 0; channelId < mGmInfo.general.numTxChannels; channelId++)
            {
                const auto channelMask = 1 << channelId;
                if (!(txStream.second.getChannelMask() & channelMask))
                {
                    continue; // This stream doesn't contain this channel
                }

                // Use the smallest FIFO estimate of all channels
                fifoSpace = std::min(fifoSpace, mGmStatus.txStatus[channelId].fifoSpace);

                txOn = txOn || ((mGmStatus.txStatus[channelId].flags & GMTXF_TX_MASK) == GMTXF_TX_ON);

                if (mGmStatus.txStatus[channelId].flags & GMTXF_OVERFLOW)
                {
                    sdrOverflowMask |= channelMask;
                }
                if (mGmStatus.txStatus[channelId].flags & GMTXF_UNDERFLOW)
                {
                    sdrUnderflowMask |= channelMask;
                }
            }

            txStream.second.setEstimate(
                fifoSpace,
                txOn);
            if (sdrOverflowMask)
            {
                txStream.second.setSdrOverflow(sdrOverflowMask);
            }
            if (sdrUnderflowMask)
            {
                txStream.second.setSdrUnderflow(sdrUnderflowMask);
            }
        }

        mGmStatusWrCounter++;
        break;
    }
    case RSP_INFO:
    {
        Lock lock(mRxStatusMutex);

        RspInfo rsp = {};
        // Copy buf into rsp
        std::copy_n(buf, std::min(buflen, sizeof(rsp)), reinterpret_cast<uint8_t*>(&rsp));

        if (pktInfo != nullptr && !mLocalAddrOverride)
        {
            // We bound our socket to 0.0.0.0, so capture the address we received the SDR's info
            // reply on so we know what IP address to tell it to use for data
            mLocalSockAddr.sin_addr = pktInfo->ipi_addr;
        }

        mGmInfo.general = rsp.info;

        mRxChannelInfo.clear();
        mRxChannelInfo.resize(rsp.info.numRxChannels);
        mTxChannelInfo.clear();
        mTxChannelInfo.resize(rsp.info.numTxChannels);

        mGmInfoWrCounter++;
        break;
    }
    case RSP_CHAN_INFO:
    {
        Lock lock(mRxStatusMutex);

        RspChanInfo rsp = {};
        // Copy buf into rsp
        std::copy_n(buf, std::min(buflen, sizeof(rsp)), reinterpret_cast<uint8_t*>(&rsp));

        if (rsp.dir == DIR_TX)
        {
            if (rsp.ch < mTxChannelInfo.size())
            {
                auto& txChannelInfo = mTxChannelInfo[rsp.ch];
                txChannelInfo.frequencyMinMax = std::make_pair(rsp.minFrequencyHz, rsp.maxFrequencyHz);
                txChannelInfo.bandwidthMinMax = std::make_pair(rsp.minBandwidthHz, rsp.maxBandwidthHz);
                txChannelInfo.sampleRateMinMax = std::make_pair(rsp.minSamplingRateHz, rsp.maxSamplingRateHz);
                txChannelInfo.gainMinMax = std::make_pair(rsp.minGaindB, rsp.maxGaindB);
                txChannelInfo.upconverterRatioMinMax = std::make_pair(1, rsp.maxDcRatio);
                txChannelInfo.fifoCapacity = rsp.fifoCapacity;
            }
        }
        else
        {
            if (rsp.ch < mRxChannelInfo.size())
            {
                auto& rxChannelInfo = mRxChannelInfo[rsp.ch];
                rxChannelInfo.frequencyMinMax = std::make_pair(rsp.minFrequencyHz, rsp.maxFrequencyHz);
                rxChannelInfo.bandwidthMinMax = std::make_pair(rsp.minBandwidthHz, rsp.maxBandwidthHz);
                rxChannelInfo.sampleRateMinMax = std::make_pair(rsp.minSamplingRateHz, rsp.maxSamplingRateHz);
                rxChannelInfo.gainMinMax = std::make_pair(rsp.minGaindB, rsp.maxGaindB);
                rxChannelInfo.downconverterRatioMinMax = std::make_pair(1, rsp.maxDcRatio);
            }
        }

        mGmInfoWrCounter++;
        break;
    }
    case RSP_GPIO:
    {
        Lock commandResponseLock(mCommandResponseMutex);

        //  Save GPIO response. Zero mCommandLastGpio and copy buf to it
        std::fill_n(reinterpret_cast<uint8_t*>(&mCommandLastGpio), sizeof(mCommandLastGpio), 0U);
        std::copy_n(buf, std::min(buflen, sizeof(mCommandLastGpio)), reinterpret_cast<uint8_t*>(&mCommandLastGpio));

        // Invent a successful ACK to unblock sendControlMessage()
        mCommandLastAck = RspAck();
        mCommandLastAck.pktIdAck = RSP_GPIO;
        mCommandLastAck.sequenceNumberAck = mCommandLastGpio.sequenceNumberAck;
        mCommandLastAck.result = RSP_ACK_RESULT_OK;

        mCommandResponseSignal.notify_all();
        break;
    }
    case RSP_NAK:
        // log an error in some way
        Logger::log(LOG_LEVEL_ERROR, "Received NAK");
        break;
    case RSP_ACK:
    {
        Lock commandResponseLock(mCommandResponseMutex);

        // Zero mCommandLastAck and copy buf into it
        std::fill_n(reinterpret_cast<uint8_t*>(&mCommandLastAck), sizeof(mCommandLastAck), 0U);
        std::copy_n(buf, std::min(buflen, sizeof(mCommandLastAck)), reinterpret_cast<uint8_t*>(&mCommandLastAck));

        mCommandResponseSignal.notify_all();
        break;
    }
    default:
        // It's garbage. Log another error in some way
        Logger::logf(LOG_LEVEL_ERROR, "Discarded unknown control packet %u", hdr.pktId);
        break;
    }
}

void VITA::statusThread()
{
    while (true)
    {
        // Wait until it's time to send a keepalive, checking for shutdown.
        bool running;
        {
            std::unique_lock<decltype(mStatusRunningMutex)> runningLock(mStatusRunningMutex);
            mStatusRunningCV.wait_for(runningLock, mKeepaliveInterval, [&]
            {
                // End wait early if shutdown is signalled
                return !mStatusRunning;
            });
            running = mStatusRunning;
        }
        if (!running)
        {
            break;
        }

        // Send main keepalive
        CmdGetStatus cgs(mStatusInterval);
        cgs.hdr.sequenceNumber = getControlMessageNextSequence();
        sendControlMessage(&cgs, sizeof(cgs), true);

        if (!mRxStreams.empty())
        {
            // Send RX stream keepalive
            CmdStreamPing streamPing(DIR_RX);
            streamPing.hdr.sequenceNumber = getControlMessageNextSequence();
            sendControlMessage(&streamPing, sizeof(streamPing), true);
        }

        if (!mTxStreams.empty())
        {
            // Send TX stream keepalive
            CmdStreamPing streamPing(DIR_TX);
            streamPing.hdr.sequenceNumber = getControlMessageNextSequence();
            sendControlMessage(&streamPing, sizeof(streamPing), true);
        }
    }
}

// this runs in a separate thread, shared across the control interface and all streams for one device.
void VITA::rxThread()
{
    constexpr size_t rxBufSize = 1500; // Maximum Ethernet payload size

    while (mRxRunning)
    {
        sockaddr senderAddr = {};

        uint8_t rxBuf[rxBufSize] = {};
        MsgHdr* msgHdr = (MsgHdr*)rxBuf;

        iovec rxVec = {};
        rxVec.iov_base = rxBuf;
        rxVec.iov_len = sizeof(rxBuf);
        uint8_t rxControlBuf[CMSG_SPACE(sizeof(in_pktinfo))] = {};
        msghdr rxMsg = {};
        rxMsg.msg_name = &senderAddr;
        rxMsg.msg_namelen = sizeof(senderAddr);
        rxMsg.msg_iov = &rxVec;
        rxMsg.msg_iovlen = 1;
        rxMsg.msg_control = &rxControlBuf;
        rxMsg.msg_controllen = sizeof(rxControlBuf);
        
        pollfd pollSock = {};
        pollSock.fd = mSock;
        pollSock.events = POLLIN;
        auto pollResult = poll(&pollSock, 1, 100);
        if (pollResult > 0)
        {
            // A fd was signalled, which must be our socket as that's the only fd

            if (pollSock.revents & POLLIN)
            {
                // Data is available, consume it

                auto r = recvmsg(mSock, &rxMsg, 0);
                if (r <= 0)
                {
                    continue;
                }

                auto rxLen = (size_t)r;
                if (rxLen >= sizeof(*msgHdr) && msgHdr->magic == GmHdrMagic)
                {
                    if (msgHdr->protocolVersionMajor == CurrentProtocolVersionMajor)
                    {
                        // Looks like a control message

                        cmsghdr* rxControl = CMSG_FIRSTHDR(&rxMsg);
                        in_pktinfo* rxInfo = nullptr;
                        if (rxControl != nullptr && rxControl->cmsg_level == IPPROTO_IP && rxControl->cmsg_type == IP_PKTINFO)
                        {
                            rxInfo = (in_pktinfo*)CMSG_DATA(rxControl);
                        }
                        decodeControlMessage(rxInfo, rxBuf, rxLen);
                    }
                    else
                    {
                        Logger::logf(LOG_LEVEL_WARN, "Discarded control message with incompatible version %u.%u", msgHdr->protocolVersionMajor, msgHdr->protocolVersionMinor);
                    }
                }
                else if (rxLen >= 12)
                {
                    // Probably a VITA49 packet. It must have at least:
                    //  VITA49 header (4 bytes)
                    //  Stream ID (4 bytes)
                    //  One data sample (2x2 bytes)

                    // VITA49 is all big-endian
                    const v49Word* v49Buf = (const v49Word*)rxBuf;
                    const v49DataHeader headerWord = ntohl(v49Buf[0]);
                    if ((headerWord & V49_DATA_HEADER_PACKET_TYPE) != V49_PACKET_TYPE_IF_DATA_STREAM_ID)
                    {
                        Logger::log(LOG_LEVEL_WARN, "Discarded unknown VITA packet");
                        continue;
                    }

                    uint16_t pktWords = (headerWord & V49_DATA_HEADER_PACKET_SIZE)
                        >> V49_DATA_HEADER_PACKET_SIZE_SHIFT;
                    if (pktWords > (rxLen * sizeof(v49Word)))
                    {
                        Logger::log(LOG_LEVEL_WARN, "Discarded truncated VITA packet");
                        continue;
                    }

                    uint8_t pktNum = (headerWord & V49_DATA_HEADER_PACKET_COUNT)
                        >> V49_DATA_HEADER_PACKET_COUNT_SHIFT;

                    uint16_t pktDataOffset = V49_DATA_HEADER_WORDS;

                    // Check stream ID
                    if (pktWords < pktDataOffset + V49_STREAM_ID_WORDS)
                    {
                        Logger::log(LOG_LEVEL_WARN, "Discarded VITA packet with missing stream ID");
                        continue;
                    }
                    v49StreamId streamId = htonl(v49Buf[pktDataOffset]);
                    auto rxStreamIt = mRxStreams.find(streamId);
                    if (rxStreamIt == mRxStreams.end())
                    {
                        Logger::logf(LOG_LEVEL_WARN, "Discarded VITA packet for unknown stream %u", streamId);
                        continue;
                    }
                    auto& rxStream = rxStreamIt->second;
                    pktDataOffset += V49_STREAM_ID_WORDS;

                    // Check for class identifier
                    if (headerWord & V49_DATA_HEADER_CLASS)
                    {
                        if (pktWords < pktDataOffset + V49_CLASS_ID_WORDS)
                        {
                            Logger::log(LOG_LEVEL_WARN, "Discarded VITA packet with class identifier set but missing");
                            continue;
                        }
                        pktDataOffset += V49_CLASS_ID_WORDS;
                    }

                    // Check for timestamps
                    v49TimestampInteger timestampSeconds = 0;
                    if ((headerWord & V49_DATA_HEADER_TSI) != V49_TSI_NONE)
                    {
                        if (pktWords < pktDataOffset + V49_TIMESTAMP_INTEGER_WORDS)
                        {
                            Logger::log(LOG_LEVEL_WARN, "Discarded VITA packet with TSI set but missing");
                            continue;
                        }
                        timestampSeconds = ntohl(v49Buf[pktDataOffset]);
                        pktDataOffset += V49_TIMESTAMP_INTEGER_WORDS;
                    }
                    v49TimestampFraction timestampPicoseconds = 0;
                    if ((headerWord & V49_DATA_HEADER_TSF) != V49_TSF_NONE)
                    {
                        if (pktWords < pktDataOffset + V49_TIMESTAMP_FRACTION_WORDS)
                        {
                            Logger::log(LOG_LEVEL_WARN, "Discarded VITA packet with TSF set but missing");
                            continue;
                        }
                        timestampPicoseconds =
                            ((v49TimestampFraction)ntohl(v49Buf[pktDataOffset]) << 32) |
                            ((v49TimestampFraction)ntohl(v49Buf[pktDataOffset+1]));
                        pktDataOffset += V49_TIMESTAMP_FRACTION_WORDS;
                    }

                    mTimestampNanosecondsLastPacket =
                        ((uint64_t)timestampSeconds * (uint32_t)1e9)
                        + (timestampPicoseconds / (uint32_t)1e3);

                    // Check for trailer
                    uint16_t pktDataWords = pktWords - pktDataOffset;
                    if (headerWord & V49_DATA_HEADER_TRAILER)
                    {
                        if (pktDataWords < V49_TRAILER_WORDS)
                        {
                            Logger::log(LOG_LEVEL_WARN, "Discarded VITA packet with trailer set but missing");
                            continue;
                        }
                        pktDataWords -= V49_TRAILER_WORDS;
                    }

                    // Process data
                    if (pktDataWords == 0)
                    {
                        Logger::log(LOG_LEVEL_WARN, "Discarded empty VITA packet");
                        continue;
                    }
                    rxStream.rxPacket((const SampleI16*)&v49Buf[pktDataOffset], pktNum, pktDataWords, timestampSeconds, timestampPicoseconds);
                }
                else
                {
                    Logger::log(LOG_LEVEL_WARN, "Discarded unknown packet");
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
                // Keep polling as the socket is still valid and there may be more data
            }

            if (pollSock.revents & (POLLHUP | POLLNVAL))
            {
                // Socket is disconnected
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
                // Error occurred, give up
                Logger::logf(LOG_LEVEL_ERROR, "Error polling VITA socket: %s", std::generic_category().message(savedErrno).c_str());
                break;
            }
        }
    }
}


// this runs in a separate thread for each stream


const VITA::GmInfo* VITA::getGmInfo()
{
    if (mGmInfoRdCounter != mGmInfoWrCounter)
    {
        Lock lock(mRxStatusMutex);
        mGmInfoPublic = mGmInfo;
        mGmInfoRdCounter = mGmInfoWrCounter;
    }
    return &mGmInfoPublic;
}

const GmStatus* VITA::getGmStatus()
{
    if (mGmStatusRdCounter != mGmStatusWrCounter)
    {
        Lock lock(mRxStatusMutex);
        mGmStatusPublic = mGmStatus;
        mGmStatusRdCounter = mGmStatusWrCounter;
    }
    return &mGmStatusPublic;
}

uint64_t VITA::getSdrTime()
{
    // Transfer status if needed
    getGmStatus();

    if (mGmStatusPublic.timestampNanoseconds != 0)
    {
        return mGmStatusPublic.timestampNanoseconds;
    }
    else
    {
        // This SDR doesn't report time in status packets so instead report from the RX stream
        return mTimestampNanosecondsLastPacket;
    }
}

const RspGpio* VITA::getRspGpio()
{
    return &mCommandLastGpio;
}

const VITA::RxChannelInfo& VITA::getRxChannelInfo(size_t channel) const
{
    return mRxChannelInfo.at(channel);
}

const VITA::TxChannelInfo& VITA::getTxChannelInfo(size_t channel) const
{
    return mTxChannelInfo.at(channel);
}

std::vector<std::string> VITA::scanForGuardsman(
    const std::string& probeIpAddr,
    uint16_t probePort,
    std::string localIpAddr,
    uint16_t localPort,
    std::chrono::seconds timeout)
{
    // Convert addresses to native types
    sockaddr_in probeSockAddr = {};
    probeSockAddr.sin_family = AF_INET;
    if (!inet_aton(probeIpAddr.c_str(), &probeSockAddr.sin_addr))
    {
        throw std::logic_error("Invalid address");
    }
    probeSockAddr.sin_port = htons(probePort);

    sockaddr_in localSockAddr = {};
    localSockAddr.sin_family = AF_INET;
    if (!inet_aton(localIpAddr.c_str(), &localSockAddr.sin_addr))
    {
        throw std::logic_error("Invalid local address");
    }
    localSockAddr.sin_port = htons(localPort);

    std::set<std::string> devices;

    int sock;
    Logger::logf(LOG_LEVEL_INFO, "Probing IP Address %s port %u", probeIpAddr.c_str(), probePort);
    if (-1 == (sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)))
    {
        auto savedErrno = errno;
        throw std::system_error(savedErrno, std::generic_category(), "Failed to create socket");
    }

    int broadcastFlag = 1;
    if (0 != setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcastFlag, sizeof(broadcastFlag)))
    {
        auto savedErrno = errno;
        Logger::logf(LOG_LEVEL_WARN, "Set broadcast flag failed: %s", std::generic_category().message(savedErrno).c_str());
    }

    if (0 != bind(sock, (sockaddr*)&localSockAddr, sizeof(localSockAddr)))
    {
        auto savedErrno = errno;
        close(sock);
        throw std::system_error(savedErrno, std::generic_category(), "Failed to bind socket");
    }

    constexpr int MAX_ATTEMPTS = 3;
    for (int attempt = 0; attempt < MAX_ATTEMPTS; attempt++)
    {
        Logger::log(LOG_LEVEL_TRACE, ".");

        CmdGetInfo cgi;
        if (0 > sendto(sock, &cgi, sizeof(cgi), 0, (sockaddr*)&probeSockAddr, sizeof(probeSockAddr)))
        {
            auto savedErrno = errno;
            close(sock);
            throw std::system_error(savedErrno, std::generic_category(), "Failed to send probe");
        }

        // and wait a couple of seconds for all the potential replies
        auto timeoutAt = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < timeoutAt)
        {
            pollfd pollSock = {};
            pollSock.fd = sock;
            pollSock.events = POLLIN;

            auto pollResult = poll(
                &pollSock,
                1,
                std::max<int>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(timeoutAt - std::chrono::steady_clock::now()).count(),
                    0) // Ensure timeout is non-negative
                );
            if (pollResult > 0)
            {
                // A fd was signalled, which must be our socket as that's the only fd

                if (pollSock.revents & POLLIN)
                {
                    sockaddr_in sdrSockAddr = {};
                    socklen_t sdrSockAddrLen = sizeof(sdrSockAddr);
                    uint8_t rxBuf[100];
                    auto r = recvfrom(sock, (char*)rxBuf, sizeof(rxBuf), 0, (sockaddr*)&sdrSockAddr, &sdrSockAddrLen);
                    if (r > 0)
                    {
                        std::string sdrIpAddr = inet_ntoa(sdrSockAddr.sin_addr);
                        devices.insert(sdrIpAddr);

                        if (sdrIpAddr == probeIpAddr)
                        {
                            // We got an exact match for the address we're probing so return
                            // immediately
                            attempt = MAX_ATTEMPTS; // will exit outer for loop
                            break; // exit inner while loop
                        }
                    }
                }

                if (pollSock.revents & POLLERR)
                {
                    // An asynchronous socket error occurred
                    int sockErrno = {};
                    socklen_t sockErrnoLen = sizeof(sockErrno);
                    if (0 == getsockopt(sock, SOL_SOCKET, SO_ERROR, &sockErrno, &sockErrnoLen))
                    {
                        Logger::logf(LOG_LEVEL_WARN, "Probe socket error detected: %s", std::generic_category().message(sockErrno).c_str());
                    }
                    else
                    {
                        auto savedErrno = errno;
                        Logger::logf(LOG_LEVEL_WARN, "Error reading probe socket error: %s", std::generic_category().message(savedErrno).c_str());
                    }
                    // Keep polling as the socket is still valid and there may be more data
                }

                if (pollSock.revents & (POLLHUP | POLLNVAL))
                {
                    // Socket is disconnected
                    attempt = MAX_ATTEMPTS; // will exit outer for loop
                    break;
                }
            }
            else if (pollResult == 0)
            {
                // Timeout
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
                    // Error occurred, give up
                    Logger::logf(LOG_LEVEL_ERROR, "Error polling probe socket: %s", std::generic_category().message(savedErrno).c_str());
                    attempt = MAX_ATTEMPTS; // will exit outer for loop
                    break;
                }
            }
        }
    }

    close(sock);

    return std::vector<std::string>(devices.begin(), devices.end());
}
