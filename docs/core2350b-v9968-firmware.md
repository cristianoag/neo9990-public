# Core2350B NEO9990: V9968 firmware

Firmware for the Waveshare Core2350B board ([hardware](core2350b-hardware.md)) that
emulates the **V9968**: HRA!'s MSX2++ class VDP (a V9958 superset) together with the
**geo3d v2.0** 3D geometry coprocessor of the V9968 cartridge. It runs on the same
board and the same bus engine as the [V9990 firmware](core2350b-firmware.md), but is a
separate image with its own sources.

The ready-to-flash image, `neo9990-v9968-io88-<version>.uf2`, is in
[`firmware/`](../firmware/). It is the external cartridge build, with the V9968 on ports
88h-8Ch and geo3d on 8Dh/8Fh, next to the host's own VDP. `neo9990-v9968-io88-oldspec-<version>.uf2`
is the same firmware booting with the earlier V9968 register map (see
[Register maps](#register-maps)). A variant with the ports at 98h-9Ch (the V9968 *in place of* the
host's VDP) can be built on request, but it is not part of the default build and no image of it is
kept in `firmware/`: it conflicts with the host's VDP unless that is disabled or absent (see
[Which build](#which-build)).

The sources are in [`software/core2350b/v9968`](../software/core2350b/v9968/); the version
history is in [`software/core2350b/v9968/docs/log.md`](../software/core2350b/v9968/docs/log.md).
All variants are built from the same sources. The firmware has not been tested on the board yet.

## Status and scope

The NEO9990 is built around the Yamaha V9990. This firmware is there so the same board can
run the V9968 as well, but the V9968 is a secondary target: it gets fixes when something
blocks a real use, and not much more investment is planned. The reasons are about the
ecosystem around the chip, not about the effort of emulating it:

- **Ports.** The cartridge is defined as an external second VDP at 88h-8Ch (geo3d at
  8Dh/8Fh), which is how the openMSX `HRA_V9968` extension and HRA!'s own cartridge are set
  up. Most of the software available is hard-wired to the internal-VDP layout at 98h-9Bh
  instead. On a machine that keeps its own VDP, a cartridge on those ports collides with it:
  both chips drive the data bus on the same read and both raise /INT. The usual advice is to
  physically disable or remove the machine's VDP. An expansion that only works after that has
  lost its purpose, and it puts real hardware at risk for the convenience of the software.
  Some authors do ship proper 88h editions, and those are the ones to use. This is why only
  the `io88` image is published: the `io98` variant can be built, but it is not recommended.
- **Register maps.** The V9968 has had two incompatible R#20/R#21 layouts (see
  [Register maps](#register-maps)), with no flag software can use to tell them apart. Software
  written for the earlier layout silently does nothing on a chip that follows the current one
  (a black screen is what you get). A chip that changes its documented registers between
  bitstreams, without telling the people who wrote the software, is hard to build a stable
  firmware for.
- **Software.** Much of what has appeared seems to be ported quickly from the internal-VDP
  builds, often with only the port numbers changed, and tested mostly on emulators. Emulators
  make an "internal 98h" machine free, while a real MSX has a real VDP in the way. The result
  is software that follows what is convenient to test rather than what the cartridge
  specification asks for.

If a V9968 title does not run, check first which ports and which register map it targets
before suspecting the firmware.

## Which build

The two variants follow the two ways openMSX attaches the V9968.

- **`io88`, external (default).** The V9968 is a second VDP. The MSX keeps its own VDP on
  98h-9Bh and its own video output; the V9968 picture comes out of the board's HDMI/DVI connector.
  Software must be written for (or patched to) 88h-8Ch.
- **`io98`, internal (`make IO=98`).** The V9968 takes the place of the main VDP, so software
  written for it at the standard ports runs unchanged. The host's own VDP must be disabled or
  absent: if it is still driving the bus at 98h-9Bh, both chips answer the same cycle and
  collide. That is why this variant is not built by default. Ports 90h-97h also answer FFh
  (the decode is on A7-A4 only), which covers the MSX printer ports.

Many V9968 programs check for the chip before they start. For example, the V9968 TECH DEMO
ROM sets R#21 to 3Ah, selects S#1 and reads port 99h, and needs the ID in S#1 bits 5-1 to be 3.
That ROM uses 98h-9Bh only, so it needs the `io98` build, on a machine whose own VDP is
disabled; with the `io88` image it prints "V9968 REQUIRED" because the host's VDP answers
instead. Use an 88h edition of such a ROM to run it next to the host's VDP (the V9968 TECH
DEMO has one, `V9968-TECH-DEMO-external-0x88.rom`).

## Port map

The bus monitor decodes a 16-port block (A7-A4) and the low nibble selects the port.
Nibbles 8-C are the V9968 ports 0-4, nibbles D and F are the geo3d ports. Everything
else answers FFh.

| Offset | `io88` | `io98` | Function |
| --- | --- | --- | --- |
| 0 | 88h | 98h | VRAM data |
| 1 | 89h | 99h | control (register / address writes) and status reads |
| 2 | 8Ah | 9Ah | palette |
| 3 | 8Bh | 9Bh | indirect register access |
| 4 | 8Ch | 9Ch | interrupt control |
| 5 | 8Dh | 9Dh | geo3d index / status |
| 7 | 8Fh | 9Fh | geo3d data |

## What is emulated

### VDP core (`core/v9968.c`, `core/v9968_cmd.c`, `core/v9968_render.c`)

- 256KB of video memory, all in SRAM. The PSRAM is not used by this firmware.
- The register file, the status registers (S#0-S#9), the palette (5 bits a colour,
  256 entries with the extended palette), the V9958 registers, the V9968 registers
  (R#20, R#21 and so on) and the interrupt sources: frame, line and command end.
- R#21 bit 0 selects the identity: set (the current map's reset state) is V9958
  compatible, clear is V9968 mode, and S#1 then returns ID 3. See
  [Register maps](#register-maps) for what changes with the map.
- Screen modes TEXT1/2, MULTICOLOR, GRAPHIC1-7, YJK and YJK with palette, and the
  256-colour extended palette. Horizontal scroll, vertical adjust, even/odd pages
  and interlace (both fields are shown as one progressive picture).
- Sprite modes 1 and 2, and the V9968 sprite mode 3: 64 planes, 16 a line, scaled from a
  GRAPHIC4 page, flipping, palette sets and 25/50/75% transparency. S#0 reports 5S, C and the collision
  coordinates.
- The command engine: the V9938/V9958 commands (POINT, PSET, SRCH, LINE, LMMV, LMMM,
  LMCM, LMMC, HMMV, HMMM, YMMM, HMMC) plus the V9968 LRMM (rotated copy) and LFMC/LFMM (font
  drawing). It runs on core1 in slices that give way to bus events.

The behaviour follows HRA!'s RTL and the V9968 programmer's manual.

### geo3d v2.0 (`core/geo3d.c`)

A port of the bit-exact Python model of the RTL (alexmoncks/V9968_Cartridge, branch
geo3d-v2.0). The firmware keeps the register window, the model memories (vertices,
edges, faces, textures, projections) and the status byte as the RTL does. ID 20h is
reported at index 49h.

`RUN` transforms the vertices (matrix, translation, perspective), classifies the faces or edges
and sorts them back to front. The resulting `LINE` and `LRMM` commands are then handed to the
V9968 command engine one at a time, whenever it is idle. As in the openMSX device the geometry
itself takes no emulated time; the setup is spread over many short calls so that the
`RUN` write returns at once and the bus is never held.

## Register maps

The V9968 registers R#20 and R#21 exist in two generations (openMSX calls them `V9968_NEW`
and `V9968_OLD`), and software is written for one of them. The firmware supports both. The
current map is the default.

| | current (default) | earlier (`old`) |
| --- | --- | --- |
| After reset | R#20 and R#21 locked (port 4 bit 7 = 1), V58 = 1 (V9958 compatible) | no lock, V9968 mode (R#21 = 0) |
| Unlocking | write 0 to port 4 bit 7 | not needed (the bit is ignored) |
| R#20 | `S16 CEIE FIL EPAL SP3 ILNS SVNS HS` | `S16 EVR ECOM EPAL SP3 ILNS SVNS HS` |
| R#21 | bit 0 = V58 (0 enables the extended commands and the 256KB VRAM) | `CEIE FIL - - - - - FID` |

Software for the earlier map writes R#20 and R#21 straight after setting the screen mode, so
with the current map those writes are lost: sprite mode 3 stays off and the picture is black or
wrong. This is what happened with the WONDER9968 DEMOPACK001 8X demos (`LOGO1_8X.COM`,
`LOGO2_8X.COM`, `LOGO3_8X.COM`): they ran to the end, with the frame interrupts counted, but
showed black. With the earlier map the same programs draw the MSX logo (checked with a host
test that runs the COM files on a Z80 emulator against the core). Nothing in the chip tells
software which map it has, so the choice has to be made by the user, here with a build option
or a console command, and ideally software would say which map it targets.

To select the map:

- `make SPEC=old` builds an image that boots with the earlier map
  (`neo9990-v9968-io88-oldspec-<version>.uf2`).
- The console command `spec old` (or `spec new`) switches a running image. The chip takes the
  new map at the next MSX reset, and the choice is lost at the next power cycle of the board.
  `spec` alone shows the map in use, and `stat` prints it too, with R#20, R#21 and the lock
  state.

## Source layout

```text
software/core2350b/v9968/
  common/    bus engine (bus.pio, bus.c), DVI output, board bring-up, pin map
  core/      v9968.c/.h (registers, ports), v9968_cmd.c (command engine),
             v9968_render.c (scanline renderer), geo3d.c/.h
  src/       main.c: core0 renderer loop and video callbacks
  docs/      log.md, the version log
  Makefile, CMakeLists.txt
```

The folder is self-contained. `common/` was copied from the V9990 firmware on 2026-12-13, so a
change in one firmware never touches the other.

## Building

Needs the Raspberry Pi Pico SDK, an Arm GNU toolchain, CMake and (optionally) Ninja, found
in `~/.pico-sdk` (the layout the VS Code Pico extension installs).

```text
cd software/core2350b/v9968
make                  builds the external image (ports 88h-8Fh) and copies it to <repo>/firmware/
make IO=98            builds the internal variant instead (ports 98h-9Fh), only when needed
make SPEC=old         boots with the earlier register map (see Register maps)
make VERSION=v1.03    another version string
make clean            removes the local build/ folder
```

The images are named `neo9990-v9968-io<base>[-oldspec]-<version>.uf2`, so the I/O base is always
in the name, and the boot banner on the USB console prints the version, the base and the
register map. The build directories are `build/io88`, `build/io98` and `build/io88-oldspec`.
Override `PICO_SDK_PATH`, `PICO_TOOLCHAIN_PATH`,
`CMAKE`, `NINJA` or `PICOTOOL_DIR` on the command line to use other installations.

Flashing is the same as for the V9990: hold BOOTSEL (SW1), plug in USB-C and copy the UF2
to the drive that appears.

## Work split

| Part | Job |
| --- | --- |
| core0 | DVI scan-out interrupt, scanline renderer, USB console |
| core1 | MSX bus events, the command engine and geo3d (`common/bus.c`) |
| PIO | port decode, /WAIT and /BUSDIR, data bus (`common/bus.pio`) |

The PIO bus engine is the one described in the [V9990 firmware document](core2350b-firmware.md#bus-engine)
and uses no decoder chip. The decode compares A7-A4, /M1 and /IORQ in one go:
`DECODE_V9968` (80h-8Fh) for `io88` and `DECODE_V9968_98` (90h-9Fh) for `io98`, both in
`common/board_pins.h`.

### Video

The V9968 renderer is *just in time*. Line n starts two lines before it is scanned out,
as the head start lets the renderer absorb bursts of mode 3 sprites that exceed the
31.7us line budget. The price is that a register change made by a line interrupt shows up
two lines later than on the real chip. The output is 640x480 at 60Hz over HSTX; pictures of
up to 240 lines are doubled vertically.

### Command engine

core1 runs the command engine at the V9968 command clock, 85.9MHz, in slices of up to 512
clocks. Slices end early when new bus events arrive, so the MSX is never kept waiting. A
geo3d `RUN` in progress counts as busy, and its commands are issued when the engine is
idle.

## Console

The USB serial port (115200 8N1) only answers when the terminal asserts DTR. It accepts:

| Command | Meaning |
| --- | --- |
| `stat [reset]` | core1 health, bus event counters, V9968 state (register map, R#20, R#21, lock, S#1 ID), render and DVI timing, and the time spent in each renderer stage (background, colours, sprites, output); `reset` clears the counters |
| `spec [old\|new]` | show the register map, or select it for the next MSX reset (see Register maps) |
| `out <offset> <value>` | write a V9968 port without an MSX; the offset is 0-7 (see the port map) and the value is hex |

`vram` and `psram` are not available in this firmware.

## Third-party sources

The V9968 core follows HRA!'s V9968 RTL (Copyright (C) 2025 Takayuki Hara) and the geo3d model is
Copyright (c) 2026 Alex Moncks (MIT). The source headers of `core/` name the origins and
conditions that apply.
