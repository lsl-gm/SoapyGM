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

#pragma once

#include "VITA.h"
#include <memory>
#include <SoapySDR/Device.hpp>
#include <string>

/**
 * The Soapy device driver for Guardsman SDRs.
 */
class Guardsman : public SoapySDR::Device
{
public:
    static constexpr std::string DRIVER_NAME = "Guardsman";

    /**
     * Search for Guardsman SDRs. By default, searches the local network using the local broadcast
     * address (255.255.255.255).
     * 
     * Optional configuration:
     *  @arg ipaddr The IP address of the Guardsman SDR's control interface (default: the local
     *      broadcast address: 255.255.255.255). If specified then only this address will be
     *      probed.
     *  @arg port The UDP port of the Guardsman SDR's control interface (default: 56789).
     *  @arg localipaddr: The local IP address to bind the control/data socket to and to receive
     *      data from the SDR on (default: 0.0.0.0). If set to "0.0.0.0", the driver will
     *      automatically detect the local IP address used.
     *  @arg localport: The local UDP port to bind the control/data socket to and to receive data
     *      from the SDR on (default: 0). If set to 0, the driver will automatically select an
     *      unused port.
     *  @arg timeout: The timeout for the probe in seconds (default: 1). The probe is sent three
     *      times.
     */
    static SoapySDR::KwargsList findGuardsman(
        const SoapySDR::Kwargs& args);

    /**
     * Create a new Guardsman Soapy device instance and connect to the Guardsman SDR.
     * 
     * Required configuration:
     *  @arg ipaddr The IP address of the Guardsman SDR's control interface.
     * 
     * Optional configuration:
     *  @arg port The UDP port of the Guardsman SDR's control interface (default: 56789).
     *  @arg rcvbuf The size of the UDP receive buffer, in bytes (default: 16MB).
     *  @arg localipaddr: The local IP address to bind the control/data socket to and to receive
     *      data from the SDR on (default: 0.0.0.0). If set to "0.0.0.0", the driver will
     *      automatically detect the local IP address used.
     *  @arg localport: The local UDP port to bind the control/data socket to and to receive data
     *      from the SDR on (default: 0). If set to 0, the driver will automatically select an
     *      unused port.
     *  @arg timeout: The timeout for all commands in seconds (default: 1). Each command is retried
     *      three times.
     */
    static SoapySDR::Device* makeGuardsman(
        const SoapySDR::Kwargs& args);

protected:
    Guardsman(const SoapySDR::Kwargs& args);

public:
    virtual ~Guardsman();

public:
    // info API
    virtual std::string getDriverKey(void) const override;
    virtual std::string getHardwareKey(void) const override;
    virtual SoapySDR::Kwargs getHardwareInfo(void) const override;
    virtual size_t getNumChannels(
        const int direction) const override;
    virtual bool getFullDuplex(
        const int direction,
        const size_t channel) const override;
    
    // stream API
    virtual std::vector<std::string> getStreamFormats(
        const int direction,
        const size_t channel) const override;
    virtual std::string getNativeStreamFormat(
        const int direction,
        const size_t channel,
        double& fullScale) const override;
    virtual SoapySDR::ArgInfoList getStreamArgsInfo(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::Stream* setupStream(
        const int direction,
        const std::string& format,
        const std::vector<size_t>& channels = std::vector<size_t>(),
        const SoapySDR::Kwargs& args = SoapySDR::Kwargs()) override;
    virtual void closeStream(
        SoapySDR::Stream* stream) override;
    virtual size_t getStreamMTU(
        SoapySDR::Stream* stream) const override;
    virtual int activateStream(
        SoapySDR::Stream* stream,
        const int flags = 0,
        const long long timeNs = 0,
        const size_t numElems = 0) override;
    virtual int deactivateStream(
        SoapySDR::Stream* stream,
        const int flags = 0,
        const long long timeNs = 0) override;
    virtual int readStream(
        SoapySDR::Stream* stream,
        void* const* buffs,
        const size_t numElems,
        int& flags,
        long long& timeNs,
        const long timeoutUs = 100000) override;

    /* gain API */
    virtual std::vector<std::string> listGains(
        const int direction,
        const size_t channel) const override;
    virtual bool hasGainMode(
        const int direction,
        const size_t channel) const override;
    virtual void setGainMode(
        const int direction,
        const size_t channel,
        const bool automatic) override;
    virtual bool getGainMode(
        const int direction,
        const size_t channel) const override;
    virtual void setGain(
        const int direction,
        const size_t channel,
        const double value) override;
    virtual void setGain(
        const int direction,
        const size_t channel,
        const std::string& name,
        const double value) override;
    virtual double getGain(
        const int direction,
        const size_t channel) const override;
    virtual double getGain(
        const int direction,
        const size_t channel,
        const std::string& name) const override;
    virtual SoapySDR::Range getGainRange(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::Range getGainRange(
        const int direction,
        const size_t channel,
        const std::string& name) const override;

    /* frequency API */
    virtual void setFrequency(
        const int direction,
        const size_t channel,
        const double frequency,
        const SoapySDR::Kwargs& args = SoapySDR::Kwargs()) override;
    virtual void setFrequency(
        const int direction,
        const size_t channel,
        const std::string& name,
        const double frequency,
        const SoapySDR::Kwargs& args = SoapySDR::Kwargs()) override;
    virtual double getFrequency(
        const int direction,
        const size_t channel) const override;
    virtual double getFrequency(
        const int direction,
        const size_t channel,
        const std::string& name) const override;
    virtual std::vector<std::string> listFrequencies(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::RangeList getFrequencyRange(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::RangeList getFrequencyRange(
        const int direction,
        const size_t channel,
        const std::string& name) const override;

    /* sample rate API */
    virtual void setSampleRate(
        const int direction,
        const size_t channel,
        const double rate) override;
    virtual double getSampleRate(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::RangeList getSampleRateRange(
        const int direction,
        const size_t channel) const override;

    /* Bandwidth API */
    virtual void setBandwidth(
        const int direction,
        const size_t channel,
        const double bw) override;
    virtual double getBandwidth(
        const int direction,
        const size_t channel) const override;
    virtual SoapySDR::RangeList getBandwidthRange(
        const int direction,
        const size_t channel) const override;

    /* time API */
    virtual std::vector<std::string> listTimeSources(void) const override;
    virtual std::string getTimeSource(void) const override;
    virtual bool hasHardwareTime(
        const std::string& what = "") const override;
    virtual long long getHardwareTime(
        const std::string& what = "") const override;

    /* settings API */
    virtual SoapySDR::ArgInfoList getSettingInfo(
        const int direction,
        const size_t channel) const override;
    virtual void writeSetting(
        const int direction,
        const size_t channel,
        const std::string& key,
        const std::string& value) override;
    virtual std::string readSetting(
        const int direction,
        const size_t channel,
        const std::string& key) const override;

private:
    std::unique_ptr<VITA> mVitaIf;

    bool checkChNum(
        const int direction,
        const size_t channel) const;

    static constexpr std::string kArgIpAddr = "ipaddr";
    static constexpr std::string kArgPort = "port";
    static constexpr std::string kArgRcvBuf= "rcvbuf";
    static constexpr std::string kArgLocalIpPort = "localipaddr";
    static constexpr std::string kArgLocalPort = "localport";
    static constexpr std::string kArgTimeout = "timeout";

    static constexpr std::string kRxStreamArgRxSampleBuffer = "rxSampleBuffer";
    static constexpr uint32_t kRxStreamArgRxSampleBufferDefault = 5 * 1024 * 1024;
};
