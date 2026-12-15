#pragma once

// limiter1's refined control strip, one per view (limiter1#26 Full A, limiter1#27 Compact A; Pat picked them on the
// limiter1 Claude Design canvas, Dec 14, in reverb1's refined suite look set against FabFilter Pro-L 2's proportions).
// Left to right on plugkit's ControlStrip, with no slab and no bulge:
//   Gain (a large Wheel, its caption and value in its face) | Style (a ViewSelector) over Lookahead, Attack and Release
//   (medium, Release's Auto icon above it) | Transients (small, Release Link on its hairline ring, caption CHANNEL
//   LINKING), Effect (small, Inflate Curve on its ring, caption INFLATE) and Clip (small) | Ceiling (a large Wheel).
// Hairlines part the groups; every name sits on one baseline. Alt-dragging Gain moves the Ceiling the other way, 1:1 in
// dB (limiter1#28, plugkit's LinkedDrag), so the limiter is pushed harder at the same output level.

#include "PluginProcessor.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/LinkedDrag.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/ViewSelector.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>
#include <vector>

namespace limiter1
{

class Strip final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    // Which view's strip: its knob sizes (the refined tiers) and where each control's centre sits across its width.
    enum class Variant
    {
        full,   // 1200 wide: large 120, medium 92, small 56
        compact // 960 wide: Pro-L 2's measured Compact tiers, large 116, medium 80, small 52
    };

    Strip (PluginProcessor& processor, Variant variant);
    ~Strip() override;

    staple::Wheel& gain() { return gainWheel; }
    staple::Wheel& ceiling() { return ceilingWheel; }
    staple::ViewSelector& style() { return styleSelector; }
    // The knob on the host parameter with this ID (Lookahead, Attack, Release, Transient Link, Inflate Effect, Clip),
    // or nullptr.
    staple::LabelledKnob* knob (const juce::String& parameterId);
    staple::ParameterRing& releaseLinkRing() { return *releaseLinkOnRing; }
    staple::ParameterRing& curveRing() { return *curveOnRing; }
    staple::IconButton& autoReleaseButton() { return autoRelease; }
    staple::LinkedDrag& gainAgainstCeiling() { return *linkedDrag; }
    // Its controls in Tab's order, left to right: each knob with its icon before it and its ring after it.
    std::vector<juce::Component*> tabOrder();

    // How tall it wants to be.
    int idealHeight() const;
    // Where the hairlines between the groups fall, in its own coordinates, once laid out.
    const std::array<int, 3>& hairlines() const { return lines; }

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Gain's reading in its face, and the Ceiling's ("−1.0 dBTP" while True Peak is on, else dBFS).
    static juce::String gainText (double db);
    static juce::String ceilingText (double db, bool truePeakOn);

    static constexpr int autoIcon = 24, autoGap = 4, captionHeight = 14, bottomPad = 8;

private:
    void tick (double seconds) override;
    juce::RangedAudioParameter& parameter (const juce::String& id);
    staple::LabelledKnob& addKnob (const juce::String& id, const juce::String& label, float diameter, staple::Icon glyph,
                                   const juce::String& help);

    PluginProcessor& processor;
    const Variant variant;
    staple::ControlStrip ground;
    staple::Wheel gainWheel, ceilingWheel;
    staple::ViewSelector styleSelector { "Style" };
    std::vector<std::unique_ptr<staple::LabelledKnob>> knobs;
    staple::LabelledKnob *lookaheadKnob = nullptr, *attackKnob = nullptr, *releaseKnob = nullptr, *transientLinkKnob = nullptr,
                         *effectKnob = nullptr, *clipKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> releaseLinkOnRing, curveOnRing;
    staple::IconButton autoRelease { "Auto Release", staple::Icon::automatic };
    std::unique_ptr<juce::ButtonParameterAttachment> autoReleaseAttachment;
    std::unique_ptr<staple::LinkedDrag> linkedDrag;
    std::array<int, 3> lines {};
    bool truePeakShown = true;
};

} // namespace limiter1
