# Orange Pi software version log

## 0.1 - 2026-12-10

Initial bring-up and test software for the Orange Pi prototype. Not board-tested, and it requires an externally initialized framebuffer.

### Added
- CPLD frontend for the EPM7160 with configuration profiles, 16-bit parallel mailbox and reset/ready handling, plus the Quartus project (`cpld/`). Image: `firmware/neo9990-orangepi-cpld-v0.1.pof`.
- Portable C host protocol decoder for the parallel bus words, with exhaustive protocol tests (`host/`).
- Freestanding AArch64 V9990 bring-up firmware with native host adapter, tests and openMSX-derived V9990 code (`firmware/`). Image: `firmware/neo9990-orangepi-v0.1.bin`.
