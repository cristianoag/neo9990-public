# NEOS v2

The MSX Z80 explicitly starts a launch from idle Superimpose. Never probe
on boot or while browsing. NEO only sees the low I/O address byte.
PIO requires /IORQ low and /M1 high and waits for /RD or /WR. Each accepted
cycle returns to WAIT for /IORQ high before accepting another event.

## Expected successful trace

W and R are OUT and IN on 6C. All numbers are hex. See [neos.h](../common/neos.h) and
[test.c](../tests/test.c) (identify and protocol). The ellipsis permits repeated busy reads.
The first status may already be A5.

    W 4E 45 4F 53 02
    W 10  R 4E
    W 11  R 45
    W 12  R 4F
    W 13  R 53
    W 14  R 02
    W 15  R 03
    W 20  R 00 ... R A5
    W A5

Only writes to 6C advance the unlock and ordered selectors. The selected
response stays latched. Check every byte including version 02 and both
capabilities (native SMS bit 0 and shadow bit 1). FF or an echo fails.
W 00 cancels before commit. Invalid sequences discard progress. A new 4E
can begin another unlock. Inactivity expires identification at 100 ms and
preparation at 500 ms. Status reads renew the deadline. A client must stop
polling after at most 250 ms, independent of BIOS interrupts. E0 means
failure. Cancel on timeout or error. An active command, timed CE or enabled
V9990 picture prevents takeover. Leave the external engines idle throughout.

The PIO monitor samples writes into one DMA ring. A read asserts /WAIT
and /BUSDIR, then blocks on the core1 TX byte after processing older events.
There is no speculative read DMA. Before publishing READY, core1 changes
PIO word 30 to assert /WAIT on a decoded write. The A5 write is held
while core1 patches words 6-17 to select Bx or 7x through the
E/F filter, switches the passive observer and releases /INT. Core1 restores
word 30 and releases /WAIT. This depends on /WAIT actually reaching the CPU
in time. No final IN, delay loop or display synchronization belongs here.
The next OUT may program BF immediately. Scan-out changes in blanking.

## Ownership and exclusions

| Mode | Read drivers | Writes |
|---|---|---|
| Superimpose or preparing | 60-67 V9990, 68-6F idle FF except 6C during transaction | 60-67 V9990, 6C management, 6F Video9000 |
| External V9968 | 88-8C, 8D and 8F | Same, including Geo3D |
| SMS | 7E V, 7F latched H, BE data, BF status | BE data and BF control |

The source build also decodes 88-8D and 8F in Superimpose and preparation.
Idle Superimpose answers V9968 and Geo3D probes. Programming writes can
select V9968. While a NEOS transaction or V9990 workload is active, reads
on these ports return FF and writes are ignored. Keep the ports free of
other responders even when launching SMS. Port 8E stays excluded.

98-9B are always the host's. Passive 9x snooping filters to 98-9B in
software. In SMS the observer instead filters 3x down to TH control OUT
3F. Counter-port writes may reach the event ring but never drive the bus,
assert /WAIT or program sound. The 3E memory control port and all aliases
are ignored. DC/DD and F0-F2 have no NEO responder. PicoVerse owns the
PSG, any verified controller backend and optional FM detection. The
physical CPU runs the program. SMS exits on physical reset only.

6C is private and provisional. The checked Superimpose register map has
no P#C function. The baseline decodes the whole 6x window and initializes
that read slot to FF. No other cartridge can be inventoried from this
firmware. Do not use with another 6x responder, overlapping 88-8F devices
in HRA mode, a host/card decoding 7E/7F or BE/BF reads in SMS, incompatible
3E/3F hardware, or conflicting controller/FM devices. Disable competing
audio autodetection and check aliases on each installed card. Reject any
known overlap before launch. If 6C conflicts, isolate the bus and use the
host tests until a coordinated transport revision. There is no fallback
handshake at 89.

## Measured trace

None. No physical board, controller backend or PicoVerse pairing was
verified. The trace above and the assembled PIO checks are expectations.

