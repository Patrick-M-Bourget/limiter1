#pragma once

// limiter1's editor body, in plugkit's two views (Session::View, picked in the footer's Full | Compact switch or the UI
// Scale menu; Pat, Dec 13, after FabFilter Pro-L 2; spec "limiter1 UI spec: Full and Compact views").
//
// The Full view, where every instance opens: the display (Display.h) fills the body, with the Gain Reduction, Output and
// Loudness meters at its right. Gain runs down the display's left edge as a slim fader (staple::FaderColumn), its value
// riding on a tag beside the thumb and its name at its foot; the Ceiling is the display's Ceiling Line. The controls you
// tune now and then are in the Advanced tray (staple::DisplayTray), a small tab at the display's bottom-left that slides
// out eq1's floating card over the display's foot, the controls on it in captioned groups (staple::ControlGroups):
// Timing (Lookahead, Attack, Release with its Auto switch under it), Channel Linking (Transients, Release), Inflate
// (Effect, Curve) and Clip. The tray covers only the display, never the meters. Whether it is open the processor holds and
// saves with the session, in no Preset, A/B side or undo step (PluginProcessor::trayOpen). The set-once options (Style,
// True Peak, Oversampling, Dither, the DC Filter) are the bottom bar's.
//
// The Compact view (staple::compactRow) has no display: Gain, Ceiling and Inflate as big knobs on the slab, and the
// meters.

#include "Display.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/LoudnessMeter.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/CompactRow.h"
#include "plugkit/ui/staple/controls/ControlGroups.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/DisplayTray.h"
#include "plugkit/ui/staple/controls/FaderColumn.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

namespace limiter1
{

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    Body (PluginProcessor& processor, plugkit::ui::LevelHistory<LevelRecord>& history);
    ~Body() override;

    void resized() override;

    // Which view it shows: the Compact view's big knobs and meters, or the Full view (the editor's, Session::View).
    void setCompact (bool compact);
    bool isCompact() const { return compactShown; }

    Display& display() { return picture; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return gainReduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    plugkit::ui::LoudnessMeter& loudnessMeter() { return loudness; }
    staple::ControlSlab& controlSlab() { return slab; }
    // The Full view's Gain fader down the display's left edge.
    staple::FaderColumn& gainColumn() { return gainFaderColumn; }
    // The Advanced tray at the display's bottom-left, and its groups (PluginProcessor::trayOpen).
    staple::DisplayTray& advancedTray() { return tray; }
    staple::ControlGroups& trayGroups() { return groups; }
    bool isTrayOpen() const { return tray.isOpen(); }
    void showTray (bool open, bool animate);
    // The Compact view's big knobs.
    staple::HeroControl& compactGainControl() { return bigGain; }
    staple::HeroControl& compactCeilingControl() { return bigCeiling; }
    staple::HeroControl& compactInflateControl() { return bigInflate; }
    // The tray's knob on the host parameter with this ID (Lookahead, Attack, Release, Transient Link, Release Link,
    // Inflate Effect, Inflate Curve, Clip).
    staple::LabelledKnob& labelledKnob (const juce::String& parameterId);
    staple::PillButton& autoReleaseButton() { return autoRelease; }

    static constexpr int metersGap = 10;
    // Gain, Ceiling and Inflate in the Compact view's row (staple::compactRow).
    static constexpr int compactCount = 3;
    static constexpr float smallKnob = 44.0f;
    // The line under Release's name that holds its Auto switch.
    static constexpr int autoLine = 26;
    // The width of each control's cell in the tray.
    static constexpr int trayCell = 64;

private:
    // Follows the processor: the big knobs' readings, the display's Gain Reduction, and the tray a restored session
    // opens or closes.
    void tick (double seconds) override;
    staple::LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& help);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Shows what the view calls for.
    void showWhatIsOpen();
    // The meters in their strip, each with its label under it.
    void placeMeters (juce::Rectangle<int> meters);
    void layOutCompact (juce::Rectangle<int> area);
    static int metersWidth();

    // Release's cell in the tray: its knob, and its Auto switch on the line under its name.
    class StackedCell final : public juce::Component
    {
    public:
        StackedCell (juce::Component& top, juce::Component& under, int underHeight);
        void resized() override;

    private:
        juce::Component &upper, &lower;
        int lowerHeight;
    };

    PluginProcessor& processor;
    Display picture;
    plugkit::ui::GainReductionMeter gainReduction;
    plugkit::ui::MeterLabel gainReductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    plugkit::ui::LoudnessMeter loudness;
    plugkit::ui::MeterLabel loudnessLabel { "LUFS" };
    staple::ControlSlab slab { staple::ControlSlab::Shape::bell };

    staple::FaderColumn gainFaderColumn;
    std::unique_ptr<staple::ThresholdAttachment> gainFaderAttachment;
    staple::HeroControl bigGain, bigCeiling, bigInflate;
    juce::SliderParameterAttachment bigGainAttachment, bigCeilingAttachment, bigInflateAttachment;
    bool compactShown = false;

    std::vector<std::unique_ptr<staple::LabelledKnob>> knobs;
    staple::LabelledKnob *lookaheadKnob = nullptr, *attackKnob = nullptr, *releaseKnob = nullptr, *transientLinkKnob = nullptr,
                         *releaseLinkKnob = nullptr, *effectKnob = nullptr, *curveKnob = nullptr, *clipKnob = nullptr;
    staple::PillButton autoRelease { "Auto" };
    std::unique_ptr<juce::ButtonParameterAttachment> autoReleaseAttachment;
    std::unique_ptr<StackedCell> releaseCell;
    staple::ControlGroups groups;
    staple::DisplayTray tray { "Advanced" };
    bool trayShown = false;
};

} // namespace limiter1
