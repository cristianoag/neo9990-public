/* MMP.COM on MSX2. Compare aligned direct output with the scalar renderer
 * selected by a halfword-aligned buffer. No player or music files needed. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "v9958.h"

static v9958_t v;
static uint8_t ram[V9958_VRAM_SIZE];
static _Alignas(4) uint16_t direct[640], scalar[642];
static unsigned fetches, lines;

static void fetch(void *dst, const void *src, uint32_t len) {
    fetches++;
    memcpy(dst, src, len);
}

static void check(unsigned y) {
    v9958_render_line(&v, y, direct, 640);
    v9958_render_line(&v, y, scalar + 1, 640);
    assert(!memcmp(direct, scalar + 1, sizeof direct));
    lines++;
}

int main(void) {
    v9958_init(&v, ram);
    v9958_vram_fetch = fetch;
    const uint8_t regs[] = {4, 0x70, 3, 0x87, 2, 0x36, 7, 0xf0,
                            8, 0x80, 0, 0, 0xe1, 0x10};
    memcpy(v.regs, regs, sizeof regs);
    assert(v9958_mode(&v) == V9958_MODE_T2);
    for (unsigned i = 0; i < sizeof ram; i++) ram[i] = i * 73u ^ (i >> 4);
    for (unsigned phase = 0; phase < 2; phase++) {
        v9958_video_vblank_end(&v);
        v.blink_page = phase;
        fetches = 0;
        v9958_prefetch_patterns(&v);
        unsigned warm = fetches;
        assert(warm == (phase ? 18 : 20));
        for (unsigned y = 0; y < 212; y++) check(y);
        assert(fetches == warm);
    }
    /* Swap modes to exercise the shared glyph cache. Vary colour registers,
     * address masks, scroll wrap, gamma and colliding font/name cache sets. */
    for (unsigned i = 0; i < 4096; i++) {
        v.regs[0] = (i % 17) ? 4 : 0;
        v.regs[2] = i & 3;
        v.regs[3] = 0x80 | ((i >> 2) & 7);
        v.regs[4] = (i & 32) ? 8 : 2;
        v.regs[7] = i * 101;
        v.regs[12] = i * 37;
        v.regs[23] = i * 13;
        v.blink_page = (i & 64) != 0;
        v.gamma = (i & 128) != 0;
        check(i % 212);
    }
    printf("%u text lines and TEXT2 prefetch passed\n", lines);
}
