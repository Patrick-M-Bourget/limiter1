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
// The Style selector picks through the processor, so the Style's own Attack and Release come with it.
staple::ChoiceChip::Config styleChip (PluginProcessor& processor)
{
    staple::ChoiceChip::Config config;
    config.choose = [&processor] (int choice) { processor.chooseStyle (static_cast<Style> (choice)); };
    config.steps = false;
    return config;
}

// eq1's output popover, with no Output Meter toggle (limiter1's meters always show) and no Auto Gain (Unity, on the
// graph, does that job).
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.ids = plugkit::ui::OutputParameterIds::withoutAutoGain();
    return options;
}

} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style", styleChip (p)),
      qualityCard (p),
      popover (p, p.parameterState(), outputPopoverOptions()),
      views (p.session()),
      uiScale (p.session())
{
    setName ("Footer");
    // "Bypassed" fades in beside the power button, and the Style dropdown moves over to make room for it.
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    qualityCard.attachTo (quality, *this);
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    popover.attachTo (output, *this);
    int order = 0;
    for (auto* child : items())
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

std::vector<juce::Component*> Footer::items() { return { &bypass, &style, &quality, &output, &views, &uiScale }; }

void Footer::tick (double)
{
    const auto settings = processor.heldSettings();
    bool changed = false;
    if (const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb, plugkit::ui::outputGainSilentDb); output.getButtonText() != text)
    {
        output.setButtonText (text);
        changed = true;
    }
    if (const auto text = qualityText (settings); quality.getButtonText() != text)
    {
        quality.setButtonText (text);
        changed = true;
    }
    if (changed)
        resized();
    output.setNotApplied (settings.globalBypass);
    quality.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    // From the right: the UI Scale menu, the view switch, the Output readout and the Quality readout.
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    row.removeFromRight (footer::gap);
    views.setBounds (row.removeFromRight (views.idealWidth()).withSizeKeepingCentre (views.idealWidth(), staple::SegmentedSwitch::height));
    row.removeFromRight (footer::gap);
    output.setBounds (row.removeFromRight (std::max (footer::outputWidth, output.getIdealWidth())));
    row.removeFromRight (footer::gap);
    quality.setBounds (row.removeFromRight (std::min (row.getWidth(), quality.getIdealWidth())));
    row.removeFromRight (footer::gap);
    style.setBounds (row.removeFromLeft (std::min (row.getWidth(), style.getIdealWidth())));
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
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The view picked (plugkit's Full and Compact views): the body shows it.
    bodyComponent.setCompact (showsCompactView());
    bodyComponent.setBounds (area);
}

} // namespace limiter1
