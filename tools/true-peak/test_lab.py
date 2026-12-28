"""Independent checks for the measurement side of the comparison."""

import unittest

import numpy as np

from lab import RATE, measure, reference, stimulus


class LabTest(unittest.TestCase):
    def test_phase_shifted_tone(self):
        # 12 kHz at 48 kHz. Every sample misses the peak by 3.01 dB.
        n = np.arange(2048)
        x = np.sin(n * np.pi / 2 + np.pi / 4)
        audio = np.column_stack((np.zeros_like(x), x))
        self.assertLess(np.max(abs(audio)), 0.708)
        self.assertAlmostEqual(reference(audio, start=64), 1, places=4)

    def test_constant(self):
        self.assertAlmostEqual(
            reference(np.full((256, 2), 0.5), start=64), 0.5, places=6
        )

    def test_fixture(self):
        x = stimulus()
        self.assertEqual(x.shape, (32 * RATE, 2))
        np.testing.assert_array_equal(x, stimulus())
        self.assertEqual(
            np.count_nonzero(x[4 * RATE : 18 * RATE, 0]), 28 * (1 + 4 + 16 + 96 + 480)
        )
        x[0, 0] = np.nan
        with self.assertRaises(ValueError):
            measure(x)


if __name__ == "__main__":
    unittest.main()
