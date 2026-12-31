/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * main.c - Superimpose firmware: V9990 (answered) over a shadow of the
 * host's own VDP (TMS9918 on an MSX1, V9938/V9958 on an MSX2), which is
 * followed by listening to ports 98h-9Bh.
 *
 * Work split
 *   core0 : DVI scan-out interrupt, scanline composer, USB console
 *   core1 : MSX bus events, the blitter, the shadow replay and the shadow
 *           MSX2 command engine (bus.c)
 *   PIO0  : V9990 port decode (ports 60h-6Fh), /WAIT + /BUSDIR, data bus
 *   PIO1  : passive VDP port monitor (ports 90h-9Fh), drives nothing
 * V9990 video memory: 512KB, lower bank in SRAM, upper bank in the PSRAM.
 * MSX1 shadow video memory: 16KB, PSRAM. MSX2 shadow: 256KB window in the PSRAM
 * (the V9938 has 128KB at most).
 *
 * Picture: all chips are drawn on the same 640x480 canvas, so a 256 dot V9990
 * mode and the 256 dot shadow picture have the same width and line up
 * horizontally. The shadow picture is centered (the MSX2 one follows its own
 * height); the V9990 picture follows its own geometry (centered). Wherever the
 * V9990 shows a dot with YS set, a dot of a V9990 picture that is off (R#8 DISP
 * clear, standby), or its border with a YS backdrop, the shadow shows through.
 * Auto keeps opaque GFX9000 blanks black while redraws continue.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "board_pins.h"
#include "bus.h"
#include "dvi_out.h"
#include "platform.h"
#include "psram.h"
#include "settings.h"
#include "hardware/xip_cache.h"
#include "hardware/gpio.h"
#include "hardware/regs/io_qspi.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#include "t9918.h"
#include "v9958.h"
#include "v9990.h"
#include "v9990_vram.h"

#include "engines.h"
static volatile Engine visible;
static bool hra_started;
_Static_assert(V9968_VRAM_SIZE == V9990_VRAM_SIZE / 2, "shared bank");
_Static_assert(sizeof(geo3d_t) <= 0x10000, "Geo3D window");
static v9990_t v9990;
#define t9918 (*(t9918_t *)(PSRAM_BASE + 0xa0000))
_Static_assert(sizeof(t9918_t) <= 0x10000, "TMS window");
static v9958_t msx2;
/* The MSX2 shadow's VRAM lives in the PSRAM, after the V9990's upper bank. */
#define MSX2_VRAM (PSRAM_BASE + V9990_VRAM_SIZE / 2)
/* Lower VRAM bank, kept in SRAM. Frequently used data (layer A patterns,
 * sprites) and half of the blitter traffic therefore never touch the PSRAM. */
static uint8_t vram0[V9990_VRAM_SIZE / 2] __attribute__((aligned(4)));
static dvi_vdp_t video;

/* One scan-out interrupt clocks the selected engine. */

static unsigned __not_in_flash_func(v9990_height)(const void *v) {
    if (engine == HRA) return v9968_display_height(&hra);
    if (engine == SEGA) return sms_height(&sms);
    return v9990_display_height(v);
}
static void __not_in_flash_func(v9990_vbs)(void *v) { if (engine == HRA) v9968_video_vblank_start(&hra);
    else if (engine != SEGA) v9990_video_vblank_start(v); }
static void __not_in_flash_func(v9990_vbe)(void *v) { if (engine == HRA) v9968_video_vblank_end(&hra);
    else if (engine != SEGA) v9990_video_vblank_end(v); }
static void __not_in_flash_func(v9990_blank_line)(void *v, unsigned n) { if (engine != SEGA && engine != HRA) v9990_video_line_compare(v, n); }
static void __not_in_flash_func(v9990_line)(void *v, unsigned n) { if (visible == SEGA && engine == SEGA && n == 0) sms_epoch = timer_hw->timerawl;
    else if (engine == HRA) v9968_video_line(&hra, n);
    else if (engine != SEGA) v9990_video_line_start(v, n); }

/* Horizontal blank bit (P#5 bit 5). Programs spin on it, for instance inside
 * a line interrupt with interrupts masked, so it has to toggle for real. It is
 * pushed to the read table immediately instead of waiting for core1's next
 * loop pass. */
static void __not_in_flash_func(v9990_hblank)(void *v, bool on) {
    if (engine == SEGA) return;
    if (engine == HRA) {
        if (on) V9968_SET_BITS(hra.video_status, V9968_S2_HR);
        else V9968_CLR_BITS(hra.video_status, V9968_S2_HR);
        return;
    }
    v9990_t *p = v;
    if (on) {
        /* The real chip: 372 of the 2736 clock ticks of a line are border in
         * B0/B2/B4, 512 in the others (openMSX), plus the end of the line:
         * 10us and 16us. The game polls P#5 every 9us (IN, AND, JP at 3.58MHz
         * plus the bus wait), so a pulse that short is sometimes missed once
         * the read takes a little longer than on a real MSX: two extra us. */
        v9990_display_mode_t m = v9990_display_mode(p);
        bool overscan = m == V9990_MODE_B2 || m == V9990_MODE_B4;
        p->hr_width_us = overscan ? 12u : 18u;
        p->hr_start_us = timer_hw->timerawl;
        V9990_SET_BITS(p->status, V9990_ST_HR);
    } else {
        V9990_CLR_BITS(p->status, V9990_ST_HR);
    }
    bus_refresh_status();
}

/* PSRAM rows reach the renderer as single DMA bursts rather than one cache
 * miss every 8 bytes. While a line is decoded, the renderer starts the burst
 * for the next line's upper-bank row and collects it on the following call. */
static bool pf_busy;                  /* a burst is in flight */

static void __not_in_flash_func(v9990_prefetch_wait)(const v9990_t *v) {
    (void)v;
    if (pf_busy) { psram_stream_wait(); pf_busy = false; }
}

static bool __not_in_flash_func(v9990_prefetch)(const v9990_t *v, uint32_t phys,
                                                uint8_t *dst, uint32_t len) {
    if (!(phys & 0x40000u)) return false;
    v9990_prefetch_wait(v);
    pf_busy = psram_stream_start(dst, v->vram1 + (phys & 0x3FFFFu), len);
    return pf_busy;
}

static void __not_in_flash_func(v9990_fetch)(const v9990_t *v, uint32_t phys,
                                             uint8_t *dst, uint32_t len) {
    if (phys & 0x40000u) {
        v9990_prefetch_wait(v);
        psram_stream_read(dst, v->vram1 + (phys & 0x3FFFFu), len);
    } else {                                     /* lower bank, SRAM: word copy (memcpy lives in flash) */
        const uint32_t *s = (const uint32_t *)(v->vram + phys);
        uint32_t *d = (uint32_t *)dst;
        for (uint32_t i = 0; i < len / 4u; i++) d[i] = s[i];
    }
}

static uint32_t __not_in_flash_func(clock_us)(void) { return timer_hw->timerawl; }

/* ---- composer ---- */

typedef enum {
    VIEW_YS,        /* V9990 over the host VDP, YS dots and a picture that is off are transparent */
    VIEW_BLACK,     /* as VIEW_YS, and pure black V9990 dots are transparent too */
    VIEW_V9990,     /* V9990 only (the host VDP shows as black) */
    VIEW_MSX,       /* the host's own VDP shadow only (TMS9918 or MSX2) */
    VIEW_BLEND,     /* V9990 and host VDP at 50% each, host VDP alone where the V9990 is transparent */
    VIEW_AUTO       /* follow the Video9000 control port P#F and R#8 YSE */
} view_t;

static volatile view_t view = VIEW_AUTO;   /* what the console chose */
static view_t cur_view = VIEW_YS;          /* what the composer draws, fixed for each frame */
static bool ys_opaque;                     /* YS dots are not transparent (R#8 YSE = 0 in the auto view) */
static uint32_t finished_late, shadow_lines;

/* Opaque YS needs no speculative host fetch. Keep the normal on-demand
 * path for borders and display changes. Blending always needs the host. */
static inline bool opaque_picture(void) {
    return cur_view == VIEW_YS && ys_opaque;
}

static inline bool prefetch_shadow(void) {
    return cur_view != VIEW_V9990 && (!opaque_picture() || (!v9990.blank_hold && v9990_display_off(&v9990)));
}
static volatile int off_x, off_y;     /* shadow picture offset, output dots */
static volatile uint32_t frames_incomplete;   /* frames the composer did not finish */
static volatile uint32_t m2_fetches, m2_fetch_us;   /* MSX2 renderer block fetches */

#define A_LEFT   ((DVI_WIDTH - 2 * (int)T9918_WIDTH) / 2)       /* 64 */
#define A_TOP    ((DVI_HEIGHT - 2 * (int)T9918_HEIGHT) / 2)     /* 48 */
#define KEY      ((uint16_t)V9990_KEY_RGB565)

static uint16_t uline[2][DVI_WIDTH] __attribute__((aligned(4)));   /* shadow VDP lines, slot k & 1 */
static uint16_t vbuf[DVI_WIDTH] __attribute__((aligned(4)));    /* V9990 line shown on two output lines */
static const uint16_t blackline[DVI_WIDTH] __attribute__((aligned(4)));
static int32_t uline_key[2] = { -100, -100 };   /* shadow line in each slot, -1 = backdrop only */
static int32_t vbuf_line = -1;        /* V9990 line in vbuf */
static bool vbuf_key;                 /* ... and it may hold key dots */
static int32_t vbuf_under = -100;     /* shadow line merged into vbuf, -100 = none */
static int32_t pair_first = -1;   /* first DMA row of a B1 overlay or opaque P2 pair */

static void __not_in_flash_func(copy_line)(uint16_t *dst, const uint16_t *src) {
    uint32_t *d = (uint32_t *)dst;
    const uint32_t *s = (const uint32_t *)src;
    for (unsigned i = 0; i < DVI_WIDTH / 2; i += 4) {
        d[i] = s[i]; d[i + 1] = s[i + 1];
        d[i + 2] = s[i + 2]; d[i + 3] = s[i + 3];
    }
}

static void __not_in_flash_func(fill_line)(uint16_t *dst, uint16_t c) {
    uint32_t *d = (uint32_t *)dst, cc = (uint32_t)c * 0x10001u;
    for (unsigned i = 0; i < DVI_WIDTH / 2; i++) d[i] = cc;
}

/* What is under the V9990 on output line y: each shadow line is shown on
 * `a_scale` output lines and rendered once. The geometry and the choice of
 * shadow (MSX1 9918 or MSX2) are latched at the start of each frame. */
static bool a_msx2;
static int32_t a_top = A_TOP, a_scale = 2, a_h = T9918_HEIGHT;

/* Raster replay (MSX2): the renderer's own copy of the shadow `rv` follows the
 * host's last complete frame: its registers and palette as they were at the
 * frame start, then every logged change applied when the line it belongs to
 * is drawn (see the raster log in bus.c). */
static v9958_t rv;
static bool g5test;                     /* use rv with private PSRAM, leave core1's shadow intact */
static v9958_t *a_v = &msx2;                    /* the one the renderer reads */
static bool a_raster;
#define RL_MAX 448u
static rlog_t rl[RL_MAX];
static unsigned rl_n, rl_pos;
static int32_t a_t0_x10, a_tl_x10;              /* time of picture line 0, line time (0.1us) */
static volatile int rast_off_us;                /* console "rast": shifts the replay in time */
static uint32_t rl_frames, rl_frames_live;      /* frames replayed / drawn from the live registers */

static void apply_log(int32_t t);

static void __not_in_flash_func(latch_under_geometry)(void) {
    a_msx2 = g5test || bus_host_is_msx2();
    if (a_msx2) {
        v9958_video_vblank_end(&msx2);      /* blink, field and sprite shuffle bookkeeping */
        static uint16_t sp[256];
        uint8_t sr[28];
        uint32_t period = 0;
        a_raster = !g5test && bus_raster_frame(rl, RL_MAX, &rl_n, sr, sp, &period);
        if (g5test) {
            a_v = &rv;
        } else if (a_raster) {
            rv = msx2;
            for (unsigned r = 0; r < 28; r++) rv.regs[r] = sr[r];
            for (unsigned i = 0; i < 256; i++) rv.palette[i] = sp[i];
            rv.pal_gen++;
            a_v = &rv;
            rl_pos = 0;
            rl_frames++;
        } else {
            a_v = &msx2;
            rl_frames_live++;
        }
        a_h = (int32_t)v9958_display_height(a_v);
        a_scale = a_h <= DVI_HEIGHT / 2 ? 2 : 1;
        a_top = (DVI_HEIGHT - a_h * a_scale) / 2;
        if (a_raster) {
            /* one host line is period / 262.5 (NTSC) or / 312.5 (PAL); the
             * frame interrupt comes as the last picture line ends, so line 0
             * of the next picture starts (lines - picture lines) later */
            int32_t lines_x10 = period < 18000u ? 2625 : 3125;
            int32_t tl_x10 = (int32_t)(period * 100u / (uint32_t)lines_x10);
            int32_t lpf = (int32_t)v9958_lines_per_field(a_v);
            a_t0_x10 = (int32_t)(period * 10u) - lpf * tl_x10 + rast_off_us * 10;
            a_tl_x10 = tl_x10 * lpf / a_h;
        }
        if (prefetch_shadow()) {
            /* A split screen may still have the footer tables selected
             * at vertical blank. Warm the tables used by line zero. */
            if (a_raster && (v9958_mode(a_v) == V9958_MODE_G3 || v9958_mode(a_v) == V9958_MODE_G4))
                apply_log(a_t0_x10 / 10);
            v9958_prefetch_patterns(a_v);
        }
    } else {
        a_h = T9918_HEIGHT;
        a_scale = 2;
        a_top = A_TOP;
    }
}

/* Apply the logged register and palette changes up to time t (microseconds
 * from the host's frame interrupt). */
static void __not_in_flash_func(apply_log)(int32_t t) {
    while (rl_pos < rl_n && (int32_t)rl[rl_pos].t <= t) {
        const rlog_t *e = &rl[rl_pos++];
        if (e->kind == 0) {
            rv.regs[e->idx] = (uint8_t)e->val;
        } else {
            rv.palette[e->idx] = e->val;
            rv.pal_gen++;
        }
    }
}

/* Moves the line sideways by dx dots (positive = right), filling with c. */
static void __not_in_flash_func(shift_line)(uint16_t *l, int dx, uint16_t c) {
    if (dx > 0) {
        if (dx > DVI_WIDTH) dx = DVI_WIDTH;
        for (int i = DVI_WIDTH - 1; i >= dx; i--) l[i] = l[i - dx];
        for (int i = 0; i < dx; i++) l[i] = c;
    } else if (dx < 0) {
        dx = -dx;
        if (dx > DVI_WIDTH) dx = DVI_WIDTH;
        for (int i = 0; i < DVI_WIDTH - dx; i++) l[i] = l[i + dx];
        for (int i = DVI_WIDTH - dx; i < DVI_WIDTH; i++) l[i] = c;
    }
}

/* The host VDP line under output line y, -1 = outside its picture. */
static inline int32_t under_index(int32_t y) {
    int32_t ay = y - (a_top + off_y);
    return (ay >= 0 && ay < a_h * a_scale) ? ay / a_scale : -1;
}

static const uint16_t *__not_in_flash_func(under_line)(int32_t y) {
    if (cur_view == VIEW_V9990) return blackline;
    int32_t k = under_index(y);
    uint16_t *a = uline[k & 1];
    if (k != uline_key[k & 1]) {
        shadow_lines++;
        if (a_msx2) {
            if (k < 0) {
                fill_line(a, v9958_backdrop_rgb565(a_v));
            } else {
                if (a_raster) apply_log((a_t0_x10 + k * a_tl_x10) / 10);
                v9958_render_line(a_v, (unsigned)k, a, DVI_WIDTH);
                if (off_x) shift_line(a, off_x, v9958_backdrop_rgb565(a_v));
            }
        } else {
            t9918_render_line(&t9918, k < 0 ? 0xFFFFu : (unsigned)k, a, DVI_WIDTH, A_LEFT + off_x);
        }
        uline_key[k & 1] = k;
    }
    return a;
}

/* True when the shadow line under output line y is not rendered yet. */
static inline bool under_missing(int32_t y) {
    int32_t k = under_index(y);
    return prefetch_shadow() && uline_key[k & 1] != k;
}

/* USUB16 sets both GE bits for each nonzero halfword. SEL then
 * picks the two RGB565 pixels independently, even at a key boundary. */
static inline uint32_t select_pixels(uint32_t test, uint32_t fg, uint32_t bg) {
    uint32_t result;
    __asm__("usub16 %0, %1, %2\n\t"
            "sel %0, %3, %4"
            : "=&r"(result) : "r"(test), "r"(0x00010001u), "r"(fg), "r"(bg) : "cc");
    return result;
}

static void __not_in_flash_func(merge_line)(uint16_t *pixels, int32_t y) {
    uint32_t *d = (uint32_t *)pixels;
    const uint32_t key = KEY * 0x10001u;
    const bool blend = cur_view == VIEW_BLEND;
    const uint32_t *u = (const uint32_t *)(ys_opaque && !blend ? blackline : under_line(y));
    if (blend) {
        /* Halve each RGB component before adding, so no component or
         * halfword can carry into the next. An opaque key means black. */
        for (unsigned i = 0; i < DVI_WIDTH / 2; i++) {
            uint32_t p = d[i], bg = u[i];
            uint32_t half = (bg >> 1) & 0x7BEF7BEFu;
            uint32_t mix = ((p >> 1) & 0x7BEF7BEFu) + half;
            d[i] = select_pixels(p ^ key, mix, ys_opaque ? half : bg);
        }
    } else {
        /* KEY is one bit. Ignoring it matches exactly black and KEY.
         * For YS alone, XOR maps only KEY to zero. */
        _Static_assert((KEY & (KEY - 1)) == 0 && KEY, "single-bit key required");
        const uint32_t mask = cur_view == VIEW_BLACK ? ~key : ~0u;
        for (unsigned i = 0; i < DVI_WIDTH / 2; i++) {
            uint32_t p = d[i];
            d[i] = select_pixels((p ^ key) & mask, p, u[i]);
        }
    }
}

/* The view for the next frame: the console's choice, or, in the auto view,
 * what the Video9000 control port P#F and R#8 YSE ask for. */
static void __not_in_flash_func(update_cur_view)(void) {
    view_t v = view;
    bool opaque = false;
    if (v == VIEW_AUTO) {
        uint8_t c = v9990.video9000;
        if (!(c & V9990_VC_GEN)) {
            v = VIEW_V9990;
        } else if (!(c & V9990_VC_TRAN)) {
            v = VIEW_MSX;
        } else {
            v = (c & V9990_VC_YMIX) ? VIEW_BLEND : VIEW_YS;
            opaque = !(v9990.regs[V9990_R_CONTROL] & V9990_R8_YSE);
        }
    }
    cur_view = v;
    ys_opaque = opaque;
    v9990_set_ys_ignore(&v9990, opaque);
}

/* Compose output line y. `top`, `scale`, `height` are the V9990 picture. */
static void __not_in_flash_func(compose_line)(int32_t y, int32_t top, int32_t scale, int32_t height) {
    uint16_t *o = dvi_lines.line[y & (DVI_LINE_BUFFERS - 1)].px;
    if (cur_view == VIEW_MSX) {
        copy_line(o, under_line(y));
        return;
    }
    int32_t v = (y >= top && y < top + height * scale) ? (y - top) / scale : -1;
    if (v < 0 || v9990_display_off(&v9990)) {
        uint16_t c = v9990_border_rgb565(&v9990);
        if (c == KEY || (cur_view == VIEW_BLACK && c == 0)) copy_line(o, under_line(y));
        else fill_line(o, c);
        return;
    }
    const bool always = cur_view == VIEW_BLACK || cur_view == VIEW_BLEND;
    if (scale == 2 && !((y - top) & 1) && cur_view != VIEW_V9990 && !ys_opaque &&
        DVI_WIDTH == 640 && v9990.regs[V9990_R_SCREEN_MODE0] == 0x81 &&
        v9990.pal_ys && under_index(y) == under_index(y + 1)) {
        copy_line(o, under_line(y));
        if (v9990_overlay_bp4(&v9990, (unsigned)v, o, cur_view == VIEW_BLACK,
                              cur_view == VIEW_BLEND)) {
            pair_first = y;
            vbuf_line = -1;
            return;
        }
    }
    if (scale == 1) {
        v9990_render_line(&v9990, (unsigned)v, o, DVI_WIDTH);
        if (always || v9990_line_has_key(&v9990)) merge_line(o, y);
    } else if (opaque_picture() && scale == 2) {
        /* No merge and no dimming on the first row. Its DMA slot remains
         * readable until y+4. A missed first row or a scroll redo has no
         * valid tag, so render directly even on the second row. */
        if (((y - top) & 1) && vbuf_line == v)
            copy_line(o, dvi_lines.line[(y - 1) & (DVI_LINE_BUFFERS - 1)].px);
        else {
            v9990_render_line(&v9990, (unsigned)v, o, DVI_WIDTH);
            if (!((y - top) & 1) && V9990_DSPM(v9990.regs[V9990_R_SCREEN_MODE0]) == 1)
                pair_first = y;
        }
        vbuf_line = v;
    } else {
        /* The merge is the slow part, so it is done in place, once for both
         * output lines. A different shadow line (odd "off" dy) needs a new
         * V9990 line to merge into. */
        int32_t k = under_index(y);
        if (vbuf_line != v || (vbuf_under != -100 && vbuf_under != k)) {
            v9990_render_line(&v9990, (unsigned)v, vbuf, DVI_WIDTH);
            vbuf_line = v;
            vbuf_key = always || v9990_line_has_key(&v9990);
            vbuf_under = -100;
        }
        if (vbuf_key && vbuf_under != k) {
            merge_line(vbuf, y);
            vbuf_under = k;
        }
        copy_line(o, vbuf);
    }
}

/* Scanlines: every second line of a line-doubled picture keeps `scan_level`
 * percent of its brightness (0 = off; 75, 50 or 25). */
static volatile uint8_t scan_level;

static inline uint32_t dim75(uint32_t p) {
    return ((p >> 1) & 0x7BEF7BEFu) + ((p >> 2) & 0x39E739E7u);
}

static void __not_in_flash_func(dim_line)(uint16_t *px, const uint16_t *src, unsigned level) {
    uint32_t *d = (uint32_t *)px;
    const uint32_t *s = (const uint32_t *)src;
    if (level == 50u) {
        for (unsigned i = 0; i < DVI_WIDTH / 2; i++) d[i] = (s[i] >> 1) & 0x7BEF7BEFu;
    } else if (level == 75u) {
        for (unsigned i = 0; i < DVI_WIDTH / 2; i += 4) {
            d[i] = dim75(s[i]);         d[i + 1] = dim75(s[i + 1]);
            d[i + 2] = dim75(s[i + 2]); d[i + 3] = dim75(s[i + 3]);
        }
    } else {
        for (unsigned i = 0; i < DVI_WIDTH / 2; i++) d[i] = (s[i] >> 2) & 0x39E739E7u;
    }
}

static void __not_in_flash_func(compose)(int32_t y, int32_t top, int32_t scale, int32_t height) {
    unsigned level = scan_level;
    uint16_t *o = dvi_lines.line[y & (DVI_LINE_BUFFERS - 1)].px;
    /* The first line of the pair is still in the preceding DMA slot. Copy and
     * dim in a single pass, leaving time to prepare the next host line. */
    if (pair_first >= 0 && y == pair_first + 1 && !v9990_display_off(&v9990)) {
        const uint16_t *first = dvi_lines.line[pair_first & (DVI_LINE_BUFFERS - 1)].px;
        if (level) dim_line(o, first, level);
        else copy_line(o, first);
        return;
    }
    compose_line(y, top, scale, height);
    if (!level) return;
    /* the pairs of lines follow the picture that is on this line: the V9990
     * where it is drawn, else the host VDP */
    bool in_v = cur_view != VIEW_MSX && y >= top && y < top + height * scale && !v9990_display_off(&v9990);
    bool doubled = in_v ? scale == 2 : a_scale == 2;
    int32_t first = in_v ? top : a_top + off_y;
    if (doubled && ((y - first) & 1))
        dim_line(o, o, level);
}

/* ---- console ---- */

static const char *const view_names[] = { "ys", "black", "v9990", "msx", "blend", "auto" };

/* Keep console code small enough for the aligned DMA buffers to fit
 * in SRAM. Retain the normal speed optimizations for scan-out. */
#pragma GCC push_options
#pragma GCC optimize ("Os")
static void print_v9k(void) {
    uint8_t c = v9990.video9000;
    printf("Video9000 P#F %02X: GEN %u TRAN %u YMIX %u YM %u (S1 S0 %u%u, not used); R#8 YSE %u; view %s",
           c, !!(c & V9990_VC_GEN), !!(c & V9990_VC_TRAN), !!(c & V9990_VC_YMIX), !!(c & V9990_VC_YM),
           (c >> 6) & 1u, (c >> 5) & 1u, !!(v9990.regs[V9990_R_CONTROL] & V9990_R8_YSE), view_names[view]);
    if (view == VIEW_AUTO) printf(" (shows %s%s)", view_names[cur_view], ys_opaque ? ", YS ignored" : "");
    printf("\n");
}

static void print_snoop(void) {
    const t9918_t *t = &t9918;
    print_v9k();
    printf("scanlines %s\n", scan_level ? "on" : "off");
    if (g5test) printf("g5test on (overrides host)\n");
    printf("host VDP shown: %s\n", bus_host_is_msx2() ? "MSX2 (V9938/V9958 core)" : "MSX1 (TMS9918)");
    printf("9918 shadow: mode %s, regs", t9918_mode_name(t));
    for (unsigned i = 0; i < 8; i++) printf(" %02X", t->regs[i]);
    printf("\n  addr %04X, latch %s, VRAM writes %lu reads %lu, register writes %lu, address sets %lu\n",
           t->addr, t->second ? "second" : "first", (unsigned long)t->vram_writes,
           (unsigned long)t->vram_reads, (unsigned long)t->reg_writes,
           (unsigned long)t->addr_sets);
    const v9958_t *m = &msx2;
    printf("MSX2 shadow: mode %d, %u lines, %s, regs", (int)v9958_mode(m), v9958_display_height(m),
           (m->regs[1] & 0x40) ? "display on" : "display off");
    for (unsigned i = 0; i < 28; i++) printf("%s%02X", (i & 15) ? " " : "\n ", m->regs[i]);
    printf("\n  VRAM addr %05lX, palette index %u, pointer R#%u%s, border R#7 %02X\n",
           (unsigned long)m->vram_addr, m->pal_index, m->reg_ptr, m->reg_noinc ? " (fixed)" : "",
           m->regs[7]);
    printf("view %s, shadow offset %d,%d; composer gave up %lu frames; MSX2 block fetches %lu (%lu us)\n",
           view_names[view], off_x, off_y, (unsigned long)frames_incomplete,
           (unsigned long)m2_fetches, (unsigned long)m2_fetch_us);
    printf("V9990 bitmap lines: %lu, row fetch avg %lu.%02lu us, decode avg %lu.%02lu us\n",
           (unsigned long)v9990_prof_us[2],
           (unsigned long)(v9990_prof_us[2] ? v9990_prof_us[0] / v9990_prof_us[2] : 0),
           (unsigned long)(v9990_prof_us[2] ? v9990_prof_us[0] * 100u / v9990_prof_us[2] % 100u : 0),
           (unsigned long)(v9990_prof_us[2] ? v9990_prof_us[1] / v9990_prof_us[2] : 0),
           (unsigned long)(v9990_prof_us[2] ? v9990_prof_us[1] * 100u / v9990_prof_us[2] % 100u : 0));
    v9990_prof_us[0] = v9990_prof_us[1] = v9990_prof_us[2] = 0;
}

/* Console "bench": time the MSX2 renderer on the lines of the current screen,
 * with the block cache dropped (cold) and filled (warm). */
static void bench_m2(void) {
    v9958_t *v = g5test ? &rv : &msx2;
    uint16_t *buf = vbuf;                   /* the composer's spare line */
    vbuf_line = -1;
    unsigned h = v9958_display_height(v);
    for (int pass = 0; pass < 3; pass++) {
        if (pass < 2) { v9958_vc_gen = (v9958_vc_gen + 1u) & 0xFFFFFu; if (!v9958_vc_gen) v9958_vc_gen = 1; }
        uint32_t f0 = m2_fetches, fu0 = m2_fetch_us;
        uint32_t t0 = timer_hw->timerawl, worst = 0;
        for (unsigned y = 0; y < h; y++) {
            uint32_t l0 = timer_hw->timerawl;
            v9958_render_line(v, y, buf, DVI_WIDTH);
            uint32_t d = timer_hw->timerawl - l0;
            if (d > worst) worst = d;
        }
        uint32_t t = timer_hw->timerawl - t0;
        printf("bench %s: %u lines in %lu us (%lu us a line, worst %lu), %lu block fetches, %lu us in fetches\n",
               pass < 2 ? "cold" : "warm", h, (unsigned long)t, (unsigned long)(t / (h ? h : 1)),
               (unsigned long)worst, (unsigned long)(m2_fetches - f0), (unsigned long)(m2_fetch_us - fu0));
    }
    /* the composer's other work on a line */
    uint32_t t0 = timer_hw->timerawl;
    for (int i = 0; i < 100; i++) copy_line(buf, uline[0]);
    printf("copy_line %lu.%lu us\n", (unsigned long)(timer_hw->timerawl - t0) / 100,
           (unsigned long)((timer_hw->timerawl - t0) % 100));
}

/* Console "vrows": which 128 byte rows of the MSX2 shadow's VRAM hold data
 * (GRAPHIC 4/5 lines), as runs: first-last (page = row / 256), and, when a
 * line is wanted, its non-zero extent. */
static void vrows_m2(void) {
    const uint8_t *vr = msx2.vram;
    printf("MSX2 VRAM rows with data (128 bytes each):");
    int start = -1;
    for (unsigned row = 0; row <= 1024; row++) {
        bool used = false;
        if (row < 1024)
            for (unsigned i = 0; i < 128; i++) if (vr[row * 128 + i]) { used = true; break; }
        if (used && start < 0) start = (int)row;
        if (!used && start >= 0) { printf(" %d-%u", start, row - 1); start = -1; }
    }
    printf("\nR#2 %02X, R#9 %02X, R#18 %02X, R#23 %02X, R#25 %02X (live)\n", msx2.regs[2], msx2.regs[9],
           msx2.regs[18], msx2.regs[23], msx2.regs[25]);
}

/* Console "vcol <byte>": runs of equal values down one byte column of the
 * MSX2 shadow's VRAM, rows 0-511 (128 bytes a row): where a picture starts. */
static void vcol_m2(unsigned off) {
    const uint8_t *vr = msx2.vram;
    printf("MSX2 VRAM column %u: rows value:", off);
    int start = 0;
    uint8_t cur = vr[off];
    for (unsigned row = 1; row <= 512; row++) {
        uint8_t v = row < 512 ? vr[row * 128 + off] : (uint8_t)~cur;
        if (v != cur) {
            printf(" %d-%u=%02X", start, row - 1, cur);
            start = (int)row;
            cur = v;
        }
    }
    printf("\n");
}

/* Console "vmap <page>": the GRAPHIC 5 page (0-1) of the MSX2 shadow's VRAM as
 * text, one character per 4 lines by 8 dots: ' ' colour 0, '.' 1, 'o' 2, '#' 3
 * (the most frequent non-zero one in the cell), '+' when mixed. */
static void vmap_m2(unsigned page) {
    const uint8_t *vr = msx2.vram + (page & 3u) * 32768u;
    printf("MSX2 VRAM page %u (GRAPHIC 5 view), 64 rows of 4 lines:\n", page & 3u);
    for (unsigned cy = 0; cy < 64; cy++) {
        char line[65];
        for (unsigned cx = 0; cx < 64; cx++) {
            unsigned cnt[4] = {0, 0, 0, 0};
            for (unsigned dy = 0; dy < 4; dy++)
                for (unsigned b = 0; b < 2; b++) {
                    uint8_t v = vr[(cy * 4 + dy) * 128 + cx * 2 + b];
                    cnt[v >> 6]++; cnt[(v >> 4) & 3]++; cnt[(v >> 2) & 3]++; cnt[v & 3]++;
                }
            unsigned best = 0;
            for (unsigned c = 1; c < 4; c++) if (cnt[c] > cnt[best]) best = c;
            line[cx] = " .o#"[best];
        }
        line[64] = 0;
        printf("%02u %s\n", cy, line);
        if ((cy & 7u) == 7u) sleep_us(4000);
    }
}

/* Console "vcheck": does a burst read see what was just written through the
 * cached window? (Writes the unused top of the MSX2 shadow's VRAM.) */
static void vcheck_m2(void) {
    static uint8_t buf[256] __attribute__((aligned(4)));
    volatile uint8_t *vr = msx2.vram + 0x38000u;          /* lines 768-1023, unused by the boot */
    unsigned bad = 0, badbytes = 0;
    for (unsigned blk = 0; blk < 64; blk++) {
        for (unsigned i = 0; i < 256; i++) vr[blk * 256 + i] = (uint8_t)(blk * 7 + i * 3 + 1);
        psram_stream_read(buf, (const void *)(vr + blk * 256), 256);
        unsigned b = 0;
        for (unsigned i = 0; i < 256; i++) if (buf[i] != (uint8_t)(blk * 7 + i * 3 + 1)) b++;
        if (b) { bad++; badbytes += b; }
    }
    printf("vcheck: %u of 64 blocks differ after a write (%u bytes)\n", bad, badbytes);
}

/* Same G5 geometry as the MSX2+ logo. Rows 0,16,...,176 and 191 are
 * white, row 41 red. Keep the sprite terminator outside the picture. */
static void g5_pattern(void) {
    rv.vram = PSRAM_BASE + 0xb0000;
    v9958_reset(&rv);
    rv.regs[0] = 8;
    rv.regs[1] = 0x63;
    rv.regs[2] = 0x1f;
    rv.regs[5] = 0xfc;
    rv.regs[8] = 0x28;
    rv.vram[0x7e00] = 216;
    rv.palette[1] = 0x001f;
    rv.palette[2] = 0x7fff;
    rv.palette[3] = 0x7c00;
    for (unsigned y = 0; y < 192; y++)
        memset(rv.vram + y * 128, y == 41 ? 0xff : (y % 16 == 0 || y == 191) ? 0xaa : 0x55, 128);
}

/* Checksum of two 64KB blocks of the PSRAM, read around the flash write of
 * "save" to show that the PSRAM was not disturbed. */
static uint32_t psram_check(void) {
    xip_cache_clean_all();
    uint32_t c = 0;
    const uintptr_t bases[2] = { (uintptr_t)PSRAM_BASE, (uintptr_t)MSX2_VRAM };
    for (unsigned b = 0; b < 2; b++) {
        const volatile uint32_t *p =
            (const volatile uint32_t *)(bases[b] - XIP_BASE + XIP_NOCACHE_NOALLOC_BASE);
        for (unsigned i = 0; i < 16384; i++) c = ((c << 5) | (c >> 27)) ^ p[i];
    }
    return c;
}

/* Console "save" / "defaults": keep the scanline and view choices in the flash. */
static void save_settings(bool erase) {
    neo_settings_t s = { scan_level, (uint8_t)view };
    if (erase) {
        scan_level = 0;
        view = VIEW_AUTO;
    }
    if (v9990.vram_prefetch_wait) v9990.vram_prefetch_wait(&v9990);
    int r = settings_write(erase ? NULL : &s, psram_check);
    if (r == SETTINGS_OK) {
        if (erase) printf("saved settings erased; view auto, scanlines off\n");
        else printf("settings saved: view %s, scanlines %s\n", view_names[s.view], s.scan ? "on" : "off");
    } else if (r == SETTINGS_NO_PAUSE) {
        printf("not saved: the bus engine did not stop in time, try again\n");
    } else if (r == SETTINGS_PSRAM) {
        printf("saved, but the PSRAM check changed: reset the MSX\n");
    } else {
        printf("the flash does not read back what was written\n");
    }
}

static int __not_in_flash_func(super_cmd)(const char *line) {
    if (!strncmp(line, "engine", 6)) {
        if (engine != SEGA && engine != PREPARING) {
            if (!strcmp(line, "engine new")) request = SELECT_NEW;
            if (!strcmp(line, "engine old")) request = SELECT_OLD;
            if (!strcmp(line, "engine super")) request = RETURN_SUPER;
        }
        printf("owner %u visible %u request %u SMS frames %lu slips %lu max frame error %lu us\n",
               engine, visible, request, (unsigned long)sms.frames, (unsigned long)sms.slips, (unsigned long)sms.drift);
        return 1;
    }
    if (engine == SEGA && strcmp(line, "timing")) return 0;
    /* One short snapshot during blanking. The full stat dump can itself
     * stall the composer for several milliseconds over USB. */
    if (!strcmp(line, "timing")) {
        printf("timing %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n",
               (unsigned long)dvi_lines.frame, (unsigned long)dvi_lines.render_lines,
               (unsigned long)dvi_lines.render_us, (unsigned long)dvi_lines.render_late,
               (unsigned long)finished_late, (unsigned long)frames_incomplete,
               (unsigned long)dvi_lines.dma_late, (unsigned long)dvi_lines.dma_restarts,
               (unsigned long)shadow_lines, (unsigned long)scan_level);
        return 1;
    }
    if (!strcmp(line, "save")) {
        save_settings(false);
        return 1;
    }
    if (!strcmp(line, "defaults")) {
        save_settings(true);
        return 1;
    }
    if (!strncmp(line, "g5test", 6)) {
        if (!strcmp(line, "g5test on")) { g5_pattern(); g5test = true; }
        if (!strcmp(line, "g5test off")) g5test = false;
        printf("g5test %s\n", g5test ? "on" : "off");
        return 1;
    }
    if (strncmp(line, "vcheck", 6) == 0) {
        vcheck_m2();
        return 1;
    }
    if (strncmp(line, "vmap", 4) == 0) {
        vmap_m2((unsigned)strtoul(line + 4, NULL, 10));
        return 1;
    }
    if (strncmp(line, "vcol", 4) == 0) {
        vcol_m2((unsigned)strtoul(line + 4, NULL, 10) & 127u);
        return 1;
    }
    if (strncmp(line, "dbg", 3) == 0) {
        char *end;
        unsigned long f = strtoul(line + 3, &end, 10);
        if (end != line + 3) v9958_dbg_flags = (unsigned)f;
        printf("dbg flags %u (1 = ignore SP2 in the page choice)\n", v9958_dbg_flags);
        return 1;
    }
    if (strncmp(line, "vrows", 5) == 0) {
        vrows_m2();
        return 1;
    }
    if (strncmp(line, "rast", 4) == 0) {
        char *end;
        long us = strtol(line + 4, &end, 10);
        if (end != line + 4) rast_off_us = (int)us;
        printf("raster replay %s, shift %d us (positive = later in the host frame), %lu frames replayed, %lu live\n",
               a_raster ? "on" : "off (no host frame interrupt)", rast_off_us,
               (unsigned long)rl_frames, (unsigned long)rl_frames_live);
        return 1;
    }
    if (strncmp(line, "vsnap", 5) == 0) {
        bus_print_vsnap();
        return 1;
    }
    if (strncmp(line, "hist", 4) == 0) {
        bus_print_hist();
        return 1;
    }
    if (strncmp(line, "bench", 5) == 0) {
        bench_m2();
        return 1;
    }
    if (strncmp(line, "help", 4) == 0) {
        printf("NEO9990 Universal " NEO_FW_VERSION " commands: engine [new|old|super], timing, stat [reset], vram, out <port> <val>, psram [sweep],\n"
               "  view [ys|black|v9990|msx|blend|auto|swap], v9k [hex], scan [off|on|25|50|75], save, defaults,\n"
               "  off <dx> <dy>, host [auto|9918|msx2], snoop\n"
               "  g5test [on|off], bench, dbg [n], rast [us], hist, vsnap, vrows, vcol <byte>, vmap <page>, vcheck\n");
        return 1;
    }
    if (strncmp(line, "host", 4) == 0) {
        const char *a = line + 4;
        while (*a == ' ') a++;
        if (!strcmp(a, "auto")) bus_set_host(0);
        else if (!strcmp(a, "9918")) bus_set_host(1);
        else if (!strcmp(a, "msx2")) bus_set_host(2);
        printf("host %s\n", bus_host_is_msx2() ? "MSX2" : "9918");
        return 1;
    }
    if (strncmp(line, "view", 4) == 0) {
        const char *a = line + 4;
        while (*a == ' ') a++;
        view_t nv = view;
        for (unsigned i = 0; i < sizeof view_names / sizeof view_names[0]; i++)
            if (*a && strcmp(a, view_names[i]) == 0) nv = (view_t)i;
        if (!strcmp(a, "9918")) nv = VIEW_MSX;
        else if (!strcmp(a, "swap") || !strcmp(a, "toggle")) nv = cur_view == VIEW_MSX ? VIEW_V9990 : VIEW_MSX;
        view = nv;
        update_cur_view();
        printf("view %s", view_names[view]);
        if (view == VIEW_AUTO) printf(" (shows %s)", view_names[cur_view]);
        printf("\n");
        return 1;
    }
    if (strncmp(line, "scan", 4) == 0) {
        const char *a = line + 4;
        while (*a == ' ') a++;
        if (!strcmp(a, "off")) scan_level = 0;
        else if (!strcmp(a, "on")) scan_level = 50;
        else if (*a >= '0' && *a <= '9') {
            unsigned long n = strtoul(a, NULL, 10);
            scan_level = n >= 63 ? 75 : n >= 38 ? 50 : n ? 25 : 0;
        }
        if (scan_level) printf("scanlines on: every second line of a doubled picture at %u%%\n", scan_level);
        else printf("scanlines off\n");
        return 1;
    }
    if (strncmp(line, "v9k", 3) == 0) {
        char *end;
        unsigned long c = strtoul(line + 3, &end, 16);
        if (end != line + 3) v9990_write_port(&v9990, V9990_PORT_VIDEO9000, (uint8_t)c);
        print_v9k();
        return 1;
    }
    if (strncmp(line, "off", 3) == 0) {
        char *end;
        long dx = strtol(line + 3, &end, 10);
        long dy = strtol(end, &end, 10);
        off_x = (int)dx;
        off_y = (int)dy;
        printf("9918 offset %d,%d\n", off_x, off_y);
        return 1;
    }
    if (strncmp(line, "snoop", 5) == 0) {
        print_snoop();
        return 1;
    }
    return 0;
}

/* The MSX2 renderer's VRAM block fetch: one PSRAM burst */
#pragma GCC pop_options
static void __not_in_flash_func(m2_fetch)(void *dst, const void *src, uint32_t len) {
    uint32_t t0 = timer_hw->timerawl;
    v9990_prefetch_wait(&v9990);
    psram_stream_read(dst, src, len);
    m2_fetches++;
    m2_fetch_us += timer_hw->timerawl - t0;
}

/* ---- BOOTSEL button ---- */

/* The BOOTSEL button is the module's flash chip select: float that pin for
 * a moment and read it back. Nothing runs from or reads the flash meanwhile
 * (the firmware is copied to SRAM at boot), and interrupts are off. */
static bool __no_inline_not_in_flash_func(bootsel_pressed)(void) {
    uint32_t irq = save_and_disable_interrupts();
    hw_write_masked(&ioqspi_hw->io[1].ctrl, GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile int i = 0; i < 1000; i++) {}
    bool pressed = !(sio_hw->gpio_hi_in & SIO_GPIO_HI_IN_QSPI_CSN_BITS);   /* low = pressed */
    hw_write_masked(&ioqspi_hw->io[1].ctrl, GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(irq);
    return pressed;
}

/* Decide a short press on release. Hold for 90 frames to toggle HRA. */
static void __not_in_flash_func(bootsel_poll)(void) {
    static unsigned held;
    if (bootsel_pressed()) {
        if (held < 1000u) held++;
        if (held == 90 && engine != SEGA)
            request = engine == HRA ? RETURN_SUPER : SELECT_NEW;
    } else {
        if (held >= 3 && held < 90 && engine == SUPER) {
            view = cur_view == VIEW_MSX ? VIEW_V9990 : VIEW_MSX;
            update_cur_view();
            printf("BOOTSEL: view %s\n", view_names[view]);
        }
        held = 0;
    }
}

/* ---- render loop ---- */

/* Output line y is composed once line y - scale is on screen (scale = output
 * lines per V9990 line), which keeps the V9990 one VDP line ahead of the beam
 * as in the V9990 firmware: register and palette writes made by a line
 * interrupt handler show that soon. */
static void __not_in_flash_func(render_loop)(void) {
    int32_t next_y = DVI_HEIGHT;            /* waits for the blanking interval */
    bool prepared = false;
    int32_t top = 0, scale = 2, height = 0, lead = 2;
    int32_t prev_cur = 0;

    for (;;) {
        int32_t cur = dvi_lines.out_line;   /* output line on screen, negative in blanking */

        /* A frame the composer did not finish before the beam wrapped: give it
         * up and start the new one in step with the beam, instead of carrying
         * the lag (and a cut-off bottom) into the next frames. */
        if (cur < prev_cur && next_y < DVI_HEIGHT) {
            frames_incomplete++;
            next_y = DVI_HEIGHT;
        }
        prev_cur = cur;

        if (next_y >= DVI_HEIGHT) {
            if (cur < 0) {                  /* the frame is composed: set up the next one */
                next_y = 0;
                prepared = false;
                uline_key[0] = uline_key[1] = -100;
                pair_first = -1;
                vbuf_line = -1;
                v9990_prefetch_wait(&v9990);
                bootsel_poll();
                neo_console_poll(super_cmd);  /* g5test can switch the use of rv */
                update_cur_view();
                v9990_update_blank_hold(&v9990);
                Engine selected = engine;
                if (selected != HRA) hra_started = false;
                else if (hra.regs[1] & 64) hra_started = true;
                Engine next = selected == SEGA ? SEGA : hra_started ? HRA : SUPER;
                if (next != visible) {
                    for (unsigned k = 0; k < DVI_LINE_BUFFERS; k++)
                        fill_line(dvi_lines.line[k].px, 0);
                    visible = next;
                }
                if (selected == HRA && !hra_started) cur_view = VIEW_MSX;
                if (visible == SUPER) latch_under_geometry();
            }
            continue;
        }
        if (!prepared) {
            /* the V9990 geometry of the new frame is published 16 lines before it */
            if (cur < -4) continue;
            top = (int32_t)dvi_lines.geom_top;
            scale = (int32_t)dvi_lines.geom_scale;
            height = (int32_t)dvi_lines.geom_height;
            /* How far ahead of the beam a line is composed: one V9990 line,
             * but at least two output lines. A 1x picture (16bpp, 424 lines)
             * has a line time of 31.8us and average line costs of 25-29us, so
             * a single output line of slack turned every slow line into a
             * late one; two absorb the spikes. (Four buffers are in use.) */
            lead = scale < 2 ? 2 : scale;
            /* Host-only output can use the last free DMA slot without
             * advancing visible V9990 raster effects. */
            if (visible == SUPER && (cur_view == VIEW_MSX || v9990_display_off(&v9990)))
                lead = DVI_LINE_BUFFERS - 1;
            prepared = true;
        }

        /* DMA reuses a slot every four lines. Writing expired lines into
         * those slots stretches the rest of the picture down the screen.
         * Skip missed deadlines; under_line advances the log to the new y. */
        if (next_y <= cur) {
            dvi_lines.render_late += (uint32_t)(cur + 1 - next_y);
            next_y = cur + 1;
            if (next_y >= DVI_HEIGHT) {
                frames_incomplete++;
                continue;
            }
        }
        if (next_y <= cur + lead) {
            uint32_t t0 = timer_hw->timerawl;
            if (visible == SUPER) compose(next_y, top, scale, height);
            else {
                uint16_t *dst = dvi_lines.line[next_y & (DVI_LINE_BUFFERS - 1)].px;
                int rel = next_y - top;
                if (scale == 2 && (rel & 1) && vbuf_line == next_y - 1) {
                    copy_line(dst, vbuf);
                } else {
                    unsigned row = rel < 0 ? ~0u : (unsigned)(rel / scale);
                    if (visible == SEGA) sms_render(&sms, row, vbuf);
                    else if (row < (unsigned)height) v9968_render_line(&hra, row, vbuf, DVI_WIDTH);
                    else fill_line(vbuf, v9968_backdrop_rgb565(&hra));
                    vbuf_line = next_y;
                    copy_line(dst, vbuf);
                }
            }
            if (dvi_lines.out_line >= next_y) finished_late++;
            uint32_t dt = timer_hw->timerawl - t0;
            dvi_lines.render_lines++;
            dvi_lines.render_us += dt;
            if (dt > dvi_lines.render_max_us) dvi_lines.render_max_us = dt;
            next_y++;
        } else if (visible == SUPER && engine != HRA && v9990.redo_line) {
            /* a scroll restart at this line: the line after it was drawn
             * before the new scroll value, so draw it again unless it is
             * already on screen */
            uint32_t r = __atomic_exchange_n(&v9990.redo_line, 0, __ATOMIC_RELAXED) - 1u;
            int32_t y0 = top + (int32_t)r * scale;
            if ((int32_t)r < height && y0 > cur && y0 < next_y) {
                pair_first = -1;
                vbuf_line = -1;
                for (int32_t k = 0; k < scale; k++)
                    if (y0 + k > cur && y0 + k < next_y) compose(y0 + k, top, scale, height);
                dvi_lines.render_lines++;
            }
        } else if (visible == SUPER && under_missing(next_y)) {
            /* Idle: render the next shadow line now, so that the output line
             * which needs it only has the V9990 line and the merge to do. */
            uint32_t t0 = timer_hw->timerawl;
            (void)under_line(next_y);
            dvi_lines.render_us += timer_hw->timerawl - t0;
        }
    }
}

int main(void) {
    neo_release_bus_outputs();
    neo_init_clocks();
    stdio_init_all();

    printf("NEO9990 Universal (V9990 + shadow, V9968, SMS) " NEO_FW_VERSION ", clk_sys %lu Hz\n",
           (unsigned long)clock_get_hz(clk_sys));

    neo_settings_t saved;
    if (settings_load(&saved) && saved.view <= VIEW_AUTO &&
        (saved.scan == 0 || saved.scan == 75 || saved.scan == 50 || saved.scan == 25)) {
        view = (view_t)saved.view;
        scan_level = saved.scan;
        printf("saved settings: view %s, scanlines %s\n", view_names[view], scan_level ? "on" : "off");
    } else {
        printf("no saved settings\n");
    }

    size_t psram_size = psram_init();
    printf("PSRAM %u KB\n", (unsigned)(psram_size / 1024));
    if (psram_size < 0xf0000u) {
        /* Keep the halted state visible on the console: the boot banner is
         * long gone by the time a terminal is attached. The MSX bus stays
         * unanswered, so the computer still boots. */
        for (absolute_time_t t = get_absolute_time();;) {
            if (time_reached(t)) {
                printf("PSRAM not found (%u KB): V9990 halted, the MSX bus is not answered\n",
                       (unsigned)(psram_size / 1024));
                t = make_timeout_time_ms(1000);
            }
            neo_console_poll(NULL);
        }
    }

    v9968_init(&hra, vram0, (geo3d_t *)(PSRAM_BASE + 0x80000));
    v9990_init_banks(&v9990, vram0, PSRAM_BASE);
    v9990.now_us = clock_us;
    v9990_prof_clock = clock_us;
    psram_stream_init();
    v9990.vram_fetch = v9990_fetch;
    v9990.vram_prefetch = v9990_prefetch;
    v9990.vram_prefetch_wait = v9990_prefetch_wait;
    t9918_init(&t9918);
    v9958_init(&msx2, MSX2_VRAM);
    msx2.gamma = false;                     /* plain colours, like the V9990 ones */
    v9958_vram_fetch = m2_fetch;
    bus_init(&v9990, &t9918, &msx2);
    video = (dvi_vdp_t){ &v9990, v9990_height, v9990_vbs, v9990_vbe, v9990_line,
                         v9990_hblank, false, v9990_blank_line };

    multicore_launch_core1(bus_core1_main);
    dvi_out_start(&video);
    render_loop();
}
