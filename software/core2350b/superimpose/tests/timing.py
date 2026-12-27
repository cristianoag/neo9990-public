"""Check scan-out counters on a running board. Requires pyserial."""
import argparse
import time

import serial


def snapshot(port):
    port.write(b"timing\n")
    for _ in range(5):
        line = port.readline().split()
        if len(line) == 11 and line[0] == b"timing":
            return list(map(int, line[1:]))
    raise RuntimeError("Missing timing response. Check port and firmware version.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--seconds", type=float, default=10)
    parser.add_argument("--opaque", action="store_true",
                        help="require zero shadow renders during opaque gameplay")
    args = parser.parse_args()
    if args.seconds < 1:
        parser.error("sample at least one second")
    with serial.Serial(args.port, 115200, timeout=1) as port:
        port.reset_input_buffer()
        snapshot(port)
        time.sleep(.2)
        start = snapshot(port)
        time.sleep(args.seconds)
        end = snapshot(port)
    frames, lines, us, skipped, late, incomplete, irq, restarts, shadow = [
        (b - a) & 0xffffffff for a, b in zip(start[:-1], end[:-1])]
    print(f"{frames} frames, {lines} lines, {us/max(lines, 1):.2f} us/line, "
          f"scan {end[-1]}%, shadow {shadow}, skipped {skipped}, "
          f"finished late {late}, incomplete {incomplete}, "
          f"late IRQs {irq}, restarts {restarts}")
    if not (55 * args.seconds <= frames <= 65 * args.seconds
            and 479 * frames <= lines + skipped <= 482 * frames and start[-1] == end[-1]):
        raise SystemExit("Invalid timing sample. Check board and scan settings.")
    if any((skipped, late, incomplete, irq, restarts)) or (args.opaque and shadow):
        raise SystemExit("FAIL")
    print("PASS")


if __name__ == "__main__":
    main()
