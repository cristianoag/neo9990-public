/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * bus.h - Superimpose bus engine interface.
 * Declares V9990 bus handling, host shadow selection and console diagnostics.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#ifndef BUS_H
#define BUS_H

#include <stdbool.h>
#include <stdint.h>

/* Set up pins, PIO machines and DMA for the MSX bus. `v9990` is the v9990_t
 * (answered, ports 60h-6Fh); `t9918` (MSX1 host) and `msx2` (a v9958_t, MSX2
 * host) are the shadows that follow the host's own VDP on ports 98h-9Bh
 * without ever driving the bus. Both are fed all the time. */
void bus_init(void *v9990, void *t9918, void *msx2);

/* Which shadow is shown: 0 = auto (the 9918 until the host writes port 9Ah or
 * 9Bh, which only a V9938/V9958 has, then the MSX2 one), 1 = 9918, 2 = MSX2. */
void bus_set_host(unsigned mode);
/* True when the MSX2 shadow is the one to show. */
bool bus_host_is_msx2(void);

/* V9990 only: publish P#5 again after the video timing changed one of its
 * bits (called from the core0 interrupt). */
void bus_refresh_status(void);

/* core1 entry point: serves bus events and runs the blitter. */
void bus_core1_main(void);

/* Park core1 in a loop in SRAM that touches neither the flash nor the PSRAM
 * (true), or let it go on (false). Parking waits up to 50 ms for core1 to reach
 * it and returns false if it does not; the MSX bus is held while it is parked,
 * so keep it short. */
bool bus_pause_core1(bool pause);

/* Console "stat": health of core1 and the VDP bus state; "stat reset" clears
 * the counters and maxima. Runs on core0. */
void bus_print_stats(bool reset);

/* Console "vram": CRC32 of every 64KB VRAM block (V9990). */
void bus_print_vram_crc(void);

/* One entry of the raster log: kind 0 = register `idx` became `val`, kind 1 =
 * palette entry `idx` became `val` (0RRRRRGGGGGBBBBB); `t` is microseconds
 * since the start of the host frame (its frame interrupt). */
typedef struct { uint16_t t; uint8_t kind; uint8_t idx; uint16_t val; } rlog_t;

/* The last complete host frame, for the composer: registers R#0-R#27 and the
 * palette at its start, and the log of its changes. False when the host
 * gives no frame interrupts. `period_us` is the host's frame period. */
bool bus_raster_frame(rlog_t *out, unsigned max, unsigned *n, uint8_t regs[28],
                      uint16_t pal[256], uint32_t *period_us);

/* Console "hist": register events (R#0, 1, 2, 8, 9, 18, 23, 25) with their time in the host frame */
void bus_print_hist(void);
/* Console "vsnap": GRAPHIC 5 page 0 as it was when the display went off */
void bus_print_vsnap(void);

/* Console "out <port> <value>" (hex): write a port from core0 to test without
 * an MSX. Not synchronised with core1. */
void bus_debug_out(unsigned port, unsigned value);

#endif
