# Guardsman SoapySDR driver

This is a SoapySDR driver for Guardsman SDRs.

## Building on Linux

You will need a C++23 toolchain, CMake, and SoapySDR 0.8 (on Ubuntu this can be obtained with
`sudo apt install cmake g++ libsoapysdr-dev`). Then build with:

```
mkdir build
cd build
cmake ..
cmake --build .
sudo cmake --install .
```

## Using with GNU Radio

Add a _Soapy Custom Source_ block and configure as follows:
- Set _Driver_ to `Guardsman,ipaddr=<SDR's IP address>`.
- Set _Output Type_ to `Complex Int16`.

The format of the _Driver_ string is `Guardsman` followed by a comma-separated list of parameters.
Available configuration options are:
- `ipaddr`: The IP address of the Guardsman SDR's control interface (**required**).
- `port`: The UDP port of the Guardsman SDR's control interface (default: 56789).
- `rcvbuf`: The size of the kernel UDP receive buffer, in bytes (default 16MB).
- `localipaddr`: The local IP address to bind the control/data socket to and to receive data from
    the SDR on (default: 0.0.0.0). If set to "0.0.0.0", the driver will automatically detect the
    local IP address used.
- `localport`: The local UDP port to bind the control/data socket to and to receive data from the
    SDR on (default: 0). If set to 0, the driver will automatically select an unused port.
- `timeout`: The timeout for all commands, in seconds (default 1 second). Each command is retried
    3 times.
- `statusInterval`: The status reporting interval in milliseconds (default: 100ms). 
- `keepaliveInterval`: The keepalive transmit interval in milliseconds (default: 1000ms).

## Limitations

- All channels within a stream must use the same sampling rate.
- Only IPv4 is supported.
- The Guardsman SDR Soapy application must be version 0.2.0 or later.
