#include "sms.h"
#include <string.h>

unsigned sms_height(const Sms *s) {
    if ((s->r[0] & 6) == 6) {
        if ((s->r[1] & 0x18) == 0x10)
            return 224;
        if ((s->r[1] & 0x18) == 8)
            return 240;
    }
    return 192;
}

bool sms_irq(const Sms *s) {
    return ((s->status & 128) && (s->r[1] & 32)) || (s->pending && (s->r[0] & 16));
}

void sms_line(Sms *s) {
    unsigned h = sms_height(s);
    if (s->line <= h) {
        if (!s->reload--) {
            s->reload = s->r[10];
            s->pending = true;
        }
    } else
        s->reload = s->r[10];
    if (++s->line == h + 1)
        s->status |= 128;
    if (s->line == LINES) {
        s->line = 0;
        s->scroll = s->r[9];
        s->frames++;
    }
}

// Lock 262 virtual lines to the 60 Hz output. Phase is millionths of a line.
void sms_tick(Sms *s, uint32_t us) {
    uint32_t elapsed = us - s->stamp;
    if (!elapsed)
        return;
    s->stamp = us;
    if (elapsed > 256) {
        elapsed = 256;
        s->slips++;
    }
    s->phase += elapsed * (60 * LINES);
    while (s->phase >= 1000000) {
        s->phase -= 1000000;
        sms_line(s);
    }
}

// Physical row zero is the common origin. Account for the fractional
// line at frame wrap only once, even if the IRQ timestamp precedes polling.
void sms_sync(Sms *s, uint32_t stamp) {
    if (s->anchor) {
        uint32_t dt = stamp - s->anchor;
        unsigned error = dt > 16667 ? dt - 16667 : 16667 - dt;
        if (error > s->drift)
            s->drift = error;
        if (s->line == LINES - 1)
            sms_line(s);
    }
    s->anchor = s->stamp = stamp;
    s->phase = s->line = 0;
    s->scroll = s->r[9];
}

static unsigned increment(Sms *s) {
    unsigned a = s->address;
    s->address = (a + 1) & 16383;
    return a;
}

static uint16_t rgb(uint8_t c) {
    unsigned r = c & 3, g = (c >> 2) & 3, b = (c >> 4) & 3;
    return ((r * 31 / 3) << 11) | (g * 21 << 5) | (b * 31 / 3);
}

void sms_write(Sms *s, uint8_t port, uint8_t b) {
    if (port == 0x3f) {
        // Output THA/THB when direction bits 1/3 are clear. Inputs float high.
        unsigned th = (b | (b << 4)) & 0xa0;
        if (s->th & ~th) {
            unsigned h = s->phase * (DOTS / 2) / 1000000;
            s->hc = h < 0x94 ? h : h + 0x55;
        }
        s->th = th;
    } else if (port == 0xbe) {
        s->second = false;
        unsigned a = increment(s);
        if (s->code == 3) {
            s->cram[a & 31] = b & 63;
            s->palette[a & 31] = rgb(b);
        } else
            s->vram[a] = b;
        s->buffer = b;
    } else if (port == 0xbf) {
        if (!s->second) {
            s->first = b;
            s->address = (s->address & 0x3f00) | b;
            s->second = true;
        } else {
            s->second = false;
            s->code = b >> 6;
            s->address = ((b & 63) << 8) | s->first;
            if (!s->code)
                s->buffer = s->vram[increment(s)];
            if (s->code == 2 && (b & 15) <= 10)
                s->r[b & 15] = s->first;
        }
    }
}

uint8_t sms_read(Sms *s, uint8_t port) {
    if (port == 0x7e) {
        unsigned h = sms_height(s);
        return s->line - (s->line > (h == 192 ? 218 : h == 224 ? 234 : 261) ? 6 : 0);
    }
    if (port == 0x7f)
        return s->hc;
    s->second = false;
    if (port == 0xbe) {
        uint8_t b = s->buffer;
        s->buffer = s->vram[increment(s)];
        return b;
    }
    uint8_t b = s->status | __atomic_exchange_n(&s->sprite_flags, 0, __ATOMIC_RELAXED);
    s->status = 0;
    s->pending = false;
    return b;
}

// Expand four planar pixels in parallel. Each byte holds one palette
// index in screen order, with bit 5 reserved for background priority.
static inline uint32_t expand(unsigned a, unsigned b, unsigned c, unsigned d) {
    static const uint32_t plane[16] = {
        0,          0x01000000, 0x00010000, 0x01010000,
        0x00000100, 0x01000100, 0x00010100, 0x01010100,
        0x00000001, 0x01000001, 0x00010001, 0x01010001,
        0x00000101, 0x01000101, 0x00010101, 0x01010101
    };
    return plane[a & 15] | (plane[b & 15] << 1) | (plane[c & 15] << 2) | (plane[d & 15] << 3);
}

static inline void tile_row(uint8_t *dst, const uint8_t *p, unsigned entry) {
    unsigned a = p[0], b = p[1], c = p[2], d = p[3];
    uint32_t attr = ((entry >> 7) & 48) * 0x01010101u;
    uint32_t left = expand(a >> 4, b >> 4, c >> 4, d >> 4) | attr;
    uint32_t right = expand(a, b, c, d) | attr;
    if (entry & 512) {
        uint32_t tmp = __builtin_bswap32(left);
        left = __builtin_bswap32(right);
        right = tmp;
    }
    memcpy(dst, &left, 4);
    memcpy(dst + 4, &right, 4);
}

static inline void pair(uint16_t *dst, uint16_t color) {
    uint32_t duplicated = color * 0x10001u;
    memcpy(dst, &duplicated, sizeof duplicated);
}

// A full RGB565 output row including borders. Out-of-range y is a border.
void sms_render(Sms *s, unsigned y, uint16_t *out) {
    unsigned h = sms_height(s), r0 = s->r[0], r1 = s->r[1];
    uint16_t border = s->palette[16 + (s->r[7] & 15)];
    if (y >= h || !(r1 & 64) || !(r0 & 4)) {
        for (unsigned i = 0; i < 640; i += 2)
            pair(out + i, border);
        return;
    }
    for (unsigned i = 0; i < 64; i += 2) {
        pair(out + i, border);
        pair(out + 576 + i, border);
    }

    uint8_t sprites[256] = {0};
    unsigned base = (s->r[5] & 126) << 7, flags = 0, count = 0;
    unsigned zoom = r1 & 1, size = (r1 & 2) ? 16 : 8;
    for (unsigned i = 0; i < 64; i++) {
        unsigned sy = s->vram[base + i];
        if (sy == 208 && h == 192)
            break;
        unsigned row = ((y - sy - 1) & 255) >> zoom;
        if (row >= size)
            continue;
        if (++count > 8) {
            flags |= 64;
            break;
        }
        const uint8_t *attr = s->vram + base + 128 + i * 2;
        int left = attr[0] - ((r0 & 8) ? 8 : 0);
        unsigned tile = attr[1] | ((s->r[6] & 4) << 6);
        if (size == 16)
            tile &= ~1u;
        const uint8_t *p = s->vram + tile * 32 + row * 4;
        uint8_t pixels[8];
        tile_row(pixels, p, 0);
        for (unsigned j = 0; j < (8u << zoom); j++) {
            unsigned x = left + j, c = pixels[j >> zoom];
            if (x >= 256 || !c)
                continue;
            if (sprites[x])
                flags |= 32;
            else
                sprites[x] = 16 + c;
        }
    }
    if (flags)
        __atomic_fetch_or(&s->sprite_flags, flags, __ATOMIC_RELAXED);

    unsigned nt = h == 192 ? (s->r[2] & 14) << 10 : ((s->r[2] & 12) << 10) + 0x700;
    unsigned scroll = (r0 & 64) && y < 16 ? 0 : s->r[8];
    unsigned py = (y + s->scroll) % (h == 192 ? 224 : 256);
    // Pad both ends for a tile straddling the fine scroll boundary.
    // The vertical lock at x=192 can split a tile, so decode that tile
    // twice and keep the original row to the left of the split.
    uint8_t scratch[8 + 256 + 8];
    uint8_t *bg = scratch + 8;
    unsigned fine = scroll & 7;
    for (int x = fine ? (int)fine - 8 : 0; x < 256; x += 8) {
        unsigned col = ((x - scroll) & 255) >> 3;
        unsigned sy = (r0 & 128) && x >= 192 ? y : py;
        unsigned a = nt + (sy >> 3) * 64 + col * 2;
        unsigned entry = s->vram[a] | (s->vram[a + 1] << 8);
        unsigned row = (sy & 7) ^ ((entry & 1024) ? 7 : 0);
        tile_row(bg + x, s->vram + (entry & 511) * 32 + row * 4, entry);
        if ((r0 & 128) && x < 192 && x + 8 > 192) {
            uint8_t split[8];
            a = nt + (y >> 3) * 64 + col * 2;
            entry = s->vram[a] | (s->vram[a + 1] << 8);
            row = (y & 7) ^ ((entry & 1024) ? 7 : 0);
            tile_row(split, s->vram + (entry & 511) * 32 + row * 4, entry);
            memcpy(bg + 192, split + (192 - x), fine);
        }
    }
    for (unsigned x = 0; x < fine; x++)
        if (!sprites[x])
            bg[x] = 16 + (s->r[7] & 15);
    for (unsigned x = 0; x < 256; x++) {
        unsigned c = bg[x], sp = sprites[x];
        unsigned index = sp && (!(c & 32) || !(c & 15)) ? sp : c & 31;
        pair(out + 64 + x * 2, s->palette[index]);
    }
    if (r0 & 32)
        for (unsigned i = 64; i < 80; i += 2)
            pair(out + i, border);
}
