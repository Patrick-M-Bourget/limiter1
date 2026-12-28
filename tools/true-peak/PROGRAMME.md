# Calibrated programme test for limiter1

This run addresses [#106](https://github.com/Patrick-M-Bourget/limiter1/issues/106). It checks the −1 dB ceiling on recorded material and compares the same excerpts through FabFilter Pro-L 2. The [synthetic stress test](RESULTS.md) remains a separate check.

## Results on the pinned build

**All twelve limiter1 cases passed.** The highest 64-tap peak was −1.248 dB, compared with −0.945 dB for Pro-L 2. The highest 256-tap readings were −1.148 and −0.842 dB respectively. The 256-tap maxima occurred on mix-b at −3 dB input. FFmpeg rounded the peaks to −1.3 and −1.0 dBTP. All three meters passed all nine calibration cases, with a maximum absolute target error of 0.10 dB. Low-level gain measured 11.9996 and 11.9990 dB. The input hashes matched across all pairs.

The table shows peaks in dB relative to full scale. Input is measured before drive. RMS Δ is limiter1 output minus Pro-L 2 output in dB. The largest difference was on the harder-driven drum loop. With the same low-level gain, limiter1 delivered 2.69 dB less RMS output there. Timing and channel-link differences can affect this result. This comparison does not measure subjective quality.

| Source | Input | limiter1 64 | Pro-L 64 | limiter1 256 | Pro-L 256 | limiter1 FFmpeg | Pro-L FFmpeg | RMS Δ |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| mix-a | -10 | -1.270 | -0.945 | -1.264 | -0.951 | -1.3 | -1.0 | -0.172 |
| mix-a | -3 | -1.258 | -0.959 | -1.213 | -0.942 | -1.3 | -1.0 | -0.591 |
| mix-b | -10 | -1.249 | -0.957 | -1.185 | -0.884 | -1.3 | -1.0 | -0.114 |
| mix-b | -3 | -1.248 | -0.971 | -1.148 | -0.842 | -1.3 | -1.0 | -1.193 |
| vocal | -10 | -1.299 | -0.998 | -1.299 | -0.998 | -1.3 | -1.0 | -0.123 |
| vocal | -3 | -1.288 | -0.998 | -1.285 | -0.993 | -1.3 | -1.0 | -0.631 |
| guitar | -10 | -1.300 | -1.001 | -1.300 | -1.001 | -1.3 | -1.0 | -0.173 |
| guitar | -3 | -1.300 | -0.999 | -1.300 | -0.999 | -1.3 | -1.0 | -0.624 |
| brushes | -10 | -1.294 | -1.026 | -1.270 | -1.021 | -1.3 | -1.0 | -0.442 |
| brushes | -3 | -1.257 | -0.984 | -1.240 | -0.959 | -1.3 | -1.0 | -1.211 |
| drums | -10 | -1.286 | -1.001 | -1.286 | -1.001 | -1.3 | -1.0 | -0.940 |
| drums | -3 | -1.276 | -0.990 | -1.253 | -0.983 | -1.3 | -1.0 | -2.694 |

The arm64 Release build used limiter1 aaf0754 (including #109), Plugkit 455802b, JUCE 9.0.3 and LTO off. The reference was Pro-L 2 v2.26. The local sources came from Live 12 Suite 12.4.17. See the [limiter1 evidence](evidence/programme-limiter1.json) and [Pro-L 2 evidence](evidence/programme-pro-l.json) for settings, hashes, calibration readings and meter versions. The 48 kHz comparison covers these excerpts and settings only.

The original synthetic test reproduced the candidate PCM hash in [the earlier run](evidence/candidate.json). On random-sign bursts, the 64-tap reading was −1.084 dB and the 256-tap reading was still +1.469 dB. That adversarial case remains a known limitation. None of the recorded excerpts reproduced it.

## Reproduce the run

Follow the [build and Python setup](README.md) using the normal Plugkit pin. Run the commands below in `tools/true-peak` with the virtual environment active, FFmpeg on PATH, Ableton Live 12 Suite's local library and an authorized Pro-L 2 installation. Each invocation opens a single VST3 by path and creates fresh instances for every excerpt. Use a new results directory each time. All processing is offline. The calibration signals are loud. Keep monitoring off.

```sh
source .venv/bin/activate
python -m unittest test_lab test_programme
mkdir -p runs/programme
python programme.py limiter1 ../../build-tp/plugin/limiter1_artefacts/Release/VST3/limiter1.vst3 runs/programme/limiter1.json
python programme.py pro-l "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-L 2.vst3" runs/programme/pro-l.json
python programme.py compare runs/programme/limiter1.json runs/programme/pro-l.json
```

Override the library root with `--library "/path/to/App-Resources"` on both render commands. File locations are in `SOURCES` in [programme.py](programme.py). The repository stores measurements and hashes only. The source recordings and plugin binaries must be supplied locally. To recheck the committed evidence without plugins or audio, run the following command with the Python dependencies installed.

```sh
python programme.py compare evidence/programme-limiter1.json evidence/programme-pro-l.json
```

## How the meters were checked

Before each plugin run, generate stereo signals 15–23 from [EBU Tech 3341 (2023), Table 1, page 9](https://tech.ebu.ch/docs/tech/tech3341.pdf#page=9) at 48 kHz. These locally synthesized checks use the published signal definitions. No official audio files or external calibration certificate are involved.

* Signals 15–19 cover phase-shifted tones including a positive intersample peak. Signals 20–23 insert one higher-frequency cycle, synthesize at 192 kHz, low-pass with a 513-tap Kaiser filter (beta 10) and decimate at four offsets. Tapers last 10 ms.
* Each signal starts a fresh measurement. The project reference and longer diagnostic both use 16× interpolation with normalized Kaiser sinc phases (beta 10), respectively 64 and 256 input taps. FFmpeg's independent `ebur128=peak=true` meter receives stereo float PCM and reports to 0.1 dB.
* Each meter must read within −0.4/+0.2 dB of its target on all nine signals. The evidence arrays hold signal number, target, 64-tap peak, 256-tap peak and FFmpeg reading. These checks verify meter response on this set. They do not certify an entire loudness meter or guarantee every possible reconstruction.

## Material and acceptance criteria

| ID | Local source | Start | Duration |
|---|---|---:|---:|
| mix-a | RUWA – HELLO MY NAME IS | 20 s | 30 s |
| mix-b | RUWA – Scared to Be Alone | 25 s | 30 s |
| vocal | Vocal Patience Main and Harmonies | 5 s | 20 s |
| guitar | Guitar Loop Abmin 160 bpm | 0 s | 12 s |
| brushes | brushes.aif | 0 s | 9 s |
| drums | Drum and Bass Rolling 170 bpm | 0 s | 4 s |

Decode stereo using libsndfile, resample to 48 kHz as needed, taper the first and last 10 ms and normalize each excerpt to −10 and −3 dB using the 64-tap peak. Add half a second of silence before and one second after the excerpt. Hash interleaved little-endian float32 samples. Different decoder or library versions can change these hashes. Always compare inputs across both reports.

The [existing VST3 harness](lab.py) uses 512-frame blocks. limiter1 runs Transparent, +12 dB drive and 4× oversampling. Pro-L 2 runs Modern, +13 dB drive and oversampling off. Both use a −1 dB ceiling, 1 ms lookahead, true-peak limiting and no dither. The extra dB compensates for Pro-L's output trim. A separate −30 dBFS 1 kHz probe must show +12 dB gain within 0.05 dB on each plugin, also matched within 0.05 dB between plugins. The two input levels therefore exercise roughly 3 and 10 dB of potential limiting. Release, channel linking and DC filtering remain plugin-specific.

Require identical input hashes, complete measurements and valid calibration. Each render must be finite, reach above −3 dBFS sample peak and have RMS gain below +12.05 dB. For limiter1, each sample peak and all three reconstructed readings must be ≤ −0.95 dB on all twelve runs. This extends the existing 0.05 dB project allowance to the long filter for programme material. The EBU meter tolerances apply only to calibration. Pro-L 2 supplies comparison values and does not set the release threshold.
