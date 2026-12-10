/**
 * Types shared between VITA classes.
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

/** Platform-specific socket type. */
typedef int SOCKET;

/** nanoseconds past 1/1/1970. 0 if undefined/unavailable/unused */
typedef long long TimestampNs;

/** CS16 sample format. */
struct SampleI16
{
    int16_t i;
    int16_t q;
};

/** CF32 sample format. */
struct SampleF32
{
    float i;
    float q;
};

enum class SampleType
{
    /** CS16 sample format: SampleI16. */
    CS16,
    /** CF32 sample format: SampleF32. */
    CF32,
};

enum class TimestampEpoch
{
    /** Unspecified epoch (VITA49 "Other time"). */
    Unspecified,
    /** Unix time_t epoch (VITA49 "UTC"). */
    TimeT,
    /** GPS epoch (VITA49 "GPS time"). */
    GPS,
};

// These have the same values as SOAPY_SDR errors but defined separately to allow this VITA-49
// coder to be used independently. Documentation copied from Soapy's Errors.h
enum VITAErrors
{
    /** Indicates success. Not a SOAPY_SDR error constant. */
    VErrOk = 0,

    /**
     * Returned when read has a timeout.
     */
    VErrTimeout = -1,

    /**
     * Returned for non-specific stream errors.
     */
    VErrStream = -2,

    /**
     * Returned when read has data corruption.
     * For example, the driver saw a malformed packet.
     */
    VErrCorrupt = -3,

    /**
     * Returned when read has an overflow condition.
     * For example, and internal buffer has filled.
     */
    VErrOverflow = -4,

    /**
     * Returned when a requested operation or flag setting
     * is not supported by the underlying implementation.
     */
    VErrUnsupported = -5,

    /**
     * Returned when the device encountered a stream time
     * which was expired (late) or too early to process.
     */
    VErrTime = -6,

    /**
     * Returned when write caused an underflow condition.
     * For example, a continuous stream was interrupted.
     */
    VErrUnderflow = -7,
};

// These have the same values as SOAPY_SDR flags but defined separately to allow this VITA-49
// coder to be used independently. Documentation copied from Soapy's Constants.h
enum VITASoapyFlags
{
    /**
     * Indicate end of burst for transmit or receive.
     * For write, end of burst if set by the caller.
     * For read, end of burst is set by the driver.
     */
    VSFEndBurst = (1 << 1),

    /**
     * Indicates that the time stamp is valid.
     * For write, the caller must set has time when timeNs is provided.
     * For read, the driver sets has time when timeNs is provided.
     */
    VSFHasTime = (1 << 2),

    /**
     * Indicates that stream terminated prematurely.
     * This is the flag version of an overflow error
     * that indicates an overflow with the end samples.
     */
    VSFEndAbrupt = (1 << 3),

    /**
     * Indicates transmit or receive only a single packet.
     * Applicable when the driver fragments samples into packets.
     * For write, the user sets this flag to only send a single packet.
     * For read, the user sets this flag to only receive a single packet.
     */
    VSFOnePacket = (1 << 4),

    /**
     * Indicate that this read call and the next results in a fragment.
     * Used when the implementation has an underlying packet interface.
     * The caller can use this indicator and the SOAPY_SDR_ONE_PACKET flag
     * on subsequent read stream calls to re-align with packet boundaries.
     */
    VSFMoreFragments = (1 << 5),

    /**
     * Indicate that the stream should wait for an external trigger event.
     * This flag might be used with the flags argument in any of the
     * stream API calls. The trigger implementation is hardware-specific.
     */
    VSFWaitTrigger = (1 << 6),
};
