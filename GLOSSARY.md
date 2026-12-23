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
- **Ceiling**: the highest peak out, -12 to 0 dB: in dBTP with True Peak on, dBFS with it off. Drag the line in Level, or drag or click the value in any display.
- **Target**: a loudness to aim for (Streaming -14, Apple Music -16, Podcast -16, Broadcast -23, Loud master -9 LUFS) or Off, picked on the Target chip under the Loudness Panel ("-14 (Strm)"). The panel's number and bars take their colour from it.
- **Match** adjusts Gain once using the difference between Target and the loudest three-second window since Restart. Unity, Delta and bypass hold measurement and disable Match. Match also requires full Mix and Auto Gain off. A Gain change through Match restarts measurement. Resume if paused and play the full programme to verify Integrated.
- **Auto Gain** offsets the drive on the processed path before Mix. Unity measures loudness for monitoring after the final peak catch.
- **Unity and Delta** affect live playback, including real-time recording. Host-flagged offline renders omit both from the first sample while preserving the listening choices and measurement hold. Turn both off before real-time export or when unsure how the host renders.
- **Loudness** shares a display with Level and VU. The session remembers the selected display and the 0 VU reference.
- **Max true peak** measures the programme since Restart, independently of the resettable OUT reading. Unity, Delta and bypass hold it.
- **Range** measures loudness variation in LU and stays blank until two windows qualify.
- **VU** displays the average output with one needle per channel. The calibration menu sets the sine peak level corresponding to 0 VU.
- **Timing** is the inline drawer to the left of Lookahead. Its double chevron reveals Attack, Release and Auto Release. Release sets the base time when Auto is on.
- **Quality** groups True Peak, DC Filter, Oversampling and Dither. Its latency reading includes Lookahead and reflects the current sample rate.
- **Link** sets transient linking. The outer ring sets Release Link.
- **Compact** places Gain beside DRIVE. Level, VU, Loudness, Ceiling and the vertical meters remain available. Switch to Full to adjust Lookahead, Timing, Link, Inflate or Clip.
