#pragma once
#include "v9968.h"

// While Superimpose owns the bank, keep status, address and Geo3D
// selectors live. Only actual programming transfers ownership. Inspect
// the control latch BEFORE passing the second byte to the core.
static inline bool hra_programming(const v9968_t *v, unsigned port, uint8_t b) {
    switch (port) {
    case V9968_PORT_CTRL:
        return v->second && (b & 0x80) && (b & 63) != 15;
    case V9968_PORT_GEO_INDEX:
        return false;
    case V9968_PORT_INT:
        return !(b & 0x80); // extension unlock, any interrupt mask
    default:
        return true; // VRAM, palette, indirect register or Geo3D data
    }
}
