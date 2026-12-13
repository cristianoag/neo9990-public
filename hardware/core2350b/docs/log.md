# Core2350B hardware version log

## 1.0 - 2026-11-21

Initial revision of the NEO9990 cartridge for the Waveshare Core2350B (RP2350B). Schematic and routed PCB are done; initial tests have been done.

### Added
- KiCad schematic and PCB (`neo9990/`), 3D renders and GPIO map (`gpio-map.csv`).
- MSX edge connector with only the V9990 signals: A0-A7, D0-D7, /IORQ, /M1, /RD, /WR, /RESET, /INT, /WAIT and /BUSDIR, wired directly without level shifters.
- Core2350B module (U1) placed so HSTX pins GP12-GP19 sit next to the HDMI connector.
- HDMI connector J2 with 270R series resistors on the TMDS lines.
- USB-C (J1) with CC pull-downs and BOOTSEL switch (SW1); 1N5819 diode D1 prevents USB back-feeding the MSX.
- /RESET to GP31, with solder jumper JP1 (open) to also tie it to the module RUN pin; pull-ups on /WAIT and /BUSDIR.
