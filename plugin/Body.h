#pragma once

#include "plugkit/ui/LimiterMeterLayout.h"

// Level, VU and Loudness share the Full display between the DRIVE, GR and OUT meters.
// Compact keeps the same controls with horizontal meters or the Loudness panel.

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

#include <functional>
#include <memory>
#include <optional>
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
    // Match. Loudness occupies the main display.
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

    static constexpr int metersGap = plugkit::ui::limiterMeters::gap;

private:
    // Follows the processor: the display's Gain Reduction, Match's reach, and the Loudness view a restored session
    // opens or closes.
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Shows what the view calls for.
    void showWhatIsOpen();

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
