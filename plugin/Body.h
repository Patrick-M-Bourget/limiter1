#pragma once

// limiter1's editor body, in plugkit's two views (Session::View, picked in the footer's Full | Compact switch or the UI
// Scale menu), in the refined suite look Pat picked on the limiter1 Claude Design canvas (Dec 14: Full A, Compact A).
//
// The Full view, where every instance opens: the input meter before the display (LimiterDisplay.h), Gain Reduction,
// Output and Loudness meters at its right, and the refined strip (LimiterStrip.h) along the bottom: Gain | Style over Timing |
// Channel Linking, Inflate and Clip | Ceiling. The Ceiling is also the display's Ceiling Line.
//
// The Compact view: the same strip at Pro-L 2's measured Compact tiers across the top, and under it the
// meters lying down, the output's peaks and the Gain Reduction, with the scale chip at their left (-48,
// -32, -16 dB, K-14, or Loudness, which shows the lying Loudness Panel with its own Target chip and Match). The chip is
// the editor's own choice, kept in no session.
//
// Each view has its own Strip, the same names and behaviour (the suite's rule: one view's users understand the other).

#include "plugkit/ui/LimiterDisplay.h"
#include "plugkit/ui/LimiterStrip.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/LoudnessPanel.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/PeakMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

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

    // Which view it shows: the Compact view's strip and lying meters, or the Full view (the editor's, Session::View).
    void setCompact (bool compact);
    bool isCompact() const { return compactShown; }

    Display& display() { return picture; }
    // The meter column: Gain Reduction, the input and output levels, and the Loudness Panel with its Target chip and
    // Match. Loudness visibility lives in the footer.
    plugkit::ui::PeakMeter& gainReductionMeter() { return gainReduction; }
    plugkit::ui::PeakMeter& inputMeter() { return input; }
    plugkit::ui::PeakMeter& outputMeter() { return output; }
    plugkit::ui::LoudnessPanel& loudnessMeter() { return loudness; }
    staple::ChoiceChip& targetChip() { return target; }
    staple::PillButton& matchButton() { return match; }
    staple::PillButton& loudnessToggle() { return loudnessShown; }
    // The Target's short name on its chip and the scale chip ("Strm"), and the chip's text ("−14 (Strm)", "Off").
    static juce::String targetShortName (Target target);
    static juce::String targetChipText (Target target);
    static juce::String targetLufsText (Target target);
    // Each view's strip, and the one showing.
    Strip& fullStrip() { return fullControls; }
    Strip& compactStrip() { return compactControls; }
    Strip& strip() { return compactShown ? compactControls : fullControls; }

    // The Compact view's lying meters: the output's peaks and the Gain Reduction, or the Loudness Panel with its own
    // Target chip and Match, as the scale chip at their left picks.
    plugkit::ui::PeakMeter& compactPeakMeter() { return lyingOutput; }
    plugkit::ui::PeakMeter& compactReductionMeter() { return lyingReduction; }
    plugkit::ui::LoudnessPanel& compactLoudnessMeter() { return lyingLoudness; }
    staple::ChoiceChip& compactTargetChip() { return lyingTarget; }
    staple::PillButton& compactMatchButton() { return lyingMatch; }
    staple::ChoiceChip& compactScaleChip() { return scaleChip; }
    int compactScale() const { return scaleIndex; }
    void setCompactScale (int index);
    bool compactShowsLoudness() const;
    void showCompactLoudness (bool loudness);

    static constexpr int metersGap = 8;
    // The level meters' width; the input's, which has no number, is narrower.
    static constexpr int meterWidth = 34, inputWidth = 20;
    // The Compact view's lying meters: each peak meter's height, and the gap round them.
    static constexpr int lyingMeterHeight = 34, lyingGap = 10;

private:
    // Follows the processor: the display's Gain Reduction, Match's reach, and the loudness column a restored session
    // opens or closes.
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Shows what the view calls for.
    void showWhatIsOpen();
    // The meters in their strip, each with its label under it.
    void placeMeters (juce::Rectangle<int> meters);
    void layOutCompact (juce::Rectangle<int> area);
    int metersWidth() const;
    void showLoudness (bool shown);

    PluginProcessor& processor;
    plugkit::ui::PeakHistoryGraph peaks;
    Display picture;
    plugkit::ui::PeakMeter gainReduction;
    plugkit::ui::MeterLabel gainReductionLabel { "GR" };
    plugkit::ui::PeakMeter input;
    plugkit::ui::MeterLabel inputLabel { "In" };
    plugkit::ui::PeakMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    plugkit::ui::LoudnessPanel loudness;
    staple::ChoiceChip target;
    staple::PillButton match { "Match" }, loudnessShown { "Loudness" };
    bool loudnessColumnShown = true;
    Strip::Parameters stripParameters();
    Strip fullControls, compactControls;
    plugkit::ui::PeakMeter lyingOutput, lyingReduction;
    plugkit::ui::LoudnessPanel lyingLoudness;
    staple::ChoiceChip lyingTarget;
    staple::PillButton lyingMatch { "Match" };
    staple::ChoiceChip scaleChip;
    int scaleIndex = 1;
    bool compactShown = false;
};

} // namespace limiter1
