/**
 * An API-independent logging wrapper and a printf()-based logger.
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

#include <memory>
#include <stdarg.h>
#include <string>

enum LogLevel
{
    LOG_LEVEL_ERROR,
    LOG_LEVEL_WARN,
    LOG_LEVEL_NOTICE,
    LOG_LEVEL_INFO,
    LOG_LEVEL_TRACE,
    LOG_LEVEL_STREAM_STATUS,
};

/**
 * Soapy-derived stream status indications for use with ::LogLevel_StreamStatus. See
 * https://github.com/pothosware/SoapySDR/wiki/StreamStatusIndicators for details.
 */

/** Underflow in a transmit stream. */
static constexpr const char* STREAM_STATUS_UNDERFLOW = "U";
/** Overflow in a receive stream. */
static constexpr const char* STREAM_STATUS_OVERFLOW = "O";
/** Late transmit packet. */
static constexpr const char* STREAM_STATUS_LATE = "L";
/** Time error. */
static constexpr const char* STREAM_STATUS_TIME = "T";
/** Sequence error detected. */
static constexpr const char* STREAM_STATUS_SEQUENCE = "S";
/** Drop detected. */
static constexpr const char* STREAM_STATUS_DROP = "D";

/**
 * Simple API-independent logging wrapper. To use, assign a suitable logging implementation to
 * Logger::impl and call the static logging methods. By default this uses a ::PrintfLogger.
 */
class Logger
{
public:
    static void log(LogLevel level, const char* message)
    {
        impl->logImpl(level, message);
    }

    [[gnu::format(printf, 2, 3)]]
    static void logf(LogLevel level, const char* format, ...)
    {
        va_list args;
        va_start(args, format);
        impl->logvImpl(level, format, args);
        va_end(args);
    }

    [[gnu::format(printf, 2, 0)]]
    static void logv(LogLevel level, const char* format, va_list args)
    {
        impl->logvImpl(level, format, args);
    }

    static std::unique_ptr<Logger> impl;

    virtual ~Logger() = default;

protected:
    virtual void logImpl(LogLevel level, const char* message) = 0;

    [[gnu::format(printf, 3 /* not 2 because of implicit this parameter */, 0)]]
    virtual void logvImpl(LogLevel level, const char* format, va_list args) = 0;
};

/**
 * Simple logging implementation that outputs to printf() with a newline after each message.
 */
class PrintfLogger : public Logger
{
public:
    void logImpl(LogLevel level, const char* message) override;

    [[gnu::format(printf, 3 /* not 2 because of implicit this parameter */, 0)]]
    void logvImpl(LogLevel level, const char* format, va_list args) override;
};
