# V9990 software tested on the NEO9990

Software that has been run on the Core2350B board with a real MSX, and how it behaved. Add a row for every title you try, including the ones that fail.

**Result** is one of:

| Result | Meaning |
| --- | --- |
| Tested | Runs correctly, as far as tested |
| Partial | Runs, with problems listed in the notes |
| Failed | Does not run correctly |
| Not tested | Listed for later |

## Test setup

Record the setup once here, and note any row that differs from it.

| Item | Value |
| --- | --- |
| Board | NEO9990 Core2350B, rev 1.0 |
| Firmware | V9990 v1.01 (see the [software log](../software/core2350b/docs/log.md)) |
| MSX | |
| Moonsound / other cartridges | |
| Display | HDMI/DVI |

## Software

| Title | Type | Result | Firmware | Date | Notes |
| --- | --- | --- | --- | --- | --- |
| Barbarian - Psygnosis (1987)(MSX Port by DiHalt Sudio)(V9990) | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| Battle Bomber (Bit Boyz, 1996) | Game, MSX-DOS 2 | Tested | v1.01 | 2026-12-10 | Title, loading screen and the selection menu show and can be navigated. With v1.00 the menu did not appear: the bus code mistook port reads for writes, fixed in v1.01. |
| Chase H.Q. - TAITO (1988) [V9990 by DiHaltStudio] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| Chibi Akumas - Episode 1: Invasion | Game | Tested | v1.01 | 2026-12-10 | Works fine. |
| Codename INTRUDER - Bitvision (2018) [Requires V9990] [original] [4196] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| Combat School v1.0 - Konami (1987)[MSX Port by DiHalt Studio][V9990] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| Dreams Puzzle | Game | Tested | v1.02 | 2026-12-13 | Works, no flicker. Audio is MSX-MUSIC/FMPAC. Also works fine when emulated by the PicoVerse. The flicker in v1.01 was fixed in v1.02. |
| Eggbert | Game | Tested | v1.01 | 2026-12-10 | Works fine. Tested with MSX-MUSIC/FMPAC emulated by the PicoVerse 2350. The MSX-AUDIO audio profile is not detected by the game. |
| Freddy Hardest v1.0 - Dinamic Softwate (1987)[MSX Port by DiHalt Studio][V9990 & OPL4] | Game | Tested | v1.01 | 2026-12-10 | Working OK. The OPL4 audio, emulated with the OPL4 audio profile on the PicoVerse 2350, also works OK. |
| Galaga (Namco, 1981) [V9990 by Ricbit] | Game | Tested | v1.01 | 2026-12-10 | Working OK.|
| Galaga v2 - Namco (1981)[V9990 by Ricbit]| Game | Tested | v1.01 | 2026-12-10 | Working OK.|
| Ghosts'n Goblins (ASM) | Game | Tested | v1.01 | 2026-12-10 | Tested on an MSX2. Also works on an MSX1. |
| KAI Magazine Life on Earth | Game | Failed | v1.01 | 2026-12-10 | Black screen. |
| Mad Mix 2 - Enhanced (1990) Topo Soft [Enhancement by DiHalt-Guantxip - Needs V9990 - v1.0] [AI] [12246] | Game | Tested | v1.02 | 2026-12-13 | Works, no flicker. The flicker in v1.01 was fixed in v1.02 (faster 16bpp rendering). |
| Mortal Kombat (by Bokor) - Beta | Game | Tested | v1.01 | 2026-12-10 | Works (beta version). |
| Mr Balloon V9990 version - Mapax (2023) | Game | Tested | v1.01 | 2026-12-10 | Works fine, with MSX-MUSIC/FMPAC audio as well. |
| MSX in a Row - Mapax (2019) (Fixed) (V9990) | Game | Tested | v1.02 | 2026-12-12 | Splash screen and menu are stable (16bpp, 424 lines). Flicker and artifacts in v1.01 were caused by slow 16bpp rendering, fixed in v1.02. Audio is FMPAC. |
| Neon Revenant -V9990 v1.2 - Kanon AI (2026)[WIP] | Game | Failed | v1.01 | 2026-12-10 | Black screen on the V9990 monitor. The game does not run. |
| Pinball Dreams Build 144 - Digital Illusions (1992)[MSX Port by Maggoo][OPL4 & V9990] | Game | Partial | v1.01 | 2026-12-10 | Works, with minor flickering. The ROM is ASCII16 and had been detected as ASCII8. The OPL4 emulated by the PicoVerse also works OK. |
| Prince of Persia - Brøderbund (1989) [MSX Port by Carlos Bokor] [V9990] [V9990 - RGB Color Scheme v201026] | Game | Tested | v1.01 | 2026-12-10 | Tested on an MSX2 only. |
| The Secret Of Monkey Island - Lucas Arts (1990)(MSX Version by Maggoo v06112026)[V9990] | Game | Failed | v1.01 | 2026-12-10 | Loads and shows the Lucasfilm Games splash screen, then freezes. |
| Shao-Lin's Road v1.0.0 - Konami (1985)[V9990 by DiHaltStudio] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| Soccer League - Fausto Pracek (2026)[MSXdev2025)[V9990 Required] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |
| V9990 Flying Logos (2025) Edd Biddulph [Needs GFX9000] [Original] [9484] | Demo | Tested | v1.01 | 2026-12-10 | Working OK. |
| Xybots v1.01 DiHalt Studio (1989)[V9990] | Game | Tested | v1.01 | 2026-12-10 | Working OK. |