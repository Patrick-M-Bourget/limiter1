#include "Body.h"

#include "Parameters.h"
#include "limiter1/Engine.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace limiter1
{

namespace colour = staple::tokens::colour;
namespace layout = staple::tokens::layout;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using staple::ControlSlab;
using staple::HeroControl;
using staple::LabelledKnob;
using staple::PillButton;

namespace
{
// The sample rate the latency is told in before the host has given one.
constexpr double assumedSampleRate = 48000.0;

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

// The DC Filter's selector reads its two settings as the spec does: "Off" and "10 Hz".
staple::ChoiceChip::Config dcFilterChip()
{
    staple::ChoiceChip::Config config;
    config.text = config.item = [] (int choice) { return choice == 0 ? juce::String ("Off") : valueText::frequency (Engine::dcFilterHz); };
    return config;
}
} // namespace

Body::Body (PluginProcessor& p, plugkit::ui::LevelHistory<LevelRecord>& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p, history),
      gainReduction (history, &LevelRecord::gainReductionDb, "Gain Reduction"),
      output (p),
      loudness (p),
      gainHero ("Gain", "How much louder", staple::tokens::knob::gain),
      ceilingHero ("Ceiling", "Highest peak out", staple::tokens::knob::gain),
      inflateHero ("Inflate", "How full it sounds", staple::tokens::knob::gain),
      gainAttachment (parameter (ids::gainId), gainHero.knob()),
      ceilingAttachment (parameter (ids::ceilingId), ceilingHero.knob()),
      inflateAttachment (parameter (ids::inflateEffectId), inflateHero.knob()),
      oversampling (parameter (ids::oversamplingId), p.session().editHistory(), "Oversampling"),
      dither (parameter (ids::ditherId), p.session().editHistory(), "Dither"),
      noiseShaping (parameter (ids::noiseShapingId), p.session().editHistory(), "Shaping"),
      dcFilter (parameter (ids::dcFilterId), p.session().editHistory(), "DC Filter", dcFilterChip())
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainReduction),
                                static_cast<juce::Component*> (&gainReductionLabel), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&loudnessLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&gainHero), static_cast<juce::Component*> (&ceilingHero),
                                static_cast<juce::Component*> (&inflateHero) })
        addAndMakeVisible (*c);

    // All three meters read as the number above a bar, with no scale beside it, as the spec asks: the Loudness meter
    // always does, and the Gain Reduction and Output meters take plugkit's option for it.
    gainReduction.showNumberAbove (true);
    output.showNumberAbove (true);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them.
    for (auto [hero, id] : { std::pair { &gainHero, ids::gainId }, std::pair { &ceilingHero, ids::ceilingId },
                             std::pair { &inflateHero, ids::inflateEffectId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
        hero->knob().setTooltip (hero->hintText());
    }

    curveKnob = &addKnob (ids::inflateCurveId, "Curve");
    clipKnob = &addKnob (ids::clipId, "Clip");
    attackKnob = &addKnob (ids::attackId, "Attack");
    releaseKnob = &addKnob (ids::releaseId, "Release");
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transient Link");
    releaseLinkKnob = &addKnob (ids::releaseLinkId, "Release Link");
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead");

    // Auto, under Release's reading, and True Peak: compact pills, as the suite's helpers are.
    for (auto [pill, id, tip] : { std::tuple { &autoRelease, ids::autoReleaseId, "Auto Release: Release follows the music" },
                                  std::tuple { &truePeak, ids::truePeakId, "True Peak: hold the peaks between samples under the Ceiling too" } })
    {
        pill->setCompact (std::nullopt);
        pill->setClickingTogglesState (true);
        pill->setTooltip (tip);
        addChildComponent (*pill);
    }
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);
    truePeakAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::truePeakId), truePeak);
    for (auto* selector : { &oversampling, &dither, &noiseShaping, &dcFilter })
        addChildComponent (*selector);

    // Tab goes as the eye does: the display's top bar and Ceiling Line, Gain, Ceiling and Inflate, then the advanced row left to
    // right. The footer's Advanced, which opens it, is the footer's.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainHero.knob()),
                                static_cast<juce::Component*> (&ceilingHero.knob()), static_cast<juce::Component*> (&inflateHero.knob()),
                                static_cast<juce::Component*> (&curveKnob->knob()), static_cast<juce::Component*> (&clipKnob->knob()),
                                static_cast<juce::Component*> (&attackKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&autoRelease), static_cast<juce::Component*> (&transientLinkKnob->knob()),
                                static_cast<juce::Component*> (&releaseLinkKnob->knob()), static_cast<juce::Component*> (&lookaheadKnob->knob()),
                                static_cast<juce::Component*> (&truePeak), static_cast<juce::Component*> (&oversampling),
                                static_cast<juce::Component*> (&dither), static_cast<juce::Component*> (&noiseShaping),
                                static_cast<juce::Component*> (&dcFilter) })
        c->setExplicitFocusOrder (++order);

    setExpanded (processor.advancedOpen());
    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label)
{
    // Name and reading only: the spec's small knobs carry no hint.
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
                                                     [parameterId] (double plain) { return readingOf (parameterId, plain); }));
    addChildComponent (*knobs.back());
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

void Body::setExpanded (bool expanded)
{
    processor.setAdvancedOpen (expanded);
    expandedShown = expanded;
    for (auto& k : knobs)
        k->setVisible (expanded);
    for (juce::Component* c : { static_cast<juce::Component*> (&autoRelease), static_cast<juce::Component*> (&truePeak),
                                static_cast<juce::Component*> (&oversampling), static_cast<juce::Component*> (&dither),
                                static_cast<juce::Component*> (&noiseShaping), static_cast<juce::Component*> (&dcFilter) })
        c->setVisible (expanded);
    resized();
    repaint();
    if (onExpandedChange)
        onExpandedChange (expanded);
}

juce::String Body::latencyTextFor (int samples, double sampleRate)
{
    const double ms = 1000.0 * samples / sampleRate;
    return "Latency " + valueText::time (ms) + juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (samples)
           + (samples == 1 ? " sample" : " samples");
}

void Body::tick (double)
{
    // A restored session can open or close the advanced row.
    if (expandedShown != processor.advancedOpen())
        setExpanded (processor.advancedOpen());

    const auto settings = processor.heldSettings();
    gainHero.setValueText (gainText (settings.gainDb));
    ceilingHero.setValueText (ceilingText (settings.ceilingDb, settings.truePeak));
    inflateHero.setValueText (valueText::percent (parameter (ids::inflateEffectId).convertFrom0to1 (parameter (ids::inflateEffectId).getValue())));
    picture.setGainReduction (gainReduction.shownDb());

    // What does nothing now is greyed: Noise Shaping while Dither is off.
    if (const bool dithering = settings.dither != DitherDepth::off; noiseShaping.isEnabled() != dithering)
        noiseShaping.setEnabled (dithering);

    const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : assumedSampleRate;
    const int samples = Engine::latencySamplesFor (settings, rate);
    const auto line = latencyTextFor (samples, rate);
    const juce::String note = samples == 0 ? "None: safe to track through" : "None at Lookahead 0, no Oversampling or True Peak";
    if (line != latencyLine || note != latencyNote)
    {
        latencyLine = line;
        latencyNote = note;
        repaint (latencyArea.getUnion (latencyNoteArea));
    }
}

void Body::paintOverChildren (juce::Graphics& g)
{
    for (const auto& w : words)
    {
        if (w.kind == Words::Kind::caption)
        {
            g.setFont (staple::captionFont());
            g.setColour (colour::curveMain.withAlpha (0.85f));
            g.drawText (w.text.toUpperCase(), w.area, juce::Justification::centredLeft, false);
        }
    }
    if (isExpanded())
    {
        g.setFont (staple::readoutLabelFont());
        g.setColour (staple::tokens::readout::value);
        g.drawText (latencyLine, latencyArea, juce::Justification::centredLeft, false);
        g.setColour (staple::tokens::readout::hint);
        g.drawFittedText (latencyNote, latencyNoteArea, juce::Justification::topLeft, 2, 1.0f);
    }
}

int Body::finishBoxWidth()
{
    int widest = 0;
    for (auto* selector : { &dither, &noiseShaping, &dcFilter })
        widest = std::max (widest, selector->chip().widestIdealWidth());
    return widest;
}

std::vector<int> Body::groupWidths()
{
    using layout::controlColumn, layout::sideColumn;
    int finishLabels = 0;
    for (auto* selector : { &dither, &noiseShaping, &dcFilter })
        finishLabels = std::max (finishLabels, selector->getIdealWidth() - selector->chip().widestIdealWidth());
    const int quality = controlColumn + std::max (sideColumn, oversampling.getIdealWidth());
    return { 2 * controlColumn, 4 * controlColumn, quality, finishLabels + finishBoxWidth() };
}

void Body::placeStacked (std::vector<juce::Component*> parts, juce::Rectangle<int> area)
{
    // Spread down the area, each its own height, the space between them even.
    int heights = 0;
    for (auto* part : parts)
        heights += part->getHeight();
    const int space = std::max (0, (area.getHeight() - heights) / static_cast<int> (parts.size() + 1));
    int y = area.getY() + space;
    for (auto* part : parts)
    {
        part->setTopLeftPosition (part->getX(), y);
        y += part->getHeight() + space;
    }
}

void Body::resized()
{
    using layout::captionHeight, layout::advancedGap, layout::groupGap;
    const auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroRow = gainHero.idealHeight();
    const int smallRow = curveKnob->idealHeight();
    const int advancedRow = expanded ? captionHeight + smallRow + autoLine + advancedGap : 0;

    // The display fills the body, the meters at its right, and the slab floats over the display's foot, centred and as
    // wide as its three heroes, as gate1's does. With Advanced open the slab spans the body, and the display and meters
    // end where its bell starts.
    const int bell = slab.bellHeight();
    const int slabHeight = bell + ControlSlab::paddingTop + advancedRow + heroRow + ControlSlab::paddingBottom;
    const int metersWidth = 3 * layout::meterWidth + 2 * metersGap;
    juce::Rectangle<int> slabBounds;
    if (expanded)
        slabBounds = area.withTop (area.getBottom() - slabHeight);
    else
    {
        const int width = heroCount * heroWidth + (heroCount - 1) * groupGap + 2 * ControlSlab::paddingSide + heroSlabRoom;
        const int pictureWidth = area.getWidth() - metersWidth - layout::gap;
        slabBounds = juce::Rectangle<int> (width, slabHeight).withCentre ({ area.getX() + pictureWidth / 2, 0 }).withY (area.getBottom() - slabHeight);
    }
    slab.setBounds (slabBounds);

    // The display, and the Gain Reduction, Output and Loudness meters at its right, each with its label under it.
    auto top = expanded ? area.withBottom (slabBounds.getY() + bell) : area;
    auto meters = top.removeFromRight (metersWidth);
    if (expanded)
        meters.removeFromBottom (bell + layout::gap);
    top.removeFromRight (layout::gap);
    for (auto [meter, label] : { std::pair<juce::Component*, juce::Component*> { &gainReduction, &gainReductionLabel },
                                 std::pair<juce::Component*, juce::Component*> { &output, &outputLabel },
                                 std::pair<juce::Component*, juce::Component*> { &loudness, &loudnessLabel } })
    {
        auto strip = meters.removeFromLeft (layout::meterWidth);
        meters.removeFromLeft (metersGap);
        label->setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter->setBounds (strip);
    }
    picture.setBounds (top);
    slabBounds = slabBounds.withTrimmedTop (bell);

    auto content = slabBounds.withTrimmedTop (ControlSlab::paddingTop).withTrimmedBottom (ControlSlab::paddingBottom).reduced (ControlSlab::paddingSide, 0);
    std::vector<juce::Rectangle<int>> dividers;
    const auto slabOrigin = slab.getPosition();
    const auto toSlab = [slabOrigin] (juce::Rectangle<int> r) { return r - slabOrigin; };
    words.clear();

    if (expanded)
    {
        const auto row = content.removeFromTop (advancedRow).withTrimmedBottom (advancedGap);
        const int y = row.getY();
        // The groups spread evenly across the slab, each keeping its columns, with a hairline in the middle of each
        // space between two; narrower than the row needs, their widths shrink together (never the knobs).
        const auto natural = groupWidths();
        const int needed = std::accumulate (natural.begin(), natural.end(), 0) + groupGap * static_cast<int> (natural.size() - 1);
        const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / needed);
        const auto w = [fit] (int width) { return static_cast<int> (std::floor (width * fit)); };
        std::vector<int> widths;
        for (const int width : natural)
            widths.push_back (w (width));
        auto lefts = staple::spreadEvenly (content.getWidth(), widths, w (groupGap));
        for (auto& left : lefts)
            left += content.getX();
        for (size_t g = 0; g + 1 < lefts.size(); ++g)
        {
            const int middle = (lefts[g] + widths[g] + lefts[g + 1]) / 2;
            dividers.push_back (toSlab ({ middle, y + 4, 1, row.getHeight() - 8 }));
        }
        const auto caption = [&] (const juce::String& name, int x) { words.push_back ({ name, { x, y, 200, captionHeight }, Words::Kind::caption }); };
        const int knobTop = y + captionHeight;
        int x = 0;
        const auto place = [&] (LabelledKnob* k) {
            k->setBounds (x, knobTop, w (layout::controlColumn), smallRow);
            x += w (layout::controlColumn);
        };

        caption ("Character", x = lefts[0]);
        for (auto* k : { curveKnob, clipKnob })
            place (k);
        caption ("Limiting", x = lefts[1]);
        for (auto* k : { attackKnob, releaseKnob, transientLinkKnob, releaseLinkKnob })
            place (k);
        // Auto, on the line under Release's reading.
        autoRelease.setBounds (juce::Rectangle<int> (autoRelease.idealWidth(), PillButton::compactHeight)
                                   .withCentre ({ releaseKnob->getBounds().getCentreX(), knobTop + smallRow + autoLine / 2 }));
        caption ("Quality", x = lefts[2]);
        place (lookaheadKnob);
        {
            // True Peak, Oversampling and the latency, in the column right of Lookahead.
            const juce::Rectangle<int> column (x + 4, knobTop, lefts[2] + widths[2] - x - 4, smallRow + autoLine);
            truePeak.setSize (truePeak.idealWidth(), PillButton::compactHeight);
            oversampling.setSize (std::min (column.getWidth(), oversampling.getIdealWidth()), staple::tokens::footer::itemHeight);
            truePeak.setTopLeftPosition (column.getX(), 0);
            oversampling.setTopLeftPosition (column.getX(), 0);
            const int notesHeight = 2 * LabelledKnob::valueHeight + LabelledKnob::hintHeight;
            placeStacked ({ &truePeak, &oversampling }, column.withTrimmedBottom (notesHeight));
            latencyArea = { column.getX(), column.getBottom() - notesHeight, column.getWidth(), LabelledKnob::valueHeight };
            latencyNoteArea = latencyArea.translated (0, LabelledKnob::valueHeight).withHeight (notesHeight - LabelledKnob::valueHeight);
        }
        caption ("Finish", x = lefts[3]);
        {
            // Three matching selectors, their boxes one width and lined up at the group's right.
            const int right = lefts[3] + widths[3];
            const int box = finishBoxWidth();
            for (auto* selector : { &dither, &noiseShaping, &dcFilter })
            {
                const int width = std::min (widths[3], selector->getIdealWidth() - selector->chip().widestIdealWidth() + box);
                selector->setBounds (right - width, 0, width, staple::tokens::footer::itemHeight);
            }
            placeStacked ({ &dither, &noiseShaping, &dcFilter }, { lefts[3], knobTop, widths[3], smallRow + autoLine });
        }
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - advancedGap / 2, content.getWidth(), 1 }));
    }

    // Gain, Ceiling and Inflate, centred on the slab, side by side.
    const int heroes = heroCount * heroWidth + (heroCount - 1) * groupGap;
    int x = content.getCentreX() - heroes / 2;
    for (auto* hero : { &gainHero, &ceilingHero, &inflateHero })
    {
        hero->setBounds (x, content.getY(), heroWidth, heroRow);
        x += heroWidth + groupGap;
    }
    slab.setDividers (dividers);
    repaint();
}

} // namespace limiter1
