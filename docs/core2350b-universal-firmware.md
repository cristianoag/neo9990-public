# Core2350B NEO9990 Universal firmware

**One cartridge, three video chips.** The Universal firmware turns the
[NEO9990 Core2350B cartridge](core2350b-hardware.md) into a Yamaha V9990, a
V9968 and the Sega Master System VDP (315-5124), all in one image, on one
digital output. There is nothing to select: run your software and the right
video chip takes over.

> **About the packaged image.**
> [`neo9990-universal-v1.00.uf2`](../firmware/neo9990-universal-v1.00.uf2)
> was built before automatic V9968 selection. With that file, V9990 and Master
> System switch by themselves, but for V9968 you hold BOOTSEL for about 1.5
> seconds before launching. To get automatic V9968 selection now,
> [build from source](#building-and-checking-the-firmware). Both builds report
> v1.00.

## Why one firmware

This cartridge started with a shortage. I bought a box of 240 V9990 chips from
Japan, built real chip cartridges with them, and then the chips vanished from
the market. A real V9990 cartridge also needs a 15 kHz RGB monitor, plus a
second screen for the MSX picture. So the NEO9990 emulates the chip, sends the
picture out digitally and draws the MSX and V9990 pictures on the same screen
([the whole story](https://theretrohacker.com/neo9990-240-chips-two-monitors-and-finally-one-screen/)).

Then there was an older itch. When I was a kid, my cousins kept telling me the
Master System was much better than my MSX. I wanted to run those games on my
MSX ever since, and both machines have a Z80. The missing piece was the Sega
video chip.

The answers ended up in separate firmware images, and changing your mind meant
flashing the cartridge again. Universal exists to make that simple: **one
cartridge, one monitor, three VDPs.** Flash it once and forget about it.

## What you get

| Engine | What it gives you | What else you need |
|---|---|---|
| **Superimpose** | V9990 (GFX9000 compatible) on ports 60h-6Fh, plus your MSX picture on the same screen, alone, combined or blended | Nothing |
| **V9968** | External V9968 with Geo3D on ports 88h-8Fh | Software written for the external ports |
| **Master System** | 315-5124 Mode 4 video for `.sms` games | [PicoVerse 2350](https://github.com/cristianoag/msx-picoverse-public) with Explorer 2.71 or newer |

The MSX picture includes MSX1, MSX2, MSX2+ and turbo R machines. You do not
need to open the computer or add an analog video input.

## Quick start

1. Take the cartridge out of the MSX. Hold **BOOTSEL**, plug in the USB-C
   cable and copy the UF2 to the drive that appears.
2. Unplug USB, put the cartridge in a slot with the MSX powered off and connect
   a monitor to the NEO9990's HDMI connector.
3. Power on. You see the normal MSX picture, now in digital form.
4. Run something.

The output is 640 x 480 at 60 Hz. It carries **video only**: sound still comes
from the MSX and its sound cartridges.

## Automatic switching

The cartridge starts in Superimpose after power on and after every reset.

| You run | What switches it | What the monitor shows |
|---|---|---|
| BIOS, BASIC, MSX games | Nothing to switch | The MSX picture |
| V9990 software | The program uses the V9990 | V9990, or both pictures, as the program asks |
| A `.sms` game from PicoVerse Explorer | Explorer and the cartridge do a handshake before starting the game | Master System |
| V9968 software | The first write that programs the chip | MSX until the program turns the V9968 display on, then V9968 |

**Press reset to go back**, and do it before moving to a different kind of
program. Reset is the only way out of a Master System game. The selection is
never saved.

### Automatic V9968 selection

Launch software made for the external **IO=88** ports directly, for example
from Explorer after a reset. The cartridge does not look at the ROM name or
expect a particular detection routine. It waits for the program to really use
the chip.

| Program activity | Result |
|---|---|
| Status reads, status register selection (R#15), VRAM address setup, Geo3D ID checks | Answered by the V9968 core. The monitor keeps showing the MSX |
| A register write other than R#15, an extension unlock at 8Ch, or a write to VRAM, palette, indirect registers or Geo3D data | V9968 takes over. That write is applied once |
| The program enables the display (R#1 bit 6) | The monitor switches to the V9968 picture |

Things that stop the switch:

- The V9990 display is on, a V9990 command is pending or a Master System
  launch is in progress. Reset first.
- The program uses the host VDP ports (98h) instead of 88h. This firmware
  cannot serve it.
- The program needs the earlier V9968 register map. Select it by hand, see
  below.

A diagnostic tool that writes graphics registers on these ports also triggers
the switch.

### Manual controls

You should not need these in normal use.

| Action | Effect |
|---|---|
| Short press of BOOTSEL (Superimpose) | Swaps between the MSX picture and the V9990 picture |
| Hold BOOTSEL about 1.5 seconds | Selects V9968 (current register map), or goes back to Superimpose |
| `engine new` on the USB console | Selects V9968 with the current register map |
| `engine old` | Selects V9968 with the earlier register map |
| `engine super` | Goes back to Superimpose |

Select before launching and do not reset afterwards, because reset returns to
Superimpose. A request is refused while graphics work is still running. These
controls never start the Master System, and BOOTSEL does nothing while a Master
System game is running.

## V9990 and superimpose

Existing V9990 software works directly. No launcher and no setup.

In the automatic view, programs control the mix through the Video9000 control
port P#F (6Fh):

| P#F setting | Picture |
|---|---|
| GEN clear | V9990 only |
| GEN set, TRAN clear | MSX only |
| GEN and TRAN set, YMIX clear | V9990 over the MSX. Transparent where YS is set, if R#8 YSE is on |
| GEN, TRAN and YMIX set | Both blended 50/50 |

Views, scanlines, saved settings and the picture offset work as in the
[Superimpose firmware](core2350b-superimpose-firmware.md). Scanlines and views
apply to Superimpose only, not to V9968 or Master System pictures.

## Master System games

Two cartridges share the job. The **PicoVerse 2350** holds the game, acts as
the Sega cartridge and makes the sound. The **NEO9990** is the video chip. The
**MSX** runs the game on its own Z80.

### Running a game

1. Plug both cartridges straight into primary slots. No slot expander, and no
   other expansion cards.
2. Copy `.sms` files to the microSD card (or put them in the PicoVerse flash).
3. In Explorer they appear in the list with type `SMS`. Press Enter.
4. Choose **Mapper** and **Audio**, then **Run**. The choices are remembered.

| Option | Choices |
|---|---|
| Mapper | Sega (default) or Codemasters. There is no reliable way to detect the latter, so pick it by hand |
| Audio | SN76489, or SN76489 + YM2413 (FM) |

Turn on the YM2413 only if your MSX has no active MSX-MUSIC or other device on
ports F0h-F2h. Some games look for the FM chip before using it and may stay
with the basic sound.

### Controls

Use a joystick in port 1. Explorer adapts each game's controller reads to the
MSX, using a database of known games and code analysis for the others. Some
games also accept the cursor keys with Space (button 1) and Ctrl (button 2).

### Limits

Master System support is **experimental**.

- Sega and Codemasters mappers only.
- Player one only. No Pause button.
- A game can start and still ignore the controller.
- Cartridge saves are kept in RAM and lost on power off.
- NTSC 256 x 192. The 224 line mode is preliminary. No PAL or legacy Sega
  video modes.
- Leave turbo modes off.

## V9968

Universal provides the external cartridge layout: ports 88h-8Ch, with Geo3D at
8Dh and 8Fh. The MSX keeps its own VDP at 98h, and the two pictures are never
mixed.

The V9968 has two incompatible register maps. See
[register maps](core2350b-v9968-firmware.md#register-maps). Automatic selection
uses the current one. V9990 and V9968 share video memory, so a program must
initialize what it uses.

**Teen Titans Battle Blitz v1.1:** run `TT_BATTLE_BLITZ_V9968_AUTO.ROM` as
ASCII16. The game decides which VDP to use when it starts. If the V9968 does not
answer, it assumes an internal one at 98h and you see the picture in completely
wrong colors. With the packaged image, select V9968 *before* launching.

## Before you plug it in

- **Port conflicts.** The cartridge answers 60h-6Fh and 88h-8Fh, plus 7Eh-7Fh
  and BEh-BFh during Master System games. It cannot silence another device on
  the same ports.
- **Port 6Ch** is used by a private handshake to start Master System games.
  Check installed hardware for decoders that overlap it.
- **Stargate and MSXgoauldSD** with their stock cores do not show the MSX
  picture in Superimpose. See
  [Compatibility](../README.MD#compatibility).

## Troubleshooting

| What you see | What to check |
|---|---|
| V9968 game in wrong colors, or it does not find the chip | You have the packaged image: hold BOOTSEL first, then launch |
| V9968 is never selected | Reset the MSX. Check that the program uses 88h, not 98h |
| `NEO9990 not detected!` in Explorer | Universal is not installed, or the NEO9990 is not in a slot |
| `Check SMS, slot or NEOS` in Explorer | File, slot setup (no expander) or handshake version |
| Game runs but the joystick does nothing | That game's controller code was not adapted. Please report it |
| Black or stale MSX picture after flashing | Reset the MSX |

## What has been tested

Seen running on the cartridge. This is a short list, not a compatibility
guarantee.

| Engine | Software |
|---|---|
| V9990 | Attack of the Petscii Robots. The [V9990 list](v9990-software-tested.md) has many more, tested with the V9990 and Superimpose firmwares |
| Superimpose | Knightmare with a V9990 overlay, Gradius WaveGame on MSX2 |
| V9968 | Teen Titans Battle Blitz v1.1, KARTCADE demo (WT101C R5) |
| Master System | Alex Kidd in Miracle World, Out Run, California Games, Ghouls 'n Ghosts |

Automatic V9968 selection was verified with Teen Titans and KARTCADE on test
builds. Some gameplay lines in Teen Titans still missed their rendering
deadline.

## USB console

Connect USB-C and open the serial port (115200, DTR on). `help` lists the
commands. During a Master System game only `engine` and `timing` answer.

| Command | What it does |
|---|---|
| `engine` | Shows which engine is running |
| `view auto`, `msx`, `v9990`, `ys`, `black`, `blend` | Chooses the Superimpose picture |
| `scan off`, `75`, `50`, `25` | Scanlines |
| `save`, `defaults` | Keeps or forgets view and scanline settings |
| `host auto`, `9918`, `msx2` | Chooses how the MSX picture is rebuilt |
| `timing`, `stat` | Rendering and bus counters |

Save only while the MSX is idle. `psram` overwrites video memory.

The `engine` answer:

| Field | Meaning |
|---|---|
| `owner` | 0 Superimpose, 1 V9968, 2 preparing a Master System game, 3 Master System |
| `visible` | 0 Superimpose, 1 V9968, 3 Master System |
| `request` | Pending manual request: 0 none, 1 V9968, 2 V9968 old map, 3 Superimpose |
| `SMS frames`, `slips`, `max frame error` | Master System frame timing counters |

`owner 1 visible 0` means V9968 is selected and the program has not turned its
display on yet.

## How it works

### The picture

The cartridge has no video input. It rebuilds the MSX picture from the I/O
traffic on the bus while the real VDP keeps answering the CPU.

1. A PIO state machine watches the host VDP ports (98h-9Bh), reads included,
   because reads move VRAM addresses and clear the control latch.
2. Core 1 keeps TMS9918 and V9938/V9958 copies up to date, serves the external
   engine and drives interrupts. A write to 9Ah or 9Bh selects the MSX2 copy.
3. Core 0 renders ahead of the beam and handles USB and BOOTSEL.
4. DMA feeds HSTX from four scanline buffers. The source only changes during
   vertical blanking.

*Owning the ports* and *being on screen* are separate. This lets a V9968
program set up the chip before anything changes on the monitor.

### Ports

Only the low address byte is decoded, on I/O cycles with /M1 high.

| Ports (hex) | Behavior |
|---|---|
| 98-9B | Host VDP, only observed |
| 60-6F | V9990 in Superimpose. 6C is also the Master System handshake, 6F is Video9000 |
| 88-8D, 8F | V9968 and Geo3D. 8E is not used |
| 7E, 7F | Master System line and dot counters (reads) |
| BE, BF | Master System VDP data and control |
| 3F | Writes observed during Master System games, for the dot counter |

On a read the cartridge holds /WAIT and drives /BUSDIR until the answer is on
the data bus.

### Starting a Master System game

The MSX program unlocks port 6Ch, checks the `NEOS` signature, version and
capabilities, asks the cartridge to prepare and waits for ready. A final write
commits the switch while /WAIT holds the CPU, so the very next access already
reaches the Sega VDP. The game is loaded by PicoVerse, and there is no wire
between the two cartridges. The exact bytes and deadlines are in the
[NEOS v2 specification](../software/core2350b/universal/docs/NEOS.md).

The [SMS core](../software/core2350b/universal/core/sms.c) implements Mode 4
tiles, palettes, scrolling, priority and sprites. Pixels and lines are doubled
to fill 640 x 480. Timing is line based and nudged from 59.92 to 60 Hz. It is
not dot accurate.

## Trying SMS video from MSX BASIC

This checks the Master System engine without a PicoVerse. Copy
[VIDEO.BIN](../software/core2350b/universal/tests/VIDEO.BIN) to an MSX disk and
start from a clean 3.58 MHz configuration.

```basic
CLEAR 200,&HBFFF
BLOAD "VIDEO.BIN",R
```

Expect a tiled color pattern with a white diamond moving right. A diamond that
does not move points to a problem with interrupts. Reset the MSX afterwards.
The [source](../software/core2350b/universal/tests/video.asm) is available.

## Building and checking the firmware

You need the Pico SDK toolchain, GNU make, host GCC, Python and SDCC. In
PowerShell, from the repository root:

```powershell
Set-Location software/core2350b/universal
make OUT_DIR=build
powershell -ExecutionPolicy Bypass -File tests/diagnostic.ps1
powershell -ExecutionPolicy Bypass -File tests/host.ps1
python tests/check.py
```

This leaves the UF2 in `build/`. Plain `make` also copies it to
[`firmware/`](../firmware/), replacing the packaged image. Memory use, hardware
measurements and the board test procedure are in the
[development notes](../software/core2350b/universal/docs/README.md).
