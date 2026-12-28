# True Peak regression and Pro-L 2 comparison

Use the C++ tests for every DSP change. Run the VST3 comparison for changes to the limiter, oversampling, Output Gain or latency. The comparison runs offline. Keep monitoring off because the test includes sustained high-frequency tones. No test needs a network service or a FabFilter license unless you explicitly run Pro-L 2. Use your own installed, authorized reference.

## Build and test

From limiter1's root, use a clean build directory and leave FETCHCONTENT_SOURCE_DIR_PLUGKIT unset to test the normal pin in plugkit.conf. For a local Plugkit checkout, append `-DFETCHCONTENT_SOURCE_DIR_PLUGKIT="$PWD/../plugkit-src"` to the configure command. Keep the two revisions in separate build trees when comparing them.

```sh
cmake -S . -B build-tp -G Ninja -DCMAKE_BUILD_TYPE=Release -DLIMITER1_LTO=OFF
cmake --build build-tp --target limiter1_engine_tests limiter1_VST3
build-tp/tests/limiter1_engine_tests
```

Run Plugkit's own [true-peak procedure](https://github.com/Patrick-M-Bourget/plugkit/blob/b878edb9607740b9c38d703f23f91992a47aef90/docs/TRUE-PEAK.md) in that checkout (docs/TRUE-PEAK.md). Its 44.1/48/96 kHz C++ regression isolates the shared limiter. The engine tests here also cover the DC filter, Output Gain, latency, allocation and level history. A 200 ms release can leave tiny nonzero reduction after a second. The history test checks less than 0.0001 dB at that point and exact zero after four seconds.

## Repeat the VST3 test

Use Python 3.12 and the paths for your machine. Run each bundle in a separate process to avoid reusing another build with the same VST3 ID. Pedalboard loads the named file directly, leaving installed plugins alone. FFmpeg on PATH adds a second measurement. Use a new output directory for each command.

```sh
cd tools/true-peak
python3.12 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python test_lab.py
vst="$PWD/../../build-tp/plugin/limiter1_artefacts/Release/VST3/limiter1.vst3"
.venv/bin/python lab.py limiter1 runs/candidate "$vst"
.venv/bin/python lab.py off runs/off "$vst"
.venv/bin/python lab.py pro-l runs/reference "/Library/Audio/Plug-Ins/VST3/FabFilter Pro-L 2.vst3"
.venv/bin/python sensitivity.py runs/candidate runs/reference
```

Repeat the limiter1 and off commands with the old bundle path and different directories. Compare the two off results by pcm_sha256. Inspect the input hash, settings and gain before comparing peaks. Keep results.json, the build revisions and any FFmpeg log. The output WAV is 32-bit float. Results are saved before a threshold failure. For the old revision the limiter1 command is expected to exit nonzero.

- The input lasts 32 seconds at 48 kHz. A 512-frame host buffer drives the plugin. Seconds 0–4 contain phase-shifted 9, 9.7, 11 and 12 kHz tones. Seconds 4–18 contain 140 random stereo sign bursts of 1, 4, 16, 96 and 480 samples at ±0.98, seeded at 144. Seconds 19–22 contain noise low-passed at 18 kHz. Five seconds of silence separate it from the calibration tone.
- The final second of each two-second 1 kHz tone measures low-level gain (−30 dBFS peak input) and sustained limiting (−6 dBFS). Gain must be within 0.05 dB of +12 dB. Pro-L 2 uses +13 dB drive because its −1 dB output setting also trims quiet signals.
- The pass condition for limiter1 is a full-file peak at or below −0.95 dB with a −1 dB ceiling. The reference uses 16× interpolation, 64 input samples per phase, Kaiser beta 10 and unity DC gain per phase. Both channels count, with silence outside the file. The unit tests check a known intersample peak, DC normalization, channel coverage and fixture validity. The off, pro-l and wav modes report measurements without imposing the limiter1 ceiling test. Check the off sample peak separately.
- Inspect settings if a control mapping changes. A silent, bypassed or unauthorized reference can invalidate comparisons. The script rejects a gain mismatch. Remaining controls start at the plugin defaults. Review the recorded values against evidence/ before interpreting a new version.

## Independent REAPER run

This exercises installed builds. REAPER chooses scanned plugins by name. It cannot identify an uninstalled build with the same ID. Start REAPER with an empty default template, no master effects and both VST3s scanned. The macOS example opens a new scratch tab. No existing track is edited.

```sh
.venv/bin/python lab.py input runs/reaper
cp compare.lua runs/reaper/
/Applications/REAPER.app/Contents/MacOS/REAPER -nonewinst "$PWD/runs/reaper/compare.lua"
```

After both renders finish, check installed.tsv and pro-l.tsv for normalized and displayed settings. Close the scratch tab without saving. Run the following commands.

```sh
.venv/bin/python lab.py wav runs/host-limiter runs/reaper/installed.wav
.venv/bin/python lab.py wav runs/host-reference runs/reaper/pro-l.wav
```

If a host reports a different frame count, check bounds, tails and sample rate. Do not trim the output to force agreement. See [measured results and limitations](RESULTS.md).

## Recorded material

See [programme calibration, results and rerun commands](PROGRAMME.md) for the two mixes, vocal, guitar and percussion comparison.
