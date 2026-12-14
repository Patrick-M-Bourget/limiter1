#pragma once

// limiter1's display (the spec's "Level display"): plugkit's Peak History Graph filling the display, as eq1's and gate1's
// graphs do, in its combined layout (one waveform of the louder channel, the Gain Reduction hanging from the top with its
// tags, the Short-term loudness as an orange line), with one Ceiling Line across it to drag the Ceiling, and a top bar as every plugin's picture has one. At the top bar's left, the State
// Light with the Gain Reduction now as a reading ("2.4 dB"), or the word "Clear" while nothing is taken, then Unity and
// Delta as compact pills (plugkit's design system: a display's toggles sit on its top bar). At its right, the Integrated loudness against
// the Target ("Integrated · target −14", then "−14.1 LUFS"), and Match, which sets Gain so the loudness meets the Target;
// both hide while the Target is Off.
//
// Unity and Delta are the processor's, in no Preset, A/B side or undo step (PluginProcessor::setUnity, setDelta).

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/PeakHistoryGraph.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace limiter1
{

class Display final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    Display (PluginProcessor& processor, plugkit::ui::LevelHistory<LevelRecord>& history);

    void paintOverChildren (juce::Graphics& g) override;
    void resized() override;

    // The State Light's word: the Gain Reduction shown now, in dB, or "Clear".
    void setGainReduction (double db);
    juce::String stateText() const { return state; }
    static juce::String stateTextFor (double gainReductionDb);
    // The Integrated loudness against the Target, as the top bar reads it, or nothing while the Target is Off.
    juce::String loudnessLabel() const { return label; }
    juce::String loudnessValue() const { return value; }

    plugkit::ui::PeakHistoryGraph& graph() { return peaks; }
    plugkit::ui::CeilingLine& ceilingLine() { return ceiling; }
    staple::PillButton& unityButton() { return unity; }
    staple::PillButton& deltaButton() { return delta; }
    staple::PillButton& matchButton() { return match; }

    // The top bar's height, the gap under it and the room the Ceiling Line's pill takes over the graph.
    static constexpr int topBarTop = 10, topBarSide = 14, pillGap = 8;
    static constexpr int ceilingRoom = static_cast<int> (plugkit::ui::CeilingLine::pillHeight + plugkit::ui::CeilingLine::pillGap);
    // A Gain Reduction under this reads as Clear.
    static constexpr double clearBelowDb = 0.05;

private:
    // Follows the processor: Unity and Delta as a load or another editor left them, the Target, mono, and the loudness.
    void tick (double seconds) override;
    juce::Rectangle<int> topBar() const;

    PluginProcessor& processor;
    plugkit::ui::PeakHistoryGraph peaks;
    plugkit::ui::CeilingLine ceiling;
    staple::PillButton unity { "Unity" }, delta { "Delta", staple::tokens::colour::dynRange }, match { "Match" };
    juce::String state, label, value;
    bool limiting = false;
};

} // namespace limiter1
