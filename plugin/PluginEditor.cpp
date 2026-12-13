#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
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
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      popover (p, p.parameterState(), outputPopoverOptions()),
      uiScale (p.session())
{
    setName ("Footer");
    // "Bypassed" fades in beside the power button.
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    popover.attachTo (output, *this);
    // Left to right.
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&advanced),
                                    static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&uiScale) })
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

void Footer::tick (double)
{
    const auto settings = processor.heldSettings();
    const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb, plugkit::ui::outputGainSilentDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    row.removeFromRight (footer::gap);
    output.setBounds (row.removeFromRight (std::max (footer::outputWidth, output.getIdealWidth())));
    row.removeFromRight (footer::gap);
    advanced.setBounds (row.removeFromRight (advanced.getIdealWidth()));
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
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    // The footer's Advanced opens and closes the body's advanced row, and shows it open or closed as the body does,
    // a restored session included.
    footerComponent.advancedToggle().onToggle = [this] (bool open) { bodyComponent.setExpanded (open); };
    bodyComponent.onExpandedChange = [this] (bool expanded) { footerComponent.advancedToggle().setOpen (expanded); };
    footerComponent.advancedToggle().setOpen (bodyComponent.isExpanded());
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace limiter1
