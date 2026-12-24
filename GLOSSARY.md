# Glossary

limiter1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, the dynamics kit's Threshold, Ratio, Transfer Curve, Gate and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where limiter1 narrows or adds to one.

- **Engine**: the DSP, plain C++ with no JUCE (`engine/`).
- **Plugin Shell**: the JUCE processor around the Engine: host parameters, saved state and the editor (`plugin/`).
- **Output Gain**: the level of plugkit's Output section (eq1's): -inf to +36 dB, gliding to each new value. It plays inside the limiter, just before the catch, so the Ceiling is the last word: a cut turns the output down, a boost is caught at the Ceiling.
- **Global Bypass**: plays the input unchanged. It belongs to no Preset or A/B side, and Cmd-B toggles it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`.
- **User Preset**: a Preset the user saved, in Documents/limiter1/Presets.
- **DRIVE** shows the stereo peak in dBFS after input trim, DC filtering and Gain, before limiting. It is time-aligned with OUT. Click it or press Space with focus to reset its peak hold.
- **Gain**: how much louder limiter1 drives the input into the limiter, 0 to +24 dB.
- **Ceiling**: the highest peak out, -12 to 0 dB: in dBTP with True Peak on, dBFS with it off. Drag the line in Level or the marker on OUT in any display. Click the value below GR and OUT to type.
- **Target** compares Integrated with a preset or custom reference in LUFS. Dragging the line changes only the reference. Off hides the comparison.
- **Integrated** measures the programme since Restart. The graph shows the last 30 seconds of Short Term (3 s) and optionally Momentary (400 ms).
- **Unity (=)** in Out reduces louder playback for comparison after the final peak catch. An equals sign beside Out indicates that Unity is active.
- **Delta (Δ)** beside In plays the difference between the reference and the processed signal.
- **Unity and Delta** affect live playback, including real-time recording. Host-flagged offline renders omit both from the first sample while preserving the listening choices and measurement hold. Turn both off before real-time export or when unsure how the host renders.
- **Loudness** shares a display with Level and VU. The session remembers the selected display and the 0 VU reference.
- **Max true peak** measures the programme since Restart, independently of the resettable OUT reading. Unity, Delta and bypass hold it.
- **Range** measures loudness variation in LU and stays blank until two windows qualify.
- **VU** displays the average output with one needle per channel. The calibration menu sets the sine peak level corresponding to 0 VU.
- **Attack and Release** flank Gain in Full. Release sets the base time when Auto is on.
- **Clip** is the small dial on Gain. Zero switches clipping off.
- **Display** sets the OUT scale across views. In Level, choose a history speed or Off to freeze the graph. In Loudness, show or hide Momentary. VU calibration and the Loudness target stay in their own views.
- **Quality** groups Lookahead, True Peak, DC Filter, Oversampling and Dither. Its latency reading includes Lookahead and reflects the current sample rate.
- **Link** sets transient linking. The outer ring sets Release Link.
- **Compact** places Gain beside DRIVE. Level, VU, Loudness, Ceiling and the vertical meters remain available. Clip stays on Gain. Switch to Full for Link, Attack, Release and Inflate.
