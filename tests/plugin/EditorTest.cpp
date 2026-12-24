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
    CHECK_FALSE (popover.hasAutoGainToggle());
    output.onClick();
    REQUIRE (popover.isOpen());
    for (const auto* title : { "Output Gain", "Output Pan", "Mix", "Pan Mode", "Phase Invert", "Unity" })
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
    // Gain's wheel at the centre, its name under it; Attack's knob on the strip.
    auto& gain = editor.body().fullStrip().gain().knob();
    CHECK (gain.isShowing());
    CHECK (staple::helpAt (&gain).text.contains ("moves Ceiling the opposite way"));
    CHECK (staple::helpAt (&gain).title == "Gain");
    auto& attack = host.showing<staple::Knob> ("Attack");
    CHECK (staple::helpAt (&attack).text == "How quickly the slower limiting stage takes over.");
    strip.showHelpOf (&attack);
    CHECK (strip.shown().text == "How quickly the slower limiting stage takes over.");
}

TEST_CASE ("The header ends with Global Bypass, fixed in both states")
{
    Editor host;
    auto& editor = dynamic_cast<limiter1::PluginEditor&> (*host.editor);
    auto& bypass = editor.header().globalBypass();
    const auto right = editor.header().getWidth() - 6;
    CHECK (bypass.isShowing());
    CHECK (bypass.button().getTitle() == "Global Bypass");
    CHECK (editor.header().isParentOf (&bypass));
    CHECK (bypass.getRight() == right);
    CHECK_FALSE (bypass.isBypassed());

    host.set (limiter1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return bypass.isBypassed(); });
    CHECK (bypass.button().getToggleState());
    CHECK (bypass.getWidth() == bypass.buttonSize);
    CHECK (bypass.getRight() == right);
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

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    Editor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}

TEST_CASE ("Snapshots: the help strip under the pointer on the controls that gained a line", "[.screens]")
{
    Editor host;
    host.settleAnimations();
    auto* strip = harness::findChild<plugkit::ui::HelpStrip> (*host.editor);
    REQUIRE (strip != nullptr);
    for (const auto* title : { "Drive", "Ceiling", "Gain Reduction", "Output" })
    {
        // The showing control whose own line has that title, as the pointer over it shows.
        auto* control = harness::findChild<juce::Component> (*host.editor, [title] (juce::Component& c) {
            return c.isShowing() && staple::helpTextOf (c).isNotEmpty() && staple::helpAt (&c).title == title;
        });
        REQUIRE (control != nullptr);
        strip->showHelpOf (control);
        if (juce::String (title) == "Drive")
            CHECK (strip->shown().text.endsWith ("dBFS"));
        host.settle();
        harness::writeSnapshot (*host.editor, juce::String ("help-") + juce::String (title).toLowerCase().replace (" ", "-"), {}, 2.0f);
    }
}
