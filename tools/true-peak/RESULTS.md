# True Peak comparison at a −1 dB ceiling

Tracked in [limiter1 #106](https://github.com/Patrick-M-Bourget/limiter1/issues/106) and [Plugkit #632](https://github.com/Patrick-M-Bourget/plugkit/issues/632). See [reproduction steps](README.md).

Both limiter1 VST3 builds used limiter1 175fdd8, JUCE 9.0.3 and arm64 Release with LTO off. Plugkit changed from 5b1a65d to b290ca4 via a local CMake override. Measurements used Pedalboard 0.9.26 and FFmpeg 9.0.2. REAPER 7.86 independently rendered the installed limiter1 and Pro-L 2. Their 64-tap burst readings matched the baseline and reference below to 0.001 dB.

## Validation with the merged dependency

The rerun at limiter1 f37b6c5 included the shared effect build from #108. CMake fetched Plugkit b878edb from plugkit.conf with the source override cleared. All 23 engine tests and three measurement tests passed. Fresh limiter1 and Pro-L 2 renders reproduced the candidate and reference PCM hashes in the evidence files. True Peak off remained sample-identical to the baseline with that mode off. The long-filter limitation below remains open.

| Metric in dB | [Baseline](evidence/baseline.json) | [Candidate](evidence/candidate.json) | [Pro-L 2 v2.26](evidence/reference.json) |
|---|---:|---:|---:|
| Quiet gain | 11.998 | 11.998 | 11.999 |
| Peak sample on bursts | −1.000 | −1.300 | −1.001 |
| 16× peak on bursts | −0.784 | −1.084 | −0.691 |
| 16× peak on high tones | −1.277 | −1.297 | −0.990 |
| 16× peak on filtered noise | −1.148 | −1.288 | −0.969 |
| 16× peak on sustained 1 kHz | −1.300 | −1.301 | −1.036 |
| FFmpeg ebur128 full-file peak | −1.0 | −1.3 | −0.9 |

The main stages and the final catch protect different parts of the path. The catch had been given a ceiling raised by the detector's 0.3 dB reserve. Passing the actual ceiling preserves that reserve even after Output Gain. The gain computer can begin reducing peaks 0.3 dB earlier. Burst RMS fell 0.290 dB and filtered-noise RMS fell 0.099 dB. The sustained tone changed by 0.002 dB or less. With True Peak off, pre/post float audio was sample-identical over the entire 32 seconds. No parameter, latency or standalone Limiter change was needed.

The comparison matches low-level gain and 1 ms lookahead. [limiter1](evidence/installed.tsv) used Transparent, +12 dB, 4× oversampling and DC filtering. [Pro-L 2](evidence/pro-l.tsv) used Modern, +13 dB, oversampling off and DC filtering off. Both enabled true-peak limiting and disabled dither. Their timing and link settings differ. These numbers do not establish a sound-quality ranking.

## Sensitivity to the interpolation filter

All rows use the same 16× rate and Kaiser beta 10. The number of input taps per phase changes. The 64-tap row is the regression reference.

| Taps | Baseline | Candidate | Pro-L 2 |
|---:|---:|---:|---:|
| 12 | −0.928 | −1.228 | −1.001 |
| 20 | −0.935 | −1.235 | −0.922 |
| 64 | −0.784 | −1.084 | −0.691 |
| 256 | +1.768 | +1.469 | +0.401 |

Longer interpolation kernels preserve more energy very close to Nyquist. The 256-tap stress case still exceeds full scale for both products. This is a remaining risk for extreme signals. No universal reconstruction guarantee or calibrated standards certification follows from the 64-tap result. Before increasing attenuation further, measure representative band-limited programme material and compare a calibrated delivery meter.

## Shared regression

The independent C++ sign-burst fixture produced the following 16× peak readings. The test failed five of six upper bounds before the change and passed all six afterward. The tolerance is 0.05 dB.

| Rate | 1× before | 1× after | 4× before | 4× after |
|---|---:|---:|---:|---:|
| 44.1 kHz | −0.897 | −1.197 | −0.705 | −0.999 |
| 48 kHz | −0.907 | −1.206 | −0.725 | −1.019 |
| 96 kHz | −0.951 | −1.250 | −0.791 | −1.090 |
