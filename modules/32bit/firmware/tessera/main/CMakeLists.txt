# MIDI_RX_INVERT is checked in the project CMakeLists.txt.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" FIRMWARE_VERSION)
string(STRIP "${FIRMWARE_VERSION}" FIRMWARE_VERSION)

idf_component_register(
    SRCS
        "main.c"
        "src/bm_audio.c"
        "src/bm_button.c"
        "src/bm_cv.c"
        "src/bm_es8388.c"
        "src/bm_led.c"
        "src/bm_midi.c"
        "src/lib/bm_motion_recorder.c"
        "src/lib/bm_utils.c"
        "src/audio/bm_mosaic.c"
        "src/audio/bm_ladder.c"
        "src/audio/bm_space.c"
        "src/audio/bm_glue.c"
        "src/apps/bm_app_tessera.c"
    REQUIRES
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_ledc
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_adc
        esp_psram
        esp_timer
        vfs
    INCLUDE_DIRS
        "include"
    LDFRAGMENTS
        "linker.lf"
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    CODEC_CLOCK_MASTER=${CODEC_CLOCK_MASTER}
    MIDI_RX_INVERT=${MIDI_RX_INVERT}
    FIRMWARE_NAME="tessera"
    FIRMWARE_VERSION="${FIRMWARE_VERSION}"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
