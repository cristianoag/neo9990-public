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

| Item | Value |
| --- | --- |
| Board | NEO9990 Core2350B, rev 1.0 |
| Firmware | V9990 v1.01+, Superimpose v1.06+ |
| MSX | Sharp Hotbit HB-8000, MSX2+ FS-A1FX, TRHMSX FPGA MSX++, MSX TurboR FS-A1GT|
| Moonsound / other cartridges | PicoVerse 2350 |
| Display | HDMI/DVI |

## Software

| Title | Type | Minimal Compatibility |  Mapper | Audio | Result | Firmware | Date | Notes | Link |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Another World (2025) Edd Biddulph [Remake for V9990 and OPL4] | Game | TurboR | ASCII16-X | OPL4 (YMF278B) | Tested | v1.02 | 2026-12-13 | Working OK. | https://download.file-hunter.com/Games/MSX%20Turbo-R/ROM/Another%20World%20(2025)%20Edd%20Biddulph%20[Remake%20for%20V9990%20and%20OPL4]%20[Build%202].zip|
| Attack of the Petscii Robots v1.2 | Game | MSX1 | ASCII8 | OPL4 (YMF278B) | Tested | v1.06 superimpose | 2026-12-19 | Working OK. | https://www.msxdev.org/2023/09/19/msxdev23-18-attack-of-the-petscii-robots/|
| Barbarian - Psygnosis (1987)(MSX Port by DiHalt Sudio)(V9990) | Game | MSX1 | ASCII16 | PSG | Tested | v1.01 | 2026-12-10 | Working OK. | https://github.com/DiHaltStudio/barbarian-psygnosis-v9990 |
| Battle Bomber (Bit Boyz, 1996) | Game | MSX1 | Disk | OPL4 (YMF278B) |  Tested | v1.01 | 2026-12-10 | Only FX, no music. Working OK. | https://www.msx.org/downloads/games/puzzle/battle-bomber-10 |
| Calculus Demo (1997)(Compjoetania) | Demo | MSX2 | Disk | MSX-AUDIO | Tested | v1.11 superimpose | 2026-12-27 | Working OK. | https://www.planetemu.net/en/rom/msx-msx2-various-dsk/calculus-demo-1997-compjoetania |
| Chase H.Q. - TAITO (1988) [V9990 by DiHaltStudio] | Game | MSX2 | ASCII16 | PSG| Tested | v1.01 | 2026-12-10 | Working OK. | https://github.com/DiHaltStudio/chasehq-v9990|
| Chibi Akumas - Episode 1: Invasion | Game | MSX1 | Disk | PSG | Tested | v1.01 | 2026-12-10 | Working OK. | https://www.chibiakumas.com/games/ |
| City Bomber Konami 1987 by DiHalt Studio [V9990] | Game | MSX1 | ASCII16 | OPL4 (YMF278B)  | Tested | v1.08 superimpose | 2026-12-26 | Working OK.  | https://github.com/DiHaltStudio/citybomber-v9990 |
| Codename INTRUDER - Bitvision (2018) [Requires V9990] [original] [4196] | Game | MSX1 | ASCII16 | PSG, SCC| Tested | v1.01 | 2026-12-10 | Working OK. This game uses the two screens for gameplay. | https://download.file-hunter.com/Games/MSX1/ROM/Codename%20INTRUDER%20-%20Bitvision%20(2018)%20[Requires%20V9990]%20[original]%20[4196].zip |
| Combat School v1.0 - Konami (1987)[MSX Port by DiHalt Studio][V9990] | Game | MSX1 | ASCII16 | PSG | Tested | v1.01 | 2026-12-10 | Working OK. | https://github.com/DiHaltStudio/combat-school-v9990 |
| Commando - Capcom (1985) [V9990 by DiHaltStudio] | Game | TurboR | ASCII16 | OPL4 (YMF278B) | Tested | v1.08 superimpose | 2026-12-26 | Working OK. | https://github.com/DiHaltStudio/commando-v9990 |
| Cycling Pro - MSX Club Tridentum (2026) | Game | MSX1 | PLA-16 | PSG | Tested | v1.10 superimpose | 2026-12-26 | Working OK. | https://download.file-hunter.com/Games/MSX%20Turbo-R/ROM/Cycling%20Pro%20-%20MSX%20Club%20Tridentum%20(2026)[V9990].zip |
| Dragon Spirit (2026) (Namco)(en)[TurboR-V9990-OPL4] | Game | TurboR | ASCII16-X | OPL4 (YMF278B) | Tested | v1.11 superimpose | 2026-12-27 | Working OK. | https://download.file-hunter.com/Games/MSX%20Turbo-R/ROM/Dragon%20Spirit%20(2026)(Namco)(en)[TurboR-V9990-OPL4-ASCII16-X].zip|
| Dreams Puzzle | Game | MSX1 | ASCII16  | MSX-MUSIC/FMPAC (YM2413) | Tested | v1.02 | 2026-12-13 | Working OK. | https://www.msxdev.org/2018/07/26/msxdev18-5th-entry-dreams-puzzle/ |
| Eggbert | Game | MSX1 | Disk | MSX-MUSIC/FMPAC (YM2413), MSX-AUDIO | Tested | v1.01 | 2026-12-10 | Working OK. | https://download.file-hunter.com/Games/MSX2/DSK/Eggbert%20(1994)(Fony)[V9990%20Version).zip |
| Eye of the Beholder - Westwood Associates / SSI 1991 (MSX Port by DiHalt Studio) [V9990] | Game | MSX1 | Disk | OPL4 (YMF278B) | Tested | v1.08 superimpose | 2026-12-26 | Working OK. Requires 512KB of mapped RAM + MSX mouse (Retrolink USB works fine). | https://github.com/DiHaltStudio/eyeofthebeholder-msx2-v9990 |
| FIFA 2026 - EA Sports (2026)[V9990] | Game | TurboR | ASCII16-X | OPL4 (YMF278B) | Tested | v1.11 superimpose | 2026-12-27 | Working OK. | https://download.file-hunter.com/Games/MSX%20Turbo-R/ROM/FIFA%202026%20-%20EA%20Sports%20(2026)[V9990].zip|
| Freddy Hardest v1.0 - Dinamic Softwate (1987)[MSX Port by DiHalt Studio][V9990 & OPL4] | Game | MSX1 | ASCII16 | OPL4 (YMF278B) |  Tested | v1.01 | 2026-12-10 | Working OK.  | https://download.file-hunter.com/Games/MSX1/ROM/Freddy%20Hardest%20v1.0%20-%20Dinamic%20Softwate%20(1987)[MSX%20Port%20by%20DiHalt%20Studio][V9990%20&%20OPL4].zip | 
| Galaga (Namco, 1981) [V9990 by Ricbit] | Game | MSX1 | PLA-32 | PSG | Tested | v1.07 superimpose | 2026-12-10 | Working OK.  | https://download.file-hunter.com/Games/MSX1/ROM/Galaga%20-%20Namco%20(1981)[V9990%20by%20Ricbit].zip |
| Galaga v2 - Namco (1981)[V9990 by Ricbit]| Game | MSX1 | PLA-32 | PSG | Tested | v1.07 superimpose | 2026-12-10 | Working OK.  | https://download.file-hunter.com/Games/MSX1/ROM/Galaga%20v2%20-%20Namco%20(1981)[V9990%20by%20Ricbit].zip |
| GFX-AGE 0.99 | Image Editor| MSX2 | Disk | N/A | Tested | v1.11 superimpose | 2026-12-27 | Working OK. | https://msxhub.com/GFXAGE |
| Ghosts'n Goblins (ASM) | Game | MSX1 | Konami SCC | SCC | Tested | v1.01 | 2026-12-10 | Working OK. | Commercial - https://asm-msx.blogspot.com/ | 
| Hi-Spec Snowfall | Demo | MSX2 | Disk | N/A|Tested|v1.11 superimpose|2026-12-27|Working OK.|http://www.tni.nl/products/hispecsnowfall.html|
| KAI Magazine Life on Earth | Game | MSX2 | Konami SCC | OPL4 (YMF278B), MSX-MUSIC |  Tested | v1.08 superimpose | 2026-12-22 | Working OK. | Commercial - https://kai-magazine-software.fwscart.com/ |
| Losaben Aken - V9990 Demo - ASM Team[6164]| Demo | TurboR | Konami SCC | N/A | Tested | v1.11 superimpose | 2026-12-27 | Working OK. No sound.| https://download.file-hunter.com/Games/MSX2/ROM/Losaben%20Aken%20-%20V9990%20Demo%20-%20ASM%20Team%20()%20[6164].zip|
| Mad Mix 2 - Enhanced (1990) Topo Soft [Enhancement by DiHalt-Guantxip - Needs V9990 - v1.0] [AI] [12246] | Game | MSX1 | ASCII16 | PSG | Tested | v1.02 | 2026-12-13 | Working OK. | https://github.com/DiHaltStudio/madmix2-v9990 |
| Mortal Kombat (by Bokor) - Beta | Game | MSX1 | Konami SCC | SCC | Tested | v1.01 | 2026-12-10 | Works (beta version). | Not released yet | 
| Mr Balloon V9990 version - Mapax (2023) | Game | MSX1 | ASCII16 | MSX-MUSIC/FMPAC (YM2413) | Tested | v1.01 | 2026-12-10 | Working OK. | http://msxbanzai.tni.nl/compo/2014/entries.html |
| MSX in a Row - Mapax (2019) (Fixed) (V9990) | Game | MSX1 | ASCII16 | MSX-MUSIC/FMPAC (YM2413) | Tested | v1.02 | 2026-12-12 | Working OK.  | https://download.file-hunter.com/Games/MSX1/ROM/MSX%20in%20a%20Row%20-%20Mapax%20(2019)%20(Fixed)%20(V9990).zip|
| Neon Revenant -V9990 v1.4 - Kanon AI (2026) | Game | TurboR | ASCII8 | MSX-MUSIC/FMPAC (YM2413) | Tested | v1.09 superimpose | 2026-12-26 | Working OK. | https://github.com/kanon-ai/NEON_REVENANT |
| Not 2D (2017 N.I) | Demo | MSX2|Disk|MSX-MUSIC/FMPAC (YM2413)|Tested|v1.11 superimpose|2026-12-27|Working OK.|[not 2d (2017 N.I)](http://ni.10-59.com/zip/not2d_src.zip)| 
| Outrun (Sega / Pony Canyon, 1988) for MSX turbo R and V9990 - v1.4 (Port by Livio Volpi) | Game | TurboR| ASCII8 | OPL4 (YMF278B) / MSX-MUSIC/FMPAC (YM2413)| Tested | v1.11 superimpose| 2026-12-27 | Heavy flicking, only MSX-MUSIC| [Facebook](https://www.facebook.com/download/2168795790416509/OutRun_V9990_v1.4_patch.zip?av=100001992079352&eav=AfnwtQ6snNPDqhX7CZpS9BTIiIhwYhfxGnE02MwaCkRIQywYzErpglSKciIf&paipv=0&ext=1799010208&hash=Ac0GrtGvA3p1H-hV2Yvu8JsZDBs&__cft__[0]=AZhqrOy5_gbk09wxmPg6PlDdFXZGlhUbGXPHNp66RVFmhv9AysEbza6xlEOGtAavrFJkFOsLLpERW5da4TVxNFwVGoWBePOwE9saTTE8no_x9Tos0Yxt1NV_A6Bj87I6coh_De4ij0R5i2-ayOdZTkd6U47TVN-g_Zv1yTc-KkZDt1doyy9undRCC07euZorNBPsJLoNLvwAPBg&__tn__=H-R) |
| Paint 9000 | Image Editor | MSX1 | Disk | None | Tested| 1.11 superimpose | 12/27/2026 | Working OK. | http://www.msx.ch/ftp/Products/Graphics9000/paint9.lzh |
| Pinball Dreams Build 144 - Digital Illusions (1992)[MSX Port by Maggoo][OPL4 & V9990] | Game | MSX2 | ASCII16 | OPL4 (YMF278B) | Tested | v1.09 superimpose | 2026-12-26 | Working OK. | https://download.file-hunter.com/Games/MSX2/ROM/Pinball%20Dreams%20Build%20144%20-%20Digital%20Illusions%20(1992)[MSX%20Port%20by%20Maggoo][OPL4%20&%20V9990].zip|
| Planet X9 | Game | MSX1 | ASCII8 | OPL4 (YMF278B) | Tested | v1.06 superimpose | 2026-12-19 | Working OK. Tested on both MSX1 and MSX2. | https://www.msxdev.org/2025/10/03/msxdev25-10-planet-x9/ |
| Prince of Persia - Brøderbund (1989) [MSX Port by Carlos Bokor] [V9990] [V9990 - RGB Color Scheme v201026] | Game | MSX1 | ASCII16 | PSG | Tested | v1.01 | 2026-12-10 | Working OK. | https://download.file-hunter.com/Games/MSX2+/ROM/Prince%20of%20Persia%20-%20Br%C3%B8derbund%20(1989)[MSX%20Port%20by%20Carlos%20Bokor][V9990][V9990%20-%20RGB%20Color%20Scheme%20v201026].zip|
| Robocop V9990 Edition - RGMGBR | Game | TurboR | Konami SCC | OPL4 (YMF278B) | Tested | v1.08 superimpose | 2026-12-26 | Working OK. | https://github.com/rgmgbr/robocop-arcade-msxport-v9990|
| Shao-Lin's Road v1.0.0 - Konami (1985)[V9990 by DiHaltStudio] | Game | MSX1 | Konami SCC | SCC | Tested | v1.01 | 2026-12-10 | Working OK. | https://github.com/DiHaltStudio/Shaolins-Road-MSX-V9990-SCC | 
|Siesta | Demo | TurboR |Disk|MSX-MUSIC/FMPAC (YM2413)|Tested|v1.11 superimpose|2026-12-27|Working OK.|https://ni.x0.com/msx/siesta.html| 
| Soccer League - Fausto Pracek (2026)[MSXdev2025)[V9990 Required] | Game | MSX1 | ASCII16 | SCC | Tested | v1.01 | 2026-12-10 | Working OK. | https://www.msxdev.org/2026/03/02/msxdev25-34-soccer-league/ | 
| Sol Negro - Opera Soft (1988) [V9990 by DiHaltStudio] | Game | MSX1 | ASCII16 | PSG | Tested | v1.08 superimpose | 2026-12-26 | Working OK. | https://github.com/DiHaltStudio/Sol-Negro-MSX-V9990 |
| Symbolic Register | Demo | TurboR |Disk|MSX-MUSIC/FMPAC (YM2413)|Tested|v1.11 superimpose|2026-12-27|Working OK.|[https://ni.x0.com/msx/symbolic_register.html](http://ni.10-59.com/zip/symreg.zip)|
| Teenage Mutant Ninja Turtles - Konami (1989) [V9990 by RicBit] | Game | TurboR | ASCII16 | OPL4 (YMF278B) | Tested | v1.09 superimpose | 2026-12-26 | Working OK. | https://github.com/ricbit/tmnt | s
| The Secret Of Monkey Island - Lucas Arts (1990)(MSX Version by Maggoo v06112026)[V9990] | Game | MSX2 | NEO-16 | OPL4 (YMF278B) | Tested | v1.08 superimpose | 2026-12-22 | Working OK. | https://download.file-hunter.com/Games/MSX2/ROM/The%20Secret%20Of%20Monkey%20Island%20-%20Lucas%20Arts%20(1990)(MSX%20Version%20by%20Maggoo%20v06112026)[V9990].zip |
| Twinbee - Konami (1986) [V9990 & SCC by Guantxip] | Game | MSX1 | Konami SCC | SCC | Tested | v1.10 superimpose | 2026-12-26 | Working OK. | https://download.file-hunter.com/Games/MSX1/ROM/Twinbee%20-%20Konami%20(1986)%20[RC-740]%20[V9990%20&%20SCC%20by%20Guantxip].zip |
| V9990 3D Demo by Edd Biddulph (2025) [Needs GFX9000] [Original] [9485] | Demo | MSX1| PLN-48 | No Audio | Tested | v1.07 superimpose | 2026-12-22 | Working OK. | https://download.file-hunter.com/Demos/V9990%203D%20Demo/V9990-3D-Demo.zip|
| V9990 Flying Logos Demo (2025) Edd Biddulph [Needs GFX9000] [Original] [9484] | Demo | MSX1 | PLN-32 | No Audio | Tested | v1.01 | 2026-12-10 | Working OK. | https://download.file-hunter.com/Demos/V9990%20Flying%20Logos/V9990-Flying-Logos.zip |
| Xybots v1.01 DiHalt Studio (1989)[V9990] | Game | MSX1 | ASCII16 | OPL4 (YMF278B) | Tested | v1.01 | 2026-12-10 | Working OK. | https://github.com/DiHaltStudio/Xybots-V9990 |
| YSIII - Ancient Ys Vanished III - Wanderers from Ys (1989)(Falcom)(ROM Port by Ricbit) | Game | MSX1 | ASCII16-X | Not recorded | Tested | v1.07 superimpose | 2026-12-22 | Working OK. | https://download.file-hunter.com/Games/MSX1/ROM/YSIII%20-%20Ancient%20Ys%20Vanished%20III%20-%20Wanderers%20from%20Ys%20(1989)(Falcom)(ROM%20Port%20by%20Ricbit][V9990].zip
