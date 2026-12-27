/* Compare cold and prefetched SCREEN 2 frames using the captured registers.
 * gcc -O2 -Icore tests/patterns.c core/v9958*.c -o build/patterns
 */
#include <assert.h>
#include <string.h>
#include "v9958.h"

static v9958_t v;
static uint8_t vram[V9958_VRAM_SIZE];
static uint16_t reference[192][640], line[640];
static unsigned fetches;

static void fetch(void *dst, const void *src, uint32_t len) {
    fetches++;
    memcpy(dst, src, len);
}

int main(void) {
    v9958_init(&v, vram);
    v9958_vram_fetch = fetch;
    const uint8_t regs[] = {2, 0xe2, 0x0e, 0x7f, 7, 0x76, 3, 0xe0, 8, 0};
    memcpy(v.regs, regs, sizeof regs);
    for (unsigned i = 0; i < sizeof vram; i++) vram[i] = (i * 73u) ^ (i >> 5);
    v9958_video_vblank_end(&v);
    for (unsigned y = 0; y < 192; y++)
        v9958_render_line(&v, y, reference[y], 640);
    assert(fetches > 0);
    v9958_video_vblank_end(&v);
    fetches = 0;
    v9958_prefetch_patterns(&v);
    assert(fetches == 64);
    for (unsigned y = 0; y < 192; y++) {
        v9958_render_line(&v, y, line, 640);
        assert(!memcmp(line, reference[y], sizeof line));
    }
    assert(fetches == 64);
    /* All 256 tile bit patterns, including a partial final tile. */
    v.regs[8] |= 2; /* sprites off */
    v.gamma = false;
    v.palette[1] = 0;
    v.palette[2] = 0x7fff;
    v.pal_gen++;
    for (unsigned i = 0; i < 256; i++) {
        vram[0x3800 + i] = i;
        vram[0x2000 + i * 8] = i;
        vram[i * 8] = 0x21;
    }
    v9958_video_vblank_end(&v);
    v9958_prefetch_patterns(&v);
    for (unsigned shift = 0; shift < 8; shift++) {
        v.regs[27] = shift;
        for (unsigned row = 0; row < 8; row++) {
            v9958_render_line(&v, row * 8, line, 640);
            for (unsigned x = 0; x < 256 - shift; x++) {
                unsigned pat = 32 * row + x / 8;
                unsigned p = 64 + 2 * (x + shift);
                assert((line[p] != 0) == !!(pat & (0x80u >> (x & 7))));
                assert(line[p] == line[p + 1]);
            }
        }
    }
    return 0;
}
