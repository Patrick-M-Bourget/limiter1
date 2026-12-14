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
using staple::LabelledKnob;
using staple::PillButton;

namespace
{
juce::String gainText (double db) { return valueText::signedDb (db); }

// The Ceiling in dBTP while True Peak is on, else in dBFS (the spec's "Ceiling").
juce::String ceilingText (double db, bool truePeakOn)
{
    return valueText::signedDb (db, { .unit = false }) + (truePeakOn ? " dBTP" : " dBFS");
}

// A small knob's reading, in eq1's readout look (plugkit::ui::valueText).
juce::String readingOf (const juce::String& id, double plain)
{
    if (id == ids::inflateEffectId || id == ids::transientLinkId || id == ids::releaseLinkId)
        return valueText::percent (plain);
    if (id == ids::inflateCurveId)
        return valueText::signedDb (plain, { .decimals = 0, .unit = false });
    if (id == ids::clipId)
        return plain <= 0.0 ? juce::String ("Off") : valueText::signedDb (plain, { .plus = false });
    return valueText::time (plain);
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

Body::TrayCell::TrayCell (staple::LabelledKnob& k, juce::Component* iconAbove, juce::Component* ringOver)
    : knob (k), above (iconAbove), ring (ringOver)
{
    setInterceptsMouseClicks (false, true);
    for (auto* c : { static_cast<juce::Component*> (&knob), above, ring })
        if (c != nullptr)
            addAndMakeVisible (*c);
}

void Body::TrayCell::resized()
{
    auto area = getLocalBounds();
    if (above != nullptr)
    {
        above->setBounds (area.removeFromTop (autoIcon).withSizeKeepingCentre (autoIcon, autoIcon));
        area.removeFromTop (autoGap);
    }
    // The knob at the cell's foot, so every cell's names line up whatever is above it.
    knob.setBounds (area.withTrimmedTop (std::max (0, area.getHeight() - knob.idealHeight())));
    // The ring lies over the knob's dial, which draws its lane; the ring itself is the keyboard's and the screen
    // reader's element for it.
    if (ring != nullptr)
        ring->setBounds (getLocalArea (&knob.knob(), knob.knob().getLocalBounds()));
}

Body::Body (PluginProcessor& p, plugkit::ui::LevelHistory<LevelRecord>& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p, history),
      gainReduction (history, { &LevelRecord::gainReductionDb }, "Gain Reduction", reductionConfig()),
      input (history, { &LevelRecord::leftInputDb, &LevelRecord::rightInputDb }, "Input", levelConfig (false)),
      output (history, { &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb }, "Output",
              // The held peak reads green while it stays under the Ceiling, as Pro-L 2's does.
              levelConfig (true, [&p] (double heldDb) {
                  if (heldDb <= p.heldSettings().ceilingDb + 0.05)
                      return staple::tokens::colour::meter1;
                  return heldDb > 0.0 ? staple::tokens::colour::meterClip : staple::tokens::colour::text1;
              })),
      loudness (p, { .targetShortName = [&p] { return targetShortName (p.heldSettings().target); } }),
      target (*p.parameterState().getParameter (ids::targetId), p.session().editHistory(), targetChipConfig()),
      gainFaderColumn ("Gain", "How much louder", parameterRanges::gain.low, parameterRanges::gain.high),
      bigGain ("Gain", "How much louder", staple::tokens::knob::hero),
      bigCeiling ("Ceiling", "Highest peak out", staple::tokens::knob::hero),
      bigInflate ("Inflate", "How full it sounds", staple::tokens::knob::hero),
      bigGainAttachment (parameter (ids::gainId), bigGain.knob()),
      bigCeilingAttachment (parameter (ids::ceilingId), bigCeiling.knob()),
      bigInflateAttachment (parameter (ids::inflateEffectId), bigInflate.knob())
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&input),
                                static_cast<juce::Component*> (&inputLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessShown), static_cast<juce::Component*> (&gainFaderColumn),
                                static_cast<juce::Component*> (&tray) })
        addAndMakeVisible (*c);
    addChildComponent (slab);
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        addChildComponent (*hero);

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
    for (auto [hero, id] : { std::pair { &bigGain, ids::gainId }, std::pair { &bigCeiling, ids::ceilingId },
                             std::pair { &bigInflate, ids::inflateEffectId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

    // The tray's controls, in its groups' order; what each does shows in the help strip (staple::setHelp).
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead", "How far ahead it sees a peak coming");
    attackKnob = &addKnob (ids::attackId, "Attack", "How fast it grabs a peak");
    releaseKnob = &addKnob (ids::releaseId, "Release", "How fast it lets go");
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transients", "How much the two channels share their fast limiting; the ring, their slow");
    effectKnob = &addKnob (ids::inflateEffectId, "Effect", "How full it sounds; the ring, where in level it adds it");
    clipKnob = &addKnob (ids::clipId, "Clip", "How much of the peaks it clips before it limits");

    // The multi-function knobs (Pat, Dec 14): Release Link on Transients' ring, filling from the start as a percent;
    // Inflate Curve on Effect's, from 12 o'clock either way. Each reads as its own parameter, "Release Link" so it isn't
    // taken for Timing's Release.
    releaseLinkOnRing = std::make_unique<staple::ParameterRing> (transientLinkKnob->knob(), parameter (ids::releaseLinkId));
    curveOnRing = std::make_unique<staple::ParameterRing> (effectKnob->knob(), parameter (ids::inflateCurveId), staple::ParameterRing::Fill::fromCentre);
    staple::setHelp (*releaseLinkOnRing, "How much the two channels share their slow limiting", "Release Link");
    staple::setHelp (*curveOnRing, "Where Inflate adds its fullness, low or high in level", "Inflate Curve");

    // Auto, an icon above Release's knob (Pat, Dec 14: a knob's toggles are icons above it).
    autoRelease.setClickingTogglesState (true);
    autoRelease.setLitColour (staple::tokens::colour::curveMain);
    staple::setHelp (autoRelease, "Release follows the music", "Auto Release");
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);
    const auto cell = [this] (LabelledKnob* knob, juce::Component* above = nullptr, juce::Component* ring = nullptr) {
        cells.push_back (std::make_unique<TrayCell> (*knob, above, ring));
        return static_cast<juce::Component*> (cells.back().get());
    };
    auto* lookaheadCell = cell (lookaheadKnob);
    auto* attackCell = cell (attackKnob);
    auto* releaseCell = cell (releaseKnob, &autoRelease);
    auto* linkingCell = cell (transientLinkKnob, nullptr, releaseLinkOnRing.get());
    auto* inflateCell = cell (effectKnob, nullptr, curveOnRing.get());
    auto* clipCell = cell (clipKnob);

    // The groups, captions over them and a hairline between, each cell as tall as Release with Auto (fitTray).
    fitTray (std::numeric_limits<int>::max());
    const int ringCell = transientLinkKnob->knob().getIdealSize();
    groups.setGroups ({ { "Timing", { lookaheadCell, attackCell, releaseCell } },
                        { "Channel Linking", { linkingCell }, ringCell },
                        { "Inflate", { inflateCell }, ringCell },
                        { "Clip", { clipCell } } });
    tray.onToggled = [this] (bool open) { showTray (open, true); };

    // Tab goes as the eye does: the display's top bar and Ceiling Line, the Gain fader, the tray's tab, its controls
    // left to right and its », then, in the Compact view, Gain, Ceiling and Inflate; then the meter column.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainFaderColumn.fader()),
                                static_cast<juce::Component*> (&tray.openTab()), static_cast<juce::Component*> (&lookaheadKnob->knob()),
                                static_cast<juce::Component*> (&attackKnob->knob()), static_cast<juce::Component*> (&autoRelease),
                                static_cast<juce::Component*> (&releaseKnob->knob()), static_cast<juce::Component*> (&transientLinkKnob->knob()),
                                static_cast<juce::Component*> (releaseLinkOnRing.get()), static_cast<juce::Component*> (&effectKnob->knob()),
                                static_cast<juce::Component*> (curveOnRing.get()), static_cast<juce::Component*> (&clipKnob->knob()),
                                static_cast<juce::Component*> (&tray.closeTab()), static_cast<juce::Component*> (&bigGain.knob()),
                                static_cast<juce::Component*> (&bigCeiling.knob()), static_cast<juce::Component*> (&bigInflate.knob()),
                                static_cast<juce::Component*> (&gainReduction), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&loudness), static_cast<juce::Component*> (&loudnessShown) })
        c->setExplicitFocusOrder (++order);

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

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& help)
{
    // Its name under it; its reading in its Knob Readout; its help in the help strip.
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
                                                     [parameterId] (double plain) { return readingOf (parameterId, plain); }, help));
    return *knobs.back();
}

LabelledKnob& Body::labelledKnob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return *k;
    jassertfalse;
    return *knobs.front();
}

void Body::showTray (bool open, bool animate)
{
    processor.setTrayOpen (open);
    trayShown = open;
    tray.setOpen (open, animate);
}

void Body::fitTray (int displayWidth)
{
    // The cells as wide as trayCell, or narrower, down to narrowestTrayCell, so the card fits on a narrow display.
    const auto room = displayWidth - 2 * staple::DisplayTray::margin - staple::DisplayTray::paddingX - staple::DisplayTray::paddingRight;
    // As tall as Release with its icon, or a ringed knob, whichever is taller.
    const int height = std::max (lookaheadKnob->idealHeight() + autoIcon + autoGap, transientLinkKnob->idealHeight());
    int cell = trayCell;
    groups.setCellSize (cell, height);
    while (cell > narrowestTrayCell && groups.idealWidth() > room)
        groups.setCellSize (--cell, height);
    const juce::Point<int> size { groups.idealWidth(), groups.idealHeight() };
    if (tray.content() != &groups || groups.getWidth() != size.x || groups.getHeight() != size.y)
        tray.setContent (&groups, size);
}

void Body::showLoudness (bool shown)
{
    processor.setLoudnessShown (shown);
    loudnessColumnShown = shown;
    loudnessShown.setToggleState (shown, juce::dontSendNotification);
    loudness.setVisible (shown);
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
                                static_cast<juce::Component*> (&tray) })
        c->setVisible (full);
    slab.setVisible (compactShown);
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        hero->setVisible (compactShown);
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
        match.setEnabled (targeted);

    const auto settings = processor.heldSettings();
    bigGain.setValueText (gainText (settings.gainDb));
    bigCeiling.setValueText (ceilingText (settings.ceilingDb, settings.truePeak));
    bigInflate.setValueText (valueText::percent (parameter (ids::inflateEffectId).convertFrom0to1 (parameter (ids::inflateEffectId).getValue())));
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
    // Gain, Ceiling and Inflate as big knobs on the slab, the meters at the body's right (staple::compactRow).
    const auto row = staple::compactRow::layOut (area.reduced (0, layout::gap), compactCount, bigGain.idealHeight(), metersWidth());
    slab.setBounds (row.slab);
    slab.setDividers ({});
    int i = 0;
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        hero->setBounds (row.controls[static_cast<size_t> (i++)]);
    placeMeters (row.meters);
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
