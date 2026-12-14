// The editor's body and footer: the Full view's Gain fader and Limiter tray, and the Compact view, with readings and hints; the footer's pieces in the
// suite's order, Style picked with its own Attack and Release as one undo step; the footer's Advanced opening the
// advanced row, kept with the session but in no Preset or undo step; Noise Shaping greyed while Dither is off; the
// latency's reading; the display's top bar (the State Light, Unity, Delta, the loudness against the Target and Match);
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
    // The footer has no Advanced now (the bottom bar holds only set-once options); the tray replaces the row (#7).
    if (! bodyOf (host).isExpanded())
        bodyOf (host).setExpanded (true);
    host.settle();
    REQUIRE (bodyOf (host).isExpanded());
}

// The window at its default size, at 100%, for check.sh screens (LIMITER1_SCREENS), taken as the audio plays: a meter
// falls back once the audio stops, so no settling first.
void writeShot (Editor& host, const juce::String& name) { harness::writeSnapshot (*host.editor, name, {}, 1.0f); }

} // namespace

TEST_CASE ("The Full view: Gain as a fader at the graph's left, the Limiter pill at its foot, the tray closed")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK_FALSE (body.isCompact());
    CHECK_FALSE (body.isExpanded());
    CHECK_FALSE (body.isTrayOpen());
    auto& gain = body.gainColumn();
    CHECK (gain.isShowing());
    CHECK (gain.fader().getTitle() == "Gain");
    CHECK (staple::helpTextOf (gain) == "How much louder");
    REQUIRE (gain.hasTray());
    CHECK (gain.trayButton()->getButtonText() == "Limiter");
    CHECK_FALSE (gain.isTrayOpen());
    // The tray closed: no slab, no Ceiling or Inflate, no advanced row.
    CHECK_FALSE (body.controlSlab().isVisible());
    CHECK_FALSE (body.ceilingControl().isVisible());
    CHECK_FALSE (body.inflateControl().isVisible());
    CHECK_FALSE (body.compactGainControl().isVisible());
    for (const auto* id : { ids::inflateCurveId, ids::clipId, ids::attackId, ids::releaseId, ids::transientLinkId,
                            ids::releaseLinkId, ids::lookaheadId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.labelledKnob (id).isShowing());
    }
    CHECK_FALSE (body.truePeakButton().isShowing());

    // The fader runs down the body's left edge, the graph beside it to the meters, both to the body's foot.
    const auto graph = body.display().getBounds();
    CHECK (gain.getX() == 0);
    CHECK (gain.getWidth() == staple::FaderColumn::width);
    CHECK (gain.getBottom() == body.getHeight());
    CHECK (graph.getX() == gain.getRight() + staple::tokens::layout::gap);
    CHECK (graph.getBottom() == body.getHeight());
    CHECK (graph.getRight() < body.gainReductionMeter().getX());

    // Its reading over it.
    CHECK (gain.valueText() == "0.0 dB");
    host.set (ids::gainId, 6.5f);
    host.settleUntil ([&] { return gain.valueText() == "+6.5 dB"; });
    CHECK (gain.valueText() == "+6.5 dB");
    // Its track fills to the gain that gets through: all of it while nothing is limited.
    REQUIRE (gain.fader().readLevel != nullptr);
    CHECK_THAT (gain.fader().readLevel(), WithinAbs (6.5, 0.05));
}

TEST_CASE ("The Limiter pill opens the tray: Ceiling and Inflate on a slab floating over the graph's foot")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& pill = *body.gainColumn().trayButton();
    pill.setToggleState (true, juce::dontSendNotification);
    pill.onClick();
    host.settleAnimations();
    CHECK (body.isTrayOpen());
    CHECK (pill.getToggleState());
    CHECK (host.processor.trayOpen());
    CHECK (body.controlSlab().isShowing());
    CHECK (body.ceilingControl().isShowing());
    CHECK (body.inflateControl().isShowing());
    CHECK (body.ceilingControl().hintText() == "Highest peak out");
    CHECK (body.inflateControl().hintText() == "How full it sounds");
    CHECK (body.ceilingControl().knob().getTitle() == "Ceiling");
    CHECK (body.inflateControl().knob().getTitle() == "Inflate Effect");
    CHECK (body.ceilingControl().getY() == body.inflateControl().getY());

    // Centred under the graph, no wider than its two knobs in plugkit's main panel row, flush with the body's foot.
    const auto slab = body.controlSlab().getBounds();
    const auto graph = body.display().getBounds();
    CHECK (slab.getWidth() == staple::mainPanel::slabWidth (0, staple::mainPanel::heroesWidth (2), 0));
    CHECK (std::abs (slab.getCentreX() - graph.getCentreX()) <= 1);
    CHECK (slab.getBottom() == body.getHeight());
    const int middle = (body.ceilingControl().getX() + body.inflateControl().getRight()) / 2;
    CHECK (std::abs (middle - slab.getCentreX()) <= 1);

    CHECK (body.ceilingControl().valueText() == minus + "1.0 dBTP");
    host.set (ids::truePeakId, 0.0f);
    host.settleUntil ([&] { return body.ceilingControl().valueText().endsWith ("dBFS"); });
    CHECK (body.ceilingControl().valueText() == minus + "1.0 dBFS");

    // Kept with the session, so it opens as it was left.
    const auto saved = savedSession (host.processor);
    pill.setToggleState (false, juce::dontSendNotification);
    pill.onClick();
    host.settleAnimations();
    CHECK_FALSE (body.isTrayOpen());
    CHECK_FALSE (body.controlSlab().isVisible());
    host.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    reopen (host);
    CHECK (bodyOf (host).isTrayOpen());
    CHECK (bodyOf (host).gainColumn().isTrayOpen());
}

TEST_CASE ("The Compact view: Gain, Ceiling and Inflate as big knobs and the meters, no graph, no Advanced")
{
    Editor host;
    auto& session = host.processor.session();
    REQUIRE (session.offersCompactView());
    session.setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return bodyOf (host).isCompact(); });
    auto& body = bodyOf (host);
    CHECK (body.isCompact());
    CHECK (editorOf (host).getWidth() == limiter1::PluginProcessor::compactWindow.defaultSize.x);
    CHECK (editorOf (host).getHeight() == limiter1::PluginProcessor::compactWindow.defaultSize.y);
    CHECK_FALSE (body.display().isVisible());
    CHECK_FALSE (body.gainColumn().isVisible());
    CHECK_FALSE (body.ceilingControl().isVisible());
    CHECK_FALSE (body.ceilingOpener().isVisible());
    CHECK (footerOf (host).viewSwitch().shownView() == plugkit::ui::Session::View::compact);
    for (auto* hero : { &body.compactGainControl(), &body.compactCeilingControl(), &body.compactInflateControl() })
    {
        CHECK (hero->isShowing());
        CHECK (hero->knob().getWidth() >= static_cast<int> (staple::tokens::knob::hero));
        CHECK (hero->getBottom() <= body.controlSlab().getBottom());
        CHECK (hero->getRight() < body.gainReductionMeter().getX());
    }
    CHECK (body.compactGainControl().knob().getTitle() == "Gain");
    CHECK (body.compactGainControl().getRight() <= body.compactCeilingControl().getX());
    CHECK (body.compactCeilingControl().getRight() <= body.compactInflateControl().getX());
    CHECK (body.controlSlab().isShowing());
    CHECK (body.gainReductionMeter().isShowing());
    CHECK (body.loudnessMeter().isShowing());
    host.set (ids::gainId, 3.0f);
    host.settleUntil ([&] { return body.compactGainControl().valueText() == "+3.0 dB"; });
    CHECK (body.compactGainControl().valueText() == "+3.0 dB");

    // With the advanced row open in the Full view, the Compact view still shows none of it.
    host.processor.setAdvancedOpen (true);
    host.settle();
    CHECK_FALSE (body.labelledKnob (ids::attackId).isVisible());
    CHECK_FALSE (body.ditherSelector().isVisible());

    // Back to Full: the graph, the fader and Advanced again.
    session.setView (plugkit::ui::Session::View::full);
    host.settleUntil ([&] { return ! bodyOf (host).isCompact(); });
    CHECK (body.display().isShowing());
    CHECK (body.gainColumn().isShowing());
    CHECK (footerOf (host).viewSwitch().shownView() == plugkit::ui::Session::View::full);
    CHECK (editorOf (host).getWidth() == limiter1::PluginProcessor::window.defaultSize.x);
}

TEST_CASE ("The Gain Reduction and Output meters read as the number above their bars, with no scale, like Loudness")
{
    Editor host;
    auto& body = bodyOf (host);
    CHECK (body.gainReductionMeter().showsNumberAbove());
    CHECK (body.outputMeter().showsNumberAbove());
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

TEST_CASE ("The advanced row opens in four groups, kept with the session but in no undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    const int steps = host.processor.session().editHistory().undoSteps();
    const int closedHeight = body.controlSlab().getHeight();
    openAdvanced (host);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    CHECK (body.controlSlab().getHeight() > closedHeight);
    // The slab spans the body, and the graph ends where its bell starts.
    CHECK (body.controlSlab().getWidth() == body.getWidth());
    CHECK (body.display().getBottom() == body.controlSlab().getY() + body.controlSlab().bellHeight());
    for (const auto* id : { ids::inflateCurveId, ids::clipId, ids::attackId, ids::releaseId, ids::transientLinkId,
                            ids::releaseLinkId, ids::lookaheadId })
    {
        CAPTURE (id);
        auto& knob = body.labelledKnob (id);
        CHECK (knob.isShowing());
        // Above Ceiling and Inflate, which show on the slab with the tray closed.
        CHECK (knob.getBottom() <= body.ceilingControl().getY());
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
    bodyOf (host).setExpanded (false);
    host.settle();
    CHECK_FALSE (bodyOf (host).isExpanded());
    host.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    host.settleUntil ([&] { return bodyOf (host).isExpanded(); });
    CHECK (bodyOf (host).isExpanded());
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

TEST_CASE ("Tab goes as the eye does: the top bar, the Ceiling Line, the Gain fader and the Limiter pill, Ceiling and Inflate, then the advanced row")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& display = body.display();
    openAdvanced (host);
    CHECK (display.unityButton().getExplicitFocusOrder() < display.deltaButton().getExplicitFocusOrder());
    CHECK (display.deltaButton().getExplicitFocusOrder() < display.matchButton().getExplicitFocusOrder());
    CHECK (display.matchButton().getExplicitFocusOrder() < display.ceilingLine().getExplicitFocusOrder());
    CHECK (body.gainColumn().fader().getExplicitFocusOrder() < body.gainColumn().trayButton()->getExplicitFocusOrder());
    CHECK (body.gainColumn().trayButton()->getExplicitFocusOrder() < body.ceilingControl().knob().getExplicitFocusOrder());
    CHECK (body.ceilingControl().knob().getExplicitFocusOrder() < body.inflateControl().knob().getExplicitFocusOrder());
    CHECK (body.inflateControl().knob().getExplicitFocusOrder() < body.labelledKnob (ids::inflateCurveId).knob().getExplicitFocusOrder());
    CHECK (body.labelledKnob (ids::releaseId).knob().getExplicitFocusOrder() < body.autoReleaseButton().getExplicitFocusOrder());
    CHECK (body.autoReleaseButton().getExplicitFocusOrder() < body.labelledKnob (ids::transientLinkId).knob().getExplicitFocusOrder());
    CHECK (body.ditherSelector().getExplicitFocusOrder() < body.dcFilterSelector().getExplicitFocusOrder());
}

TEST_CASE ("The slide-out arrows beside Ceiling and Inflate slide out eq1's panel beside each knob, the slab widening to hold it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    body.showTray (true, false);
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

TEST_CASE ("Snapshots: the Full view with the tray closed and open, its panels, the advanced row and Delta, then the Compact view, limiting a beat")
{
    Editor host;
    // Just after a kick, so the shot has the Gain Reduction it takes.
    host.set (ids::gainId, 9.0f);
    playBeat (host, 5.54);
    writeShot (host, "limiter1");
    CHECK (bodyOf (host).display().stateText() != "Clear");
    bodyOf (host).showTray (true, false);
    playBeat (host, 1.04);
    writeShot (host, "limiter1-tray");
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
    bodyOf (host).setExpanded (false);
    click (bodyOf (host).display().deltaButton());
    host.settleAnimations();
    playBeat (host, 2.04);
    writeShot (host, "limiter1-delta");
    CHECK (host.processor.deltaOn());
    click (bodyOf (host).display().deltaButton());
    host.processor.session().setView (plugkit::ui::Session::View::compact);
    host.settleUntil ([&] { return bodyOf (host).isCompact(); });
    playBeat (host, 1.04);
    writeShot (host, "limiter1-compact");
}
