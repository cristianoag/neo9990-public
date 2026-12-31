# Superimpose regression checks

Run these commands in PowerShell from `software/core2350b/superimpose`. Use GCC on PATH and Python with the packages below.

```powershell
python -m pip install pyserial numpy opencv-python
./tests/host.ps1
```

The host suite builds and runs BD16 and palette YS, G5/G6, SCREEN 2 pattern, blanking IRQ and B1 overlay checks. It compares the console and BASIC writes, replays the pattern and checks 636 composed lines against a scalar reference. It also tests the video detector against a partial stale row, camera noise, movement and blank input. It needs no board.

## Yume Penguin Monogatari on MSX2

Use the SCC port in SCREEN 5 with automatic view and 75% scanlines.
Play through the first stage until the mountain comes into view. Watch for
a black rectangle in the clouds at the upper right. The timer and gauge
should stay fixed at the bottom as the playfield scrolls. Leave `rast` at 0.

```powershell
python tests/timing.py COM3 --seconds 12
python tests/yume.py --device 0 --frames 300
```

Repeat after returning to the title and starting another game. Run the
camera test with white clouds across the top, before the tree appears.
It requires at least 60 bright sky frames and checks for a black patch
at the right edge. Use `--load` to replay a grayscale capture from `flicker.py`.

Expect zero skipped and late lines. Check `hist` after the timing sample.
The change to R#23 = 0Ch belongs near the end of the frame and the return
to 04h belongs in vertical blank. The host suite checks the interrupt
selection in `raster_sync.c` and both starting pages across the page
boundary in `g4.c`. It compares pixels with v1.14 and counts cache misses.

## Gradius / Nemesis Wavegame on MSX2

Run the opening through player selection. Check that the menu stays visible
below the logo. During gameplay check that the power meter stays at the bottom
and no black band crosses the ship or scenery. Wait for solid terrain above
and below the ship before starting the timing test. The empty star field alone
can pass even when the terrain flickers.

```powershell
python tests/timing.py COM3 --seconds 12
```

Expect zero skips and late lines. Outside the measurement, check `rast` for
active replay and `stat` for advancing status-read frames if host /INT is absent.
The host suite tests the two interrupt handlers in `raster_sync.c`. In `g3.c`
it checks both scrolling pages against pre-change pixel hashes and allows
one active block fetch for the switch to the footer.

## MMP.COM on MSX2

Run MMP.COM and leave the 80-column player screen visible. In the USB console,
check `snoop` for MSX2 mode 8 (TEXT2), 212 lines, R#12 = E1h and R#13 = 10h.
Close the terminal, then run the following commands with the V9990 display
off and automatic view selected.

```powershell
python tests/timing.py COM3 --seconds 12
python tests/flicker.py --device 0 --frames 330 --save build/mmp.npy --roi 216 28 216 16
python tests/flicker.py --load build/mmp.npy --roi 174 80 380 83
```

These regions cover the title and channel panel while the player is idle.
During playback use a stationary label instead of the changing channel data.
Keep an eye on the highlighted characters as well. They should retain their
alternate colours. The host suite runs `text2.c` to compare both blink phases
against the scalar renderer, including transitions to and from 40-column text.
It also checks that MMP's tables fit in the cache without active-display fetches.

## P2 graphics editor

Use the editor screen with the Block menu and Main Functions panel open. Check `snoop` for automatic YS with YS ignored and `stat` for R#6 = 55h, R#7 = 00h and R#8 = 82h. Allow the console to finish printing. Keep the pointer away from the test regions.

```powershell
python tests/timing.py COM3 --seconds 12 --opaque
python tests/flicker.py --roi 66 28 508 38 --frames 300 --save build/editor.npy
python tests/flicker.py --roi 360 255 190 182 --load build/editor.npy
```

Repeat at 75% scanline brightness and with scanlines off. The host suite also runs `p2.c` against a pixel-by-pixel reference for tile boundaries, scrolling, palette selection and sprite priority. Check the Ghosts 'n Goblins and B1 overlay cases below before release.

## The Goonies with a B1 overlay

Start The Goonies on the MSX and enter gameplay. Use an idle V9990. The following writes replace its B1 bitmap and palette entries 0 through 5. They leave the host VDP alone. Close other serial terminals first.

```powershell
python tests/overlay.py COM3
python tests/timing.py COM3 --seconds 8
python tests/flicker.py --roi 80 49 144 30 --frames 150 --save build/score.npy
```

[overlay.txt](overlay.txt) contains the exact hexadecimal USB console commands. The script selects `view auto`, sends each line, checks its acknowledgement and pauses after each rectangle fill. [overlay.bas](overlay.bas) contains equivalent MSX BASIC OUTs for a standalone test from BASIC. It waits for the command engine after each fill. Use the USB script to keep a cartridge game running.

The pattern uses B1 at 256 × 212 with four bits per pixel. Palette entry 0 has the YS bit set. R#8 = E0h enables display and YS with cursors disabled. Port 6Fh = 18h selects the overlay. Four bars should appear above the score. Two patches share a cyan frame near the lower left. In the first room, compare the left patch against the red floor.

| USB console command | Expected picture |
| --- | --- |
| `view ys` | Game visible through YS dots, black and white patches opaque |
| `view black` | Floor visible through the black patch, white patch opaque |
| `view blend` | Colored bars and patches mixed with the host, YS dots show the host unchanged |
| `view msx` | Game alone |
| `view v9990` | Test pattern alone |
| `view auto` | Follow port 6Fh again |

In auto view use `v9k 10` to hide the overlay and `v9k 18` to show it again. To turn off the V9990 display after testing, send `out 4 08` then `out 3 00`. This does not restore previous VRAM contents. No settings are saved.

## Ghosts 'n Goblins on the board

1. Run firmware with the `timing` command. Close other serial terminals and video viewers. Use `view auto` and `scan 75` on the board. Before measuring, check `snoop` for YS ignored. Let the console finish printing.
2. Start the first graveyard stage. Stay near the initial position with the hillside visible on the left. Fire to exercise the sprite rows. Avoid scrolling, dying or changing scenes during a sample.
3. Run each command during gameplay, restarting the scene as needed. Use the DirectShow index of USB Video if it differs from 0.

```powershell
python tests/timing.py COM3 --seconds 8 --opaque
python tests/flicker.py --device 0 --frames 150 --save build/graveyard.npy
python tests/flicker.py --load build/graveyard.npy
```

The scripts leave settings alone. Repeat with scanlines off and at 25%, 50% and 75%. For host and overlay coverage, also run the timing check **without** `--opaque` in MSX view and with a known transparent B1 overlay in YS, black and blend views. Check that the host is visible where expected, that the MSX status text is stable, and that display-off transitions reveal the host. Restore the initial view and scan level after testing.

### Interpreting timing

`timing` reports cumulative frames, output lines, render microseconds, skipped lines, normal compositions finishing at or after their scan line, incomplete frames, late DMA interrupts, DMA restarts, shadow lines rendered, then the current scan percentage. The test subtracts two snapshots. Avoid other console traffic, especially `stat` and `stat reset`, during the sample. Long USB reports can stall composition.

Expect zero timing faults. A late finish indicates reduced margin and may affect only part of a row. The check does not measure pixels or scroll redraw completion. Use `--opaque` only during uninterrupted opaque output. Menus, fades or a disabled V9990 display can legitimately render the host.

### Interpreting video

The default region is `--roi 65 300 60 120` (x, y, width, height on a 640 by 480 frame). Use a detailed stationary background crossing the affected rows. A stale DMA slot can briefly show pixels from four rows above. The detector compares each row with frames two samples before and after, looking for a large change that matches the earlier row better. It skips low-detail regions and large movements. At least 30 eligible frames and zero suspects are required. Inspect flagged frames for sprites or scrolling. A pass covers the sampled region and this specific artifact only. Capture hardware can miss individual DVI frames.

## Board measurements on 2026-12-27

These samples were taken on successive development builds at 75% scanline brightness. The release image was rebuilt with the v1.11 version string.

| Case | Result |
| --- | --- |
| Paint 9000, P2, R#6 = 55h | The previous build skipped 62,455 lines in 12 seconds. On v1.11-p2, all 346,080 lines finished on time at 13.72 microseconds per line. The menu and Main Functions panel stayed stable across 334 USB frames. |
| The Goonies, automatic YS, B1 BP4 overlay | On v1.11-overlay2, all 157,440 lines finished on time during gameplay. The detector flagged none of 146 eligible score frames. A separate startup sample recorded one late finish. |

The B1 optimization requires a 256-dot image, transparent palette entry zero and border, disabled cursors, no horizontal scroll or display adjustment and a common host row for the pair. P2 fine scrolling retains the general tile loop. Output hashes matched the previous renderer across 20,000 randomized lines each in P1 and P2.

For equal 100-frame windows at the end of three USB recordings of the graveyard, the detector flagged 27 of 71 eligible frames on v1.10, 0 of 30 after suppressing wasted shadow work, and 0 of 36 after the direct output change. These samples cover different gameplay movements. The final board test at 75% scanline brightness measured 481 frames, 230,880 output lines, 21.46 microseconds per line, zero shadow renders and zero timing faults. The original firmware lacks the short timing command, so its full console statistics are not directly comparable.
