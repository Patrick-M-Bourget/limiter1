#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <vector>
#include <cmath>

namespace limiter1
{

namespace
{
// eq1's output popover, with no Output Meter toggle (limiter1's meters always show) and no Auto Gain (Unity, on the
// graph, does that job).
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.ids = plugkit::ui::OutputParameterIds::withoutAutoGain();
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    plugkit::ui::PluginFooter::Config config;
    config.outputGainId = parameters::outputGainId;
    config.read = [&p] {
        const auto settings = p.heldSettings();
        return plugkit::ui::PluginFooter::Reading { settings.output.gainDb, settings.globalBypass };
    };
    config.popover = outputPopoverOptions();
    config.viewSwitch = true;
    return config;
}
} // namespace

juce::String qualityText (const Settings& settings)
{
    juce::StringArray parts;
    if (settings.truePeak)
        parts.add ("TP");
    switch (settings.oversampling)
    {
        case Oversampling::x1: parts.add ("No OS"); break;
        case Oversampling::x2: parts.add ("2x"); break;
        case Oversampling::x4: parts.add ("4x"); break;
        case Oversampling::x8: parts.add ("8x"); break;
    }
    if (settings.dither != DitherDepth::off)
        parts.add (settings.dither == DitherDepth::bits16 ? "16 bit" : "24 bit");
    if (settings.dcFilter)
        parts.add ("DC");
    return parts.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 "));
}

// The Quality summary ("TP · 4x · DC") beside Global Bypass, as on the Full A artboard.
Footer::Footer (PluginProcessor& p) : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)), processor (p),
      qualityCard ({ *p.parameterState().getParameter (parameters::truePeakId),
                     *p.parameterState().getParameter (parameters::oversamplingId),
                     *p.parameterState().getParameter (parameters::ditherId),
                     *p.parameterState().getParameter (parameters::noiseShapingId),
                     *p.parameterState().getParameter (parameters::dcFilterId) },
                   p.session().editHistory())
{
    qualityCard.attachTo (quality, *this);
    addLeft (quality);
    refresh();
}

std::vector<juce::Component*> Footer::items()
{
    std::vector<juce::Component*> visible;
    for (auto* item : getChildren())
        if (item->isVisible() && item->getExplicitFocusOrder() > 0)
            visible.push_back (item);
    std::sort (visible.begin(), visible.end(), [] (auto* a, auto* b) {
        return a->getExplicitFocusOrder() < b->getExplicitFocusOrder();
    });
    return visible;
}

bool Footer::tickItems (const Reading& reading)
{
    bool changed = false;
    if (const auto text = qualityText (processor.heldSettings()); quality.getButtonText() != text)
    {
        quality.setButtonText (text);
        changed = true;
    }
    quality.setNotApplied (reading.notApplied);
    return changed;
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "limiter1", parameters::globalBypassId }),
      history (*this, p),
      bodyComponent (p, history),
      footerComponent (p)
{
    editorTick().add (history);
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    // A view picked in the UI Scale menu's View section or on the footer's Full | Compact switch: either sets the
    // session's view, and the other follows it on the tick.
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    footerComponent.viewSwitch().onPicked = [this] { applyUiScale(); };
    bodyComponent.display().attachFooter (footerComponent, bodyComponent.loudnessToggle());
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The view picked (plugkit's Full and Compact views): the body shows it.
    bodyComponent.setCompact (showsCompactView());
    bodyComponent.setBounds (area);
}

} // namespace limiter1
