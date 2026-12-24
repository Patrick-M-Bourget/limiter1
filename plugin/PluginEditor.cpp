#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/LimiterFooter.h"

namespace limiter1
{

namespace
{
plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    plugkit::ui::OutputPopover::Options options;
    options.ids = plugkit::ui::OutputParameterIds::withoutAutoGain();
    return plugkit::ui::PluginFooter::Config::standardOutput (p.parameterState(), parameters::globalBypassId, options);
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
    plugkit::ui::limiterFooter::mountSettings (*this, qualityCard, style);
    refresh();
}

bool Footer::tickItems (const Reading& reading)
{
    qualityReadout().setNotApplied (reading.notApplied);
    return false;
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
