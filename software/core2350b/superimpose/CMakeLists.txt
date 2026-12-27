cmake_minimum_required(VERSION 3.13)

include(${CMAKE_CURRENT_LIST_DIR}/common/neo9990_sdk.cmake)

project(neo9990_superimpose C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

# Self-contained build: everything this firmware needs sits under superimpose/
# (copies of the V9990 firmware's common/ and core/ files, changed for this test).
set(NEO_TARGET neo9990_superimpose)
set(NEO_FW_VERSION "v1.11" CACHE STRING "Firmware version")

add_executable(${NEO_TARGET}
    src/main.c
    common/bus.c
    common/dvi_out.c
    common/platform.c
    common/psram.c
    common/settings.c
    core/t9918.c
    core/v9958.c
    core/v9958_cmd.c
    core/v9958_render.c
    core/v9990.c
    core/v9990_cmd.c
    core/v9990_render.c)

pico_generate_pio_header(${NEO_TARGET} ${CMAKE_CURRENT_LIST_DIR}/common/bus.pio)

target_include_directories(${NEO_TARGET} PRIVATE common core)
target_compile_options(${NEO_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter -O2)
# NEO_CHIP_V9990 selects the V9990 parts of platform.c (PSRAM console command)
target_compile_definitions(${NEO_TARGET} PRIVATE
    NEO_CHIP_V9990=1
    NEO_CHIP_SUPERIMPOSE=1
    NEO_FW_VERSION="${NEO_FW_VERSION}")

target_link_libraries(${NEO_TARGET}
    pico_stdlib
    pico_multicore
    hardware_pio
    hardware_dma
    hardware_flash
    hardware_clocks
    hardware_pll
    hardware_vreg
)

# Console over USB CDC (the UART pins belong to the MSX bus).
pico_enable_stdio_usb(${NEO_TARGET} 1)
pico_enable_stdio_uart(${NEO_TARGET} 0)

# Execute from SRAM, as the other firmwares do (flash is read once, at boot).
pico_set_binary_type(${NEO_TARGET} copy_to_ram)

pico_add_extra_outputs(${NEO_TARGET})
