#include "Body.h"

#include "Parameters.h"
#include "limiter1/Engine.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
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

// What a control does, for the help strip, where the same control shows in two places (its knob in the advanced row
// and its slide-out panel).
const char* const curveHelp = "Where Inflate adds its fullness, low or high in level";
const char* const clipHelp = "How much of the peaks it clips before it limits";
const char* const attackHelp = "How fast it grabs a peak";
const char* const releaseHelp = "How fast it lets go";
const char* const lookaheadHelp = "How far ahead it sees a peak coming";
const char* const truePeakHelp = "Holds the peaks between samples under the Ceiling too";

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
      gainFaderColumn ("Gain", "How much louder", parameterRanges::gain.low, parameterRanges::gain.high),
      ceilingHero ("Ceiling", "Highest peak out", staple::tokens::knob::gain),
      inflateHero ("Inflate", "How full it sounds", staple::tokens::knob::gain),
      ceilingAttachment (parameter (ids::ceilingId), ceilingHero.knob()),
      inflateAttachment (parameter (ids::inflateEffectId), inflateHero.knob()),
      bigGain ("Gain", "How much louder", staple::tokens::knob::hero),
      bigCeiling ("Ceiling", "Highest peak out", staple::tokens::knob::hero),
      bigInflate ("Inflate", "How full it sounds", staple::tokens::knob::hero),
      bigGainAttachment (parameter (ids::gainId), bigGain.knob()),
      bigCeilingAttachment (parameter (ids::ceilingId), bigCeiling.knob()),
      bigInflateAttachment (parameter (ids::inflateEffectId), bigInflate.knob()),
      ceilingSlideOut (parameterRanges::lookahead.low, parameterRanges::lookahead.high, "Attack", "A", "Release", "R"),
      inflateSlideOut (parameterRanges::clip.low, parameterRanges::clip.high, "Inflate Curve", "C", "Inflate Curve (unused)", ""),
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
                                static_cast<juce::Component*> (&gainFaderColumn), static_cast<juce::Component*> (&ceilingHero),
                                static_cast<juce::Component*> (&inflateHero) })
        addAndMakeVisible (*c);
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        addChildComponent (*hero);

    // Gain at the display's left edge, its track filled to the gain that gets through, and the Limiter pill at its foot.
    {
        auto& fader = gainFaderColumn.fader();
        fader.textFromValueFunction = [] (double db) { return gainText (db); };
        fader.valueFromTextFunction = [this] (const juce::String& t) {
            auto& p = parameter (ids::gainId);
            return static_cast<double> (p.convertFrom0to1 (p.getValueForText (t)));
        };
        // The track fills to the gain that reaches the output now: Gain less the Gain Reduction taking it back.
        fader.readLevel = [this] { return processor.heldSettings().gainDb - gainReduction.shownDb(); };
        gainFaderAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gainId), nullptr, &processor.session().editHistory());
        gainFaderColumn.setTray ("Limiter");
        staple::setHelp (*gainFaderColumn.trayButton(), "Opens Ceiling and Inflate", "Limiter");
        gainFaderColumn.onTrayToggled = [this] (bool open) { showTray (open, true); };
        traySlide.apply = [this] (float) {
            showWhatIsOpen();
            resized();
            repaint();
        };
    }

    // All three meters read as the number above a bar, with no scale beside it, as the spec asks: the Loudness meter
    // always does, and the Gain Reduction and Output meters take plugkit's option for it.
    gainReduction.showNumberAbove (true);
    output.showNumberAbove (true);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them.
    for (auto [hero, id] : { std::pair { &ceilingHero, ids::ceilingId }, std::pair { &inflateHero, ids::inflateEffectId },
                             std::pair { &bigGain, ids::gainId }, std::pair { &bigCeiling, ids::ceilingId },
                             std::pair { &bigInflate, ids::inflateEffectId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

    curveKnob = &addKnob (ids::inflateCurveId, "Curve", curveHelp);
    clipKnob = &addKnob (ids::clipId, "Clip", clipHelp);
    attackKnob = &addKnob (ids::attackId, "Attack", attackHelp);
    releaseKnob = &addKnob (ids::releaseId, "Release", releaseHelp);
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transient Link", "How much the two channels share their fast limiting");
    releaseLinkKnob = &addKnob (ids::releaseLinkId, "Release Link", "How much the two channels share their slow limiting");
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead", lookaheadHelp);

    // Auto, under Release's reading, and True Peak: compact pills, as the suite's helpers are.
    // What each control does shows in the help strip under the footer (staple::setHelp), as every knob's hint does, so
    // nothing in the body pops up a tooltip of its own.
    for (auto [pill, title, help] : { std::tuple { &autoRelease, "Auto Release", "Release follows the music" },
                                      std::tuple { &truePeak, "True Peak", truePeakHelp } })
    {
        pill->setCompact (std::nullopt);
        pill->setClickingTogglesState (true);
        staple::setHelp (*pill, help, title);
        addChildComponent (*pill);
    }
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);
    truePeakAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::truePeakId), truePeak);
    for (auto* selector : { &oversampling, &dither, &noiseShaping, &dcFilter })
        addChildComponent (*selector);

    // Tab goes as the eye does: the display's top bar and Ceiling Line, the Gain fader and the Limiter pill, Ceiling and
    // Inflate, then the advanced row left to right (the footer's Advanced, which opens it, is the footer's); in the
    // Compact view, Gain, Ceiling and Inflate.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&gainFaderColumn.fader()),
                                static_cast<juce::Component*> (gainFaderColumn.trayButton()),
                                static_cast<juce::Component*> (&bigGain.knob()), static_cast<juce::Component*> (&bigCeiling.knob()),
                                static_cast<juce::Component*> (&bigInflate.knob()),
                                static_cast<juce::Component*> (&ceilingHero.knob()), static_cast<juce::Component*> (&inflateHero.knob()),
                                static_cast<juce::Component*> (&curveKnob->knob()), static_cast<juce::Component*> (&clipKnob->knob()),
                                static_cast<juce::Component*> (&attackKnob->knob()), static_cast<juce::Component*> (&releaseKnob->knob()),
                                static_cast<juce::Component*> (&autoRelease), static_cast<juce::Component*> (&transientLinkKnob->knob()),
                                static_cast<juce::Component*> (&releaseLinkKnob->knob()), static_cast<juce::Component*> (&lookaheadKnob->knob()),
                                static_cast<juce::Component*> (&truePeak), static_cast<juce::Component*> (&oversampling),
                                static_cast<juce::Component*> (&dither), static_cast<juce::Component*> (&noiseShaping),
                                static_cast<juce::Component*> (&dcFilter) })
        c->setExplicitFocusOrder (++order);

    setUpPanels();
    showTray (processor.trayOpen(), false);
    setExpanded (processor.advancedOpen());
    tick (0.0);
}

void Body::setUpPanels()
{
    auto* edits = &processor.session().editHistory();
    const auto describeFader = [] (staple::ThresholdFader& fader, juce::RangedAudioParameter& p, std::function<juce::String (double)> text) {
        fader.setTitle (p.getName (64));
        fader.setName (p.getName (64));
        fader.textFromValueFunction = std::move (text);
        fader.valueFromTextFunction = [&p] (const juce::String& t) { return static_cast<double> (p.convertFrom0to1 (p.getValueForText (t))); };
    };

    // Ceiling's panel: how it catches the peaks.
    auto& lookahead = ceilingSlideOut.threshold();
    describeFader (lookahead, parameter (ids::lookaheadId), [] (double ms) { return valueText::time (ms); });
    staple::setHelp (lookahead, lookaheadHelp, "Lookahead");
    lookaheadFaderAttachment = std::make_unique<staple::ThresholdAttachment> (lookahead, parameter (ids::lookaheadId), nullptr, edits);
    for (auto [knob, id, help] : { std::tuple { &ceilingSlideOut.firstKnob(), ids::attackId, attackHelp },
                                   std::tuple { &ceilingSlideOut.secondKnob(), ids::releaseId, releaseHelp } })
    {
        knob->setBipolar (false);
        knob->setTitle (parameter (id).getName (64));
        staple::setHelp (*knob, help);
    }
    panelAttackAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::attackId), ceilingSlideOut.firstKnob());
    panelReleaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::releaseId), ceilingSlideOut.secondKnob());
    panelTruePeak.setCompact (std::nullopt);
    panelTruePeak.setClickingTogglesState (true);
    staple::setHelp (panelTruePeak, truePeakHelp, "True Peak");
    panelTruePeakAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::truePeakId), panelTruePeak);
    ceilingSlideOut.setMiddle (&panelTruePeak);
    ceilingSlideOut.setAccentColour (colour::curveMain);

    // Inflate's panel: Clip over the Gain Reduction, so it shows how much of it the clipper can take; and Curve.
    auto& clip = inflateSlideOut.threshold();
    describeFader (clip, parameter (ids::clipId), [] (double db) { return db <= 0.0 ? juce::String ("Off") : valueText::signedDb (db, { .unit = true }).trimCharactersAtStart ("+"); });
    staple::setHelp (clip, clipHelp, "Clip");
    clip.readLevel = [this] { return gainReduction.shownDb(); };
    clipFaderAttachment = std::make_unique<staple::ThresholdAttachment> (clip, parameter (ids::clipId), nullptr, edits);
    auto& curve = inflateSlideOut.firstKnob();
    curve.setTitle (parameter (ids::inflateCurveId).getName (64));
    staple::setHelp (curve, curveHelp);
    panelCurveAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::inflateCurveId), curve);
    // The panel's second knob has nothing to hold here.
    inflateSlideOut.secondKnob().setVisible (false);
    inflateSlideOut.setAccentColour (colour::curveMain);

    for (auto [chevron, slide, panel, tip] :
         { std::tuple { &ceilingChevron, &ceilingSlide, &ceilingSlideOut, "Opens Lookahead, Attack, Release and True Peak" },
           std::tuple { &inflateChevron, &inflateSlide, &inflateSlideOut, "Opens Clip and Curve" } })
    {
        staple::setHelp (*chevron, tip);
        chevron->setIconSize (14.0f);
        chevron->setRestColour (colour::text3);
        addAndMakeVisible (*chevron);
        addChildComponent (*panel);
        slide->apply = [this, chevron = chevron, slide = slide] (float) {
            showWhatIsOpen();
            chevron->setIconRotation (slide->value() * juce::MathConstants<float>::pi);
            resized();
            repaint();
        };
    }
    ceilingChevron.onClick = [this] { showCeilingPanel (! isCeilingPanelOpen(), true); };
    inflateChevron.onClick = [this] { showInflatePanel (! isInflatePanelOpen(), true); };
}

void Body::showPanel (staple::SlideOutPanel& panel, staple::IconButton& chevron, staple::Tween& slide, bool open, bool animate)
{
    chevron.setRestColour (open ? colour::text1 : colour::text3);
    chevron.setToggleState (open, juce::dontSendNotification);
    if (open)
        panel.setVisible (true);
    if (animate)
        slide.towards (open ? 1.0f : 0.0f);
    else
    {
        slide.jump (open ? 1.0f : 0.0f);
        if (slide.apply != nullptr)
            slide.apply (slide.value());
    }
}

void Body::showCeilingPanel (bool open, bool animate) { showPanel (ceilingSlideOut, ceilingChevron, ceilingSlide, open, animate); }
void Body::showInflatePanel (bool open, bool animate) { showPanel (inflateSlideOut, inflateChevron, inflateSlide, open, animate); }

void Body::showTray (bool open, bool animate)
{
    processor.setTrayOpen (open);
    trayShown = open;
    gainFaderColumn.setTrayOpen (open);
    if (animate)
        traySlide.towards (open ? 1.0f : 0.0f);
    else
    {
        traySlide.jump (open ? 1.0f : 0.0f);
        if (traySlide.apply != nullptr)
            traySlide.apply (traySlide.value());
    }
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
    const bool advanced = full && isExpanded();
    // The tray's controls show while it is open or sliding, and always with the advanced row open.
    const bool trayUp = advanced || traySlide.value() > 0.0f || traySlide.target() > 0.0f;
    picture.setVisible (full);
    gainFaderColumn.setVisible (full);
    slab.setVisible (compactShown || (full && trayUp));
    for (juce::Component* c : { static_cast<juce::Component*> (&ceilingHero), static_cast<juce::Component*> (&inflateHero),
                                static_cast<juce::Component*> (&ceilingChevron), static_cast<juce::Component*> (&inflateChevron) })
        c->setVisible (full && trayUp);
    for (auto [panel, slide] : { std::pair { &ceilingSlideOut, &ceilingSlide }, std::pair { &inflateSlideOut, &inflateSlide } })
        panel->setVisible (full && trayUp && (slide->value() > 0.0f || slide->target() > 0.0f));
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        hero->setVisible (compactShown);
    for (auto& k : knobs)
        k->setVisible (advanced);
    for (juce::Component* c : { static_cast<juce::Component*> (&autoRelease), static_cast<juce::Component*> (&truePeak),
                                static_cast<juce::Component*> (&oversampling), static_cast<juce::Component*> (&dither),
                                static_cast<juce::Component*> (&noiseShaping), static_cast<juce::Component*> (&dcFilter) })
        c->setVisible (advanced);
    // The tray fades in as it slides up, as the slide-out panels do.
    const float alpha = advanced ? 1.0f : juce::jlimit (0.0f, 1.0f, traySlide.value());
    for (juce::Component* c : { static_cast<juce::Component*> (&slab), static_cast<juce::Component*> (&ceilingHero),
                                static_cast<juce::Component*> (&inflateHero), static_cast<juce::Component*> (&ceilingChevron),
                                static_cast<juce::Component*> (&inflateChevron), static_cast<juce::Component*> (&ceilingSlideOut),
                                static_cast<juce::Component*> (&inflateSlideOut) })
        c->setAlpha (compactShown ? 1.0f : alpha);
}

Body::~Body()
{
    traySlide.apply = nullptr;
    ceilingSlide.apply = nullptr;
    inflateSlide.apply = nullptr;
}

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
    showWhatIsOpen();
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
    if (trayShown != processor.trayOpen())
        showTray (processor.trayOpen(), false);

    const auto settings = processor.heldSettings();
    const auto inflate = valueText::percent (parameter (ids::inflateEffectId).convertFrom0to1 (parameter (ids::inflateEffectId).getValue()));
    bigGain.setValueText (gainText (settings.gainDb));
    for (auto* hero : { &ceilingHero, &bigCeiling })
        hero->setValueText (ceilingText (settings.ceilingDb, settings.truePeak));
    for (auto* hero : { &inflateHero, &bigInflate })
        hero->setValueText (inflate);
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
    if (isExpanded() && ! compactShown)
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

int Body::heroesWidth() const
{
    const float open = ceilingSlide.value() + inflateSlide.value();
    return staple::mainPanel::heroesWidth (heroCount, juce::roundToInt (open * static_cast<float> (openPanelWidth())));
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
    words.clear();
    const auto row = staple::compactRow::layOut (area.reduced (0, layout::gap), compactCount, bigGain.idealHeight(), metersWidth());
    slab.setBounds (row.slab);
    slab.setDividers ({});
    int i = 0;
    for (auto* hero : { &bigGain, &bigCeiling, &bigInflate })
        hero->setBounds (row.controls[static_cast<size_t> (i++)]);
    placeMeters (row.meters);
    repaint();
}

void Body::resized()
{
    using layout::captionHeight, layout::advancedGap, layout::groupGap;
    const auto area = getLocalBounds();
    if (compactShown)
    {
        layOutCompact (area);
        return;
    }
    const bool expanded = isExpanded();
    const int heroRow = ceilingHero.idealHeight();
    const int smallRow = curveKnob->idealHeight();
    const int advancedRow = expanded ? captionHeight + smallRow + autoLine + advancedGap : 0;

    // The display fills the body, the Gain fader at its left and the meters at its right. The tray's slab floats over
    // the display's foot, centred under the display and no wider than Ceiling and Inflate (staple::mainPanel), rising
    // from the foot as it opens. With Advanced open the slab spans the body, and the display, the fader and the meters
    // end where its bell starts.
    const int bell = slab.bellHeight();
    const int slabHeight = bell + ControlSlab::paddingTop + advancedRow + heroRow + ControlSlab::paddingBottom;
    juce::Rectangle<int> slabBounds;
    if (expanded)
        slabBounds = area.withTop (area.getBottom() - slabHeight);
    else
    {
        const int width = staple::mainPanel::slabWidth (0, heroesWidth(), 0);
        const int pictureLeft = area.getX() + staple::FaderColumn::width + layout::gap;
        const int pictureRight = area.getRight() - metersWidth() - layout::gap;
        const int drop = juce::roundToInt ((1.0f - juce::jlimit (0.0f, 1.0f, traySlide.value())) * static_cast<float> (heroRow / 2));
        slabBounds = juce::Rectangle<int> (width, slabHeight).withCentre ({ (pictureLeft + pictureRight) / 2, 0 }).withY (area.getBottom() - slabHeight + drop);
    }
    slab.setBounds (slabBounds);

    auto top = expanded ? area.withBottom (slabBounds.getY() + bell) : area;
    auto meters = top.removeFromRight (metersWidth());
    if (expanded)
        meters.removeFromBottom (bell + layout::gap);
    top.removeFromRight (layout::gap);
    placeMeters (meters);
    auto column = top.removeFromLeft (staple::FaderColumn::width);
    if (expanded)
        column.removeFromBottom (bell + layout::gap);
    gainFaderColumn.setBounds (column);
    top.removeFromLeft (layout::gap);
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
        // Auto, on the line under Release's name.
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
            // The latency's line and its note's two lines, at the column's foot.
            constexpr int latencyLineHeight = 14, noteLineHeight = 12;
            const int notesHeight = latencyLineHeight + 2 * noteLineHeight;
            placeStacked ({ &truePeak, &oversampling }, column.withTrimmedBottom (notesHeight));
            latencyArea = { column.getX(), column.getBottom() - notesHeight, column.getWidth(), latencyLineHeight };
            latencyNoteArea = latencyArea.translated (0, latencyLineHeight).withHeight (2 * noteLineHeight);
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

    // Ceiling and Inflate, centred on the slab, side by side; an open panel takes its room right of its knob, as
    // eq1's opens beside its Gain, the slab and the knobs after it moving aside as it slides.
    int x = staple::mainPanel::layOut (content.withHeight (heroRow), 0, heroesWidth(), 0, content.getY(), 0).heroes.getX();
    for (auto* hero : { &ceilingHero, &inflateHero })
    {
        hero->setBounds (x, content.getY(), staple::mainPanel::heroColumn, heroRow);
        x += staple::mainPanel::heroColumn;
        staple::SlideOutPanel* panel = hero == &ceilingHero ? &ceilingSlideOut : hero == &inflateHero ? &inflateSlideOut : nullptr;
        staple::IconButton* chevron = hero == &ceilingHero ? &ceilingChevron : hero == &inflateHero ? &inflateChevron : nullptr;
        if (panel != nullptr)
        {
            const auto& slide = panel == &ceilingSlideOut ? ceilingSlide : inflateSlide;
            const int room = juce::roundToInt (slide.value() * static_cast<float> (openPanelWidth()));
            const auto face = hero->knob().getBounds() + hero->getPosition();
            const int height = staple::tokens::slideOut::height;
            panel->setBounds (x + panelGap, face.getCentreY() - height / 2, std::max (0, room - 2 * panelGap), height);
            x += room;
            // The » just right of the knob's name, as eq1's sits over its Gain.
            const int side = staple::tokens::slideOut::icon;
            const int titleWidth = staple::textWidth (staple::readoutValueFont(), hero == &ceilingHero ? "Ceiling" : "Inflate");
            const int titleLine = hero->getY() + hero->titleTop() + HeroControl::titleHeight / 2;
            chevron->setBounds (hero->getBounds().getCentreX() + titleWidth / 2 + 6, titleLine - side / 2, side, side);
        }
        x += staple::mainPanel::heroGap;
    }
    slab.setDividers (dividers);
    repaint();
}

} // namespace limiter1
