"""Run with python tests/test_flicker.py, without a camera."""
import unittest

import numpy as np

from flicker import analyze
from yume import check_sky


class FlickerTest(unittest.TestCase):
    roi = (65, 300, 60, 120)

    def setUp(self):
        rng = np.random.default_rng(2350)
        image = rng.integers(8, 248, (480, 640), dtype=np.uint8)
        self.frames = np.repeat(image[None, :, :], 40, axis=0)

    def test_yume_clouds(self):
        self.frames.fill(0)
        self.frames[1:, 30:50, 80:575] = 220
        self.frames[7, 30:48, 490:575] = 0
        eligible, hits = check_sky(self.frames)
        self.assertEqual((eligible, hits.tolist()), (39, [7]))

    def test_partial_stale_row(self):
        self.frames[10, 358, 65:115] = self.frames[10, 354, 65:115]
        self.assertEqual(analyze(self.frames, self.roi), (36, [(10, [358])]))

    def test_noise_and_motion_outside_roi(self):
        self.frames[::2, :, :] += 2
        self.frames[8:12, 320:370, 260:300] = 0
        self.assertEqual(analyze(self.frames, self.roi), (36, []))

    def test_blank_and_scroll_are_inconclusive(self):
        for i, frame in enumerate(self.frames):
            frame[:] = np.roll(frame, i, axis=1)
        self.assertEqual(analyze(self.frames, self.roi), (0, []))
        self.frames.fill(0)
        self.assertEqual(analyze(self.frames, self.roi), (0, []))


if __name__ == "__main__":
    unittest.main()
