# NEO9990 documentation

| Document | Covers |
| --- | --- |
| [Real-chip NEO9990](realchip.md) | Yamaha V9990 board with an HDMI conversion/output stage |
| [Orange Pi NEO9990](orangepi.md) | Orange Pi Zero 2W / CPLD prototype: hardware, CPLD, host protocol, bare-metal firmware |
| [Core2350B NEO9990: hardware](core2350b-hardware.md) | Waveshare Core2350B board: design, GPIO map, routing notes, regenerating the CAD files |
| [Core2350B NEO9990: firmware](core2350b-firmware.md) | V9990 firmware image: bus engine, build, flashing, console |
| [Core2350B NEO9990: V9968 firmware](core2350b-v9968-firmware.md) | Secondary V9968 + geo3d firmware: scope, 88h image (98h variant on request), register maps, port map, build, console |
| [Core2350B NEO9990: superimpose firmware](core2350b-superimpose-firmware.md) | V9990 over a shadow of the host's own VDP (TMS9918 / V9938 / V9958): views, USB console manual |
| [V9990 software tested](v9990-software-tested.md) | Titles tried on the Core2350B board and their results |
| [SMS software tested](sms-software-tested.md) | Sega Master System ROM test results for video, joystick, and audio profiles |

Ready-to-flash Core2350B images are in [`firmware/`](../firmware/).
