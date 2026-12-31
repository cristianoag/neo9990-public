#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "engines.h"
#include "hra_probe.h"
#include "v9990.h"
#include "t9918.h"

static Sms s;
static Neos n;
static v9968_t h;
static geo3d_t geo;
static v9990_t v;
static uint8_t ram[V9990_VRAM_SIZE];
static uint16_t row[640];

static void identify(void) {
    const unsigned char trace[] = {0x4e, 0x45, 0x4f, 0x53, 0x02, 0x03};
    for (int i = 0; i < 5; i++)
        neos_write(&n, trace[i], 1, false);
    for (int i = 0; i < 6; i++) {
        neos_write(&n, 0x10 + i, 4, false);
        assert(neos_read(&n, 4) == trace[i] && neos_read(&n, 4) == trace[i]);
    }
}

static void protocol(void) {
    for (Engine e = SUPER; e <= SEGA; ++e) {
        n = (Neos){.owner = e, .step = 12, .answer = READY};
        neos_reset(&n);
        assert(n.owner == SUPER && !n.step && neos_read(&n, 0) == 255);
    }
    for (unsigned p = 0; p < 256; p++) {
        assert(owns(SUPER, p, true) == (p >= 96 && p < 112));
        assert(owns(PREPARING, p, false) == owns(SUPER, p, true));
        assert(owns(HRA, p, true) == ((p >= 136 && p <= 141) || p == 143));
        assert(owns(SEGA, p, true) == (p == 126 || p == 127 || p == 190 || p == 191));
        assert(owns(SEGA, p, false) == (p == 190 || p == 191));
    }
    v9990_init(&v, ram);
    v9990_write_port(&v, 15, 0x5a);
    assert(v.video9000_written && v.video9000 == 0x5a);
    memset(ram, 0x96, sizeof ram);
    neos_write(&n, 78, 0, false);
    neos_write(&n, 0x10, 1, false);
    assert(neos_read(&n, 1) == 255);
    identify();
    assert(neos_read(&n, 100004) == 255);
    identify();
    neos_write(&n, 32, 5, true);
    assert(neos_read(&n, 6) == 0xe0);
    neos_write(&n, 0, 7, false);
    identify();
    neos_write(&n, 32, 5, false);
    neos_write(&n, 165, 6, false);
    assert(!n.step);
    identify();
    neos_write(&n, 32, 5, false);
    assert(!neos_read(&n, 499999));
    assert(neos_read(&n, 999999) == 255);
    for (unsigned i = 0; i < sizeof ram; i++)
        assert(ram[i] == 0x96);
    identify();
    neos_write(&n, 0x20, 5, false);
    n.answer = READY;
    neos_write(&n, 0, 6, false);
    assert(n.owner == SUPER && !n.step);
    identify();
    neos_write(&n, 0x20, 5, false);
    assert(!neos_read(&n, 6));
    n.answer = READY;
    assert(neos_read(&n, 7) == 165);
    neos_write(&n, 165, 8, false);
    assert(n.owner == SEGA);
    sms_write(&s, 191, 4);
    sms_write(&s, 191, 128);
    assert(s.r[0] == 4);
    neos_write(&n, 0, 9, false);
    assert(n.owner == SEGA);
}

static void control(unsigned a) {
    sms_write(&s, 191, a);
    sms_write(&s, 191, a >> 8);
}

static void pixels(void) {
    control(0x7fff);
    for (int i = 0; i < 256; i++)
        sms_write(&s, 190, i);
    control(0x3fff);
    for (int i = 0; i < 256; i++)
        assert(sms_read(&s, 190) == i);
    control(0xc01f);
    sms_write(&s, 190, 63);
    sms_write(&s, 190, 3);
    assert(s.palette[31] == 65535 && s.palette[0] == 0xf800);
    sms_write(&s, 191, 99);
    sms_read(&s, 191);
    assert(!s.second);
    memset(s.vram, 0, sizeof s.vram);
    s.r[2] = 14;
    s.r[5] = 126;
    s.r[7] = 15;
    sms_render(&s, 0, row);
    for (int i = 0; i < 640; i++)
        assert(row[i] == 65535);
    s.r[1] = 64;
    s.vram[0] = 128;
    s.palette[1] = 7;
    s.palette[17] = 19;
    s.vram[0x3f00] = 208;
    sms_render(&s, 0, row);
    assert(row[64] == 7 && row[65] == 7 && row[66] == 0xf800);
    s.vram[0x3801] = 10;
    sms_render(&s, 0, row);
    assert(row[78] == 19);
    s.vram[0x3801] = 16;
    for (int i = 0; i < 9; i++)
        s.vram[0x3f00 + i] = 255;
    sms_render(&s, 0, row);
    assert(row[64] == 7 && sms_read(&s, 191) == 96 && !sms_read(&s, 191));
    s.vram[0x3801] = 0;
    s.r[1] |= 3;
    sms_render(&s, 0, row);
    assert(row[64] == 19 && row[66] == 19);
    s.r[0] |= 32;
    sms_render(&s, 0, row);
    assert(row[64] == 65535);
}

// Compare every doubled dot against a scalar tile lookup. In particular,
// fine scrolling can put the vertical lock in the middle of a flipped tile.
static void tile_rows(void) {
    memset(&s, 0, sizeof s);
    s.r[1] = 64;
    s.r[2] = 14;
    s.r[5] = 126;
    s.r[7] = 13;
    s.scroll = 53;
    for (unsigned i = 0; i < 32; ++i)
        s.palette[i] = i * 1777;
    for (unsigned i = 0; i < 0x2000; ++i)
        s.vram[i] = (i * 73) ^ (i >> 4);
    for (unsigned i = 0; i < 32 * 28; ++i) {
        s.vram[0x3800 + 2 * i] = i * 29;
        s.vram[0x3801 + 2 * i] = ((i ^ (i >> 5)) & 15) << 1;
    }
    s.vram[0x3f00] = 208;
    for (unsigned shift = 0; shift < 256; ++shift) {
        s.r[8] = shift;
        for (unsigned y = 0; y < 192; y += 7) {
            s.r[0] = 4 | 128 | 64 | ((y & 1) << 5);
            sms_render(&s, y, row);
            unsigned scroll = y < 16 ? 0 : shift;
            for (unsigned x = 0; x < 256; ++x) {
                unsigned u = (x - scroll) & 255;
                unsigned v = x < 192 ? (y + s.scroll) % 224 : y;
                unsigned a = 0x3800 + (v / 8 * 32 + u / 8) * 2;
                unsigned flags = s.vram[a + 1];
                unsigned line = (v & 7) ^ ((flags & 4) ? 7 : 0);
                unsigned bit = (u & 7) ^ ((flags & 2) ? 0 : 7);
                unsigned index = (flags & 8) ? 16 : 0;
                for (unsigned b = 0; b < 4; ++b) {
                    uint8_t plane = s.vram[s.vram[a] * 32 + line * 4 + b];
                    index |= ((plane >> bit) & 1) << b;
                }
                if (x < (scroll & 7) || ((s.r[0] & 32) && x < 8))
                    index = 29;
                assert(row[64 + x * 2] == s.palette[index]);
                assert(row[65 + x * 2] == s.palette[index]);
            }
            for (unsigned x = 0; x < 64; ++x)
                assert(row[x] == s.palette[29] && row[x + 576] == s.palette[29]);
        }
    }
    puts("7168 SMS tile rows passed");
}

static void timing(void) {
    memset(&s, 0, sizeof s);
    assert(DOTS * 2 == TSTATES * 3);
    s.r[10] = 2;
    sms_line(&s);
    assert(s.pending && !sms_irq(&s) && s.reload == 2);
    control(0x8014);
    assert(sms_irq(&s));
    sms_read(&s, 191);
    assert(!sms_irq(&s));
    for (int i = 1; i < 262; i++) {
        assert(sms_read(&s, 126) == (i > 218 ? i - 6 : i));
        sms_line(&s);
    }
    assert(s.frames == 1 && s.line == 0 && (sms_read(&s, 191) & 128));
    for (int i = 1; i <= 1000000; i += 25)
        sms_tick(&s, i + 24);
    assert(s.frames == 61 && s.line == 0 && !s.slips);
    sms_sync(&s, 1000000);
    for (unsigned t = 1000001; t <= 1016666; t++)
        sms_tick(&s, t);
    sms_sync(&s, 1016667);
    assert(s.frames == 62 && !s.drift);
    sms_tick(&s, 1017667);
    assert(s.slips == 1);
    s.phase = 950000;
    sms_write(&s, 63, 255);
    sms_write(&s, 63, 0);
    s.phase = 0;
    assert(sms_read(&s, 127) == 247);
    s.r[0] = 6;
    s.r[1] = 16;
    assert(sms_height(&s) == 224);
    s.line = 235;
    assert(sms_read(&s, 126) == 229);
}

static void hra_reg(unsigned reg, uint8_t value) {
    v9968_write_port(&h, V9968_PORT_CTRL, value);
    v9968_write_port(&h, V9968_PORT_CTRL, 0x80 | reg);
}

// External ID/port-4 checks used by Battle Blitz v1.1 AUTO. A failed
// probe sends the game to the internal VDP before it uploads its palette.
static void external_palette(void) {
    // KARTCADE R5 checks Geo3D before its first display register write.
    v9968_init(&h, ram, &geo);
    for (unsigned i = 0; i < 3; ++i) {
        unsigned status = (i + 1) % 3;
        assert(!hra_programming(&h, V9968_PORT_CTRL, status));
        v9968_write_port(&h, V9968_PORT_CTRL, status);
        assert(!hra_programming(&h, V9968_PORT_CTRL, 0x8f));
        v9968_write_port(&h, V9968_PORT_CTRL, 0x8f);
        uint8_t value = v9968_read_port(&h, V9968_PORT_CTRL);
        if (status == 1) assert((value & 0x3e) == 4);
        if (status == 2) assert(!(value & 1));
    }
    assert(!(v9968_read_port(&h, V9968_PORT_GEO_INDEX) & 9));
    assert(!hra_programming(&h, V9968_PORT_GEO_INDEX, 0x40));
    v9968_write_port(&h, V9968_PORT_GEO_INDEX, 0x40);
    unsigned first = v9968_read_port(&h, V9968_PORT_GEO_DATA);
    for (unsigned i = 1; i <= 16; ++i) {
        unsigned v = v9968_read_port(&h, V9968_PORT_GEO_DATA);
        if (i == 5) assert(!(v & 0xf0));
        if (i == 7) assert(!(v & 0xf8));
        if (i == 9) assert(v == 0x20);
        if (i == 16) assert(v == first);
    }
    v9968_write_port(&h, V9968_PORT_GEO_INDEX, 0x6f);
    assert((v9968_read_port(&h, V9968_PORT_GEO_DATA) & 0xf0) == 0xa0);
    assert(!hra_programming(&h, V9968_PORT_CTRL, 0x81));
    v9968_write_port(&h, V9968_PORT_CTRL, 0);
    assert(hra_programming(&h, V9968_PORT_CTRL, 0x81));
    assert(!hra_programming(&h, V9968_PORT_CTRL, 0x40));
    assert(hra_programming(&h, V9968_PORT_INT, 0));
    assert(hra_programming(&h, V9968_PORT_INT, 7));
    assert(hra_programming(&h, V9968_PORT_VRAM, 0));
    assert(hra_programming(&h, V9968_PORT_PALETTE, 0));
    assert(hra_programming(&h, V9968_PORT_GEO_DATA, 0));
    assert(hra_programming(&h, V9968_PORT_INDIRECT, 0));
    v9968_write_port(&h, V9968_PORT_CTRL, 0x81);
    v9968_write_port(&h, V9968_PORT_INT, 0);
    hra_reg(21, 0);
    v9968_write_port(&h, V9968_PORT_INT, 0x80);
    hra_reg(15, 1);
    assert((v9968_read_port(&h, V9968_PORT_CTRL) & 0x3e) == 6);

    // Battle Blitz uses an interrupt-mask unlock and extended palette.
    v9968_init(&h, ram, &geo);
    hra_reg(15, 1);
    unsigned id = v9968_read_port(&h, V9968_PORT_CTRL) & 0x3e;
    hra_reg(15, 0);
    assert(id == 4 || id == 6);
    assert(!(v9968_read_port(&h, V9968_PORT_INT) & 0x78));
    v9968_write_port(&h, V9968_PORT_INT, 7);
    hra_reg(21, 0);
    hra_reg(20, 0x19);
    hra_reg(0, 14);
    hra_reg(2, 31);
    hra_reg(9, 0x80);
    v9968_write_port(&h, V9968_PORT_INT, 0x87);
    hra_reg(1, 0x42);
    assert(h.lock_ext && v9968_epal(&h));
    assert(v9968_mode(&h) == V9968_MODE_G7);
    assert(v9968_display_height(&h) == 212);
    hra_reg(16, 0xe2);
    v9968_write_port(&h, V9968_PORT_PALETTE, 31);
    v9968_write_port(&h, V9968_PORT_PALETTE, 0);
    v9968_write_port(&h, V9968_PORT_PALETTE, 0);
    hra_reg(7, 0xe2);
    assert(v9968_backdrop_rgb565(&h) == 0xf800);
}

static void external(void) {
    v9968_init(&h, ram, &geo);
    for (int old = 0; old < 2; old++) {
        v9968_set_spec_old(&h, old);
        v9968_reset(&h);
        assert(h.spec_old == old);
        v9968_write_port(&h, 5, 0x49);
        unsigned id = v9968_peek_port(&h, 7);
        assert(id == GEO3D_ID);
        v9968_read_port_seen(&h, 7, id);
        assert(geo.rptr == 0x4a);
        v9968_write_port(&h, 1, 0);
        v9968_write_port(&h, 1, 64);
        v9968_write_port(&h, 0, 0xa7);
        assert(ram[0] == 0xa7);
    }
    v9990_reset(&v);
    v9990_write_port(&v, 0, 0x35);
    assert(ram[0] == 0x35);
}

// Feed a TMS text row through the real shadow ports, then composite
// alternating opaque and keyed B1 pixels on top of that rendered row.
static void composition(void) {
    static t9918_t t;
    static _Alignas(4) uint16_t under[640], over[640], result[640];
    t9918_init(&t);
    const uint8_t control[] = {0x50,0x81, 0x01,0x84, 0xf4,0x87, 0,0x48};
    for (unsigned i=0; i<sizeof control; ++i) t9918_snoop_write(&t,1,control[i]);
    t9918_snoop_write(&t,0,0xaa);
    t9918_render_line(&t,0,under,640,64);
    v9990_init(&v,ram);
    v.regs[6]=0x81;
    v.regs[8]=0xe0;
    v.palette_rgb565[0]=V9990_KEY_RGB565;
    v.palette_rgb565[1]=0x1234;
    memset(ram,0x11,sizeof ram);
    for(unsigned i=0;i<sizeof ram;i+=3) ram[i]=0;
    v9990_render_line(&v,0,over,640);
    memcpy(result,under,sizeof under);
    assert(v9990_overlay_bp4(&v,0,result,false,false));
    unsigned ink=0, paper=0, fg=0;
    for(int x=64;x<576;x++) {
        if (over[x]==V9990_KEY_RGB565) {
            assert(result[x]==under[x]);
            if (under[x]==under[0]) paper++;
            else ink++;
        } else {
            assert(result[x]==0x1234);
            fg++;
        }
    }
    assert(ink && paper && fg);
}

int main(void) {
    protocol();
    pixels();
    tile_rows();
    timing();
    external_palette();
    external();
    composition();
    puts("NEOS, SMS, V9968/Geo3D and shared bank passed");
}
