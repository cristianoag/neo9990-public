# NEO9990 Universal v1.00

Experimental single-image firmware for the Waveshare Core2350B on NEO9990.
The [UF2](../../../../firmware/neo9990-universal-v1.00.uf2) contains all three
engines. See the [Gradius hardware test](#gradius-wavegame-on-msx2) for the renderer fix. Review
[port conflicts and NEOS v2](NEOS.md) before connecting other hardware.

## Using the image

* Connect the monitor to NEO's digital output. Boot or reset for automatic
  Superimpose. No launcher or probe is needed for BIOS, BASIC or V9990 use.
  The Superimpose composer, YS, opaque hold during redraw, P#F, scan lines,
  offsets, host detection, raster replay and settings format are retained.
  The bus now passes 6F writes to the existing P#F implementation.
  A short BOOTSEL press swaps views on release after at least three frames.
  Existing saved overrides still apply. Use USB CDC commands
  `view auto`, `host auto`, `save` to restore automatic operation.
* The source build supports [automatic V9968 selection](../../../../docs/core2350b-universal-firmware.md#automatic-v9968-selection)
  for current-map IO=88 programs. Launch directly from idle Superimpose.
  For older maps or the packaged v1.00 image, select manually.
* From an idle host menu, hold BOOTSEL for 90 frames (about 1.5 s)
  for external HRA V9968 or use `engine new` or `engine old` over USB.
  Check `engine` before starting software. Owner 0 means Superimpose,
  1 HRA, 2 preparing and 3 SMS. Request 0 means processed. A refused
  request leaves the owner unchanged. For manual selection, launch after
  owner 1. No IO=98 variant exists here. The host remains visible until
  R1 display enable is sampled in blanking. Later blanking stays on HRA.
  Hold again or send `engine super` to return when commands and Geo3D
  have stopped. Return before changing register maps. These changes can
  discard inactive graphics memory. Reinitialize it in the new program.
* SMS selection is exclusively by explicit Z80 launch. Physical reset
  exits. No selection is saved. NEO supplies video, counters and IRQ
  only. The separate PicoVerse project owns the joint 32 KiB cartridge,
  sound and controllers. No game ROM or companion firmware is required
  to try [VIDEO.BIN](../tests/VIDEO.BIN).

## Source layout

* [src](../src) contains the entry point and scanline composer.
* [common](../common) contains the bus, PIO program, engine selection,
  NEOS protocol and linker overrides.
* [core](../core) contains the SMS VDP. Universal also compiles the
  board support and VDP cores from [Superimpose](../../superimpose)
  and the V9968 and Geo3D cores from [v9968](../../v9968/core).
* [tests](../tests) contains the host suite, PIO checker and MSX diagnostic.

## Build and reproduce

From the Universal root (`software/core2350b/universal`) in PowerShell with the Pico extension directory
layout under the user profile, GNU make, host GCC, Python 3 and SDCC
(sdasz80, sdldz80 and makebin) on PATH, run

```powershell
make
powershell -ExecutionPolicy Bypass -File tests/diagnostic.ps1
powershell -ExecutionPolicy Bypass -File tests/host.ps1
python tests/check.py
```

This build used Pico SDK 2.3.1, Arm GNU 15_2_Rel1, CMake 3.31.5 and Ninja
1.12.1. The Makefile exposes the SDK and tool paths. The working image is
`build/neo9990_universal.uf2`, copied to
`../../../firmware/neo9990-universal-v1.00.uf2`. Link map and stack reports
are in `build/neo9990_universal.elf.map` and `build/CMakeFiles/**/*.su`.
For comparison run `make -C ../superimpose OUT_DIR=build` and
`make -C ../v9990 OUT_DIR=build`. The V9968 Makefile builds the IO=88
variants. Existing configured build trees were checked with CMake
`--build` for Superimpose, V9990, v9968/build/io88 and io88-oldspec.
No changes to those targets are required.

## Independent diagnostic

On a standard 3.58 MHz MSX with page 3 RAM and BIOS in page 0, reserve
the area above BFFF in BASIC. Load the 428-byte BLOAD file from disk.

```basic
CLEAR 200,&HBFFF
BLOAD "VIDEO.BIN",R
```

[video.asm](../tests/video.asm) executes at C000. It checks each selector, prints
a detection message via CHPUT, then identifies again so slow printing
cannot consume the parser deadline. It disables interrupts and polls up
to 9,500 times. A busy iteration is 62 base T states, about 165 ms total
before MSX fetch waits and external wait states. The 250 ms budget allows
about 32 extra clocks per iteration at nominal speed. Check the actual
wait time on the target. A CPU held indefinitely on /WAIT cannot time
itself out. Failure cancels and returns to BASIC. The successful sequence
ends in OUT (6C),A immediately followed by OUT (C),B with C=BF and B=04.
OTIR uploads registers, colors and tiles. Expect a three-color repeating
pattern with a white diamond moving right. IM 1 uses BIOS H.KEYI at FD9A
to acknowledge BF and increment the sprite X once per frame. This replaces
the hook and masks host VDP IRQs until reset. Use a clean boot without
another hook owner. This is a video and interrupt test, with no sound or
controller dependency.

## Resource measurements

Byte counts from the two linked Arm ELFs. .data includes time-critical
instructions, constants and initialized data. Both use copy_to_ram.
The first full integration overflowed main RAM by 75,612 bytes. Size
optimization, two smaller rings and dedicated PSRAM allocations made
this version fit without overlays or flash execution during gameplay.

| Main SRAM, bytes | Superimpose 1.15 | Universal 1.00 with Gradius and SMS fixes |
|---|---:|---:|
| Vector table | 272 | 272 |
| .text | 54,872 | 67,224 |
| .data | 75,432 | 95,080 |
| Alignment before BSS, including section gaps | 496 | 1,264 |
| .bss | 390,916 | 357,056 |
| Reserved heap | 2,048 | 2,048 |
| Remaining of 524,288 | 252 | 1,344 |
| Separate scratch banks, core1 / core0 stack reservations | 2,048 / 2,048 | 4,096 / 4,096 |

The two scratch banks add 8 KiB for a total of 520 KiB SRAM.
Core1 starts its stack region at 20080000, core0 at 20081000.
SDK stack guards are linked for both cores. The largest observed individual
compiler stack frame was 632 bytes in sms_render. This does not
measure nested calls, IRQ stack use or high water on a board. Linker
overrides check the stack boundaries, heap and renderer table sizes.

| Universal allocation | Start hex | Bytes |
|---|---|---:|
| DMA host/TH event ring | 20028000 | 8,192 |
| DMA external event ring | 2002A000 | 1,024 |
| DVI state including four 640-pixel slots | 2002CA68 | 5,324 |
| HRA control | 2002E758 | 704 |
| SMS state with 16 KiB VRAM and 32 B CRAM | 20032808 | 16,536 |
| Two shadow rows / foreground row | 20037DE0 / 2002AFD8 | 2,560 / 1,280 |
| Shared V9990 lower bank or V9968 | 2003C92C | 262,144 |
| Active frame replay entries | 200302A8 | 2,688 |
| V9990 upper bank in PSRAM | 11000000 | 262,144 |
| V9958 shadow | 11040000 | 262,144 |
| Geo3D | 11080000 | 59,656 |
| Two mix and two division tables, filled on demand | 11090000 | 41,472 |
| Register history and diagnostic snapshot | 1109B000 | 1,664 |
| Raster history ring | 1109B680 | 6,144 |
| TMS9918 shadow including VRAM | 110A0000 | 16,424 |
| Reserved G5 test window | 110B0000 | 262,144 |

Baseline DMA rings were 16,384 and 4,096 bytes. The baseline uses PIO0
17+14 instructions on two SMs, PIO1 15 on one. Universal uses PIO0 32 on
one SM and PIO1 15 on one. HRA selection disables the 6x window at word 8.
The reported PIO sizes come from pioasm. DMA drops from seven channels
to five (two endless event channels, two HSTX channels and one PSRAM
stream). There is no response DMA. The PSRAM stream is fenced before
the frame selection. BOOTSEL uses the inherited SRAM polling routine.
Settings writes still park core1 and mask interrupts. Save only on an
idle host. The inherited USB psram diagnostic overwrites video memory.

## Timing model and limits

The configured clocks are 384 MHz system, 126 MHz HSTX and 25.2 MHz pixel.
800 x 525 total gives 60 Hz, 31.746 us per physical line and 63.492 us
per doubled row. The four-slot DMA pipeline continues across changes.
Core0 invalidates cached rows and clears slots at a visible-source change.
Core1 services the ordered bus ring, clocks commands and drives GP28 only
by enabling a low output. The host shadow still runs alongside V9990.
SMS uses a separate zeroed state and suspends shadow processing on commit.

NTSC Mode 4 uses 342 dots and 228 nominal Z80 clocks per virtual line,
262 lines per frame. At 3.579545 MHz the native rate is about 59.923 Hz.
The timer advances 15,720 lines/s and reanchors at the first displayed
row, a nominal +0.13% adjustment. Each timer update accounts for at most
256 us. The engine command reports slips and the largest observed frame
interval deviation from 16,667 us. These are firmware counters, not
measurements from this build. Sprites and register effects are evaluated
at render time, a row ahead of scan-out. This is not dot-accurate.
H is held until an observed emulated TH falling edge on OUT 3F. External
controller edges are unavailable. H phase uses microsecond service time.
192 lines are the main target. 224 is preliminary. 240 uses a synthetic
262-line output and does not model invalid NTSC sync. PAL and legacy
Sega modes are unsupported. See [counter sequences](https://www.smspower.org/Development/ScanlineCounter),
[tile maps](https://www.smspower.org/Development/Tilemap) and
[peripheral ports](https://www.smspower.org/Development/PeripheralPorts).

## Verification record and board procedure

Host tests passed for the shared trace, expiry, cancellation, early commit,
busy failure, parser reset for each owner, address wrapping, repeated
reads, 256-byte transfers, pixel priority, sprite flags, IRQ acknowledgement,
counter transitions, frame anchoring, both HRA maps, Geo3D ID, shared-bank
return and TMS text underneath keyed V9990 pixels. The inherited suite
passed raster fallback, BD16, hires, patterns, G3, split G4, TEXT2, line
IRQ, display-off redraw/overlay, P2 and four video detector tests.
`tests/check.py` exercised 4,096 stable-pin cases using assembled instructions and
checked BLOAD framing, consecutive OUT opcodes and UF2 framing/range.
It models the decoder patches and supplies a reply at PULL. It does not
execute concurrent firmware, physical DMA, an MSX BIOS or a Z80 game.

### Automatic V9968 selection on MSX2

`common/hra_probe.h` classifies writes using the V9968 control latch.
`common/bus.c` routes detection reads to the same core that processes
graphics commands after selection. PIO keeps the external V9968 window
active across the transition. Core 1 disables the V9990 window with
one instruction change. /WAIT gating on writes is specific to SMS.

Host tests cover the KARTCADE Geo3D status, indexed ID, address width,
register wrap and extension unlock checks, plus the Battle Blitz extended
palette. See the [launch guide](../../../../docs/core2350b-universal-firmware.md#automatic-v9968-selection)
for hardware results and manual fallback.

### Gradius Wavegame on MSX2

The [verified test UF2](../../../../firmware/neo9990-universal-v1.00-gradius.uf2)
retains the v1.00 version string. Rebuild this variant with
`make OUT_DIR=build` to keep the original release file intact.

The original v1.00 image used `-Os` for all sources. Its SCREEN 4 cache
and raster replay were already present, but the composer missed scanline
deadlines. Universal now builds the MSX2 renderer and the scanline composer
at Superimpose's `-O2` level. The SMS build also optimizes core/sms.c for speed. Other files retain `-Os`. To fit the
larger code in SRAM, core 1 writes raster history and diagnostic snapshots
to a separate PSRAM window. Core 0 copies the active frame's entries to
SRAM during blanking. The 64-slot tile cache, event queues, stacks and
four output buffers keep their original capacities.

On the same cartridge, COM3 and USB Video, with automatic view and 75%
scanlines, the following samples covered gameplay. The sequences were
played live and differ slightly in length and scene content.

| Build | Output frames | Skipped lines | Lines finished late | Late DMA IRQs | Output restarts |
|---|---:|---:|---:|---:|---:|
| Original v1.00 | 721 | 4,985 | 31,742 | 0 | 0 |
| Gradius test build, terrain | 729 | 0 | 0 | 0 | 0 |

Over the full second recording, COM3 reported 12,148 frames and
5,831,040 rendered lines with no skips, late finishes or DMA restarts.
A separate transition into gameplay on the test build recorded two skipped
lines and one late finish. The terrain result does not rule out occasional
misses during mode changes. To repeat, wait until scrolling terrain is
visible above and below the ship, check the power meter, and run
`python ../superimpose/tests/timing.py COM3 --seconds 12` from Universal.
The star field alone is insufficient. Run long USB console dumps outside
the measurement window.

### SMS Mode 4 scanline timing

The [SMS test UF2](../../../../firmware/neo9990-universal-v1.00-sms.uf2) includes the
Gradius fix and retains the v1.00 version string. Use `make OUT_DIR=build`
to keep the original release intact.

USB Video showed repeated horizontal strips before the fix. In one
60-frame interval the renderer skipped 11,700 out of 28,800 physical
lines and finished 11,190 late. The SMS clock reported zero slips.
The new renderer expands four planar pixels in parallel, decodes one
tile row at a time, and fills only the borders on active lines. It
handles the vertical scroll lock at dot 192 even when it cuts a tile.
The host tests compare 7,168 rows against a scalar tile lookup.

After flashing, a 60-second COM3 sample during Alex Kidd in Miracle World
recorded 3,604 frames and 1,729,920 output lines averaging 12.04
microseconds per line. No lines were skipped or late, no DMA interrupts
were late and the output never restarted. The SMS timer reported zero
slips and a maximum frame interval error of 1 microsecond. USB Video
samples covered the title and gameplay. These results cover this game
and cartridge setup only.

To repeat, confirm `owner 3 visible 3` with `engine`, close the serial
terminal, then run `python ../superimpose/tests/timing.py COM3 --seconds 60`
during gameplay. Compare `engine` before and after the sample.

### Remaining board checks

Read latency, electrical margins, first BIOS writes, Geo3D, other games
and PicoVerse pairing need separate verification. Keep measured bus
traces separate from the expected trace in NEOS.md.

1. Check the board revision and JP1 (open routes reset to GP31 without
   also resetting RUN). Check installed port decoders first. Use suitable
   probes on A0-A7, D0-D7, /M1, /IORQ, /RD, /WR, /RESET, /INT, /WAIT,
   /BUSDIR and CPU clock. Capture at least 200 MS/s, faster for PIO edges.
   Verify idle release, pull-ups and contention with a scope. Compare
   /RD fall to stable data, /WAIT setup and release, and data release
   after /IORQ on both images. Check stretched cycles count once.
2. Cold boot with the monitor on NEO. Capture the first 98/99 writes,
   BASIC text and Explorer, then exercise legacy V9990 with no launcher.
   Run ../superimpose/tests/overlay.bas, display-off redraws and split
   scrolling. Record USB timing and stat deltas, missed rows and restarts.
3. Check absence, FF, echo, version mismatch, busy and cancellation.
   Compare VRAM CRC before and after failed attempts. The host must stay
   visible with no SMS drivers or IRQ. Trigger on 6C A5, verify /WAIT
   before CPU sampling and verify BF 04, BF 80 immediately afterward.
   Check 7E/7F writes have no NEO drive. Measure BF acknowledgement to
   /INT release, repeated OTIR, drift over minutes and display blanking.
4. Run IO=88 software with each HRA map, read index 49 through 8D/8F
   (expected 20), run a Geo3D scene, test blanking and return to V9990.
   Reset during identification, preparation, HRA and active SMS. Repeat
   cold boots and normal MSX use. Verify the PicoVerse diagnostic separately
   once available. Record host, slot, jumper, companion build and captures.

