#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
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
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Compensate for the Gain wheel on the processed path before Mix and the final peak catch.";
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    const auto* drive = p.parameterState().getRawParameterValue (parameters::gainId);
    return plugkit::ui::PluginFooter::Config::standardOutput (p.parameterState(), parameters::globalBypassId, outputPopoverOptions(),
                                                              [drive] { return -drive->load(); });
}
} // namespace

Footer::Footer (PluginProcessor& p) : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)),
      style (*p.parameterState().getParameter (parameters::styleId), p.session().editHistory(), "Style",
             plugkit::ui::FooterSelector::presetChoice ({ .choose = [&p] (int i) { p.chooseStyle (static_cast<Style> (i)); } })),
      qualityCard ({ *p.parameterState().getParameter (parameters::truePeakId),
                     *p.parameterState().getParameter (parameters::oversamplingId),
                     *p.parameterState().getParameter (parameters::ditherId),
                     *p.parameterState().getParameter (parameters::noiseShapingId),
                     *p.parameterState().getParameter (parameters::dcFilterId),
                     p.parameterState().getParameter (parameters::lookaheadId), [&p] { return p.getSampleRate(); } },
                   p.session().editHistory())
{
    qualityCard.attachTo (quality, *this);
    staple::setHelp (style.chip(), "Changing Style replaces Attack and Release together. Choosing the current style keeps your timing.", "Style");
    addRight (quality);
    addRight (style);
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
    if (const auto text = qualityCard.summary(); quality.getButtonText() != text)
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
    bodyComponent.display().attachFooter (footerComponent, bodyComponent.outputMeter());
    open (bodyComponent, footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The view picked (plugkit's Full and Compact views): the body shows it.
    bodyComponent.setCompact (showsCompactView());
    EditorShell::layOutBody (area);
}

} // namespace limiter1
