/**
 * VITA49 definitions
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

#include <bit>
#include <cstdint>

typedef uint32_t v49Word;

typedef uint32_t v49DataHeader;
typedef uint32_t v49StreamId;
typedef uint64_t v49ClassId;
typedef uint32_t v49TimestampInteger;
typedef uint64_t v49TimestampFraction;
typedef uint32_t v49Trailer;

static constexpr auto V49_DATA_HEADER_WORDS = sizeof(v49DataHeader) / sizeof(v49Word);
static constexpr auto V49_STREAM_ID_WORDS = sizeof(v49StreamId) / sizeof(v49Word);
static constexpr auto V49_CLASS_ID_WORDS = sizeof(v49ClassId) / sizeof(v49Word);
static constexpr auto V49_TIMESTAMP_INTEGER_WORDS = sizeof(v49TimestampInteger) / sizeof(v49Word);
static constexpr auto V49_TIMESTAMP_FRACTION_WORDS = sizeof(v49TimestampFraction) / sizeof(v49Word);
static constexpr auto V49_TRAILER_WORDS = sizeof(v49Trailer) / sizeof(v49Word);

enum : v49DataHeader
{
    V49_DATA_HEADER_PACKET_SIZE =        0x0000FFFFU,
    V49_DATA_HEADER_PACKET_COUNT =       0x000F0000U,
    V49_DATA_HEADER_TSF =                0x00300000U,
    V49_DATA_HEADER_TSI =                0x00C00000U,
    V49_DATA_HEADER_TRAILER =            0x04000000U,
    V49_DATA_HEADER_CLASS =              0x08000000U,
    V49_DATA_HEADER_PACKET_TYPE =        0xF0000000U,
};
static constexpr auto V49_DATA_HEADER_PACKET_SIZE_SHIFT =
    std::countr_zero((v49DataHeader)V49_DATA_HEADER_PACKET_SIZE);
static constexpr auto V49_DATA_HEADER_PACKET_SIZE_MAX = 
    (V49_DATA_HEADER_PACKET_SIZE >> V49_DATA_HEADER_PACKET_SIZE_SHIFT);
static constexpr auto V49_DATA_HEADER_PACKET_COUNT_SHIFT =
    std::countr_zero((v49DataHeader)V49_DATA_HEADER_PACKET_COUNT);
static constexpr auto V49_DATA_HEADER_PACKET_COUNT_MAX = 
    (V49_DATA_HEADER_PACKET_COUNT >> V49_DATA_HEADER_PACKET_COUNT_SHIFT);

enum : v49DataHeader
{
    V49_TSF_NONE =                       0x00000000U,
    V49_TSF_SAMPLE_COUNT =               0x00100000U,
    V49_TSF_PICOSECONDS =                0x00200000U,
    V49_TSF_FREE_RUNNING =               0x00300000U,
};

enum : v49DataHeader
{
    V49_TSI_NONE =                       0x00000000U,
    V49_TSI_UTC =                        0x00400000U,
    V49_TSI_GPS =                        0x00800000U,
    V49_TSI_OTHER =                      0x00C00000U,
};

enum : v49DataHeader
{
    V49_PACKET_TYPE_IF_DATA =            0x00000000U,
    V49_PACKET_TYPE_IF_DATA_STREAM_ID =  0x10000000U,
    V49_PACKET_TYPE_EXT_DATA =           0x20000000U,
    V49_PACKET_TYPE_EXT_DATA_STREAM_ID = 0x30000000U,
    V49_PACKET_TYPE_IF_CONTEXT =         0x40000000U,
    V49_PACKET_TYPE_EXT_CONTEXT =        0x50000000U,
};

enum : v49Trailer
{
    V49_TRAILER_CONTEXT_PACKET_COUNT =   0x0000007FU,
    V49_TRAILER_CONTEXT_ENABLE =         0x00000080U,
    V49_TRAILER_USER_1_FLAG =            0x00000100U,
    V49_TRAILER_USER_2_FLAG =            0x00000200U,
    V49_TRAILER_USER_3_FLAG =            0x00000400U,
    V49_TRAILER_USER_4_FLAG =            0x00000800U,
    V49_TRAILER_SAMPLE_LOSS_FLAG =       0x00001000U,
    V49_TRAILER_OVERRANGE_FLAG =         0x00002000U,
    V49_TRAILER_SPEC_INVERTED_FLAG =     0x00004000U,
    V49_TRAILER_SIGNAL_DETECT_FLAG =     0x00008000U,
    V49_TRAILER_AGC_FLAG =               0x00010000U,
    V49_TRAILER_REFLOCK_FLAG =           0x00020000U,
    V49_TRAILER_VALID_DATA_FLAG =        0x00040000U,
    V49_TRAILER_CAL_TIME_FLAG =          0x00080000U,
    V49_TRAILER_USER_1_ENABLE =          0x00100000U,
    V49_TRAILER_USER_2_ENABLE =          0x00200000U,
    V49_TRAILER_USER_3_ENABLE =          0x00400000U,
    V49_TRAILER_USER_4_ENABLE =          0x00800000U,
    V49_TRAILER_SAMPLE_LOSS_ENABLE =     0x01000000U,
    V49_TRAILER_OVERRANGE_ENABLE =       0x02000000U,
    V49_TRAILER_SPEC_INVERTED_ENABLE =   0x04000000U,
    V49_TRAILER_SIGNAL_DETECT_ENABLE =   0x08000000U,
    V49_TRAILER_AGC_ENABLE =             0x10000000U,
    V49_TRAILER_REFLOCK_ENABLE =         0x20000000U,
    V49_TRAILER_VALID_DATA_ENABLE =      0x40000000U,
    V49_TRAILER_CAL_TIME_ENABLE =        0x80000000U,
};
static constexpr auto V49_TRAILER_CONTEXT_PACKET_COUNT_SHIFT =
    std::countr_zero((v49DataHeader)V49_TRAILER_CONTEXT_PACKET_COUNT);
static constexpr auto V49_TRAILER_CONTEXT_PACKET_COUNT_MAX =
    (V49_TRAILER_CONTEXT_PACKET_COUNT >> V49_TRAILER_CONTEXT_PACKET_COUNT_SHIFT);
