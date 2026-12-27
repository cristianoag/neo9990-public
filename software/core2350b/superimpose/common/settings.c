/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * settings.c - Superimpose firmware settings in the last sector of the flash.
 * The firmware runs from SRAM (copy_to_ram), so nothing executes from the
 * flash while it is erased and written. The QMI window of the PSRAM is
 * saved and restored by the SDK's flash functions. core1 is parked in a
 * loop in SRAM first, because it uses the PSRAM, and the PSRAM cannot be
 * accessed while the flash is busy.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */
#include <stddef.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/xip_cache.h"
#include "bus.h"
#include "settings.h"

#define SETTINGS_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define SETTINGS_MAGIC  0x53454F4Eu         /* "NEOS" */
#define SETTINGS_VERSION 1u

typedef struct {
    uint32_t magic;
    uint8_t  version, scan, view, reserved;
    uint32_t crc;                           /* CRC-32 of the eight bytes above */
} blob_t;

static uint32_t crc32_bytes(const uint8_t *p, unsigned n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
    }
    return ~c;
}

bool settings_load(neo_settings_t *s) {
    blob_t b;
    memcpy(&b, (const void *)(XIP_BASE + SETTINGS_OFFSET), sizeof b);
    if (b.magic != SETTINGS_MAGIC || b.version != SETTINGS_VERSION) return false;
    if (b.crc != crc32_bytes((const uint8_t *)&b, offsetof(blob_t, crc))) return false;
    s->scan = b.scan;
    s->view = b.view;
    return true;
}

int settings_write(const neo_settings_t *s, uint32_t (*check)(void)) {
    uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xFF, sizeof page);
    if (s) {
        blob_t b = { SETTINGS_MAGIC, SETTINGS_VERSION, s->scan, s->view, 0, 0 };
        b.crc = crc32_bytes((const uint8_t *)&b, offsetof(blob_t, crc));
        memcpy(page, &b, sizeof b);
    }
    if (!bus_pause_core1(true)) {
        bus_pause_core1(false);
        return SETTINGS_NO_PAUSE;
    }
    uint32_t before = check ? check() : 0;
    uint32_t irq = save_and_disable_interrupts();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    if (s) flash_range_program(SETTINGS_OFFSET, page, FLASH_PAGE_SIZE);
    restore_interrupts(irq);
    uint32_t after = check ? check() : 0;
    bus_pause_core1(false);

    if (check && before != after) return SETTINGS_PSRAM;
    if (s) {
        neo_settings_t r;
        if (!settings_load(&r) || r.scan != s->scan || r.view != s->view) return SETTINGS_VERIFY;
    }
    return SETTINGS_OK;
}
