# NEO9990 Core2350B cartridge case

For board revision 1.0 (`../1.0`).

| File | Part | Size (mm) |
| --- | --- | --- |
| `NEO9990_Core2350B_1.0_front.stl` | Front shell (front label side) | 109 x 69.4 x 13.8 |
| `NEO9990_Core2350B_1.0_back.stl` | Back shell (screws and BOOTSEL hole) | 109 x 69.4 x 8.4 |
| `NEO9990_Core2350B_1.0_button.stl` | BOOTSEL button | 7 dia. x 4.1 |

## Printing

- The STL files are already in printing position: shells with the outer face on the bed, button with the flange on the bed.
- Suggested: 0.2 mm layers (0.12 mm for the button), 3 perimeters. PETG copes better than PLA with the heat of an MSX slot.

## Assembly

1. Put the button in the BOOTSEL hole of the back shell, flange inside.
2. Place the board on the front shell posts, components facing up.
3. Close the back shell and fit two countersunk screws (M3 x 12 self-tapping; the pilot holes are 2.5 mm).

The button rests on a 4.3 mm high switch (TL3301 footprint). With a different switch height, change `SWITCH_TOP_Z` in `build_case.py`.

## Top label

The label recess on the top edge is 88 x 13 mm. Measured from the left edge of an 87 x 13 mm label (read with the front shell facing up), the connectors are at about:

| Connector | From left (mm) | From top (mm) |
| --- | --- | --- |
| USB-C | 38 to 48 | 7 to 10.5 |
| HDMI | 52 to 68 | 7 to 13 |

## Credits and license

The shells are adapted from `Cartouche_MSX_V2_FLAT_PICOVERSE_2350_1.0_A.obj` and `_B.obj`, the case shipped with [PicoVerse 2350](https://github.com/cristianoag/msx-picoverse-public), copyright Ludovic Avot. Changes: HDMI opening and plug notch in place of the micro-SD slot, audio jack hole closed, board tab reliefs, BOOTSEL hole moved, new button.

The msx-picoverse repository that ships the original model is [CC BY-NC-SA 4.0](../../../LICENSE.txt), the same license as this project, but it states no separate terms from the model's author. 
