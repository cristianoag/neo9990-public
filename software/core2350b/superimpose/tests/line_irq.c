/* Host regression for line IRQs in the bottom border and vertical blank.
 * gcc -O2 -Icore -Icommon tests/line_irq.c core/v9990.c core/v9990_cmd.c -o build/line_irq
 */
#include <assert.h>
#include <stdio.h>
#include "dvi_out.h"
#include "v9990.h"

static v9990_t v;
static uint8_t vram[V9990_VRAM_SIZE];

static void compare(void *chip, unsigned line) {
    v9990_video_line_compare(chip, line);
}

static void check_frame(unsigned target) {
    const dvi_vdp_t video = { .vdp = &v, .blank_line = compare };
    v9990_init(&v, vram);
    v9990_write_port(&v, V9990_PORT_REG_SELECT, 6);
    const uint8_t regs[] = { 5, 0, 2, 7, target & 255, target >> 8 };
    for (unsigned i = 0; i < sizeof regs; ++i)
        v9990_write_port(&v, V9990_PORT_REG_DATA, regs[i]);
    assert(v9990_display_height(&v) == 212);
    v9990_video_vblank_end(&v);
    for (unsigned i = 0; i < 212; ++i)
        v9990_video_line_start(&v, i);
    assert(!v9990_irq_pending(&v));
    v9990_video_vblank_start(&v);
    assert(v9990_read_port(&v, 6) == V9990_INT_VI);
    v9990_write_port(&v, 6, V9990_INT_VI);

    /* 28 bottom border scans, 45 DVI blank scans, 28 top border scans. */
    dvi_blank_clock_t clock = { 212, 2, 0 };
    for (unsigned scan = 0; scan < 101; ++scan) {
        if (scan == 101 - 2 * DVI_LINE_BUFFERS) v9990_video_vblank_end(&v);
        unsigned scroll_line = v.cur_line;
        dvi_blank_tick(&clock, &video);
        assert(v.cur_line == scroll_line);
        assert(v.status & V9990_ST_VR);
        bool match = scan == (target - 212) * 2;
        assert(v9990_irq_pending(&v) == match);
        assert(v9990_read_port(&v, 6) == (match ? V9990_INT_HI : 0));
        if (match) v9990_write_port(&v, 6, V9990_INT_HI);
    }
    v9990_video_line_start(&v, 0);
    assert(!(v.status & V9990_ST_VR));
    assert(!v9990_irq_pending(&v));
}

int main(void) {
    check_frame(212);
    check_frame(227);
    check_frame(260);
    puts("Blanking line IRQs passed");
}
