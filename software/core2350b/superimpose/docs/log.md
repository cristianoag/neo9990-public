# Superimpose firmware version log

Firmware for the Waveshare Core2350B (RP2350B): the V9990 over a shadow of the host's own VDP (TMS9918 on an MSX1, V9938/V9958 on an MSX2). Current version: 1.15. Build `build/neo9990-superimpose-v1.15.uf2` with `make OUT_DIR=build` from `superimpose/` for a local image. Plain `make` copies the same file to the repository firmware directory.

This log tracks only this firmware. It is self-contained: its own `common/`, `core/` and `src/` live in this folder, started as copies of the V9990 firmware's files.

## 1.15 - 2026-12-30

### Fixed
- Yume Penguin Monogatari on MSX2 could show a black patch in the clouds and a displaced status bar. When the game masks line interrupts at the split, raster replay now checks the next /INT edge against the expected vertical blank. It uses the VDP video standard to recover the frame period before resuming measurements.
- SCREEN 5 scrolling now keeps the two bitmap pages and sprite tables in separate cache slots. Prefetching sprite data during blanking reduced active VRAM fetches from 416 to 200 per frame in the two-page regression test.

### Tests
- The [Yume Penguin Monogatari checks](../tests/README.md#yume-penguin-monogatari-on-msx2) cover interrupt recovery on a second game start, pixel comparisons for both starting pages and USB video detection of the black patch.
- On the v1.12-yume2 test build at 75% scanline brightness, the cartridge completed 10,452 output frames with zero skipped or late lines across two gameplay starts.

## 1.14 - 2026-12-30

- In `view auto`, VRAM uploads and command activity renew the blanking interval during opaque GFX9000 redraws. The MSX picture returns after 60 idle frames if DISP stays off.
- The overlay test covers long uploads, a command completed between frames and uploads before the first picture.

## 1.13 - 2026-12-30

### Fixed
- In `view auto`, Prince of Persia V9990 (Bokor) could expose the host VDP between rooms. The game switches R#8 between C2h and 42h, clearing DISP while YSE remains off. The composer now shows black for up to 60 output frames after an opaque picture when P#F has never been written since bus reset.
- Boot, standby, manual views and explicit Video9000 selections keep their previous behaviour. A longer display blank lets the MSX picture return.
- `tests/overlay.c` replays the display toggle and checks the timeout, YSE, explicit P#F and reset behaviour.

## 1.12 - 2026-12-27

MMP.COM on MSX2 flickered in 80-column TEXT2 mode with alternate character colours active. The previous build skipped 51,042 of 86,880 output lines in a three-second sample at 75% scanline brightness.

### Added
- [Gradius / Nemesis Wavegame regression tests](../tests/README.md#gradius--nemesis-wavegame-on-msx2) cover opening and gameplay interrupt timing, both scrolling pages, rendered pixels and VRAM fetch counts.
- [TEXT2 regression tests](../tests/README.md#mmpcom-on-msx2) compare 4,520 lines with the scalar renderer, including both blink phases and switches between 40 and 80 columns.
- `tests/text2.c` checks that the captured MMP layout needs no extra VRAM block fetches during active display.

### Changed
- MSX2 raster replay can use repeated S#1 and S#0 status reads when the cartridge lacks a reliable host /INT signal. The hardware signal retains priority.
- SCREEN 4 now reserves separate cache slots for tile patterns, colours, names and sprite data. During blanking it preloads the tables selected for the first visible line.
- `Makefile` and `CMakeLists.txt` default to v1.12.
- `core/v9958_render.c` prefetches TEXT2 names, glyphs and active blink attributes during vertical blanking.

### Fixed
- Gradius / Nemesis Wavegame on MSX2 showed a moving black band across the opening menu and playfield. Raster replay now separates the vertical interrupt from the game's scanline polling and restores the footer at the correct split.
- Terrain in Gradius triggered 12,450 skipped lines and 5,741 late lines in a 12-second sample. With the SCREEN 4 cache changes, the v1.12-raster3 test build ran through the opening and gameplay for three minutes with zero skipped or late lines across 10,862 output frames.
- The direct RGB565 renderer now caches normal and alternate glyph colours together and reads one attribute byte per eight characters. This preserves intentional blinking without switching to the slower per-pixel renderer.
- On the v1.11-text2 test build, all 346,080 output lines finished on time during a 12-second idle MMP capture at 75% scanline brightness. Neither the title nor the channel panel showed stale rows in 326 eligible USB video frames.

## 1.11 - 2026-12-27

This release addresses flicker in Ghosts 'n Goblins, The Goonies with a B1 overlay and Paint 9000. The four DMA buffers, render lead and interrupt timing are unchanged.

### Added
- The USB console `timing` command reports skipped lines separately from lines that finish after scan-out starts.
- [Regression checks](../tests/README.md) cover P2 tiles and sprites, B1 composition, board timing and stale rows in USB video.
- The B1 overlay example includes [USB commands](../tests/overlay.txt), a [replay script](../tests/overlay.py) and an [MSX BASIC program](../tests/overlay.bas).

### Changed
- `src/main.c` renders opaque doubled lines into the first DMA slot and combines copying and dimming the second row for opaque P2 and supported B1 overlays.
- `Makefile` and `CMakeLists.txt` default to v1.11. The image is `firmware/neo9990-superimpose-v1.11.uf2`, with v1.10 in `firmware/old/`.

### Fixed
- Ghosts 'n Goblins flickered near the player. Automatic YS now skips hidden MSX rendering when YSE is clear and the V9990 picture is opaque. Blending, transparent overlays and display-off output retain host prefetch.
- The Goonies tore under transparent B1 overlays. The BP4 renderer skips transparent groups and draws visible dots over the host row when both output rows share the same background.
- Paint 9000 missed output deadlines in P2. The renderer reads each tile row in pairs of bytes per bank, expands aligned tiles in one pass and writes native-width rows directly to the output.

## 1.10 - 2026-12-26

The Goonies on MSX1 showed no visible flicker in YS view with the B1 overlay. The V9990 raster timing and four DMA buffers are unchanged.

### Changed
- `src/main.c` reuses a merged line for doubled output when both source lines match, caches two shadow lines and prepares the next one while idle.
- `merge_line` uses ARM USUB16 and SEL to select two pixels independently and blends packed RGB565 pairs. `copy_line` copies four words per iteration.
- `core/t9918.c` expands four GRAPHIC1 or GRAPHIC2 pattern pixels at once. All 100,000 randomized host comparisons matched the previous renderer.
- `Makefile` and `CMakeLists.txt` default to v1.10. The image is `firmware/neo9990-superimpose-v1.10.uf2`, with v1.09 in `firmware/old/`.

### Fixed
- With scanlines off, YS late lines dropped from 6,676 to 91 and black from 42,866 to 89 in about 8.2 seconds per view compared with the earlier 1.10 build.
- On the same overlay, blend had 90 late lines, MSX alone 96 and V9990 alone 84. Average output times were 20 us for YS and black, 23 us for blend, 9 us for MSX and 14 us for V9990.

## 1.09 - 2026-12-26

- Ricbit?s Teenage Mutant Hero Turtles v26112026 sets R#10 to 227 and R#11 to 0 in 212-line P1 mode. Its palette routine polls P#6 bit 1. The previous scan loop stopped line comparisons at 211, leaving this wait unable to complete.
- The render-ahead DVI driver now continues the V9990 line comparison through vertical blanking, including across DVI frame wrap. The renderer still receives only picture lines.
- Host checks in `tests/line_irq.c` cover lines 212, 227 and 260, acknowledgement and scroll state.
- On the Core2350B running v1.09-test, the game passed the pizza logo. Serial diagnostics showed R#10 = E3h, R#11 = 00h, P#6 bit 1 set and continued VRAM and palette writes. Gameplay remains unverified.

## 1.08 - 2026-12-22

The V9990 palette pointer now advances after every palette write, whatever R#13 PLTAIH says, and YS dots show their own colour when R#8 YSE is 0.

### Fixed
- `core/v9990.c`: PLTAIH (R#13 bit 4) stopped the palette pointer (R#14) after writes as well as reads. On the chip it only applies to reads of P#1, and writes always advance the pointer (Yamaha V9990 application manual; openMSX). A program that sets PLTAIH and then loads its palette through P#1 left the whole palette black. Found with `loeeng.rom` (a Nestor BASIC game that sets R#13 = 3Fh and writes 80 palette entries starting at R#14 = 40h), which showed no picture.
- In the `auto` view with R#8 YSE = 0 the dots with the YS bit were drawn black, because the palette cache held only the key value for them. `loeeng.rom` writes its palette with `R*36`, which sets YS on every colour with a red value of 4 or more, so the menu came out dark and with the wrong colours. `v9990_set_ys_ignore()` (`core/v9990.c`), called by `update_cur_view` in `src/main.c`, rebuilds the palette cache with the real colours while YSE is 0; 16bpp dots (`decode_bd16` in `core/v9990_render.c`) keep their colour too, and `v9990_line_has_key` reports no key dots. The fixed views `ys` and `black` are unchanged.
- Not yet tested on the board with that ROM.

## 1.07 - 2026-12-20

### Fixed
- The score and status text at the top of the screen could tremble in MSX1 games, especially with scanlines enabled. The renderer missed output deadlines while fetching and expanding tiles.
- The V9958 renderer now fetches the 16 KiB bank containing the name table during vertical blanking in GRAPHIC1, GRAPHIC2 and MULTICOLOR. It expands four pixels at a time for complete tiles. The composer uses the fourth DMA buffer to work three lines ahead in MSX view or when the V9990 display is off.

### Verified
- In The Goonies on the 1.07 test build, the longest observed render fell from 182 to 56 microseconds. The fixed HI, VIT and SCENE labels stayed stable across 150 gameplay frames captured with 50% scanlines. The cartridge selected the MSX2 renderer during gameplay. The TMS9918 path remains unverified in this game.
- On the PC, 20,000 pattern lines matched the previous renderer. `tests/patterns.c` checks that the captured SCREEN 2 layout needs no additional block fetches during active display and covers all 256 tile patterns at all eight fine-scroll offsets.

## 1.06 - 2026-12-16

The BOOTSEL button swaps the MSX and V9990 pictures while the firmware runs. Builds clean; not yet tested on the board.

### Added
- `src/main.c`: `bootsel_poll()` reads the BOOTSEL button once per frame (it is the flash chip select, floated for a few microseconds with interrupts off; nothing runs from the flash, which is copied to SRAM at boot). Each press, seen on 3 frames in a row, does what `view swap` does: `msx`, then `v9990`, then `msx` again. Holding the button swaps once; how long it is held does not matter.
- Each press prints `BOOTSEL: view <name>` on the console. The result is not saved; `save` keeps the view that is active when it is typed. `view auto` on the console returns to the Video9000 port control.

## 1.05 - 2026-12-15

Keeps the scanline and view choices over a power cycle. Checked on the board: `save` and `defaults`, and the settings loaded after a reboot.

### Added
- `save` console command: stores the `scan` level and the `view` choice (including `auto`) in the last 4 KB sector of the flash. `defaults` erases them. Nothing is written without the command.
- `common/settings.c`, `common/settings.h`: a 12-byte record (magic, version, scan, view, CRC-32) at flash offset `PICO_FLASH_SIZE_BYTES - 4096`, loaded at boot. A blank or invalid record gives the defaults (`view auto`, scanlines off). Reflashing the UF2 does not touch this sector.
- `common/bus.c`: `bus_pause_core1()` parks core1 at the top of its loop, in SRAM, while the flash is written; the request gives up after 50 ms.
- `save` also checksums two 64 KB PSRAM blocks before and after the write and says so if they differ. On the board it answered after about 77 ms with the PSRAM unchanged and `stat` healthy.

### Changed
- `CMakeLists.txt`: links `hardware_flash` and builds `common/settings.c`.

## 1.04 - 2026-12-15

Implements the Sunrise Video9000 control port, so MSX software can switch between the MSX picture and the V9990 picture. Built and flashed; the port and the `view` and `v9k` commands were checked over the console. The pictures themselves were not checked with MSX software yet.

### Added
- `core/v9990.c`, `core/v9990_regs.h`, `core/v9990.h`: P#F (port 6Fh) takes the Video9000 control byte, `0 S1 S0 GEN TRAN 0 YMIX YM`. It is write only, kept over a V9990 software reset, and set to 18h on a bus /RESET (the Video9000 itself starts with 10h).
- `src/main.c`: the new default view `auto` follows it: GEN = 0 shows the V9990 only, GEN = 1 with TRAN = 0 the MSX picture only, GEN = 1 with TRAN = 1 the V9990 over the MSX picture (YS dots transparent) and, with YMIX = 1 as well, the two pictures blended 50/50. YM and S1/S0 are ignored.
- `view blend`: both pictures at 50% each; the host VDP alone where the V9990 is transparent.
- `v9k [hex]`: prints the control port, R#8 YSE, the view and what is shown; with a value it writes the port. `snoop` prints the same line.
- `scan [off|on|25|50|75]` console command: scanlines. Every second output line of a line-doubled picture is dimmed to 75, 50 (`on`) or 25 percent of its brightness. It is off after a reset. 1x pictures are left alone. `dim_line` and `compose` in `src/main.c`; on the board `stat` showed the average render time rising from about 15 to 18 us with `scan 25`, with no change in late lines. `snoop` shows whether it is on.
- `docs/core2350b-superimpose-firmware.md` (repository docs): the control port, YSE and the views are documented.

### Changed
- In the `auto` view R#8 YSE (bit 5) is honoured: with YSE = 0 the YS bits are ignored and YS dots are drawn black. A picture that is off stays transparent. The fixed views `ys` and `black` still ignore YSE, as in 1.03.
- The composer fixes its view once per frame instead of reading the console setting on every line.
- The default view is `auto` (was `ys`); with the control port at its reset value 18h and YSE = 1 it draws what `ys` did.
- `view mix` is removed; `view auto` returns to the control-port view, and `view swap` from `auto` goes to `msx`.

## 1.03 - 2026-12-15

Adds a console command to alternate between the host VDP picture and the V9990 picture.

### Added
- `view swap` (alias `view toggle`) alternates between the host VDP shadow only and the V9990 only; from a mixed view it goes to the host VDP. `view mix` returns to the last mixed view (`ys` or `black`).

### Changed
- The `view 9918` mode is now `view msx`, since it shows the MSX2 shadow as well as the TMS9918 one. `view 9918` is still accepted as an alias.
- `view` and `help` list the new options.
- `common/platform.c`: the console runs a typed command after 300 ms without input when the terminal sends no CR or LF, and ignores empty lines.

## 1.02 - 2026-12-13

Adds an MSX2 shadow using the V9958 core. The cartridge snoops ports 98h–9Bh, replays the host's raster changes and draws the shadow under the V9990. 

### Added
- `core/v9958*.c` and `core/v9958.h` emulate the MSX2 ports, palette and command engine using 256 KiB of PSRAM at offset 0x40000.
- `common/bus.c` feeds both shadows. `host auto` selects MSX2 after a 9Ah or 9Bh write and reverts to MSX1 on reset. `host 9918` and `host msx2` force a choice.
- Core1 runs the MSX2 blitter in 1024-clock slices, yielding to V9990 events and holding new command writes for up to 100 ms unless the engine needs CPU data.
- Core1 times host /INT falling edges and records frame snapshots and timestamped register and palette changes. The MSX2+ measured 16,686 µs per frame (59.92 Hz).
- `src/main.c` centers the 192/212-line or interlaced picture and replays the last complete host frame line by line, including R#26/R#27 scroll changes.
- `rast [us]` adjusts replay timing and reports replayed and live frames. `hist` lists the host frame and time of changes to R#0, 1, 2, 8, 9, 18, 23 and 25.
- `vsnap` saves two page 0 pixel columns at G5 display-off. `vrows`, `vcol <byte>` and `vmap <page>` inspect live shadow VRAM.
- `vcheck` compares 64 written blocks with burst reads, overwriting 16 KiB at shadow offset 0x38000. `bench` times cold and warm renders. `dbg 1` ignores SP2 for page selection.
- `g5test on` uses separate PSRAM for a 192-line G5 pattern with a red row at 41 and white rows every 16 lines and at 191. `g5test off` returns to the live shadow.
- `tests/hires.c` compares aligned and halfword-offset RGB565 output. All 10,000 randomized lines per mode matched on PC for G5 and G6.
- `tests/bd16.c` checked 4,352 B3 lines on PC, covering all 65,536 input values, scrolling, alignment, single YS dots, opaque rows and palette YS tracking.
- PC port tests exercised SCREEN 5 setup, palette writes, HMMV, LMMV, HMMM, LMMC and a rendered line.

### Changed
- The snoop ring holds 4096 events (16 KiB). `bus_init` takes both shadows and `view 9918` shows the selected shadow alone.
- `stat` reports host timing, blitter and raster counters. `snoop` includes both VDPs, abandoned frames and block fetches. `vram` includes MSX2 CRC32s.
- `core/v9958_render.c` caches 64 blocks of 256 bytes in SRAM, refilled by PSRAM bursts and invalidated each frame.
- TEXT1/TEXT2 and GRAPHIC 5/6 can write RGB565 directly. G5/G6 retain the generic path for unaligned buffers and enabled mode 3 sprites.
- Sprite modes 1 and 2 reuse cached attribute rows and scan only each sprite's horizontal extent. A PC comparison matched 100,000 lines including collision coordinates and status.
- `snoop` reports V9990 bitmap fetch and decode times. The composer works two output lines ahead and skips the transparency scan on opaque lines in YS mode.
- `core/v9990.c` counts palette entries with YS on red-byte writes. `core/v9990_render.c` converts four BD16 dots at a time and applies YS only to groups that need it.
- HDMI runs independently at 60 Hz. Raster replay uses live VRAM and falls back to live registers without host timing. The 256 KiB window does not emulate wrapping at 128 KiB.

### Fixed
- `src/main.c` skips expired output lines before composing into the four rotating DMA buffers and abandons unfinished frames at wrap. Slow renders had stretched the G5 logo downward and cut off its bottom.
- On the board, cold G5 rendering fell from 94–95 to 12 µs per synthetic source line. Row 41 appeared at capture row 196 and the last marker at rows 645–647.
- The MSX2+ boot capture (75 s, 376 frames at 1280×720) showed the full static box at rows 196–407, the RAM text and the Explorer menu at zero offset.
- COM3 recorded one reset, 6,895 raster entries, 217 late output lines and no abandoned frames or DVI restarts. G6 was compared on PC only.
- MSX in a Row (MAPAX) title screen flicker in 512×424 B3 BD16. Average decode time fell from 27.91 to 18.00 µs and average output line time from 29 to 20 µs.
- In two 10-second HDMI captures, the title and tiles changed in 50 of 50 consecutive frame pairs before the fix and 0 of 50 afterward. Only the start prompt blinked.

## 1.01 - 2026-12-13

First build of the superimpose experiment: the V9990 emulation as in V9990 1.02, plus a shadow TMS9918A/TMS9928A that is rebuilt from what the MSX writes to its own VDP (ports 98h-9Bh), and both composed into one HDMI picture. The cartridge never answers those ports, the host's VDP does.

### Added
- New self-contained folder `superimpose/` (own `common/`, `core/`, `src/`, `CMakeLists.txt`, `Makefile`); V9990 sources copied from V9990 1.02.
- Passive port monitor `neo_snoop` on PIO1 (`common/bus.pio`): same decode and /RD, /WR classification as the V9990 monitor, for block 90h-9Fh (`DECODE_VDP_SNOOP` in `common/board_pins.h`). It records reads and writes and drives nothing (no /WAIT, /BUSDIR or data bus). Own DMA ring, 15 PIO instructions; the V9990 programs stay on PIO0.
- Shadow 9918 (`core/t9918.c`, `core/t9918.h`): 16KB VRAM, R#0-R#7, the address and read-ahead rules, graphics 1 and 2, text, multicolor, 8x8 and 16x16 sprites with magnify, early clock, four sprites per line, TMS9918A palette. No status flags, collision or interrupt: the real VDP provides those. /RESET clears R#0 and R#1 and keeps the VRAM.
- Core1 replays the snooped accesses into the shadow (`common/bus.c`); ports 98h-9Bh are used (9Ah and 9Bh are taken as mirrors of 98h and 99h, as on an MSX1), other ports in the block are counted and ignored.
- Composer (`src/main.c`): both chips are drawn on the 640x480 canvas at 2x, so a 256 dot V9990 mode lines up with the 256 dot 9918 picture. The shadow picture is centered (output line 48, dot 64) and can be shifted with `off`.
- Transparency: a V9990 dot with YS set (palette entries and BD16 dots) is rendered as the key value `V9990_KEY_RGB565` (`core/v9990.h`, `core/v9990.c`, `core/v9990_render.c`) and replaced by the 9918 dot in the composer. A V9990 picture that is off (R#8 DISP clear, or standby) and a border with a YS backdrop show the 9918 too.
- Console commands (`src/main.c`): `view ys|black|v9990|9918` (`black` also keys pure black V9990 dots, for software that does not set YS), `off <dx> <dy>`, `snoop` (shadow registers, address and counters), `help`. `stat` also lists the snooped ports and last events; `vram` adds the 9918 VRAM CRC32.
- Build with `make` from `superimpose/`; image `firmware/neo9990-superimpose-v1.01.uf2`.

### Changed
- `common/dvi_out.c`, `common/dvi_out.h`: every one of the 480 output lines now comes from the line buffers (the backdrop border line of the V9990 firmware is gone), so the area around the V9990 picture can show the 9918. VDP events still follow the V9990 picture geometry; the current output line and the next frame's geometry are published in `dvi_lines`.
- `common/bus.c`: V9990 only (the V9958 paths are gone), `bus_init(v9990, t9918)` takes the shadow chip.

### Open
- The shadow is not locked to the real VDP's frame: the picture is shown at the HDMI frame rate, so effects that depend on the real VDP's raster (split screens, changes timed by its interrupt) can land on another line. The shared /INT line could be used to phase the output to the host's VDP.
- Costs about 3-5us per output line for the key search, on top of the V9990 renderer; the 16bpp 1x modes (B3 BD16) were already close to their 31us line budget. Not measured yet (`stat` shows the render times).
- 9918 only (MSX1 VDP at 98h-9Bh): a V9938/V9958 would need the V9958 core as the shadow. No PAL (50Hz) timing: output is fixed at 60Hz.
