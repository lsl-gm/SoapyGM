#!/usr/bin/env python3
# -*- coding: utf-8 -*-

#
# SPDX-License-Identifier: GPL-3.0
#
# GNU Radio Python Flow Graph
# Title: X111 SoapySDR demo
# Author: LS
# GNU Radio version: 3.10.9.2

from PyQt5 import Qt
from gnuradio import qtgui
from gnuradio import analog
from gnuradio import blocks
from gnuradio import gr
from gnuradio.filter import firdes
from gnuradio.fft import window
import sys
import signal
from PyQt5 import Qt
from argparse import ArgumentParser
from gnuradio.eng_arg import eng_float, intx
from gnuradio import eng_notation
from gnuradio import soapy



class X111(gr.top_block, Qt.QWidget):

    def __init__(self):
        gr.top_block.__init__(self, "X111 SoapySDR demo", catch_exceptions=True)
        Qt.QWidget.__init__(self)
        self.setWindowTitle("X111 SoapySDR demo")
        qtgui.util.check_set_qss()
        try:
            self.setWindowIcon(Qt.QIcon.fromTheme('gnuradio-grc'))
        except BaseException as exc:
            print(f"Qt GUI: Could not set Icon: {str(exc)}", file=sys.stderr)
        self.top_scroll_layout = Qt.QVBoxLayout()
        self.setLayout(self.top_scroll_layout)
        self.top_scroll = Qt.QScrollArea()
        self.top_scroll.setFrameStyle(Qt.QFrame.NoFrame)
        self.top_scroll_layout.addWidget(self.top_scroll)
        self.top_scroll.setWidgetResizable(True)
        self.top_widget = Qt.QWidget()
        self.top_scroll.setWidget(self.top_widget)
        self.top_layout = Qt.QVBoxLayout(self.top_widget)
        self.top_grid_layout = Qt.QGridLayout()
        self.top_layout.addLayout(self.top_grid_layout)

        self.settings = Qt.QSettings("GNU Radio", "X111")

        try:
            geometry = self.settings.value("geometry")
            if geometry:
                self.restoreGeometry(geometry)
        except BaseException as exc:
            print(f"Qt GUI: Could not restore geometry: {str(exc)}", file=sys.stderr)

        ##################################################
        # Variables
        ##################################################
        self.samp_rate = samp_rate = 2083334
        self.sdrIpAddr = sdrIpAddr = "192.168.10.8"
        self.Frequency = Frequency = 700*1e6
        self.Bandwidth = Bandwidth = max(0.8*samp_rate, 200000)

        ##################################################
        # Blocks
        ##################################################

        self.soapy_custom_sink_0 = None
        dev = 'driver=' + 'Guardsman,ipaddr="+sdrIpAddr'
        stream_args = ''
        tune_args = ['', '']
        settings = ['', '']
        self.soapy_custom_sink_0 = soapy.sink(dev, "sc16",
                                2, '',
                                stream_args, tune_args, settings)
        self.soapy_custom_sink_0.set_sample_rate(0, samp_rate)
        self.soapy_custom_sink_0.set_bandwidth(0, Bandwidth)
        self.soapy_custom_sink_0.set_antenna(0, 'TX')
        self.soapy_custom_sink_0.set_frequency(0, Frequency)
        self.soapy_custom_sink_0.set_frequency_correction(0, 0)
        self.soapy_custom_sink_0.set_gain(0, (-20))
        self.soapy_custom_sink_0.set_dc_offset(0, 0)
        self.soapy_custom_sink_0.set_iq_balance(0, 0)
        self.soapy_custom_sink_0.set_bandwidth(1, Bandwidth)
        self.soapy_custom_sink_0.set_antenna(1, 'TX')
        self.soapy_custom_sink_0.set_frequency(1, Frequency)
        self.soapy_custom_sink_0.set_frequency_correction(1, 0)
        self.soapy_custom_sink_0.set_gain(1, (-20))
        self.soapy_custom_sink_0.set_dc_offset(1, 0)
        self.soapy_custom_sink_0.set_iq_balance(1, 0)
        self.blocks_complex_to_interleaved_short_0_0 = blocks.complex_to_interleaved_short(True,32767)
        self.blocks_complex_to_interleaved_short_0 = blocks.complex_to_interleaved_short(True,32767)
        self.analog_sig_source_x_0_0 = analog.sig_source_c(samp_rate, analog.GR_COS_WAVE, 50000, 0.1, 0, 0)
        self.analog_sig_source_x_0 = analog.sig_source_c(samp_rate, analog.GR_COS_WAVE, 100000, 0.1, 0, 0)


        ##################################################
        # Connections
        ##################################################
        self.connect((self.analog_sig_source_x_0, 0), (self.blocks_complex_to_interleaved_short_0, 0))
        self.connect((self.analog_sig_source_x_0_0, 0), (self.blocks_complex_to_interleaved_short_0_0, 0))
        self.connect((self.blocks_complex_to_interleaved_short_0, 0), (self.soapy_custom_sink_0, 0))
        self.connect((self.blocks_complex_to_interleaved_short_0_0, 0), (self.soapy_custom_sink_0, 1))


    def closeEvent(self, event):
        self.settings = Qt.QSettings("GNU Radio", "X111")
        self.settings.setValue("geometry", self.saveGeometry())
        self.stop()
        self.wait()

        event.accept()

    def get_samp_rate(self):
        return self.samp_rate

    def set_samp_rate(self, samp_rate):
        self.samp_rate = samp_rate
        self.set_Bandwidth(max(0.8*self.samp_rate, 200000))
        self.analog_sig_source_x_0.set_sampling_freq(self.samp_rate)
        self.analog_sig_source_x_0_0.set_sampling_freq(self.samp_rate)

    def get_sdrIpAddr(self):
        return self.sdrIpAddr

    def set_sdrIpAddr(self, sdrIpAddr):
        self.sdrIpAddr = sdrIpAddr

    def get_Frequency(self):
        return self.Frequency

    def set_Frequency(self, Frequency):
        self.Frequency = Frequency
        self.soapy_custom_sink_0.set_frequency(0, self.Frequency)
        self.soapy_custom_sink_0.set_frequency(1, self.Frequency)

    def get_Bandwidth(self):
        return self.Bandwidth

    def set_Bandwidth(self, Bandwidth):
        self.Bandwidth = Bandwidth
        self.soapy_custom_sink_0.set_bandwidth(0, self.Bandwidth)
        self.soapy_custom_sink_0.set_bandwidth(1, self.Bandwidth)




def main(top_block_cls=X111, options=None):

    qapp = Qt.QApplication(sys.argv)

    tb = top_block_cls()

    tb.start()

    tb.show()

    def sig_handler(sig=None, frame=None):
        tb.stop()
        tb.wait()

        Qt.QApplication.quit()

    signal.signal(signal.SIGINT, sig_handler)
    signal.signal(signal.SIGTERM, sig_handler)

    timer = Qt.QTimer()
    timer.start(500)
    timer.timeout.connect(lambda: None)

    qapp.exec_()

if __name__ == '__main__':
    main()
