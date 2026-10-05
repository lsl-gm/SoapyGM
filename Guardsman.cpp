/*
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

    mVitaIf = std::make_unique<VITA>(sdrIpAddr, sdrPort, localIpAddr, localPort, timeout, rcvbuf);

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
        std::this_thread::sleep_for(5ms);        
        gmi = mVitaIf->getGmInfo();
        for (uint8_t ch = 0; txMask && ch < gmi->general.numTxChannels; ch++)
        {
            if (gmi->txChannels[ch].maxFrequencyHz)     // is 0 until initialised
            {
                txMask &= ~(1 << ch);
            }
        }
        for (uint8_t ch = 0; rxMask && ch < gmi->general.numRxChannels; ch++)
        {
            if (gmi->rxChannels[ch].maxFrequencyHz)
            {
                rxMask &= ~(1 << ch);
            }
        }
        if (++fails > 500)
        {
            throw std::runtime_error("Failed to get channel info");
        }
    }
    Logger::log(LOG_LEVEL_INFO, "GM channels received");

    // and kick off the regular status reporting. 
    // While nothing much is happening, it can go slowly (100ms)
    CmdGetStatus cgs(100ms);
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
        // FUTURE: TX support
        return args;
    }
    else
    {
        arg = {};
        arg.key = kRxStreamArgRxSampleBuffer;
        arg.value = SoapySDR::SettingToString(kRxStreamArgRxSampleBufferDefault);
        arg.name = "RX stream buffer size";
        arg.description = "The size of the receive stream buffer for each channel";
        arg.type = SoapySDR::ArgInfo::INT;
        arg.units = "samples";
        args.push_back(arg);
    }

    return args;
}

SoapySDR::Stream* Guardsman::setupStream(const int direction, const std::string& format, const std::vector<size_t>& channels, const SoapySDR::Kwargs& args)
{
    SoapySDR::Stream* s = nullptr;

    // Check requested format is supported
    if (format != SOAPY_SDR_CS16)
    {
        Logger::logf(LOG_LEVEL_ERROR, "Unsupported format %s", format.c_str());
        return nullptr;
    }
    // FUTURE: consider handling other formats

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

    // The initial SDR release only supports enabling all channels
    auto numRxChannels = mVitaIf->getGmInfo()->general.numRxChannels;
    if (std::popcount(channelMask) != mVitaIf->getGmInfo()->general.numRxChannels)
    {
        Logger::logf(LOG_LEVEL_ERROR, "Enabling less than %u channels is not supported", numRxChannels);
        return nullptr;
    }

    // Prepare for streaming
    if (direction == SOAPY_SDR_RX)
    {
        uint32_t rxStreamBufferSize = kRxStreamArgRxSampleBufferDefault;
        auto rxStreamBufferSizeIt = args.find(kRxStreamArgRxSampleBuffer);
        if (rxStreamBufferSizeIt != args.end())
        {
            rxStreamBufferSize = SoapySDR::StringToSetting<uint32_t>(rxStreamBufferSizeIt->second);
        }

        s = (SoapySDR::Stream*)(mVitaIf->setupRxStream(channelMask, rxStreamBufferSize));

        Logger::log(LOG_LEVEL_NOTICE, "RX stream initialised");
    }
    else
    {
        // FUTURE: TX support
        Logger::logf(LOG_LEVEL_ERROR, "TX not implemented");
        return nullptr;
    }

    return s;
}

void Guardsman::closeStream(SoapySDR::Stream* stream)
{
    mVitaIf->closeStream(stream);
    Logger::log(LOG_LEVEL_NOTICE, "Stream closed");
}

size_t Guardsman::getStreamMTU(SoapySDR::Stream* stream) const
{
    (void)stream;
    return size_t(VITA::BLOCK_SAMPLES);     // if there are multiple antennas in a stream (L610) this may be wrong. Check.
}

/*
   * The timeNs is only valid when the flags have SOAPY_SDR_HAS_TIME.
     * The numElems count can be used to request a finite burst size.
     * The SOAPY_SDR_END_BURST flag can signal end on the finite burst.
     * Not all implementations will support the full range of options.
     * In this case, the implementation returns SOAPY_SDR_NOT_SUPPORTED.
     * 
     * numElems is the number of individual samples (which may be part of an array sample)
     * We will support time and end_burst only for Tx.
*/
int Guardsman::activateStream(SoapySDR::Stream* stream, const int flags, long long timeNs, size_t numElems)
{
    timeNs = (flags & SOAPY_SDR_HAS_TIME) ? timeNs : 0;
    numElems = (flags & SOAPY_SDR_END_BURST) ? numElems : 0;
    bool f = mVitaIf->activateStream(stream, timeNs, numElems);
    if (f)
    {
        Logger::log(LOG_LEVEL_NOTICE, "Stream activated");
    }
    return f ? 0 : SOAPY_SDR_NOT_SUPPORTED;
}

int Guardsman::deactivateStream(SoapySDR::Stream* stream, const int flags, long long timeNs)
{
    timeNs = (flags & SOAPY_SDR_HAS_TIME) ? timeNs : 0;
    mVitaIf->deactivateStream(stream, timeNs);
    Logger::log(LOG_LEVEL_NOTICE, "Stream deactivated");
    return 0;
}

int Guardsman::readStream(SoapySDR::Stream* stream, void* const* buffs, const size_t numElems, int& flags, long long& timeNs, const long timeoutUs)
{    
    return mVitaIf->readRxStream(stream, buffs, numElems, flags, timeNs, std::chrono::microseconds(timeoutUs));
}


// =======================================================================================
// Gain interface
std::vector<std::string> Guardsman::listGains(const int direction, const size_t channel) const
{
    if (!checkChNum(direction, channel))
    {
        throw std::out_of_range("Channel doesn't exist");
    }

    if (direction == SOAPY_SDR_TX)
    {
        // FUTURE: TX support
        return {};
    }
    else
    {
        return { "PA" };
    }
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
            CmdSetRxGain csrg(channel, uint8_t(value));
            csrg.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
            VITA::throwIfError(mVitaIf->sendControlMessage(&csrg, sizeof(csrg), false));
        }
        else
        {
            CmdSetTxPower cstp(channel, uint8_t(value));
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
        const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
        auto ci = (direction == SOAPY_SDR_RX) ? &gmi->rxChannels[channel] : &gmi->txChannels[channel];
        return SoapySDR::Range(ci->minGaindB, ci->maxGaindB);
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

    if (direction == SOAPY_SDR_TX)
    {
        // FUTURE: TX support
        return {};
    }
    else
    {
        return { "RF" };
    }
}

SoapySDR::RangeList Guardsman::getFrequencyRange(const int direction, const size_t channel) const
{
    auto r = SoapySDR::RangeList();
    if (checkChNum(direction, channel))
    {
        const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
        auto ci = (direction == SOAPY_SDR_RX) ? &gmi->rxChannels[channel] : &gmi->txChannels[channel];
        r.push_back(SoapySDR::Range(ci->minFrequencyHz, ci->maxFrequencyHz));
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
        CmdSetSRate cssr(direction == SOAPY_SDR_RX ? DIR_RX : DIR_TX, channel, rate);
        cssr.hdr.sequenceNumber = mVitaIf->getControlMessageNextSequence();
        VITA::throwIfError(mVitaIf->sendControlMessage(&cssr, sizeof(cssr), false));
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
        const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
        auto ci = (direction == SOAPY_SDR_RX) ? &gmi->rxChannels[channel] : &gmi->txChannels[channel];
        r.push_back(SoapySDR::Range(ci->minSamplingRateHz, ci->maxSamplingRateHz));
    }
    return r;
}

// =======================================================================================
// Bandwidth interface
void Guardsman::setBandwidth(const int direction, const size_t channel, const double bw)
{
    if (checkChNum(direction, channel))
    {
        CmdSetBW csbw(direction == SOAPY_SDR_RX ? DIR_RX : DIR_TX, channel, uint32_t(bw));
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
        const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
        auto ci = (direction == SOAPY_SDR_RX) ? &gmi->rxChannels[channel] : &gmi->txChannels[channel];
        r.push_back(SoapySDR::Range(ci->minBandwidthHz, ci->maxBandwidthHz));
    }
    return r;
}

// =======================================================================================
// Time interface

std::vector<std::string> Guardsman::listTimeSources(void) const
{
    return std::vector<std::string>({"GNSS"});
}

std::string Guardsman::getTimeSource(void) const
{
    return "GNSS";
}

bool Guardsman::hasHardwareTime(const std::string& what) const
{
    (void)what;
    return true;
}

long long Guardsman::getHardwareTime(const std::string& what) const
{
    (void)what;
    return mVitaIf->getTimestampLastPacket();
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
        // FUTURE: add TX per-channel settings
    }
    else
    {
        // FUTURE: add RX per-channel settings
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
        // FUTURE: add TX per-channel settings
        throw std::out_of_range("Setting doesn't exist");
    }
    else
    {
        // FUTURE: add RX per-channel settings
        throw std::out_of_range("Setting doesn't exist");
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
        // FUTURE: add TX per-channel settings
        throw std::out_of_range("Setting doesn't exist");
    }
    else
    {
        // FUTURE: add RX per-channel settings
        throw std::out_of_range("Setting doesn't exist");
    }
}

// verify that this channel exists in this direction
bool Guardsman::checkChNum(const int direction, const size_t channel) const
{
    const VITA::GmInfo* gmi = mVitaIf->getGmInfo();
    auto nch = (direction == SOAPY_SDR_RX) ? gmi->general.numRxChannels : gmi->general.numTxChannels;
    return channel < nch;
}
