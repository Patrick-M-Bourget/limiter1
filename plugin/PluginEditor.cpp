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
// The Style selector picks through the processor, so the Style's own Attack and Release come with it.
staple::ChoiceChip::Config styleChip (PluginProcessor& processor)
{
    staple::ChoiceChip::Config config;
    config.choose = [&processor] (int choice) { processor.chooseStyle (static_cast<Style> (choice)); };
    config.steps = false;
    return config;
}

// eq1's output popover, with no Output Meter toggle (limiter1's meters always show), and Auto Gain's tooltip for a
// limiter.
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so you hear what limiting does to the sound, not how much louder it is";
    return options;
}

staple::ChoiceChip::Config targetChip()
{
    staple::ChoiceChip::Config config;
    config.text = config.item = [] (int choice) { return Footer::targetText (static_cast<Target> (choice)); };
    return config;
}
} // namespace

juce::String Footer::targetText (Target target)
{
    const auto& info = infoOf (target);
    if (target == Target::off)
        return info.name;
    // The Targets are whole LUFS, read as the spec names them ("Loud master −9", not "−9.0").
    const auto whole = juce::roundToInt (std::abs (info.lufs));
    return juce::String (info.name) + " " + (info.lufs < 0.0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + juce::String (whole);
}

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style", styleChip (p)),
      target (*p.parameterState().getParameter (parameters::targetId), p.session().editHistory(), "Target", targetChip()),
      popover (p, p.parameterState(), outputPopoverOptions()),
      uiScale (p.session())
{
    setName ("Footer");
    // "Bypassed" fades in beside the power button, and the selectors move over to make room for it.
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
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&style),
                                    static_cast<juce::Component*> (&target), static_cast<juce::Component*> (&advanced),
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
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb + (settings.autoGain ? processor.autoGainDb() : 0.0),
                                                      plugkit::ui::outputGainSilentDb);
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
    row.removeFromRight (footer::gap);
    for (auto* selector : { &style, &target })
    {
        selector->setBounds (row.removeFromLeft (std::min (row.getWidth(), selector->getIdealWidth())));
        row.removeFromLeft (footer::gap);
    }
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
