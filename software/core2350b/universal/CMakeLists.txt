cmake_minimum_required(VERSION 3.13)
set(S ${CMAKE_CURRENT_LIST_DIR}/../superimpose)
set(H ${CMAKE_CURRENT_LIST_DIR}/../v9968/core)
include(${S}/common/neo9990_sdk.cmake)
project(neo9990_universal C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()
set(T neo9990_universal)
set(NEO_FW_VERSION "v1.00" CACHE STRING "Universal firmware version")
add_executable(${T} src/main.c common/bus.c core/sms.c
    ${S}/common/dvi_out.c ${S}/common/platform.c ${S}/common/psram.c ${S}/common/settings.c
    ${S}/core/t9918.c ${S}/core/v9958.c ${S}/core/v9958_cmd.c ${S}/core/v9958_render.c
    ${S}/core/v9990.c ${S}/core/v9990_cmd.c ${S}/core/v9990_render.c
    ${H}/v9968.c ${H}/v9968_render.c ${H}/v9968_cmd.c ${H}/geo3d.c)
pico_generate_pio_header(${T} ${CMAKE_CURRENT_LIST_DIR}/common/bus.pio)
target_include_directories(${T} PRIVATE common core ${S}/common ${S}/core ${H})
target_compile_options(${T} PRIVATE -Wall -Wextra -Wno-unused-parameter -Os -fstack-usage)
target_compile_definitions(${T} PRIVATE NEO_CHIP_V9990=1 NEO_CHIP_SUPERIMPOSE=1
    NEO_FW_VERSION="${NEO_FW_VERSION}" PICO_USE_STACK_GUARDS=1 PICO_STACK_SIZE=4096 PICO_CORE1_STACK_SIZE=4096)
target_link_libraries(${T} pico_stdlib pico_multicore hardware_pio hardware_dma
    hardware_flash hardware_clocks hardware_pll hardware_vreg)
pico_enable_stdio_usb(${T} 1)
pico_enable_stdio_uart(${T} 0)
pico_set_binary_type(${T} copy_to_ram)
pico_add_extra_outputs(${T})
pico_add_linker_script_override_path(${T} ${CMAKE_CURRENT_LIST_DIR}/common GLOB_FILES)

# The host and SMS renderers and scanline composer must meet Superimpose's deadlines.
set_source_files_properties(src/main.c core/sms.c ${S}/core/v9958_render.c
    PROPERTIES COMPILE_OPTIONS "-O2")
