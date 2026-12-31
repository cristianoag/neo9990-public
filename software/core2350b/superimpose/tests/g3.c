/* SCREEN 4 split across banks, with alternating scroll pages and sprites. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "v9958.h"

static v9958_t v;
static uint8_t vram[V9958_VRAM_SIZE];
static uint16_t line[640];
static unsigned fetches;

static void fetch(void *dst, const void *src, uint32_t len) {
    fetches++;
    memcpy(dst, src, len);
}

int main(void) {
    v9958_init(&v, vram);
    v9958_vram_fetch = fetch;
    const uint8_t regs[] = {0x14, 0x62, 0x14, 0x7f, 7, 0x87, 3, 0xe0, 8, 0};
    memcpy(v.regs, regs, sizeof regs);
    for (unsigned i = 0; i < sizeof vram; i++) vram[i] = (i * 73u) ^ (i >> 5);
    for (unsigned page = 0; page < 2; page++) {
        v.regs[2] = 0x14 + page;
        v.regs[4] = 7 + 16 * page;
        v.regs[5] = 0x87 + 8 * page;
        v.regs[8] = 8;
        v.regs[27] = 3 * page;
        v9958_video_vblank_end(&v);
        fetches = 0;
        v9958_prefetch_patterns(&v);
        unsigned warm = fetches;
        uint32_t hash = 0;
        for (unsigned y = 0; y < 192; y++) {
            if (y == 175) {
                v.regs[2] = 0x0e;
                v.regs[8] = 10;
            }
            v9958_render_line(&v, y, line, 640);
            for (unsigned i = 0; i < 640; i++) hash = hash * 31u + line[i];
        }
        /* Reference pixels from the original demand-loaded renderer. */
        assert(hash == (page ? 0xefb77440u : 0x2a715180u));
        assert(warm <= 64 && fetches - warm <= 1); /* footer name block */
        printf("page %u, %u warm, %u active, hash %08x\n", page, warm, fetches - warm, hash);
    }
    return 0;
}
