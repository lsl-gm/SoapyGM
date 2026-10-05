# Guardsman SoapySDR driver

This is a SoapySDR driver for Guardsman SDRs.

## Building on Linux

You will need a C++23 toolchain and SoapySDR 0.8 (on Ubuntu this can be obtained with
`sudo apt install g++ libsoapysdr-dev`). Then build with:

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
- Set _Output Type_ to `Complex Int16`
- Set _Num Channels_ to `2`

The format of the _Driver_ string is `Guardsman` followed by a comma-separated list of parameters.
Available configuration options are:
- `ipaddr`: the SDR's IP address (**required**).
- `port`: the SDR's control interface UDP port.
- `rcvbuf`: the size of the kernel UDP receive buffer, in bytes (default 16MB).
- `localipaddr`: the local IP address to bind the control and data connection to. By default the
    driver will bind to 0.0.0.0 and auto-detect the IP address to configure the SDR to stream to.
- `localport`: the local UDP port to bind the control and data connection to.
- `timeout` the timeout for all commands, in seconds (default 1 second). Each command is retried
    3 times.

## Limitations

- This version only supports a single receive stream containing two channels.
- All channels must use the same sampling rate.
- Only IPv4 is supported.
