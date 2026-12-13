# Glossary

limiter1's own terms. The terms it shares with every plugin on plugkit (Engine, Plugin Shell, Global Bypass, Output Gain, Preset, A/B Compare, the dynamics kit's Threshold, Ratio, Transfer Curve, Gate and the rest) are defined in plugkit's GLOSSARY.md, at the `PLUGKIT_TAG` in `plugkit.conf` (`.deps/plugkit-src/GLOSSARY.md` once built). Define a term here only where limiter1 narrows or adds to one.

- **Engine**: the DSP, plain C++ with no JUCE (`engine/`).
- **Plugin Shell**: the JUCE processor around the Engine: host parameters, saved state and the editor (`plugin/`).
- **Output Gain**: the level applied to the output, -24 dB to +24 dB, gliding to each new value.
- **Global Bypass**: plays the input unchanged. It belongs to no Preset or A/B side, and Cmd-B toggles it.
- **Factory Preset**: a Preset bundled with the plugin, from `presets/factory/`.
- **User Preset**: a Preset the user saved, in Documents/limiter1/Presets.
