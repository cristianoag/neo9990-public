/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * t9918.c - Shadow TMS9918A/TMS9928A port snooping and scanline renderer.
 * Replays host VDP accesses for MSX1 picture composition. See t9918.h.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#include <string.h>
#include "t9918.h"

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

/* TMS9918A palette (colour 0 is transparent: the backdrop shows through) */
static const uint16_t palette[16] = {
    RGB565(  0,   0,   0), RGB565(  0,   0,   0), RGB565( 33, 200,  66), RGB565( 94, 220, 120),
    RGB565( 84,  85, 237), RGB565(125, 118, 252), RGB565(212,  82,  77), RGB565( 66, 235, 245),
    RGB565(252,  85,  84), RGB565(255, 121, 120), RGB565(212, 193,  84), RGB565(230, 206, 128),
    RGB565( 33, 176,  59), RGB565(201,  91, 186), RGB565(204, 204, 204), RGB565(255, 255, 255),
};

#define R0_M3   0x02
#define R1_MAG  0x01
#define R1_SIZE 0x02
#define R1_M2   0x08
#define R1_M1   0x10
#define R1_BLNK 0x40            /* 1 = picture on */

void t9918_init(t9918_t *v) {
    memset(v, 0, sizeof *v);
}

void t9918_reset(t9918_t *v) {
    v->regs[0] = 0;
    v->regs[1] = 0;
    v->second = false;
}

void t9918_snoop_write(t9918_t *v, unsigned port, uint8_t data) {
    if (port == 0) {
        v->second = false;
        v->vram[v->addr] = data;
        v->read_ahead = data;
        v->addr = (v->addr + 1u) & T9918_VRAM_MASK;
        v->vram_writes++;
        return;
    }
    if (!v->second) {
        /* The first byte goes straight into the low address byte, so a
         * register write also changes it. */
        v->latch = data;
        v->second = true;
        v->addr = (uint16_t)((v->addr & 0x3F00u) | data);
        return;
    }
    v->second = false;
    if (data & 0x80) {
        unsigned r = data & 7u;
        v->regs[r] = v->latch;
        v->last_reg_val[r] = v->latch;
        v->reg_writes++;
    } else {
        v->addr = (uint16_t)(((data & 0x3Fu) << 8) | v->latch);
        v->addr_sets++;
        if (!(data & 0x40)) {                       /* read set-up: fetch ahead */
            v->read_ahead = v->vram[v->addr];
            v->addr = (v->addr + 1u) & T9918_VRAM_MASK;
        }
    }
}

void t9918_snoop_read(t9918_t *v, unsigned port) {
    v->second = false;                              /* data and status reads both */
    if (port == 0) {
        v->read_ahead = v->vram[v->addr];
        v->addr = (v->addr + 1u) & T9918_VRAM_MASK;
        v->vram_reads++;
    }
}

const char *t9918_mode_name(const t9918_t *v) {
    if (!(v->regs[1] & R1_BLNK)) return "BLANK";
    if (v->regs[1] & R1_M1) return "T1";
    if (v->regs[1] & R1_M2) return "MC";
    if (v->regs[0] & R0_M3) return "G2";
    return "G1";
}

uint16_t t9918_backdrop_rgb565(const t9918_t *v) {
    return palette[v->regs[7] & 15u];
}

/* ---- renderer ---- */

static uint8_t idx[T9918_WIDTH] __attribute__((aligned(4)));

/* Expand four pattern bits to four byte indices, leftmost pixel first
 * on the little-endian RP2350. Each byte selects fg or bg independently. */
static inline void tile(unsigned c, uint8_t pat, uint8_t col) {
    static const uint32_t bits[16] = {
        0, 0x01000000, 0x00010000, 0x01010000,
        0x00000100, 0x01000100, 0x00010100, 0x01010100,
        0x00000001, 0x01000001, 0x00010001, 0x01010001,
        0x00000101, 0x01000101, 0x00010101, 0x01010101
    };
    uint32_t bg = (col & 15u) * 0x01010101u;
    uint32_t delta = (col >> 4) ^ (col & 15u);
    uint32_t pair[2] = { bg ^ (bits[pat >> 4] * delta), bg ^ (bits[pat & 15] * delta) };
    memcpy(idx + c * 8u, pair, sizeof pair);
}

static void render_g1(const t9918_t *v, unsigned line) {
    const uint8_t *vr = v->vram;
    unsigned nt = (v->regs[2] & 0x0Fu) << 10, ct = (unsigned)v->regs[3] << 6;
    unsigned pg = (v->regs[4] & 7u) << 11;
    unsigned row = line >> 3, py = line & 7u;
    for (unsigned c = 0; c < 32; c++) {
        unsigned name = vr[(nt + row * 32u + c) & T9918_VRAM_MASK];
        uint8_t pat = vr[(pg + name * 8u + py) & T9918_VRAM_MASK];
        uint8_t col = vr[(ct + (name >> 3)) & T9918_VRAM_MASK];
        tile(c, pat, col);
    }
}

static void render_g2(const t9918_t *v, unsigned line) {
    const uint8_t *vr = v->vram;
    unsigned nt = (v->regs[2] & 0x0Fu) << 10;
    unsigned pg = (v->regs[4] & 4u) << 11, ct = (v->regs[3] & 0x80u) << 6;
    unsigned pmask = ((v->regs[4] & 3u) << 8) | 0xFFu;
    unsigned cmask = ((v->regs[3] & 0x7Fu) << 3) | 7u;
    unsigned row = line >> 3, py = line & 7u;
    for (unsigned c = 0; c < 32; c++) {
        unsigned code = vr[(nt + row * 32u + c) & T9918_VRAM_MASK] | ((row & 0x18u) << 5);
        uint8_t pat = vr[(pg + (code & pmask) * 8u + py) & T9918_VRAM_MASK];
        uint8_t col = vr[(ct + (code & cmask) * 8u + py) & T9918_VRAM_MASK];
        tile(c, pat, col);
    }
}

static void render_mc(const t9918_t *v, unsigned line) {
    const uint8_t *vr = v->vram;
    unsigned nt = (v->regs[2] & 0x0Fu) << 10, pg = (v->regs[4] & 7u) << 11;
    unsigned row = line >> 3, sub = ((row & 3u) << 1) | ((line >> 2) & 1u);
    for (unsigned c = 0; c < 32; c++) {
        unsigned name = vr[(nt + row * 32u + c) & T9918_VRAM_MASK];
        uint8_t col = vr[(pg + name * 8u + sub) & T9918_VRAM_MASK];
        for (unsigned b = 0; b < 4; b++) {
            idx[c * 8u + b] = col >> 4;
            idx[c * 8u + 4u + b] = col & 15u;
        }
    }
}

static void render_t1(const t9918_t *v, unsigned line) {
    const uint8_t *vr = v->vram;
    unsigned nt = (v->regs[2] & 0x0Fu) << 10, pg = (v->regs[4] & 7u) << 11;
    unsigned row = line >> 3, py = line & 7u;
    uint8_t fg = v->regs[7] >> 4, bg = v->regs[7] & 15u;
    for (unsigned i = 0; i < T9918_WIDTH; i++) idx[i] = bg;     /* 8-dot borders */
    for (unsigned c = 0; c < 40; c++) {
        unsigned name = vr[(nt + row * 40u + c) & T9918_VRAM_MASK];
        uint8_t pat = vr[(pg + name * 8u + py) & T9918_VRAM_MASK];
        for (unsigned b = 0; b < 6; b++)
            idx[8u + c * 6u + b] = (pat & (0x80u >> b)) ? fg : bg;
    }
}

/* Up to four sprites a line, the lowest number in front, colour 0 transparent. */
static void render_sprites(const t9918_t *v, unsigned line) {
    const uint8_t *vr = v->vram;
    unsigned sa = (v->regs[5] & 0x7Fu) << 7, sp = (v->regs[6] & 7u) << 11;
    bool big = (v->regs[1] & R1_SIZE) != 0, mag = (v->regs[1] & R1_MAG) != 0;
    unsigned size = (big ? 16u : 8u) << (mag ? 1 : 0);
    unsigned sel[4], n = 0;

    for (unsigned s = 0; s < 32; s++) {
        uint8_t y = vr[(sa + s * 4u) & T9918_VRAM_MASK];
        if (y == 0xD0u) break;
        unsigned row = (uint8_t)(line - (uint8_t)(y + 1u));     /* y >= E0h is above the screen */
        if (row >= size) continue;
        if (n == 4) break;                                      /* fifth sprite on the line */
        sel[n++] = s;
    }
    while (n--) {                                               /* highest number first */
        unsigned s = sel[n], a = sa + s * 4u;
        unsigned row = (uint8_t)(line - (uint8_t)(vr[a & T9918_VRAM_MASK] + 1u));
        int x = vr[(a + 1u) & T9918_VRAM_MASK];
        unsigned name = vr[(a + 2u) & T9918_VRAM_MASK];
        uint8_t attr = vr[(a + 3u) & T9918_VRAM_MASK], col = attr & 15u;
        if (attr & 0x80u) x -= 32;                              /* early clock */
        if (!col) continue;
        if (mag) row >>= 1;
        if (big) name &= 0xFCu;
        unsigned pa = sp + name * 8u + row;
        unsigned halves = big ? 2u : 1u;
        for (unsigned h = 0; h < halves; h++) {
            uint8_t pat = vr[(pa + h * 16u) & T9918_VRAM_MASK];
            for (unsigned b = 0; b < 8; b++) {
                if (!(pat & (0x80u >> b))) continue;
                for (unsigned m = 0; m < (mag ? 2u : 1u); m++) {
                    int px = x + (int)(((h * 8u + b) << (mag ? 1 : 0)) + m);
                    if (px >= 0 && px < (int)T9918_WIDTH) idx[px] = col;
                }
            }
        }
    }
}

void t9918_render_line(const t9918_t *v, unsigned line, uint16_t *out,
                       unsigned out_width, int left) {
    const uint16_t bd = palette[v->regs[7] & 15u];
    int l = left < 0 ? 0 : left;
    if (l > (int)(out_width - 2u * T9918_WIDTH)) l = (int)(out_width - 2u * T9918_WIDTH);

    if (!(v->regs[1] & R1_BLNK) || line >= T9918_HEIGHT) {
        for (unsigned i = 0; i < out_width; i++) out[i] = bd;
        return;
    }
    if (v->regs[1] & R1_M1)        render_t1(v, line);
    else if (v->regs[1] & R1_M2)   render_mc(v, line);
    else if (v->regs[0] & R0_M3)   render_g2(v, line);
    else                           render_g1(v, line);
    if (!(v->regs[1] & R1_M1)) render_sprites(v, line);

    uint16_t tab[16];
    for (unsigned i = 0; i < 16; i++) tab[i] = i ? palette[i] : bd;
    for (int i = 0; i < l; i++) out[i] = bd;
    uint16_t *o = out + l;
    if (!((uintptr_t)o & 3u)) {
        uint32_t *w = (uint32_t *)o;
        for (unsigned i = 0; i < T9918_WIDTH; i++) w[i] = tab[idx[i] & 15u] * 0x10001u;
    } else {
        for (unsigned i = 0; i < T9918_WIDTH; i++)
            o[2u * i] = o[2u * i + 1u] = tab[idx[i] & 15u];
    }
    for (unsigned i = (unsigned)l + 2u * T9918_WIDTH; i < out_width; i++) out[i] = bd;
}
