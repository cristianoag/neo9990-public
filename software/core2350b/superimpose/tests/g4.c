/* SCREEN 5 two-page scrolling with a fixed footer. */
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
    const uint8_t regs[] = {0x16, 0x62, 0x3f, 0x80, 1, 0xef, 0x3f, 0, 0x28, 0x80, 0, 3};
    memcpy(v.regs, regs, sizeof regs);
    for (unsigned i = 0; i < sizeof vram; i++)
        vram[i] = (i * 73u) ^ (i >> 5) ^ (i >> 13);
    v.regs[25] = 3;
    for (unsigned page = 0; page < 2; page++) {
        v.regs[8] = 0x28;
        v.regs[23] = 4;
        v.regs[26] = 10 + 32 * page;
        v.regs[27] = 3;
        v9958_video_vblank_end(&v);
        fetches = 0;
        v9958_prefetch_patterns(&v);
        unsigned warm = fetches;
        uint32_t hash = 0;
        for (unsigned y = 0; y < 212; y++) {
            if (y == 188) {
                v.regs[8] = 0x2a;
                v.regs[23] = 12;
                v.regs[26] = 32;
                v.regs[27] = 0;
            }
            v9958_render_line(&v, y, line, 640);
            for (unsigned i = 0; i < 640; i++) hash = hash * 31u + line[i];
        }
        /* Pixel hashes from v1.14. Two blocks per pair of scrolling
         * rows and one per pair of footer rows. */
        assert(hash == (page ? 0xeedba440u : 0x8cf8c880u));
        assert(warm == 11 && fetches - warm == 188 + 12);
        printf("page %u, %u warm, %u active, hash %08x\n", page, warm, fetches - warm, hash);
    }
    return 0;
}
