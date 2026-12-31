"""Check the white cloud strip in Yume Penguin Monogatari's first stage."""
import argparse

import numpy as np

from flicker import capture


def check_sky(frames):
    if frames.ndim != 3 or frames.shape[1:] != (480, 640) or frames.dtype != np.uint8:
        raise ValueError("Expected uint8 grayscale frames at 640x480")
    # During the split glitch the left side remains bright while the
    # rightmost portion switches to the black background of the gauge.
    sky = frames[:, 32:44, 200:470].mean(axis=(1, 2)) > 180
    black = (frames[:, 32:44, 520:560] < 25).mean(axis=(1, 2)) > .8
    return int(sky.sum()), np.flatnonzero(sky & black)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--load", help="grayscale .npy capture from flicker.py")
    parser.add_argument("--device", type=int, default=0)
    parser.add_argument("--frames", type=int, default=300)
    args = parser.parse_args()
    frames = np.load(args.load) if args.load else capture(args.device, args.frames)
    eligible, hits = check_sky(frames)
    print(f"{eligible} sky frames, {len(hits)} black patches")
    if len(hits):
        raise SystemExit(f"Inspect frames {hits[:10].tolist()}")
    if eligible < 60:
        raise SystemExit("Inconclusive. Capture the first stage with clouds in view.")
    print("PASS")
