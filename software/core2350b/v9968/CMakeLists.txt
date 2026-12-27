cmake_minimum_required(VERSION 3.13)

include(${CMAKE_CURRENT_LIST_DIR}/common/neo9990_sdk.cmake)

project(neo9990_v9968 C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

# Self-contained build: everything this firmware needs sits under v9968/
# (common/ = board, bus, DVI output; core/ = the V9968 emulation and geo3d).
set(NEO_TARGET neo9990_v9968)
set(NEO_FW_VERSION "v1.02" CACHE STRING "Firmware version")
# I/O window: 88 = cartridge next to the host's VDP (88h-8Ch, geo3d 8Dh/8Fh),
# 98 = V9968 in place of the host's VDP (98h-9Ch, geo3d 9Dh/9Fh), as in openMSX.
set(NEO_V9968_IO "88" CACHE STRING "V9968 I/O base: 88 or 98")
if(NOT NEO_V9968_IO STREQUAL "88" AND NOT NEO_V9968_IO STREQUAL "98")
    message(FATAL_ERROR "NEO_V9968_IO must be 88 or 98")
endif()
# Register map at boot: "new" = current spec (R#20/R#21 locked after reset),
# "old" = the earlier map the first demos were written for.
set(NEO_V9968_SPEC "new" CACHE STRING "V9968 register map at boot: new or old")
if(NOT NEO_V9968_SPEC STREQUAL "new" AND NOT NEO_V9968_SPEC STREQUAL "old")
    message(FATAL_ERROR "NEO_V9968_SPEC must be new or old")
endif()

add_executable(${NEO_TARGET}
    src/main.c
    common/bus.c
    common/dvi_out.c
    common/platform.c
    core/v9968.c
    core/v9968_cmd.c
    core/v9968_render.c
    core/geo3d.c)

pico_generate_pio_header(${NEO_TARGET} ${CMAKE_CURRENT_LIST_DIR}/common/bus.pio)

target_include_directories(${NEO_TARGET} PRIVATE common core)
target_compile_options(${NEO_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter -O2)
target_compile_definitions(${NEO_TARGET} PRIVATE
    NEO_CHIP_V9968=1
    NEO_FW_VERSION="${NEO_FW_VERSION}"
    NEO_V9968_IO_STR="${NEO_V9968_IO}"
    V9968_PROF=1)                           # renderer stage timing for "stat"

if(NEO_V9968_IO STREQUAL "98")
    target_compile_definitions(${NEO_TARGET} PRIVATE NEO_V9968_IO_98=1)
endif()
if(NEO_V9968_SPEC STREQUAL "old")
    target_compile_definitions(${NEO_TARGET} PRIVATE NEO_V9968_SPEC_OLD=1)
endif()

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

# Execute from SRAM. Small helpers (memcpy, the blitters, geo3d) are easy to end
# up in flash by accident. Flash is read once, at boot.
pico_set_binary_type(${NEO_TARGET} copy_to_ram)

pico_add_extra_outputs(${NEO_TARGET})
