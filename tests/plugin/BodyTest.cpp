// The editor's body and footer: Gain and Ceiling up front with their readings and hints; the footer's pieces in the
// suite's order, Style picked with its own Attack and Release as one undo step; the footer's Advanced opening the
// advanced row, kept with the session but in no Preset or undo step; Noise Shaping greyed while Dither is off; the
// latency's reading; the display's top bar (the State Light, Unity, Delta, the loudness against the Target and Match);
// Tab's order; and the snapshots.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"

#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>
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
const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");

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

void openAdvanced (Editor& host)
{
    if (! bodyOf (host).isExpanded())
        click (footerOf (host).advancedToggle());
    host.settle();
    REQUIRE (bodyOf (host).isExpanded());
}

// The window at its default size, at 100%, for check.sh screens (LIMITER1_SCREENS), taken as the audio plays: a meter
// falls back once the audio stops, so no settling first.
void writeShot (Editor& host, const juce::String& name) { harness::writeSnapshot (*host.editor, name, {}, 1.0f); }

} // namespace

TEST_CASE ("Up front: Gain, Ceiling and Inflate alone on a slab floating over the graph, each with its reading and hint")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.isExpanded());
    CHECK (body.gainControl().isShowing());
    CHECK (body.ceilingControl().isShowing());
    CHECK (body.inflateControl().isShowing());
    CHECK (body.gainControl().hintText() == "How much louder");
    CHECK (body.inflateControl().hintText() == "How full it sounds");
    CHECK (body.inflateControl().knob().getTitle() == "Inflate Effect");
    CHECK (body.ceilingControl().hintText() == "Highest peak out");
    CHECK (body.gainControl().knob().getTitle() == "Gain");
    CHECK (body.ceilingControl().knob().getTitle() == "Ceiling");
    for (const auto* id : { ids::inflateCurveId, ids::clipId, ids::attackId, ids::releaseId, ids::transientLinkId,
                            ids::releaseLinkId, ids::lookaheadId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.labelledKnob (id).isShowing());
    }
    CHECK_FALSE (body.truePeakButton().isShowing());
    CHECK_FALSE (body.oversamplingSelector().isShowing());

    // Side by side, Style and Target either side, centred on the slab; the slab narrower than the body, centred under the graph and flush with the
    // body's foot, the graph running under it, as gate1's does.
    const int middle = (body.styleSelector().getX() + body.targetSelector().getRight()) / 2;
    CHECK (std::abs (middle - body.controlSlab().getBounds().getCentreX()) <= 1);
    CHECK (body.gainControl().getY() == body.ceilingControl().getY());
    CHECK (body.ceilingControl().getY() == body.inflateControl().getY());
    const auto slab = body.controlSlab().getBounds();
    const auto graph = body.display().getBounds();
    CHECK (slab.getWidth() < graph.getWidth() * 3 / 4);
    CHECK (std::abs (slab.getCentreX() - graph.getCentreX()) <= 1);
    CHECK (slab.getBottom() == body.getHeight());
    CHECK (graph.getBottom() == body.getHeight());

    CHECK (body.gainControl().valueText() == "0.0 dB");
    CHECK (body.ceilingControl().valueText() == minus + "1.0 dBTP");
    host.set (ids::gainId, 6.5f);
    host.set (ids::truePeakId, 0.0f);
    host.settleUntil ([&] { return body.ceilingControl().valueText().endsWith ("dBFS"); });
    CHECK (body.gainControl().valueText() == "+6.5 dB");
    CHECK (body.ceilingControl().valueText() == minus + "1.0 dBFS");
}

TEST_CASE ("The Gain Reduction and Output meters read as the number above their bars, with no scale, like Loudness")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK (body.gainReductionMeter().showsNumberAbove());
    CHECK (body.outputMeter().showsNumberAbove());
}

TEST_CASE ("The footer, left to right: Global Bypass, then Advanced, the Output readout and UI Scale")
{
    Editor host;
    auto& footer = footerOf (host);
    host.settle();
    const std::vector<juce::Component*> order { &footer.globalBypass(), &footer.advancedToggle(), &footer.outputReadout(),
                                                &footer.uiScaleMenu() };
    for (size_t i = 0; i + 1 < order.size(); ++i)
    {
        CAPTURE (i);
        CHECK (order[i]->isShowing());
        CHECK (order[i]->getRight() <= order[i + 1]->getX());
        CHECK (order[i]->getExplicitFocusOrder() < order[i + 1]->getExplicitFocusOrder());
    }
}

TEST_CASE ("Style and Target sit beside the knobs, in plugkit's main panel row, a hairline between each and the knobs")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& style = body.styleSelector();
    auto& target = body.targetSelector();
    CHECK (style.isShowing());
    CHECK (target.isShowing());
    CHECK (style.getParentComponent() == &body);
    CHECK (target.getParentComponent() == &body);
    CHECK (style.getLabel() == "Style");
    CHECK (style.chip().getButtonText() == "Transparent");
    CHECK (target.getLabel() == "Target");
    CHECK (target.chip().getButtonText() == "Streaming " + minus + "14");
    CHECK (limiter1::Body::targetText (limiter1::Target::loudMaster) == "Loud master " + minus + "9");
    CHECK (limiter1::Body::targetText (limiter1::Target::off) == "Off");

    // Style, the knobs, Target, left to right, on the slab, centred on the knobs' faces.
    const auto slab = body.controlSlab().getBounds();
    CHECK (slab.contains (style.getBounds()));
    CHECK (slab.contains (target.getBounds()));
    CHECK (style.getRight() + staple::mainPanel::sideGap == body.gainControl().getX());
    CHECK (target.getX() >= body.inflateControl().getRight() + staple::mainPanel::sideGap);
    const int face = body.gainControl().getY() + body.gainControl().knob().getBounds().getCentreY();
    CHECK (std::abs (style.getBounds().getCentreY() - face) <= 1);
    CHECK (std::abs (target.getBounds().getCentreY() - face) <= 1);
    // The slab no wider than the row: its padding and the room for a knob's » either side.
    CHECK (slab.getWidth() == staple::mainPanel::slabWidth (style.getIdealWidth(), 3 * staple::mainPanel::heroColumn + 2 * staple::mainPanel::heroGap,
                                                            target.getIdealWidth()));
    // Tab: Style before Gain, Target after Inflate.
    CHECK (style.getExplicitFocusOrder() < body.gainControl().knob().getExplicitFocusOrder());
    CHECK (target.getExplicitFocusOrder() > body.inflateControl().knob().getExplicitFocusOrder());
}

TEST_CASE ("Picking a Style beside the knobs sets its own Attack and Release with it, as one undo step; the host's Style moves neither")
{
    Editor host;
    auto& history = host.processor.session().editHistory();
    host.set (ids::attackId, 8.0f);
    host.set (ids::releaseId, 700.0f);
    const int steps = history.undoSteps();

    bodyOf (host).styleSelector().chip().pick (static_cast<int> (limiter1::Style::punchy));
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

TEST_CASE ("The footer's Advanced opens the advanced row in four groups, kept with the session but in no undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    const int steps = host.processor.session().editHistory().undoSteps();
    const int closedHeight = body.controlSlab().getHeight();
    openAdvanced (host);
    CHECK (footerOf (host).advancedToggle().isOpen());
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    CHECK (body.controlSlab().getHeight() > closedHeight);
    // The slab spans the body, and the graph ends where its bell starts.
    CHECK (body.controlSlab().getWidth() == body.getWidth());
    CHECK (body.display().getBottom() == body.controlSlab().getY() + body.controlSlab().bellHeight());
    // The Advanced toggle stays where it was.
    for (const auto* id : { ids::inflateCurveId, ids::clipId, ids::attackId, ids::releaseId, ids::transientLinkId,
                            ids::releaseLinkId, ids::lookaheadId })
    {
        CAPTURE (id);
        auto& knob = body.labelledKnob (id);
        CHECK (knob.isShowing());
        // Above Gain, Ceiling and Inflate.
        CHECK (knob.getBottom() <= body.gainControl().getY());
        // What it does is its help, for the help strip under the footer.
        CHECK (staple::helpTextOf (knob).isNotEmpty());
    }
    for (juce::Component* c : { static_cast<juce::Component*> (&body.autoReleaseButton()), static_cast<juce::Component*> (&body.truePeakButton()),
                                static_cast<juce::Component*> (&body.oversamplingSelector()), static_cast<juce::Component*> (&body.ditherSelector()),
                                static_cast<juce::Component*> (&body.noiseShapingSelector()), static_cast<juce::Component*> (&body.dcFilterSelector()) })
        CHECK (c->isShowing());

    // The groups left to right: Character, Limiting, Quality, Finish.
    CHECK (body.labelledKnob (ids::clipId).getRight() <= body.labelledKnob (ids::attackId).getX());
    CHECK (body.labelledKnob (ids::releaseLinkId).getRight() <= body.labelledKnob (ids::lookaheadId).getX());
    CHECK (body.oversamplingSelector().getRight() <= body.ditherSelector().getX());
    // Auto under Release's reading; the three Finish selectors' boxes one width, lined up.
    CHECK (body.autoReleaseButton().getY() >= body.labelledKnob (ids::releaseId).getBottom());
    CHECK (std::abs (body.autoReleaseButton().getBounds().getCentreX() - body.labelledKnob (ids::releaseId).getBounds().getCentreX()) <= 1);
    for (auto* selector : { &body.noiseShapingSelector(), &body.dcFilterSelector() })
    {
        CHECK (selector->getRight() == body.ditherSelector().getRight());
        CHECK (selector->chip().getWidth() == body.ditherSelector().chip().getWidth());
        CHECK (selector->getY() > body.ditherSelector().getY());
    }
    CHECK (body.dcFilterSelector().chip().getButtonText() == "10 Hz");
    host.set (ids::dcFilterId, 0.0f);
    host.settleUntil ([&] { return body.dcFilterSelector().chip().getButtonText() == "Off"; });
    CHECK (body.dcFilterSelector().chip().getButtonText() == "Off");

    // Saved with the session: a new editor, and a restored session, open it again.
    const auto state = savedSession (host.processor);
    reopen (host);
    CHECK (bodyOf (host).isExpanded());
    CHECK (footerOf (host).advancedToggle().isOpen());
    click (footerOf (host).advancedToggle());
    host.settle();
    CHECK_FALSE (bodyOf (host).isExpanded());
    host.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    host.settleUntil ([&] { return footerOf (host).advancedToggle().isOpen(); });
    CHECK (bodyOf (host).isExpanded());
    CHECK (footerOf (host).advancedToggle().isOpen());
}

TEST_CASE ("Noise Shaping is greyed while Dither is off")
{
    Editor host;
    auto& body = bodyOf (host);
    openAdvanced (host);
    CHECK_FALSE (body.noiseShapingSelector().isEnabled());
    host.set (ids::ditherId, 1.0f);
    host.settleUntil ([&] { return body.noiseShapingSelector().isEnabled(); });
    CHECK (body.noiseShapingSelector().isEnabled());
}

TEST_CASE ("The Quality group reads the latency in ms and samples, and how to have none")
{
    CHECK (limiter1::Body::latencyTextFor (96, 48000.0) == "Latency 2.0 ms" + dot + "96 samples");
    CHECK (limiter1::Body::latencyTextFor (1, 48000.0) == "Latency 0.0 ms" + dot + "1 sample");

    Editor host;
    host.processor.prepareToPlay (48000.0, 512);
    auto& body = bodyOf (host);
    openAdvanced (host);
    const int samples = limiter1::Engine::latencySamplesFor (host.processor.heldSettings(), 48000.0);
    REQUIRE (samples > 0);
    host.settle();
    CHECK (body.latencyText() == limiter1::Body::latencyTextFor (samples, 48000.0));
    CHECK (body.latencyNoteText().contains ("Lookahead 0"));

    host.set (ids::lookaheadId, 0.0f);
    host.set (ids::oversamplingId, 0.0f);
    host.set (ids::truePeakId, 0.0f);
    host.settleUntil ([&] { return body.latencyText().endsWith ("0 samples"); });
    CHECK (body.latencyText() == limiter1::Body::latencyTextFor (0, 48000.0));
    CHECK (body.latencyNoteText().startsWith ("None"));
}

TEST_CASE ("The display's top bar: the State Light's Gain Reduction, Unity and Delta, and the loudness against the Target")
{
    Editor host;
    auto& display = bodyOf (host).display();
    host.settle();
    CHECK (display.stateText() == "Clear");
    CHECK (limiter1::Display::stateTextFor (2.44) == "2.4 dB");
    CHECK (limiter1::Display::stateTextFor (0.0) == "Clear");
    CHECK (display.loudnessLabel() == "Integrated" + dot + "target " + minus + "14");
    CHECK (display.matchButton().isShowing());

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
    CHECK (display.loudnessValue().endsWith (" LUFS"));
    CHECK_FALSE (display.loudnessValue().startsWith (minus + "inf"));

    // With the Target Off, neither the loudness against it nor Match.
    host.set (ids::targetId, static_cast<float> (limiter1::Target::off));
    host.settleUntil ([&] { return ! display.matchButton().isVisible(); });
    CHECK_FALSE (display.matchButton().isVisible());
    CHECK (display.loudnessLabel().isEmpty());
}

TEST_CASE ("Match sets Gain so the loudness meets the Target, as one undo step")
{
    Editor host;
    auto& display = bodyOf (host).display();
    host.set (ids::targetId, static_cast<float> (limiter1::Target::loudMaster));
    playBeat (host, 3.5);
    const float before = host.value (ids::gainId);
    const int steps = host.processor.session().editHistory().undoSteps();
    click (display.matchButton());
    host.settle();
    CHECK (host.value (ids::gainId) > before);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
}

TEST_CASE ("Tab goes as the eye does: the top bar, the Ceiling Line, Gain, Ceiling and Inflate, then the advanced row")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& display = body.display();
    openAdvanced (host);
    CHECK (display.unityButton().getExplicitFocusOrder() < display.deltaButton().getExplicitFocusOrder());
    CHECK (display.deltaButton().getExplicitFocusOrder() < display.matchButton().getExplicitFocusOrder());
    CHECK (display.matchButton().getExplicitFocusOrder() < display.ceilingLine().getExplicitFocusOrder());
    CHECK (body.gainControl().knob().getExplicitFocusOrder() < body.ceilingControl().knob().getExplicitFocusOrder());
    CHECK (body.ceilingControl().knob().getExplicitFocusOrder() < body.inflateControl().knob().getExplicitFocusOrder());
    CHECK (body.inflateControl().knob().getExplicitFocusOrder() < body.labelledKnob (ids::inflateCurveId).knob().getExplicitFocusOrder());
    CHECK (body.labelledKnob (ids::releaseId).knob().getExplicitFocusOrder() < body.autoReleaseButton().getExplicitFocusOrder());
    CHECK (body.autoReleaseButton().getExplicitFocusOrder() < body.labelledKnob (ids::transientLinkId).knob().getExplicitFocusOrder());
    CHECK (body.ditherSelector().getExplicitFocusOrder() < body.dcFilterSelector().getExplicitFocusOrder());
}

TEST_CASE ("The » beside Ceiling and Inflate slide out eq1's panel beside each knob, the slab widening to hold it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.ceilingPanel().isVisible());
    CHECK_FALSE (body.inflatePanel().isVisible());
    CHECK (body.ceilingOpener().isShowing());
    CHECK (body.inflateOpener().isShowing());
    const int closedWidth = body.controlSlab().getWidth();
    const int inflateX = body.inflateControl().getX();

    body.showCeilingPanel (true, false);
    CHECK (body.isCeilingPanelOpen());
    CHECK (body.ceilingPanel().isShowing());
    CHECK (body.controlSlab().getWidth() == closedWidth + limiter1::Body::openPanelWidth());
    // Between Ceiling and Inflate, centred on Ceiling's knob, Inflate moved aside.
    CHECK (body.ceilingPanel().getX() >= body.ceilingControl().getRight());
    CHECK (body.ceilingPanel().getRight() <= body.inflateControl().getX());
    CHECK (body.inflateControl().getX() > inflateX);
    CHECK (body.ceilingPanel().getWidth() == staple::tokens::slideOut::width);
    // Its controls are the limiter's: Lookahead as the fader, Attack and Release as the knobs.
    CHECK (body.ceilingPanel().threshold().getName() == "Lookahead");
    host.set (ids::attackId, 4.0f);
    host.settleUntil ([&] { return std::abs (body.ceilingPanel().firstKnob().getValue() - 4.0) < 1.0e-3; });
    CHECK_THAT (body.ceilingPanel().firstKnob().getValue(), WithinAbs (4.0, 1.0e-3));

    body.showInflatePanel (true, false);
    CHECK (body.inflatePanel().isShowing());
    CHECK (body.inflatePanel().getX() >= body.inflateControl().getRight());
    CHECK (body.controlSlab().getWidth() == closedWidth + 2 * limiter1::Body::openPanelWidth());
    CHECK (body.inflatePanel().threshold().getName() == "Clip");
    CHECK (body.inflatePanel().threshold().getTextFromValue (0.0) == "Off");

    body.showCeilingPanel (false, false);
    body.showInflatePanel (false, false);
    CHECK_FALSE (body.ceilingPanel().isVisible());
    CHECK (body.controlSlab().getWidth() == closedWidth);
}

TEST_CASE ("Snapshots: up front, with the advanced row open, and in Delta, limiting a beat")
{
    Editor host;
    // Just after a kick, so the shot has the Gain Reduction it takes.
    host.set (ids::gainId, 9.0f);
    playBeat (host, 5.54);
    writeShot (host, "limiter1");
    CHECK (bodyOf (host).display().stateText() != "Clear");
    bodyOf (host).showCeilingPanel (true, false);
    bodyOf (host).showInflatePanel (true, false);
    playBeat (host, 1.04);
    writeShot (host, "limiter1-panels");
    bodyOf (host).showCeilingPanel (false, false);
    bodyOf (host).showInflatePanel (false, false);
    openAdvanced (host);
    host.settleAnimations();
    playBeat (host, 1.04);
    writeShot (host, "limiter1-advanced");
    click (footerOf (host).advancedToggle());
    click (bodyOf (host).display().deltaButton());
    host.settleAnimations();
    playBeat (host, 2.04);
    writeShot (host, "limiter1-delta");
    CHECK (host.processor.deltaOn());
}
