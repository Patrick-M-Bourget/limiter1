#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <limits>

namespace limiter1
{

namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using staple::PillButton;

namespace
{
constexpr std::array targetOrder { Target::streaming, Target::appleMusic, Target::podcast, Target::broadcast, Target::loudMaster, Target::off };

namespace meters = plugkit::ui::limiterMeters;
using Orientation = plugkit::ui::PeakMeter::Orientation;

plugkit::ui::PeakMeter::Config outputConfig (PluginProcessor& p, Orientation orientation)
{
    return meters::outputConfig (orientation, [&p] { return p.heldSettings().ceilingDb; },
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
      picture (peaks, parameter (ids::ceilingId),
               { [&p] { return p.unityOn(); }, [&p] { return p.deltaOn(); }, [&p] { return p.getMainBusNumOutputChannels() == 1; },
                 [&p] (bool on) { p.setUnity (on); }, [&p] (bool on) { p.setDelta (on); } }),
      gainReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", meters::reductionConfig (Orientation::standing)),
      input (history, { &LevelRecord::leftInputDb, &LevelRecord::rightInputDb }, "Input", meters::inputConfig()),
      output ("Output", outputConfig (p, Orientation::standing)),
      loudness (p, { .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      target (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      fullControls (stripParameters(), Strip::Variant::full),
      compactControls (stripParameters(), Strip::Variant::compact),
      lyingOutput ("Output", outputConfig (p, Orientation::lying)),
      lyingReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", meters::reductionConfig (Orientation::lying)),
      lyingLoudness (p, { .orientation = plugkit::ui::LoudnessPanel::Orientation::lying,
                          .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      lyingTarget (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      scaleChip ("Meter Scale", plugkit::ui::PeakMeter::scaleNames (plugkit::ui::PeakMeter::standardScales()),
                 [this] { return scaleIndex; }, [this] (int index) { setCompactScale (index); })
{
    setName ("Body");
    output.shareResetWith (lyingOutput);
    gainReduction.shareResetWith (lyingReduction);
    staple::setHelp (input, "Peak after Gain, before limiting. Click or press Space to reset the peak.", "Input");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&input),
                                static_cast<juce::Component*> (&inputLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessShown), static_cast<juce::Component*> (&fullControls) })
        addAndMakeVisible (*c);
    for (juce::Component* c : { static_cast<juce::Component*> (&compactControls), static_cast<juce::Component*> (&lyingOutput),
                                static_cast<juce::Component*> (&lyingReduction), static_cast<juce::Component*> (&lyingLoudness),
                                static_cast<juce::Component*> (&scaleChip) })
        addChildComponent (*c);

    // The Loudness Panel holds the Target chip and Match (Pat, Dec 13: the Target is picked on the loudness meter).
    staple::setHelp (target, "The loudness to aim for", "Target");
    loudness.setTargetChip (&target);
    match.setCompact (std::nullopt);
    match.onClick = [this] { processor.match(); };
    loudness.setAccessory (&match);
    // The Loudness toggle under the meters hides the loudness column, giving the display its room.
    loudnessShown.setCompact (std::nullopt);
    loudnessShown.setClickingTogglesState (true);
    staple::setHelp (loudnessShown, "Shows or hides the loudness meter", "Loudness");
    loudnessShown.onClick = [this] { showLoudness (loudnessShown.getToggleState()); };

    // The Compact view's lying Loudness Panel has its own Target chip and Match, as the Full view's has.
    staple::setHelp (lyingTarget, "The loudness to aim for", "Target");
    lyingLoudness.setTargetChip (&lyingTarget);
    lyingMatch.setCompact (std::nullopt);
    lyingMatch.onClick = [this] { processor.match(); };
    lyingLoudness.setAccessory (&lyingMatch);
    staple::setHelp (scaleChip, "Zooms the meters, or switches them to the loudness", "Meter Scale");

    // Tab goes as the eye does: the display's top bar and Ceiling Line, the strip left to right, then the meter column;
    // in the Compact view, its strip, the scale chip and the meters.
    std::vector<juce::Component*> order { &picture };
    for (auto* c : fullControls.tabOrder())
        order.push_back (c);
    for (juce::Component* c : { static_cast<juce::Component*> (&gainReduction), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&loudness), static_cast<juce::Component*> (&loudnessShown) })
        order.push_back (c);
    for (auto* c : compactControls.tabOrder())
        order.push_back (c);
    for (juce::Component* c : { static_cast<juce::Component*> (&scaleChip), static_cast<juce::Component*> (&lyingOutput),
                                static_cast<juce::Component*> (&lyingReduction), static_cast<juce::Component*> (&lyingLoudness) })
        order.push_back (c);
    int index = 0;
    for (auto* c : order)
        c->setExplicitFocusOrder (++index);

    setCompactScale (scaleIndex);
    showLoudness (processor.loudnessShown());
    showWhatIsOpen();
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

void Body::setCompactScale (int index)
{
    // The meters' scale; Loudness, the last, shows the lying Loudness Panel in their place.
    const auto scales = plugkit::ui::PeakMeter::standardScales();
    scaleIndex = juce::jlimit (0, static_cast<int> (scales.size()) - 1, index);
    const auto& scale = scales[static_cast<size_t> (scaleIndex)];
    if (! scale.loudness)
    {
        lyingOutput.setScale (scale);
        lyingReduction.setScale (scale);
    }
    showWhatIsOpen();
    resized();
    repaint();
}

bool Body::compactShowsLoudness() const
{
    return plugkit::ui::PeakMeter::standardScales()[static_cast<size_t> (scaleIndex)].loudness;
}

void Body::showCompactLoudness (bool shown)
{
    const auto scales = plugkit::ui::PeakMeter::standardScales();
    setCompactScale (shown ? static_cast<int> (scales.size()) - 1 : 1);
}

void Body::showLoudness (bool shown)
{
    processor.setLoudnessShown (shown);
    loudnessColumnShown = shown;
    loudnessShown.setToggleState (shown, juce::dontSendNotification);
    showWhatIsOpen();
    resized();
    repaint();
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
    showWhatIsOpen();
    resized();
    repaint();
}

void Body::showWhatIsOpen()
{
    const bool full = ! compactShown;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&fullControls),
                                static_cast<juce::Component*> (&gainReduction), static_cast<juce::Component*> (&gainReductionLabel),
                                static_cast<juce::Component*> (&input), static_cast<juce::Component*> (&inputLabel),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&outputLabel),
                                static_cast<juce::Component*> (&loudnessShown) })
        c->setVisible (full);
    picture.speedSelector().setVisible (full);
    loudness.setVisible (full && loudnessColumnShown);
    compactControls.setVisible (compactShown);
    scaleChip.setVisible (compactShown);
    const bool lyingLoud = compactShowsLoudness();
    lyingOutput.setVisible (compactShown && ! lyingLoud);
    lyingReduction.setVisible (compactShown && ! lyingLoud);
    lyingLoudness.setVisible (compactShown && lyingLoud);
}

void Body::tick (double)
{
    if (loudnessColumnShown != processor.loudnessShown())
        showLoudness (processor.loudnessShown());
    if (const auto plan = processor.matchPlan(); shownMatch != plan)
    {
        shownMatch = plan;
        using State = plugkit::ui::MatchPlan::State;
        const auto help = plugkit::ui::matchHelp (plan);
        for (auto* panel : { &loudness, &lyingLoudness })
            panel->pauseButton().setEnabled (plan.state != State::monitoring);
        for (auto* button : { &match, &lyingMatch })
        {
            button->setEnabled (plan.state == State::ready);
            staple::setHelp (*button, help, "Match");
        }
        // A disabled button is skipped by Tab. Keep its explanation on the adjacent selector.
        for (auto* chip : { &target, &lyingTarget })
            staple::setHelp (*chip, plan.state == State::ready ? "The loudness to aim for" : "Match unavailable. " + help, "Target");
    }
    picture.ceilingLine().setTruePeak (processor.heldSettings().truePeak);
    const auto reading = processor.readLoudness();
    picture.vuMeter().setLevels (processor.vuLevels(), processor.getMainBusNumOutputChannels() == 1);
    picture.setLoudness (reading.shortTerm, reading.integrated, processor.loudnessPaused());
    picture.setGainReduction (gainReduction.shownDb (0));
}

void Body::resized()
{
    auto area = getLocalBounds();
    if (compactShown)
    {
        compactControls.setBounds (area.removeFromTop (compactControls.idealHeight()));
        plugkit::ui::limiterMeters::compact (area, scaleChip, scaleChip.getIdealWidth(), lyingOutput, lyingReduction, lyingLoudness);
        return;
    }
    fullControls.setBounds (area.removeFromBottom (fullControls.idealHeight()));
    plugkit::ui::limiterMeters::full (area, picture, input, inputLabel, gainReduction, gainReductionLabel, output, outputLabel, loudness);
}

} // namespace limiter1
