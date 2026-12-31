/* Compare in-place B1 overlay with a full bitmap and scalar composition. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "v9990.h"

static v9990_t v;
static uint8_t ram[V9990_VRAM_SIZE];
static _Alignas(4) uint16_t fg[640], host[640], actual[640];

static void replay(void) {
    FILE *console = fopen("tests/overlay.txt", "r");
    FILE *basic = fopen("tests/overlay.bas", "r");
    assert(console && basic);
    char line[128];
    unsigned p, val, bp, bv, writes = 0;
    v9990_init(&v, ram);
    while (fgets(line, sizeof line, basic)) {
        if (sscanf(line, "%*u OUT &H%x,&H%x", &bp, &bv) != 2) continue;
        assert(fscanf(console, " out %x %x", &p, &val) == 2);
        assert(p + 0x60 == bp && val == bv);
        v9990_write_port(&v, p, val);
        if (v.cmd.op) {
            assert(v.cmd.op == V9990_CMD_LMMV);
            while (v9990_cmd_step(&v, 1024)) {}
        }
        writes++;
    }
    assert(writes == 154 && fscanf(console, " %c", line) == EOF);
    fclose(console);
    fclose(basic);
    assert(v.video9000 == 0x18 && v.regs[8] == 0xe0);
    v9990_render_line(&v, 4, fg, 640);
    for (unsigned n = 0; n < 4; n++) assert(fg[90 + n * 122] == v.palette_rgb565[n + 1]);
    v9990_render_line(&v, 170, fg, 640);
    assert(fg[90] == 0 && fg[130] == 0xffff && fg[200] == V9990_KEY_RGB565);
}

static void control(uint8_t value) {
    v9990_write_port(&v, V9990_PORT_REG_SELECT, 0x88);
    v9990_write_port(&v, V9990_PORT_REG_DATA, value);
}

static void auto_frame(void) {
    v9990_set_ys_ignore(&v, !(v.regs[8] & V9990_R8_YSE));
    v9990_update_blank_hold(&v);
}

static void room_change(void) {
    v9990_init(&v, ram);
    v.regs[6] = 0x95;
    control(0x42);
    auto_frame();
    assert(v9990_border_rgb565(&v) == V9990_KEY_RGB565);

    v9990_write_port(&v, V9990_PORT_VRAM_DATA, 1);
    auto_frame();
    assert(v9990_border_rgb565(&v) == V9990_KEY_RGB565);

    /* Prince of Persia toggles DISP with YSE clear. */
    v.palette_rgb565[0] = 0x1234;
    control(0xc2);
    auto_frame();
    assert(v9990_border_rgb565(&v) == 0x1234);
    control(0x42);
    assert(v9990_border_rgb565(&v) == 0); /* same frame */
    for (int i = 0; i < 3 * V9990_BLANK_FRAMES; ++i) {
        if (i % 20 == 0) v9990_write_port(&v, V9990_PORT_VRAM_DATA, 2);
        auto_frame();
        assert(v9990_border_rgb565(&v) == 0);
    }
    /* A short command between frames also renews the idle interval. */
    v9990_write_port(&v, V9990_PORT_REG_SELECT, 0x80 | V9990_R_CMD_OP);
    v9990_write_port(&v, V9990_PORT_REG_DATA, V9990_CMD_LMMV << 4);
    while (v9990_cmd_step(&v, 1024)) {}
    auto_frame();
    for (int i = 0; i < V9990_BLANK_FRAMES; ++i) {
        auto_frame();
        assert(v9990_border_rgb565(&v) == 0);
    }
    auto_frame();
    assert(v9990_border_rgb565(&v) == V9990_KEY_RGB565);
    control(0xc2);
    auto_frame();
    assert(v9990_border_rgb565(&v) == 0x1234);
    control(0x62);
    auto_frame();
    assert(v9990_border_rgb565(&v) == V9990_KEY_RGB565);

    control(0xc2);
    auto_frame();
    control(0x42);
    v9990_write_port(&v, V9990_PORT_VIDEO9000, 0x18);
    auto_frame();
    assert(v9990_border_rgb565(&v) == V9990_KEY_RGB565);
    v9990_write_port(&v, V9990_PORT_SYSTEM_CTRL, V9990_SYS_SRS);
    assert(v.video9000_written);
    v9990_reset(&v);
    assert(!v.video9000_written && !v.blank_hold);
}

int main(void) {
    room_change();
    replay();
    v9990_init(&v, ram);
    v.regs[6] = 0x81;
    v.regs[8] = 0xe0;
    for (unsigned i = 0; i < 64; i++)
        v.palette_rgb565[i] = i % 8 == 0 ? V9990_KEY_RGB565 : i % 5 ? i * 2937u : 0;
    for (unsigned i = 0; i < sizeof ram; i++)
        ram[i] = (i & 128) ? 0 : (uint8_t)(i * 73u + (i >> 12));
    for (unsigned i = 0; i < 640; i++) host[i] = i * 2153u;
    for (unsigned y = 0; y < 212; y++) {
        v.regs[13] = y & 12;
        v.regs[17] = y / 7;
        v.regs[7] = (y & 1) ? V9990_R7_EO : 0;
        v9990_render_line(&v, y, fg, 640);
        for (unsigned mode = 0; mode < 3; mode++) {
            memcpy(actual, host, sizeof host);
            assert(v9990_overlay_bp4(&v, y, actual, mode == 1, mode == 2));
            for (unsigned x = 0; x < 640; x++) {
                uint16_t c = fg[x];
                if (c == V9990_KEY_RGB565 || (mode == 1 && !c)) c = host[x];
                else if (mode == 2) c = ((c >> 1) & 0x7bef) + ((host[x] >> 1) & 0x7bef);
                assert(c == actual[x]);
            }
        }
    }
    memcpy(actual, host, sizeof host);
    const uint8_t changes[][2] = {{6,0x85},{7,1},{8,0xa0},{8,0x60},{15,1},{16,1},{19,1},{20,1}};
    for (unsigned i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        unsigned reg = changes[i][0], old = v.regs[reg];
        v.regs[reg] = changes[i][1];
        assert(!v9990_overlay_bp4(&v, 1, actual, false, false));
        v.regs[reg] = old;
    }
    assert(!memcmp(actual, host, sizeof host));
    puts("636 B1 overlay lines and fallback checks passed");
}
