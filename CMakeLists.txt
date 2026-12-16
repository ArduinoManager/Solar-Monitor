
cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()

set(sdkVersion 2.3.1)
set(toolchainVersion 13_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)

if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================

set(PICO_BOARD pico2_w CACHE STRING "Board type")

set(MBEDTLS_VERSION_MAJOR 3)
set(PICO_MBEDTLS_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/mbedtls_config.h")

# Pull in Raspberry Pi Pico SDK
include(pico_sdk_import.cmake)

project(Solar_Monitor C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Replace the SDK TLS implementation with the project version
get_target_property(PICO_LWIP_MBEDTLS_SOURCES pico_lwip_mbedtls INTERFACE_SOURCES)

list(FILTER PICO_LWIP_MBEDTLS_SOURCES EXCLUDE REGEX ".*/pico_lwip/altcp_tls_mbedtls\\.c$")

list(APPEND PICO_LWIP_MBEDTLS_SOURCES "${CMAKE_CURRENT_LIST_DIR}/altcp_tls_mbedtls.c")

set_property(TARGET pico_lwip_mbedtls PROPERTY INTERFACE_SOURCES "${PICO_LWIP_MBEDTLS_SOURCES}")

get_target_property(LWIP_MBEDTLS_SOURCES pico_lwip_mbedtls INTERFACE_SOURCES)
message(STATUS "LWIP_MBEDTLS_SOURCES = ${LWIP_MBEDTLS_SOURCES}")

message(STATUS "PROJECT MBEDTLS_VERSION_MAJOR = ${MBEDTLS_VERSION_MAJOR}")
message(STATUS "PROJECT PICO_MBEDTLS_PATH = ${PICO_MBEDTLS_PATH}")

# Add executable
add_executable(solar_monitor
    solar_monitor.c
    mqtt_client.c
    ina226.c
)

pico_set_program_name(solar_monitor "Solar_Monitor")
pico_set_program_version(solar_monitor "0.1")

# Enable standard output
pico_enable_stdio_uart(solar_monitor 1)
pico_enable_stdio_usb(solar_monitor 0)

target_include_directories(solar_monitor PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

# Link libraries
target_link_libraries(solar_monitor
    pico_stdlib
    pico_unique_id
    hardware_i2c
    pico_cyw43_arch_lwip_poll
    pico_lwip_mqtt
    pico_lwip_mbedtls
    pico_mbedtls
)

pico_add_extra_outputs(solar_monitor)
