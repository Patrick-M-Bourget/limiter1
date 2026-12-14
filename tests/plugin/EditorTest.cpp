#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

TEST_CASE ("The editor opens with the product's header, on stereo and on mono")
{
    Editor host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (channels);
    layout.outputBuses.add (channels);
    REQUIRE (host.processor.setBusesLayout (layout));
    host.processor.prepareToPlay (48000.0, 512);
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);

    REQUIRE (dynamic_cast<limiter1::PluginEditor*> (host.editor.get()) != nullptr);
    auto* header = harness::findChild<plugkit::ui::HeaderBar> (*host.editor);
    REQUIRE (header != nullptr);
    CHECK (header->wordmark() == "limiter1");
    for (const auto* title : { "Presets", "A/B Compare", "Undo", "Redo" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
}

TEST_CASE ("The Output readout reads Output Gain, and greys out under Global Bypass")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (0.0));

    host.set (limiter1::parameters::outputGainId, -6.0f);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-6.0); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-6.0));
    CHECK_FALSE (output.isNotApplied());

    host.set (limiter1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return output.isNotApplied(); });
    CHECK (output.isNotApplied());
}

TEST_CASE ("The Output readout opens eq1's output popover, over the Output section's host parameters")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    auto& popover = editor.footer().outputPopover();
    CHECK_FALSE (popover.isOpen());
    CHECK_FALSE (popover.hasMeterToggle());
    output.onClick();
    REQUIRE (popover.isOpen());
    for (const auto* title : { "Output Gain", "Output Pan" })
    {
        CAPTURE (title);
        CHECK (harness::findChild<juce::Component> (popover, [title] (juce::Component& c) { return c.getTitle() == title; }) != nullptr);
    }

    // Output Gain reaches +36 dB, eq1's range, and its bottom reads -inf.
    host.set (limiter1::parameters::outputGainId, 36.0f);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (36.0, plugkit::ui::outputGainSilentDb); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (36.0, plugkit::ui::outputGainSilentDb));
    host.set (limiter1::parameters::outputGainId, plugkit::ui::outputGainSilentDb);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-80.0, plugkit::ui::outputGainSilentDb); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-80.0, plugkit::ui::outputGainSilentDb));
}

TEST_CASE ("Every main control's name is under it, and what it does shows in the help strip under the footer")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    auto& strip = editor.helpStrip();
    CHECK (strip.isVisible());
    CHECK (strip.getY() > editor.footer().getBottom());
    // Gain's fader at the graph's edge, under its column's name; Lookahead's knob in the Advanced tray.
    auto& gain = editor.body().gainColumn().fader();
    CHECK (gain.isShowing());
    CHECK (staple::helpAt (&gain).text == "How much louder");
    CHECK (staple::helpAt (&gain).title == "Gain");
    editor.body().showTray (true, false);
    host.settle();
    auto& lookahead = host.showing<staple::Knob> ("Lookahead");
    CHECK (staple::helpAt (&lookahead).text == "How far ahead it sees a peak coming");
    strip.showHelpOf (&lookahead);
    CHECK (strip.shown().text == "How far ahead it sees a peak coming");
}

TEST_CASE ("The footer starts with Global Bypass, Bypassed beside it while on")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    auto& bypass = editor.footer().globalBypass();
    auto& output = editor.footer().outputReadout();
    CHECK (bypass.isShowing());
    CHECK (bypass.button().getTitle() == "Global Bypass");
    CHECK (bypass.getX() <= staple::tokens::footer::inset);
    CHECK (bypass.getRight() < output.getX());
    CHECK_FALSE (bypass.isBypassedLabelShown());

    host.set (limiter1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return bypass.isBypassedLabelShown(); });
    CHECK (bypass.button().getToggleState());
    CHECK (bypass.getWidth() == bypass.getIdealWidth());
    CHECK (bypass.getRight() < output.getX());
}

TEST_CASE ("Cmd-B toggles Global Bypass, as one undo step")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    const int steps = host.processor.session().editHistory().undoSteps();
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (limiter1::parameters::globalBypassId) == 1.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (limiter1::parameters::globalBypassId) == 0.0f);
}
