/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * main.c - V9968 firmware (MSX2+ class VDP with the geo3d v2.0 coprocessor).
 *
 * Work split
 *   core0 : DVI scan-out interrupt, scanline renderer, USB console
 *   core1 : MSX bus events and the command engine (common/bus.c)
 *   PIO   : port decode, /WAIT + /BUSDIR, data bus (common/bus.pio)
 * Video memory: 256KB, all in SRAM. The PSRAM is not used by this firmware.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "board_pins.h"
#include "bus.h"
#include "dvi_out.h"
#include "platform.h"
#include "v9968.h"

static v9968_t v9968;
static geo3d_t v9968_geo;
static uint8_t v9968_vram[V9968_VRAM_SIZE] __attribute__((aligned(4)));
static dvi_vdp_t video;

uint32_t __not_in_flash_func(v9968_prof_now)(void) { return timer_hw->timerawl; }
/* Cycle counter of the calling core, switched on in main() */
uint32_t __not_in_flash_func(v9968_prof_cycles)(void) { return *(volatile uint32_t *)0xE0001004u; }
static void enable_cycle_counter(void) {
    *(volatile uint32_t *)0xE000EDFCu |= 1u << 24;          /* DEMCR.TRCENA */
    *(volatile uint32_t *)0xE0001000u |= 1u;                /* DWT_CTRL.CYCCNTENA */
}

/* ---- video callbacks ---- */

static unsigned __not_in_flash_func(v9968_height)(const void *v) { return v9968_display_height(v); }
static void __not_in_flash_func(v9968_vbs)(void *v) { v9968_video_vblank_start(v); }
static void __not_in_flash_func(v9968_vbe)(void *v) { v9968_video_vblank_end(v); }
static void __not_in_flash_func(v9968_line)(void *v, unsigned n) { v9968_video_line(v, n); }
static void __not_in_flash_func(v9968_hblank)(void *v, bool on) {
    v9968_t *p = v;
    if (on) V9968_SET_BITS(p->video_status, V9968_S2_HR);
    else    V9968_CLR_BITS(p->video_status, V9968_S2_HR);
}

static void __not_in_flash_func(set_border)(uint16_t bd) {
    for (uint i = 0; i < DVI_WIDTH; i++) dvi_lines.border.px[i] = bd;
}

/* Console: "spec" shows the register map, "spec old|new" selects it for the
 * next reset of the MSX (the chip is reset by core1, not from here). */
static int chip_cmd(const char *line) {
    if (strncmp(line, "spec", 4) != 0) return 0;
    if (strstr(line, "old")) v9968_set_spec_old(&v9968, true);
    else if (strstr(line, "new")) v9968_set_spec_old(&v9968, false);
    printf("V9968 register map: %s now, %s after the next MSX reset\n",
           v9968.spec_old ? "old" : "new", v9968.spec_next ? "old" : "new");
    return 1;
}

/* Line n starts rendering V9968_LINES_AHEAD VDP lines before it is scanned out.
 * Starting only after the previous line (the tightest schedule) leaves about
 * 31.7 us per line, which scenes dense with mode 3 sprites exceed in bursts;
 * the head start soaks those up. The price is that register changes made by a
 * line interrupt appear that many lines later than on the real cartridge. */
#define V9968_LINES_AHEAD 2           /* at most DVI_LINE_BUFFERS - 2 */

static void __not_in_flash_func(render_loop)(void) {
    uint32_t frame = dvi_lines.frame;
    uint32_t next = 0;

    for (;;) {
        uint32_t f = dvi_lines.frame;
        if (f != frame) {
            frame = f;
            next = 0;
            set_border(v9968_backdrop_rgb565(&v9968));
            neo_console_poll(chip_cmd);
        }
        int32_t pos = dvi_lines.pos;
        int32_t scale = (int32_t)dvi_lines.scale;
        uint32_t height = dvi_lines.src_height;
        /* never before the frame has started (vertical blank ends at -scale) */
        int32_t start = ((int32_t)next - V9968_LINES_AHEAD) * scale - 1;
        if (start < -scale) start = -scale;
        if (next < height && pos >= start && pos < (int32_t)height * scale) {
            /* behind schedule: the line is already on screen */
            if (pos >= (int32_t)next * scale) dvi_lines.render_late++;
            uint32_t t0 = timer_hw->timerawl;
            v9968_render_line(&v9968, next,
                              dvi_lines.line[next & (DVI_LINE_BUFFERS - 1)].px,
                              DVI_WIDTH);
            uint32_t dt = timer_hw->timerawl - t0;
            dvi_lines.render_lines++;
            dvi_lines.render_us += dt;
            if (dt > dvi_lines.render_max_us) dvi_lines.render_max_us = dt;
            next++;
        }
    }
}

int main(void) {
    neo_release_bus_outputs();
    neo_init_clocks();
    stdio_init_all();
    enable_cycle_counter();

    printf("NEO9990 V9968 + geo3d " NEO_FW_VERSION ", ports %sh, %s register map, clk_sys %lu Hz\n",
           NEO_V9968_IO_STR,
#ifdef NEO_V9968_SPEC_OLD
           "old",
#else
           "new",
#endif
           (unsigned long)clock_get_hz(clk_sys));

    v9968_init(&v9968, v9968_vram, &v9968_geo);
    bus_init(&v9968);
    video = (dvi_vdp_t){ &v9968, v9968_height, v9968_vbs, v9968_vbe, v9968_line,
                         v9968_hblank, true };

    multicore_launch_core1(bus_core1_main);
    dvi_out_start(&video);
    render_loop();
}
