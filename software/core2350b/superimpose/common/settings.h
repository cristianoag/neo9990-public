/* MSX NEO9990 PROJECT
 * (c) 2026 Cristiano Goncalves (The Retro Hacker)
 *
 * settings.h - Superimpose settings kept in the last flash sector.
 * Console choices survive a power cycle. Written only by the console command
 * "save", never automatically.
 *
 * This work is licensed under a Creative Commons
 * Attribution-NonCommercial-ShareAlike 4.0 International License.
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 */

#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t scan;       /* scanline brightness: 0 (off), 75, 50 or 25 */
    uint8_t view;       /* view_t of the composer */
} neo_settings_t;

/* Read the saved settings; false when nothing valid is stored. */
bool settings_load(neo_settings_t *s);

/* Results of settings_save() and settings_erase(). */
enum { SETTINGS_OK = 0, SETTINGS_NO_PAUSE = -1, SETTINGS_VERIFY = -2, SETTINGS_PSRAM = -3 };

/* Store the settings (`s` NULL erases them). core1 is stopped while the
 * flash is written, and the MSX bus is held for that time, so call it while the MSX is
 * idle. `check` (optional) returns a checksum of the PSRAM; it is called
 * before and after the write, and a difference is reported as SETTINGS_PSRAM. */
int settings_write(const neo_settings_t *s, uint32_t (*check)(void));

#endif
