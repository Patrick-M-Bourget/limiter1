"""Render one local VST3 per process and measure both channels independently."""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import firwin, upfirdn

RATE = 48000
SECTIONS = {
    "tones": (0, 4),
    "bursts": (4, 18),
    "bandlimited": (19, 22),
    "quiet": (28, 29),
    "sustained": (30, 31),
}


def stimulus():
    x = np.zeros((32 * RATE, 2))
    t = np.arange(RATE)[:, None] / RATE
    for i, hz in enumerate((9000, 9700, 11000, 12000)):
        x[i * RATE : (i + 1) * RATE] = 0.98 * np.sin(2 * np.pi * hz * t + np.pi / 4)
    rng = np.random.default_rng(144)
    for i in range(140):
        start = 4 * RATE + i * 4800 + 1000
        length = (1, 4, 16, 96, 480)[i % 5]
        x[start : start + length] = rng.choice([-0.98, 0.98], (length, 2))
    noise = rng.standard_normal((3 * RATE, 2))
    lowpass = firwin(257, 18000, fs=RATE, window=("kaiser", 10))
    for ch in range(2):
        noise[:, ch] = np.convolve(noise[:, ch], lowpass, mode="same")
    x[19 * RATE : 22 * RATE] = noise * 0.98 / np.max(np.abs(noise))
    for start, level in ((27, -30), (29, -6)):
        x[start * RATE : (start + 2) * RATE] = np.tile(
            10 ** (level / 20) * np.sin(2 * np.pi * 1000 * t), (2, 2)
        )
    return x.astype("float32")


def reference(x, half=32, start=0):
    # Match plugkit/test/Measure.h. Normalise each fractional phase separately.
    h = firwin(32 * half + 1, 1 / 16, window=("kaiser", 10))
    for phase in range(16):
        h[phase::16] /= h[phase::16].sum()
    return max(
        np.abs(
            upfirdn(h, channel, up=16)[16 * (half + start) : 16 * (len(x) - half)]
        ).max()
        for channel in x.T
    )


def db(v):
    return float(20 * np.log10(max(v, 1e-15)))


def measure(x):
    if x.shape != (32 * RATE, 2) or not np.isfinite(x).all():
        raise ValueError("Expected 32 seconds of finite stereo samples")
    result = {"full_ref_db": db(reference(np.pad(x, ((0, 32), (0, 0)))))}
    for name, (a, b) in SECTIONS.items():
        # Include neighbours when interpolating, then select the interval.
        y = x[a * RATE : b * RATE]
        padded = x[max(0, a * RATE - 32) : b * RATE + 32]
        result[name] = {
            "sample_db": db(np.abs(y).max()),
            "ref_db": db(reference(padded, start=min(32, a * RATE))),
            "rms_db": db(np.mean(y.astype(float) ** 2) ** 0.5),
        }
    return result


def render(path, role, x):
    from pedalboard import load_plugin

    p = load_plugin(str(path.resolve()))
    # Normalized control values from the REAPER baseline, with exact dB settings.
    controls = (
        {
            "gain": 13 / 30,
            "output_level": 29 / 30,
            "lookahead": 0.2,
            "true_peak_limiting": 1,
            "oversampling": 0,
            "dithering": 0,
        }
        if role == "pro-l"
        else {
            "gain_db": 0.5,
            "ceiling_db": 11 / 12,
            "lookahead_ms": 0.2,
            "true_peak": 0 if role == "off" else 1,
            "oversampling": 2 / 3,
            "dc_filter": 1,
            "dither": 0,
        }
    )
    for key, value in controls.items():
        p.parameters[key].raw_value = value
    for key, value in controls.items():
        if abs(p.parameters[key].raw_value - value) > 0.0001:
            raise ValueError(f"Unexpected parameter mapping for {key}")
    settings = {k: str(v) for k, v in p.parameters.items()}
    return p.process(x.T.copy(), RATE, buffer_size=512).T, settings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("role", choices=["limiter1", "pro-l", "off", "wav", "input"])
    parser.add_argument("out", type=Path)
    parser.add_argument("source", type=Path, nargs="?")
    args = parser.parse_args()
    if args.role != "input" and not args.source:
        parser.error("Supply a VST3 bundle or rendered WAV")
    args.out.mkdir(parents=True, exist_ok=False)
    x = stimulus()
    settings = {}
    if args.role == "input":
        sf.write(args.out / "input.wav", x, RATE, subtype="FLOAT")
        return
    if args.role == "wav":
        y, rate = sf.read(args.source, dtype="float32")
        if rate != RATE:
            raise ValueError("Expected 48 kHz")
    else:
        y, settings = render(args.source, args.role, x)
    wav = args.out / "output.wav"
    sf.write(wav, y, RATE, subtype="FLOAT")
    result = measure(y)
    gain = result["quiet"]["rms_db"] + 30 + db(np.sqrt(2))
    result["quiet_gain_db"] = gain
    if shutil.which("ffmpeg"):
        log = subprocess.run(
            [
                "ffmpeg",
                "-hide_banner",
                "-i",
                str(wav),
                "-af",
                "ebur128=peak=true",
                "-f",
                "null",
                "-",
            ],
            capture_output=True,
            text=True,
            check=True,
        ).stderr
        (args.out / "ffmpeg.log").write_text(log)
        result["ffmpeg_db"] = float(
            re.findall(r"True peak:\s+Peak:\s+([-\d.]+)", log)[-1]
        )
    print(json.dumps(result, indent=2))
    result.update(
        settings=settings,
        source=args.source.name,
        role=args.role,
        input_sha256=hashlib.sha256(x.tobytes()).hexdigest(),
        pcm_sha256=hashlib.sha256(y.astype("<f4").tobytes()).hexdigest(),
    )
    (args.out / "results.json").write_text(json.dumps(result, indent=2) + "\n")
    if abs(gain - 12) > 0.05:
        raise SystemExit("Unmatched low-level gain. Check settings and authorization.")
    if args.role == "limiter1" and result["full_ref_db"] > -0.95:
        raise SystemExit("16x reference exceeded ceiling + 0.05 dB")


if __name__ == "__main__":
    main()
