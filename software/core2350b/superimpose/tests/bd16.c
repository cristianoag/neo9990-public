/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * bd16.c - V9990 BD16 rendering regression test.
 * Checks direct-color conversion, transparency, scrolling and scanline bounds.
 *
 * Host build (from superimpose):
 * gcc -std=c11 -O2 -Icore tests/bd16.c core/v9990*.c -o build/bd16
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#include <stdio.h>
#include <string.h>
#include "v9990.h"

static v9990_t v;
static uint8_t ram[V9990_VRAM_SIZE];
static _Alignas(4) uint16_t output[644];

static uint16_t pixel(unsigned grb) {
    if (grb & 0x8000) return V9990_KEY_RGB565;
    unsigned green = grb >> 10;
    return ((grb & 0x3e0) << 6) | ((green * 2 + green / 16) << 5) | (grb & 31);
}

int main(void) {
    v9990_init(&v, ram);
    /* MSX in a Row, B3 BD16, 512 by 424 with cursors disabled. */
    v.regs[6] = 0x97;
    v.regs[7] = 0x06;
    v.regs[8] = 0xc2;
    if (v9990_display_height(&v) != 424 || v9990_image_width(&v) != 512) return 1;

    /* All 65536 inputs, four single-YS rows and four opaque rows.
     * Vary scroll to wrap across the end of each row. */
    for (unsigned y = 0; y < 136; y++) {
        for (unsigned x = 0; x < 512; x++) {
            unsigned i = y * 512 + x;
            unsigned grb = (i * 197u) & (y < 128 ? 65535u : 32767u);
            if (y >= 128 && y < 132 && x == y) grb |= 0x8000;
            v.vram[i] = grb;
            v.vram1[i] = grb >> 8;
        }
        for (unsigned test = 0; test < 16; test++) {
            unsigned scroll = (test < 8 ? 0 : 504) + (test & 7);
            v.regs[V9990_R_SCROLL_AX_LO] = scroll & 7;
            v.regs[V9990_R_SCROLL_AX_HI] = scroll >> 3;
            for (unsigned align = 0; align < 2; align++) {
                uint16_t *out = output + 2 - align;
                memset(output, 0xa5, sizeof output);
                v9990_render_line(&v, y, out, 640);
                if (out[-1] != 0xa5a5 || out[640] != 0xa5a5) return 2;
                bool key = false;
                for (unsigned x = 0; x < 640; x++) {
                    unsigned i = 512 * y + ((x + scroll - 64) & 511);
                    uint16_t expected = x < 64 || x >= 576 ? 0 :
                        pixel(v.vram[i] | ((unsigned)v.vram1[i] << 8));
                    key |= expected == V9990_KEY_RGB565;
                    if (out[x] != expected) {
                        fprintf(stderr, "y=%u x=%u scroll=%u got %04x expected %04x\n",
                                y, x, scroll, out[x], expected);
                        return 3;
                    }
                }
                if (key != v9990_line_has_key(&v)) return 4;
            }
        }
    }
    /* Repeated palette writes, multiple YS entries and the last removal. */
    v9990_render_line(&v, 200, output, 640);
    for (unsigned step = 0; step < 5; step++) {
        v.regs[V9990_R_PALETTE_PTR] = (step == 2 || step == 4) ? 4 : 0;
        v9990_write_port(&v, V9990_PORT_PALETTE_DATA, step < 3 ? 0x80 : 0);
        if (v9990_line_has_key(&v) != (step < 4)) return 5;
    }
    puts("4352 BD16 lines and palette YS tracking passed");
    return 0;
}
