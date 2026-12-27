cmake_minimum_required(VERSION 3.13)

include(${CMAKE_CURRENT_LIST_DIR}/common/neo9990_sdk.cmake)

project(neo9990_v9990 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

# Self-contained build: everything this firmware needs sits under v9990/
# (common/ = board, bus, DVI output; core/ = the V9990 emulation).
set(NEO_TARGET neo9990_v9990)
set(NEO_FW_VERSION "v1.03" CACHE STRING "Firmware version")

add_executable(${NEO_TARGET}
    src/main.c
    common/bus.c
    common/dvi_out.c
    common/platform.c
    common/psram.c
    core/v9990.c
    core/v9990_cmd.c
    core/v9990_render.c)

pico_generate_pio_header(${NEO_TARGET} ${CMAKE_CURRENT_LIST_DIR}/common/bus.pio)

target_include_directories(${NEO_TARGET} PRIVATE common core)
target_compile_options(${NEO_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter -O2)
target_compile_definitions(${NEO_TARGET} PRIVATE
    NEO_CHIP_V9990=1
    NEO_FW_VERSION="${NEO_FW_VERSION}")

target_link_libraries(${NEO_TARGET}
    pico_stdlib
    pico_multicore
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_pll
    hardware_vreg
)

# Console over USB CDC (the UART pins belong to the MSX bus).
pico_enable_stdio_usb(${NEO_TARGET} 1)
pico_enable_stdio_uart(${NEO_TARGET} 0)

# Execute from SRAM. Instruction fetches from flash stall whenever the QMI is
# busy with the PSRAM, and small helpers (memcpy, the blitters) are easy to end
# up in flash by accident. Flash is read once, at boot.
pico_set_binary_type(${NEO_TARGET} copy_to_ram)

pico_add_extra_outputs(${NEO_TARGET})
