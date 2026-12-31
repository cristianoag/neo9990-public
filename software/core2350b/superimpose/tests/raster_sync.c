/* Replay synthetic VDP status read timings, including a Gradius split. */
#include <assert.h>
#include <stdio.h>
#include "raster_sync.h"

static uint32_t frame(raster_sync_t *s, uint32_t t) {
    /* Line handler polls S#2 and clears S#0 before the real vertical IRQ. */
    assert(!raster_status_read(s, 1, t - 1300, true));
    assert(!raster_status_read(s, 2, t - 1270, true));
    assert(!raster_status_read(s, 0, t - 1190, true));
    assert(!raster_status_read(s, 1, t - 19, true));
    return raster_status_read(s, 0, t, true);
}

int main(void) {
    /* SCREEN 5 game splits near the footer and masks IE1. */
    uint32_t delay = raster_blank_delay(0x16, 0x62, 0x80, 0xb7, 4);
    assert(delay == 2099);
    /* A second game start learned 14439 us from blank to split.
     * After the next 2247 us edge the following split must be ignored. */
    uint32_t recovered = raster_blank_period(delay, 2247, 6, 0x62, 0x80);
    assert(recovered == 16686 && 14439 + 800 < recovered);
    assert(raster_blank_period(delay, 2040, 6, 0x62, 0x82) == 19968);
    assert(!raster_blank_period(delay, 2040, 0x16, 0x62, 0x80));
    assert(!raster_blank_period(delay, 2040, 6, 0x42, 0x80));
    assert(!raster_blank_period(delay, 400, 6, 0x62, 0x80));
    assert(!raster_blank_period(delay, 16686, 6, 0x62, 0x80));
    assert(!raster_blank_delay(6, 0x62, 0x80, 0xb7, 4));
    assert(!raster_blank_delay(0x16, 0x62, 0, 200, 4));
    raster_sync_t s = {0};
    uint32_t t = UINT32_MAX - 20000u;
    assert(!frame(&s, t));
    assert(!frame(&s, t += 16688));
    assert(frame(&s, t += 16688) == 16688);
    for (unsigned i = 0; i < 120; i++) {
        uint32_t period = frame(&s, t += i & 1 ? 16708 : 16668);
        assert(period >= 16668 && period <= 16708);
    }
    assert(!frame(&s, t += 50000));
    assert(!frame(&s, t += 20000));
    assert(frame(&s, t += 20000) == 20000);
    assert(!frame(&s, t += 16688));
    assert(frame(&s, t += 16688) == 16688);
    for (unsigned i = 0; i < 20; i++) {
        t += 16688;
        assert(!raster_status_read(&s, 0, t, true));
        assert(!raster_status_read(&s, 1, t + 5, true));
        assert(!raster_status_read(&s, 0, t + 200, true));
    }
    for (unsigned i = 0; i < 100; i++) {
        assert(!raster_status_read(&s, 1, t += 30, true));
        assert(!raster_status_read(&s, 0, t += 30, true));
    }
    s = (raster_sync_t){0};
    for (unsigned i = 0; i < 60; i++) {
        t += 16688;
        /* Title screen: IE1 goes off at line 62. Poll to line 68.
         * The final S#1/S#0 pair of the poll must not start a frame. */
        assert(!raster_status_read(&s, 1, t - 8300, true));
        for (unsigned j = 0; j < 40; j++)
            assert(!raster_status_read(&s, 1, t - 8260 + 9 * j, false));
        assert(!raster_status_read(&s, 0, t - 7880, false));
        assert(!raster_status_read(&s, 1, t - 20, false));
        assert(raster_status_read(&s, 0, t, false) == (i < 2 ? 0 : 16688));
    }
    /* Enter gameplay, then a program with no line interrupts. */
    assert(frame(&s, t += 16688) == 16688);
    for (unsigned i = 0; i < 5; i++) {
        t += i ? 16688 : 33376;
        assert(!raster_status_read(&s, 1, t - 20, false));
        assert(!raster_status_read(&s, 0, t, false));
    }
    puts("Raster fallback timing passed");
}
