# Core2350B NEO9990: V9990 superimpose firmware

The NEO9990 cartridge brings V9990 graphics to a real MSX without requiring an original
Yamaha chip. This firmware also lets the MSX show its own picture and the V9990 picture
on the same HDMI monitor.

## Why we're building this cartridge

The original Sunrise **GFX9000** cartridge gave the MSX a second graphics chip, the Yamaha
V9990. The **Video9000** add-on brought the two pictures together: an MSX program could
switch between them, blend them, or place V9990 graphics over the MSX picture.

Original V9990 chips are no longer readily available on the market. We are building
NEO9990 so that getting V9990 graphics on a real MSX does not depend on finding one. We
want more people to be able to play existing V9990 games and more MSX developers to have
hardware they can use to make and test new games based on the cool V9990 graphics.

## How it works

The [Waveshare Core2350B cartridge hardware](core2350b-hardware.md) emulates the V9990 on
ports 60h-6Fh. It also listens to writes to the MSX's built-in video display processor
(VDP) on ports 98h-9Bh, without driving the bus for those ports. The firmware uses those
writes to reconstruct the MSX picture. This copy is called the **shadow**.

The firmware combines the two pictures digitally and sends the result over HDMI, without
analogue genlock or an RGB switch. When the V9990 is drawn on top, its transparent pixels
let the MSX picture show through. MSX programs can switch or combine the pictures using
the [Video9000 control port](#video9000-control-port-pf), within the [limits](#limits) below.

## Build and use

Build with `make` in the [superimpose firmware source folder](../software/core2350b/superimpose/).
The output is `firmware/neo9990-superimpose-<version>.uf2`. This manual describes version
1.15. See the [firmware version history](../software/core2350b/superimpose/docs/log.md) for changes.

- To switch pictures without a computer terminal, use the [BOOTSEL button](#bootsel-button).
- To change settings from a PC, [connect to the USB console](#connecting) and see
  [everyday commands](#everyday-commands) or [typical uses](#typical-uses).


## Shadows and views

| Shadow | Host VDP | Port range | Notes |
| --- | --- | --- | --- |
| 9918 | TMS9918 (MSX1) | 98h-9Bh | 16 KiB VRAM, 256 x 192 |
| MSX2 | V9938 / V9958 (MSX2, MSX2+) | 98h-9Bh | 256 KiB window in PSRAM, raster changes replayed per line |

Both shadows are fed all the time. `host auto` shows the MSX2 shadow once the host writes
port 9Ah or 9Bh (palette or register pointer, which only an MSX2 uses) and goes back to the
9918 shadow when the host resets.

The firmware combines the pictures one line at a time. The V9990 can mark individual
pixels as transparent with the **YS** bit. Whether those pixels let the MSX picture show
through depends on the view and, in `auto`, the V9990's YSE setting (see below).

Use the `view` command to choose what the monitor shows, or leave it at `auto` (the
default) to let MSX software choose through the
[Video9000 control port](#video9000-control-port-pf).

| View | What the monitor shows |
| --- | --- |
| `auto` | follows the Video9000 control port P#F and R#8 YSE, see below (default) |
| `ys` | V9990 over the MSX picture. YS pixels and a V9990 display that is off are transparent, regardless of R#8 YSE |
| `black` | as `ys`, and pure black V9990 dots are transparent too |
| `v9990` | the V9990 only; the host VDP is not drawn (YS dots are black) |
| `msx` | the host VDP shadow only (the 9918 or the MSX2 one, whichever `host` selects); the V9990 is not drawn |
| `blend` | the V9990 and the host VDP at 50% each; where the V9990 is transparent (YS dots, picture off) the host VDP alone |

`ys`, `black`, `v9990`, `msx` and `blend` are fixed choices: the MSX program cannot change
them, and the control port is only read again when you go back to `auto`.

## Video9000 control port (P#F)

In `auto` view, MSX software chooses what to display by writing to **port 6Fh**, also
called **P#F**. The firmware follows the original Video9000's picture-switching controls
(see chapter 5 of the [Video9000 user manual](http://map.grauw.nl/resources/video/v9manual.pdf)).

```
bit   7   6   5   4    3     2   1     0
      0   S1  S0  GEN  TRAN  0   YMIX  YM
```

| Bit | Name | Implemented | Effect |
| --- | --- | --- | --- |
| 4 | GEN | yes | 0 = the V9990 picture only (same as `view v9990`). 1 = superimpose, TRAN decides |
| 3 | TRAN | yes | with GEN = 1: 1 = the V9990 over the MSX picture, 0 = the MSX picture only (V9990 completely transparent) |
| 1 | YMIX | yes | with GEN = 1 and TRAN = 1: the two pictures are blended 50/50 (same as `view blend`) |
| 0 | YM | no | half-tone mode: ignored |
| 6, 5 | S1, S0 | no | video source select (RGB, CVBS, S-VHS): ignored, the picture under the V9990 is always the host VDP shadow |

| `OUT &H6F,` | GEN | TRAN | YMIX | Monitor shows |
| --- | --- | --- | --- | --- |
| `&H00` | 0 | 0 | 0 | the V9990 only |
| `&H10` | 1 | 0 | 0 | the MSX picture only |
| `&H18` | 1 | 1 | 0 | the V9990 over the MSX picture (the default) |
| `&H1A` | 1 | 1 | 1 | the V9990 and the MSX picture blended |

(Values with S1/S0 set, such as `&H5A`, behave like the same value without them.)

The port is **write only** and survives a V9990 software reset (P#7 SRS), as the Video9000
does not reset with the V9990. A bus `/RESET` sets it to `&H18`. The real Video9000 starts
with `&H10` (MSX picture only) after a hardware reset; this firmware starts with `&H18`
instead, because a plain GFX9000 program never writes P#F and would otherwise stay hidden
behind the MSX picture.

In the superimpose cases (`&H18`, `&H1A`) the V9990 is transparent where a dot has its **YS**
bit set, as long as the **YS enable** bit, R#8 bit 5 (YSE), is 1:

- In a 16-bit direct colour (BD16) picture YS is bit 15 of the dot.
- In a palette picture YS is bit 7 of the red value of the palette entry (P#1 writes).
- With R#8 YSE = 0 the V9990 is opaque: its YS bits are ignored and the YS dots show
  their own colour, as on the real chip.
- With the display off or in standby, the MSX picture shows through at boot and
  whenever software has explicitly selected superimpose through P#F.

Since v1.14, games that leave P#F at its reset default can briefly turn off the
V9990 display to redraw a room without exposing the MSX picture. In `view auto`,
after an opaque V9990 frame (YSE = 0), clearing DISP keeps the output black for
60 idle output frames (about one second). VRAM writes and command activity
restart this interval during a redraw. The V9990 picture returns as soon as
DISP is set. If DISP stays clear past the idle interval, the MSX picture
returns. Use `view v9990` to keep the host hidden indefinitely. Standby, YSE
and explicit P#F writes (including `v9k 18`) bypass the delay. A bus reset
restores the automatic behaviour.

The `view` command overrides all of this. `v9k` shows the port, see
[`v9k [hex]`](#v9k-hex).

Example from the Video9000 manual, in MSX-BASIC, to superimpose a GFX9000 program on the MSX
screen and later go back to the MSX picture:

```
OUT &H6F,&H18            : REM V9990 over the MSX picture
OUT &H64,&H08            : REM select V9990 register 8
OUT &H63,INP(&H63) OR &H20 : REM YSE = 1, YS bits make dots transparent
OUT &H6F,&H10            : REM the MSX picture only
```

### Testing the control port

Reset the MSX after flashing, then try these MSX-BASIC commands. With no V9990 program
running its display is off, so `&H18` and `&H1A` look like the MSX picture and only `&H00`
turns the monitor black.

Switch the picture through port 6Fh:

```
OUT &H6F,&H10    : REM MSX picture only
OUT &H6F,&H18    : REM V9990 over the MSX picture (default)
OUT &H6F,&H00    : REM V9990 only (black if the V9990 display is off)
OUT &H6F,&H1A    : REM both pictures blended 50/50
OUT &H6F,&H18    : REM back to normal
```

Turn the V9990 display on (R#8 bit 7, DISP). The V9990 is not set up, so the result is a
mostly black or garbled picture; a game or demo gives a better test:

```
OUT &H64,&H08                  : REM select V9990 register 8
OUT &H63,INP(&H63) OR &H80     : REM DISP on, YSE still 0
OUT &H6F,&H18
```

Switch the YS enable bit (R#8 bit 5). A difference is only visible with a V9990 program
that has YS (transparent) dots:

```
OUT &H64,&H08
OUT &H63,INP(&H63) OR &H20     : REM YSE = 1, YS dots transparent
OUT &H63,INP(&H63) AND &HDF    : REM YSE = 0, YS dots show their colour
```

Check from the USB console, which needs no MSX software:

```
v9k              : shows P#F, YSE and what is on screen
v9k 10           : same as OUT &H6F,&H10
v9k 1A
v9k 18
view msx         : a fixed view overrides the port
view auto        : back to following the port
```

After an `OUT &H6F,&H10` from BASIC, `v9k` should print
`Video9000 P#F 10: ... view auto (shows msx)`. That proves the MSX write reached the
cartridge.

The most useful test is a GFX9000 game or demo that is known to work: start it, then run
`OUT &H6F,&H10` and `OUT &H6F,&H18` from BASIC. If the program has already left BASIC, use
`v9k 10` and `v9k 18` from the console instead.

### Testing a B1 overlay on The Goonies

With the MSX game running and the V9990 idle, use the
[overlay test instructions](../software/core2350b/superimpose/tests/README.md#the-goonies-with-a-b1-overlay)
to draw four bars above the score and two patches near the lower left.
The [USB console writes](../software/core2350b/superimpose/tests/overlay.txt)
can run alongside the game. The equivalent [MSX BASIC program](../software/core2350b/superimpose/tests/overlay.bas)
draws the same pattern from BASIC. Both replace the V9990 bitmap and palette entries 0 through 5.

## BOOTSEL button

While the firmware is running, press **BOOTSEL** (SW1, on the underside of the Core2350B
module) to switch pictures without a terminal. The button works like `view swap`: from
`msx` it switches to `v9990`; from any other view, including `auto`, it switches to `msx`.
Holding the button does not repeat the switch.

- The firmware checks the button once per frame (60 Hz) and accepts a press seen on 3 frames in a row. Each press prints `BOOTSEL: view <name>` on the USB console.
- The button does not go back to `view auto`; type `view auto` on the console for that.
- The choice is lost at the next reset, like `view`. If you want a view kept, set it with
  `view` and type `save`; the button does not save anything.
- The button is the module's flash chip select, which the firmware floats for a few
  microseconds when it reads it. This is safe because the firmware runs from RAM and nothing
  reads the flash then.
- Holding BOOTSEL while the board **powers up or is reset** still starts the USB boot
  loader (UF2 mode), as usual. Only presses while the firmware runs do the switch.
- Whether you can reach the button depends on how the board sits in its case; a push
  button on one of the spare GPIO pins would do the same job.

## Connecting

1. Connect the Core2350B USB-C port to the PC. It shows up as a serial port (COM port on
   Windows); the baud rate does not matter, 115200 is fine.
2. Open it with any terminal (the VS Code Serial Monitor, PuTTY, `picocom`, ...) with the
   DTR line on. The firmware does not echo what you type.
3. Type a command and press Enter. The line ending can be CR, LF or CRLF. If the terminal
   sends **no line ending**, the command runs by itself after 0.3 s without input.

Notes:

- A command line is at most 31 characters; leading spaces are ignored and empty lines do
  nothing.
- Commands are read once per output frame (60 Hz), so an answer can take up to about 17 ms.
- Numbers are decimal unless the command says hex.
- An unknown command prints a short usage line; `help` prints the full command list.
- Flashing the image resets the cartridge and empties the shadow. Reset the MSX after
  flashing, otherwise the shadow stays empty.

## Everyday commands

### `view [ys|black|v9990|msx|blend|auto|swap]`

Chooses what the monitor shows, see [Shadows and views](#shadows-and-views). Without an
argument it prints the current view; in `auto` it also prints what the control port
selects at the moment, for example `view auto (shows ys)`.

| Argument | Effect |
| --- | --- |
| `auto` | follow the Video9000 control port P#F and R#8 YSE (default) |
| `ys`, `black`, `v9990`, `msx`, `blend` | fix that view; the MSX program can no longer change it |
| `swap` (or `toggle`) | alternate between `msx` and `v9990`: from any other view, `auto` included, it goes to `msx` |
| `9918` | old name of `msx`, still accepted |

The view changes at the next frame. In `msx` and `v9990` the other picture is not rendered,
which also frees render time. `blend` renders both and costs the most time per line: if
`stat` reports late lines, expect some flicker in it.

```
view swap       -> view msx
view swap       -> view v9990
view auto       -> view auto (shows ys)
```

### `v9k [hex]`

Prints the Video9000 control port P#F, its decoded bits, R#8 YSE, the view, and, in `auto`,
what is shown (`shows ys`, `shows msx`, `shows v9990` or `shows blend`; `YS ignored` is
added when YSE = 0). With a hex value it writes the port first, as if the MSX had done an
`OUT &H6F,value`. The value is also reachable with `out f <value>`.

```
v9k          -> Video9000 P#F 18: GEN 1 TRAN 1 YMIX 0 YM 0 ...; view auto (shows ys)
v9k 10       -> the MSX picture only
v9k 1A       -> the two pictures blended
v9k 18       -> back to the V9990 over the MSX picture
```

### `scan [off|on|25|50|75]`

Turns scanlines on or off. Every second output line of a line-doubled picture is darkened,
which gives the look of a CRT. The number is the brightness the dark lines keep, in
percent: `75` is a light effect, `50` a medium one and `25` a strong one.

| Argument | Effect |
| --- | --- |
| `off` | no scanlines (the default, unless a saved setting says otherwise) |
| `on` | same as `50` |
| `25`, `50`, `75` | dark lines at that brightness; other numbers snap to the nearest of the three, and 0 is off |
| none | prints the current setting |

Details:

- It applies to every view, `blend` included, after the picture is composed.
- Only **line-doubled** pictures are touched: the 192/212-line MSX picture and a 212-line
  V9990 picture are drawn twice per line, so one of each pair can be dimmed. A picture
  that already uses every output line (a 424-line V9990 mode such as BD16 at 1x, or an
  interlaced picture) is left alone, because dimming it would lose picture data.
- The pairs follow the picture that is on the line: the V9990 where it is drawn, the host
  VDP elsewhere. The line below each source line is the dark one.
- It costs about 6 us on each dimmed line (the average render time went from about 15 to
  18 us on the board), which leaves the late-line count unchanged. `stat` shows it.
- On a monitor or TV that scales the 640x480 picture by a non-integer factor (480 to 1080
  lines, for example) the scanlines can turn into moire or uneven bands. They look best
  with an integer scale or a 1:1 capture.

```
scan 50      -> scanlines on: every second line of a doubled picture at 50%
scan 25      -> a stronger effect
scan off     -> scanlines off
```

### `save` and `defaults`

`save` keeps the **scanline setting** and the **view choice** (including `auto`) in the
flash, so they come back after a power cycle or reset. `defaults` erases the saved
settings and goes back to `view auto` with scanlines off.

```
scan 50
view auto
save         -> settings saved: view auto, scanlines on
defaults     -> saved settings erased; view auto, scanlines off
```

- At boot the firmware loads the saved record and prints `saved settings: view ...,
  scanlines ...`, or `no saved settings` when there is none or it is not valid. Nothing is
  written unless you type `save` or `defaults`; changing `view` or `scan` alone is lost at
  the next reset, as before.
- Only these two settings are stored. `off`, `host`, `rast`, `dbg`, `g5test` and the
  Video9000 control port are not.
- The record is 12 bytes in the **last 4 KB sector** of the flash, with a magic number,
  a version and a CRC. Reflashing the firmware with the UF2 does not touch it, so the
  settings survive an update. A blank or damaged record gives the defaults.
- While the flash is erased and written (save answered after about 80 ms on the board, the PSRAM checks included; the flash can take longer) the firmware parks core1, which runs the MSX bus engine, and the
  video output stalls. The MSX waits on the bus during that time, and writes it makes are
  queued only up to the ring size, so **save while the MSX is idle** (BASIC prompt or a
  menu), not while a game is loading or running. The picture can flicker for a moment.
- `save` checksums two 64 KB blocks of the PSRAM before and after the write and prints
  `saved, but the PSRAM check changed: reset the MSX` if they differ. Other messages:
  `not saved: the bus engine did not stop in time, try again` and `the flash does not read
  back what was written`.
- The firmware itself runs from RAM, not from the flash, so a save does not run code from
  the flash while it is being written.

### `host [auto|9918|msx2]`

Chooses which shadow is the host VDP. Prints the one in use (`host MSX2` or `host 9918`).

| Argument | Effect |
| --- | --- |
| `auto` | MSX2 after the host writes port 9Ah or 9Bh, 9918 again after the host resets (default) |
| `9918` | always the 9918 shadow |
| `msx2` | always the MSX2 shadow |

### `off <dx> <dy>`

Moves the shadow picture by `dx` dots horizontally and `dy` lines vertically (signed, in
output dots and output lines) to line it up with the V9990 picture. Prints
`9918 offset dx,dy`. The offset is not kept after a reset.

### `help`

Prints the command list and the firmware version.

## Status and diagnostics

### `snoop`

Shows what the cartridge has seen and how it draws the picture:

- **Video9000:** the control port line, as shown by `v9k`.
- **9918 shadow:** mode, registers, address and latch state; counts of VRAM, register and
  address accesses.
- **MSX2 shadow:** mode, line count, registers R#0-R#27, VRAM address, palette index and
  register pointer.
- **Rendering:** current view and offset, frames the composer gave up on, MSX2 renderer
  block fetches, and V9990 bitmap row fetch and decode times. The timing averages are
  cleared after printing.

### `stat [reset]`

Prints the bus and renderer counters. `stat reset` clears the max and average counters
after printing. The output covers:

- **core1**: loops, loops per ms, longest pass, backlog of the V9990 ring, the number of MSX
  resets seen and ordered-read timeouts. A hard fault on either core is reported with its
  PC and LR.
- **V9990**: events, per-port write/read counts, last eight events, `/INT`, `/WAIT`,
  `/BUSDIR` and `/RESET` state, status and interrupt registers, the register file, the read
  table and a histogram of R#17 writes per display line.
- **9918 snoop**: events seen (and those outside 98h-9Bh), ring backlog, per-port counts
  and the last eight snooped accesses.
- **host VDP**: which shadow is used, whether the MSX2 command engine is busy, its mode and
  R#0-R#9.
- **MSX2 shadow engine**: commands run, time spent, longest slice and command, and events
  held back while a command ran.
- **host `/INT`**: frame count and period (about 16,686 us, 59.92 Hz on an NTSC MSX2+).
- **raster log**: host frame number and period, entries logged, frames too big for the
  composer. A healthy host gives more than 1000 entries while a program runs.
- **frames, DVI and render**: output frames, late DMA interrupts and restarts, render time
  per line (average, max, late lines) against the 31.8 us budget.

After flashing, check `MSX resets` is at least 1 and `entries logged` is above 1000 to know
the MSX was reset and the shadow is filled.

### `vram`

Prints the CRC32 of each 64 KiB VRAM block: the V9990 (8 blocks), the 9918 shadow (16 KiB)
and the MSX2 shadow (4 blocks). An all-zero block gives `d7978eeb`. Use it to compare a
program with a replay of the same program on a PC.

### `out <port> <value>`

Writes a value to a V9990 port as if the MSX had done it. Both numbers are **hex**; the
port is the low nibble of the I/O address (0 = P#0 ... F = P#F, so port 60h is `0`).
Prints `P#<port> <- <value>`. Use it to poke the V9990 without a program on the MSX.

### `psram [sweep]`

Tests the PSRAM and prints its ID, the QMI timing, bad words in the first 512 KiB, and
streaming-read timings. `sweep` adds the timing sweep. **It overwrites the V9990 VRAM**
(and the MSX2 shadow's memory sits in the same PSRAM), so only run it with nothing
important on screen, then reset the MSX.

## MSX2 shadow and raster replay

The MSX2 shadow replays the register and palette changes the host made during its last
complete frame, line by line, so effects such as the MSX2+ boot logo are drawn as the real
VDP drew them. Host /INT takes priority. When it is unavailable, the firmware can
recognize a vertical interrupt handler that checks S#1 and acknowledges S#0 within
150 microseconds. It requires recent line interrupts and two consistent NTSC or PAL
intervals. It rejects polling bursts and intervening S#2 reads. The `stat` counter
`raster status-read frames` counts frames started by this fallback.

If the host masks line interrupts after a screen split, the firmware checks whether
the next /INT edge matches vertical blank. The `stat` counter `raster vertical blank relocks`
counts timing corrections. A correction can occur when a game starts. The counter
should stay steady during normal scrolling.

### `rast [us]`

Shifts the replay in time by `us` microseconds (positive = later in the host frame). Without
a number it prints the current shift. Prints whether the replay is on (it is off without
a recent complete host frame), the shift, and the number of frames replayed and live.

### `hist`

Lists the last 192 changes of R#0, R#1, R#2, R#8, R#9, R#18, R#23 and R#25 as
`frame@us R#=value`, with the time in microseconds since the start of that host frame.

### `vsnap`

Prints the GRAPHIC 5 page 0 as it was when the host switched the display off in that mode
(the end of the boot logo): the colour (0-3) of the dots at x = 120 and x = 300 for each of
the 256 lines. Prints `nothing captured yet` until that has happened.

### `vrows`

Lists the 128-byte rows of the MSX2 shadow's VRAM that hold data, as `first-last` runs (page
= row / 256), then the live R#2, R#9, R#18, R#23 and R#25.

### `vcol <byte>`

Prints runs of equal values down one byte column (0-127) of the MSX2 shadow's VRAM, rows
0-511, to find where a picture starts.

### `vmap <page>`

Draws a GRAPHIC 5 page (0 or 1) of the MSX2 shadow's VRAM as text, one character per 4 lines
by 8 dots: ` ` colour 0, `.` 1, `o` 2, `#` 3, `+` mixed.

### `vcheck`

Checks the renderer's block cache: it writes the unused top of the MSX2 shadow's VRAM and
reports how many of 64 blocks differ when read back. Expect `0 of 64 blocks`.

### `bench`

Times the MSX2 renderer on the lines of the current screen, with the block cache cold (twice)
and warm: microseconds per line, the worst line, block fetches and the time spent in them,
and the cost of `copy_line`.

### `g5test [on|off]`

Replaces the host's MSX2 picture with a synthetic GRAPHIC 5 pattern with the same geometry
as the MSX2+ logo (white rows 0, 16, ..., 176 and 191, red row 41). Use it to check the
output position and the frame timing without the MSX. `g5test off` returns to the host.

### `dbg [n]`

Sets the renderer debug flags and prints them. Bit 0 (`dbg 1`) makes the page choice ignore
SP2. `dbg 0` clears it. Without a number it prints the current value.

## Typical uses

- **Check that the cartridge sees the host**: `stat`, then look at `MSX resets`, `9918 snoop`
  events and `entries logged`.
- **Show the V9990 alone, then the MSX alone**: `view v9990`, `view msx`, or just `view swap`.
- **Let the MSX program decide** (the Video9000 way): `view auto`, then `OUT &H6F,&H10` / `&H18` / `&H00` from the MSX, or `v9k 10` / `v9k 18` / `v9k 00` from the console.
- **Line up the two pictures**: `view ys`, then `off 4 -2` and so on until they match.
- **A CRT look**: `scan 50` (or `scan 25` for stronger lines), `scan off` to remove it.
- **Chase a flicker**: `stat reset`, run the program for a while, `stat` and read the render
  average and max against the 31.8 us budget and the late-line count.
- **A wrong boot logo**: `hist` for the register timeline, `rast 100` or `rast -100` to
  shift the replay, `vsnap` and `vmap 0` to see what the shadow VRAM holds.

## Limits

- The console is read once per frame; keep one command per line.
- There is no PAL (50 Hz) timing: the HDMI output is fixed at 60 Hz.
- The MSX2 shadow's VRAM is a 256 KiB window and does not wrap at 128 KiB.
- The shadow is not locked to the host's frame phase (output is 60.00 Hz, the host about
  59.92 Hz).
- Video9000: the YM (half-tone) bit and the source select bits S1, S0 are ignored, there is
  no genlock to an external signal, and the P#F port cannot be read back by the MSX.
  Superimposing works at the fixed 60 Hz output, not at 50 Hz.
