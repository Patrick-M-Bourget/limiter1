"""Compare interpolation bandwidths on the burst region of lab.py renders."""

import sys
from pathlib import Path

import soundfile as sf

from lab import RATE, db, reference

for directory in sys.argv[1:]:
    path = Path(directory) / "output.wav"
    if sf.info(path).samplerate != RATE:
        raise ValueError("Expected 48 kHz")
    print(directory, flush=True)
    for half in (6, 10, 32, 128):
        audio, _ = sf.read(path, start=4 * RATE - half, stop=18 * RATE + half)
        print(2 * half, db(reference(audio, half=half, start=half)), flush=True)
