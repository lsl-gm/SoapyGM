# Copyright (c) 2026 Landguard Systems Limited
# 
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
# 
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
# 
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

# CMake setup
cmake_minimum_required(VERSION 3.3...3.10)
project(SoapySDRGuardsman CXX)

# Select the release build type by default to get optimization flags
if(NOT CMAKE_BUILD_TYPE)
   set(CMAKE_BUILD_TYPE "Release")
   message(STATUS "Build type not specified: defaulting to release.")
endif(NOT CMAKE_BUILD_TYPE)
set(CMAKE_BUILD_TYPE ${CMAKE_BUILD_TYPE} CACHE STRING "")

# Load SoapySDR CMake support
find_package(SoapySDR 0.8 REQUIRED CONFIG)

# Create project
SOAPY_SDR_MODULE_UTIL(
    TARGET
        Guardsman
    SOURCES
        "Guardsman.cpp"
        "Logger.cpp"
        "SoapyLogger.cpp"
        "VITA.cpp"
        "VITARxFifo.cpp"
        "VITATxFifo.cpp"
    VERSION "2.0.0"
)

# C++23 is required
target_compile_features(Guardsman PUBLIC "cxx_std_23")
# Enable additional warnings
target_compile_options(
    Guardsman
    PRIVATE
    "-Wall"
    "-Wextra"
    "-pedantic"
    "-Wcast-qual"
    "-Wnull-dereference"
    "-Wshadow"
)
