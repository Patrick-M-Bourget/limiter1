#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/CompactRow.h"
#include "plugkit/ui/staple/controls/MainPanelRow.h"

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
using staple::LabelledKnob;
using staple::PillButton;
using staple::ControlGroups;

namespace
{
juce::String gainText (double db) { return valueText::signedDb (db); }

// The Ceiling in dBTP while True Peak is on, else in dBFS (the spec's "Ceiling").
juce::String ceilingText (double db, bool truePeakOn)
{
    return valueText::signedDb (db, { .unit = false }) + (truePeakOn ? " dBTP" : " dBFS");
}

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
      picture (p, history),
      gainReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", reductionConfig()),
      input (history, { &LevelRecord::leftInputDb, &LevelRecord::rightInputDb }, "Input", levelConfig (false)),
      output (history, { &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb }, "Output", levelConfig (true, heldColour (p))),
      loudness (p, { .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      target (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      gainFaderColumn ("Gain", "How much louder", parameterRanges::gain.low, parameterRanges::gain.high),
      trayed (p, true),
      bigGain ("Gain", "How much louder", staple::tokens::knob::hero),
      bigCeiling ("Ceiling", "Highest peak out", staple::tokens::knob::hero),
      bigGainAttachment (parameter (ids::gainId), bigGain.knob()),
      bigCeilingAttachment (parameter (ids::ceilingId), bigCeiling.knob()),
      stripped (p, false),
      lyingOutput (history, { &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb }, "Output", lyingLevelConfig (p)),
      lyingReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", lyingReductionConfig()),
      lyingLoudness (p, { .orientation = plugkit::ui::LoudnessPanel::Orientation::lying,
                          .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      lyingTarget (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      meterSwitch ("Meters", { "TP", "Loudness" }, [this] (int choice) { showCompactLoudness (choice == 1); })
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&input),
                                static_cast<juce::Component*> (&inputLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessShown), static_cast<juce::Component*> (&gainFaderColumn),
                                static_cast<juce::Component*> (&tray) })
        addAndMakeVisible (*c);
    for (juce::Component* c : { static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&bigGain),
                                static_cast<juce::Component*> (&bigCeiling), static_cast<juce::Component*> (&stripped.groups()),
                                static_cast<juce::Component*> (&lyingOutput), static_cast<juce::Component*> (&lyingReduction),
                                static_cast<juce::Component*> (&lyingLoudness), static_cast<juce::Component*> (&meterSwitch) })
        addChildComponent (*c);

    // Gain down the display's left edge, its value riding beside the thumb, its track filled to the gain that gets through.
    {
        auto& fader = gainFaderColumn.fader();
        // The tag reads the number alone ("+10.5"), as Pro-L 2's does, so it fits beside the thumb in the column.
        fader.textFromValueFunction = [] (double db) { return valueText::signedDb (db, { .unit = false }); };
        fader.valueFromTextFunction = [this] (const juce::String& t) {
            auto& gain = parameter (ids::gainId);
            return static_cast<double> (gain.convertFrom0to1 (gain.getValueForText (t)));
        };
        // The track fills to the gain that reaches the output now: Gain less the Gain Reduction taking it back.
        fader.readLevel = [this] { return processor.heldSettings().gainDb - gainReduction.shownDb (0); };
        gainFaderAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gainId), nullptr, &processor.session().editHistory());
        gainFaderColumn.setValueRides (true);
        // A double-click returns Gain's default (0 dB), not the fader's top, as every knob's does.
        auto& gain = parameter (ids::gainId);
        fader.setDoubleClickReturnValue (true, gain.convertFrom0to1 (gain.getDefaultValue()));
    }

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

    // The big knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them.
    for (auto [hero, id] : { std::pair { &bigGain, ids::gainId }, std::pair { &bigCeiling, ids::ceilingId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

    // The tray's controls on its card (fitTray).
    tray.onToggled = [this] (bool open) { showTray (open, true); };

    // The Compact view's lying Loudness Panel has its own Target chip and Match, as the Full view's has.
    staple::setHelp (lyingTarget, "The loudness to aim for", "Target");
    lyingLoudness.setTargetChip (&lyingTarget);
    lyingMatch.setCompact (std::nullopt);
    staple::setHelp (lyingMatch, "Sets Gain so the loudness meets the Target", "Match");
    lyingMatch.onClick = [this] { processor.match(); };
    lyingLoudness.setAccessory (&lyingMatch);
    staple::setHelp (meterSwitch, "Shows the true peaks and Gain Reduction, or the loudness", "Meters");

    // Tab goes as the eye does: the display's top bar and Ceiling Line, the Gain fader, the tray's tab, its controls
    // left to right and its », then the meter column; in the Compact view, Gain, the strip's controls, Ceiling, the
    // meters' switch and the meters.
    std::vector<juce::Component*> order { &picture, &gainFaderColumn.fader(), &tray.openTab() };
    for (auto* c : trayed.tabOrder())
        order.push_back (c);
    for (juce::Component* c : { static_cast<juce::Component*> (&tray.closeTab()), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessShown), static_cast<juce::Component*> (&bigGain.knob()) })
        order.push_back (c);
    for (auto* c : stripped.tabOrder())
        order.push_back (c);
    for (juce::Component* c : { static_cast<juce::Component*> (&bigCeiling.knob()), static_cast<juce::Component*> (&meterSwitch),
                                static_cast<juce::Component*> (&lyingOutput), static_cast<juce::Component*> (&lyingReduction),
                                static_cast<juce::Component*> (&lyingLoudness) })
        order.push_back (c);
    int index = 0;
    for (auto* c : order)
        c->setExplicitFocusOrder (++index);

    showTray (processor.trayOpen(), false);
    showLoudness (processor.loudnessShown());
    showWhatIsOpen();
    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::labelledKnob (const juce::String& parameterId)
{
    auto* knob = trayed.knob (parameterId);
    jassert (knob != nullptr);
    return *knob;
}

void Body::showTray (bool open, bool animate)
{
    processor.setTrayOpen (open);
    trayShown = open;
    tray.setOpen (open, animate);
}

void Body::fitTray (int displayWidth)
{
    // The cells narrowed as far as they go so the card fits on a narrow display (ControlSet::fit).
    auto& groups = trayed.groups();
    trayed.fit (displayWidth - 2 * staple::DisplayTray::margin - staple::DisplayTray::paddingX - staple::DisplayTray::paddingRight);
    const juce::Point<int> size { groups.idealWidth(), groups.idealHeight() };
    if (tray.content() != &groups || groups.getWidth() != size.x || groups.getHeight() != size.y)
        tray.setContent (&groups, size);
}

void Body::showCompactLoudness (bool shown)
{
    compactLoudness = shown;
    meterSwitch.setChosen (shown ? 1 : 0);
    showWhatIsOpen();
    resized();
    repaint();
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
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainFaderColumn),
                                static_cast<juce::Component*> (&tray), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&input),
                                static_cast<juce::Component*> (&inputLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudnessShown) })
        c->setVisible (full);
    loudness.setVisible (full && loudnessColumnShown);
    for (juce::Component* c : { static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&bigGain),
                                static_cast<juce::Component*> (&bigCeiling), static_cast<juce::Component*> (&stripped.groups()),
                                static_cast<juce::Component*> (&meterSwitch) })
        c->setVisible (compactShown);
    lyingOutput.setVisible (compactShown && ! compactLoudness);
    lyingReduction.setVisible (compactShown && ! compactLoudness);
    lyingLoudness.setVisible (compactShown && compactLoudness);
}

void Body::tick (double)
{
    // A restored session can open or close the tray.
    if (trayShown != processor.trayOpen())
        showTray (processor.trayOpen(), false);
    if (loudnessColumnShown != processor.loudnessShown())
        showLoudness (processor.loudnessShown());
    // Match reaches for the Target: none to reach while it is Off.
    if (const bool targeted = processor.heldSettings().target != Target::off; match.isEnabled() != targeted)
    {
        match.setEnabled (targeted);
        lyingMatch.setEnabled (targeted);
    }

    const auto settings = processor.heldSettings();
    bigGain.setValueText (gainText (settings.gainDb));
    bigCeiling.setValueText (ceilingText (settings.ceilingDb, settings.truePeak));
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
    // The strip on the slab: Gain and Ceiling as big knobs either side of the controls' groups, a hairline between,
    // centred across the body.
    using staple::ControlSlab;
    auto& groups = stripped.groups();
    const int heroWidth = staple::compactRow::column;
    const int gap = ControlGroups::dividerGap;
    stripped.fit (area.getWidth() - 2 * ControlSlab::paddingSide - 2 * (heroWidth + 2 * gap));
    const int rowHeight = std::max (bigGain.idealHeight(), groups.idealHeight());
    const int bell = slab.bellHeight();
    const int width = 2 * ControlSlab::paddingSide + 2 * (heroWidth + 2 * gap) + groups.idealWidth();
    area.removeFromTop (layout::gap);
    const auto strip = area.removeFromTop (bell + ControlSlab::paddingTop + rowHeight + ControlSlab::paddingBottom)
                           .withSizeKeepingCentre (std::min (area.getWidth(), width), bell + ControlSlab::paddingTop + rowHeight + ControlSlab::paddingBottom);
    slab.setBounds (strip);
    auto row = strip.withTrimmedTop (bell + ControlSlab::paddingTop).withTrimmedBottom (ControlSlab::paddingBottom).reduced (ControlSlab::paddingSide, 0);
    bigGain.setBounds (row.removeFromLeft (heroWidth).withSizeKeepingCentre (heroWidth, bigGain.idealHeight()));
    bigCeiling.setBounds (row.removeFromRight (heroWidth).withSizeKeepingCentre (heroWidth, bigCeiling.idealHeight()));
    const auto groupsArea = row.withSizeKeepingCentre (groups.idealWidth(), groups.idealHeight());
    groups.setBounds (groupsArea);
    // Hairlines between the big knobs and the groups, in the slab's coordinates.
    const int lineTop = row.getY() + 4 - strip.getY(), lineHeight = row.getHeight() - 8;
    slab.setDividers ({ { bigGain.getRight() + gap - strip.getX(), lineTop, 1, lineHeight },
                        { bigCeiling.getX() - gap - strip.getX(), lineTop, 1, lineHeight } });

    // Under it, the meters lying down, the TP | Loudness switch at their left.
    area.removeFromTop (lyingGap);
    auto meters = area.removeFromTop (std::max (2 * lyingMeterHeight + lyingGap, plugkit::ui::LoudnessPanel::lyingHeight)).reduced (layout::gap, 0);
    meterSwitch.setBounds (meters.removeFromLeft (meterSwitch.idealWidth()).withSizeKeepingCentre (meterSwitch.idealWidth(), staple::SegmentedSwitch::height));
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
    // The display fills the body, the Gain fader down its left edge and the meters at its right; the tray lies over the
    // display alone, its card at the display's bottom-left.
    placeMeters (area.removeFromRight (metersWidth()));
    area.removeFromRight (layout::gap);
    gainFaderColumn.setBounds (area.removeFromLeft (staple::FaderColumn::width));
    area.removeFromLeft (layout::gap);
    picture.setBounds (area);
    fitTray (area.getWidth());
    tray.setBounds (area);
}

} // namespace limiter1
