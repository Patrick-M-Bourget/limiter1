// The editor's body and footer: the Full view's Gain fader with its riding value and the Advanced tray, kept with the
// session but in no Preset or undo step, and the Compact view, with readings and hints; the footer's pieces in the
// suite's order, Style picked with its own Attack and Release as one undo step; the display's top bar (the State Light, Unity, Delta, the loudness against the Target and Match);
// Tab's order; and the snapshots.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"

#include "plugkit/ui/staple/Help.h"

#include "plugkit/ui/ViewSwitch.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using Catch::Matchers::WithinAbs;
using Editor = harness::OpenEditor<host::TemporaryProcessor>;
namespace ids = limiter1::parameters;

namespace
{

limiter1::PluginEditor& editorOf (Editor& host) { return dynamic_cast<limiter1::PluginEditor&> (*host.editor); }
limiter1::Body& bodyOf (Editor& host) { return editorOf (host).body(); }
limiter1::Footer& footerOf (Editor& host) { return editorOf (host).footer(); }

const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");

// A press and a release at the centre of target, as the mouse makes them (Button's own are protected).
void click (juce::Component& target)
{
    const auto at = target.getLocalBounds().toFloat().getCentre();
    target.mouseDown (harness::mouseEvent (target, at, juce::ModifierKeys::leftButtonModifier, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
}

// Plays seconds of a beat into the input as a host would, block by block: a kick every half second (a 55 Hz tone dying
// away over 0.15 s), a snare between them (noise dying away over 0.08 s) and a bed of quieter noise, peaking near
// -3 dBFS. Each 20 ms block lets the editor's tick take the level feed and the loudness as they come.
void playBeat (Editor& host, double seconds)
{
    constexpr int block = 960;
    host.processor.prepareToPlay (48000.0, block);
    const int channels = host.processor.getTotalNumOutputChannels();
    juce::AudioBuffer<float> buffer (channels, block);
    juce::MidiBuffer midi;
    juce::Random random (7);
    for (int b = 0, n = 0; b < static_cast<int> (seconds * 50.0); ++b)
    {
        for (int i = 0; i < block; ++i, ++n)
        {
            const double t = n / 48000.0;
            const double beat = std::fmod (t, 0.5);
            const double kick = 0.45 * std::exp (-beat / 0.15) * std::sin (2.0 * std::numbers::pi * 55.0 * t);
            const double snareAt = std::fmod (t + 0.25, 0.5);
            for (int ch = 0; ch < channels; ++ch)
            {
                const double noise = random.nextDouble() * 2.0 - 1.0;
                const double snare = 0.3 * std::exp (-snareAt / 0.08) * noise;
                const double bed = 0.08 * (random.nextDouble() * 2.0 - 1.0);
                buffer.setSample (ch, i, static_cast<float> (kick + snare + bed));
            }
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

juce::MemoryBlock savedSession (juce::AudioProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    return state;
}

void reopen (Editor& host)
{
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);
    host.settle();
}

// The window at its default size, at 100%, for check.sh screens (LIMITER1_SCREENS), taken as the audio plays: a meter
// falls back once the audio stops, so no settling first.
void writeShot (Editor& host, const juce::String& name) { harness::writeSnapshot (*host.editor, name, {}, 1.0f); }

} // namespace

TEST_CASE ("The Full view: Gain as a slim fader down the graph's left edge, its value riding beside the thumb, the tray closed")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.isCompact());
    CHECK_FALSE (body.isTrayOpen());
    auto& gain = body.gainColumn();
    CHECK (gain.isShowing());
    CHECK (gain.fader().getTitle() == "Gain");
    CHECK (gain.name() == "Gain");
    CHECK (staple::helpTextOf (gain) == "How much louder");
    // No Limiter pill: the old tray of Ceiling and Inflate is gone, the Ceiling being the graph's Ceiling Line.
    CHECK_FALSE (gain.hasTray());
    CHECK_FALSE (body.controlSlab().isVisible());
    CHECK_FALSE (body.compactGainControl().isVisible());
    CHECK_FALSE (body.compactCeilingControl().isVisible());

    // The fader runs down the body's left edge, the graph beside it to the meters, both to the body's foot.
    const auto graph = body.display().getBounds();
    CHECK (gain.getX() == 0);
    CHECK (gain.getWidth() == staple::FaderColumn::width);
    CHECK (gain.getBottom() == body.getHeight());
    CHECK (graph.getX() == gain.getRight() + staple::tokens::layout::gap);
    CHECK (graph.getBottom() == body.getHeight());
    CHECK (graph.getRight() < body.gainReductionMeter().getX());

    // Its value rides on a tag beside the thumb, following it, and never leaves the column (nor the graph's height).
    REQUIRE (gain.valueRides());
    CHECK (gain.valueText() == "0.0");
    const auto column = gain.getLocalBounds().toFloat();
    const auto low = gain.tagArea();
    CAPTURE (low.toString(), column.toString());
    CHECK (column.contains (low));
    host.set (ids::gainId, 12.0f);
    host.settleUntil ([&] { return gain.valueText() == "+12.0"; });
    CHECK (gain.valueText() == "+12.0");
    const auto middle = gain.tagArea();
    CHECK (middle.getCentreY() < low.getCentreY());
    host.set (ids::gainId, static_cast<float> (limiter1::parameterRanges::gain.high));
    host.settle();
    const auto top = gain.tagArea();
    CHECK (top.getCentreY() < middle.getCentreY());
    CAPTURE (top.toString());
    CHECK (column.contains (top));
    CHECK (gain.getY() + top.getY() >= graph.getY());
    // The thumb's value beside the thumb, at the fader's right.
    CHECK (top.getX() >= gain.fader().getRight());

    // Its track fills to the gain that gets through: all of it while nothing is limited.
    host.set (ids::gainId, 6.5f);
    host.settle();
    REQUIRE (gain.fader().readLevel != nullptr);
    CHECK_THAT (gain.fader().readLevel(), WithinAbs (6.5, 0.05));
    // Double-click the fader to return its default; type a value into it as eq1's faders take one.
    {
        auto& fader = gain.fader();
        const auto at = fader.getLocalBounds().toFloat().getCentre();
        fader.mouseDown (harness::mouseEvent (fader, at, juce::ModifierKeys::leftButtonModifier, at, 2));
        fader.mouseUp (harness::mouseEvent (fader, at, {}, at, 2));
        host.settle();
        CHECK_THAT (host.value (ids::gainId), WithinAbs (0.0, 1.0e-3));
    }
    CHECK_THAT (gain.fader().valueFromTextFunction ("+4.5"), WithinAbs (4.5, 1.0e-3));
    CHECK_THAT (gain.fader().valueFromTextFunction ("+4.5 dB"), WithinAbs (4.5, 1.0e-3));
}

TEST_CASE ("The Advanced tray: closed, a tab at the graph's bottom-left; open, Timing, Channel Linking, Inflate and Clip on a card over the graph's foot")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& tray = body.advancedTray();
    auto& groups = body.trayGroups();
    const auto graph = body.display().getBounds();

    // Closed by default: only its « tab, at the graph's bottom-left.
    CHECK_FALSE (body.isTrayOpen());
    CHECK_FALSE (host.processor.trayOpen());
    CHECK (tray.getBounds() == graph);
    CHECK (tray.openTab().isShowing());
    CHECK (tray.openTab().getTitle() == "Open Advanced");
    const auto tab = tray.openTab().getBounds() + tray.getPosition();
    CHECK (tab.getX() - graph.getX() <= staple::DisplayTray::margin);
    CHECK (graph.getBottom() - tab.getBottom() <= staple::DisplayTray::margin);
    CHECK_FALSE (groups.isVisible());
    for (const auto* id : { ids::lookaheadId, ids::attackId, ids::releaseId, ids::transientLinkId, ids::inflateEffectId, ids::clipId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.labelledKnob (id).isShowing());
    }

    // The tab opens it, kept with the session but in no undo step, sliding over plugkit's motion token.
    const int steps = host.processor.session().editHistory().undoSteps();
    tray.openTab().onClick();
    CHECK (body.isTrayOpen());
    CHECK (host.processor.trayOpen());
    host.settleAnimations();
    CHECK (tray.openness() == 1.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    CHECK (groups.isShowing());
    CHECK (tray.closeTab().isShowing());
    CHECK_FALSE (tray.openTab().isVisible());

    // Captions left to right, a hairline between each two.
    REQUIRE (groups.numGroups() == 4);
    CHECK (groups.dividers().size() == 3);
    for (int g = 0; g + 1 < groups.numGroups(); ++g)
        CHECK (groups.groupArea (g).getRight() <= groups.groupArea (g + 1).getX());

    // Every control in its group, on the card, the card on the graph and clear of the meters.
    const auto card = tray.cardArea() + tray.getPosition();
    CHECK (graph.contains (card));
    CHECK (card.getRight() < body.gainReductionMeter().getX());
    CHECK (card.getX() > body.gainColumn().getRight());
    const auto in = [&] (const juce::String& id, int group) {
        auto& knob = body.labelledKnob (id);
        CAPTURE (id);
        CHECK (knob.isShowing());
        const auto at = body.getLocalArea (&knob, knob.getLocalBounds());
        CAPTURE (at.toString(), card.toString());
        CHECK (card.contains (at));
        const auto area = groups.groupArea (group) + body.getLocalPoint (&groups, juce::Point<int>());
        CHECK (area.getX() <= at.getX());
        CHECK (at.getRight() <= area.getRight());
        CHECK (staple::helpTextOf (knob).isNotEmpty());
    };
    in (ids::lookaheadId, 0);
    in (ids::attackId, 0);
    in (ids::releaseId, 0);
    in (ids::transientLinkId, 1);
    in (ids::inflateEffectId, 2);
    in (ids::clipId, 3);
    // The rings: Release Link on Transients' knob, Inflate Curve on Effect's, each its own parameter, over its knob.
    for (auto [ring, knobId, name] : { std::tuple { &body.releaseLinkRing(), ids::transientLinkId, "Release Link" },
                                       std::tuple { &body.curveRing(), ids::inflateEffectId, "Inflate Curve" } })
    {
        CAPTURE (name);
        auto& knob = body.labelledKnob (knobId).knob();
        CHECK (ring->getTitle() == name);
        CHECK (ring->ringTitle().contains (name));
        CHECK (body.getLocalArea (ring, ring->getLocalBounds()) == body.getLocalArea (&knob, knob.getLocalBounds()));
        CHECK (staple::helpTextOf (*ring).isNotEmpty());
    }
    CHECK (body.releaseLinkRing().getFill() == staple::ParameterRing::Fill::fromStart);
    CHECK (body.curveRing().getFill() == staple::ParameterRing::Fill::fromCentre);
    // Auto, an icon above Release, centred on it.
    auto& autoRelease = body.autoReleaseButton();
    CHECK (autoRelease.isShowing());
    const auto release = body.getLocalArea (&body.labelledKnob (ids::releaseId), body.labelledKnob (ids::releaseId).getLocalBounds());
    const auto autoAt = body.getLocalArea (&autoRelease, autoRelease.getLocalBounds());
    CHECK (autoAt.getBottom() <= release.getY());
    CHECK (autoRelease.getIcon() == staple::Icon::automatic);
    CHECK (std::abs (autoAt.getCentreX() - release.getCentreX()) <= 1);
    CHECK (card.contains (autoAt));

    // At the window's narrowest the card still holds every control, and still keeps off the meters.
    {
        const auto& window = limiter1::PluginProcessor::window;
        editorOf (host).setSize (window.minimum.x, window.minimum.y);
        host.settle();
        const auto narrow = tray.cardArea() + tray.getPosition();
        CHECK (narrow.getRight() < body.gainReductionMeter().getX());
        for (auto* c : { static_cast<juce::Component*> (&body.labelledKnob (ids::clipId)), static_cast<juce::Component*> (&autoRelease) })
        {
            const auto at = body.getLocalArea (c, c->getLocalBounds());
            CAPTURE (at.toString(), narrow.toString());
            CHECK (narrow.contains (at));
        }
        editorOf (host).setSize (window.defaultSize.x, window.defaultSize.y);
        host.settle();
    }

    // The » closes it.
    tray.closeTab().onClick();
    host.settleAnimations();
    CHECK_FALSE (body.isTrayOpen());
    CHECK_FALSE (host.processor.trayOpen());
    CHECK_FALSE (groups.isVisible());
    CHECK (tray.openTab().isShowing());

    // Kept with the session: a new editor and a restored session open it as it was left.
    tray.openTab().onClick();
    host.settleAnimations();
    const auto saved = savedSession (host.processor);
    reopen (host);
    CHECK (bodyOf (host).isTrayOpen());
    CHECK (bodyOf (host).trayGroups().isShowing());
    bodyOf (host).advancedTray().closeTab().onClick();
    host.settleAnimations();
    CHECK_FALSE (bodyOf (host).isTrayOpen());
    host.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    host.settleUntil ([&] { return bodyOf (host).isTrayOpen(); });
    CHECK (bodyOf (host).isTrayOpen());
}

TEST_CASE ("The tray's rings set their own parameters: a drag on the lane, and Alt with the arrows on the knob, each one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    body.showTray (true, false);
    host.settleAnimations();
    auto& edits = host.processor.session().editHistory();
    for (auto [ring, knobId, id] : { std::tuple { &body.releaseLinkRing(), ids::transientLinkId, ids::releaseLinkId },
                                     std::tuple { &body.curveRing(), ids::inflateEffectId, ids::inflateCurveId } })
    {
        CAPTURE (id);
        auto& knob = body.labelledKnob (knobId).knob();
        // From the middle of its range, so either way has room.
        auto& p = *host.processor.parameterState().getParameter (id);
        host.set (id, p.convertFrom0to1 (0.5f));
        host.settle();
        const float knobBefore = host.value (knobId);
        const int steps = edits.undoSteps();

        // A drag up on the lane at 12 o'clock raises the ring's parameter, and leaves the knob's.
        const auto centre = knob.getFaceCentre();
        const juce::Point<float> onLane { centre.x, centre.y - knob.getFaceRadius() - staple::ParameterRing::offset };
        REQUIRE (knob.isOnRing (onLane));
        const float atDrag = host.value (id);
        const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
        knob.mouseDown (harness::mouseEvent (knob, onLane, mods, onLane));
        knob.mouseDrag (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), mods, onLane));
        knob.mouseUp (harness::mouseEvent (knob, onLane.translated (0.0f, -40.0f), mods, onLane));
        host.settle();
        CHECK (host.value (id) > atDrag);
        CHECK (host.value (knobId) == knobBefore);
        CHECK (edits.undoSteps() == steps + 1);

        // Alt with the down arrow on the knob lowers it again, the knob staying put.
        knob.grabKeyboardFocus();
        if (knob.hasKeyboardFocus (false))
        {
            const float atKey = host.value (id);
            host.press (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::altModifier, 0));
            host.settle();
            CHECK (host.value (id) < atKey);
            CHECK (host.value (knobId) == knobBefore);
        }
    }
}

TEST_CASE ("The tray's captions, ranges and defaults are the spec's")
{
    Editor host;
    auto& body = bodyOf (host);
    body.showTray (true, false);
    host.settle();
    auto& groups = body.trayGroups();
    for (int g = 0; g < groups.numGroups(); ++g)
        CHECK (groups.captionArea (g).getWidth() > 0);
    struct Row
    {
        const char* id;
        const char* label;
        double low, high, byDefault;
    };
    for (const auto& row : { Row { ids::lookaheadId, "Lookahead", 0.0, 5.0, 1.0 }, Row { ids::attackId, "Attack", 0.0, 10.0, 2.0 },
                             Row { ids::releaseId, "Release", 1.0, 1000.0, 200.0 }, Row { ids::transientLinkId, "Transients", 0.0, 100.0, 100.0 },
                             Row { ids::releaseLinkId, "", 0.0, 100.0, 100.0 }, Row { ids::inflateEffectId, "Effect", 0.0, 100.0, 0.0 },
                             Row { ids::inflateCurveId, "", -50.0, 50.0, 0.0 }, Row { ids::clipId, "Clip", 0.0, 6.0, 0.0 } })
    {
        CAPTURE (row.id);
        auto& p = *host.processor.parameterState().getParameter (row.id);
        const auto range = p.getNormalisableRange();
        CHECK_THAT (range.start, WithinAbs (row.low, 1.0e-4));
        CHECK_THAT (range.end, WithinAbs (row.high, 1.0e-4));
        CHECK_THAT (range.convertFrom0to1 (p.getDefaultValue()), WithinAbs (row.byDefault, 1.0e-3));
        if (juce::String (row.label).isNotEmpty())
            CHECK (body.labelledKnob (row.id).labelText() == row.label);
    }
    // The rings start at their parameters' defaults.
    CHECK_THAT (body.releaseLinkRing().getValue(), WithinAbs (100.0, 1.0e-3));
    CHECK_THAT (body.curveRing().getValue(), WithinAbs (0.0, 1.0e-3));
    CHECK (host.processor.parameterState().getParameter (ids::autoReleaseId)->getDefaultValue() == 1.0f);
    CHECK (body.autoReleaseButton().getToggleState());
}

TEST_CASE ("The Compact view: Gain and Ceiling as big knobs either side of the tray's controls but Clip, the meters lying under them, nothing overlapping at 960 x 520")
{
    Editor host;
    auto& session = host.processor.session();
    REQUIRE (session.offersCompactView());
    session.setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return bodyOf (host).isCompact(); });
    auto& body = bodyOf (host);
    CHECK (body.isCompact());
    CHECK (editorOf (host).getWidth() == 960);
    CHECK (editorOf (host).getHeight() == 520);
    CHECK_FALSE (body.display().isVisible());
    CHECK_FALSE (body.gainColumn().isVisible());
    CHECK_FALSE (body.advancedTray().isVisible());
    CHECK_FALSE (body.gainReductionMeter().isVisible());
    CHECK_FALSE (body.loudnessMeter().isVisible());
    CHECK (footerOf (host).viewSwitch().shownView() == plugkit::ui::Session::View::compact);

    // The strip, left to right: Gain, Timing, Channel Linking, Inflate, Ceiling, on the slab.
    auto& strip = body.compactControls();
    auto& groups = strip.groups();
    CHECK (body.controlSlab().isShowing());
    CHECK (groups.isShowing());
    REQUIRE (groups.numGroups() == 3);
    const auto slab = body.controlSlab().getBounds();
    const auto groupsAt = groups.getBounds();
    for (auto* hero : { &body.compactGainControl(), &body.compactCeilingControl() })
    {
        CHECK (hero->isShowing());
        CHECK (hero->knob().getWidth() >= static_cast<int> (staple::tokens::knob::hero));
        CHECK (hero->getLocalBounds().contains (hero->knob().getBounds())); // not clipped at its sides
        CHECK (slab.contains (hero->getBounds()));
    }
    CHECK (body.compactGainControl().getRight() <= groupsAt.getX());
    CHECK (groupsAt.getRight() <= body.compactCeilingControl().getX());
    CHECK (slab.contains (groupsAt));
    CHECK (body.compactGainControl().knob().getTitle() == "Gain");
    CHECK (body.compactCeilingControl().knob().getTitle() == "Ceiling");

    // The same controls as the tray's, by the same names and with the same rings and Auto icon; no Clip.
    for (const auto* id : { ids::lookaheadId, ids::attackId, ids::releaseId, ids::transientLinkId, ids::inflateEffectId })
    {
        CAPTURE (id);
        auto* knob = strip.knob (id);
        REQUIRE (knob != nullptr);
        CHECK (knob->isShowing());
        CHECK (knob->labelText() == body.labelledKnob (id).labelText());
        CHECK (staple::helpTextOf (*knob) == staple::helpTextOf (body.labelledKnob (id)));
        const auto at = body.getLocalArea (knob, knob->getLocalBounds());
        CHECK (slab.contains (at));
    }
    CHECK (strip.knob (ids::clipId) == nullptr);
    CHECK (strip.releaseLinkRing().getTitle() == "Release Link");
    CHECK (strip.curveRing().getTitle() == "Inflate Curve");
    CHECK (strip.autoReleaseButton().isShowing());
    CHECK (strip.autoReleaseButton().getToggleState());
    // A move in one view shows in the other.
    host.set (ids::attackId, 5.0f);
    host.settleUntil ([&] { return std::abs (strip.knob (ids::attackId)->knob().getValue() - 5.0) < 1.0e-3; });
    CHECK_THAT (strip.knob (ids::attackId)->knob().getValue(), WithinAbs (5.0, 1.0e-3));
    CHECK_THAT (body.labelledKnob (ids::attackId).knob().getValue(), WithinAbs (5.0, 1.0e-3));

    // Under the slab, the meters lying down, the switch at their left showing TP first: the output's peaks over the Gain
    // Reduction.
    auto& peaks = body.compactPeakMeter();
    auto& reduction = body.compactReductionMeter();
    auto& meterSwitch = body.compactMeterSwitch();
    CHECK (meterSwitch.isShowing());
    CHECK (meterSwitch.chosen() == 0);
    CHECK (meterSwitch.segment (0).getTitle() == "TP");
    CHECK (meterSwitch.segment (1).getTitle() == "Loudness");
    CHECK (peaks.isShowing());
    CHECK (reduction.isShowing());
    CHECK_FALSE (body.compactLoudnessMeter().isVisible());
    CHECK (peaks.config().orientation == plugkit::ui::PeakMeter::Orientation::lying);
    CHECK_THAT (peaks.config().lowDb, WithinAbs (-32.0, 1.0e-9));
    CHECK_THAT (peaks.config().highDb, WithinAbs (0.0, 1.0e-9));
    CHECK_THAT (peaks.config().scaleStepDb, WithinAbs (4.0, 1.0e-9));
    CHECK (peaks.config().numberColour (-1.5) == staple::tokens::colour::meter1);
    CHECK (reduction.config().kind == plugkit::ui::PeakMeter::Kind::reduction);
    CHECK (reduction.config().showsNumber);
    CHECK (peaks.getY() >= slab.getBottom());
    CHECK (reduction.getY() >= peaks.getBottom());
    CHECK (meterSwitch.getRight() <= peaks.getX());
    CHECK (reduction.getBottom() <= body.getHeight());

    // Loudness swaps them for the Loudness Panel lying down, its Target chip and Match its own.
    click (meterSwitch.segment (1));
    host.settle();
    CHECK (body.compactShowsLoudness());
    CHECK_FALSE (peaks.isVisible());
    auto& lying = body.compactLoudnessMeter();
    CHECK (lying.isShowing());
    CHECK (lying.getBottom() <= body.getHeight());
    CHECK (body.compactTargetChip().isShowing());
    CHECK (body.compactTargetChip().getButtonText() == minus + "14 (Strm)");
    CHECK (body.compactMatchButton().isShowing());
    // None of its chips cut short (plugkit PR 322).
    CHECK (body.compactTargetChip().getWidth() >= body.compactTargetChip().getIdealWidth());
    CHECK (lying.readingChip().getWidth() >= lying.readingChip().getIdealWidth());
    CHECK (lying.scaleChip().getWidth() >= lying.scaleChip().getIdealWidth());
    body.compactTargetChip().pick (static_cast<int> (limiter1::Target::podcast));
    host.settle();
    CHECK (host.processor.heldSettings().target == limiter1::Target::podcast);

    // Nothing overlaps: the body's visible children, pairwise, except what lies over its own parent's parts.
    std::vector<juce::Component*> parts { &body.compactGainControl(), &groups, &body.compactCeilingControl(), &meterSwitch, &lying };
    for (size_t i = 0; i < parts.size(); ++i)
        for (size_t j = i + 1; j < parts.size(); ++j)
        {
            CAPTURE (i, j);
            CHECK_FALSE (parts[i]->getBounds().intersects (parts[j]->getBounds()));
        }

    // With the tray open in the Full view, the Compact view still shows none of it.
    host.processor.setTrayOpen (true);
    host.settle();
    CHECK_FALSE (body.labelledKnob (ids::attackId).isShowing());

    // Back to Full: the graph, the fader and the tray again.
    session.setView (plugkit::ui::Session::View::full);
    host.settleUntil ([&] { return ! bodyOf (host).isCompact(); });
    CHECK (body.display().isShowing());
    CHECK (body.gainColumn().isShowing());
    CHECK (body.labelledKnob (ids::attackId).isShowing());
    CHECK_FALSE (body.compactControls().groups().isVisible());
    CHECK (footerOf (host).viewSwitch().shownView() == plugkit::ui::Session::View::full);
    CHECK (editorOf (host).getWidth() == limiter1::PluginProcessor::window.defaultSize.x);
}

TEST_CASE ("The meter column: Gain Reduction, the input and output levels, and the Loudness Panel, the Loudness toggle under them")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& gr = body.gainReductionMeter();
    auto& in = body.inputMeter();
    auto& out = body.outputMeter();
    auto& loudness = body.loudnessMeter();
    for (juce::Component* c : { static_cast<juce::Component*> (&gr), static_cast<juce::Component*> (&in),
                                static_cast<juce::Component*> (&out), static_cast<juce::Component*> (&loudness),
                                static_cast<juce::Component*> (&body.loudnessToggle()) })
        CHECK (c->isShowing());
    // Left to right, right of the graph, none overlapping.
    CHECK (body.display().getRight() < gr.getX());
    CHECK (gr.getRight() <= in.getX());
    CHECK (in.getRight() <= out.getX());
    CHECK (out.getRight() <= loudness.getX());
    CHECK (loudness.getRight() <= body.getWidth());
    CHECK (loudness.getWidth() == plugkit::ui::LoudnessPanel::standingWidth);
    CHECK (gr.config().kind == plugkit::ui::PeakMeter::Kind::reduction);
    CHECK (in.bars() == 2);
    CHECK (out.bars() == 2);
    CHECK (gr.config().showsNumber);
    CHECK (out.config().showsNumber);
    CHECK_FALSE (in.config().showsNumber);

    // The output's held peak reads green while it stays under the Ceiling, else not.
    REQUIRE (out.config().numberColour != nullptr);
    CHECK (out.config().numberColour (-1.5) == staple::tokens::colour::meter1);
    CHECK (out.config().numberColour (-0.5) != staple::tokens::colour::meter1);
    host.set (ids::gainId, 12.0f);
    playBeat (host, 1.5);
    host.settleUntil ([&] { return out.heldDb() > -12.0 && gr.heldDb() > 0.5; });
    CHECK (out.heldDb() <= host.processor.heldSettings().ceilingDb + 0.05);
    CHECK (out.config().numberColour (out.heldDb()) == staple::tokens::colour::meter1);
    CHECK (gr.heldDb() > 0.5);
    // The input's peak, before the limiter, is louder than the output's.
    CHECK (in.shownDb (0) >= out.shownDb (0) - 0.1);
}

TEST_CASE ("The Target chip on the Loudness Panel picks the Target, reading like -14 (Strm)")
{
    using limiter1::Target;
    CHECK (limiter1::Body::targetChipText (Target::streaming) == minus + "14 (Strm)");
    CHECK (limiter1::Body::targetChipText (Target::appleMusic) == minus + "16 (Apple)");
    CHECK (limiter1::Body::targetChipText (Target::podcast) == minus + "16 (Pod)");
    CHECK (limiter1::Body::targetChipText (Target::broadcast) == minus + "23 (Bcast)");
    CHECK (limiter1::Body::targetChipText (Target::loudMaster) == minus + "9 (Loud)");
    CHECK (limiter1::Body::targetChipText (Target::off) == "Off");

    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& chip = body.targetChip();
    CHECK (chip.isShowing());
    CHECK (body.loudnessMeter().isParentOf (&chip));
    CHECK (chip.getButtonText() == minus + "14 (Strm)");
    // Its menu offers the six Targets, Streaming first and Off last.
    juce::StringArray items;
    const auto menu = chip.menu();
    for (juce::PopupMenu::MenuItemIterator item (menu); item.next();)
        items.add (item.getItem().text);
    CHECK (items == juce::StringArray { "Streaming " + minus + "14", "Apple Music " + minus + "16", "Podcast " + minus + "16",
                                        "Broadcast " + minus + "23", "Loud master " + minus + "9", "Off" });
    // A pick writes the Target as one undo step; the panel's scale chip names it.
    const int steps = host.processor.session().editHistory().undoSteps();
    chip.pick (static_cast<int> (Target::broadcast));
    host.settle();
    CHECK (host.processor.heldSettings().target == Target::broadcast);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settleUntil ([&] { return chip.getButtonText() == minus + "23 (Bcast)"; });
    CHECK (chip.getButtonText() == minus + "23 (Bcast)");
    CHECK (body.loudnessMeter().scaleText().contains ("Bcast"));
    // The scale chip keeps its width for the longer name (plugkit PR 304).
    host.settle();
    CHECK (body.loudnessMeter().scaleChip().getWidth() > 0);
    CHECK_THAT (body.loudnessMeter().target(), WithinAbs (-23.0, 1.0e-6));

    // Match is the panel's too, and has nothing to reach while the Target is Off.
    CHECK (body.loudnessMeter().isParentOf (&body.matchButton()));
    CHECK (body.matchButton().isEnabled());
    chip.pick (static_cast<int> (Target::off));
    host.settleUntil ([&] { return ! body.matchButton().isEnabled(); });
    CHECK_FALSE (body.matchButton().isEnabled());
    CHECK (chip.getButtonText() == "Off");
}

TEST_CASE ("The Loudness Panel's pause holds the readings and its restart clears them")
{
    Editor host;
    auto& panel = bodyOf (host).loudnessMeter();
    host.set (ids::gainId, 6.0f);
    playBeat (host, 3.5);
    host.settleUntil ([&] { return std::isfinite (host.processor.readLoudness().integrated); });
    REQUIRE (panel.pauseButton().isShowing());
    click (panel.pauseButton());
    CHECK (host.processor.loudnessPaused());
    const double held = host.processor.readLoudness().integrated;
    // Louder audio, played on without preparing again, moves nothing while paused.
    {
        juce::AudioBuffer<float> loud (host.processor.getTotalNumOutputChannels(), 960);
        juce::MidiBuffer midi;
        for (int b = 0; b < 50; ++b)
        {
            for (int ch = 0; ch < loud.getNumChannels(); ++ch)
                for (int i = 0; i < loud.getNumSamples(); ++i)
                    loud.setSample (ch, i, 0.9f * std::sin (0.13f * static_cast<float> (b * 960 + i)));
            host.processor.processBlock (loud, midi);
            host.settle (5);
        }
    }
    CHECK (host.processor.readLoudness().integrated == held);
    click (panel.pauseButton());
    CHECK_FALSE (host.processor.loudnessPaused());
    click (panel.restartButton());
    juce::AudioBuffer<float> silence (host.processor.getTotalNumOutputChannels(), 960);
    silence.clear();
    juce::MidiBuffer midi;
    host.processor.processBlock (silence, midi);
    host.settleUntil ([&] { return ! std::isfinite (host.processor.readLoudness().integrated); });
    CHECK_FALSE (std::isfinite (host.processor.readLoudness().integrated));
}

TEST_CASE ("The Loudness toggle hides the loudness column, widening the graph, kept with the session")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& toggle = body.loudnessToggle();
    CHECK (toggle.getToggleState());
    CHECK (toggle.getButtonText() == "Loudness");
    // Under the meters.
    CHECK (toggle.getY() >= body.outputMeter().getBottom());
    const int graphWidth = body.display().getWidth();
    const int steps = host.processor.session().editHistory().undoSteps();
    click (toggle);
    host.settle();
    CHECK_FALSE (host.processor.loudnessShown());
    CHECK_FALSE (body.loudnessMeter().isVisible());
    CHECK (body.display().getWidth() == graphWidth + body.loudnessMeter().getWidth() + limiter1::Body::metersGap);
    CHECK (body.outputMeter().getRight() <= body.getWidth());
    CHECK (host.processor.session().editHistory().undoSteps() == steps);

    const auto saved = savedSession (host.processor);
    reopen (host);
    CHECK_FALSE (bodyOf (host).loudnessMeter().isVisible());
    CHECK_FALSE (bodyOf (host).loudnessToggle().getToggleState());
    click (bodyOf (host).loudnessToggle());
    host.settle();
    CHECK (bodyOf (host).loudnessMeter().isShowing());
    host.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    host.settleUntil ([&] { return ! bodyOf (host).loudnessMeter().isVisible(); });
    CHECK_FALSE (bodyOf (host).loudnessMeter().isVisible());
}

TEST_CASE ("The bottom bar, left to right: Global Bypass, Style, then the Quality readout, the Output readout, Full | Compact and UI Scale, in both views, none overlapping or clipped at the narrowest")
{
    Editor host;
    auto& footer = footerOf (host);
    const std::vector<juce::Component*> order { &footer.globalBypass(),  &footer.styleSelector(), &footer.qualityReadout(),
                                                &footer.outputReadout(), &footer.viewSwitch(),    &footer.uiScaleMenu() };
    CHECK (footer.items() == order);
    const auto compact = GENERATE (false, true);
    CAPTURE (compact);
    host.processor.session().setView (compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full);
    host.settleUntil ([&] { return bodyOf (host).isCompact() == compact; });
    // At its narrowest, the Compact view's 960 px or the Full view's minimum, at the Quality readout's longest text and
    // with "Bypassed" showing beside the power button.
    const auto& window = compact ? limiter1::PluginProcessor::compactWindow : limiter1::PluginProcessor::window;
    editorOf (host).setSize (window.minimum.x, window.minimum.y);
    host.set (ids::ditherId, static_cast<float> (limiter1::DitherDepth::bits24));
    host.set (ids::globalBypassId, 1.0f);
    host.settleUntil ([&] { return footer.globalBypass().isBypassedLabelShown() && footer.qualityReadout().getButtonText().contains ("24 bit"); });
    host.settle();
    for (size_t i = 0; i < order.size(); ++i)
    {
        CAPTURE (i, order[i]->getTitle());
        CHECK (order[i]->isShowing());
        CHECK (footer.getLocalBounds().contains (order[i]->getBounds()));
        if (i + 1 < order.size())
        {
            CHECK (order[i]->getRight() + staple::tokens::footer::gap <= order[i + 1]->getX());
            CHECK (order[i]->getExplicitFocusOrder() < order[i + 1]->getExplicitFocusOrder());
        }
    }
    CHECK (footer.styleSelector().getWidth() == footer.styleSelector().getIdealWidth());
    CHECK_FALSE (footer.qualityReadout().isShrunk());
    CHECK (footer.outputReadout().getWidth() >= footer.outputReadout().getIdealWidth());
    CHECK (footer.viewSwitch().getWidth() == footer.viewSwitch().idealWidth());

    CHECK (footer.styleSelector().getLabel() == "Style");
    CHECK (footer.styleSelector().chip().getButtonText() == "Transparent");
    CHECK (footer.qualityReadout().getTitle() == "Quality");
}

TEST_CASE ("The Quality readout reads True Peak, the Oversampling, Dither and the DC Filter as they play")
{
    limiter1::Settings settings;
    CHECK (limiter1::qualityText (settings) == juce::String::fromUTF8 ("TP \xc2\xb7 4x \xc2\xb7 DC"));
    settings.truePeak = false;
    settings.oversampling = limiter1::Oversampling::x1;
    settings.dither = limiter1::DitherDepth::bits16;
    settings.dcFilter = false;
    CHECK (limiter1::qualityText (settings) == juce::String::fromUTF8 ("No OS \xc2\xb7 16 bit"));

    Editor host;
    auto& readout = footerOf (host).qualityReadout();
    host.set (ids::oversamplingId, static_cast<float> (limiter1::Oversampling::x8));
    host.settleUntil ([&] { return readout.getButtonText().contains ("8x"); });
    CHECK (readout.getButtonText() == juce::String::fromUTF8 ("TP \xc2\xb7 8x \xc2\xb7 DC"));
}

TEST_CASE ("The Quality readout opens the Quality popover: True Peak, Oversampling, Dither and DC Filter, top to bottom, each writing its host parameter as one undo step")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& popover = footer.qualityPopover();
    CHECK_FALSE (popover.isOpen());
    click (footer.qualityReadout());
    host.settle();
    REQUIRE (popover.isOpen());
    CHECK (footer.qualityReadout().isOpen());
    const std::vector<juce::Component*> rows { &popover.truePeakButton(), &popover.oversamplingSelector(), &popover.ditherSelector(),
                                               &popover.dcFilterButton() };
    for (size_t i = 0; i < rows.size(); ++i)
    {
        CAPTURE (i);
        CHECK (rows[i]->isShowing());
        CHECK (popover.getCardBounds().contains (rows[i]->getBounds()));
        if (i + 1 < rows.size())
        {
            CHECK (rows[i]->getBottom() <= rows[i + 1]->getY());
            CHECK (rows[i]->getExplicitFocusOrder() < rows[i + 1]->getExplicitFocusOrder());
        }
    }
    CHECK (popover.truePeakButton().getTitle() == "True Peak");
    CHECK (popover.truePeakButton().getToggleState());
    CHECK (popover.oversamplingSelector().getLabel() == "Oversampling");
    CHECK (popover.oversamplingSelector().chip().getButtonText() == "4x");
    CHECK (popover.ditherSelector().getLabel() == "Dither");
    CHECK (popover.ditherSelector().chip().getButtonText() == "Off");
    CHECK (popover.dcFilterButton().getTitle() == "DC Filter");
    CHECK (popover.dcFilterButton().getToggleState());

    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    click (popover.truePeakButton());
    CHECK (host.value (ids::truePeakId) == 0.0f);
    click (popover.dcFilterButton());
    CHECK (host.value (ids::dcFilterId) == 0.0f);
    popover.oversamplingSelector().chip().pick (static_cast<int> (limiter1::Oversampling::x8));
    CHECK (host.value (ids::oversamplingId) == static_cast<float> (limiter1::Oversampling::x8));
    CHECK (history.undoSteps() == steps + 3);
    host.set (ids::truePeakId, 1.0f);
    host.settleUntil ([&] { return popover.truePeakButton().getToggleState(); });
    CHECK (popover.truePeakButton().getToggleState());
}

TEST_CASE ("Dither is one dropdown that sets Noise Shaping with it, as one undo step, read as 16 bit (Light)")
{
    Editor host;
    auto& chip = footerOf (host).qualityPopover().ditherSelector().chip();
    auto& history = host.processor.session().editHistory();
    // Off, then each depth with each Noise Shaping, in that order.
    juce::StringArray items;
    const auto menu = chip.menu();
    for (juce::PopupMenu::MenuItemIterator item (menu); item.next();)
        items.add (item.getItem().text);
    CHECK (items == juce::StringArray { "Off", "16 bit (Flat)", "16 bit (Light)", "16 bit (Strong)", "24 bit (Flat)", "24 bit (Light)", "24 bit (Strong)" });
    // The box is as wide as its widest text.
    CHECK (chip.widestIdealWidth() >= chip.widestIdealWidth (juce::StringArray { "16 bit (Strong)", "24 bit (Strong)", "16 bit (Light)", "24 bit (Light)" }));

    const int steps = history.undoSteps();
    chip.pick (limiter1::QualityPopover::ditherCode (limiter1::DitherDepth::bits16, limiter1::NoiseShaping::strong));
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::bits16));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return chip.getButtonText() == "16 bit (Strong)"; });
    CHECK (chip.getButtonText() == "16 bit (Strong)");

    // Off keeps the Noise Shaping for next time.
    chip.pick (0);
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));

    REQUIRE (history.canUndo());
    history.undo();
    history.undo();
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::light));

    // The host's values, as set apart, read back as one choice.
    host.set (ids::ditherId, static_cast<float> (limiter1::DitherDepth::bits24));
    host.set (ids::noiseShapingId, static_cast<float> (limiter1::NoiseShaping::flat));
    host.settleUntil ([&] { return chip.getButtonText() == "24 bit (Flat)"; });
    CHECK (chip.getButtonText() == "24 bit (Flat)");
}

TEST_CASE ("The bar's Full | Compact switch and the UI Scale menu's View section switch the view, and each follows the other")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& session = host.processor.session();
    click (footer.viewSwitch().switcher().segment (1));
    host.settleUntil ([&] { return bodyOf (host).isCompact(); });
    CHECK (session.view() == plugkit::ui::Session::View::compact);
    CHECK (bodyOf (host).isCompact());
    CHECK (editorOf (host).getWidth() == limiter1::PluginProcessor::compactWindow.defaultSize.x);
    CHECK (editorOf (host).getHeight() == limiter1::PluginProcessor::compactWindow.defaultSize.y);

    // The menu's View section, as its pick does.
    session.setView (plugkit::ui::Session::View::full);
    footer.uiScaleMenu().onPicked (100);
    host.settleUntil ([&] { return footer.viewSwitch().shownView() == plugkit::ui::Session::View::full; });
    CHECK (footer.viewSwitch().shownView() == plugkit::ui::Session::View::full);
    CHECK_FALSE (bodyOf (host).isCompact());
    CHECK (editorOf (host).getWidth() == limiter1::PluginProcessor::window.defaultSize.x);
}

TEST_CASE ("Picking a Style in the footer sets its own Attack and Release with it, as one undo step; the host's Style moves neither")
{
    Editor host;
    auto& history = host.processor.session().editHistory();
    host.set (ids::attackId, 8.0f);
    host.set (ids::releaseId, 700.0f);
    const int steps = history.undoSteps();

    footerOf (host).styleSelector().chip().pick (static_cast<int> (limiter1::Style::punchy));
    CHECK (host.value (ids::styleId) == static_cast<float> (limiter1::Style::punchy));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (5.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (120.0, 1.0e-2));
    CHECK (history.undoSteps() == steps + 1);

    REQUIRE (history.canUndo());
    history.undo();
    CHECK (host.value (ids::styleId) == static_cast<float> (limiter1::Style::transparent));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (8.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (700.0, 1.0e-1));

    host.set (ids::styleId, static_cast<float> (limiter1::Style::loud));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (8.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (700.0, 1.0e-1));
}

TEST_CASE ("The display's top bar: the State Light's Gain Reduction, Unity and Delta")
{
    Editor host;
    auto& display = bodyOf (host).display();
    host.settle();
    CHECK (display.stateText() == "Clear");
    CHECK (limiter1::Display::stateTextFor (2.44) == "2.4 dB");
    CHECK (limiter1::Display::stateTextFor (0.0) == "Clear");

    // Unity and Delta are the processor's, in no undo step; Delta shows only what the limiter takes away.
    const int steps = host.processor.session().editHistory().undoSteps();
    click (display.unityButton());
    click (display.deltaButton());
    CHECK (host.processor.unityOn());
    CHECK (host.processor.deltaOn());
    CHECK (display.graph().delta());
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    click (display.unityButton());
    click (display.deltaButton());
    CHECK_FALSE (host.processor.unityOn());
    CHECK_FALSE (display.graph().delta());

    host.set (ids::gainId, 12.0f);
    playBeat (host, 1.5);
    host.settleUntil ([&] { return display.stateText() != "Clear"; });
    CHECK (display.stateText().endsWith (" dB"));
}

TEST_CASE ("The display is one combined waveform: the louder channel, the Gain Reduction hanging from the top with a tag at most every half second, the Short-term loudness line and one Ceiling Line")
{
    Editor host;
    auto& display = bodyOf (host).display();
    auto& graph = display.graph();
    CHECK (graph.layout() == plugkit::ui::PeakHistoryGraph::Layout::combined);
    CHECK (graph.hasLoudnessLine());
    CHECK (display.ceilingLine().combined());
    // One graph: no other Peak History Graph in the editor.
    CHECK (host.findAll<plugkit::ui::PeakHistoryGraph>().size() == 1);
    // No box: it fades into the window at its edges.
    CHECK (plugkit::ui::PeakHistoryGraph::edgeFades.left > 0.0f);

    host.set (ids::gainId, 12.0f);
    playBeat (host, 3.0);
    host.settle();
    const auto tags = graph.reductionTags();
    CHECK_FALSE (tags.empty());
    // At most one a half-second over the five seconds shown.
    CHECK (tags.size() <= static_cast<size_t> (plugkit::ui::PeakHistoryGraph::spanSeconds / plugkit::ui::PeakHistoryGraph::tagSeconds) + 1);
    for (const auto& tag : tags)
        CHECK (tag.db >= plugkit::ui::PeakHistoryGraph::tagLeastDb);
    CHECK (std::isfinite (graph.loudnessAgo (0)));
}

TEST_CASE ("Dragging the Ceiling Line sets the Ceiling as one undo step, and a double-click returns its default")
{
    Editor host;
    auto& line = bodyOf (host).display().ceilingLine();
    auto& history = host.processor.session().editHistory();
    const float before = host.value (ids::ceilingId);
    const int steps = history.undoSteps();
    const auto from = line.handleCentre();
    const auto to = from.translated (0.0f, 40.0f);
    line.mouseDown (harness::mouseEvent (line, from, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseDrag (harness::mouseEvent (line, to, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseUp (harness::mouseEvent (line, to, {}, from));
    // Down is quieter.
    CHECK (host.value (ids::ceilingId) < before);
    CHECK (history.undoSteps() == steps + 1);
    REQUIRE (history.canUndo());
    history.undo();
    CHECK (host.value (ids::ceilingId) == before);

    host.set (ids::ceilingId, -6.0f);
    REQUIRE (host.value (ids::ceilingId) != before);
    // The second press of a double-click.
    const auto handle = line.handleCentre();
    line.mouseDown (harness::mouseEvent (line, handle, juce::ModifierKeys::leftButtonModifier, handle, 2));
    line.mouseUp (harness::mouseEvent (line, handle, {}, handle, 2));
    CHECK_THAT (host.value (ids::ceilingId), WithinAbs (before, 1.0e-4));
}

TEST_CASE ("Match sets Gain so the loudness meets the Target, as one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::targetId, static_cast<float> (limiter1::Target::loudMaster));
    playBeat (host, 3.5);
    const float before = host.value (ids::gainId);
    const int steps = host.processor.session().editHistory().undoSteps();
    click (body.matchButton());
    host.settle();
    CHECK (host.value (ids::gainId) > before);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
}

TEST_CASE ("Tab goes as the eye does: the top bar, the Ceiling Line, the Gain fader, then the tray's tab, its controls left to right and its close")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& display = body.display();
    auto& tray = body.advancedTray();
    const auto order = [] (juce::Component& c) { return c.getExplicitFocusOrder(); };
    CHECK (order (display.unityButton()) < order (display.deltaButton()));
    CHECK (order (display.deltaButton()) < order (display.ceilingLine()));
    CHECK (order (body.gainColumn().fader()) < order (tray.openTab()));
    CHECK (order (tray.openTab()) < order (body.labelledKnob (ids::lookaheadId).knob()));
    CHECK (order (body.labelledKnob (ids::lookaheadId).knob()) < order (body.labelledKnob (ids::attackId).knob()));
    // A knob's icon before it, its ring after it.
    CHECK (order (body.labelledKnob (ids::attackId).knob()) < order (body.autoReleaseButton()));
    CHECK (order (body.autoReleaseButton()) < order (body.labelledKnob (ids::releaseId).knob()));
    CHECK (order (body.labelledKnob (ids::transientLinkId).knob()) < order (body.releaseLinkRing()));
    CHECK (order (body.releaseLinkRing()) < order (body.labelledKnob (ids::inflateEffectId).knob()));
    CHECK (order (body.labelledKnob (ids::inflateEffectId).knob()) < order (body.curveRing()));
    CHECK (order (body.curveRing()) < order (body.labelledKnob (ids::clipId).knob()));
    CHECK (order (body.labelledKnob (ids::clipId).knob()) < order (tray.closeTab()));
    CHECK (order (tray.closeTab()) < order (body.gainReductionMeter()));
    CHECK (order (body.outputMeter()) < order (body.loudnessMeter()));
    CHECK (order (body.loudnessMeter()) < order (body.loudnessToggle()));
}

TEST_CASE ("Snapshots: the Full view with the tray closed, open, open at the narrowest, without the Loudness Panel and in Delta, then the Compact view with each of its meters, limiting a beat")
{
    // Named as eq1's are, for a look beside them: LIMITER1_SCREENS=<dir> writes them there.
    Editor host;
    auto& body = bodyOf (host);
    // Just after a kick, so the shot has the Gain Reduction it takes.
    host.set (ids::gainId, 9.0f);
    playBeat (host, 5.54);
    writeShot (host, "full");
    CHECK (body.display().stateText() != "Clear");
    body.showTray (true, false);
    playBeat (host, 1.04);
    writeShot (host, "full-tray-open");
    {
        // At the window's narrowest, the tray's cells narrowed to fit.
        const auto& window = limiter1::PluginProcessor::window;
        editorOf (host).setSize (window.minimum.x, window.minimum.y);
        playBeat (host, 1.04);
        writeShot (host, "full-tray-narrow");
        editorOf (host).setSize (window.defaultSize.x, window.defaultSize.y);
    }
    body.showTray (false, false);
    // The Loudness toggle off gives the graph the panel's room.
    click (body.loudnessToggle());
    host.settle();
    CHECK_FALSE (host.processor.loudnessShown());
    playBeat (host, 1.04);
    writeShot (host, "full-no-loudness");
    click (body.loudnessToggle());
    host.settle();
    CHECK (host.processor.loudnessShown());
    click (body.display().deltaButton());
    host.settleAnimations();
    playBeat (host, 2.04);
    writeShot (host, "full-delta");
    CHECK (host.processor.deltaOn());
    click (body.display().deltaButton());
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return body.isCompact(); });
    playBeat (host, 1.04);
    writeShot (host, "compact");
    click (body.compactMeterSwitch().segment (1));
    host.settle();
    CHECK (body.compactShowsLoudness());
    playBeat (host, 1.04);
    writeShot (host, "compact-loudness");
}
