# Glossary

limiter1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, the dynamics kit's Threshold, Ratio, Transfer Curve, Gate and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where limiter1 narrows or adds to one.

- **Engine**: the DSP, plain C++ with no JUCE (`engine/`).
- **Plugin Shell**: the JUCE processor around the Engine: host parameters, saved state and the editor (`plugin/`).
- **Output Gain**: the level of plugkit's Output section (eq1's): -inf to +36 dB, gliding to each new value. It plays inside the limiter, just before the catch, so the Ceiling is the last word: a cut turns the output down, a boost is caught at the Ceiling.
- **Global Bypass**: plays the input unchanged. It belongs to no Preset or A/B side, and Cmd-B toggles it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`.
- **User Preset**: a Preset the user saved, in Documents/limiter1/Presets.
- **Gain**: how much louder limiter1 drives the input into the limiter, 0 to +24 dB.
- **Ceiling**: the highest peak out, -12 to 0 dB: in dBTP with True Peak on, dBFS with it off. The Ceiling Line on the graph drags it.
- **Target**: a loudness to aim for (Streaming -14, Apple Music -16, Podcast -16, Broadcast -23, Loud master -9 LUFS) or Off, picked on the Target chip under the Loudness Panel ("-14 (Strm)"). The panel's number and bars take their colour from it.
- **Match**: on the Loudness Panel, sets Gain so the loudness meets the Target, as one undo step; greyed while the Target is Off.
- **Loudness toggle**: the pill under the meters that hides or shows the Loudness Panel, giving the display its room. Kept with the session, in no Preset, A/B side or undo step.
- **Advanced tray**: the Full view's tray at the display's bottom-left (plugkit's Display Tray): closed, a « tab; open, a floating card with the controls you tune now and then in captioned groups (Timing, Channel Linking, Inflate, Clip), Release Link on Transients' ring and Inflate Curve on Effect's and » to close it. Whether it is open is kept with the session, in no Preset, A/B side or undo step.
- **Compact strip**: the Compact view's slab: Gain and Ceiling as big knobs either side of the Advanced tray's controls but Clip, the same knobs, rings and Auto icon (`ControlSet`, one for the tray and one for the strip).
- **Meter switch**: the Compact view's TP | Loudness switch, left of the lying meters: the output level over the Gain Reduction, or the Loudness Panel lying down with its own Target chip and Match. The editor's, not saved.
