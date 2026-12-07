# 32bit noop (ESP-IDF v5.5.1, esp32s3): starts the codec and sends IN1 + IN2 to both outputs through the
# ESP32-S3's I2S with no other processing (MODE: stereo, inside the codec), for telling the MCU's noise from
# the analog path's (../README.md section noop).
# S4 board (CS4272) only. Build with ../compile.sh s4 noop, flash with ../flash.sh s4 noop.
cmake_minimum_required(VERSION 3.16)

# compile.sh / flash.sh pass both from BOARD; noop knows only the S4 board.
if(NOT CODEC_CS4272 STREQUAL "1" OR NOT CODEC_CLOCK_MASTER STREQUAL "1")
    message(FATAL_ERROR "noop runs on the S4 board (CS4272) only: build it with ../compile.sh s4 noop "
                        "(got CODEC_CS4272='${CODEC_CS4272}', CODEC_CLOCK_MASTER='${CODEC_CLOCK_MASTER}')")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(noop)
