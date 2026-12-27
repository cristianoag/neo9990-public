# V9990 firmware version log

Firmware for the Waveshare Core2350B (RP2350B): V9990 (GFX9000 compatible) emulation. Current version: 1.03. Image `firmware/neo9990-v9990-<version>.uf2`, built with `make` from `v9990/`.

This log tracks only this firmware. It is self-contained: its own `common/` (board, bus, DVI output) and `core/` (V9990 emulation) live in this folder. Until 2026-12-13 they were shared with the V9968 firmware; they were then copied into each firmware folder (the 1.02 image is byte-identical when built from either layout), so a change here never touches the other firmwares. Entries up to 1.02 that mention `common/` or `core/` refer to the files in those shared folders at the time.

## 1.03 - 2026-12-22

The V9990 palette pointer now advances after every palette write, whatever R#13 PLTAIH says. Port of the superimpose 1.08 fix.

### Fixed
- `core/v9990.c`: PLTAIH (R#13 bit 4) stopped the palette pointer (R#14) after writes as well as reads. On the chip it only applies to reads of P#1, and writes always advance the pointer (Yamaha V9990 application manual; openMSX). A program that sets PLTAIH and then loads its palette through P#1 left the whole palette black. Not yet tested on the board.

## 1.02 - 2026-12-12

Raster timing and screen geometry, found with Pinball Dreams (B2, 8bpp, table scroll split by a line interrupt): the picture did not fit the screen and the table jumped one line for a frame every few dozen frames. Measured with an HDMI capture of the cart, with openMSX traces of the same game and with counters in the firmware (console `stat`).

### Fixed
- B2 and B4 are overscan modes (the whole line, 240 lines, black border). They were drawn at 384 dots, 60% of the screen. They are now scaled to 576 of the 640 dots, as on the real chip; the other modes keep 512 (B7 was 640). (`core/v9990_render.c`)
- The renderer was three lines ahead of the beam, so the line after a scroll restart used the old scroll and the table started three lines late. It is now one line ahead, and the line after a scroll restart is drawn again (`v9990/src/main.c`, `redo_line`).
- The horizontal retrace flag (HR, P#5 bit 5) was high for half of each line and half a line out of phase. It is now a 12us pulse (the real chip: 10us) that starts with the line (`common/dvi_out.c`, `v9990/src/main.c`). The game's interrupt handler waits for HR edges and then writes the scroll register, so the line the scroll restarts on depends on it. openMSX gives the same line in 1797 of 1797 frames; the cart gave it in about 93% of the frames before and in about 98% now.
- VR (P#5 bit 6) stays up until the first picture line (it dropped 4 lines early).
- The line interrupt delay (R#12) was counted in lines of 1368 clock ticks, a line has 2736.
- LMMV and LMMM keep CE up for the time the real chip needs (`core/v9990_cmd.c`) and the command end interrupt comes then. Before, they finished instantly, which changed how the game's code lined up with the video from frame to frame.
- The fast blitter looks for bus events after every dot (it waited for 32 dots, up to 124us).
- 16bpp (BD16) rendering was too slow for 1x pictures: MSX in a Row (B3, 16bpp, interlaced, 424 lines) needed 45us per line (max 60us) against a budget of 31us, so about 99% of the lines were scanned out before they were finished, and random line segments changed from frame to frame. The BD16 decoder now converts two dots per 32-bit operation, four dots per pass (`decode_bd16` in `core/v9990_render.c`). Now 25us average, 41us max, and 115 late lines out of 127624. The picture is stable. Mad Mix 2 and Dreams Puzzle had the same flicker and are also stable now.

### Added
- `stat` shows the longest command slice and bus event, and the display lines on which R#17 was written.

### Open
- The table in Pinball Dreams still jumps a line in about 1.5-2.5% of the frames.

## 1.01 - 2026-12-10

Fixes MSX port reads that were answered as writes.

### Fixed
- The bus monitor decided between read and write by sampling /RD once, about 30ns after /IORQ fell. On a real MSX /RD falls later than that, so every read cycle looked like a write: nothing drove the data bus, and the value read (for example in a read-modify-write of R#8) was FFh. The cycle was also applied to the chip as a write to the same port. The monitor now waits until /RD or /WR is actually low before classifying the cycle (`common/bus.pio`).
- The read state machine uses `mov pindirs` (PIO version 1) to switch the data bus direction, which makes room for the longer monitor program.

## 1.00 - 2026-12-10

Initial release of the V9990 emulation firmware for the Waveshare Core2350B (RP2350B).

### Added
- V9990 (GFX9000 compatible) emulation core on ports 60h-6Fh, following openMSX behaviour where the Yamaha manual is silent (`core/`).
- 512KB video memory: lower bank in SRAM, upper bank in the module PSRAM (`common/`).
- PIO bus engine with no decoder chip: monitor and read state machines, DMA read table, open-collector /INT, /WAIT and /BUSDIR (`common/bus.pio`, `common/bus.c`).
- HSTX HDMI/DVI output derived from the pico-examples DVI example (`common/dvi_out.c`).
- Board bring-up and pin map (`common/board_pins.h`).
- V9990 firmware application, built with `make` from `v9990/`; image `firmware/neo9990-v9990-v1.00.uf2`.
