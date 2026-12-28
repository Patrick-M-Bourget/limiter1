"""Check the programme acceptance criteria without loading third-party audio."""

import unittest

from programme import SOURCES, assess, compare, vectors


def fixture(role):
    return {
        "role": role,
        "gain_db": 12.0,
        "calibration": [[i, t, t, t, t] for i, (_, t) in enumerate(vectors(), 15)],
        "rows": [
            {
                "name": s[0],
                "target": t,
                "sample": -1.3,
                "peak64": -1.1,
                "peak256": -1.1,
                "ffmpeg": -1.1,
                "rms_gain": 8,
                "input_sha256": "match",
            }
            for s in SOURCES
            for t in (-10, -3)
        ],
    }


class ProgrammeTest(unittest.TestCase):
    def test_each_reading_can_fail(self):
        for field in ("sample", "peak64", "peak256", "ffmpeg"):
            data = fixture("limiter1")
            data["rows"][-1][field] = -0.95
            assess(data)
            data["rows"][-1][field] = -0.94
            with self.assertRaisesRegex(ValueError, "Ceiling"):
                assess(data)

    def test_calibration(self):
        data = fixture("limiter1")
        data["calibration"][-1][2] = -0.41
        with self.assertRaisesRegex(ValueError, "calibration"):
            assess(data)

    def test_pairing(self):
        a, b = fixture("limiter1"), fixture("pro-l")
        b["rows"][0]["input_sha256"] = "different"
        with self.assertRaisesRegex(ValueError, "Input mismatch"):
            compare(a, b)
        b["rows"].pop()
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            compare(a, b)

    def test_probe(self):
        data = fixture("limiter1")
        data["gain_db"] = 11.9
        with self.assertRaisesRegex(ValueError, "probe"):
            assess(data)
