#pragma once

// limiter1's fine controls in their captioned groups (staple::ControlGroups), one set for each view so that a control has
// the same name, look and behaviour in both (the suite's rule: one view's users understand the other): Timing
// (Lookahead, Attack, and Release with its Auto icon above it), Channel Linking (Transients, with Release Link on its
// ring), Inflate (Effect, with Curve on its ring), and, in the Full view's Advanced tray only, Clip. The rings are
// plugkit's ParameterRing (Pat, Dec 14: one knob for a value in its centre and another around it, as eq1's band Gain
// with its Dynamic Range ring); the Auto icon is plugkit's, above the knob it belongs to.

#include "PluginProcessor.h"
#include "plugkit/ui/staple/controls/ControlGroups.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/LabelledKnob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace limiter1
{

class ControlSet final
{
public:
    ControlSet (PluginProcessor& processor, bool withClip);
    ~ControlSet();

    staple::ControlGroups& groups() { return rows; }
    // The knob on the host parameter with this ID (Lookahead, Attack, Release, Transient Link, Inflate Effect, and Clip
    // where it has one), or nullptr; and the rings on two of them: Release Link on Transients', Inflate Curve on Effect's.
    staple::LabelledKnob* knob (const juce::String& parameterId);
    staple::ParameterRing& releaseLinkRing() { return *releaseLinkOnRing; }
    staple::ParameterRing& curveRing() { return *curveOnRing; }
    staple::IconButton& autoReleaseButton() { return autoRelease; }
    // Its controls in Tab's order: each knob, its icon before it and its ring after it.
    std::vector<juce::Component*> tabOrder();

    // Lays its cells out as wide as cellWidth, or narrower down to narrowestCell, so the groups fit in room.
    void fit (int room);

    // The width of a cell, and the narrowest it goes; a knob with a ring takes its ring's room as well.
    static constexpr int cellWidth = 64, narrowestCell = 48;
    // The Auto icon's side (HeroControl's top icons') and the gap under it.
    static constexpr int autoIcon = 24, autoGap = 2;
    static constexpr float smallKnob = 44.0f;

private:
    // A knob's cell: the knob, with a toggle icon above it (Release's Auto) or a ParameterRing over its dial's lane.
    class Cell;

    staple::LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& help);
    juce::RangedAudioParameter& parameter (const juce::String& id);

    PluginProcessor& processor;
    std::vector<std::unique_ptr<staple::LabelledKnob>> knobs;
    staple::LabelledKnob *lookaheadKnob = nullptr, *attackKnob = nullptr, *releaseKnob = nullptr, *transientLinkKnob = nullptr,
                         *effectKnob = nullptr, *clipKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> releaseLinkOnRing, curveOnRing;
    staple::IconButton autoRelease { "Auto Release", staple::Icon::automatic };
    std::unique_ptr<juce::ButtonParameterAttachment> autoReleaseAttachment;
    std::vector<std::unique_ptr<Cell>> cells;
    staple::ControlGroups rows;
};

} // namespace limiter1
