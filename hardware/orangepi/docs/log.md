# Orange Pi hardware version log

## D-PROTOTYPE - 2026-10-26

Prototype carrier for the Orange Pi Zero 2W with a CPLD bus frontend (KiCad rev `D-PROTOTYPE`, "Rev D - parallel host / full ROM bus / optional OPL4"). Not a finished cartridge; not for fabrication until the release gates in `neo9990/prototype-notes.txt` are closed.

### Added
- KiCad project, GPIO map, BOM, assembly drawings and 3D previews (`neo9990/`).
- EPM7160STC100-10 CPLD (U1) between the MSX bus and the Orange Pi, and TPS2553DBVR power switch (U5).
- 16-bit parallel host mailbox, with MSX A8-A15, /MREQ and /SLTSL connected so ROM reads and mapper writes can be served from Orange Pi RAM.
- J5 boot-ROM enable; 4x100k isolated resistor arrays bias idle data lines.

### Changed
- Per-byte SPI link replaced by the parallel host mailbox.
