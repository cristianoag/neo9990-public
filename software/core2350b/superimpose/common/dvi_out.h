/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * dvi_out.h - DVI scan-out interface (dvi_out.c).
 * Hands scanlines from the VDP renderer to the DVI scan-out interrupt on core0.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#ifndef DVI_OUT_H
#define DVI_OUT_H

#include <stdbool.h>
#include <stdint.h>

#define DVI_WIDTH        640
#define DVI_HEIGHT       480
#define DVI_LINE_BUFFERS 4          /* power of two */

/* The emulated VDP as seen by the video output (callbacks run in the DVI
 * DMA IRQ on core0). */
typedef struct {
    void *vdp;
    unsigned (*height)(const void *vdp);    /* picture lines, latched per frame */
    void (*vblank_start)(void *vdp);
    void (*vblank_end)(void *vdp);
    /* Render-ahead mode (just_in_time = false): line(n) when line n starts
     * on screen; the renderer runs up to DVI_LINE_BUFFERS - 1 lines ahead.
     * Just-in-time mode: line(n) when line n - 1 starts on screen, and line n
     * is rendered during the last output line of n - 1, so a register
     * written by a line interrupt handler shows on the next line. */
    void (*line)(void *vdp, unsigned n);
    void (*hblank)(void *vdp, bool on);     /* may be NULL */
    bool just_in_time;
    void (*blank_line)(void *vdp, unsigned n);  /* render-ahead line IRQs outside picture */
} dvi_vdp_t;

/* Count output scans from the end of the picture across DVI frame wrap.
 * The renderer resets its scroll counters early, independently of this clock. */
typedef struct {
    unsigned line, scale, sub;
} dvi_blank_clock_t;

static inline void dvi_blank_tick(dvi_blank_clock_t *clock, const dvi_vdp_t *vdp) {
    if (!clock->scale) return;
    if (clock->sub == 0 && vdp->blank_line)
        vdp->blank_line(vdp->vdp, clock->line++);
    if (++clock->sub == clock->scale) clock->sub = 0;
}

/* One output line as sent to HSTX: the horizontal sync command list, then
 * the pixels, in one DMA block (every line is a block of the same length,
 * see dvi_out.c). */
#define DVI_LINE_CMD_WORDS 9
typedef struct {
    uint32_t cmd[DVI_LINE_CMD_WORDS];   /* set by dvi_out_start() */
    uint16_t px[DVI_WIDTH];
} dvi_line_t;

/* Scanline hand-off between the DVI IRQ and the renderer (both on core0).
 * Superimpose firmware: the buffers hold output lines, not VDP lines. Every
 * one of the 480 active output lines is composed by the renderer (indexed by
 * output line % N), so the border around the V9990 picture can show the
 * shadow 9918 too; the VDP events still follow the V9990 picture geometry. */
typedef struct {
    dvi_line_t line[DVI_LINE_BUFFERS];  /* indexed by output line % N */
    volatile int32_t  out_line;     /* output line being scanned out (0..479), negative in blanking */
    volatile int32_t  src_line;     /* V9990 line being scanned out, -1 outside */
    volatile int32_t  pos;          /* output line - picture top (may be < 0) */
    volatile uint32_t frame;        /* incremented at the end of each V9990 picture */
    volatile uint32_t src_height;   /* latched per frame */
    volatile uint32_t scale;        /* output lines per VDP line (1 or 2) */
    /* V9990 picture geometry of the frame that starts next, published 16
     * output lines ahead of its first line */
    volatile uint32_t geom_top, geom_scale, geom_height;
    /* renderer timing (USB serial "stat") */
    volatile uint32_t render_lines, render_us, render_max_us;
    volatile uint32_t render_late;  /* lines rendered after their scan-out began */
    volatile uint32_t dma_late;     /* IRQs that found several lines sent (late IRQ) */
    volatile uint32_t dma_restarts; /* output restarted: frame period was wrong */
} dvi_lines_t;

extern dvi_lines_t dvi_lines;

/* Set up HSTX + DMA for 640x480@60 and start output. clk_hstx must be
 * 126MHz (see main.c). Must be called on the core that will take the IRQ. */
void dvi_out_start(const dvi_vdp_t *vdp);

/* USB serial "stat": clocks, HSTX and DMA state of the output. */
void dvi_print_debug(void);

#endif
