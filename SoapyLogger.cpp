/**
 * A Soapy-based logger.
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

#include "SoapyLogger.h"

#include <SoapySDR/Logger.hpp>

static constexpr SoapySDR::LogLevel getLevel(LogLevel level)
{
    switch (level)
    {
    case LOG_LEVEL_ERROR:
        return SOAPY_SDR_ERROR;
    case LOG_LEVEL_WARN:
        return SOAPY_SDR_WARNING;
    case LOG_LEVEL_NOTICE:
        return SOAPY_SDR_NOTICE;
    case LOG_LEVEL_INFO:
        return SOAPY_SDR_INFO;
    case LOG_LEVEL_TRACE:
        return SOAPY_SDR_TRACE;
    case LOG_LEVEL_STREAM_STATUS:
        return SOAPY_SDR_SSI;
    default:
        return SOAPY_SDR_INFO;
    }
}

void SoapyLogger::logImpl(LogLevel level, const char* message)
{
    SoapySDR::log(getLevel(level), message);
}

void SoapyLogger::logvImpl(LogLevel level, const char* format, va_list args)
{
    SoapySDR::vlogf(getLevel(level), format, args);
}
