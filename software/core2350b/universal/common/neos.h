#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    NEOS_PORT = 0x6c,
    NEOS_VERSION = 2,
    NEOS_CAPS = 3,
    PREPARE = 0x20,
    READY = 0xa5,
    FAILED = 0xe0
};
typedef enum { SUPER, HRA, PREPARING, SEGA } Engine;
typedef struct {
    uint32_t last;
    uint8_t step, answer;
    Engine owner;
} Neos;

static inline void neos_reset(Neos *n) { *n = (Neos){0}; }

static inline void neos_expire(Neos *n, uint32_t now) {
    if (n->step && now - n->last >= (n->owner == PREPARING ? 500000u : 100000u))
        neos_reset(n);
}

static inline uint8_t neos_read(Neos *n, uint32_t now) {
    neos_expire(n, now);
    n->last = now;
    return n->step >= 6 ? n->answer : 0xff;
}

// Only core1 advances the parser. READY is published separately after arming.
static inline void neos_write(Neos *n, uint8_t b, uint32_t now, bool busy) {
    static const uint8_t id[] = {'N', 'E', 'O', 'S', NEOS_VERSION, NEOS_CAPS};
    if (n->owner == HRA || n->owner == SEGA)
        return;
    neos_expire(n, now);
    n->last = now;
    if (n->step < 5 && b == id[n->step]) {
        n->step++;
    } else if (n->step >= 5 && n->step < 11 && b == 0x10 + n->step - 5) {
        n->answer = id[n->step++ - 5];
    } else if (n->step == 11 && b == PREPARE) {
        n->owner = PREPARING;
        n->answer = busy ? FAILED : 0;
        n->step++;
    } else if (n->owner == PREPARING && n->answer == READY && b == READY && !busy) {
        *n = (Neos){.owner = SEGA};
    } else {
        *n = (Neos){.last = now, .step = b == 'N'};
    }
}

static inline bool owns(Engine mode, uint8_t p, bool read) {
    if (mode == SEGA)
        return (p & 254) == 0xbe || (read && (p & 254) == 0x7e);
    if (mode == HRA)
        return (p >= 0x88 && p <= 0x8d) || p == 0x8f;
    return (p >> 4) == 6;
}
