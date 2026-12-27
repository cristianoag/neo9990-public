/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * hires.c - V9958 high-resolution renderer test instructions.
 * Documents the host build command and generic-renderer buffer alignment.
 *
 * From superimpose/ after make:
 * gcc -O2 -Icore tests/hires.c core/v9958*.c -o build/hires
 * Run build/hires. The halfword offset selects the generic renderer.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#include <stdio.h>
#include <string.h>
#include "v9958.h"

static uint32_t seed = 0x23509990;
static uint32_t random_word(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static v9958_t v;
static uint8_t vram[V9958_VRAM_SIZE];
static _Alignas(4) uint16_t fast[644], reference[644];

int main(void) {
    v9958_init(&v, vram);
    for (unsigned i = 0; i < sizeof(vram); i++) vram[i] = random_word();
    for (unsigned mode = 5; mode <= 6; mode++) {
        for (unsigned trial = 0; trial < 10000; trial++) {
            for (unsigned r = 0; r < 28; r++) v.regs[r] = random_word();
            v.regs[0] = mode == 5 ? 8 : 10;
            v.regs[1] = 0x60 | (random_word() & 3);
            if (trial % 3) v.regs[20] &= ~8u;   /* normal MSX2 sprites */
            else v.regs[8] |= 2;                /* also exercise linear G6 */
            v.gamma = random_word() & 1;
            for (unsigned i = 0; i < 256; i++) v.palette[i] = random_word() & 0x7fff;
            v.pal_gen++;
            v9958_video_vblank_end(&v);
            unsigned y = 16 + random_word() % (v9958_display_height(&v) - 32);
            unsigned width = (trial & 1) ? 640 : 512;
            memset(fast, 0xa5, sizeof(fast));
            memset(reference, 0x5a, sizeof(reference));
            v9958_render_line(&v, y, fast + 2, width);
            v9958_render_line(&v, y, reference + 1, width);
            if (fast[1] != 0xa5a5 || fast[width + 2] != 0xa5a5) return 2;
            for (unsigned x = 0; x < width; x++) {
                if (fast[x + 2] != reference[x + 1]) {
                    fprintf(stderr, "G%u trial %u (%u,%u) %04x != %04x\n",
                            mode, trial, x, y, fast[x + 2], reference[x + 1]);
                    return 1;
                }
            }
        }
        printf("G%u matched 10000 lines\n", mode);
    }
    return 0;
}
