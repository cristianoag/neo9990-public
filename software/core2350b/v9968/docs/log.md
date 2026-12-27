# V9968 firmware version log

Firmware for the Waveshare Core2350B (RP2350B): MSX2+ class VDP (V9958 superset) with the geo3d v2.0 coprocessor. Current version: 1.02. Image `firmware/neo9990-v9968-io88-<version>.uf2` (ports 88h-8Fh), built by `make` from `v9968/`; `make IO=98` builds the optional 98h image `neo9990-v9968-io98-<version>.uf2`, and `make SPEC=old` the image with the earlier register map `neo9990-v9968-io88-oldspec-<version>.uf2`. Neither is part of the default build.

This log tracks only this firmware. It is self-contained: its own `common/` (board, bus, DVI output) and `core/` (V9968 emulation and geo3d) live in this folder. Until 2026-12-13 `common/` was shared with the V9990 firmware; it was then copied into each firmware folder (the 1.00 image is byte-identical when built from either layout), so a change here never touches the other firmwares.

## 1.02 - 2026-12-13

Earlier V9968 register map, found with the WONDER9968 DEMOPACK001 8X demos (LOGO1_8X.COM, LOGO2_8X.COM, LOGO3_8X.COM, written by HRA! for the first V9968 bitstream): they ran to the end on the board (216 frame interrupts counted with `stat`) but showed only black. The firmware followed the current RTL, where R#20 and R#21 are locked after reset until port 4 bit 7 is written with 0, so the demos' R#20=FFh (sprite mode 3) and R#21=0 (V9968 mode) were ignored. openMSX has both maps (`V9968_OLD`, `V9968_NEW`). A host test that runs the three COM files on a Z80 emulator against the core reproduces the black picture with the current map and shows the MSX logo with the earlier one. Not yet tested on the board.

### Added
- Earlier register map (`spec_old` in `core/v9968.h`): no lock after reset, V9968 mode from reset, R#20 = [S16][EVR][ECOM][EPAL][SP3][ILNS][SVNS][HS] and R#21 = [CEIE][FIL][-][-][-][-][-][FID]; port 4 bit 7 is ignored. EVR gates the 256KB VRAM addressing, ECOM the extended commands (`v9968_evr`, `v9968_ecom`, `v9968_fil`, `v9968_ceie`).
- Console command `spec [old|new]` shows the register map and selects it for the next MSX reset; `make SPEC=old` (`NEO_V9968_SPEC_OLD`) boots with the earlier map, image `neo9990-v9968-io88-oldspec-v1.02.uf2`.
- `stat` prints a V9968 line: register map, R#20, R#21, lock state, S#1 ID, interrupt and mode.
- The boot banner shows the register map.

### Changed
- The current map stays the default; its behaviour is unchanged.

## 1.01 - 2026-12-13

I/O window selectable at build time, as in openMSX (external cartridge at 88h, V9968 as the main VDP at 98h). The V9968 TECH DEMO ROM (and other "internal" ROMs) talks to 98h-9Bh and printed "V9968 REQUIRED" with the 88h-only 1.00 image, because the host's own VDP answered there. Not yet tested on the board.

### Added
- `make IO=98` builds an optional internal variant: the bus monitor decodes 90h-9Fh (`DECODE_V9968_98` in `common/board_pins.h`, `NEO_V9968_IO_98` in `common/bus.c`), so the V9968 answers at 98h-9Ch and geo3d at 9Dh/9Fh. Image `neo9990-v9968-io98-v1.01.uf2`, not built by default and not shipped in `firmware/`: the host's own VDP must be disabled or absent, or both drive the data bus; 90h-97h also answer FFh.
- The boot banner shows the I/O base.

### Changed
- `make` builds only the external cartridge layout (`IO=88`: 88h-8Ch, geo3d 8Dh/8Fh), image `firmware/neo9990-v9968-io88-v1.01.uf2`; the 98h variant would conflict with the host's VDP, so it is built only on request with `make IO=98`. The I/O base is in both image names. Build directories are `build/io88` and `build/io98`; `make clean` removes both.

## 1.00 - 2026-12-13

Initial release of the V9968 emulation firmware for the Waveshare Core2350B (RP2350B): an MSX2+ class VDP (V9958 superset) with the geo3d v2.0 coprocessor, following HRA!'s V9968 cartridge. Builds cleanly; not yet tested on the board.

### Added
- V9968 core on ports 80h-8Fh: VRAM, control/status, palette, indirect register, interrupt control and the geo3d index/data ports (`core/v9968.c`, `core/v9968.h`).
- Command engine for the V9968 (`core/v9968_cmd.c`), run by core1 in slices that give way to bus events.
- Scanline renderer: TEXT1/2, MULTICOLOR, GRAPHIC1-7, YJK and YJK+palette, 256-colour extended palette, V9958 scroll and interlace, sprite modes 1 and 2, and sprite mode 3 (`core/v9968_render.c`).
- geo3d v2.0 3D geometry coprocessor, ported from the bit-exact model of the RTL (`core/geo3d.c`, `core/geo3d.h`).
- 256KB video memory, all in SRAM; the PSRAM is not used.
- V9968 firmware application with a just-in-time line renderer two lines ahead of the beam, stage timing in the console `stat` output (`V9968_PROF`) and the CPU cycle counter (`v9968/src/main.c`).
- Build with `make` from `v9968/`, same layout as the V9990 one; image `firmware/neo9990-v9968-v1.00.uf2`.

### Changed
- `common/` was taken from the V9990 firmware, so it includes the bus monitor fix that waits for /RD or /WR before classifying a cycle (V9990 1.01) and the line-aligned horizontal retrace in `common/dvi_out.c` (V9990 1.02, render-ahead VDPs only; the V9968 renders just in time and is not affected).
