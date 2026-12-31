/* Timing fallback for MSX2 split screens when cartridge /INT is unavailable. */
#ifndef NEO_RASTER_SYNC_H
#define NEO_RASTER_SYNC_H

#include <stdbool.h>
#include <stdint.h>

/* A repeating line interrupt can look like a frame clock. If its handler
 * masks IE1, an ensuing /INT with only IE0 enabled should arrive at
 * vertical blank. Allow for the VDP interrupt offset and sampling jitter. */
static inline uint32_t raster_blank_delay(uint8_t r0, uint8_t r1, uint8_t r9,
                                          uint8_t r19, uint8_t r23) {
    unsigned line = (uint8_t)(r19 - r23);
    unsigned height = (r9 & 0x80) ? 212 : 192;
    if (!(r0 & 0x10) || !(r1 & 0x20) || line >= height) return 0;
    return ((height - line) * 636u + 5u) / 10u;
}

static inline uint32_t raster_blank_period(uint32_t delay, uint32_t dt, uint8_t r0,
                                           uint8_t r1, uint8_t r9) {
    if (!delay || (r0 & 0x10) || !(r1 & 0x20) || dt < 300u ||
        dt + 200u < delay || dt > delay + 200u) return 0;
    /* The previous estimate may span only blank-to-split. Seed the
     * next edge from the VDP standard, then resume measuring /INT. */
    return (r9 & 2) ? 19968u : 16686u;
}

typedef struct {
    uint32_t line_read, last_enabled, candidate, period;
    bool armed, have_candidate, saw_line_irq, saw_line_read;
} raster_sync_t;

/* A split-screen ISR can check S#1 for a line interrupt, then acknowledge
 * vertical blank via S#0. S#2 polling in the line handler cancels the pair.
 * The snooper samples /RD early, so do not rely on the returned data byte.
 * Require two consecutive NTSC or PAL intervals before accepting the pair. */
static inline uint32_t raster_status_read(raster_sync_t *s, uint8_t status, uint32_t now,
                                          bool line_irq_enabled) {
    bool paired = s->armed && now - s->line_read < 150u;
    s->armed = false;
    if (status == 1) {
        /* Some handlers turn IE1 off at the split, poll S#1 until a
         * second scanline, then clear S#0. Only an isolated S#1 read
         * can mark vertical blank. Remember IE1 for one PAL frame. */
        if (line_irq_enabled) {
            s->last_enabled = now;
            s->saw_line_irq = true;
        } else if (now - s->last_enabled > 21000u) {
            s->saw_line_irq = false;
        }
        s->armed = s->saw_line_irq && (!s->saw_line_read || now - s->line_read > 300u);
        s->line_read = now;
        s->saw_line_read = true;
    }
    if (status != 0 || !paired) return 0;

    uint32_t dt = now - s->candidate;
    s->candidate = now;
    if (!s->have_candidate || !((dt >= 16100u && dt <= 17200u) ||
                                (dt >= 19400u && dt <= 20600u))) {
        s->have_candidate = true;
        s->period = 0;
        return 0;
    }
    if (!s->period || dt + 400u < s->period || dt > s->period + 400u) {
        s->period = dt;
        return 0;
    }
    s->period = (s->period * 7u + dt) / 8u;
    return s->period;
}

#endif
