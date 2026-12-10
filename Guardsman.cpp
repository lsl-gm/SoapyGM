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

#include "Guardsman.h"

#include "SoapyLogger.h"
#include <SoapySDR/Formats.hpp>
#include <SoapySDR/Registry.hpp>


using namespace std::chrono_literals;


/***********************************************************************
 * Find available devices
 **********************************************************************/
SoapySDR::KwargsList Guardsman::findGuardsman(const SoapySDR::Kwargs &args)
{
    // Select logging via the Soapy API
    Logger::impl = std::make_unique<SoapyLogger>();

    // Parse parameters
    std::string probeIpAddr = "255.255.255.255"; // Default to local broadcast
    {
        const auto probeIpAddrIt = args.find(kArgIpAddr);
        if (probeIpAddrIt != args.end())
        {
            probeIpAddr = probeIpAddrIt->second;
        }
    }

    uint16_t probePort = VITA::SDR_PORT;
    const auto probePortIt = args.find(kArgPort);
    if (probePortIt != args.end())
    {
        probePort = SoapySDR::StringToSetting<decltype(probePort)>(probePortIt->second);
    }

    std::string localIpAddr = VITA::LOCAL_IP_ADDR;
    const auto localIpAddrIt = args.find(kArgLocalIpPort);
    if (localIpAddrIt != args.end())
    {
        localIpAddr = localIpAddrIt->second;
    }

    uint16_t localPort = VITA::LOCAL_PORT;
    const auto localPortIt = args.find(kArgLocalPort);
    if (localPortIt != args.end())
    {
        localPort = SoapySDR::StringToSetting<decltype(localPort)>(localPortIt->second);
    }

    auto timeout = VITA::COMMAND_TIMEOUT;
    const auto timeoutIt = args.find(kArgTimeout);
    if (timeoutIt != args.end())
    {
        timeout = decltype(timeout)(SoapySDR::StringToSetting<decltype(timeout)::rep>(timeoutIt->second));
    }

    SoapySDR::KwargsList connectionDetails;
    std::vector<std::string> ipList = VITA::scanForGuardsman(
        probeIpAddr,
        probePort,
        localIpAddr,
        localPort,
        timeout);
    for (const auto& s : ipList)
    {
        SoapySDR::Kwargs ka;
        ka[kArgIpAddr] = s;

        // If any custom params were supplied then add those to the device connection params
        if (probePortIt != args.end())
        {
            ka[kArgPort] = probePortIt->second;
        }
        if (localIpAddrIt != args.end())
        {
            ka[kArgLocalIpPort] = localIpAddrIt->second;
        }
        if (localPortIt != args.end())
        {
            ka[kArgLocalPort] = localPortIt->second;
        }
        if (timeoutIt != args.end())
        {
            ka[kArgTimeout] = timeoutIt->second;
        }
        connectionDetails.push_back(ka);
    }

    return connectionDetails;
}

/***********************************************************************
 * Make device instance
 **********************************************************************/
SoapySDR::Device* Guardsman::makeGuardsman(const SoapySDR::Kwargs &args)
{
    // Select logging via the Soapy API
    Logger::impl = std::make_unique<SoapyLogger>();

    // Parameter parsing is handled by the constructor
    return new Guardsman(args);
}

/***********************************************************************
 * Registration
 **********************************************************************/
static SoapySDR::Registry registerGuardsman(
    Guardsman::DRIVER_NAME,
    &Guardsman::findGuardsman,
    &Guardsman::makeGuardsman,
    SOAPY_SDR_ABI_VERSION);

Guardsman::Guardsman(const SoapySDR::Kwargs& args)
{
    // Parse settings
    std::string sdrIpAddr = args.at(kArgIpAddr);

    uint16_t sdrPort = VITA::SDR_PORT;
    {
        auto sdrPortIt = args.find(kArgPort);
        if (sdrPortIt != args.end())
        {
            sdrPort = SoapySDR::StringToSetting<decltype(sdrPort)>(sdrPortIt->second);
        }
    }

    int rcvbuf = VITA::RCVBUF;
    {
        auto rcvbufIt = args.find(kArgRcvBuf);
        if (rcvbufIt != args.end())
        {
            rcvbuf = SoapySDR::StringToSetting<decltype(rcvbuf)>(rcvbufIt->second);
        }
    }

    std::string localIpAddr = VITA::LOCAL_IP_ADDR;
    {
        auto localIpAddrIt = args.find(kArgLocalIpPort);
        if (localIpAddrIt != args.end())
        {
            localIpAddr = localIpAddrIt->second;
        }
    }

    uint16_t localPort = VITA::LOCAL_PORT;
    {
        auto localPortIt = args.find(kArgLocalPort);
        if (localPortIt != args.end())
        {
            localPort = SoapySDR::StringToSetting<decltype(localPort)>(localPortIt->second);
        }
    }

    auto timeout = VITA::COMMAND_TIMEOUT;
    {
        const auto timeoutIt = args.find(kArgTimeout);
        if (timeoutIt != args.end())
        {
            timeout = decltype(timeout)(SoapySDR::StringToSetting<decltype(timeout)::rep>(timeoutIt->second));
        }
    }

    auto statusInterval = VITA::STATUS_INTERVAL;
    {
        const auto statusIntervalIt = args.find(kArgStatusInterval);
        if (statusIntervalIt != args.end())
        {
            statusInterval = decltype(statusInterval)(SoapySDR::StringToSetting<decltype(statusInterval)::rep>(statusIntervalIt->second));
        }
    }

    auto keepaliveInterval = VITA::KEEPALIVE_INTERVAL;
    {
        const auto keepaliveIntervalIt = args.find(kArgKeepaliveInterval);
        if (keepaliveIntervalIt != args.end())
        {
            keepaliveInterval = decltype(keepaliveInterval)(SoapySDR::StringToSetting<decltype(keepaliveInterval)::rep>(keepaliveIntervalIt->second));
        }
    }

    mVitaIf = std::make_unique<VITA>(
        sdrIpAddr,
        sdrPort,
        localIpAddr,
        localPort,
        timeout,
        statusInterval,
        keepaliveInterval,
        rcvbuf);

    // We need the main Info message and all the subsequent ChannelInfo messages
    const VITA::GmInfo* gmi;
    uint32_t fails = 0;
    CmdGetInfo cgi;    
    while (fails < 25)     // 1.25s timeout. It should be much quicker than this
    {
        if ((fails++ & 0xF) == 0)      // every 80ms
        {
            mVitaIf->sendControlMessage(&cgi, sizeof(cgi), true);
        }
        std::this_thread::sleep_for(50ms);
        gmi = mVitaIf->getGmInfo();
        if (*gmi->general.hwName)
        {
            break;      // we have something
        }
    }
    if (!*gmi->general.hwName)
    {
        throw std::runtime_error("GM failed to respond");
    }
    Logger::log(LOG_LEVEL_INFO, "GM info received");

    // now we assume that comms is up and running so shouldn't need the retries
    for (auto channel = 0; channel < gmi->general.numRxChannels; channel++)
    {
        CmdGetChanInfo cgci(DIR_RX, channel);
        mVitaIf->sendControlMessage(&cgci, sizeof(cgci), true);
    }
    for (auto channel = 0; channel < gmi->general.numTxChannels; channel++)
    {
        CmdGetChanInfo cgci(DIR_TX, channel);
        mVitaIf->sendControlMessage(&cgci, sizeof(cgci), true);
    }

    // and check for the responses
    uint32_t rxMask = (1 << gmi->general.numRxChannels) - 1;
    uint32_t txMask = (1 << gmi->general.numTxChannels) - 1;    // so a 1 bit for every channel that should exist
    fails = 0;
    while (txMask || rxMask)
    {
        std::this_thread::sleep_for(50ms);        
        for (uint8_t ch = 0; txMask && ch < gmi->general.numTxChannels; ch++)
        {
            if (mVitaIf->getTxChannelInfo(ch).frequencyMinMax.first)     // is 0 until initialised
            {
                txMask &= ~(1 << ch);
            }
        }
        for (uint8_t ch = 0; rxMask && ch < gmi->general.numRxChannels; ch++)
        {
            if (mVitaIf->getRxChannelInfo(ch).frequencyMinMax.first)
            {
                rxMask &= ~(1 << ch);
            }
        }
        if (++fails > 50)
        {
            throw std::runtime_error("Failed to get channel info");
        }
    }
    Logger::log(LOG_LEVEL_INFO, "GM channels received");

    // and kick off the regular status reporting. 
    CmdGetStatus cgs(statusInterval);
    cgs.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
    VITA::throwIfError(mVitaIf->sendControlMessage(&cgs, sizeof(cgs), false));

    Logger::log(LOG_LEVEL_NOTICE, "GM connected");
}

Guardsman::~Guardsman()
{
    // Connection shutdown is handled by VITA destructor
}

std::string Guardsman::getDriverKey(void) const
{
    return DRIVER_NAME;
}

std::string Guardsman::getHardwareKey(void) const
{
    const VITA::GmInfo* gmi = mVitaIf->getGmInfo();    
    return gmi->general.hwName;
}

SoapySDR::Kwargs Guardsman::getHardwareInfo(void) const
{
    const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
    SoapySDR::Kwargs hwi;
    hwi["HW name"] = gmi->general.hwName;
    hwi["HW ver"] = gmi->general.hwVer;
    hwi["FW ver"] = gmi->general.fwVer;
    hwi["serial"] = std::to_string(gmi->general.hwSn);      // this seems to be the one standard Soapy thing it expects
    hwi["App sw ver"] = gmi->general.appVer;
    hwi["App fw ver"] = gmi->general.appFwVer;
    return hwi;
}

size_t Guardsman::getNumChannels(const int direction) const
{
    const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
    size_t n = (direction == SOAPY_SDR_RX) ? gmi->general.numRxChannels : gmi->general.numTxChannels;
    return n;
}

bool Guardsman::getFullDuplex(const int direction, const size_t channel) const
{
    (void)direction;
    (void)channel;

    // FUTURE: update when TX support is added
    return false; // This version only supports RX
}

std::vector<std::string> Guardsman::getStreamFormats(const int direction, const size_t channel) const
{
    std::vector<std::string> v{};
    if (checkChNum(direction, channel))
    {
        v.push_back(SOAPY_SDR_CS16);
        v.push_back(SOAPY_SDR_CF32);
    }
    return v;
}

std::string Guardsman::getNativeStreamFormat(const int direction, const size_t channel, double& fullScale) const
{
    (void)direction; (void)channel;
    fullScale = 32768.0;    // arguably this depends on downconverter
    return SOAPY_SDR_CS16;
}

SoapySDR::ArgInfoList Guardsman::getStreamArgsInfo(const int direction, const size_t channel) const
{
    SoapySDR::ArgInfoList args{};
    SoapySDR::ArgInfo arg{};

    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    if (direction == SOAPY_SDR_TX)
    {
        arg = {};
        arg.key = kTxStreamArgTxSampleBuffer;
        arg.value = SoapySDR::SettingToString(kTxStreamArgTxSampleBufferDefault);
        arg.name = "TX stream buffer size";
        arg.description = "The size of the local transmit buffer for each channel, in samples";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.units = "samples";
        arg.description = "This controls the buffer size within this driver.";
        args.push_back(arg);

        arg = {};
        arg.key = kTxStreamArgTxFifoDurationTarget;
        arg.value = SoapySDR::SettingToString(kTxStreamArgTxFifoDurationTargetDefault);
        arg.name = "Target SDR TX FIFO utilisation, in milliseconds";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.units = "milliseconds";
        arg.description = "The driver will aim to keep this much data buffered in the SDR's FIFO. This should be at least twice the status update interval (by default 100ms) to ensure the FIFO does not underflow on timed transmissions.";
        args.push_back(arg);

        arg = {};
        arg.key = kTxStreamArgTxFifoLimit;
        arg.value = SoapySDR::SettingToString(kTxStreamArgTxFifoLimitDefault);
        arg.name = "Maximum SDR TX FIFO utilisation, as a percentage of the FIFO size (1.0 = 100%)";
        arg.type = SoapySDR::ArgInfo::FLOAT;
        arg.range = SoapySDR::Range(0.0, 1.0);
        arg.units = "percentage";
        arg.description = "The driver will aim to use no more than this proportion of the SDR's TX FIFO. This should not be too close to 100% otherwise the TX FIFO may overflow.";
        args.push_back(arg);
    }
    else
    {
        arg = {};
        arg.key = kRxStreamArgRxSampleBuffer;
        arg.value = SoapySDR::SettingToString(kRxStreamArgRxSampleBufferDefault);
        arg.name = "RX stream buffer size";
        arg.description = "The size of the local receive buffer for each channel, in samples";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.units = "samples";
        arg.description = "This controls the buffer size within this driver.";
        args.push_back(arg);
    }

    return args;
}

SoapySDR::Stream* Guardsman::setupStream(const int direction, const std::string& format, const std::vector<size_t>& channels, const SoapySDR::Kwargs& args)
{
    SoapySDR::Stream* s = nullptr;

    SampleType sampleType{};
    if (format == SOAPY_SDR_CS16)
    {
        sampleType = SampleType::CS16;
    }
    else if (format == SOAPY_SDR_CF32)
    {
        sampleType = SampleType::CF32;
    }
    else
    {
        Logger::logf(LOG_LEVEL_ERROR, "Unsupported format %s", format.c_str());
        return nullptr;
    }

    // Check requested channels actually exist
    uint8_t channelMask = 0;
    for (auto& channel : channels)
    {
        if (!checkChNum(direction, channel))
        {
            Logger::logf(LOG_LEVEL_ERROR, "Channel %zu doesn't exist", channels[0]);
            return nullptr;
        }
        channelMask = channelMask | (1 << channel);
    }

    // Prepare for streaming
    if (direction == SOAPY_SDR_RX)
    {
        uint32_t rxStreamBufferSize = kRxStreamArgRxSampleBufferDefault;
        auto rxStreamBufferSizeIt = args.find(kRxStreamArgRxSampleBuffer);
        if (rxStreamBufferSizeIt != args.end())
        {
            rxStreamBufferSize = SoapySDR::StringToSetting<decltype(rxStreamBufferSize)>(rxStreamBufferSizeIt->second);
        }

        s = reinterpret_cast<SoapySDR::Stream*>(mVitaIf->setupRxStream(sampleType, channelMask, rxStreamBufferSize));

        Logger::log(LOG_LEVEL_NOTICE, "RX stream initialised");
    }
    else
    {
        uint32_t txSampleBuffer = kTxStreamArgTxSampleBufferDefault;
        auto txSampleBufferIt = args.find(kTxStreamArgTxSampleBuffer);
        if (txSampleBufferIt != args.end())
        {
            txSampleBuffer = SoapySDR::StringToSetting<decltype(txSampleBuffer)>(txSampleBufferIt->second);
        }

        auto txFifoDurationTarget = std::chrono::milliseconds(kTxStreamArgTxFifoDurationTargetDefault);
        auto txFifoDurationTargetIt = args.find(kTxStreamArgTxFifoDurationTarget);
        if (txFifoDurationTargetIt != args.end())
        {
            txFifoDurationTarget = decltype(txFifoDurationTarget)(SoapySDR::StringToSetting<decltype(txFifoDurationTarget)::rep>(txFifoDurationTargetIt->second));
        }

        double txFifoLimit = kTxStreamArgTxFifoLimitDefault;
        auto txFifoLimitIt = args.find(kTxStreamArgTxFifoLimit);
        if (txFifoLimitIt != args.end())
        {
            txFifoLimit = SoapySDR::StringToSetting<decltype(txFifoLimit)>(txFifoLimitIt->second);
        }

        s = reinterpret_cast<SoapySDR::Stream*>(mVitaIf->setupTxStream(
            sampleType,
            channelMask,
            txSampleBuffer,
            txFifoDurationTarget,
            txFifoLimit));

        Logger::log(LOG_LEVEL_NOTICE, "TX stream initialised");
    }

    return s;
}

void Guardsman::closeStream(SoapySDR::Stream* stream)
{
    mVitaIf->closeStream(reinterpret_cast<intptr_t>(stream));
    Logger::log(LOG_LEVEL_NOTICE, "Stream closed");
}

size_t Guardsman::getStreamMTU(SoapySDR::Stream* stream) const
{
    (void)stream;
    return size_t(VITA::BLOCK_SAMPLES);     // if there are multiple antennas in a stream (L610) this may be wrong. Check.
}

int Guardsman::activateStream(SoapySDR::Stream* stream, const int flags, long long timeNs, size_t numElems)
{
    timeNs = (flags & SOAPY_SDR_HAS_TIME) ? timeNs : 0;
    numElems = (flags & SOAPY_SDR_END_BURST) ? numElems : 0;
    VITAErrors result = mVitaIf->activateStream(reinterpret_cast<intptr_t>(stream), timeNs, numElems);
    if (result == VITAErrors::VErrOk)
    {
        Logger::log(LOG_LEVEL_NOTICE, "Stream activated");
    }
    return result;
}

int Guardsman::deactivateStream(SoapySDR::Stream* stream, const int flags, long long timeNs)
{
    timeNs = (flags & SOAPY_SDR_HAS_TIME) ? timeNs : 0;
    mVitaIf->deactivateStream(reinterpret_cast<intptr_t>(stream), timeNs);
    Logger::log(LOG_LEVEL_NOTICE, "Stream deactivated");
    return 0;
}

int Guardsman::readStream(SoapySDR::Stream* stream, void* const* buffs, const size_t numElems, int& flags, long long& timeNs, const long timeoutUs)
{    
    return mVitaIf->readRxStream(reinterpret_cast<intptr_t>(stream), buffs, numElems, flags, timeNs, std::chrono::microseconds(timeoutUs));
}

int Guardsman::writeStream(SoapySDR::Stream* stream, const void* const* buffs, const size_t numElems, int& flags, const long long timeNs, const long timeoutUs)
{
    return mVitaIf->writeTxStream(reinterpret_cast<intptr_t>(stream), buffs, numElems, flags, timeNs, std::chrono::microseconds(timeoutUs));
}

int Guardsman::readStreamStatus(SoapySDR::Stream* stream, size_t& chanMask, int& flags, long long& timeNs, const long timeoutUs)
{
    flags = 0;
    timeNs = 0;

    uint8_t chanMaskVita = 0;
    return mVitaIf->readStreamStatus(reinterpret_cast<intptr_t>(stream), chanMaskVita, std::chrono::microseconds(timeoutUs));
    chanMask = chanMaskVita;
}


// =======================================================================================
// Gain interface
std::vector<std::string> Guardsman::listGains(const int direction, const size_t channel) const
{
    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    return { "PA" };
}

bool Guardsman::hasGainMode(const int direction, const size_t channel) const
{
    if (direction == SOAPY_SDR_RX && checkChNum(direction, channel))
    {
        return true;
    }
    return false;
}

void Guardsman::setGainMode(const int direction, const size_t channel, const bool automatic)
{
    if (direction == SOAPY_SDR_RX && checkChNum(direction, channel))
    {
        CmdSetRxGain csrg(channel, automatic);
        csrg.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
        VITA::throwIfError(mVitaIf->sendControlMessage(&csrg, sizeof(csrg), false));
    }
    else
    {
        throw std::out_of_range("Invalid channel");
    }
}

bool Guardsman::getGainMode(const int direction, const size_t channel) const
{
    if (direction == SOAPY_SDR_RX && checkChNum(direction, channel))
    {
        auto gms = mVitaIf->getGmStatus();
        return gms->rxStatus[channel].flags & GMRXF_AGC;
    }
    return false;
}

void Guardsman::setGain(const int direction, const size_t channel, const double value)
{
    if (checkChNum(direction, channel))
    {
        if (direction == SOAPY_SDR_RX)
        {
            CmdSetRxGain csrg(channel, value);
            csrg.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
            VITA::throwIfError(mVitaIf->sendControlMessage(&csrg, sizeof(csrg), false));
        }
        else
        {
            CmdSetTxPower cstp(channel, value);
            cstp.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
            VITA::throwIfError(mVitaIf->sendControlMessage(&cstp, sizeof(cstp), false));
        }
    }
    else
    {
        throw std::out_of_range("Invalid channel");
    }
}

void Guardsman::setGain(const int direction, const size_t channel, const std::string& name, const double value)
{
    (void)name;
    setGain(direction, channel, value);
}

double Guardsman::getGain(const int direction, const size_t channel) const
{
    if (checkChNum(direction, channel))    
    {
        auto gms = mVitaIf->getGmStatus();
        if (direction == SOAPY_SDR_RX)
        {
            return gms->rxStatus[channel].gaindB;
        }
        else
        {
            return gms->txStatus[channel].txPowerdB;
        }
    }
    return 0.0;
}

double Guardsman::getGain(const int direction, const size_t channel, const std::string& name) const
{
    (void)name;
    return getGain(direction, channel);
}

SoapySDR::Range Guardsman::getGainRange(const int direction, const size_t channel) const
{
    if (checkChNum(direction, channel))
    {
        if (direction == SOAPY_SDR_RX)
        {
            auto& channelInfo = mVitaIf->getRxChannelInfo(channel);
            return makeRange(channelInfo.gainMinMax);
        }
        else
        {
            auto& channelInfo = mVitaIf->getTxChannelInfo(channel);
            return makeRange(channelInfo.gainMinMax);
        }
    }
    return SoapySDR::Range();
}

SoapySDR::Range Guardsman::getGainRange(const int direction, const size_t channel, const std::string& name) const
{
    (void)name;
    return getGainRange(direction, channel);
}

// =======================================================================================
// Frequency interface
void Guardsman::setFrequency(const int direction, const size_t channel, const double frequency, const SoapySDR::Kwargs& args)
{
    (void)args;
    if (checkChNum(direction, channel))
    {
        Logger::logf(LOG_LEVEL_INFO, "Set direction %i chan %lu to frequency %f", direction, channel, frequency);
        CmdSetFreq csf(direction == SOAPY_SDR_RX ? DIR_RX : DIR_TX, channel, frequency);
        csf.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
        VITA::throwIfError(mVitaIf->sendControlMessage(&csf, sizeof(csf), false));
    }
    else
    {
        throw std::out_of_range("Invalid channel");
    }
}

void Guardsman::setFrequency(const int direction, const size_t channel, const std::string& name, const double frequency, const SoapySDR::Kwargs& args)
{
    (void)name;
    setFrequency(direction, channel, frequency, args);
}

double Guardsman::getFrequency(const int direction, const size_t channel) const
{
    if (checkChNum(direction, channel))
    {
        Logger::logf(LOG_LEVEL_INFO, "Get direction %i chan %lu frequency", direction, channel);
        const GmStatus* gms = mVitaIf->getGmStatus(); 
        return (direction == SOAPY_SDR_RX) ? gms->rxStatus[channel].frequencyHz : gms->txStatus[channel].frequencyHz;
    }
    return 0.0;
}

double Guardsman::getFrequency(const int direction, const size_t channel, const std::string& name) const
{
    (void)name;
    return getFrequency(direction, channel);
}

std::vector<std::string> Guardsman::listFrequencies(const int direction, const size_t channel) const
{
    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    return { "RF" };
}

SoapySDR::RangeList Guardsman::getFrequencyRange(const int direction, const size_t channel) const
{
    auto r = SoapySDR::RangeList();
    if (checkChNum(direction, channel))
    {
        if (direction == SOAPY_SDR_RX)
        {
            auto& channelInfo = mVitaIf->getRxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.frequencyMinMax));
        }
        else
        {
            auto& channelInfo = mVitaIf->getTxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.frequencyMinMax));
        }
    }
    return r;
}

SoapySDR::RangeList Guardsman::getFrequencyRange(const int direction, const size_t channel, const std::string& name) const
{
    (void)name;
    return getFrequencyRange(direction, channel);
}

// =======================================================================================
// Sample rate interface
void Guardsman::setSampleRate(const int direction, const size_t channel, const double rate)
{
    if (checkChNum(direction, channel))
    {
        Logger::logf(LOG_LEVEL_INFO, "Set direction %i chan %lu to rate %f", direction, channel, rate);
        mVitaIf->updateSampleRate(direction == SOAPY_SDR_RX ? DIR_RX : DIR_TX, channel, rate);
    }
    else
    {
        throw std::out_of_range("Invalid channel");
    }
}

double Guardsman::getSampleRate(const int direction, const size_t channel) const
{
    if (checkChNum(direction, channel))
    {
        Logger::logf(LOG_LEVEL_INFO, "Get direction %i chan %lu rate", direction, channel);
        const GmStatus* gms = mVitaIf->getGmStatus();
        return (direction == SOAPY_SDR_RX) ? gms->rxStatus[channel].samplingRateHz : gms->txStatus[channel].samplingRateHz;
    }
    return 0.0;
}

SoapySDR::RangeList Guardsman::getSampleRateRange(const int direction, const size_t channel) const
{
    auto r = SoapySDR::RangeList();
    if (checkChNum(direction, channel))
    {
        if (direction == SOAPY_SDR_RX)
        {
            auto& channelInfo = mVitaIf->getRxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.sampleRateMinMax));
        }
        else
        {
            auto& channelInfo = mVitaIf->getTxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.sampleRateMinMax));
        }
    }
    return r;
}

// =======================================================================================
// Bandwidth interface
void Guardsman::setBandwidth(const int direction, const size_t channel, const double bw)
{
    if (checkChNum(direction, channel))
    {
        CmdSetBW csbw(direction == SOAPY_SDR_RX ? DIR_RX : DIR_TX, channel, bw);
        csbw.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
        VITA::throwIfError(mVitaIf->sendControlMessage(&csbw, sizeof(csbw), false));
    }
    else
    {
        throw std::out_of_range("Invalid channel");
    }
}

double Guardsman::getBandwidth(const int direction, const size_t channel) const
{
    if (checkChNum(direction, channel))
    {
        const GmStatus* gms = mVitaIf->getGmStatus();
        return (direction == SOAPY_SDR_RX) ? gms->rxStatus[channel].bandwidthHz : gms->txStatus[channel].bandwidthHz;
    }
    return 0.0;
}

SoapySDR::RangeList Guardsman::getBandwidthRange(const int direction, const size_t channel) const
{
    auto r = SoapySDR::RangeList();
    if (checkChNum(direction, channel))
    {
        if (direction == SOAPY_SDR_RX)
        {
            auto& channelInfo = mVitaIf->getRxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.bandwidthMinMax));
        }
        else
        {
            auto& channelInfo = mVitaIf->getTxChannelInfo(channel);
            r.push_back(makeRange(channelInfo.bandwidthMinMax));
        }
    }
    return r;
}

// =======================================================================================
// Time interface

std::vector<std::string> Guardsman::listTimeSources(void) const
{
    // We only support one time source so return that
    return std::vector<std::string>({getTimeSource()});
}

std::string Guardsman::getTimeSource(void) const
{
    // Use SDR static info as we don't support changing time source
    switch (mVitaIf->getGmInfo()->general.flags & GMINFO_FLAG_TIME_MASK)
    {
    case GMINFO_FLAG_TIME_UNK:
    default:
        return kTimeUnspecified;
    case GMINFO_FLAG_TIME_UTC:
        return kTimeUtc;
    case GMINFO_FLAG_TIME_GPS:
        return kTimeGps;
    }
}

bool Guardsman::hasHardwareTime(const std::string& what) const
{
    if (what == kTimeUnspecified)
    {
        // Optional "what" parameter not provided so answer "yes"
        return true;
    }
    else
    {
        // We only support one time source so test against that
        return what == getTimeSource();
    }
}

long long Guardsman::getHardwareTime(const std::string& what) const
{
    if (hasHardwareTime(what))
    {
        return mVitaIf->getSdrTime();
    }
    else
    {
        // This is the default behaviour in SoapySDR::Device
        return 0;
    }
}

void Guardsman::setHardwareTime(const long long timeNs, const std::string& what)
{
    if (hasHardwareTime(what))
    {
        CmdSetTime cmd = {};
        cmd.timestampNanoseconds = timeNs;
        cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
        VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));
    }
    else if (what == kTimeCommand)
    {
        throw std::out_of_range("Timestamped commands are not supported");
    }
    else
    {
        throw std::out_of_range("Configuring the specified time source is not supported");
    }
}

SoapySDR::ArgInfoList Guardsman::getSettingInfo(const int direction, const size_t channel) const
{
    SoapySDR::ArgInfoList args{};

    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    if (direction == SOAPY_SDR_TX)
    {
        auto& channelInfo = mVitaIf->getTxChannelInfo(channel);

        SoapySDR::ArgInfo arg{};
        arg.key = "ucratio";
        arg.value = SoapySDR::SettingToString(1);
        arg.name = "Up-conversion ratio";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.range = makeRange(channelInfo.upconverterRatioMinMax);
        args.push_back(arg);
    }
    else
    {
        auto& channelInfo = mVitaIf->getRxChannelInfo(channel);

        SoapySDR::ArgInfo arg{};
        arg.key = "dcratio";
        arg.value = SoapySDR::SettingToString(1);
        arg.name = "Down-conversion ratio";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.range = makeRange(channelInfo.downconverterRatioMinMax);
        args.push_back(arg);
    }
    return args;
}

void Guardsman::writeSetting(const int direction, const size_t channel, const std::string& key, const std::string& value)
{
    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Invalid channel");
    }

    if (direction == SOAPY_SDR_TX)
    {
        if (key == "ucratio")
        {
            CmdSetDcRatio cmd(DIR_TX, channel, SoapySDR::StringToSetting<uint16_t>(value));
            cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
            VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));
        }
        else
        {
            throw std::out_of_range("Setting doesn't exist");
        }
    }
    else
    {
        if (key == "dcratio")
        {
            CmdSetDcRatio cmd(DIR_RX, channel, SoapySDR::StringToSetting<uint16_t>(value));
            cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
            VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));
        }
        else
        {
            throw std::out_of_range("Setting doesn't exist");
        }
    }
}

std::string Guardsman::readSetting(const int direction, const size_t channel, const std::string& key) const
{
    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    if (direction == SOAPY_SDR_TX)
    {
        if (key == "ucratio")
        {
            const GmStatus* gms = mVitaIf->getGmStatus();
            return SoapySDR::SettingToString(gms->txStatus[channel].ucRatio);
        }
        else
        {
            throw std::out_of_range("Setting doesn't exist");
        }
    }
    else
    {
        if (key == "dcratio")
        {
            const GmStatus* gms = mVitaIf->getGmStatus();
            return SoapySDR::SettingToString(gms->rxStatus[channel].dcRatio);
        }
        else
        {
            throw std::out_of_range("Setting doesn't exist");
        }
    }
}

std::vector<std::string> Guardsman::listGPIOBanks(void) const
{
    if (mVitaIf->getGmInfo()->general.gpioCount > 0)
    {
        return { kGpioBank };
    }
    else
    {
        return {};
    }
}

void Guardsman::writeGPIO(const std::string& bank, const unsigned value)
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    // Modify all GPIOs
    unsigned mask = (1ULL << gpioCount) - 1;
    writeGPIO(bank, value, mask);
}

void Guardsman::writeGPIO(const std::string& bank, const unsigned value, const unsigned mask)
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    if (gpioCount == 0)
    {
        throw std::out_of_range("GPIO not supported on this device");
    }
    if (bank != kGpioBank)
    {
        throw std::out_of_range("GPIO bank not present");
    }
    if ((std::bit_width(value) > gpioCount) || (std::bit_width(mask) > gpioCount))
    {
        throw std::out_of_range("GPIO out of range");
    }

    CmdGpio cmd;
    cmd.direction = 0;
    cmd.directionMask = 0;
    cmd.value = value;
    cmd.valueMask = mask;
    cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
    VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));
}

unsigned Guardsman::readGPIO(const std::string& bank) const
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    if (gpioCount == 0)
    {
        throw std::out_of_range("GPIO not supported on this device");
    }
    if (bank != kGpioBank)
    {
        throw std::out_of_range("GPIO bank not present");
    }

    CmdGpio cmd;
    cmd.direction = 0;
    cmd.directionMask = 0;
    cmd.value = 0;
    cmd.valueMask = 0;
    cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
    VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));

    RspGpio rsp = *mVitaIf->getRspGpio();
    return rsp.value;
}

void Guardsman::writeGPIODir(const std::string& bank, const unsigned dir)
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    // Modify all GPIOs
    unsigned mask = (1ULL << gpioCount) - 1;
    writeGPIODir(bank, dir, mask);
}

void Guardsman::writeGPIODir(const std::string& bank, const unsigned dir, const unsigned mask)
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    if (gpioCount == 0)
    {
        throw std::out_of_range("GPIO not supported on this device");
    }
    if (bank != kGpioBank)
    {
        throw std::out_of_range("GPIO bank not present");
    }
    if ((std::bit_width(dir) > gpioCount) || (std::bit_width(mask) > gpioCount))
    {
        throw std::out_of_range("GPIO out of range");
    }

    CmdGpio cmd;
    cmd.direction = dir;
    cmd.directionMask = mask;
    cmd.value = 0;
    cmd.valueMask = 0;
    cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
    VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));
}

unsigned Guardsman::readGPIODir(const std::string& bank) const
{
    uint8_t gpioCount = mVitaIf->getGmInfo()->general.gpioCount;

    if (gpioCount == 0)
    {
        throw std::out_of_range("GPIO not supported on this device");
    }
    if (bank != kGpioBank)
    {
        throw std::out_of_range("GPIO bank not present");
    }

    CmdGpio cmd;
    cmd.direction = 0;
    cmd.directionMask = 0;
    cmd.value = 0;
    cmd.valueMask = 0;
    cmd.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
    VITA::throwIfError(mVitaIf->sendControlMessage(&cmd, sizeof(cmd), false));

    RspGpio rsp = *mVitaIf->getRspGpio();
    return rsp.direction;
}

// verify that this channel exists in this direction
bool Guardsman::checkChNum(const int direction, const size_t channel) const
{
    const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
    auto nch = (direction == SOAPY_SDR_RX) ? gmi->general.numRxChannels : gmi->general.numTxChannels;
    return channel < nch;
}
