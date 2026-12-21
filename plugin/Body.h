#pragma once

// Both layouts share the Gain wheel, display, meter rails and measurement state.
// Compact puts Gain beside the display and hides the other strip controls.

#include "plugkit/ui/LimiterDisplay.h"
#include "plugkit/ui/LimiterStrip.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/LoudnessPanel.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/PeakMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

namespace limiter1
{
using Display = plugkit::ui::LimiterDisplay;
using Strip = plugkit::ui::LimiterStrip;

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    Body (PluginProcessor& processor, plugkit::ui::LevelHistory<LevelRecord>& history);
    ~Body() override;

    void resized() override;

    void setCompact (bool compact);
    bool isCompact() const { return compactShown; }

    Display& display() { return picture; }
    plugkit::ui::PeakMeter& gainReductionMeter() { return gainReduction; }
    plugkit::ui::PeakMeter& inputMeter() { return input; }
    plugkit::ui::PeakMeter& outputMeter() { return output; }
    plugkit::ui::LoudnessPanel& loudnessMeter() { return loudness; }
    staple::ChoiceChip& targetChip() { return target; }
    staple::PillButton& matchButton() { return match; }
    // The Target's short name on its chip and the scale chip ("Strm"), and the chip's text ("−14 (Strm)", "Off").
    static juce::String targetShortName (Target target);
    static juce::String targetChipText (Target target);
    static juce::String targetLufsText (Target target);
    Strip& fullStrip() { return controls; }
    Strip& strip() { return controls; }

private:
    // Follow the processor's live readings, Match availability and saved meter preferences.
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);

    PluginProcessor& processor;
    plugkit::ui::PeakHistoryGraph peaks;
    plugkit::ui::LoudnessPanel loudness;
    Display picture;
    plugkit::ui::PeakMeter gainReduction;
    plugkit::ui::MeterLabel gainReductionLabel { "GR" };
    plugkit::ui::PeakMeter input;
    plugkit::ui::MeterLabel inputLabel { "Drive" };
    plugkit::ui::PeakMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    staple::ChoiceChip target;
    std::optional<plugkit::ui::MatchPlan> shownMatch;
    staple::PillButton match { "Match" };
    Strip::Parameters stripParameters();
    Strip controls;
    bool compactShown = false;
};

} // namespace limiter1
