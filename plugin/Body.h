#pragma once

// limiter1's editor body, laid out as eq1's and gate1's are (plugkit's design system, "The window, in every plugin"): the
// display (Display.h) fills the body, with the Gain Reduction, Output and Loudness meters at its right, and the controls
// sit on a bell slab floating over the display's foot, centred and no wider than its controls.
//
// Up front, as plugkit's main panel row lays them out (staple::mainPanel, as eq1's Band panel): the Style selector at the
// left, Gain, Ceiling and Inflate as large knobs side by side, each with its reading and a short plain hint, and the
// Target selector at the right, a hairline between each selector and the knobs (Pat's picks, Dec 13: Option 3's three
// knobs, then option 2, Style and Target beside them). A Style picked here sets its own Attack and Release with it, as
// one undo step (PluginProcessor::chooseStyle).
//
// The footer's Advanced (plugkit-ui's FooterAdvanced) widens the slab across the body and opens the advanced row above
// the knobs, in four groups spread evenly (staple::spreadEvenly), each keeping its columns: Character (Curve, Clip);
// Limiting (Attack, Release with its Auto switch under its reading, Transient Link, Release Link); Quality (Lookahead,
// then True Peak, Oversampling and the latency, in ms and samples, with how to have none); and Finish (Dither, Noise
// Shaping and the DC Filter as three matching selectors, Noise Shaping greyed while Dither is off). The small knobs show
// their name and reading, with no hint. Whether the row is open the processor holds and saves with the session, in no
// Preset, A/B side or undo step (PluginProcessor::advancedOpen).

#include "Display.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/GainReductionMeter.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/LoudnessMeter.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ControlSlab.h"
#include "plugkit/ui/staple/controls/HeroControl.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"
#include "plugkit/ui/staple/controls/PillButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
#include "plugkit/ui/staple/controls/Tween.h"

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
    void paintOverChildren (juce::Graphics& g) override;

    // Whether the advanced row shows: the processor's (PluginProcessor::advancedOpen).
    bool isExpanded() const { return processor.advancedOpen(); }
    void setExpanded (bool expanded);
    // Told when the row opens or closes, a restored session's included, so the footer's Advanced follows.
    std::function<void (bool expanded)> onExpandedChange;

    // The latency line and the note under it, as the Quality group reads them now.
    juce::String latencyText() const { return latencyLine; }
    juce::String latencyNoteText() const { return latencyNote; }
    static juce::String latencyTextFor (int samples, double sampleRate);

    Display& display() { return picture; }
    plugkit::ui::GainReductionMeter& gainReductionMeter() { return gainReduction; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    plugkit::ui::LoudnessMeter& loudnessMeter() { return loudness; }
    staple::ControlSlab& controlSlab() { return slab; }
    staple::HeroControl& gainControl() { return gainHero; }
    staple::HeroControl& ceilingControl() { return ceilingHero; }
    staple::HeroControl& inflateControl() { return inflateHero; }
    // The selectors beside the knobs: Style at the left, Target at the right.
    plugkit::ui::FooterSelector& styleSelector() { return style; }
    plugkit::ui::FooterSelector& targetSelector() { return target; }
    // A Target as its selector reads it: its name and its loudness ("Streaming −14"), or "Off".
    static juce::String targetText (Target target);
    // The slide-out panels (staple::SlideOutPanel, eq1's dynamics section), each opened by the » beside its knob's name.
    staple::SlideOutPanel& ceilingPanel() { return ceilingSlideOut; }
    staple::SlideOutPanel& inflatePanel() { return inflateSlideOut; }
    staple::IconButton& ceilingOpener() { return ceilingChevron; }
    staple::IconButton& inflateOpener() { return inflateChevron; }
    bool isCeilingPanelOpen() const { return ceilingSlide.target() > 0.0f; }
    bool isInflatePanelOpen() const { return inflateSlide.target() > 0.0f; }
    void showCeilingPanel (bool open, bool animate);
    void showInflatePanel (bool open, bool animate);
    // The small knob on the host parameter with this ID (Inflate Effect, Inflate Curve, Clip, Attack, Release, Transient
    // Link, Release Link, Lookahead).
    staple::LabelledKnob& labelledKnob (const juce::String& parameterId);
    staple::PillButton& autoReleaseButton() { return autoRelease; }
    staple::PillButton& truePeakButton() { return truePeak; }
    plugkit::ui::FooterSelector& oversamplingSelector() { return oversampling; }
    plugkit::ui::FooterSelector& ditherSelector() { return dither; }
    plugkit::ui::FooterSelector& noiseShapingSelector() { return noiseShaping; }
    plugkit::ui::FooterSelector& dcFilterSelector() { return dcFilter; }

    static constexpr int autoLine = 26, selectorGap = 10, metersGap = 10;
    // Gain, Ceiling and Inflate up front, in plugkit's main panel row (staple::mainPanel).
    static constexpr int heroCount = 3;
    // The space either side of an open slide-out panel, and the room it takes as it opens, as comp1's.
    static constexpr int panelGap = 10;
    static int openPanelWidth() { return staple::tokens::slideOut::width + 2 * panelGap; }
    static constexpr float smallKnob = 44.0f;

private:
    // Follows the processor: the heroes' readings, what is greyed, the Quality group's latency, the State Light's Gain
    // Reduction, and the advanced row a restored session opens or closes.
    void tick (double seconds) override;
    staple::LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& help);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // The advanced row's widths: each group's natural width, left to right.
    std::vector<int> groupWidths();
    // Gain, Ceiling and Inflate side by side, with the room their open panels take.
    int heroesWidth() const;
    int finishBoxWidth();
    void placeStacked (std::vector<juce::Component*> parts, juce::Rectangle<int> area);

    PluginProcessor& processor;
    Display picture;
    plugkit::ui::GainReductionMeter gainReduction;
    plugkit::ui::MeterLabel gainReductionLabel { "GR" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    plugkit::ui::LoudnessMeter loudness;
    plugkit::ui::MeterLabel loudnessLabel { "LUFS" };
    staple::ControlSlab slab { staple::ControlSlab::Shape::bell };

    plugkit::ui::FooterSelector style, target;
    staple::HeroControl gainHero, ceilingHero, inflateHero;
    juce::SliderParameterAttachment gainAttachment, ceilingAttachment, inflateAttachment;

    // Ceiling's panel: Lookahead as the fader, Attack and Release as its knobs, True Peak under the column's top.
    // Inflate's panel: Clip as the fader, over the Gain Reduction it shares, and Curve as its knob.
    staple::SlideOutPanel ceilingSlideOut, inflateSlideOut;
    staple::IconButton ceilingChevron { "Ceiling Panel", staple::Icon::dynamicsOpen }, inflateChevron { "Inflate Panel", staple::Icon::dynamicsOpen };
    staple::PillButton panelTruePeak { "True Peak" };
    std::unique_ptr<staple::ThresholdAttachment> lookaheadFaderAttachment, clipFaderAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> panelAttackAttachment, panelReleaseAttachment, panelCurveAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> panelTruePeakAttachment;
    staple::Tween ceilingSlide { staple::tokens::motion::dur3Ms, 0.0f }, inflateSlide { staple::tokens::motion::dur3Ms, 0.0f };
    void setUpPanels();
    void showPanel (staple::SlideOutPanel& panel, staple::IconButton& chevron, staple::Tween& slide, bool open, bool animate);
    std::vector<std::unique_ptr<staple::LabelledKnob>> knobs;
    staple::LabelledKnob *curveKnob = nullptr, *clipKnob = nullptr, *attackKnob = nullptr, *releaseKnob = nullptr,
                         *transientLinkKnob = nullptr, *releaseLinkKnob = nullptr, *lookaheadKnob = nullptr;
    staple::PillButton autoRelease { "Auto" }, truePeak { "True Peak" };
    std::unique_ptr<juce::ButtonParameterAttachment> autoReleaseAttachment, truePeakAttachment;
    plugkit::ui::FooterSelector oversampling, dither, noiseShaping, dcFilter;
    bool expandedShown = false;
    juce::String latencyLine, latencyNote;

    // The group captions the body draws over the slab, each in its area, in amber.
    struct Words
    {
        enum class Kind
        {
            caption,
        };
        juce::String text;
        juce::Rectangle<int> area;
        Kind kind;
    };
    std::vector<Words> words;
    juce::Rectangle<int> latencyArea, latencyNoteArea;
};

} // namespace limiter1
