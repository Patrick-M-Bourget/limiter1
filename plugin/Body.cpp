#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/LimiterMeterLayout.h"
#include "plugkit/ui/staple/Help.h"

#include <array>
#include <cmath>

namespace limiter1
{

namespace ids = parameters;

namespace
{
constexpr std::array targetOrder { Target::streaming, Target::appleMusic, Target::podcast, Target::broadcast, Target::loudMaster, Target::off };

namespace meters = plugkit::ui::limiterMeters;
using Orientation = plugkit::ui::PeakMeter::Orientation;

plugkit::ui::PeakMeter::Config outputConfig (PluginProcessor& p)
{
    return meters::outputConfig (Orientation::standing, [&p] { return p.heldSettings().ceilingDb; },
                                 [&p] (int ch) { return p.meterPeakDb (ch); }, [&p] { return p.meterTruePeak(); });
}

staple::ChoiceChip::Config targetChipConfig()
{
    staple::ChoiceChip::Config config;
    config.text = [] (int choice) { return Body::targetChipText (targetOrder[static_cast<size_t> (choice)]); };
    config.item = [] (int choice) {
        const auto t = targetOrder[static_cast<size_t> (choice)];
        return t == Target::off ? juce::String ("Off") : juce::String (infoOf (t).name) + " " + Body::targetLufsText (t);
    };
    return config;
}
} // namespace

Body::Body (PluginProcessor& p, plugkit::ui::LevelHistory<LevelRecord>& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      peaks (history, &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb, &LevelRecord::leftInputDb, &LevelRecord::rightInputDb,
             p, *p.parameterState().getRawParameterValue (ids::globalBypassId), &LevelRecord::gainReductionDb),
      loudness (p, { .orientation = plugkit::ui::LoudnessPanel::Orientation::lying,
                       .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      picture (peaks, parameter (ids::ceilingId),
               { [&p] { return p.unityOn(); }, [&p] { return p.deltaOn(); }, [&p] { return p.getMainBusNumOutputChannels() == 1; },
                 [&p] (bool on) { p.setUnity (on); }, [&p] (bool on) { p.setDelta (on); } }, &loudness),
      gainReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", meters::reductionConfig (Orientation::standing)),
      input (history, { &LevelRecord::leftInputDb, &LevelRecord::rightInputDb }, "Input", meters::inputConfig()),
      output ("Output", outputConfig (p)),
      target (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      controls (stripParameters(), picture.ceilingLine())
{
    setName ("Body");
    staple::setHelp (input, "Peak after Gain, before limiting. Click or press Space to reset the peak.", "Input");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&input),
                                static_cast<juce::Component*> (&inputLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&controls) })
        addAndMakeVisible (*c);

    staple::setHelp (target, "The loudness to aim for", "Target");
    loudness.setTargetChip (&target);
    match.setCompact (std::nullopt);
    match.onClick = [this] { processor.match(); };
    loudness.setAccessory (&match);
    picture.onViewChanged = [this] (int view) { processor.setMeterView (view); };
    picture.vuMeter().onReferenceChanged = [this] (int index) { processor.setVuReference (index); };

    input.setExplicitFocusOrder (1);
    picture.setExplicitFocusOrder (2);
    controls.setExplicitFocusOrder (3);
    gainReduction.setExplicitFocusOrder (4);
    output.setExplicitFocusOrder (5);
    tick (0.0);
}

Body::~Body() = default;

Strip::Parameters Body::stripParameters()
{
    return { parameter (ids::gainId), parameter (ids::ceilingId), parameter (ids::lookaheadId), parameter (ids::attackId),
             parameter (ids::releaseId), parameter (ids::transientLinkId), parameter (ids::releaseLinkId), parameter (ids::inflateEffectId),
             parameter (ids::inflateCurveId), parameter (ids::clipId), parameter (ids::autoReleaseId), parameter (ids::truePeakId),
             dynamic_cast<juce::AudioParameterChoice&> (parameter (ids::styleId)) };
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

juce::String Body::targetShortName (Target t)
{
    switch (t)
    {
        case Target::streaming: return "Strm";
        case Target::appleMusic: return "Apple";
        case Target::podcast: return "Pod";
        case Target::broadcast: return "Bcast";
        case Target::loudMaster: return "Loud";
        case Target::off: break;
    }
    return {};
}

juce::String Body::targetChipText (Target t)
{
    if (t == Target::off)
        return "Off";
    return targetLufsText (t) + " (" + targetShortName (t) + ")";
}

juce::String Body::targetLufsText (Target t)
{
    // Whole LUFS with the true minus sign, as the suite writes a negative value ("−14").
    const int lufs = juce::roundToInt (infoOf (t).lufs);
    return (lufs < 0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (lufs));
}

void Body::setCompact (bool compact)
{
    if (compact == compactShown)
        return;
    compactShown = compact;
    // Compact moves the wheel ahead of the graph in the visual and keyboard order.
    picture.setExplicitFocusOrder (compact ? 3 : 2);
    controls.setExplicitFocusOrder (compact ? 2 : 3);
    resized();
    repaint();
}

void Body::tick (double)
{
    picture.setView (processor.meterView());
    picture.vuMeter().setReferenceIndex (processor.vuReference());
    if (const auto plan = processor.matchPlan(); shownMatch != plan)
    {
        shownMatch = plan;
        loudness.setMatchPlan (plan);
        using State = plugkit::ui::MatchPlan::State;
        const auto help = plugkit::ui::matchHelp (plan);
        loudness.pauseButton().setEnabled (plan.state != State::monitoring);
        match.setEnabled (plan.state == State::ready);
        staple::setHelp (match, help, "Match");
        // A disabled button is skipped by Tab. Keep its explanation on the adjacent selector.
        staple::setHelp (target, plan.state == State::ready ? "The loudness to aim for" : "Match unavailable. " + help, "Target");
    }
    picture.ceilingLine().setTruePeak (processor.heldSettings().truePeak);
    const auto reading = processor.readLoudness();
    picture.vuMeter().setLevels (processor.vuLevels(), processor.getMainBusNumOutputChannels() == 1);
    picture.setLoudness (reading.shortTerm, reading.integrated, processor.loudnessPaused());
    picture.setGainReduction (gainReduction.shownDb (0));
}

void Body::resized()
{
    meters::layout (compactShown, getLocalBounds(), controls, picture, input, inputLabel,
                    gainReduction, gainReductionLabel, output, outputLabel);
}

} // namespace limiter1
