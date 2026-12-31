/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * v9958_render.c - V9958 renderer: one display line into an RGB565 line buffer.
 *
 * Covered:
 *   - TEXT1/2 (with blink), MULTICOLOR, GRAPHIC1-7, YJK and YJK+palette, and
 *     the 256-colour extended palette (EPAL)
 *   - V9958 horizontal scroll (R#26/R#27, two pages with SP2, MSK), R#23,
 *     vertical display adjust (as in the RTL), even/odd pages and flat
 *     interlace (both fields shown as one progressive picture)
 *   - sprite modes 1 and 2 (CC/IC, EC, 16 per line with S16, priority shuffle)
 *     and the V9968 sprite mode 3 (64 planes, 16 per line, scaled from a
 *     GRAPHIC4 page, flipping, palette sets, 25/50/75% transparency)
 *   - S#0 (5S, C, the overflowing plane) and the collision coordinates
 *
 * Address formulas and pixel rules come from vdp_timing_control_screen_mode.v,
 * vdp_sprite_*.v and vdp_color_palette.v.
 *
 * Third-party origin: follows HRA!'s V9968 RTL, Copyright (C) 2025 Takayuki
 * Hara, and is used under that project's conditions, including its
 * non-commercial clause. See software/core2350b/THIRD_PARTY_NOTICES.md.
 *
 * Project contributions are licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 * Third-party RTL-derived material retains its original terms as noted above.
 */
#include <string.h>
#include "v9958.h"

#define LINE_MAX 512

/* Optional stage timing (the firmware defines V9958_PROF and the clock):
 * 0 background, 1 colours, 2 sprites, 3 output; inside 2: 4 sprite
 * selection, 5 sprite drawing (the rest is composition). */
#ifdef V9958_PROF
uint32_t v9958_prof_now(void);
volatile uint32_t v9958_prof_us[6];
#define PROF_MARK(i) do { uint32_t t_ = v9958_prof_now(); v9958_prof_us[i] += t_ - prof_t; prof_t = t_; } while (0)
#define PROF_START() uint32_t prof_t = v9958_prof_now()
#define PROF_SUB(i, t0) do { uint32_t t_ = v9958_prof_now(); v9958_prof_us[i] += t_ - (t0); (t0) = t_; } while (0)
#else
#define PROF_MARK(i) do { } while (0)
#define PROF_START() do { } while (0)
#define PROF_SUB(i, t0) do { (void)(t0); } while (0)
#endif

static uint16_t line_c15[LINE_MAX];       /* composed line, 0RRRRRGGGGGBBBBB */
static uint8_t  bg_idx[LINE_MAX];         /* palette modes: palette index */

/* sprites, 256-dot resolution: one word per dot, 0 where no sprite */
#define SPR_ON 0x8000u                    /* | mode 3 transparency << 8 | {palette set, colour} */
static uint16_t spr_px[256];
static uint8_t  spr_group[256];           /* mode 1/2: owner of each occupied dot */
static unsigned spr_lo, spr_hi;           /* dots with a sprite lie in [lo, hi] */

#ifdef V9958_PROF
/* sprites drawn, sprite dots, dots composed, mixes, sprites selected */
volatile uint32_t v9958_prof_cnt[5];
/* CPU cycles (bench): clearing + start of the draw, mode 3 dot runs, composing */
volatile uint32_t v9958_prof_cyc[3];
uint32_t v9958_prof_cycles(void);
#define PROF_CNT(i, n) (v9958_prof_cnt[i] += (n))
#define PROF_CYC_START() uint32_t cyc_t = v9958_prof_cycles()
#define PROF_CYC(i) do { uint32_t c_ = v9958_prof_cycles(); v9958_prof_cyc[i] += c_ - cyc_t; cyc_t = c_; } while (0)
#define PROF_CYC_SKIP() (cyc_t = v9958_prof_cycles())
#else
#define PROF_CNT(i, n) do { } while (0)
#define PROF_CYC_START() do { } while (0)
#define PROF_CYC(i) do { } while (0)
#define PROF_CYC_SKIP() do { } while (0)
#endif

/* ------------------------------------------------------------------ */
/* Colours                                                             */
/* ------------------------------------------------------------------ */

static const uint8_t gamma5[32] = {           /* gamma_table >> 3 */
    0, 1, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,
    18, 19, 20, 21, 22, 23, 23, 24, 25, 26, 27, 28, 29, 30, 31, 31,
};
static const uint8_t gamma6[32] = {           /* gamma_table >> 2 */
    0, 3, 6, 9, 11, 13, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34,
    36, 38, 40, 42, 44, 46, 47, 49, 51, 53, 55, 56, 58, 60, 62, 63,
};

static inline uint16_t c15_to_565(bool gamma, uint16_t c) {
    unsigned r = (c >> 10) & 31, g = (c >> 5) & 31, b = c & 31;
    if (gamma) return (uint16_t)((gamma5[r] << 11) | (gamma6[g] << 5) | gamma5[b]);
    return (uint16_t)((r << 11) | (g << 6) | ((g >> 4) << 5) | b);
}

/* GRAPHIC7 fixed colours: GGGRRRBB */
static inline uint16_t g7_c15(uint8_t c) {
    unsigned g = c >> 5, r = (c >> 2) & 7, b = c & 3;
    unsigned r5 = (r << 2) | (r >> 1), g5 = (g << 2) | (g >> 1);
    unsigned b5 = (b << 3) | ((b >> 1) & b & 1) << 2 | b;
    return (uint16_t)((r5 << 10) | (g5 << 5) | b5);
}

/* GRAPHIC7 sprite colours (GGGRRRBB) */
static const uint8_t g7_sprite[16] = {
    0x00, 0x01, 0x0C, 0x0D, 0x60, 0x61, 0x6C, 0x6D,
    0x9D, 0x03, 0x1C, 0x1F, 0xE0, 0xE3, 0xFC, 0xFF,
};

static inline uint16_t mix5(unsigned bg, unsigned sp, unsigned t) {
    switch (t) {
    case 1:  return (uint16_t)((3 * sp + bg) >> 2);
    case 2:  return (uint16_t)((2 * sp + 2 * bg) >> 2);
    case 3:  return (uint16_t)((sp + 3 * bg) >> 2);
    default: return (uint16_t)sp;
    }
}

/* mix_c15 with the three channels side by side in one word, 10 or 11 bits
 * apart: each sum stays below 128, so one multiply-add and one shift work
 * for all three (same floor per channel as mix5). */
static inline uint16_t mix_c15_fast(uint16_t bg, uint16_t sp, unsigned t) {
    uint32_t b = (bg & 0x7C1Fu) | ((uint32_t)(bg & 0x03E0u) << 16);
    uint32_t s = (sp & 0x7C1Fu) | ((uint32_t)(sp & 0x03E0u) << 16);
    uint32_t m = ((s * (4u - t) + b * t) >> 2) & 0x03E07C1Fu;
    return (uint16_t)((m & 0x7C1Fu) | (m >> 16));
}

static uint16_t mix_c15(uint16_t bg, uint16_t sp, unsigned t) {
    if (t == 0) return sp;
    return (uint16_t)((mix5((bg >> 10) & 31, (sp >> 10) & 31, t) << 10) |
                      (mix5((bg >> 5) & 31, (sp >> 5) & 31, t) << 5) |
                       mix5(bg & 31, sp & 31, t));
}

static bool g7_fixed(const v9958_t *v, v9958_mode_t m) {
    return m == V9958_MODE_G7 && !v9958_epal(v) && !(v->regs[25] & 0x08);
}

/* Border colour for the left (half = 0) and right half of a dot. */
static uint16_t border_c15(const v9958_t *v, v9958_mode_t m, int half) {
    uint8_t bd = v->regs[7];
    if (m == V9958_MODE_G7) {
        if (v9958_epal(v))          return v->palette[bd];
        if (!(v->regs[25] & 0x08))  return g7_c15(bd);
        return v->palette[bd & 15];
    }
    if (m == V9958_MODE_G5) return v->palette[half ? (bd & 3) : ((bd >> 2) & 3)];
    return v->palette[bd & 15];
}

uint16_t v9958_backdrop_rgb565(const v9958_t *v) {
    return c15_to_565(v->gamma, border_c15(v, v9958_mode(v), 0));
}

/* ------------------------------------------------------------------ */
/* Line geometry                                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    v9958_t *v;
    v9958_mode_t mode;
    bool il;              /* G6/G7 interleaved VRAM */
    unsigned y;           /* field line (screen_pos_y) */
    unsigned py;          /* pixel_pos_y: y + R#23, 8 bits */
    unsigned field;       /* interlace field / even-odd page */
    bool hires;           /* 512 pixels */
    unsigned ho_l;        /* R#27: dots of border at the left */
    unsigned x0;          /* first source dot (R#26 * 8) */
} line_t;

/* ------------------------------------------------------------------ */
/* VRAM block cache (superimpose firmware)                             */
/* ------------------------------------------------------------------ */

/* With the VRAM in the PSRAM every uncached read is a QSPI transaction, and
 * a text line makes 160 of them. The renderer reads through a small SRAM
 * cache of 256 byte blocks instead (filled with one burst each), which is
 * dropped at the start of each frame (v9958_vc_gen), so a screen change
 * shows within a frame. Sets are picked so that the two halves of an
 * interleaved GRAPHIC6/7 row (0x10000 apart) never share one. */
#define VC_BLOCK 256u
#define VC_SETS  64u
void (*v9958_vram_fetch)(void *dst, const void *src, uint32_t len);
uint32_t v9958_vc_gen = 1;
unsigned v9958_dbg_flags;               /* console "dbg": 1 = ignore SP2 in the page choice */
static uint8_t  vc_data[VC_SETS][VC_BLOCK] __attribute__((aligned(4)));
static uint32_t vc_tag[VC_SETS];

static inline const uint8_t *vc_slot(const v9958_t *v, uint32_t phys, unsigned s) {
    uint32_t blk = phys >> 8;
    uint32_t tag = (v9958_vc_gen << 12) | blk;
    if (vc_tag[s] != tag) {
        if (v9958_vram_fetch) v9958_vram_fetch(vc_data[s], v->vram + (blk << 8), VC_BLOCK);
        else                  memcpy(vc_data[s], v->vram + (blk << 8), VC_BLOCK);
        vc_tag[s] = tag;
    }
    return vc_data[s] + (phys & (VC_BLOCK - 1u));
}

static inline const uint8_t *vc_ptr(const v9958_t *v, uint32_t phys) {
    uint32_t blk = phys >> 8;
    return vc_slot(v, phys, (blk ^ ((blk >> 8) << 5)) & (VC_SETS - 1u));
}

/* SCREEN 4 can put names and sprites in a different 16 KiB bank
 * from the tiles. Partition the same 64 slots by table so a name
 * lookup cannot evict a colour block on every tile. The fourth
 * (scrolled) third shares slots with the first. Tags stay physical. */
enum { G3_PAT = 0, G3_COL = 24, G3_SPG = 48, G3_NAME = 56, G3_SAT = 60 };
static inline const uint8_t *g3_ptr(const v9958_t *v, unsigned table, uint32_t a) {
    unsigned mask = table < G3_SPG ? 31 : table == G3_SPG ? 7 : 3;
    unsigned block = (a >> 8) & mask;
    if (block >= 24) block -= 24;
    return vc_slot(v, v9958_phys(false, a), table + block);
}

/* SCREEN 5 scrolls across two pages 32 KiB apart. Keep each page
 * in its own 16 slots and leave the upper slots for sprite tables. */
static inline const uint8_t *g4_row(const v9958_t *v, uint32_t row) {
    unsigned slot = ((row >> 8) & 15u) | ((row >> 11) & 16u);
    return vc_slot(v, v9958_phys(false, row), slot);
}

static inline uint8_t rd(const line_t *l, uint32_t a) {
    return *vc_ptr(l->v, v9958_phys(l->il, a));
}

static inline uint32_t name_base(const v9958_t *v)  { return (uint32_t)v->regs[2] << 10; }
static inline uint32_t color_base(const v9958_t *v) {
    return ((uint32_t)(v->regs[10] & 0x0F) << 14) | ((uint32_t)v->regs[3] << 6);
}
static inline uint32_t pgen_base(const v9958_t *v)  { return (uint32_t)(v->regs[4] & 0x7F) << 11; }
static inline uint32_t sat_base(const v9958_t *v) {
    return ((uint32_t)(v->regs[11] & 7) << 15) | ((uint32_t)v->regs[5] << 7);
}
static inline uint32_t spg_base(const v9958_t *v)   { return (uint32_t)(v->regs[6] & 0x7F) << 11; }

/* ------------------------------------------------------------------ */
/* Text modes                                                          */
/* ------------------------------------------------------------------ */

static void render_text1(const line_t *l, uint16_t *c) {
    const v9958_t *v = l->v;
    uint32_t nb = name_base(v), pg = pgen_base(v);
    unsigned row = l->py >> 3, sub = l->py & 7;
    uint16_t fg = v->palette[v->regs[7] >> 4], bg = v->palette[v->regs[7] & 15];
    for (unsigned col = 0; col < 40; col++) {
        uint8_t ch = rd(l, nb | ((row * 40 + col) & 0x3FF));
        uint8_t p = rd(l, pg | ((uint32_t)ch << 3) | sub);
        uint16_t *o = c + 9 + col * 6;            /* 9 dots of border, as the V9938 */
        for (unsigned i = 0; i < 6; i++) o[i] = (p & (0x80 >> i)) ? fg : bg;
    }
}

static void render_text2(const line_t *l, uint16_t *c) {
    const v9958_t *v = l->v;
    uint32_t nb = name_base(v), pg = pgen_base(v), cb = color_base(v);
    unsigned row = l->py >> 3, sub = l->py & 7;
    bool blink = !v->blink_page;
    uint16_t fg = v->palette[v->regs[7] >> 4], bg = v->palette[v->regs[7] & 15];
    uint16_t bfg = v->palette[v->regs[12] >> 4], bbg = v->palette[v->regs[12] & 15];
    uint32_t nmask = ((uint32_t)(v->regs[2] & 3) << 10) | 0x3FF;
    uint32_t cmask = ((uint32_t)(v->regs[3] & 7) << 6) | 0x3F;
    for (unsigned col = 0; col < 80; col++) {
        uint32_t pos = row * 80 + col;
        uint8_t ch = rd(l, (nb & ~0xFFFu) | (pos & nmask));
        uint8_t p = rd(l, pg | ((uint32_t)ch << 3) | sub);
        bool on = false;
        if (blink) {
            uint8_t attr = rd(l, (cb & ~0x1FFu) | ((pos >> 3) & cmask));
            on = (attr >> (7 - (pos & 7))) & 1;
        }
        uint16_t f = on ? bfg : fg, b = on ? bbg : bg;
        uint16_t *o = c + 18 + col * 6;
        for (unsigned i = 0; i < 6; i++) o[i] = (p & (0x80 >> i)) ? f : b;
    }
}

/* ------------------------------------------------------------------ */
/* Text modes straight to RGB565 (superimpose firmware)                */
/* ------------------------------------------------------------------ */

/* The general path decodes a text line into 15-bit colours and converts it
 * dot by dot, which took 76us a line on the RP2350 (a line budget is 31us).
 * Here a table gives the six output dots (twelve in TEXT1, whose dots are
 * doubled) of every 6-dot pattern for the current colours, so a character
 * costs two VRAM reads and a few word stores. Two TEXT2 colour variants
 * fit in the same space as one doubled TEXT1 glyph. */
static uint32_t gl_tab[64][6];
static uint16_t gl_fg, gl_bg, gl_bfg, gl_bbg;
static int gl_t2 = -1;

static void text2_glyphs(unsigned offset, uint16_t fg, uint16_t bg) {
    const uint32_t pair[4] = {
        bg * 0x10001u, bg | ((uint32_t)fg << 16),
        fg | ((uint32_t)bg << 16), fg * 0x10001u
    };
    for (unsigned idx = 0; idx < 64; idx++) {
        uint32_t *g = gl_tab[idx] + offset;
        g[0] = pair[idx >> 4];
        g[1] = pair[(idx >> 2) & 3];
        g[2] = pair[idx & 3];
    }
}

static void render_text_direct(const line_t *l, uint16_t *out, unsigned out_w,
                               uint16_t bl565, uint16_t br565) {
    const v9958_t *v = l->v;
    const bool t2 = l->mode == V9958_MODE_T2;
    const unsigned pic = 512, left = (out_w - pic) / 2;
    uint16_t fg = c15_to_565(v->gamma, v->palette[v->regs[7] >> 4]);
    uint16_t bg = c15_to_565(v->gamma, v->palette[v->regs[7] & 15]);
    if (t2) {
        uint16_t bfg = c15_to_565(v->gamma, v->palette[v->regs[12] >> 4]);
        uint16_t bbg = c15_to_565(v->gamma, v->palette[v->regs[12] & 15]);
        if (gl_t2 != 1 || gl_fg != fg || gl_bg != bg) text2_glyphs(0, fg, bg);
        if (gl_t2 != 1 || gl_bfg != bfg || gl_bbg != bbg) text2_glyphs(3, bfg, bbg);
        gl_t2 = 1; gl_fg = fg; gl_bg = bg; gl_bfg = bfg; gl_bbg = bbg;
    } else if (gl_t2 != 0 || gl_fg != fg || gl_bg != bg) {
        for (unsigned idx = 0; idx < 64; idx++) {
            uint16_t *g = (uint16_t *)gl_tab[idx];
            for (unsigned i = 0; i < 6; i++) {
                uint16_t px = (idx & (0x20u >> i)) ? fg : bg;
                g[2 * i] = g[2 * i + 1] = px;
            }
        }
        gl_t2 = t2; gl_fg = fg; gl_bg = bg;
    }

    /* borders: alternating left/right half dots outside the picture (and in
     * TEXT2's hires border), a plain backdrop inside the TEXT1 picture */
    uint32_t *o = (uint32_t *)out;
    const uint32_t alt = bl565 | ((uint32_t)br565 << 16);
    for (unsigned i = 0; i < out_w / 2; i++) o[i] = alt;
    if (!t2) {
        const uint32_t bw = (uint32_t)bl565 * 0x10001u;
        for (unsigned i = left / 2; i < (left + pic) / 2; i++) o[i] = bw;
    }

    const unsigned row = l->py >> 3, sub = l->py & 7;
    const uint32_t nb = name_base(v), pg = pgen_base(v);
    uint32_t *d = (uint32_t *)(out + left + 18);        /* 9 dots (TEXT1) or 18 (TEXT2) of border */
    if (t2) {
        const uint32_t nmask = ((uint32_t)(v->regs[2] & 3) << 10) | 0x3FF;
        const uint32_t nbase = nb & ~0xFFFu;
        const uint32_t cbase = color_base(v) & ~0x1ffu;
        const uint32_t cmask = ((v->regs[3] & 7u) << 6) | 0x3fu;
        /* Each attribute byte covers eight characters, high bit first.
         * Eight aligned names never cross a 256-byte VRAM cache block. */
        for (unsigned col = 0; col < 80; col += 8) {
            unsigned pos = row * 80 + col;
            unsigned attr = v->blink_page ? 0 : rd(l, cbase | ((pos >> 3) & cmask));
            unsigned addr = nbase | (pos & nmask);
            uint8_t names[8];
            /* A font read can evict the name block on other VRAM layouts. */
            memcpy(names, vc_ptr(v, v9958_phys(false, addr)), sizeof names);
            for (unsigned j = 0; j < 8; j++, d += 3, attr <<= 1) {
                unsigned pattern = rd(l, pg | ((unsigned)names[j] << 3) | sub) >> 2;
                const uint32_t *g = gl_tab[pattern] + ((attr & 0x80) ? 3 : 0);
                d[0] = g[0]; d[1] = g[1]; d[2] = g[2];
            }
        }
    } else {
        for (unsigned col = 0; col < 40; col++, d += 6) {
            uint8_t ch = rd(l, nb | ((row * 40 + col) & 0x3FF));
            const uint32_t *g = gl_tab[rd(l, pg | ((uint32_t)ch << 3) | sub) >> 2];
            d[0] = g[0]; d[1] = g[1]; d[2] = g[2]; d[3] = g[3]; d[4] = g[4]; d[5] = g[5];
        }
    }
}

/* ------------------------------------------------------------------ */
/* Pattern modes (GRAPHIC1-3, MULTICOLOR)                              */
/* ------------------------------------------------------------------ */

/* MSX1 games normally fit all tables in the 16 KiB bank containing the
 * name table. Each block maps to a different set. Fill it during blanking
 * so the first tile row doesn't pay for many PSRAM misses at once.
 * Tables in other banks still use the normal tagged lookup. */
void v9958_prefetch_patterns(const v9958_t *v) {
    v9958_mode_t mode = v9958_mode(v);
    if ((mode == V9958_MODE_G3 || mode == V9958_MODE_G4) && (v->regs[1] & 0x40)) {
        if (!(v->regs[8] & 2)) {
            for (unsigned i = 0; i < 0x800; i += VC_BLOCK)
                (void)g3_ptr(v, G3_SPG, spg_base(v) + i);
            for (unsigned i = 0; i < 0x300; i += VC_BLOCK)
                (void)g3_ptr(v, G3_SAT, (sat_base(v) & ~0x3ffu) + i);
        }
        if (mode == V9958_MODE_G4) return;
        for (unsigned i = 0; i < 0x1800; i += VC_BLOCK) {
            (void)g3_ptr(v, G3_PAT, (pgen_base(v) & ~0x1fffu) | (i & (pgen_base(v) | 0x7ffu)));
            (void)g3_ptr(v, G3_COL, (color_base(v) & ~0x1fffu) | (i & color_base(v)));
        }
        for (unsigned i = 0; i < 0x400; i += VC_BLOCK)
            (void)g3_ptr(v, G3_NAME, name_base(v) + i);
        return;
    }
    if (mode == V9958_MODE_T2 && (v->regs[1] & 0x40)) {
        /* TEXT2 uses up to 32 rows of 80 names, 320 attribute bytes
         * and 256 eight-byte glyphs. Warm only their mapped blocks. */
        uint32_t nb = name_base(v) & ~0xfffu, cb = color_base(v) & ~0x1ffu;
        uint32_t mask = ((v->regs[2] & 3u) << 10) | 0x3ffu;
        for (unsigned i = 0; i < 2560; i += VC_BLOCK)
            (void)vc_ptr(v, v9958_phys(false, nb | (i & mask)));
        if (!v->blink_page) {
            (void)vc_ptr(v, v9958_phys(false, cb));
            if (v->regs[3] & 4) (void)vc_ptr(v, v9958_phys(false, cb + VC_BLOCK));
        }
        for (unsigned i = 0; i < 2048; i += VC_BLOCK)
            (void)vc_ptr(v, v9958_phys(false, pgen_base(v) | i));
        return;
    }
    if (!(v->regs[1] & 0x40) || (mode != V9958_MODE_G1 && mode != V9958_MODE_G2 &&
                                mode != V9958_MODE_MC)) return;
    uint32_t base = name_base(v) & ~0x3FFFu;
    for (unsigned offset = 0; offset < 0x4000u; offset += VC_BLOCK)
        (void)vc_ptr(v, v9958_phys(false, base + offset));
}

static void render_pattern(const line_t *l, unsigned n) {
    const v9958_t *v = l->v;
    uint32_t nb = name_base(v), pg = pgen_base(v), cb = color_base(v);
    unsigned py = l->py;
    unsigned x = l->x0;
    for (unsigned i = 0; i < n; ) {
        unsigned col = (x >> 3) & 31;
        uint32_t na = nb | ((py >> 3) << 5) | col;
        uint8_t ch = l->mode == V9958_MODE_G3 ? *g3_ptr(v, G3_NAME, na) : rd(l, na);
        uint8_t pat, color;
        if (l->mode == V9958_MODE_MC) {
            color = rd(l, pg | ((uint32_t)ch << 3) | ((py >> 2) & 7));
            pat = 0xF0;
        } else if (l->mode == V9958_MODE_G1) {
            pat = rd(l, pg | ((uint32_t)ch << 3) | (py & 7));
            color = rd(l, cb | (ch >> 3));
        } else {
            uint32_t third = (py >> 6) & 3;
            uint32_t pa = (pg & ~0x1FFFu) | ((third & (pg >> 11)) << 11) |
                        ((uint32_t)ch << 3) | (py & 7);
            pat = l->mode == V9958_MODE_G3 ? *g3_ptr(v, G3_PAT, pa) : rd(l, pa);
            uint32_t ca = (cb & ~0x1FFFu) | ((third & (cb >> 11)) << 11) |
                          ((uint32_t)(ch >> 3) & (cb >> 6) & 31) << 6 |
                          (uint32_t)(ch & 7) << 3 | (py & 7);
            color = l->mode == V9958_MODE_G3 ? *g3_ptr(v, G3_COL, ca) : rd(l, ca);
        }
        /* R#26 scrolls by whole tiles. Expand four pixels per word,
         * keeping the partial last tile for fine scrolling (R#27). */
        if (n - i >= 8) {
            static const uint32_t mask[16] = {
                0x00000000, 0xff000000, 0x00ff0000, 0xffff0000,
                0x0000ff00, 0xff00ff00, 0x00ffff00, 0xffffff00,
                0x000000ff, 0xff0000ff, 0x00ff00ff, 0xffff00ff,
                0x0000ffff, 0xff00ffff, 0x00ffffff, 0xffffffff
            };
            uint32_t bg = (color & 15u) * 0x01010101u;
            uint32_t delta = bg ^ ((color >> 4) * 0x01010101u);
            uint32_t pixels[2] = { bg ^ (delta & mask[pat >> 4]),
                                   bg ^ (delta & mask[pat & 15]) };
            memcpy(bg_idx + i, pixels, sizeof pixels);
            i += 8;
            x += 8;
        } else {
            for (unsigned b = 0; i < n; b++, i++)
                bg_idx[i] = (pat & (0x80 >> b)) ? (color >> 4) : (color & 15);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Bitmap modes (GRAPHIC4-7)                                           */
/* ------------------------------------------------------------------ */

/* Line address of a bitmap row (vdp_timing_control_screen_mode.v). */
static uint32_t bitmap_row(const line_t *l, unsigned page_x8) {
    const v9958_t *v = l->v;
    uint32_t base = name_base(v);
    bool fil = v9958_fil(v);
    bool eo = v->regs[9] & 0x04;
    unsigned page = (unsigned)(base >> 15) & 1;
    if ((v->regs[25] & 0x01) && page && !(v9958_dbg_flags & 1u)) page = page_x8;              /* SP2 */
    if (eo) page &= (unsigned)(v->blink_page && l->field);
    unsigned py = l->py;
    bool g67 = l->mode == V9958_MODE_G6 || l->mode == V9958_MODE_G7;
    if (g67) {
        if (fil)
            return ((base >> 16) & 1) << 17 | ((((base >> 10) & 0x3F) & (py >> 2)) << 11) |
                   (py & 3) << 9 | (l->field & 1) << 8;
        return ((base >> 16) & 1) << 17 | page << 16 |
               ((((base >> 10) & 0x1F) & (py >> 3)) << 11) | (py & 7) << 8;
    }
    if (fil)
        return ((base >> 16) & 3) << 16 | ((((base >> 10) & 0x3F) & (py >> 2)) << 10) |
               (py & 3) << 8 | (l->field & 1) << 7;
    return ((base >> 16) & 3) << 16 | page << 15 |
           ((((base >> 10) & 0x1F) & (py >> 3)) << 10) | (py & 7) << 7;
}

static void render_bitmap(const line_t *l, unsigned n) {
    unsigned x = l->x0;
    for (unsigned i = 0; i < n; ) {
        unsigned page_x8 = (x >> 8) & 1;
        uint32_t row = bitmap_row(l, page_x8);
        unsigned xx = x & 0xFF;
        unsigned run = 256 - xx;
        if (run > n - i) run = n - i;
        switch (l->mode) {
        case V9958_MODE_G4: {
            /* the row's 128 bytes are contiguous (G4 is never interleaved) */
            const uint8_t *src = g4_row(l->v, row);
            uint8_t *d = bg_idx + i;
            unsigned k = 0;
            if (xx & 1) { d[k++] = src[xx >> 1] & 15; }
            for (; k + 1 < run; k += 2) {
                uint8_t b = src[(xx + k) >> 1];
                d[k] = b >> 4;
                d[k + 1] = b & 15;
            }
            if (k < run) d[k] = src[(xx + k) >> 1] >> 4;
            break;
        }
        case V9958_MODE_G5:
            for (unsigned k = 0; k < run; k++, xx++) {
                uint8_t b = rd(l, row | (xx >> 1));
                uint8_t c0 = (xx & 1) ? ((b >> 2) & 3) : (b >> 6);
                uint8_t c1 = (xx & 1) ? (b & 3) : ((b >> 4) & 3);
                bg_idx[2 * (i + k)] = c0;
                bg_idx[2 * (i + k) + 1] = c1;
            }
            break;
        case V9958_MODE_G6:
            for (unsigned k = 0; k < run; k++, xx++) {
                uint8_t b = rd(l, row | xx);
                bg_idx[2 * (i + k)] = b >> 4;
                bg_idx[2 * (i + k) + 1] = b & 15;
            }
            break;
        default: {                                  /* G7: raw bytes */
            /* consecutive dots of one row: one bank for even, one for odd
             * addresses when interleaved, else straight */
            if (!l->il) {
                const uint8_t *src = vc_ptr(l->v, v9958_phys(false, row | xx));
                for (unsigned k = 0; k < run; k++) bg_idx[i + k] = src[k];
            } else {
                /* row has its low 8 bits clear: dot xx is at base + xx / 2,
                 * in the odd half (+0x10000) for odd xx */
                uint32_t ea = (row & 0x20000u) | ((row >> 1) & 0xFFFFu);
                const uint8_t *e = vc_ptr(l->v, ea);
                const uint8_t *o = vc_ptr(l->v, ea + 0x10000u);
                for (unsigned k = 0; k < run; k++, xx++)
                    bg_idx[i + k] = ((xx & 1u) ? o : e)[xx >> 1];
            }
            break;
        }
        }
        i += run;
        x += run;
    }
}

/* YJK / YJK + palette on raw GRAPHIC7 bytes, 4-dot groups. */
static void yjk_to_c15(const v9958_t *v, unsigned start, unsigned n, uint16_t *c) {
    bool yae = v->regs[25] & 0x10;
    for (unsigned g = 0; g < n; g += 4) {
        const uint8_t *p = &bg_idx[g];
        int k = (int)((p[1] & 7) << 3 | (p[0] & 7));
        int j = (int)((p[3] & 7) << 3 | (p[2] & 7));
        if (k & 0x20) k -= 64;
        if (j & 0x20) j -= 64;
        for (unsigned i = 0; i < 4 && g + i < n; i++) {
            uint8_t b = p[i];
            if (yae && (b & 0x08)) {
                /* palette dot; colour 0 is transparent like in SCREEN 5 */
                unsigned idx = b >> 4;
                if (idx == 0 && !(v->regs[8] & 0x20)) idx = v->regs[7] & 15;
                c[start + g + i] = v->palette[idx];
                continue;
            }
            int y = yae ? (b >> 4) << 1 : b >> 3;
            int r = y + j, gg = y + k;
            int bl = (5 * y - (2 * j + k) + 2) >> 2;
            r = r < 0 ? 0 : r > 31 ? 31 : r;
            gg = gg < 0 ? 0 : gg > 31 ? 31 : gg;
            bl = bl < 0 ? 0 : bl > 31 ? 31 : bl;
            c[start + g + i] = (uint16_t)((r << 10) | (gg << 5) | bl);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Sprites                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t plane;
    uint8_t row;              /* mode 1/2: pattern row; mode 3: offset y */
    uint8_t attr[8];
} sel_t;

/* vdp_sprite_divide_table.v: dot of a scaled sprite (16 << bs dots, shown
 * `mg` dots wide or high; mg = 0 means 256). */
static uint16_t div_coeff[256];               /* per mg: 65536 / (128 + mantissa) */
static uint8_t  div_exp[256];                 /* per mg: top bit */

/* sprite mode 3 X: the first i (< mg) showing source dot d, d = 0..15, and
 * mg at d = 16 (i.e. divide(i, mg, 0) == d for div_start[d] <= i <
 * div_start[d + 1]; empty when equal) */
static uint8_t div_start[256][17];

static void divide_init(void) {
    if (div_coeff[1]) return;
    for (unsigned mg = 1; mg < 256; mg++) {
        unsigned exp = 7;
        while (!(mg & (1u << exp))) exp--;
        div_exp[mg] = (uint8_t)exp;
        unsigned coeff = 65536u / (((mg << (7 - exp)) & 0x7F) + 128u);
        div_coeff[mg] = (uint16_t)coeff;
        /* d(i) = min(15, coeff * i >> (5 + exp)) never decreases in i
         * (coeff * i < 2^17: the RTL's 13-bit mask never cuts) */
        unsigned d = 0;
        div_start[mg][0] = 0;
        for (unsigned i = 0; i < mg; i++) {
            unsigned di = (coeff * i) >> (5 + exp);
            if (di > 15) di = 15;
            while (d < di) div_start[mg][++d] = (uint8_t)i;
        }
        while (d < 16) div_start[mg][++d] = (uint8_t)mg;
    }
}

static unsigned divide(unsigned x, unsigned mg, unsigned bs) {
    unsigned mul, exp;
    if (mg == 0) {
        mul = x << 3;
        exp = 7;
    } else {
        divide_init();
        exp = div_exp[mg];
        mul = ((div_coeff[mg] * x) >> 5) & 0x1FFF;
    }
    uint32_t sh;
    switch (bs) {
    case 0:  sh = mul; break;
    case 1:  sh = (mul & 0xFFF) << 1; break;
    case 2:  sh = mul << 2; break;
    default: sh = mul << 3; break;
    }
    uint32_t s = (sh & 0xFFFF) >> exp;
    bool over = (s >> 7) != 0 || (bs == 0 && (s & 0x70)) || (bs == 1 && (s & 0x60)) ||
                (bs == 2 && (s & 0x40));
    return over ? (16u << bs) - 1u : (s & 0x7F);
}

static void sprite_overflow(v9958_t *v, unsigned plane) {
    if (v->int_flags & V9958_INT_FRAME) return;         /* sprite_overmap_enable */
    if (v->sprite_status & V9958_S0_5S) return;
    uint8_t id = (plane & 0x20) ? 0x1F : (plane & 0x1F);
    uint8_t s = v->sprite_status;
    __atomic_store_n(&v->sprite_status, (uint8_t)((s & V9958_S0_C) | V9958_S0_5S | id),
                     __ATOMIC_RELAXED);
}

static void sprite_collision(v9958_t *v, unsigned x, unsigned py) {
    if (v->sprite_status & V9958_S0_C) return;
    V9958_SET_BITS(v->sprite_status, V9958_S0_C);
    v->col_x = (uint16_t)((x + 12) & 0x1FF);
    v->col_y = (uint16_t)((py + 8) & 0x3FF);
}

/* The fast path's output for mode 3 sprites: each dot is composed into `o`
 * (one word per dot, RGB565 twice) as soon as a sprite takes it, which is
 * final since the first sprite to take a dot keeps it. */
typedef struct {
    uint32_t *o;
    const uint16_t *pal, *tbl;      /* palette / G7 colours, RGB565 */
    bool fixed, g7, epal, tp;
    uint16_t bl;                    /* border, 15 bits */
    unsigned ho_l;
} spr_out_t;

/* Mode 3 translucency over the background dot b (as the compose loop of
 * v9958_render_line): s_part is the sprite colour in mix_c15_fast's packed
 * form times 4 - t. */
static inline uint16_t sp3_mix(const v9958_t *v, const spr_out_t *so, unsigned b,
                               uint32_t s_part, unsigned t) {
    uint16_t bgc = so->g7 ? (so->epal ? v->palette[b] : g7_c15((uint8_t)b))
                          : ((b == 0 && !so->tp) ? so->bl : v->palette[b]);
    uint32_t bw = (bgc & 0x7C1Fu) | ((uint32_t)(bgc & 0x03E0u) << 16);
    uint32_t m = ((s_part + bw * t) >> 2) & 0x03E07C1Fu;
    return c15_to_565(v->gamma, (uint16_t)((m & 0x7C1Fu) | (m >> 16)));
}

/* Translucent results by (background index, sprite colour, transparency):
 * entry = valid | tag << 16 | RGB565, index = b | (col & 15) << 8 (the
 * colours of one sprite never share an entry), tag = col >> 4 | t << 4.
 * Emptied when anything sp3_mix reads changes. */
#define MIX_VALID 0x01000000u
static uint32_t mix_cache[4096];
static uint32_t mix_cache_gen = ~0u, mix_cache_ctx = ~0u;

static void mix_cache_check(const v9958_t *v, const spr_out_t *so) {
    uint32_t gen = v->pal_gen;
    uint32_t ctx = (uint32_t)v->gamma | (uint32_t)so->g7 << 1 | (uint32_t)so->epal << 2 |
                   (uint32_t)so->tp << 3 | (uint32_t)so->bl << 4;
    if (gen != mix_cache_gen || ctx != mix_cache_ctx) {
        memset(mix_cache, 0, sizeof(mix_cache));
        mix_cache_gen = gen;
        mix_cache_ctx = ctx;
    }
}

/* Returns true when it composed everything into so->o (mode 3 with `so`). */
static bool render_sprites(const line_t *l, bool *any, const spr_out_t *so) {
    v9958_t *v = l->v;
#ifdef V9958_PROF
    uint32_t sub_t = v9958_prof_now();
#else
    uint32_t sub_t = 0;
#endif
    bool sp3 = v9958_sp3(v);
    bool cached_sprites = l->mode == V9958_MODE_G3 || l->mode == V9958_MODE_G4;
    bool mode2 = cached_sprites ||
                 l->mode == V9958_MODE_G5 || l->mode == V9958_MODE_G6 ||
                 l->mode == V9958_MODE_G7;
    bool shuffle = v->regs[25] & 0x80;
    bool s16 = v->regs[20] & 0x80;
    bool mag = v->regs[1] & 0x01, si = v->regs[1] & 0x02;
    bool tp = v->regs[8] & 0x20;
    uint32_t sat = sat_base(v), spg = spg_base(v);

    /* selection happens one line ahead, on the previous line's position */
    unsigned prev = (v->regs[20] & 0x02) ? ((l->y - 1) & 0x1FF)
                                         : ((l->y - 1 + v->regs[23]) & 0xFF);
    int32_t py9 = (prev & 0x100) ? (int32_t)prev - 0x200 : (int32_t)prev;

    unsigned limit = (sp3 || s16) ? 16 : mode2 ? 8 : 4;
    unsigned planes = sp3 ? 64 : 32;
    unsigned finish_y = (sp3 || mode2) ? 216 : 208;
    sel_t sel[16];
    unsigned nsel = 0;

    /* Mode 1/2 attributes occupy one aligned 128-byte table. No other
     * blocks are fetched during selection, so these pointers stay valid. */
    const uint8_t *even = NULL, *odd = NULL;
    if (!sp3) {
        uint32_t base = sat & (mode2 ? ~0x1ffu : ~0x7fu);
        even = cached_sprites ? g3_ptr(v, G3_SAT, base) : vc_ptr(v, v9958_phys(l->il, base));
        if (l->il) odd = vc_ptr(v, v9958_phys(true, base + 1));
    }
    for (unsigned k = 0; k < planes; k++) {
        unsigned plane;
        if (!shuffle)         plane = k;
        else if (l->il)       plane = (v->shuffle_start + 38 * (k >> 1) + (k & 1)) & 63;
        else                  plane = (v->shuffle_start + 19 * k) & 63;
        if (!sp3) plane &= 31;
        const uint8_t *asrc;
        bool visible;
        unsigned row;
        unsigned y;
        if (sp3) {
            uint32_t aa = (sat & ~0x1FFu) | (((sat >> 7) & 3 & (plane >> 4)) << 7) | ((plane & 15) << 3);
            asrc = v->vram + (aa & V9958_VRAM_MASK);
            y = (asrc[0] | (asrc[1] << 8)) & 0x3FF;
            if (y == finish_y && !shuffle) break;
            uint32_t off = (uint32_t)(py9 - (int32_t)y) & 0x3FF;
            unsigned mgy = asrc[2];
            visible = (mgy == 0) ? (off >> 8) == 0 : off < mgy;
            row = off & 0xFF;
        } else {
            asrc = even + (odd ? 2 : 4) * plane;
            y = asrc[0];
            if (y == finish_y && !shuffle) break;
            uint32_t off = (uint32_t)(py9 - (int32_t)y) & 0x3FF;
            unsigned size_shift = (si ? 4 : 3) + (mag ? 1 : 0);
            visible = ((off & 0xFF) >> size_shift) == 0;
            row = mag ? (off >> 1) & 15 : off & 15;
        }
        if (!visible) continue;
        if (nsel >= limit) {
            sprite_overflow(v, plane);
            break;
        }
        sel[nsel].plane = (uint8_t)plane;
        sel[nsel].row = (uint8_t)row;
        uint8_t *a = sel[nsel].attr;
        if (sp3) memcpy(a, asrc, 8);
        else if (odd) {
            a[0] = asrc[0]; a[1] = odd[2 * plane];
            a[2] = asrc[1]; a[3] = odd[2 * plane + 1];
        } else memcpy(a, asrc, 4);
        nsel++;
    }
    PROF_SUB(4, sub_t);
    PROF_CNT(4, nsel);
    if (nsel == 0) return false;
    if (!sp3) so = NULL;
    if (so) mix_cache_check(v, so);
    PROF_CYC_START();

    memset(spr_px, 0, sizeof(spr_px));
    spr_lo = sp3 ? 255u : 0u;
    spr_hi = sp3 ? 0u : 255u;
    unsigned group = 0;
    PROF_CYC(0);

    for (unsigned s = 0; s < nsel; s++) {
        const sel_t *p = &sel[s];
        const uint8_t *a = p->attr;
        if (sp3) {
            unsigned bs = a[1] >> 6, mgy = a[2], ctl = a[3];
            unsigned x0 = (a[4] | (a[5] << 8)) & 0x3FF, page = (a[5] >> 4) & 7;
            unsigned mgx = a[6], pat = a[7];
            unsigned sy = divide(p->row, mgy, bs);
            if (ctl & 0x20) sy = ~sy & 0x7F;
            sy &= (16u << bs) - 1u;
            uint32_t pa = ((((pat >> 4) << 8) | (pat & 15)) + ((page << 12) | (sy << 4))) & 0x7FFF;
            uint32_t addr = (spg + (pa << 3)) & V9958_VRAM_MASK;
            if (!mgx) continue;                      /* mgx = 0 draws nothing */
            /* the part on screen: X wraps at 1024, dots 256.. are hidden */
            unsigned ia, ib;
            if (x0 < 256)               { ia = 0;          ib = 256 - x0 < mgx ? 256 - x0 : mgx; }
            else if (x0 + mgx > 1024)   { ia = 1024 - x0;  ib = mgx; }
            else continue;
            /* the row's 16 dots, dot 0 in the top nibble (mirrored if asked) */
            uint32_t r[2] = { 0, 0 };
            for (unsigned i = 0; i < 8; i++)
                r[i >> 2] = r[i >> 2] << 8 | v->vram[(addr + i) & V9958_VRAM_MASK];
            if (!(r[0] | r[1])) continue;
            bool mirror = ctl & 0x10;
            divide_init();
            const uint8_t *bound = div_start[mgx];
            unsigned lo = spr_lo, hi = spr_hi;
            unsigned tr = ctl >> 6;
            uint16_t vbase = (uint16_t)(SPR_ON | tr << 8 | (ctl & 15) << 4);
            /* collisions: only until the first one sets C */
            bool detect = !(v->sprite_status & V9958_S0_C);
            PROF_CNT(0, 1);
            PROF_CYC_SKIP();
            /* Non-transparent source dots d in increasing order (bit 28 - 4k
             * of word k / 8 marks nibble k; mirrored, d = 15 - k), one run of
             * i each (div_start); i runs over on-screen dots only, x0 + i
             * does not wrap inside it. */
            if (so) {
                /* Compose into the output as the dots are taken: per
                 * non-transparent source dot d (in increasing order: bit
                 * 28 - 4k of mask word k / 8 marks nibble k; mirrored, d =
                 * 15 - k) its run of i (div_start), on-screen part only. */
                uint32_t z[2];
                for (unsigned k = 0; k < 2; k++) {
                    uint32_t w = r[k] | r[k] >> 1;
                    z[k] = (w | w >> 2) & 0x11111111u;
                }
                unsigned ho_l = so->ho_l, ndots = 0;
                bool mix = !so->fixed && tr;
                uint32_t *out = so->o;
                uint8_t cb = (uint8_t)((ctl & 15) << 4);
                for (unsigned half = 0; half < 2; half++) {
                    unsigned k = mirror ? 1 - half : half;
                    uint32_t m = z[k];
                    while (m) {
                        unsigned pos = mirror ? (unsigned)__builtin_ctz(m) : 31u - (unsigned)__builtin_clz(m);
                        m &= ~(1u << pos);
                        unsigned e4 = k * 8 + (28 - pos) / 4;
                        unsigned d = mirror ? 15 - e4 : e4;
                        unsigned i = bound[d], e = bound[d + 1];
                        if (i < ia) i = ia;
                        if (e > ib) e = ib;
                        if (i >= e) continue;
                        unsigned nib = (r[k] >> pos) & 15;
                        uint8_t col = (uint8_t)(cb | nib);
                        uint16_t val = (uint16_t)(vbase | nib);
                        uint32_t c32 = so->fixed ? so->tbl[g7_sprite[nib]] * 0x10001u   /* G7 colours */
                                                 : so->pal[col] * 0x10001u;
                        uint32_t tag = MIX_VALID | (uint32_t)((col >> 4) | tr << 4) << 16;
                        unsigned x = (x0 + i) & 0x3FF, xe = x + (e - i);   /* no wrap inside */
                        ndots += e - i;
                        if (mix) PROF_CNT(2, e - i);
                        for (; x < xe; x++) {
                            if (spr_px[x]) {
                                if (detect) {
                                    sprite_collision(v, x, l->py);   /* spr_col & 15 != 0 in mode 3 */
                                    detect = false;
                                }
                                continue;
                            }
                            spr_px[x] = val;
                            if (x < ho_l) continue;                  /* in R#27's border */
                            if (!mix) { out[x] = c32; continue; }
                            unsigned b = bg_idx[x - ho_l];
                            unsigned idx = b | (col & 15u) << 8;
                            uint32_t en = mix_cache[idx];
                            if ((en & 0xFFFF0000u) != tag) {
                                uint16_t sp = v->palette[col];
                                uint32_t s_part = ((sp & 0x7C1Fu) | ((uint32_t)(sp & 0x03E0u) << 16)) * (4u - tr);
                                en = tag | sp3_mix(v, so, b, s_part, tr);
                                mix_cache[idx] = en;
                                PROF_CNT(3, 1);
                            }
                            out[x] = (en & 0xFFFFu) * 0x10001u;
                        }
                    }
                }
                PROF_CNT(1, ndots);
                PROF_CYC(1);
                continue;
            }
            uint32_t z[2];
            for (unsigned k = 0; k < 2; k++) {
                uint32_t w = r[k] | r[k] >> 1;
                z[k] = (w | w >> 2) & 0x11111111u;
            }
            for (unsigned half = 0; half < 2; half++) {
                unsigned k = mirror ? 1 - half : half;
                uint32_t m = z[k];
                while (m) {
                    unsigned pos = mirror ? (unsigned)__builtin_ctz(m) : 31u - (unsigned)__builtin_clz(m);
                    m &= ~(1u << pos);
                    unsigned e4 = k * 8 + (28 - pos) / 4;          /* nibble */
                    unsigned d = mirror ? 15 - e4 : e4;            /* source dot */
                    unsigned nib = (r[k] >> pos) & 15;
                    unsigned i = bound[d], e = bound[d + 1];
                    if (i < ia) i = ia;
                    if (e > ib) e = ib;
                    if (i >= e) continue;
                    uint16_t val = (uint16_t)(vbase | nib);
                    unsigned a0 = (x0 + i) & 0x3FF, a1 = (x0 + e - 1) & 0x3FF;
                    uint16_t *px = spr_px + a0;
                    unsigned cnt = e - i;
                    PROF_CNT(1, cnt);
                    for (unsigned j = 0; j < cnt; j++) {
                        if (px[j]) {
                            if (detect) {
                                sprite_collision(v, a0 + j, l->py);   /* spr_col & 15 != 0 in mode 3 */
                                detect = false;
                            }
                            continue;
                        }
                        px[j] = val;
                    }
                    if (a0 < lo) lo = a0;
                    if (a1 > hi) hi = a1;
                }
            }
            spr_lo = lo;
            spr_hi = hi;
            PROF_CYC(1);
            continue;
        }

        /* mode 1/2 */
        uint8_t color;
        if (mode2) {
            uint32_t ca = (sat & ~0x3FFu) | (((sat >> 7) & 3 & (p->plane >> 3)) << 7) |
                          ((p->plane & 7) << 4) | p->row;
            color = cached_sprites ? *g3_ptr(v, G3_SAT, ca) : rd(l, ca);
        } else {
            color = a[3];
        }
        unsigned set = (mode2 && v9958_epal(v)) ? (a[3] & 15) : 0;
        bool cc = color & 0x40, ic = color & 0x20;
        uint8_t c = color & 15;
        unsigned pat = a[2];
        uint16_t bits;
        if (si) {
            uint32_t pa = spg | ((uint32_t)(pat & 0xFC) << 3) | (p->row & 15);
            if (cached_sprites) {
                const uint8_t *pair = g3_ptr(v, G3_SPG, pa);
                bits = (uint16_t)(pair[0] << 8 | pair[16]);
            } else bits = (uint16_t)(rd(l, pa) << 8 | rd(l, pa + 16));
        } else {
            uint32_t pa = spg | ((uint32_t)pat << 3) | (p->row & 7);
            bits = (uint16_t)((cached_sprites ? *g3_ptr(v, G3_SPG, pa) : rd(l, pa)) << 8);
        }
        int x0 = (int)a[1] - ((color & 0x80) ? 32 : 0);
        unsigned w = (si ? 16u : 8u) << (mag ? 1 : 0);
        /* A non-CC sprite closes the previous group across the whole
         * line. Tag its dots instead of walking all 256 positions to
         * freeze them on every subsequent sprite. */
        if (!cc) group++;
        if (!group) continue;
        int end = x0 + (int)w;
        if (end > 256) end = 256;
        for (int px = x0 < 0 ? 0 : x0; px < end; px++) {
            int off = (int)px - x0;
            if (!(bits & (0x8000 >> (mag ? off >> 1 : off)))) continue;
            if (spr_px[px] && !ic && !cc && ((spr_px[px] & 15) != 0 || tp))
                sprite_collision(v, px, l->py);
            if (!c && !tp) continue;
            if (!spr_px[px]) {
                spr_px[px] = (uint16_t)(SPR_ON | set << 4 | c);
                spr_group[px] = (uint8_t)group;
            } else if (cc && spr_group[px] == group) {
                spr_px[px] |= c;
            }
        }
    }
    PROF_SUB(5, sub_t);
    *any = true;
    return so != NULL;
}

/* ------------------------------------------------------------------ */
/* Composition                                                         */
/* ------------------------------------------------------------------ */

static void scale_out(const v9958_t *v, const uint16_t *src, unsigned n,
                      uint16_t bl, uint16_t br, uint16_t *out, unsigned out_w) {
    /* 256 dots -> 2 pixels each, 512 -> 1 pixel each, centred */
    unsigned pic = (n == 256) ? 512 : n;
    if (pic > out_w) pic = out_w;
    unsigned left = (out_w - pic) / 2;
    for (unsigned i = 0; i < left; i++) out[i] = (i & 1) ? br : bl;
    if (n == 256) {
        for (unsigned i = 0; i < pic / 2; i++) {
            uint16_t c = c15_to_565(v->gamma, src[i]);
            out[left + 2 * i] = c;
            out[left + 2 * i + 1] = c;
        }
    } else {
        for (unsigned i = 0; i < pic; i++) out[left + i] = c15_to_565(v->gamma, src[i]);
    }
    for (unsigned i = left + pic; i < out_w; i++) out[i] = (i & 1) ? br : bl;
}

/* ---- 256-dot fast path: straight to RGB565 ----
 * Palette and GRAPHIC7 colours converted once (gamma included), then one
 * lookup per dot; only dots under a translucent sprite go through the
 * 15-bit mix. Same output as the general path (c15 -> c15_to_565). */
static uint16_t pal565[256], g7_565[256];
static uint32_t out32[256];          /* when `out` is not 4-byte aligned */

/* GRAPHIC7 straight to output words (render_bitmap's G7 case fused with
 * the colour lookup); bg_idx is still filled for translucent sprites. */
static void render_g7_fast(const line_t *l, unsigned n, uint32_t *o, const uint16_t *tbl) {
    unsigned x = l->x0;
    for (unsigned i = 0; i < n; ) {
        uint32_t row = bitmap_row(l, (x >> 8) & 1);
        unsigned xx = x & 0xFF;
        unsigned run = 256 - xx;
        if (run > n - i) run = n - i;
        uint8_t *d = bg_idx + i;
        uint32_t *q = o + i;
        if (!l->il) {
            const uint8_t *src = vc_ptr(l->v, v9958_phys(false, row | xx));
            for (unsigned k = 0; k < run; k++) { uint8_t c = src[k]; d[k] = c; q[k] = tbl[c] * 0x10001u; }
        } else {
            uint32_t ea = (row & 0x20000u) | ((row >> 1) & 0xFFFFu);
            const uint8_t *e = vc_ptr(l->v, ea);
            const uint8_t *od = vc_ptr(l->v, ea + 0x10000u);
            for (unsigned k = 0; k < run; k++, xx++) {
                uint8_t c = ((xx & 1u) ? od : e)[xx >> 1];
                d[k] = c;
                q[k] = tbl[c] * 0x10001u;
            }
        }
        i += run;
        x += run;
    }
}

/* GRAPHIC4 straight to output words (render_bitmap's G4 case fused with the
 * colour lookup); bg_idx is still filled for translucent sprites. */
static void render_g4_fast(const line_t *l, unsigned n, uint32_t *o, const uint32_t *t32) {
    unsigned x = l->x0;
    for (unsigned i = 0; i < n; ) {
        uint32_t row = bitmap_row(l, (x >> 8) & 1);
        unsigned xx = x & 0xFF;
        unsigned run = 256 - xx;
        if (run > n - i) run = n - i;
        const uint8_t *src = g4_row(l->v, row);
        uint8_t *d = bg_idx + i;
        uint32_t *q = o + i;
        unsigned k = 0;
        if (xx & 1) { uint8_t c = src[xx >> 1] & 15; d[0] = c; q[0] = t32[c]; k = 1; }
        const uint8_t *sp = src + ((xx + k) >> 1);
        for (; k + 1 < run; k += 2) {
            uint8_t b = *sp++;
            uint8_t hi = b >> 4, lo = b & 15;
            d[k] = hi; d[k + 1] = lo;
            q[k] = t32[hi]; q[k + 1] = t32[lo];
        }
        if (k < run) { uint8_t c = *sp >> 4; d[k] = c; q[k] = t32[c]; }
        i += run;
        x += run;
    }
}
static uint32_t pal565_gen = ~0u;
static int pal565_gamma = -1, g7_565_gamma = -1;
static const uint16_t *pal565_src;

static const uint16_t *palette_565(const v9958_t *v) {
    if (pal565_src != v->palette || pal565_gen != v->pal_gen || pal565_gamma != (int)v->gamma) {
        uint32_t gen;
        do {                /* a palette write in between: convert again */
            gen = v->pal_gen;
            for (unsigned i = 0; i < 256; i++) pal565[i] = c15_to_565(v->gamma, v->palette[i]);
        } while (gen != v->pal_gen);
        pal565_gen = gen;
        pal565_gamma = v->gamma;
        pal565_src = v->palette;
    }
    return pal565;
}

static const uint16_t *g7_colors_565(const v9958_t *v) {
    if (g7_565_gamma != (int)v->gamma) {
        for (unsigned i = 0; i < 256; i++) g7_565[i] = c15_to_565(v->gamma, g7_c15((uint8_t)i));
        g7_565_gamma = v->gamma;
    }
    return g7_565;
}

/* G5/G6: one word holds two different RGB565 pixels. R#26 always
 * starts on an eight-pair boundary, so even a page split is byte aligned.
 * Finish reading the row before sprite fetches can evict its cache blocks. */
static void render_hires_direct(const line_t *l, uint32_t *out, unsigned words,
                                uint32_t border) {
    v9958_t *v = l->v;
    bool g5 = l->mode == V9958_MODE_G5;
    unsigned left = (words - 256) / 2;
    uint32_t *o = out + left;
    for (unsigned i = 0; i < left; i++) out[i] = o[256 + i] = border;
    for (unsigned i = 0; i < l->ho_l; i++) o[i] = border;

    /* Convert just the current line's colours, including raster changes.
     * With TP clear G5 colour zero has a different border on each half. */
    uint16_t pal[16];
    uint32_t pair[16];
    bool tp = v->regs[8] & 0x20;
    for (unsigned i = 0; i < (g5 ? 4u : 16u); i++)
        pal[i] = c15_to_565(v->gamma, v->palette[i]);
    if (g5) {
        for (unsigned i = 0; i < 16; i++) {
            unsigned a = i >> 2, b = i & 3;
            pair[i] = (a || tp ? pal[a] : border & 0xffffu) |
                      (b || tp ? (uint32_t)pal[b] << 16 : border & 0xffff0000u);
        }
    } else if (!tp) pal[0] = (uint16_t)border;

    unsigned x = l->x0;
    for (unsigned i = l->ho_l; i < 256; ) {
        uint32_t row = bitmap_row(l, (x >> 8) & 1);
        unsigned xx = x & 255, run = 256 - xx;
        if (run > 256 - i) run = 256 - i;
        uint32_t *dst = o + i;
        if (g5) {
            const uint8_t *src = vc_ptr(v, v9958_phys(false, row | (xx >> 1)));
            unsigned k = 0;
            for (; k + 1 < run; k += 2) {
                uint8_t b = *src++;
                dst[k] = pair[b >> 4];
                dst[k + 1] = pair[b & 15];
            }
            if (k < run) dst[k] = pair[*src >> 4];
        } else {
            const uint8_t *even = vc_ptr(v, v9958_phys(l->il, row | xx));
            const uint8_t *odd = l->il ? vc_ptr(v, v9958_phys(true, row | xx | 1u)) : NULL;
            for (unsigned k = 0; k < run; k++) {
                uint8_t b = odd ? ((k & 1) ? odd : even)[k >> 1] : even[k];
                dst[k] = pal[b >> 4] | ((uint32_t)pal[b & 15] << 16);
            }
        }
        i += run;
        x += run;
    }

    bool any = false;
    if (!(v->regs[8] & 2)) render_sprites(l, &any, NULL);
    if (any) {
        for (unsigned i = l->ho_l; i < 256; i++) {
            if (!spr_px[i]) continue;
            uint8_t col = (uint8_t)spr_px[i];
            unsigned a = g5 ? (col & 0xf0) | ((col >> 2) & 3) : col;
            unsigned b = g5 ? col & 0xf3 : col;
            o[i] = c15_to_565(v->gamma, v->palette[a]) |
                   ((uint32_t)c15_to_565(v->gamma, v->palette[b]) << 16);
        }
    }
    if (v->regs[25] & 2)
        for (unsigned i = 0; i < 8; i++) o[i] = border;
}

V9958_HOT void v9958_render_line(v9958_t *v, unsigned line, uint16_t *out, unsigned out_w) {
    line_t l;
    l.v = v;
    l.mode = v9958_mode(v);
    l.il = v9958_interleave(v);
    unsigned h = v9958_lines_per_field(v);
    bool progressive_il = v9958_display_height(v) > h;
    if (progressive_il) { l.y = line >> 1; l.field = line & 1; }
    else                { l.y = line;      l.field = v->field; }

    /* display adjust (vertical): positive values move the picture up */
    int adj = (v->regs[18] >> 4) & 15;
    if (adj & 8) adj -= 16;
    int yy = (int)l.y + adj;

    uint16_t bl = border_c15(v, l.mode, 0), br = border_c15(v, l.mode, 1);
    bool hires = l.mode == V9958_MODE_G5 || l.mode == V9958_MODE_G6 || l.mode == V9958_MODE_T2;
    unsigned n = hires ? 512 : 256;
    uint16_t *c = line_c15;
    unsigned bl565 = c15_to_565(v->gamma, bl), br565 = c15_to_565(v->gamma, br);

    if (!(v->regs[1] & 0x40) || yy < 0 || yy >= (int)h || l.mode == V9958_MODE_NONE) {
        for (unsigned i = 0; i < out_w; i++) out[i] = (uint16_t)((i & 1) ? br565 : bl565);
        return;
    }
    l.y = (unsigned)yy;
    l.py = (l.y + v->regs[23]) & 0xFF;
    l.hires = hires;
    bool text = l.mode == V9958_MODE_T1 || l.mode == V9958_MODE_T2;
    if (text && !((uintptr_t)out & 3u) && out_w >= 512 + 2 * 18 && !(out_w & 3u)) {
        l.py = (l.y + v->regs[23]) & 0xFF;
        render_text_direct(&l, out, out_w, (uint16_t)bl565, (uint16_t)br565);
        return;
    }
    l.ho_l = text ? 0 : (v->regs[27] & 7);
    l.x0 = text ? 0 : ((unsigned)(v->regs[26] & 0x3F) << 3);

    /* Translucent mode 3 sprites need the original 15-bit background. */
    if (hires && !text && out_w >= 512 && !(out_w & 3u) && !((uintptr_t)out & 3u) &&
        (!v9958_sp3(v) || (v->regs[8] & 2))) {
        render_hires_direct(&l, (uint32_t *)(void *)out, out_w / 2, bl565 | (br565 << 16));
        return;
    }

    bool fast = !text && !hires && !(l.mode == V9958_MODE_G7 && (v->regs[25] & 0x08));
    if (!fast)
        for (unsigned i = 0; i < n; i++) c[i] = hires ? ((i & 1) ? br : bl) : bl;

    if (text) {
        if (l.mode == V9958_MODE_T1) render_text1(&l, c);
        else                         render_text2(&l, c);
        scale_out(v, c, n, (uint16_t)bl565, (uint16_t)br565, out, out_w);
        return;
    }

    /* background, in source dots from ho_l on */
    PROF_START();
    unsigned dots = 256 - l.ho_l;
    bool tp = v->regs[8] & 0x20;
    bool fixed = g7_fixed(v, l.mode);       /* over YJK sprites use the palette */
    if (l.mode <= V9958_MODE_G3 || l.mode == V9958_MODE_MC) render_pattern(&l, dots);
    else if (!(fast && (l.mode == V9958_MODE_G4 || l.mode == V9958_MODE_G7)))
        render_bitmap(&l, dots);

    PROF_MARK(0);
    unsigned sub = hires ? 2 : 1;
    unsigned first = l.ho_l * sub, count = dots * sub;

    if (fast) {
        /* 256 dots, no YJK: the fast path. One 32-bit word per dot (the dot
         * twice in RGB565), written straight into `out` when aligned. */
        bool g7 = l.mode == V9958_MODE_G7, epal = v9958_epal(v);
        const uint16_t *pal = palette_565(v);
        const uint16_t *tbl = (g7 && !epal) ? g7_colors_565(v) : pal;
        uint32_t bl32 = bl565 * 0x10001u;
        unsigned pic = out_w < 512 ? out_w : 512, left = (out_w - pic) / 2;
        bool direct = pic == 512 && !((uintptr_t)(out + left) & 3u);
        uint32_t *o = direct ? (uint32_t *)(void *)(out + left) : out32;
        for (unsigned i = 0; i < first; i++) o[i] = bl32;
        if (g7) {
            render_g7_fast(&l, dots, o + first, tbl);
        } else {
            /* 16 colours here (bg_idx < 16); colour 0 is the border unless TP */
            uint32_t t32[16];
            for (unsigned i = 0; i < 16; i++) t32[i] = tbl[i] * 0x10001u;
            if (!tp) t32[0] = bl32;
            if (l.mode == V9958_MODE_G4) render_g4_fast(&l, dots, o + first, t32);
            else for (unsigned i = 0; i < count; i++) o[first + i] = t32[bg_idx[i]];
        }
        PROF_MARK(1);

        bool any = false, composed = false;
        if (!(v->regs[8] & 0x02)) {
            spr_out_t so = { o, pal, tbl, fixed, g7, epal, tp, bl, l.ho_l };
            composed = render_sprites(&l, &any, &so);
        }
        if (any && !composed) {
            bool sp3 = v9958_sp3(v);
            unsigned x1 = spr_hi + 1u;
            unsigned mix_key = ~0u;
            uint16_t mix_565 = 0;
            unsigned ncomp = 0, nmix = 0;
            PROF_CYC_START();
            for (unsigned x = spr_lo > l.ho_l ? spr_lo : l.ho_l; x < x1; x++) {
                unsigned sv = spr_px[x];
                if (!sv) continue;
                ncomp++;
                uint8_t col = (uint8_t)sv;
                unsigned tr = (sv >> 8) & 3;
                uint16_t c565;
                if (fixed) {
                    c565 = tbl[g7_sprite[col & 15]];          /* fixed => G7 colours */
                } else if (sp3 && tr) {
                    /* translucent: mix in 15 bits over this dot's background
                     * (the last result is reused for a run of equal dots) */
                    unsigned b = bg_idx[x - l.ho_l];
                    unsigned key = b | (sv & 0x3FF) << 8;
                    if (key != mix_key) {
                        uint16_t bgc = g7 ? (epal ? v->palette[b] : g7_c15((uint8_t)b))
                                          : ((b == 0 && !tp) ? bl : v->palette[b]);
                        mix_565 = c15_to_565(v->gamma, mix_c15_fast(bgc, v->palette[col], tr));
                        mix_key = key;
                        nmix++;
                    }
                    c565 = mix_565;
                } else {
                    c565 = pal[col];
                }
                o[x] = c565 * 0x10001u;
            }
            PROF_CYC(2);
            PROF_CNT(2, ncomp);
            PROF_CNT(3, nmix);
        }
        PROF_MARK(2);

        /* left mask (R#25 MSK): the first 8 dots show the border */
        if (v->regs[25] & 0x02)
            for (unsigned i = 0; i < 8; i++) o[i] = bl32;

        for (unsigned i = 0; i < left; i++) out[i] = (uint16_t)bl565;
        if (!direct)
            for (unsigned i = 0; i < pic / 2; i++)
                out[left + 2 * i] = out[left + 2 * i + 1] = (uint16_t)o[i];
        for (unsigned i = left + pic; i < out_w; i++) out[i] = (uint16_t)bl565;
        PROF_MARK(3);
        return;
    }
    if (l.mode == V9958_MODE_G7) {
        if (v->regs[25] & 0x08) {
            /* J and K need a whole 4-dot group: the YJK picture comes out 4
             * dots late, the first 4 dots show the border (the RTL's delay
             * line; openMSX shows the same) */
            yjk_to_c15(v, first + 4, count - 4, c);
            for (unsigned i = 0; i < 4; i++) c[first + i] = bl;
        }
        else if (v9958_epal(v))      for (unsigned i = 0; i < count; i++) c[first + i] = v->palette[bg_idx[i]];
        else                         for (unsigned i = 0; i < count; i++) c[first + i] = g7_c15(bg_idx[i]);
    } else {
        for (unsigned i = 0; i < count; i++) {
            if (bg_idx[i] == 0 && !tp)
                c[first + i] = (hires && ((first + i) & 1)) ? br : bl;
            else
                c[first + i] = v->palette[bg_idx[i]];
        }
    }

    PROF_MARK(1);
    /* sprites */
    bool any = false;
    if (!(v->regs[8] & 0x02)) render_sprites(&l, &any, NULL);
    if (any) {
        bool sp3 = v9958_sp3(v);
        /* sprites ignore R#27 (vdp_sprite_makeup_pixel gets the unscrolled
         * position) but are hidden in the border it opens at the left; over
         * YJK they come out 4 dots late with the picture (as in openMSX) */
        unsigned delay = (l.mode == V9958_MODE_G7 && (v->regs[25] & 0x08)) ? 4 : 0;
        for (unsigned x = l.ho_l + delay; x < 256; x++) {
            unsigned sx = x - delay;
            unsigned sv = spr_px[sx];
            if (!sv) continue;
            uint8_t col = (uint8_t)sv;
            unsigned tr = (sv >> 8) & 3;
            if (fixed) {
                c[x] = g7_c15(g7_sprite[col & 15]);
            } else if (l.mode == V9958_MODE_G5) {
                uint16_t c0 = v->palette[(col & 0xF0) | ((col >> 2) & 3)];
                uint16_t c1 = v->palette[(col & 0xF0) | (col & 3)];
                c[2 * x]     = sp3 ? mix_c15(c[2 * x], c0, tr) : c0;
                c[2 * x + 1] = sp3 ? mix_c15(c[2 * x + 1], c1, tr) : c1;
            } else if (hires) {
                uint16_t sc = v->palette[col];
                c[2 * x]     = sp3 ? mix_c15(c[2 * x], sc, tr) : sc;
                c[2 * x + 1] = sp3 ? mix_c15(c[2 * x + 1], sc, tr) : sc;
            } else {
                uint16_t sc = v->palette[col];
                c[x] = sp3 ? mix_c15(c[x], sc, tr) : sc;
            }
        }
    }

    PROF_MARK(2);
    /* left mask (R#25 MSK): the first 8 dots show the border */
    if (v->regs[25] & 0x02)
        for (unsigned i = 0; i < 8 * sub; i++) c[i] = (hires && (i & 1)) ? br : bl;

    scale_out(v, c, n, (uint16_t)bl565, (uint16_t)br565, out, out_w);
    PROF_MARK(3);
}
