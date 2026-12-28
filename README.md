# limiter1

The suite's limiter (VST3, AU, AAX, CLAP and Standalone), built on [plugkit](https://github.com/Patrick-M-Bourget/plugkit), pinned at `PLUGKIT_TAG` in `plugkit.conf`. It started from plugkit's new-plugin template at v0.16.0. Its spec is the "limiter1 spec" Claude Doc (rev 2).

Full opens at 1100 × 700. The Level view pairs measured gain reduction with output history. Drag the Ceiling line in Level. In any view, drag the marker on OUT or edit Ceiling below GR and OUT by dragging or clicking to type. VU replaces the history with average output needles and a calibration menu. The left DRIVE meter shows the peak after Gain and before limiting, so raising Gain moves it even with unchanged input trim. GR and OUT stay on the right. Choose Loudness beside Level and VU to compare Integrated loudness with a reference. Inspect the last 30 seconds of Short Term history or drag the target line. Gain stays under manual control. Measurements continue across view changes. The Loudness helper flags a pass containing multiple processing settings. Restart for a fresh pass after editing. A held or paused reading adds a short status beside the tabs.

Full places Link and Attack to the left of Gain, Release and Inflate to the right. The A on Release switches Auto Release. Clip sits on the upper right of Gain in both layouts. The footer view icon switches to Compact at 960 × 520. Gain moves beside DRIVE with an active Inflate reading below it. The session recalls the layout, display, Show Momentary and VU calibration.

Unity (=) lives in Out. Delta (Δ) sits beside In, followed by Display for OUT scale and, in Level, history speed. Choose Off under History speed to freeze the Level graph. Style and Quality sit beside Out. The Quality popover lets you edit Lookahead and shows latency in milliseconds and samples. In Loudness, Display can show a second trace for Momentary. Click Unity or Delta, or focus the switch and press Return. Repeat to stop listening. Both stay selected when you close the window. Unity and Delta are excluded when the host flags an offline render. Turn both off before real-time recording or export if the host does not flag the render. Global Bypass is at the right of the header.

## Layout

- `engine/`: the DSP Engine, plain C++ with no JUCE (the `engine_has_no_juce` test checks it): Input trim and pan, the DC filter, plugkit's two-stage limiter with Inflate, Curve and Clip, aligned Mix and the shared Output section, played inside the limiter just before its final peak catch, Dither and Global Bypass. It reports its latency (Lookahead, Oversampling and True Peak) and the level records the editor reads.
- `plugin/` hosts the processor, parameters and session. `Body.cpp` connects the shared PlugKit display, meters and controls. `PluginEditor.cpp` wires the header and footer.
- `presets/factory/`: the eleven Factory Presets, in five groups, bundled into the plugin.
- `tests/`: the Engine tests, the Plugin Shell tests on plugkit's editor harness, and the host check that plugkit's `validate` stage runs on the built VST3 and AU.
- [True Peak regression and Pro-L 2 comparison](tools/true-peak/README.md) covers the offline VST3 test, the REAPER cross-check and reference measurements.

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

`"$PLUGKIT/scripts/check.sh" screens`, or `LIMITER1_SCREENS=<dir> ./build/tests/limiter1_plugin_tests "Snapshots*"`, writes the editor at its default size, limiting a beat, including `full.png`, `full-narrow.png`, `timing-narrow.png`, `full-1200.png`, `full-loudness.png`, `full-delta.png`, `compact.png`, `compact-vu.png` and `compact-loudness.png`. The native PlugKit Gallery also captures VU, Timing, Quality and combined monitoring holds.

## Before the first release

- Check the plugin and manufacturer codes, the bundle ID and the Preset extension: hosts and saved sessions keep them, so they are permanent once released.
