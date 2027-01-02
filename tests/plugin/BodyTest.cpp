// The shared Gain strip, Clip satellite, footer Style, graph and Ceiling,
// level and loudness meters, controls, keyboard navigation and editor captures.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"

#include "plugkit/ui/staple/Help.h"

#include "plugkit/ui/ViewSwitch.h"
#include "plugkit/ui/LoudnessTargetText.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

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

void toggleUnity (Editor& host)
{
    auto& out = footerOf (host).outputReadout();
    auto& unity = bodyOf (host).display().unityButton();
    out.onClick();
    host.settleAnimations();
    REQUIRE (unity.isShowing());
    REQUIRE (unity.getButtonText() == "=");
    click (unity);
    out.onClick();
    host.settleAnimations();
    CHECK_FALSE (unity.isShowing());
    CHECK (out.monitorActive() == host.processor.unityOn());
}

void showLoudness (Editor& host)
{
    auto& body = bodyOf (host);
    if (body.display().views().chosen() != 2)
        click (body.display().views().segment (2));
    host.settle();
    REQUIRE (body.loudnessMeter().isShowing());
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

TEST_CASE ("Loudness keeps DRIVE, GR and OUT visible around the display")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.loudnessMeter().isShowing());
    showLoudness (host);
    auto& gr = body.gainReductionMeter();
    auto& in = body.inputMeter();
    auto& out = body.outputMeter();
    auto& loudness = body.loudnessMeter();
    for (juce::Component* c : { static_cast<juce::Component*> (&gr), static_cast<juce::Component*> (&in),
                                static_cast<juce::Component*> (&out), static_cast<juce::Component*> (&loudness) })
        CHECK (c->isShowing());
    // Drive before the graph, reduction and output after it.
    CHECK (in.getTitle() == "Drive");
    CHECK (staple::helpAt (&in).title == "Drive");
    CHECK (staple::helpTextOf (in).contains ("Peak after Gain, before limiting"));
    CHECK (body.display().getRight() < gr.getX());
    CHECK (in.getRight() < body.display().getX());
    CHECK (gr.getRight() <= out.getX());
    CHECK (out.getRight() <= body.getWidth());
    CHECK (body.display().getBounds().contains (body.getLocalArea (&loudness, loudness.getLocalBounds())));
    CHECK (loudness.getWidth() > body.display().getWidth() / 2);
    CHECK (loudness.barsArea().getWidth() > loudness.barsArea().getHeight());
    CHECK (gr.config().kind == plugkit::ui::PeakMeter::Kind::reduction);
    CHECK (in.bars() == 2);
    CHECK (out.bars() == 2);
    CHECK (gr.config().showsNumber);
    CHECK (out.config().showsNumber);
    CHECK (in.config().showsNumber);
    CHECK (in.config().highDb == 12.0);
    const auto* drive = harness::findChild<plugkit::ui::MeterLabel> (body, [] (auto& c) { return c.getName() == "DRIVE"; });
    REQUIRE (drive != nullptr);
    CHECK (drive->getY() == in.getBottom());
    CHECK (gr.getWidth() == 56);
    CHECK (gr.config().lowDb == -12.0);
    CHECK (gr.config().scaleStepDb == 3.0);
    CHECK (gr.unit() == "dB");
    CHECK (in.unit() == "dBFS");
    CHECK (out.unit() == "dBTP");
    body.display().setOutputScale (2);
    CHECK (out.config().lowDb == -16);
    CHECK (gr.config().lowDb == -12);
    body.display().setOutputScale (3);
    CHECK (out.config().labelOffsetDb == 14);
    body.display().setOutputScale (0);
    CHECK (out.config().lowDb == -48);

    // The output's held peak reads green while it stays under the Ceiling, else not.
    REQUIRE (out.config().numberColour != nullptr);
    CHECK (out.config().numberColour (-1.5) == staple::tokens::colour::meter1);
    CHECK (out.config().numberColour (-0.5) != staple::tokens::colour::meter1);
    host.set (ids::gainId, 12.0f);
    playBeat (host, 1.5);
    REQUIRE (host.settleUntil ([&] { return in.heldDb() > -12.0 && out.heldDb() > -12.0 && gr.heldDb() > 0.5; }));
    CHECK (out.heldDb() <= host.processor.heldSettings().ceilingDb + 0.05);
    CHECK (out.config().numberColour (out.heldDb()) == staple::tokens::colour::meter1);
    CHECK (gr.heldDb() > 0.5);
    // Compare the same passage. DRIVE and OUT bars decay independently after the last beat.
    CHECK (in.heldDb() > out.heldDb());
}

TEST_CASE ("Loudness target edits change only the reference and undo in one step")
{
    Editor host;
    auto& body = bodyOf (host);
    showLoudness (host);
    auto& chip = body.targetChip();
    REQUIRE (chip.isShowing());
    CHECK (chip.getInlineLabel() == "Target");
    CHECK (chip.getWidth() >= chip.widestIdealWidth());
    CHECK (chip.getButtonText().contains ("Streaming"));
    CHECK (chip.getButtonText().contains ("LUFS"));
    const auto gain = host.value (ids::gainId);
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    chip.pick (static_cast<int> (limiter1::Target::broadcast));
    REQUIRE (host.settleUntil ([&] { return body.loudnessMeter().target() == -23.0; }));
    CHECK (history.undoSteps() == steps + 1);
    CHECK (host.value (ids::gainId) == gain);
    history.undo();
    REQUIRE (host.settleUntil ([&] { return body.loudnessMeter().target() == -14.0; }));
    chip.pick (static_cast<int> (limiter1::Target::off));
    REQUIRE (host.settleUntil ([&] { return ! std::isfinite (body.loudnessMeter().target()); }));
    CHECK_FALSE (body.loudnessMeter().differenceText().contains (" LU"));
}

TEST_CASE ("The Loudness Panel's pause holds the readings and its restart clears them")
{
    Editor host;
    showLoudness (host);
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

TEST_CASE ("Level, VU and Loudness share a fixed display, meter positions and editable Ceiling")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& display = body.display();
    auto& views = display.views();
    const auto& window = limiter1::PluginProcessor::window;
    const int layout = GENERATE (0, 1, 2);
    if (layout == 2)
    {
        host.processor.session().setView (plugkit::ui::Session::View::compact);
        REQUIRE (host.settleUntil ([&] { return body.isCompact(); }));
    }
    const auto size = layout == 2 ? limiter1::PluginProcessor::compactWindow.defaultSize : layout == 1 ? window.minimum : window.defaultSize;
    editorOf (host).setSize (size.x, size.y);
    host.settle();
    REQUIRE (views.chosen() == 0);
    const auto positions = [&] {
        return std::vector { display.getBounds(), body.inputMeter().getBounds(), body.gainReductionMeter().getBounds(),
                             body.outputMeter().getBounds(), body.fullStrip().getBounds(), body.fullStrip().gain().getBounds() };
    };
    const auto original = positions();
    const int steps = host.processor.session().editHistory().undoSteps();
    for (int choice : { 2, 1, 2, 0 })
    {
        CAPTURE (size.x, choice);
        auto& button = views.segment (choice);
        REQUIRE (button.isShowing());
        REQUIRE (display.getComponentAt (display.getLocalPoint (&button, button.getLocalBounds().getCentre())) == &button);
        click (button);
        host.settle();
        CHECK (views.chosen() == choice);
        CHECK (display.graph().isShowing() == (choice == 0));
        CHECK (display.displayButton().isShowing());
        CHECK (display.vuMeter().isShowing() == (choice == 1));
        CHECK (body.loudnessMeter().isShowing() == (choice == 2));
        CHECK (host.processor.meterView() == choice);
        CHECK (host.processor.loudnessShown() == (choice == 2));
        CHECK (positions() == original);
        auto& ceiling = display.ceilingLine();
        for (auto point : { ceiling.pillBounds().getCentre(), ceiling.meterHandleCentre() })
            CHECK (body.getComponentAt (body.getLocalPoint (&ceiling, point.roundToInt())) == &ceiling);
        const auto label = body.getLocalPoint (&ceiling, ceiling.pillBounds().getCentre().roundToInt());
        CHECK (label.y > body.outputMeter().getBottom());
        CHECK (label.x > display.getRight());
        auto& out = body.outputMeter();
        CHECK (body.getComponentAt (body.getLocalPoint (&out, out.numberArea().getCentre().roundToInt())) == &out);
        if (choice != 2) continue;

        auto& panel = body.loudnessMeter();
        std::vector<juce::Component*> controls { &panel.pauseButton(),
                                                 &panel.restartButton(), &body.targetChip() };
        std::vector<juce::Rectangle<int>> taken;
        for (auto* control : controls)
        {
            CAPTURE (control->getName());
            REQUIRE (control->isShowing());
            const auto area = display.getLocalArea (control, control->getLocalBounds());
            REQUIRE_FALSE (area.isEmpty());
            CHECK (display.getLocalBounds().contains (area));
            CHECK_FALSE (area.intersects (views.getBounds()));
            if (control == &body.targetChip())
                CHECK (area.getX() >= views.getRight());
            for (auto previous : taken) CHECK_FALSE (previous.intersects (area));
            taken.push_back (area);
        }
    }
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("Loudness survives reopening and Compact, while restoring a Level session returns to Level")
{
    Editor host;
    host.settle();
    const auto level = savedSession (host.processor);
    showLoudness (host);
    REQUIRE (host.processor.loudnessShown());
    reopen (host);
    auto& body = bodyOf (host);
    CHECK (body.loudnessMeter().isShowing());
    CHECK (body.display().views().chosen() == 2);
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return body.isCompact(); });
    CHECK (body.loudnessMeter().isShowing());
    host.processor.session().setView (plugkit::ui::Session::View::full);
    REQUIRE (host.settleUntil ([&] { return ! body.isCompact(); }));
    CHECK (body.loudnessMeter().isShowing());
    CHECK (body.display().views().chosen() == 2);
    host.processor.setStateInformation (level.getData(), static_cast<int> (level.getSize()));
    host.settleUntil ([&] { return body.display().graph().isShowing(); });
    CHECK_FALSE (body.loudnessMeter().isShowing());
    CHECK (body.display().views().chosen() == 0);
}

TEST_CASE ("VU selection and calibration follow the session through editor reopen and live restore")
{
    Editor host;
    host.settle();
    const auto level = savedSession (host.processor);
    const auto steps = host.processor.session().editHistory().undoSteps();
    click (bodyOf (host).display().views().segment (1));
    bodyOf (host).display().vuMeter().calibration().chip().pick (1);
    REQUIRE (host.processor.meterView() == 1);
    REQUIRE (host.processor.vuReference() == 1);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    const auto savedVu = savedSession (host.processor);

    reopen (host);
    auto& display = bodyOf (host).display();
    auto& vu = display.vuMeter();
    REQUIRE (vu.isShowing());
    CHECK (display.views().chosen() == 1);
    CHECK_THAT (vu.referenceDb(), WithinAbs (-18.0, 1.0e-3));

    host.processor.setStateInformation (level.getData(), static_cast<int> (level.getSize()));
    REQUIRE (host.settleUntil ([&] { return display.graph().isShowing(); }));
    CHECK (vu.referenceIndexValue() == 2);
    showLoudness (host);
    host.processor.setStateInformation (savedVu.getData(), static_cast<int> (savedVu.getSize()));
    REQUIRE (host.settleUntil ([&] { return vu.isShowing(); }));
    CHECK (display.views().chosen() == 1);
    CHECK_THAT (vu.referenceDb(), WithinAbs (-18.0, 1.0e-3));
    CHECK (vu.calibration().chip().getInlineLabel() == "0 VU");
    CHECK (vu.calibration().chip().getButtonText().contains ("18"));
}

TEST_CASE ("The bottom bar, left to right: Input, Delta, Display, Quality, Style, Output, the view icon and UI Scale, in both views, none overlapping or clipped at the narrowest")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& display = bodyOf (host).display();
    CHECK (display.unityButton().getParentComponent() == &footer.outputPopover());
    CHECK (display.deltaButton().getIcon() == staple::Icon::delta);
    CHECK (display.deltaButton().getTitle() == "Delta");
    CHECK (display.deltaButton().getParentComponent() == &footer);
    CHECK (display.displayButton().getParentComponent() == &footer);
    const auto compact = GENERATE (false, true);
    CAPTURE (compact);
    host.processor.session().setView (compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full);
    host.settleUntil ([&] { return bodyOf (host).isCompact() == compact; });
    // At its narrowest, the Compact view's 960 px or the Full view's minimum, at the Quality readout's longest text and
    // with Global Bypass on.
    const auto& window = compact ? limiter1::PluginProcessor::compactWindow : limiter1::PluginProcessor::window;
    editorOf (host).setSize (window.minimum.x, window.minimum.y);
    host.set (ids::truePeakId, 0);
    host.set (ids::oversamplingId, 0);
    host.set (ids::ditherId, static_cast<float> (limiter1::DitherDepth::bits24));
    host.set (ids::globalBypassId, 1.0f);
    host.settleUntil ([&] { return editorOf (host).header().globalBypass().isBypassed() && footer.qualityReadout().getButtonText().contains ("24 bit"); });
    host.settle();
    const std::vector<juce::Component*> order { &footer.inputReadout(),
                                               &display.deltaButton(), &display.displayButton(),
                                               &footer.styleSelector(), &footer.qualityReadout(),
                                               &footer.outputReadout(), &footer.viewSwitch(), &footer.uiScaleMenu() };
    // Check for stray controls as well as the order and positions below.
    const auto& children = footer.getChildren();
    CHECK (std::count_if (children.begin(), children.end(), [] (auto* item) {
        return item->isVisible() && item->getExplicitFocusOrder() > 0;
    }) == static_cast<int> (order.size()));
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
    CHECK (display.displayButton().getWidth() >= display.displayButton().getIdealWidth());
    CHECK (footer.qualityReadout().getWidth() >= footer.qualityReadout().getIdealWidth());
    CHECK (footer.outputReadout().getWidth() >= footer.outputReadout().getIdealWidth());
    CHECK (footer.viewSwitch().getWidth() == footer.viewSwitch().idealWidth());

    CHECK (footer.qualityReadout().getTitle() == "Quality");
}

TEST_CASE ("The Quality readout reads True Peak, Oversampling and Dither without a DC badge")
{
    Editor host;
    auto& readout = footerOf (host).qualityReadout();
    CHECK (&readout == &footerOf (host).qualityPopover().readout());
    CHECK (readout.getInlineLabel() == "Quality");
    const auto before = readout.getBounds();
    CHECK (readout.getButtonText() == juce::String::fromUTF8 ("TP · 4×"));
    host.set (ids::truePeakId, 0);
    host.set (ids::oversamplingId, 0);
    host.set (ids::ditherId, 1);
    host.set (ids::dcFilterId, 0);
    host.settleUntil ([&] { return readout.getButtonText().contains ("No OS"); });
    CHECK (readout.getButtonText() == juce::String::fromUTF8 ("Sample Peak · No OS · 16 bit"));
    CHECK (readout.getDescription() == "True Peak off, oversampling off, dither 16 bit");
    CHECK (readout.getBounds() == before);
    CHECK_FALSE (readout.isShrunk());
    host.set (ids::truePeakId, 1);
    host.set (ids::ditherId, 0);
    host.set (ids::dcFilterId, 1);
    host.set (ids::oversamplingId, static_cast<float> (limiter1::Oversampling::x8));
    host.settleUntil ([&] { return readout.getButtonText().contains (juce::String::fromUTF8 ("8×")); });
    CHECK (readout.getButtonText() == juce::String::fromUTF8 ("TP · 8×"));
    CHECK (readout.getDescription() == "True Peak on, oversampling 8 times, dither off");
}

TEST_CASE ("The Quality readout opens the Quality popover: True Peak, DC Filter, Oversampling, Dither and Lookahead in Tab order, each writing its host parameter as one undo step")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& popover = footer.qualityPopover();
    CHECK_FALSE (popover.isOpen());
    click (footer.qualityReadout());
    host.settleAnimations();
    REQUIRE (popover.isOpen());
    CHECK (footer.qualityReadout().isOpen());
    writeShot (host, "quality");
    const std::vector<juce::Component*> rows { &popover.truePeakButton(), &popover.dcFilterButton(),
                                               &popover.oversamplingSelector(), &popover.ditherSelector(), &popover.lookaheadSlider() };
    for (size_t i = 0; i < rows.size(); ++i)
    {
        CAPTURE (i);
        CHECK (rows[i]->isShowing());
        CHECK (popover.getCardBounds().contains (rows[i]->getBounds()));
        if (i + 1 < rows.size())
        {
            if (i == 0)
                CHECK (rows[i]->getRight() < rows[i + 1]->getX());
            else
                CHECK (rows[i]->getBottom() <= rows[i + 1]->getY());
            CHECK (rows[i]->getExplicitFocusOrder() < rows[i + 1]->getExplicitFocusOrder());
        }
    }
    CHECK (popover.truePeakButton().getTitle() == "True Peak");
    CHECK (popover.truePeakButton().getToggleState());
    CHECK (popover.oversamplingSelector().getLabel() == "Oversampling");
    CHECK (popover.oversamplingSelector().chip().getButtonText() == "4x");
    CHECK (popover.ditherSelector().getLabel() == "Dither");
    CHECK (popover.ditherSelector().chip().getX() == popover.oversamplingSelector().chip().getX());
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
    auto& ahead = popover.lookaheadSlider();
    const auto initial = host.value (ids::lookaheadId);
    ahead.grabKeyboardFocus();
    REQUIRE (ahead.hasKeyboardFocus (false));
    host.press (juce::KeyPress (juce::KeyPress::upKey));
    CHECK (host.value (ids::lookaheadId) > initial);
    CHECK (history.undoSteps() == steps + 4);
    history.undo();
    host.settle();
    CHECK_THAT (ahead.getValue(), WithinAbs (initial, 0.001));
    host.set (ids::truePeakId, 1.0f);
    host.settleUntil ([&] { return popover.truePeakButton().getToggleState(); });
    CHECK (popover.truePeakButton().getToggleState());
}

TEST_CASE ("Quality shows the selected limiter latency and updates through zero latency")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& card = footer.qualityPopover();
    const double rate = GENERATE (44100.0, 48000.0, 192000.0);
    host.processor.setRateAndBufferSizeDetails (rate, 512);
    host.processor.prepareToPlay (rate, 512);
    click (footer.qualityReadout());
    host.settleAnimations();
    REQUIRE (card.isOpen());
    const auto samples = limiter1::Engine::latencySamplesFor (host.processor.heldSettings(), host.processor.getSampleRate());
    CHECK (card.latencyText().contains (juce::String (samples) + " samples"));
    host.set (ids::truePeakId, 0);
    host.set (ids::oversamplingId, 0);
    host.set (ids::lookaheadId, 0);
    CHECK (host.settleUntil ([&] { return card.latencyText() == "0 ms  (0 samples)"; }));
    host.set (ids::lookaheadId, 5);
    const int ahead = limiter1::Engine::latencySamplesFor (host.processor.heldSettings(), rate);
    CHECK (host.settleUntil ([&] { return card.latencyText().contains (juce::String (ahead) + " samples"); }));
}

TEST_CASE ("Quality survives session restore and editor teardown with the popover open")
{
    Editor host;
    host.set (ids::truePeakId, 0.0f);
    host.set (ids::oversamplingId, static_cast<float> (limiter1::Oversampling::x1));
    host.set (ids::ditherId, static_cast<float> (limiter1::DitherDepth::bits24));
    host.set (ids::noiseShapingId, static_cast<float> (limiter1::NoiseShaping::strong));
    host.set (ids::dcFilterId, 0.0f);
    const auto session = savedSession (host.processor);
    auto& footer = footerOf (host);
    click (footer.qualityReadout());
    host.settle();
    auto& card = footer.qualityPopover();
    REQUIRE (card.isOpen());
    click (card.truePeakButton());
    click (card.dcFilterButton());
    card.oversamplingSelector().chip().pick (static_cast<int> (limiter1::Oversampling::x8));
    card.ditherSelector().chip().pick (0);
    host.set (ids::noiseShapingId, static_cast<float> (limiter1::NoiseShaping::flat));
    host.processor.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    host.settle();
    CHECK_FALSE (card.truePeakButton().getToggleState());
    CHECK_FALSE (card.dcFilterButton().getToggleState());
    CHECK (card.oversamplingSelector().chip().getButtonText() == "Off");
    CHECK (card.ditherSelector().chip().getButtonText() == "24 bit (Strong)");
    CHECK (footer.qualityReadout().getButtonText() == juce::String::fromUTF8 ("Sample Peak · No OS · 24 bit"));
    REQUIRE (card.isOpen());
    reopen (host);
    auto& next = footerOf (host);
    CHECK_FALSE (next.qualityPopover().isOpen());
    click (next.qualityReadout());
    host.settle();
    auto& reopened = next.qualityPopover();
    REQUIRE (reopened.isOpen());
    CHECK (reopened.ditherSelector().chip().getButtonText() == "24 bit (Strong)");
    CHECK_FALSE (staple::helpAt (&reopened.truePeakButton()).isEmpty());
    reopened.truePeakButton().grabKeyboardFocus();
    CHECK (reopened.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (reopened.isOpen());
    CHECK (next.qualityReadout().hasKeyboardFocus (true));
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
    chip.pick (plugkit::ui::QualityPopover::ditherCode (static_cast<int> (limiter1::DitherDepth::bits16), static_cast<int> (limiter1::NoiseShaping::strong)));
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

TEST_CASE ("Dither Off survives recall")
{
    Editor host;
    auto& chip = footerOf (host).qualityPopover().ditherSelector().chip();
    chip.pick (plugkit::ui::QualityPopover::ditherCode (static_cast<int> (limiter1::DitherDepth::bits16), static_cast<int> (limiter1::NoiseShaping::strong)));
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::bits16));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "16 bit (Strong)"; }));
    // Off keeps the Noise Shaping for next time.
    chip.pick (0);
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    const auto session = savedSession (host.processor);

    Editor restored;
    restored.set (ids::ditherId, static_cast<float> (limiter1::DitherDepth::bits24));
    restored.set (ids::noiseShapingId, static_cast<float> (limiter1::NoiseShaping::flat));
    CHECK (restored.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::bits24));
    CHECK (restored.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::flat));
    restored.processor.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    restored.settle();
    CHECK (restored.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (restored.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    auto& footer = footerOf (restored);
    click (footer.qualityReadout());
    restored.settle();
    auto& card = footer.qualityPopover();
    REQUIRE (card.isOpen());
    auto& restoredChip = card.ditherSelector().chip();
    CHECK (restoredChip.getButtonText() == "Off");

    // The host can turn Dither back on without writing Noise Shaping again.
    const auto depth = static_cast<int> (limiter1::DitherDepth::bits24);
    const auto shaping = static_cast<int> (limiter1::NoiseShaping::strong);
    const auto expectedCode = plugkit::ui::QualityPopover::ditherCode (depth, shaping);
    restored.set (ids::ditherId, static_cast<float> (depth));
    CHECK (restored.value (ids::ditherId) == static_cast<float> (depth));
    CHECK (restored.value (ids::noiseShapingId) == static_cast<float> (shaping));
    CHECK (restoredChip.choiceConfig().shown() == expectedCode);
    const auto expectedText = plugkit::ui::QualityPopover::ditherText (expectedCode);
    REQUIRE (restored.settleUntil ([&] { return restoredChip.getButtonText() == expectedText; }));
    CHECK (restored.value (ids::noiseShapingId) == static_cast<float> (shaping));
}

TEST_CASE ("Dither Off undo and redo")
{
    Editor host;
    auto& chip = footerOf (host).qualityPopover().ditherSelector().chip();
    auto& history = host.processor.session().editHistory();
    chip.pick (plugkit::ui::QualityPopover::ditherCode (static_cast<int> (limiter1::DitherDepth::bits16), static_cast<int> (limiter1::NoiseShaping::strong)));
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::bits16));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "16 bit (Strong)"; }));
    CHECK (chip.getButtonText() == "16 bit (Strong)");
    const auto strongSteps = history.undoSteps();

    chip.pick (0);
    CHECK (history.undoSteps() == strongSteps + 1);
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "Off"; }));
    CHECK (chip.getButtonText() == "Off");

    REQUIRE (history.canUndo());
    history.undo();
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::bits16));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    CHECK (history.undoSteps() == strongSteps);
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "16 bit (Strong)"; }));
    CHECK (chip.getButtonText() == "16 bit (Strong)");

    REQUIRE (history.canRedo());
    history.redo();
    CHECK (host.value (ids::ditherId) == static_cast<float> (limiter1::DitherDepth::off));
    CHECK (host.value (ids::noiseShapingId) == static_cast<float> (limiter1::NoiseShaping::strong));
    CHECK (history.undoSteps() == strongSteps + 1);
    REQUIRE (host.settleUntil ([&] { return chip.getButtonText() == "Off"; }));
    CHECK (chip.getButtonText() == "Off");
}

TEST_CASE ("The bar's view icon and the UI Scale menu's View section switch the view, and each follows the other")
{
    Editor host;
    auto& footer = footerOf (host);
    auto& session = host.processor.session();
    click (footer.viewSwitch());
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

TEST_CASE ("The display's Gain Reduction and Unity in Out and Delta in the footer")
{
    Editor host;
    auto& display = bodyOf (host).display();
    host.settle();
    CHECK (display.stateText() == "Clear");
    CHECK (limiter1::Display::stateTextFor (2.44) == "2.4 dB");
    CHECK (limiter1::Display::stateTextFor (0.0) == "Clear");

    CHECK (staple::helpTextOf (display.unityButton()).contains ("louder"));
    CHECK (staple::helpTextOf (display.deltaButton()).contains ("Inflate"));
    // Unity and Delta are the processor's, in no undo step; Delta shows only what the limiter takes away.
    const int steps = host.processor.session().editHistory().undoSteps();
    toggleUnity (host);
    click (display.deltaButton());
    host.settle();
    CHECK (staple::helpTextOf (display.unityButton()).contains ("again"));
    CHECK (staple::helpTextOf (display.deltaButton()).contains ("again"));
    CHECK (host.processor.unityOn());
    CHECK (host.processor.deltaOn());
    CHECK (display.graph().delta());
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    toggleUnity (host);
    click (display.deltaButton());
    CHECK_FALSE (host.processor.unityOn());
    CHECK_FALSE (display.graph().delta());

    host.set (ids::gainId, 12.0f);
    playBeat (host, 1.5);
    host.settleUntil ([&] { return display.stateText() != "Clear"; });
    CHECK (display.stateText().endsWith (" dB"));
}

TEST_CASE ("Delta and Unity help follows the active switch without leaving the control")
{
    Editor host;
    auto& display = bodyOf (host).display();
    auto& strip = editorOf (host).helpStrip();
    const bool unity = GENERATE (true, false);
    if (unity)
        footerOf (host).outputReadout().onClick();
    host.prepareStationaryHover();
    juce::Component& button = unity ? static_cast<juce::Component&> (display.unityButton()) : display.deltaButton();
    REQUIRE (button.isShowing());
    strip.showHelpOf (&button);
    const auto idle = strip.shown();
    CAPTURE (unity);
    REQUIRE (idle.text.isNotEmpty());
    REQUIRE (idle.text == button.getDescription());
    click (button);
    REQUIRE (host.settleUntil ([&] { return strip.shown().text.contains ("Return"); }));
    CHECK (button.getDescription() == strip.shown().text);
    click (button);
    CHECK (host.settleUntil ([&] { return strip.shown() == idle; }));
}

TEST_CASE ("Monitoring names the audible mode on every tab in Full and Compact")
{
    Editor host;
    const auto compact = GENERATE (false, true);
    host.processor.session().setView (compact ? plugkit::ui::Session::View::compact : plugkit::ui::Session::View::full);
    REQUIRE (host.settleUntil ([&] { return bodyOf (host).isCompact() == compact; }));
    auto& display = bodyOf (host).display();
    const auto status = [&] { return display.views().getDescription(); };
    const auto held = juce::String::fromUTF8 (" · LUFS held");
    click (display.deltaButton());
    REQUIRE (host.settleUntil ([&] { return status() == "Delta" + held; }));
    for (int view : { 1, 2, 0 })
    {
        click (display.views().segment (view));
        host.settle();
        CHECK (display.views().chosen() == view);
        CHECK (status() == "Delta" + held);
    }
    toggleUnity (host);
    CHECK (host.settleUntil ([&] { return status() == "Unity + Delta" + held; }));
    click (display.deltaButton());
    CHECK (host.settleUntil ([&] { return status() == "Unity" + held; }));
    toggleUnity (host);
    CHECK (host.settleUntil ([&] { return ! status().contains ("Unity") && ! status().contains ("Delta"); }));
}

TEST_CASE ("Unity and Delta stay visible across bypass and editor reopening")
{
    Editor host;
    auto& display = bodyOf (host).display();
    const auto position = display.deltaButton().getBounds();
    toggleUnity (host);
    click (display.deltaButton());
    host.set (ids::globalBypassId, 1.0f);
    host.settle();
    CHECK (host.processor.unityOn());
    CHECK (host.processor.deltaOn());
    host.set (ids::globalBypassId, 0.0f);
    host.editor.reset();
    reopen (host);
    auto& next = bodyOf (host).display();
    CHECK (next.deltaButton().getBounds() == position);
    CHECK (next.unityButton().getToggleState());
    CHECK (footerOf (host).outputReadout().monitorActive());
    CHECK (next.deltaButton().isLit());
    CHECK (next.graph().delta());
    host.processor.setUnity (false);
    host.processor.setDelta (false);
    // The display follows the processor, then the footer reads the updated toggle.
    REQUIRE (host.settleUntil ([&] {
        return ! next.deltaButton().getToggleState() && ! footerOf (host).outputReadout().monitorActive();
    }));
    CHECK_FALSE (next.unityButton().getToggleState());
    CHECK_FALSE (footerOf (host).outputReadout().monitorActive());
    CHECK_FALSE (next.deltaButton().isLit());
}

TEST_CASE ("The display is one combined waveform: the louder channel, the Gain Reduction hanging from the top with a tag at most every half second, one Ceiling Line and no LUFS on the dB scale")
{
    Editor host;
    auto& display = bodyOf (host).display();
    auto& graph = display.graph();
    CHECK (graph.layout() == plugkit::ui::PeakHistoryGraph::Layout::combined);
    CHECK_FALSE (graph.hasLoudnessLine());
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
    CHECK_FALSE (std::isfinite (graph.loudnessAgo (0)));
    const auto peak = std::max_element (tags.begin(), tags.end(), [] (auto a, auto b) { return a.db < b.db; });
    REQUIRE (peak != tags.end());
    CHECK_THAT (peak->db, WithinAbs (bodyOf (host).gainReductionMeter().heldDb(), 0.01));
}

TEST_CASE ("Level and OUT handles edit one Ceiling across scales and views with undo and reset")
{
    Editor host;
    if (GENERATE (false, true))
    {
        host.processor.session().setView (plugkit::ui::Session::View::compact);
        REQUIRE (host.settleUntil ([&] { return bodyOf (host).isCompact(); }));
    }
    auto& screen = bodyOf (host).display();
    const int scale = GENERATE (-1, 0, 2, 3);
    if (scale >= 0)
    {
        screen.setView (scale == 2 ? 1 : 2);
        screen.setOutputScale (scale);
        host.settle();
    }
    auto& line = screen.ceilingLine();
    auto handlePoint = [&] { return scale < 0 ? line.handleCentre() : line.meterHandleCentre(); };
    auto& history = host.processor.session().editHistory();
    const float before = host.value (ids::ceilingId);
    const int steps = history.undoSteps();
    const auto from = handlePoint();
    REQUIRE (line.isShowing());
    REQUIRE (bodyOf (host).getComponentAt (bodyOf (host).getLocalPoint (&line, from.roundToInt())) == &line);
    const auto to = from.translated (0.0f, 40.0f);
    line.mouseDown (harness::mouseEvent (line, from, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseDrag (harness::mouseEvent (line, to, juce::ModifierKeys::leftButtonModifier, from));
    line.mouseUp (harness::mouseEvent (line, to, {}, from));
    // Down is quieter.
    CHECK (host.value (ids::ceilingId) < before);
    if (scale >= 0)
    {
        auto& out = bodyOf (host).outputMeter();
        const auto range = out.config().highDb - out.config().lowDb;
        const auto expected = std::max (line.getMinimum(), before - range * (to.y - from.y) / out.barsArea().getHeight());
        CHECK_THAT (host.value (ids::ceilingId), WithinAbs (expected, 0.05));
    }
    CHECK (history.undoSteps() == steps + 1);
    REQUIRE (history.canUndo());
    history.undo();
    CHECK (host.value (ids::ceilingId) == before);

    host.set (ids::ceilingId, -6.0f);
    REQUIRE (host.value (ids::ceilingId) != before);
    // The second press of a double-click.
    const auto handle = handlePoint();
    line.mouseDown (harness::mouseEvent (line, handle, juce::ModifierKeys::leftButtonModifier, handle, 2));
    line.mouseUp (harness::mouseEvent (line, handle, {}, handle, 2));
    CHECK_THAT (host.value (ids::ceilingId), WithinAbs (before, 1.0e-4));
}

namespace
{
// Full shows Gain and its four flanking controls.
void checkStrip (limiter1::Strip& strip)
{
    auto& gain = strip.gain();
    const int nameTop = gain.getY() + gain.labelTop();
    const std::vector<juce::Component*> row { strip.knob (ids::transientLinkId), strip.knob (ids::attackId), &gain,
                                              strip.knob (ids::releaseId), strip.knob (ids::inflateEffectId) };
    std::vector<juce::Rectangle<int>> dials;
    for (auto* c : row)
    {
        REQUIRE (c != nullptr);
        CHECK (c->isShowing());
        CHECK (strip.getLocalBounds().contains (c->getBounds()));
        auto* labelled = dynamic_cast<staple::LabelledKnob*> (c);
        if (labelled != nullptr)
            CHECK (labelled->getY() + labelled->labelTop() == nameTop);
        auto& knob = labelled != nullptr ? labelled->knob() : gain.knob();
        const auto centre = strip.getLocalPoint (&knob, knob.getFaceCentre());
        const float radius = knob.getFaceRadius();
        dials.push_back (juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre).getSmallestIntegerContainer());
    }
    for (size_t i = 0; i + 1 < dials.size(); ++i)
        CHECK (dials[i].getRight() < dials[i + 1].getX());
    CHECK (std::abs (dials[2].getCentreX() - strip.getWidth() / 2) <= 1);
    CHECK (dials[2].getWidth() > dials[1].getWidth());
    CHECK (dials[1].getWidth() > dials[0].getWidth());
    CHECK (dials[1].getWidth() == dials[3].getWidth());
    CHECK (dials[0].getWidth() == dials[4].getWidth());
    auto* clip = gain.satellite();
    REQUIRE (clip != nullptr);
    REQUIRE (clip->isShowing());
    const auto clipCentre = strip.getLocalPoint (clip, clip->getFaceCentre().roundToInt());
    CHECK (clipCentre.x > dials[2].getCentreX());
    CHECK (clipCentre.y < dials[2].getCentreY());
    CHECK (strip.getComponentAt (clipCentre) == clip);
    auto& automatic = strip.autoReleaseButton();
    REQUIRE (automatic.isShowing());
    const auto corner = strip.getLocalPoint (&automatic, automatic.getLocalBounds().getCentre());
    CHECK (corner.x > dials[3].getCentreX());
    CHECK (corner.y < dials[3].getCentreY());
    CHECK (strip.getComponentAt (corner) == &automatic);
}
} // namespace

TEST_CASE ("The Full view keeps Gain centred between Link, Attack, Release and Inflate with Clip on Gain")
{
    Editor host;
    auto& body = bodyOf (host);
    const auto& window = limiter1::PluginProcessor::window;
    const auto size = GENERATE_COPY (window.defaultSize, window.minimum, juce::Point<int> { 1200, 812 });
    CAPTURE (size.x, size.y);
    editorOf (host).setSize (size.x, size.y);
    host.settle();
    auto& strip = body.fullStrip();
    CHECK_FALSE (body.isCompact());
    CHECK (strip.isShowing());
    // Full width along the body's foot, the display and meters above it.
    CHECK (strip.getX() == 0);
    CHECK (strip.getWidth() == body.getWidth());
    CHECK (strip.getBottom() == body.getHeight());
    CHECK (body.display().getBottom() <= strip.getY() + staple::ControlStrip::bulgeHeightFor (staple::tokens::knob::refined::wheelCompact));
    CHECK (body.outputMeter().getBottom() < strip.getY());
    CHECK (body.display().getRight() < body.gainReductionMeter().getX());
    checkStrip (strip);

    CHECK (strip.gain().knob().getLook() == staple::Knob::Look::refined);
    CHECK (strip.gain().knob().getDiameter() == staple::tokens::knob::refined::wheelCompact);
    CHECK (body.display().ceilingLine().isShowing());
    CHECK (body.display().ceilingLine().displayedValue().endsWith ("dBTP"));
    CHECK (strip.releaseLinkRing().getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (strip.curveRing().getStyle() == staple::ParameterRing::Style::hairline);
}

TEST_CASE ("Mono shows one bar per meter and disables both Link edits until stereo returns")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& strip = body.strip();
    auto& link = *strip.knob (ids::transientLinkId);
    auto& ring = strip.releaseLinkRing();
    host.set (ids::transientLinkId, 43.0f);
    host.set (ids::releaseLinkId, 72.0f);
    host.settle();
    const auto gainBounds = strip.gain().getBounds();
    const auto linkBounds = link.getBounds();
    for (bool mono : { true, false })
    {
        CAPTURE (mono);
        auto layout = host.processor.getBusesLayout();
        const auto channels = mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        layout.inputBuses.set (0, channels);
        layout.outputBuses.set (0, channels);
        REQUIRE (host.processor.setBusesLayout (layout));
        REQUIRE (host.settleUntil ([&] { return link.knob().isEnabled() != mono && ring.isEnabled() != mono; }));
        CHECK (body.inputMeter().bars() == channels.size());
        CHECK (body.outputMeter().bars() == channels.size());
        CHECK (body.gainReductionMeter().bars() == 1);
        CHECK (link.isShowing());
        CHECK (link.getBounds() == linkBounds);
        CHECK (strip.gain().getBounds() == gainBounds);
        CHECK (strip.gain().knob().isEnabled());
        CHECK_THAT (link.knob().getValue(), WithinAbs (43.0, 0.001));
        CHECK_THAT (ring.getValue(), WithinAbs (72.0, 0.001));
        CHECK (staple::helpTextOf (ring).contains ("needs two channels") == mono);
    }
}

TEST_CASE ("Clip can be adjusted and undone independently of Gain in either view")
{
    Editor host;
    if (GENERATE (false, true))
    {
        host.processor.session().setView (plugkit::ui::Session::View::compact);
        REQUIRE (host.settleUntil ([&] { return bodyOf (host).isCompact(); }));
    }
    auto& strip = bodyOf (host).strip();
    auto* clip = strip.gain().satellite();
    REQUIRE (clip != nullptr);
    const auto centre = strip.getLocalPoint (clip, clip->getFaceCentre().roundToInt());
    REQUIRE (strip.getComponentAt (centre) == clip);
    const auto gain = host.value (ids::gainId);
    auto& history = host.processor.session().editHistory();
    const auto steps = history.undoSteps();
    strip.gain().knob().grabKeyboardFocus();
    host.press (juce::KeyPress (juce::KeyPress::tabKey));
    REQUIRE (clip->hasKeyboardFocus (false));
    host.press (juce::KeyPress (juce::KeyPress::upKey));
    CHECK (host.value (ids::clipId) > 0);
    CHECK (juce::approximatelyEqual (host.value (ids::gainId), gain));
    CHECK (history.undoSteps() == steps + 1);
    history.undo();
    host.settle();
    CHECK (strip.gain().satelliteValueText().isEmpty());
    CHECK (strip.gain().satellite()->spokenValue (0.0) == "Off");
}

TEST_CASE ("Compact places the shared Gain beside the display and preserves all three peak holds")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& strip = body.fullStrip();
    auto& display = body.display();
    auto& in = body.inputMeter();
    auto& gr = body.gainReductionMeter();
    auto& out = body.outputMeter();
    host.set (ids::gainId, 12.0f);
    host.set (ids::clipId, 0.5f);
    display.setOutputScale (2);
    playBeat (host, 0.6);
    REQUIRE (host.settleUntil ([&] { return gr.heldDb() > 0.5 && out.heldDb() > -12.0; }));
    const auto drive = in.heldDb(), reduction = gr.heldDb(), peak = out.heldDb();
    const auto steps = host.processor.session().editHistory().undoSteps();
    REQUIRE (strip.knob (ids::attackId)->isShowing());
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    REQUIRE (host.settleUntil ([&] { return body.isCompact(); }));
    host.settle();

    CHECK (editorOf (host).getWidth() == 960);
    CHECK (editorOf (host).getHeight() == 520);
    CHECK (&body.strip() == &strip);
    CHECK (host.findAll<limiter1::Strip>().size() == 1);
    CHECK (host.findAll<plugkit::ui::PeakMeter>().size() == 3);
    CHECK (host.findAll<plugkit::ui::LoudnessPanel>().size() == 1);
    CHECK (strip.gain().isShowing());
    CHECK (strip.getLocalBounds().contains (strip.gain().getBounds()));
    CHECK (strip.gain().satellite()->isShowing());
    CHECK_FALSE (strip.autoReleaseButton().isShowing());
    CHECK_FALSE (strip.releaseLinkRing().isShowing());
    CHECK_FALSE (strip.curveRing().isShowing());
    for (auto id : { ids::transientLinkId, ids::inflateEffectId, ids::attackId, ids::releaseId })
        CHECK_FALSE (strip.knob (id)->isShowing());

    int right = 0;
    for (auto* control : std::vector<juce::Component*> { &in, &strip, &display, &gr, &out })
    {
        CAPTURE (control->getName());
        CHECK (control->isShowing());
        CHECK_FALSE (control->getBounds().isEmpty());
        CHECK (body.getLocalBounds().contains (control->getBounds()));
        CHECK (control->getX() >= right);
        right = control->getRight();
    }
    for (auto* meter : { &in, &gr, &out })
        CHECK (meter->config().orientation == plugkit::ui::PeakMeter::Orientation::standing);
    CHECK (juce::exactlyEqual (in.heldDb(), drive));
    CHECK (juce::exactlyEqual (gr.heldDb(), reduction));
    CHECK (juce::exactlyEqual (out.heldDb(), peak));
    CHECK (out.config().lowDb == -16);
    CHECK_THAT (host.value (ids::clipId), WithinAbs (0.5, 1.0e-3));
    CHECK_THAT (strip.gain().knob().getValue(), WithinAbs (12.0, 1.0e-3));

    click (display.views().segment (1));
    display.vuMeter().calibration().chip().pick (1);
    click (out);
    host.processor.session().setView (plugkit::ui::Session::View::full);
    REQUIRE (host.settleUntil ([&] { return ! body.isCompact(); }));
    CHECK (display.vuMeter().isShowing());
    CHECK_THAT (display.vuMeter().referenceDb(), WithinAbs (-18.0, 1.0e-3));
    CHECK (out.heldDb() < peak);
    CHECK (juce::exactlyEqual (gr.heldDb(), reduction));
    CHECK (strip.gain().satellite()->isShowing());
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("The strip's knobs, rings, readings, ranges and defaults are the spec's")
{
    Editor host;
    auto& strip = bodyOf (host).fullStrip();
    struct Row
    {
        const char* id;
        const char* label;
        double low, high, byDefault;
    };
    for (const auto& row : { Row { ids::lookaheadId, "", 0.0, 5.0, 1.0 }, Row { ids::attackId, "Attack", 0.0, 10.0, 2.0 },
                             Row { ids::releaseId, "Release", 1.0, 1000.0, 200.0 }, Row { ids::transientLinkId, "Link", 0.0, 100.0, 100.0 },
                             Row { ids::releaseLinkId, "", 0.0, 100.0, 100.0 }, Row { ids::inflateEffectId, "Inflate", 0.0, 100.0, 0.0 },
                             Row { ids::inflateCurveId, "", -50.0, 50.0, 0.0 }, Row { ids::clipId, "", 0.0, 6.0, 0.0 } })
    {
        CAPTURE (row.id);
        auto& p = *host.processor.parameterState().getParameter (row.id);
        const auto range = p.getNormalisableRange();
        CHECK_THAT (range.start, WithinAbs (row.low, 1.0e-4));
        CHECK_THAT (range.end, WithinAbs (row.high, 1.0e-4));
        CHECK_THAT (range.convertFrom0to1 (p.getDefaultValue()), WithinAbs (row.byDefault, 1.0e-3));
        if (juce::String (row.label).isNotEmpty())
            CHECK (strip.knob (row.id)->labelText() == row.label);
    }
    CHECK (strip.gain().satelliteValueText().isEmpty());
    CHECK (strip.gain().satellite()->spokenValue (0.0) == "Off");
    CHECK_THAT (strip.releaseLinkRing().getValue(), WithinAbs (100.0, 1.0e-3));
    CHECK_THAT (strip.curveRing().getValue(), WithinAbs (0.0, 1.0e-3));
    CHECK (strip.autoReleaseButton().getToggleState());
    // Compact keeps the same Ceiling parameter and True Peak unit as the Full view.
    CHECK (strip.gain().valueText() == "0.0 dB");
    auto& body = bodyOf (host);
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return body.isCompact(); });
    auto& ceiling = body.display().ceilingLine();
    REQUIRE (ceiling.isShowing());
    CHECK (ceiling.displayedValue().endsWith ("dBTP"));
    host.set (ids::ceilingId, -3.0f);
    host.settle();
    CHECK_THAT (ceiling.getValue(), WithinAbs (-3.0, 1.0e-4));
    host.set (ids::truePeakId, 0.0f);
    host.settle();
    CHECK (ceiling.displayedValue().endsWith ("dBFS"));
    host.settleUntil ([&] { return body.outputMeter().unit() == "dBFS"; });
    CHECK (body.outputMeter().unit() == "dBFS");
    host.processor.session().setView (plugkit::ui::Session::View::full);
    host.settleUntil ([&] { return ! body.isCompact(); });
    CHECK (body.display().ceilingLine().displayedValue().endsWith ("dBFS"));
    CHECK_THAT (body.display().ceilingLine().getValue(), WithinAbs (-3.0, 1.0e-4));
    CHECK (staple::helpAt (&strip.gain().knob()).text.contains ("Alt/Option-drag"));
}

TEST_CASE ("The current Style and arrow keys preserve custom timing and redo in either view")
{
    Editor host;
    if (GENERATE (false, true))
    {
        host.processor.session().setView (plugkit::ui::Session::View::compact);
        REQUIRE (host.settleUntil ([&] { return bodyOf (host).isCompact(); }));
    }
    auto& chip = footerOf (host).styleSelector().chip();
    auto& history = host.processor.session().editHistory();
    CHECK (staple::helpTextOf (chip).contains ("Attack and Release"));
    host.set (ids::attackId, 8.0f);
    host.set (ids::releaseId, 700.0f);
    const auto before = history.undoSteps();
    chip.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    chip.keyStateChanged (false);
    chip.pick (static_cast<int> (limiter1::Style::transparent));
    host.processor.chooseStyle (limiter1::Style::transparent);
    CHECK (history.undoSteps() == before);
    CHECK_THAT (host.value (ids::attackId), WithinAbs (8.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (700.0, 1.0e-2));
    chip.pick (static_cast<int> (limiter1::Style::punchy));
    REQUIRE (history.undoSteps() == before + 1);
    history.undo();
    // The menu result can arrive before the next editor tick.
    chip.pick (static_cast<int> (limiter1::Style::transparent));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (700.0, 1.0e-2));
    REQUIRE (history.canRedo());
    history.redo();
    CHECK_THAT (host.value (ids::attackId), WithinAbs (5.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (120.0, 1.0e-2));
}

TEST_CASE ("Picking a Style in the footer sets its own Attack and Release with it, as one undo step; the host's Style moves neither, and the selector follows it")
{
    Editor host;
    auto& style = footerOf (host).styleSelector();
    auto& history = host.processor.session().editHistory();
    CHECK (style.getLabel() == "Style");
    CHECK (style.chip().getButtonText() == "Transparent");
    host.set (ids::attackId, 8.0f);
    host.set (ids::releaseId, 700.0f);
    const int steps = history.undoSteps();

    style.chip().pick (static_cast<int> (limiter1::Style::punchy));
    CHECK (host.value (ids::styleId) == static_cast<float> (limiter1::Style::punchy));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (5.0, 1.0e-3));
    CHECK_THAT (host.value (ids::releaseId), WithinAbs (120.0, 1.0e-2));
    CHECK (history.undoSteps() == steps + 1);

    REQUIRE (history.canUndo());
    history.undo();
    host.settle();
    CHECK (host.value (ids::styleId) == static_cast<float> (limiter1::Style::transparent));
    CHECK_THAT (host.value (ids::attackId), WithinAbs (8.0, 1.0e-3));
    CHECK (style.chip().getButtonText() == "Transparent");

    host.set (ids::styleId, static_cast<float> (limiter1::Style::loud));
    host.settle();
    CHECK_THAT (host.value (ids::attackId), WithinAbs (8.0, 1.0e-3));
    CHECK (style.chip().getButtonText() == "Loud");
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return bodyOf (host).isCompact(); });
    CHECK (style.isShowing());
    CHECK (style.chip().getButtonText() == "Loud");
}

TEST_CASE ("Alt-dragging Gain moves the Ceiling the other way, 1:1 in dB, stopping at either end, as one undo step, in both views")
{
    Editor host;
    auto& body = bodyOf (host);
    const auto compact = GENERATE (false, true);
    CAPTURE (compact);
    if (compact)
    {
        host.processor.session().setView (plugkit::ui::Session::View::compact);
        host.settleUntil ([&] { return body.isCompact(); });
    }
    auto& strip = body.strip();
    auto& gain = strip.gain().knob();
    REQUIRE (gain.isShowing());
    REQUIRE (body.getComponentAt (body.getLocalPoint (&gain, gain.getFaceCentre().roundToInt())) == &gain);
    auto& history = host.processor.session().editHistory();
    host.set (ids::gainId, 6.0f);
    host.set (ids::ceilingId, -3.0f);
    host.settle();

    const auto drag = [&] (float dy, juce::ModifierKeys extra) {
        const auto at = gain.getLocalBounds().toFloat().getCentre();
        const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | extra.getRawFlags());
        // As JUCE dispatches a press: the knob's own handler, then its listeners (the LinkedDrag).
        auto& linked = strip.gainAgainstCeiling();
        gain.mouseDown (harness::mouseEvent (gain, at, mods, at));
        linked.mouseDown (harness::mouseEvent (gain, at, mods, at));
        gain.mouseDrag (harness::mouseEvent (gain, at.translated (0.0f, dy), mods, at));
        gain.mouseUp (harness::mouseEvent (gain, at.translated (0.0f, dy), extra, at));
        linked.mouseUp (harness::mouseEvent (gain, at.translated (0.0f, dy), extra, at));
        host.settle();
    };

    // Up with Alt: Gain rises and the Ceiling falls by as much, one undo step.
    int steps = history.undoSteps();
    drag (-20.0f, juce::ModifierKeys::altModifier);
    const float raised = host.value (ids::gainId) - 6.0f;
    CHECK (raised > 0.5f);
    CHECK_THAT (host.value (ids::ceilingId), WithinAbs (-3.0 - raised, 0.05));
    CHECK (history.undoSteps() == steps + 1);
    history.undo();
    host.settle();
    CHECK_THAT (host.value (ids::gainId), WithinAbs (6.0, 1.0e-3));
    CHECK_THAT (host.value (ids::ceilingId), WithinAbs (-3.0, 1.0e-3));

    // Far up with Alt: the Ceiling stops at -12 dB, Gain where it met that end (+15 dB).
    drag (-2000.0f, juce::ModifierKeys::altModifier);
    CHECK_THAT (host.value (ids::ceilingId), WithinAbs (-12.0, 1.0e-3));
    CHECK_THAT (host.value (ids::gainId), WithinAbs (15.0, 0.05));
    // Far down with Alt: Gain stops at 0 dB, the Ceiling 15 dB up from -12, past 0, so it stops at 0 and Gain at +12.
    drag (4000.0f, juce::ModifierKeys::altModifier);
    CHECK (host.value (ids::gainId) >= 0.0f);
    CHECK (host.value (ids::ceilingId) <= 0.0f);
    CHECK_THAT (host.value (ids::gainId) + host.value (ids::ceilingId), WithinAbs (3.0, 0.05));

    // Without Alt, Gain moves alone.
    const float ceiling = host.value (ids::ceilingId);
    drag (-20.0f, {});
    CHECK (host.value (ids::ceilingId) == ceiling);
}

TEST_CASE ("Tab follows the wheel, display and meters in their Full and Compact positions")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& display = body.display();
    auto& strip = body.fullStrip();
    const auto order = [] (juce::Component& c) { return c.getExplicitFocusOrder(); };
    CHECK (order (footerOf (host).inputReadout()) < order (display.deltaButton()));
    CHECK (order (display.deltaButton()) < order (display.displayButton()));
    CHECK (order (body.outputMeter()) < order (display.ceilingLine()));
    const auto tab = strip.tabOrder();
    for (size_t i = 0; i + 1 < tab.size(); ++i)
    {
        CAPTURE (i, tab[i]->getTitle());
        CHECK (order (*tab[i]) < order (*tab[i + 1]));
    }
    const std::vector<juce::Component*> expected { &strip.knob (ids::transientLinkId)->knob(), &strip.releaseLinkRing(),
                                                  &strip.knob (ids::attackId)->knob(), &strip.gain().knob(), strip.gain().satellite(),
                                                  &strip.knob (ids::releaseId)->knob(), &strip.autoReleaseButton(),
                                                  &strip.knob (ids::inflateEffectId)->knob(), &strip.curveRing() };
    CHECK (tab == expected);
    CHECK (order (body.inputMeter()) < order (display));
    CHECK (order (display) < order (strip));
    CHECK (order (strip) < order (body.gainReductionMeter()));
    CHECK (order (body.gainReductionMeter()) < order (body.outputMeter()));

    host.processor.session().setView (plugkit::ui::Session::View::compact);
    REQUIRE (host.settleUntil ([&] { return body.isCompact(); }));
    CHECK (order (body.inputMeter()) < order (strip));
    CHECK (order (strip) < order (display));
    CHECK (order (display) < order (body.gainReductionMeter()));
    REQUIRE (strip.tabOrder().size() == 2);
    CHECK (strip.tabOrder().back() == strip.gain().satellite());
    CHECK (order (body.outputMeter()) < order (display.ceilingLine()));
    CHECK (strip.tabOrder().front() == &strip.gain().knob());
}

TEST_CASE ("Display groups checked history and OUT scale choices without moving the footer")
{
    Editor host;
    auto& display = bodyOf (host).display();
    auto& button = display.displayButton();
    const auto bounds = button.getBounds();
    const auto action = [&] (const juce::String& name, bool checked) -> std::function<void()> {
        auto menu = display.displayMenu();
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (it.getItem().text == name)
            {
                CHECK (it.getItem().isTicked == checked);
                return it.getItem().action;
            }
        return {};
    };
    REQUIRE (action ("Medium", true));
    const auto freeze = action ("Off", false);
    REQUIRE (freeze);
    freeze();
    REQUIRE (action ("Off", true));
    REQUIRE (host.settleUntil ([&] { return display.graph().getDescription().contains ("History speed is Off"); }));
    CHECK (button.getButtonText() == "Display");
    CHECK (button.getDescription().contains ("Off"));
    CHECK (staple::helpAt (&display.graph()).text.contains ("Off"));
    CHECK (button.getBounds() == bounds);
    const auto resume = action ("Fast", false);
    REQUIRE (resume);
    for (const int view : { 1, 2 })
    {
        display.setView (view);
        CHECK_FALSE (action ("Medium", false));
        CHECK (button.getButtonText() == "Display");
        CHECK (button.getBounds() == bounds);
        resume();
        CHECK (display.graph().speed() == plugkit::ui::PeakHistoryGraph::Speed::off);
        const auto zoom = action ("K-14", view == 2);
        REQUIRE (zoom);
        zoom();
        CHECK (bodyOf (host).outputMeter().config().labelOffsetDb == 14);
    }
    display.setView (0);
    CHECK (button.getButtonText() == "Display");
    CHECK (button.getDescription().contains ("Off"));
    CHECK (staple::helpAt (&display.graph()).text.contains ("Off"));
    resume();
    CHECK (button.getButtonText() == "Display");
    CHECK (display.graph().speed() == plugkit::ui::PeakHistoryGraph::Speed::fast);
    CHECK_FALSE (staple::helpAt (&display.graph()).text.contains ("Off"));
    REQUIRE (host.settleUntil ([&] { return ! display.graph().getDescription().contains ("History speed is Off"); }));
}

TEST_CASE ("Snapshots: the Full view at its default size, its narrowest and the artboard's 1200 x 812, with the Loudness Panel and in Delta, then the Compact view with each of its meters, limiting a beat")
{
    // Named as eq1's are, for a look beside them: LIMITER1_SCREENS=<dir> writes them there.
    Editor host;
    auto& body = bodyOf (host);
    // Just after a kick, so the shot has the Gain Reduction it takes.
    host.set (ids::gainId, 9.0f);
    playBeat (host, 5.54);
    writeShot (host, "full");
    CHECK (body.display().stateText() != "Clear");
    {
        const auto& window = limiter1::PluginProcessor::window;
        editorOf (host).setSize (window.minimum.x, window.minimum.y);
        playBeat (host, 1.04);
        writeShot (host, "full-narrow");
        editorOf (host).setSize (1200, 812);
        playBeat (host, 1.04);
        writeShot (host, "full-1200");
        editorOf (host).setSize (window.defaultSize.x, window.defaultSize.y);
    }
    showLoudness (host);
    CHECK (host.processor.loudnessShown());
    playBeat (host, 3.54);
    writeShot (host, "full-loudness");
    click (body.display().views().segment (0));
    host.settle();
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
    click (body.display().views().segment (1));
    host.settle();
    writeShot (host, "compact-vu");
    showLoudness (host);
    playBeat (host, 1.04);
    writeShot (host, "compact-loudness");
}
