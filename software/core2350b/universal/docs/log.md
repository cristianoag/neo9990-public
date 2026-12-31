# Universal firmware version log

Single-image firmware for the Waveshare Core2350B (RP2350B) with the Superimpose, V9968 and SMS video engines. Current version: 1.00. Build `firmware/neo9990-universal-v1.00.uf2` with `make` from `universal/`.

This log tracks only this firmware. It also compiles sources from `superimpose/` and `v9968/core/`.

## 1.00 - 2026-12-31

Initial experimental release. MSX bus timing and display behavior are not verified on hardware.

### Added
- Superimpose (V9990 over the host VDP shadow), selected at power on and reset.
- V9968 with Geo3D on the external IO=88 ports, selected with BOOTSEL or over USB.
- Sega Master System video through an explicit NEOS v2 launch.
