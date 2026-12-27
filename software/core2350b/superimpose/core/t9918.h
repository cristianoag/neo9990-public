/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * t9918.h - Shadow TMS9918A/TMS9928A for superimpose. Plain C, no Pico SDK.
 *
 * The cartridge does not answer the host's VDP ports; it only watches them
 * (neo_snoop in bus.pio) and replays every access into this model, so that its
 * VRAM and registers follow the real chip's. The model has no CPU-visible side:
 * no status flags, no interrupt, no collision detection.
 *
 * Port 0 = data (98h), port 1 = control/status (99h).
 *
 * Written from the TMS9918A data manual and the well-known behaviour of the
 * chip (address and read-ahead buffer rules, graphics 2 table masks).
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */
#ifndef T9918_H
#define T9918_H

#include <stdbool.h>
#include <stdint.h>

#define T9918_VRAM_SIZE  0x4000u
#define T9918_VRAM_MASK  (T9918_VRAM_SIZE - 1u)

#define T9918_WIDTH      256u               /* active picture, dots */
#define T9918_HEIGHT     192u               /* active picture, lines */

typedef struct {
    uint8_t  vram[T9918_VRAM_SIZE];
    uint8_t  regs[8];
    uint8_t  latch;             /* first byte of a port 1 pair */
    bool     second;            /* port 1: the next byte is the second one */
    uint16_t addr;              /* 14-bit VRAM address */
    uint8_t  read_ahead;        /* what the next data port read returns */

    /* diagnostics */
    uint32_t vram_writes, vram_reads, reg_writes, addr_sets;
    uint8_t  last_reg_val[8];
} t9918_t;

void t9918_init(t9918_t *v);
/* /RESET: R#0 and R#1 clear, VRAM is kept (the real chip does the same) */
void t9918_reset(t9918_t *v);

void t9918_snoop_write(t9918_t *v, unsigned port, uint8_t data);
void t9918_snoop_read(t9918_t *v, unsigned port);

/* Screen mode name for the console: "G1", "G2", "MC", "T1" or "BLANK" */
const char *t9918_mode_name(const t9918_t *v);

/* Render picture line `line` (0..191) into `out` as RGB565, `out_width`
 * dots: the 256 dots are doubled and start at `left`, the rest is backdrop. */
void t9918_render_line(const t9918_t *v, unsigned line, uint16_t *out,
                       unsigned out_width, int left);
uint16_t t9918_backdrop_rgb565(const t9918_t *v);

#endif
