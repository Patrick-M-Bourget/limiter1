#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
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
} // namespace

Body::StackedCell::StackedCell (juce::Component& top, juce::Component& under, int underHeight)
    : upper (top), lower (under), lowerHeight (underHeight)
{
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (upper);
    addAndMakeVisible (lower);
}

void Body::StackedCell::resized()
{
    auto area = getLocalBounds();
    const auto line = area.removeFromBottom (lowerHeight);
    upper.setBounds (area);
    const int width = std::min (line.getWidth(), lower.getWidth() > 0 ? lower.getWidth() : line.getWidth());
    lower.setBounds (line.withSizeKeepingCentre (width, std::min (line.getHeight(), PillButton::compactHeight)));
}

Body::Body (PluginProcessor& p, plugkit::ui::LevelHistory<LevelRecord>& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p, history),
      gainReduction (history, &LevelRecord::gainReductionDb, "Gain Reduction"),
      output (p),
      loudness (p),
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
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessLabel), static_cast<juce::Component*> (&gainFaderColumn),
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
        fader.readLevel = [this] { return processor.heldSettings().gainDb - gainReduction.shownDb(); };
        gainFaderAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gainId), nullptr, &processor.session().editHistory());
        gainFaderColumn.setValueRides (true);
        // A double-click returns Gain's default (0 dB), not the fader's top, as every knob's does.
        auto& gain = parameter (ids::gainId);
        fader.setDoubleClickReturnValue (true, gain.convertFrom0to1 (gain.getDefaultValue()));
    }

    // All three meters read as the number above a bar, with no scale beside it, as the spec asks: the Loudness meter
    // always does, and the Gain Reduction and Output meters take plugkit's option for it.
    gainReduction.showNumberAbove (true);
    output.showNumberAbove (true);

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
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transients", "How much the two channels share their fast limiting");
    releaseLinkKnob = &addKnob (ids::releaseLinkId, "Release", "How much the two channels share their slow limiting");
    effectKnob = &addKnob (ids::inflateEffectId, "Effect", "How full it sounds");
    curveKnob = &addKnob (ids::inflateCurveId, "Curve", "Where Inflate adds its fullness, low or high in level");
    clipKnob = &addKnob (ids::clipId, "Clip", "How much of the peaks it clips before it limits");

    // Auto, a compact pill on the line under Release's name.
    autoRelease.setCompact (std::nullopt);
    autoRelease.setClickingTogglesState (true);
    autoRelease.setSize (autoRelease.idealWidth(), PillButton::compactHeight);
    staple::setHelp (autoRelease, "Release follows the music", "Auto Release");
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);
    releaseCell = std::make_unique<StackedCell> (*releaseKnob, autoRelease, autoLine);

    // The groups, captions over them and a hairline between, each cell as tall as Release with Auto, narrow enough that
    // the card fits on the display at the window's narrowest.
    groups.setCellSize (trayCell, lookaheadKnob->idealHeight() + autoLine);
    groups.setGroups ({ { "Timing", { lookaheadKnob, attackKnob, releaseCell.get() } },
                        { "Channel Linking", { transientLinkKnob, releaseLinkKnob } },
                        { "Inflate", { effectKnob, curveKnob } },
                        { "Clip", { clipKnob } } });
    tray.setContent (&groups, { groups.idealWidth(), groups.idealHeight() });
    tray.onToggled = [this] (bool open) { showTray (open, true); };

    // Tab goes as the eye does: the display's top bar and Ceiling Line, the Gain fader, the tray's tab, its controls
    // left to right and its », then, in the Compact view, Gain, Ceiling and Inflate.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainFaderColumn.fader()),
                                static_cast<juce::Component*> (&tray.openTab()), static_cast<juce::Component*> (&lookaheadKnob->knob()),
                                static_cast<juce::Component*> (&attackKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&autoRelease), static_cast<juce::Component*> (&transientLinkKnob->knob()),
                                static_cast<juce::Component*> (&releaseLinkKnob->knob()), static_cast<juce::Component*> (&effectKnob->knob()),
                                static_cast<juce::Component*> (&curveKnob->knob()), static_cast<juce::Component*> (&clipKnob->knob()),
                                static_cast<juce::Component*> (&tray.closeTab()), static_cast<juce::Component*> (&bigGain.knob()),
                                static_cast<juce::Component*> (&bigCeiling.knob()), static_cast<juce::Component*> (&bigInflate.knob()) })
        c->setExplicitFocusOrder (++order);

    showTray (processor.trayOpen(), false);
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

    const auto settings = processor.heldSettings();
    bigGain.setValueText (gainText (settings.gainDb));
    bigCeiling.setValueText (ceilingText (settings.ceilingDb, settings.truePeak));
    bigInflate.setValueText (valueText::percent (parameter (ids::inflateEffectId).convertFrom0to1 (parameter (ids::inflateEffectId).getValue())));
    picture.setGainReduction (gainReduction.shownDb());
}

int Body::metersWidth() { return 3 * layout::meterWidth + 2 * metersGap; }

void Body::placeMeters (juce::Rectangle<int> meters)
{
    // The Gain Reduction, Output and Loudness meters, each with its label under it.
    for (auto [meter, label] : { std::pair<juce::Component*, juce::Component*> { &gainReduction, &gainReductionLabel },
                                 std::pair<juce::Component*, juce::Component*> { &output, &outputLabel },
                                 std::pair<juce::Component*, juce::Component*> { &loudness, &loudnessLabel } })
    {
        auto strip = meters.removeFromLeft (layout::meterWidth);
        meters.removeFromLeft (metersGap);
        label->setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter->setBounds (strip);
    }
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
    tray.setBounds (area);
}

} // namespace limiter1
