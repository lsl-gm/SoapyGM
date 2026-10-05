/**
 * UDP control and reply messages for GM SDR interface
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

#pragma once

#include <cstdint>

#pragma pack(push, 1)

enum PktId : uint8_t
{
    CMD_GET_INFO = 0,
    CMD_GET_CHAN_INFO = 1,
    CMD_GET_STATUS = 10,
    CMD_SET_FREQ = 20,
    CMD_SET_BW = 21,
    CMD_SET_S_RATE = 22,
    CMD_SET_RX_GAIN = 23,
    CMD_SET_TX_POWER = 24,
    CMD_SET_TX_ON_OFF = 25,
    CMD_SET_DC_RATIO = 26,
    CMD_SETUP_STREAM = 30,
    CMD_START_STREAM = 31,
    CMD_STOP_STREAM = 32,
    CMD_CLOSE_STREAM = 33,
    CMD_PING_STREAM = 34,
    IND_STATUS = 80,
    RSP_INFO = CMD_GET_INFO,
    RSP_CHAN_INFO = CMD_GET_CHAN_INFO,
    /** Generic rejection response. */
    RSP_NAK = 81,
    /** Generic acknowledgement response (success or fail) for commands. */ 
    RSP_ACK = 82,
};

constexpr uint16_t GmHdrMagic = 'G' | ('M' << 8);       // "GM"

/** Common message header. */
struct MsgHdr
{
    /** Set to ::GmHdrMagic */
    uint16_t magic;
    PktId pktId;
    uint8_t sequenceNumber;
    MsgHdr(PktId pid=static_cast<PktId>(0)) :
        magic(GmHdrMagic),
        pktId(pid),
        sequenceNumber(0)
    {}
};

enum Direction : uint8_t
{
    DIR_RX = 0,
    DIR_TX = 1,
};

/**
 * CMD_GET_INFO.
 * 
 * Gets the SDR's static information.
 * 
 * Reply to CmdGetInfo is an RspInfo, sent to the thing that asked for it.
 */
struct CmdGetInfo
{
    MsgHdr hdr;
    CmdGetInfo() :
        hdr(CMD_GET_INFO)
    {};
};

/**
 * CMD_GET_CHAN_INFO.
 * 
 * Get's the SDR's static information for a specific channel.
 *
 * Reply to CmdGetChanInfo is an RspChanInfo, sent to the thing that asked for it
 */
struct CmdGetChanInfo
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    CmdGetChanInfo(Direction d, uint8_t c) :
        hdr(CMD_GET_CHAN_INFO),
        dir(d),
        ch(c)
    {};
};

/**
 * CMD_GET_STATUS
 * 
 * This tells the Guardsman to regularly send a status to the thing that last sent a CmdGetStatus.
 * Periodically sent by the driver to signal to the Guardsman that the driver is still alive.
 * 
 * Set interval to zero to disable updates and signal disconnection.
 */
struct CmdGetStatus
{
    MsgHdr hdr;
    uint16_t intervalMs;
    CmdGetStatus(std::chrono::milliseconds interval) :
        hdr(CMD_GET_STATUS),
        intervalMs(static_cast<uint16_t>(interval.count()))
    {};       
};

/**
 * CMD_SET_FREQ
 * 
 * Sets the channel centre frequency.
 */
struct CmdSetFreq
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    double freqHz;
    CmdSetFreq(Direction d, uint8_t c, double f) :
        hdr(CMD_SET_FREQ),
        dir(d),
        ch(c),
        freqHz(f)
    {};
};

/**
 * CMD_SET_BW
 *
 * Sets the channel 3dB bandwidth.
 */
struct CmdSetBW
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    uint32_t bwHz;
    CmdSetBW(Direction d, uint8_t c, uint32_t b) :
        hdr(CMD_SET_BW),
        dir(d),
        ch(c),
        bwHz(b)
    {};
};

/**
 * CMD_SET_S_RATE
 *
 * Sets the channel sample rate.
 */
struct CmdSetSRate
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    double sRateHz;
    CmdSetSRate(Direction d, uint8_t c, double r) :
        hdr(CMD_SET_S_RATE),
        dir(d),
        ch(c),
        sRateHz(r)
    {};
};

enum AGCFLAGS : uint8_t
{
    /** Disables AGC. Only relevant if AGC_SET_AGC is set. */
    AGC_OFF = 0,
    /** Enables AGC. Only relevant if AGC_SET_AGC is set. */
    AGC_ON = 1,
    /** This command updates the AGC setting. */
    AGC_SET_AGC = 2,
    /** This command updates the manual gain setting. */
    AGC_SET_GAIN = 4,
};

/**
 * CMD_SET_RX_GAIN
 *
 * Sets the channel gain and/or AGC mode.
 */
struct CmdSetRxGain   // CMD_SET_RX_GAIN
{
    MsgHdr hdr;
    uint8_t ch;
    uint8_t gaindB;
    AGCFLAGS agc;
    /** Sets the channel gain only. */
    CmdSetRxGain(uint8_t c, uint8_t g) :
        hdr(CMD_SET_RX_GAIN),
        ch(c),
        gaindB(g),
        agc(AGC_SET_GAIN)
    {};
    /** Sets the channel AGC mode only. */
    CmdSetRxGain(uint8_t c, bool a) :
        hdr(CMD_SET_RX_GAIN),
        ch(c),
        gaindB(0),
        agc(static_cast<AGCFLAGS>((a ? AGC_ON : AGC_OFF) | AGC_SET_AGC))
    {};
    /** Sets the channel gain and AGC mode. */
    CmdSetRxGain(uint8_t c, uint8_t g, bool a) :
        hdr(CMD_SET_RX_GAIN),
        ch(c),
        gaindB(g),
        agc(static_cast<AGCFLAGS>((a ? AGC_ON : AGC_OFF) | AGC_SET_AGC | AGC_SET_GAIN))
    {};
};

/**
 * CMD_SET_TX_POWER
 *
 * Sets the channel transmit power.
 */
struct CmdSetTxPower
{
    MsgHdr hdr;
    uint8_t ch;
    uint8_t powerdBm;
    CmdSetTxPower(uint8_t c, uint8_t p) :
        hdr(CMD_SET_TX_POWER),
        ch(c),
        powerdBm(p)
    {};
};

/**
 * CMD_SET_TX_ON_OFF
 *
 * Enable/disable a transmit channel output.
 */
struct CmdSetTxOnOff
{
    MsgHdr hdr;
    uint8_t ch;
    uint8_t on;
    CmdSetTxOnOff(uint8_t c, bool f) :
        hdr(CMD_SET_TX_ON_OFF),
        ch(c),
        on(f)
    {};
};

/**
 * CMD_SET_DC_RATIO
 *
 * Overrides the channel up/down converter ratio
 */
struct CmdSetDcRatio
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    uint16_t dcRatio;
    CmdSetDcRatio(Direction d, uint8_t c, uint16_t dr) :
        hdr(CMD_SET_DC_RATIO),
        dir(d),
        ch(c),
        dcRatio(dr)
    {};
};

/**
 * CMD_SETUP_STREAM
 *
 * Creates a VITA49 transmit or receive stream.
 */
struct CmdSetupStream
{
    MsgHdr hdr;
    /** Stream direction. */
    Direction dir;
    /** Bitmask of channels that will be contained within this stream. */
    uint8_t channels;
    /** PC IP address for VITA49 data stream in network order. Only relevant for RX stream. */
    uint32_t destIpAddr;
    /** PC UDP port for VITA49 data stream. Only relevant for RX stream. */
    uint16_t destIpPort;
    /** Stream ID. */
    uint32_t streamId;
    CmdSetupStream(Direction d, uint8_t c, uint32_t ip=0, uint16_t p=0) :
        hdr(CMD_SETUP_STREAM),
        dir(d),
        channels(c),
        destIpAddr(ip),
        destIpPort(p)
    {};
};

/**
 * CMD_START_STREAM
 *
 * Starts a VITA49 stream.
 */
struct CmdStartStream   // CMD_START_STREAM
{
    MsgHdr hdr;
    Direction dir;
    uint8_t flags;    
    CmdStartStream(Direction d, bool timed=false) : 
        hdr(CMD_START_STREAM),
        dir(d),
        flags(timed?kTimed:0)
    {};
    static const uint8_t kTimed = 1;
};

/**
 * CMD_STOP_STREAM
 *
 * Stops a VITA49 stream.
 */
struct CmdStopStream
{
    MsgHdr hdr;
    Direction dir;
    CmdStopStream(Direction d) :
        hdr(CMD_STOP_STREAM),
        dir(d)
    {};
};

/**
 * CMD_CLOSE_STREAM
 *
 * Closes a VITA49 stream.
 */
struct CmdCloseStream
{
    MsgHdr hdr;
    Direction dir;
    CmdCloseStream(Direction d) :
        hdr(CMD_CLOSE_STREAM),
        dir(d)
    {};
};

/**
 * CMD_PING_STREAM
 *
 * Periodically sent by the driver to signal to the SDR that the driver is still using this stream.
 */
struct CmdStreamPing
{
    MsgHdr hdr;
    Direction dir;
    CmdStreamPing(Direction d) :
        hdr(CMD_PING_STREAM),
        dir(d)
    {};
};


constexpr uint32_t gmMaxTxChannels = 4;
constexpr uint32_t gmMaxRxChannels = 4;
constexpr uint32_t gmNameLen = 16;
constexpr uint32_t gmVerLen = 8;

struct GmInfoGeneral
{
    uint8_t numTxChannels;
    uint8_t numRxChannels;
    uint16_t more;
    /** Device model */
    char hwName[gmNameLen];
    /** Hardware version */
    char hwVer[gmVerLen];
    /** Device software version */
    char fwVer[gmVerLen];
    /** Soapy interface app version */
    char appVer[gmVerLen];
    /** Soapy interface FPGA version */
    char appFwVer[gmVerLen];
    /** Serial number of the device */
    uint32_t hwSn;
    uint32_t gnss;
    uint32_t gpio;
    /** SDR IP address for VITA49 data stream. Only relevant for TX stream. */
    uint32_t txStreamIpAddr;
    /** SDR UDP address for VITA49 data stream. Only relevant for TX stream. */
    uint16_t txStreamPort;
};

/**
 * RSP_INFO
 *
 * Static information for the SDR.
 */
struct RspInfo
{
    MsgHdr hdr;
    GmInfoGeneral info;
};

struct ChanInfoInternal
{
    /** Minimum centre frequency. */
    double minFrequencyHz;
    /** Maximum centre frequency. */
    double maxFrequencyHz;
    /** Minimum bandwidth. */
    double minBandwidthHz;
    /** Maximum bandwidth. */
    double maxBandwidthHz;
    /** Minimum sampling rate. */
    double minSamplingRateHz;
    /** Maximum sampling rate. */
    double maxSamplingRateHz;
    /** Maximum down-converter ratio. */
    uint16_t maxDcRatio;
    /** Minimum gain. */
    uint8_t minGaindB;
    /** Maximum gain. */
    uint8_t maxGaindB;
};

/**
 * RSP_CHAN_INFO
 *
 * Static information and limits for a channel.
 */
struct RspChanInfo
{
    MsgHdr hdr;
    Direction dir;
    uint8_t ch;
    ChanInfoInternal info;
};

enum GMRX_FLAGS : uint8_t
{
    /** "enabled" in FED ICD terms */
    GMRXF_ENABLED = 1,
    /** is sending to VITA */
    GMRXF_STREAMING = 2,
    /** AGC enabled */
    GMRXF_AGC = 4,
};

struct GmRxStatus
{
    double frequencyHz;
    /** Sample rate after any downconversion. */
    double samplingRateHz;
    uint32_t bandwidthHz;
    /** Software gain. */
    uint8_t gaindB;
    GMRX_FLAGS flags;
    uint8_t spare[2];
    /** Downconverter ratio in use (default 1). */
    uint16_t dcRatio;
};

enum GMTX_FLAGS : uint8_t
{
    /** "enabled" in FED ICD terms */
    GMTXF_ENABLED = 1,
    /** it's accepting packets from VITA */
    GMTXF_STREAMING = 2,
    /** Bitmask for GMTXF_TX_* flags */
    GMTXF_TX_MASK = 12,
    GMTXF_TX_OFF = 0,
    GMTXF_TX_WAITING = 4,
    GMTXF_TX_ON = 8,
    GMTXF_TX_STOPPED = 12,
    /** At some point since the stream was activated, the Tx fifo ran dry. */
    GMTXF_UNDERRUN = 16,
};

struct GmTxStatus
{
    /** Centre frequency. */
    double frequencyHz;
    /** Sample rate before any upconversion. */
    double samplingRateHz;
    /** 3dB bandwidth. */
    uint32_t bandwidthHz;
    /** Transmit power. */
    uint32_t txPowerdB;
    /** # samples empty in Tx Fifo. */
    uint32_t fifoSpace;
    GMTX_FLAGS flags;
    uint8_t spare[3];
    /** Upconverter ratio in use (default 1). */
    uint16_t ucRatio;
};

struct GnssStatus
{
    /** Latitude in degrees * 1e7 */
    int32_t lat;
    /** Longitude in degrees * 1e7 */
    int32_t lon;
    /** Altitude in metres */
    int32_t altitude;
    /** Last fix time as a time_t (seconds since Unix epoch) */
    uint32_t fixTime;
    /** Bearing in degrees */
    int16_t bearing;
    /** Speed in m/s * 100 */
    uint16_t speed;
    /** PDOP * 10 */
    uint8_t pdop;
    /** VDOP * 10 */
    uint8_t vdop;
    /** HDOP * 10 */
    uint8_t hdop;
    /** TDOP * 10 */
    uint8_t tdop;
    /** Number of SVs in fix. */
    uint8_t numSV;
    int8_t spare[3];
};

struct HwStatus
{
    /** DC power input voltage * 100 */
    uint16_t pwrCentiVolts;
    /** DC power input current * 100 */
    uint16_t pwrCentiAmps;
    /** Array of temperature sensors in degrees C */
    int8_t tempC[4];
};

struct GmStatus
{
    GmTxStatus txStatus[gmMaxTxChannels];
    GmRxStatus rxStatus[gmMaxRxChannels]; 
    GnssStatus gnssStatus;
    HwStatus hwStatus;
};


/**
 * IND_STATUS
 *
 * Periodic status information. Sent to the address the CmdGetStatus came from.
 */
struct IndStatus
{
    MsgHdr hdr;
    GmStatus status;
};

enum RSP_ACK_RESULT : uint8_t
{
    /** The high bit is set to indicate error. */
    RSP_ACK_RESULT_FLAG_FAIL = 0x80,

    /** The command was successful. */
    RSP_ACK_RESULT_OK = 0x00,

    /** The command succeeded and no response is expected. Internal value used by VITA.cpp, not expected to be generated by the SDR. */
    RSP_ACK_RESULT_NO_RESPONSE_EXPECTED = 0x7F,

    /** The command was unsuccessful, no other information is available. */
    RSP_ACK_RESULT_ERROR = 0x80,
    /** A parameter was out-of-range. */
    RSP_ACK_RESULT_OUT_OF_RANGE = 0x81,
    /** The channel was invalid. */
    RSP_ACK_RESULT_BAD_CHANNEL = 0x82,

    /** No response was received. Internal value used by VITA.cpp, not expected to be generated by the SDR. */
    RSP_ACK_RESULT_TIMEOUT = 0xFF,
};

/**
 * RSP_ACK
 * 
 * Generic acknowledgement response for commands. Could indicate success or fail.
 */
struct RspAck
{
    MsgHdr hdr;
    /** The packet ID of the command being acked. */
    PktId pktIdAck;
    /** The sequence number of the command being acked. */
    uint8_t sequenceNumberAck;
    /** The outcome of the command. */
    RSP_ACK_RESULT result;
};

#pragma pack(pop)
