# Re-run CMake when VERSION changes, or the build keeps the old version string.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" FIRMWARE_VERSION)
string(STRIP "${FIRMWARE_VERSION}" FIRMWARE_VERSION)

# The CS4272 driver is master's (one copy): the codec starts exactly as under master.
set(MASTER_MAIN "${CMAKE_CURRENT_SOURCE_DIR}/../../master/main")

idf_component_register(
    SRCS
        "main.c"
        "${MASTER_MAIN}/src/bm_cs4272.c"
    REQUIRES
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
    PRIV_INCLUDE_DIRS
        "${MASTER_MAIN}/include"
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    FIRMWARE_NAME="noop"
    FIRMWARE_VERSION="${FIRMWARE_VERSION}"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
