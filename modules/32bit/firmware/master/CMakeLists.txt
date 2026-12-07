# 32bit master (ESP-IDF v5.5.1, esp32s3). Build with ../compile.sh master.
# No MIDI in this firmware, so no JP1 setting.
cmake_minimum_required(VERSION 3.16)

# Board: -D CODEC_CLOCK_MASTER=1 for the ES1 and S4 boards (Y2 clocks the ES8388, codec = I2S master, ESP32-S3 =
# slave), 0 for the S3 board (ESP32-S3 makes MCLK on GPIO21). compile.sh / flash.sh pass it from BOARD.
if(NOT DEFINED CODEC_CLOCK_MASTER)
    set(CODEC_CLOCK_MASTER 0)
endif()
if(NOT CODEC_CLOCK_MASTER MATCHES "^[01]$")
    message(FATAL_ERROR "CODEC_CLOCK_MASTER must be 0 or 1, got '${CODEC_CLOCK_MASTER}'")
endif()
# -D CODEC_CS4272=1 for the S4 board (CS4272 clock master on its 24.576 MHz oscillator, 48 kHz, S4 pins;
# needs CODEC_CLOCK_MASTER=1). compile.sh / flash.sh pass both from BOARD (s4 / s3 / es1).
if(NOT DEFINED CODEC_CS4272)
    set(CODEC_CS4272 0)
endif()
if(NOT CODEC_CS4272 MATCHES "^[01]$")
    message(FATAL_ERROR "CODEC_CS4272 must be 0 or 1, got '${CODEC_CS4272}'")
endif()
if(CODEC_CS4272 AND NOT CODEC_CLOCK_MASTER)
    message(FATAL_ERROR "CODEC_CS4272=1 needs CODEC_CLOCK_MASTER=1 (the CS4272 makes the I2S clocks)")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(master)
