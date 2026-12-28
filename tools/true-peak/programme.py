"""Offline calibration and local programme comparison for limiter1 #106."""

import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import firwin, resample_poly

from lab import RATE, db, reference, render

MAX = "Max/Max.app/Contents/Resources/C74/"
LOOPS = "Core Library/Samples/Loops/"
SOURCES = [
    (
        "mix-a",
        MAX + "packages/MaxIntroLessons/media/RUWA - HELLO MY NAME IS.mp3",
        20,
        30,
    ),
    (
        "mix-b",
        MAX + "packages/MaxIntroLessons/media/RUWA - Scared to Be Alone.mp3",
        25,
        30,
    ),
    ("vocal", LOOPS + "Tonal/Vocal/Vocal Patience Main and Harmonies.wav", 5, 20),
    ("guitar", LOOPS + "Tonal/Guitar/Guitar Loop Abmin 160 bpm.wav", 0, 12),
    ("brushes", MAX + "media/msp/brushes.aif", 0, 9),
    ("drums", LOOPS + "Drums/Full/Drum and Bass Rolling 170 bpm.wav", 0, 4),
]


def taper(x, length):
    ramp = np.sin(np.linspace(0, np.pi / 2, length)) ** 2
    x[:length] *= ramp
    x[-length:] *= ramp[::-1]
    return x


def vectors():
    """EBU Tech 3341 (2023) Table 1, signals 15–23 synthesized locally."""
    for period, phase, amplitude in [
        (4, 0, 0.5),
        (4, 45, 0.5),
        (6, 60, 0.5),
        (8, 67.5, 0.5),
        (4, 45, 1.41),
    ]:
        y = amplitude * np.sin(2 * np.pi * np.arange(RATE) / period + np.deg2rad(phase))
        yield taper(y, 480), (3 if amplitude > 1 else -6)
    n = np.arange(4 * RATE) - 2 * RATE
    y = np.where(
        n < 0,
        0.5 * np.sin(2 * np.pi * n / 24),
        np.where(
            n < 16, np.sin(2 * np.pi * n / 16), 0.5 * np.sin(2 * np.pi * (n - 16) / 24)
        ),
    )
    filtered = np.convolve(
        taper(y, 1920), firwin(513, 0.25, window=("kaiser", 10)), mode="same"
    )
    for offset in range(4):
        yield filtered[offset::4], 0


def ffmpeg(x):
    result = subprocess.run(
        [
            "ffmpeg",
            "-nostdin",
            "-hide_banner",
            "-nostats",
            "-f",
            "f32le",
            "-ar",
            str(RATE),
            "-ac",
            "2",
            "-i",
            "pipe:0",
            "-af",
            "ebur128=peak=true",
            "-f",
            "null",
            "-",
        ],
        input=x.astype("<f4").tobytes(),
        capture_output=True,
        check=True,
    )
    log = result.stderr.decode()
    return float(re.findall(r"True peak:\s+Peak:\s+([-\d.]+)", log)[-1])


def peak(x, half=32):
    # Leave real neighbours at block boundaries. Only pad the end of the file.
    x = np.pad(x, ((0, half), (0, 0)))
    return db(reference(x, half=half))


def calibrate():
    results = []
    for i, (tone, target) in enumerate(vectors(), 15):
        x = np.column_stack((tone, tone)).astype("float32")
        readings = [peak(x), peak(x, 128), ffmpeg(x)]
        results.append([i, target, *readings])
        if not all(target - 0.4 <= v <= target + 0.2 for v in readings):
            raise ValueError(f"Calibration failure {results[-1]}")
    return results


def digest(x):
    return hashlib.sha256(x.astype("<f4").tobytes()).hexdigest()


def read_source(path, offset, seconds):
    with sf.SoundFile(path) as file:
        rate = file.samplerate
        file.seek(offset * rate)
        x = file.read(seconds * rate, always_2d=True)
    if x.shape != (seconds * rate, 2) or not np.isfinite(x).all() or not x.any():
        raise ValueError(f"Invalid stereo excerpt {path.name}")
    x = resample_poly(x, RATE, rate, axis=0, window=("kaiser", 10))
    return np.column_stack([taper(c, 480) for c in x.T])


def run(role, plugin, root, dest):
    if dest.exists():
        raise FileExistsError(dest)
    calibration = calibrate()
    t = np.arange(2 * RATE) / RATE
    probe = (10 ** (-30 / 20) * np.sin(2 * np.pi * 1000 * t)).astype("float32")
    response, settings = render(plugin, role, np.column_stack((probe, probe)))
    gain = db(
        np.linalg.norm(response[-RATE:]) / np.linalg.norm(probe[-RATE:]) / np.sqrt(2)
    )
    if abs(gain - 12) > 0.05 or not np.isfinite(gain):
        raise ValueError(f"Calibration gain {gain}")
    report = {
        "role": role,
        "settings": settings,
        "calibration": calibration,
        "gain_db": gain,
        "ffmpeg": subprocess.check_output(
            ["ffmpeg", "-version"], text=True
        ).splitlines()[0],
        "sndfile": sf.__libsndfile_version__,
        "rows": [],
    }
    for name, path, offset, duration in SOURCES:
        audio = read_source(root / path, offset, duration)
        level = peak(audio)
        for target in (-10, -3):
            x = np.pad(
                audio * 10 ** ((target - level) / 20), ((RATE // 2, RATE), (0, 0))
            ).astype("float32")
            y, current = render(plugin, role, x)
            if current != settings or y.shape != x.shape or not np.isfinite(y).all():
                raise ValueError(f"Render or controls changed for {name}")
            row = {
                "name": name,
                "target": target,
                "input_sha256": digest(x),
                "output_sha256": digest(y),
                "sample": db(np.max(np.abs(y))),
                "peak64": peak(y),
                "peak256": peak(y, 128),
                "ffmpeg": ffmpeg(y),
                "rms_gain": db(np.linalg.norm(y) / np.linalg.norm(x)),
            }
            print(
                name,
                target,
                *[
                    round(row[k], 4)
                    for k in ("sample", "peak64", "peak256", "ffmpeg", "rms_gain")
                ],
                flush=True,
            )
            report["rows"].append(row)
    dest.write_text(json.dumps(report, indent=2) + "\n")
    return report


def assess(report):
    vectors_read = report["calibration"]
    expected = [-6, -6, -6, -6, 3, 0, 0, 0, 0]
    if len(vectors_read) != 9:
        raise ValueError("Incomplete calibration")
    for index, target in enumerate(expected, 15):
        row = vectors_read[index - 15]
        if (
            len(row) != 5
            or row[:2] != [index, target]
            or not all(target - 0.4 <= v <= target + 0.2 for v in row[2:])
        ):
            raise ValueError(f"Invalid calibration at {index}")
    if not abs(report["gain_db"] - 12) <= 0.05:
        raise ValueError("Unexpected probe gain")
    rows = report["rows"]
    if [(r["name"], r["target"]) for r in rows] != [
        (s[0], t) for s in SOURCES for t in (-10, -3)
    ]:
        raise ValueError("Incomplete material set")
    for r in rows:
        if not all(
            np.isfinite(r[k])
            for k in ("sample", "peak64", "peak256", "ffmpeg", "rms_gain")
        ):
            raise ValueError("Invalid reading")
        if r["sample"] <= -3 or r["rms_gain"] >= 12.05:
            raise ValueError(f"Unexpected output {r['name']}")
        if (
            report["role"] == "limiter1"
            and max(r["sample"], r["peak64"], r["peak256"], r["ffmpeg"]) > -0.95
        ):
            raise ValueError(f"Ceiling exceeded on {r['name']} at {r['target']}")


def compare(a, b):
    if (a["role"], b["role"]) != ("limiter1", "pro-l"):
        raise ValueError("Expected limiter1 and pro-l")
    for report in (a, b):
        assess(report)
    if abs(a["gain_db"] - b["gain_db"]) > 0.05:
        raise ValueError("Probe mismatch")
    for left, right in zip(a["rows"], b["rows"], strict=True):
        if left["input_sha256"] != right["input_sha256"]:
            raise ValueError("Input mismatch")
    print("Matched inputs and gain. All limiter1 programme cases passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["limiter1", "pro-l", "compare"])
    parser.add_argument("first", type=Path, help="Plugin bundle or limiter1 JSON")
    parser.add_argument("second", type=Path, help="New report path or Pro-L JSON")
    parser.add_argument(
        "--library",
        type=Path,
        default=Path("/Applications/Ableton Live 12 Suite.app/Contents/App-Resources"),
    )
    args = parser.parse_args()
    if args.mode == "compare":
        compare(json.loads(args.first.read_text()), json.loads(args.second.read_text()))
    else:
        assess(run(args.mode, args.first, args.library, args.second))
