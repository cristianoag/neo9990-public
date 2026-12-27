"""Replay the B1 test on an idle V9990. This replaces its bitmap and palette."""
import argparse
from pathlib import Path
import time

import serial


def send(port, command):
    port.write((command + "\n").encode("ascii"))
    reply = port.readline().decode("ascii").strip()
    if not reply:
        raise RuntimeError(f"No response to {command}")
    return reply


def install(port):
    commands = Path(__file__).with_name("overlay.txt").read_text().splitlines()
    if "view auto" not in send(port, "view auto"):
        raise RuntimeError("Expected the superimpose console")
    previous = None
    for command in commands:
        _, p, value = command.split()
        reply = send(port, command)
        if reply != f"P#{p} <- {value}":
            raise RuntimeError(f"{command} returned {reply}")
        if previous == "out 4 34" and command == "out 3 20":
            # Allow the LMMV fill to finish before programming the next one.
            time.sleep(.25)
        previous = command
    print(f"{len(commands)} OUT writes acknowledged")
    status = send(port, "v9k")
    print(status)
    if "P#F 18" not in status or "YSE 1" not in status or "shows ys" not in status:
        raise RuntimeError("YS overlay was not enabled")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    args = parser.parse_args()
    with serial.Serial(args.port, 115200, timeout=2) as port:
        port.reset_input_buffer()
        install(port)
