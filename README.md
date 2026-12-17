# limiter1

The suite's limiter (VST3, AU, AAX, CLAP and Standalone), built on [plugkit](https://github.com/Patrick-M-Bourget/plugkit), pinned at `PLUGKIT_TAG` in `plugkit.conf`. It started from plugkit's new-plugin template at v0.16.0. Its spec is the "limiter1 spec" Claude Doc (rev 2).

It has two views, picked on the bottom bar's view icon next to UI Scale or under View in the UI Scale menu (plugkit's Full and Compact views), and opens in Full. In the Full view the level graph fills the window as one combined waveform (the louder channel, the Gain Reduction hanging from the top with its tags, the Short-term loudness as an orange line, and the Ceiling Line across it), Gain runs down its left edge as a slim fader, its value riding on a tag beside the thumb and its track filled to the gain that gets through, and the Advanced tray waits at the graph's bottom-left: its « tab slides out a floating card with Timing (Lookahead, Attack, and Release with its Auto icon above it), Channel Linking (Transients, with Release Link on its ring), Inflate (Effect, with Curve on its ring) and Clip. At its right is the meter column, as Pro-L 2's: Gain Reduction, the input and output levels (the held output peak green while it stays under the Ceiling) and plugkit's Loudness Panel (Short-term, Momentary and Integrated bars, the big number with its reading, pause and restart, the scale chip, the Target chip and Match), with the Loudness toggle under them to hide the panel. The bottom bar holds the set-once options: Global Bypass, the Style dropdown, the Quality readout (its popover holds True Peak, Oversampling, Dither with Noise Shaping, and the DC Filter), the Output readout, the view switch and the UI Scale menu. The Compact view, 960 × 520, has no graph: on the slab, Gain and Ceiling as big knobs either side of the tray's controls but Clip (the same knobs, rings and Auto icon), and under it the meters lying down: the output level over the Gain Reduction, or, picked on the TP | Loudness switch at their left, the Loudness Panel lying down with its own Target chip and Match. Which meters show is the editor's, not saved.

## Layout

- `engine/`: the DSP Engine, plain C++ with no JUCE (the `engine_has_no_juce` test checks it): the DC filter, plugkit's two-stage limiter with Inflate, Curve and Clip, plugkit's Output section (Output Gain, Output Pan, Pan Mode and Phase Invert, as eq1's, without Auto Gain, since Unity does that job), played inside the limiter just before its catch so nothing passes the Ceiling, Dither and Global Bypass. It reports its latency (Lookahead, Oversampling and True Peak) and the level records the editor reads.
- `plugin/`: the Plugin Shell. The host parameters (`Parameters.*`), the processor with its Session (Presets, A/B Compare, undo and redo), Unity, Delta and Match, and the editor on plugkit's Editor Shell: the display (`Display.*`: the Peak History Graph, the Ceiling Line and the top bar with the State Light, Unity and Delta), the meters and controls (`Body.*`), the footer (`PluginEditor.*`) and its Quality popover (`plugkit::ui::QualityPopover`).
- `presets/factory/`: the eleven Factory Presets, in five groups, bundled into the plugin.
- `tests/`: the Engine tests, the Plugin Shell tests on plugkit's editor harness, and the host check that plugkit's `validate` stage runs on the built VST3 and AU.

## What plugkit offers

Before writing a DSP stage, a control, a meter or a test helper, look for it in plugkit. Its `README.md` lists every header under "Every header": the filters, glides, crossfade, delay line, Dry/Wet, oversampling and saturation, the dynamics kit (Transfer Curve, detector, Auto Release, Detection EQ, sidechain delay, Lookahead and the Gate), the taps and meters, the session state, the Analyzer, Staple's controls, the test helpers (signals, measurements, spectra, render checks, allocation counts) and the editor harness. Its `GLOSSARY.md` defines the terms they share. Both are in `.deps/plugkit-src/` once the first build has run, at the `PLUGKIT_TAG` this plugin pins.

## Building and checking

On macOS or Windows (Git Bash), from this folder, with a plugkit checkout at `$PLUGKIT`:

```
"$PLUGKIT/scripts/check.sh" build
"$PLUGKIT/scripts/check.sh" test
"$PLUGKIT/scripts/check.sh" validate
"$PLUGKIT/scripts/check.sh" docs
```

The first build fetches JUCE and plugkit into `.deps/`. From then on the git hooks, which `core.hooksPath` points at `.deps/plugkit-src/.githooks`, build and test before each commit. CI (`.github/workflows/ci.yml`) runs the same stages on every push and pull request.

### Snapshots

`"$PLUGKIT/scripts/check.sh" screens`, or `LIMITER1_SCREENS=<dir> ./build/tests/limiter1_plugin_tests "Snapshots*"`, writes the editor at its default size, limiting a beat, named as eq1's shots are: `full.png` (the tray closed), `full-tray-open.png`, `full-tray-narrow.png` (open at the narrowest window), `full-no-loudness.png` (the Loudness toggle off), `full-delta.png`, `compact.png` (the TP meters) and `compact-loudness.png` (the Loudness Panel lying down).

## Before the first release

- Check the plugin and manufacturer codes, the bundle ID and the Preset extension: hosts and saved sessions keep them, so they are permanent once released.
