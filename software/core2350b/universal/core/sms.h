#pragma once
#include <stdint.h>
#include <stdbool.h>

enum { DOTS = 342, TSTATES = 228, LINES = 262 };
typedef struct {
    uint8_t vram[16384], cram[32], r[11];
    uint16_t palette[32], address, line;
    uint8_t code, first, buffer, status, reload, th, hc, scroll;
    bool second, pending;
    uint32_t stamp, phase, frames, slips, anchor, drift;
    // Core0 publishes sprite flags. Core1 consumes and acknowledges them.
    uint32_t sprite_flags;
} Sms;
unsigned sms_height(const Sms *s);
void sms_sync(Sms *s, uint32_t stamp);
void sms_tick(Sms *s, uint32_t us);
void sms_line(Sms *s);
void sms_write(Sms *s, uint8_t port, uint8_t b);
uint8_t sms_read(Sms *s, uint8_t port);
bool sms_irq(const Sms *s);
void sms_render(Sms *s, unsigned y, uint16_t *out);
