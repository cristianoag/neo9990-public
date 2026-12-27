"""Detect transient repeats from four output lines earlier in a fixed region."""
import argparse

import cv2
import numpy as np


def capture(device, count):
    camera = cv2.VideoCapture(device, cv2.CAP_DSHOW)
    frames = []
    try:
        while len(frames) < count:
            ok, frame = camera.read()
            if not ok:
                raise RuntimeError("Cannot read USB Video")
            frame = cv2.resize(frame, (640, 480), interpolation=cv2.INTER_AREA)
            frames.append(cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY))
    finally:
        camera.release()
    return np.stack(frames)


def analyze(frames, roi):
    x, y, w, h = roi
    if not (x >= 0 and y >= 4 and w > 0 and h > 0 and x+w <= 640 and y+h <= 480):
        raise ValueError("ROI must fit 640x480 with four rows above it")
    if frames.ndim != 3 or frames.shape[1:] != (480, 640) or frames.dtype != np.uint8:
        raise ValueError("Expected uint8 grayscale frames at 640x480")
    crop = frames[:, y-4:y+h, x:x+w].astype(np.int16)
    hits = []
    checked = 0
    for i in range(2, len(crop)-2):
        prev, current, following = crop[i-2], crop[i], crop[i+2]
        # Reject pans, blank transitions and regions without vertical detail.
        if np.abs(prev[4:] - prev[:-4]).mean() < 8:
            continue
        if max(np.abs(prev-current).mean(), np.abs(prev-following).mean()) > 7:
            continue
        checked += 1
        stable = np.abs(prev[4:] - following[4:]).mean(axis=1) < 5
        error = np.abs(current[4:] - prev[4:]).mean(axis=1)
        repeat = np.abs(current[4:] - prev[:-4]).mean(axis=1)
        rows = np.flatnonzero(stable & (error > 12) & (repeat < .55 * error))
        if rows.size:
            hits.append((i, (rows + y).tolist()))
    return checked, hits


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", type=int, default=0)
    parser.add_argument("--frames", type=int, default=150)
    parser.add_argument("--roi", nargs=4, type=int, default=(65, 300, 60, 120))
    parser.add_argument("--load", help="replay an existing grayscale .npy capture")
    parser.add_argument("--save", help="save grayscale capture as .npy")
    args = parser.parse_args()
    frames = np.load(args.load) if args.load else capture(args.device, args.frames)
    if args.save:
        np.save(args.save, frames)
    checked, hits = analyze(frames, args.roi)
    print(f"{checked}/{len(frames)} frames eligible, {len(hits)} suspect frames")
    for frame, rows in hits[:10]:
        print(f"frame {frame}, rows {rows}")
    if checked < 30:
        raise SystemExit("Inconclusive. Choose a stationary, detailed region.")
    if hits:
        raise SystemExit("Inspect suspect frames for motion or stale lines.")
    print("PASS")
