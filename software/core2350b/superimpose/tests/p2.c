/* P2 editor mode. Check each output pixel using logical VRAM addresses. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "v9990_vram.h"

static v9990_t v;
static uint8_t ram[V9990_VRAM_SIZE];
static uint16_t out[642];

static uint16_t tile(unsigned x, unsigned y) {
    unsigned name = V9990_P2_PNT + 2 * ((y / 8) * 128 + x / 8);
    unsigned pat = (ram[name] | ram[name + 1] << 8) & 8191;
    unsigned address = (pat / 64 * 8 + y % 8) * 256 + pat % 64 * 4 + x % 8 / 2;
    unsigned byte = v9990_vram_read_bx(&v, address);
    unsigned index = (x & 1) ? byte & 15 : byte >> 4;
    unsigned bank = (v.regs[13] >> (2 * (address & 1))) & 3;
    return v.palette_rgb565[index ? 16 * bank + index : v.regs[15]];
}

int main(void) {
    v9990_init(&v, ram);
    v.regs[6] = 0x55;
    v.regs[8] = 0xc2;
    v.regs[15] = 37;
    for (unsigned i = 0; i < 64; i++) v.palette_rgb565[i] = 701 * i;
    v.palette_rgb565[12] = V9990_KEY_RGB565;
    for (unsigned i = 0; i < sizeof ram; i++) ram[i] = i * 79u ^ (i >> 7);
    for (unsigned shift = 0; shift < 16; shift++) {
        unsigned scroll = 1016 + shift;
        v.regs[19] = scroll & 7;
        v.regs[20] = scroll >> 3;
        v.regs[13] = shift;
        for (unsigned y = 0; y < 212; y++) {
            out[0] = out[641] = 0xabcd;
            v9990_render_line(&v, y, out + 1, 640);
            assert(out[0] == 0xabcd && out[641] == 0xabcd);
            for (unsigned x = 0; x < 640; x++) {
                uint16_t expected = x < 64 || x >= 576 ? v.palette_rgb565[37]
                    : tile((x - 64 + scroll) & 1023, y);
                assert(out[x + 1] == expected);
            }
        }
    }

    /* A behind-plane sprite shows only through index zero. Give index
     * one the same RGB value as the backdrop to catch colour-based tests. */
    memset(ram, 0, sizeof ram);
    v.frame++;
    v.regs[8] = 0x82;
    v.regs[13] = v.regs[19] = v.regs[20] = 0;
    v.palette_rgb565[1] = v.palette_rgb565[37];
    for (unsigned i = 0; i < 4; i++) v9990_vram_write(&v, 256 + i, 0x10);
    for (unsigned i = 0; i < 8; i++) v9990_vram_write(&v, 8 + i, 0x22);
    uint8_t *sat = ram + 0x3fe00;
    sat[1] = 1;
    sat[2] = 16;
    for (unsigned front = 0; front < 2; front++) {
        sat[3] = front ? 0 : V9990_SPR_PR1;
        v9990_render_line(&v, 1, out, 640);
        for (unsigned x = 0; x < 16; x++)
            assert(out[80 + x] == v.palette_rgb565[front || (x & 1) ? 2 : 37]);
    }
    puts("3392 P2 lines and sprite priority passed");
}
