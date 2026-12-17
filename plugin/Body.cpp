#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <limits>
#include <tuple>
#include <utility>

namespace limiter1
{

namespace layout = staple::tokens::layout;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using staple::PillButton;

namespace
{
constexpr std::array targetOrder { Target::streaming, Target::appleMusic, Target::podcast, Target::broadcast, Target::loudMaster, Target::off };

// The level meters' scale: the Peak History Graph's 0 to -36 dB, with room under it.
constexpr double meterLowDb = -48.0, meterHighDb = 0.0;

plugkit::ui::PeakMeter::Config levelConfig (bool number, std::function<juce::Colour (double)> colour = {})
{
    plugkit::ui::PeakMeter::Config config;
    config.lowDb = meterLowDb;
    config.highDb = meterHighDb;
    config.showsNumber = number;
    config.barNames = { "Left", "Right" };
    config.numberColour = std::move (colour);
    return config;
}

// The output's held peak reads green while it stays under the Ceiling, as Pro-L 2's does.
std::function<juce::Colour (double)> heldColour (PluginProcessor& p)
{
    return [&p] (double heldDb) {
        if (heldDb <= p.heldSettings().ceilingDb + 0.05)
            return staple::tokens::colour::meter1;
        return heldDb > 0.0 ? staple::tokens::colour::meterClip : staple::tokens::colour::text1;
    };
}

// The Compact view's peak meter, as Pro-L 2's: lying, -32 to 0 dB with a scale every 4, its held peak at the right.
plugkit::ui::PeakMeter::Config lyingLevelConfig (PluginProcessor& p)
{
    auto config = levelConfig (true, heldColour (p));
    config.orientation = plugkit::ui::PeakMeter::Orientation::lying;
    config.lowDb = -32.0;
    config.scaleStepDb = 4.0;
    return config;
}

plugkit::ui::PeakMeter::Config lyingReductionConfig()
{
    plugkit::ui::PeakMeter::Config config;
    config.orientation = plugkit::ui::PeakMeter::Orientation::lying;
    config.kind = plugkit::ui::PeakMeter::Kind::reduction;
    config.lowDb = -32.0;
    return config;
}

plugkit::ui::PeakMeter::Config reductionConfig()
{
    plugkit::ui::PeakMeter::Config config;
    config.kind = plugkit::ui::PeakMeter::Kind::reduction;
    config.lowDb = -24.0;
    config.barThickness = 10.0f;
    return config;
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
             p, *p.parameterState().getRawParameterValue (ids::globalBypassId)),
      picture (peaks, parameter (ids::ceilingId),
               { [&p] { return p.unityOn(); }, [&p] { return p.deltaOn(); }, [&p] { return p.getMainBusNumOutputChannels() == 1; },
                 [&p] (bool on) { p.setUnity (on); }, [&p] (bool on) { p.setDelta (on); } }),
      gainReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", reductionConfig()),
      input (history, { &LevelRecord::leftInputDb, &LevelRecord::rightInputDb }, "Input", levelConfig (false)),
      output (history, { &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb }, "Output", levelConfig (true, heldColour (p))),
      loudness (p, { .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      target (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      fullControls (stripParameters(), Strip::Variant::full, [&p] (int index) { p.chooseStyle (static_cast<Style> (index)); }),
      compactControls (stripParameters(), Strip::Variant::compact, [&p] (int index) { p.chooseStyle (static_cast<Style> (index)); }),
      lyingOutput (history, { &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb }, "Output", lyingLevelConfig (p)),
      lyingReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", lyingReductionConfig()),
      lyingLoudness (p, { .orientation = plugkit::ui::LoudnessPanel::Orientation::lying,
                          .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      lyingTarget (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      scaleChip ("Meter Scale", plugkit::ui::PeakMeter::scaleNames (plugkit::ui::PeakMeter::standardScales()),
                 [this] { return scaleIndex; }, [this] (int index) { setCompactScale (index); })
{
    setName ("Body");
    // Keep captions on the published PlugKit pin until its next update.
    for (auto* controls : { &fullControls, &compactControls })
    {
        controls->gain().setFaceCaption (controls->gain().labelText());
        controls->ceiling().setFaceCaption (controls->ceiling().labelText());
    }
    peaks.setLoudnessLine ([&p] { return p.readLoudness().shortTerm; });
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

    // What the meters say in the help strip.
    for (auto* meter : { &gainReduction, &lyingReduction })
        staple::setHelp (*meter, "How much the limiter is turning the peaks down; click to reset the held number.", "Gain Reduction");
    staple::setHelp (input, "The level coming in, per channel; click to reset the held number.", "Input");
    for (auto* meter : { &output, &lyingOutput })
        staple::setHelp (*meter, "The level going out, per channel, never above Ceiling; click to reset the held number.", "Output");

    // The Loudness Panel holds the Target chip and Match (Pat, Dec 13: the Target is picked on the loudness meter).
    staple::setHelp (target, "The loudness to aim for", "Target");
    loudness.setTargetChip (&target);
    match.setCompact (std::nullopt);
    staple::setHelp (match, "Sets Gain so the loudness meets the Target", "Match");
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
    staple::setHelp (lyingMatch, "Sets Gain so the loudness meets the Target", "Match");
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
    // Match reaches for the Target: none to reach while it is Off.
    if (const bool targeted = processor.heldSettings().target != Target::off; match.isEnabled() != targeted)
    {
        match.setEnabled (targeted);
        lyingMatch.setEnabled (targeted);
    }
    picture.setGainReduction (gainReduction.shownDb (0));
}

int Body::metersWidth() const
{
    const int levels = meterWidth + metersGap + inputWidth + metersGap + meterWidth;
    return loudnessColumnShown ? levels + metersGap + plugkit::ui::LoudnessPanel::standingWidth : levels;
}

void Body::placeMeters (juce::Rectangle<int> meters)
{
    // The Loudness toggle at the column's foot; over it, Gain Reduction, the input and the output, each with its label
    // under it, and the Loudness Panel at the right.
    const int toggleWidth = loudnessShown.idealWidth();
    loudnessShown.setBounds (meters.removeFromBottom (PillButton::compactHeight).withSizeKeepingCentre (toggleWidth, PillButton::compactHeight)
                                 .withX (meters.getRight() - toggleWidth));
    meters.removeFromBottom (metersGap);
    for (auto [meter, label, width] : { std::tuple<juce::Component*, juce::Component*, int> { &gainReduction, &gainReductionLabel, meterWidth },
                                        std::tuple<juce::Component*, juce::Component*, int> { &input, &inputLabel, inputWidth },
                                        std::tuple<juce::Component*, juce::Component*, int> { &output, &outputLabel, meterWidth } })
    {
        auto strip = meters.removeFromLeft (width);
        meters.removeFromLeft (metersGap);
        label->setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter->setBounds (strip);
    }
    if (loudnessColumnShown)
        loudness.setBounds (meters.withWidth (plugkit::ui::LoudnessPanel::standingWidth));
}

void Body::layOutCompact (juce::Rectangle<int> area)
{
    // The strip across the top, then the meters lying under it, the scale chip at their left.
    compactControls.setBounds (area.removeFromTop (compactControls.idealHeight()));
    area.removeFromTop (lyingGap);
    auto meters = area.removeFromTop (std::max (2 * lyingMeterHeight + lyingGap, plugkit::ui::LoudnessPanel::lyingHeight)).reduced (layout::gap, 0);
    const int chipWidth = std::max (92, scaleChip.getIdealWidth());
    scaleChip.setBounds (meters.removeFromLeft (chipWidth).removeFromTop (staple::tokens::footer::itemHeight));
    meters.removeFromLeft (lyingGap * 2);
    lyingLoudness.setBounds (meters);
    lyingOutput.setBounds (meters.removeFromTop (lyingMeterHeight));
    meters.removeFromTop (lyingGap);
    lyingReduction.setBounds (meters.removeFromTop (lyingMeterHeight));
}

void Body::resized()
{
    auto area = getLocalBounds();
    if (compactShown)
    {
        layOutCompact (area);
        return;
    }
    // The strip along the bottom, full width; above it the display, the meters at its right.
    fullControls.setBounds (area.removeFromBottom (fullControls.idealHeight()));
    area.removeFromBottom (layout::gap);
    placeMeters (area.removeFromRight (metersWidth()));
    area.removeFromRight (layout::gap);
    picture.setBounds (area);
}

} // namespace limiter1
