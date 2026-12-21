#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace
{

float value (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged->convertFrom0to1 (ranged->getValue());
    FAIL ("No host parameter has the ID " << id);
    return 0.0f;
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("A saved session restores every parameter in a new instance")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    set (saved, limiter1::parameters::outputGainId, -7.5f);
    set (saved, limiter1::parameters::globalBypassId, 1.0f);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (value (restored, limiter1::parameters::outputGainId) == -7.5f);
    CHECK (value (restored, limiter1::parameters::globalBypassId) == 1.0f);
}

TEST_CASE ("The editor's view (Compact, the tray, the loudness meter) is saved with the session, and loudness pauses unsaved")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    CHECK (saved.loudnessShown());
    CHECK_FALSE (saved.trayOpen());
    CHECK (saved.session().view() == plugkit::ui::Session::View::full);
    saved.setTrayOpen (true);
    saved.setLoudnessShown (false);
    saved.session().setView (plugkit::ui::Session::View::compact);
    REQUIRE (saved.canPauseLoudness());
    saved.pauseLoudness (true);
    CHECK (saved.loudnessPaused());
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.trayOpen());
    CHECK_FALSE (restored.loudnessShown());
    CHECK (restored.session().view() == plugkit::ui::Session::View::compact);
    CHECK_FALSE (restored.loudnessPaused());

    // A session from before the Loudness toggle shows the loudness meter.
    host::TemporaryProcessor fresh;
    juce::MemoryBlock plain;
    fresh.getStateInformation (plain);
    auto xml = juce::AudioProcessor::getXmlFromBinary (plain.getData(), static_cast<int> (plain.getSize()));
    REQUIRE (xml != nullptr);
    xml->removeAttribute ("loudness");
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);
    restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    CHECK (restored.loudnessShown());
}

TEST_CASE ("Paused, the loudness readings hold while audio plays; a restart clears them; the editor's view states are no undo step")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    constexpr double rate = 48000.0;
    constexpr int block = 480;
    processor.prepareToPlay (rate, block);
    juce::MidiBuffer midi;
    // A second of a -20 dBFS sine on both channels at a time: enough for the momentary and short-term windows to read.
    double phase = 0.0;
    const auto play = [&] (float amplitude, int blocks) {
        juce::AudioBuffer<float> buffer (2, block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i, phase += 2.0 * juce::MathConstants<double>::pi * 997.0 / rate)
                for (int c = 0; c < 2; ++c)
                    buffer.setSample (c, i, amplitude * static_cast<float> (std::sin (phase)));
            processor.processBlock (buffer, midi);
        }
    };
    play (0.1f, 300);
    const auto playing = processor.readLoudness();
    REQUIRE (playing.momentary > plugkit::loudness::silence);
    REQUIRE (playing.integrated > plugkit::loudness::silence);

    processor.pauseLoudness (true);
    REQUIRE (processor.loudnessPaused());
    play (0.5f, 300);
    const auto held = processor.readLoudness();
    CHECK (held.momentary == playing.momentary);
    CHECK (held.shortTerm == playing.shortTerm);
    CHECK (held.integrated == playing.integrated);

    // A restart while paused still clears Integrated at the next block.
    processor.restartLoudness();
    play (0.5f, 1);
    CHECK (processor.readLoudness().integrated == plugkit::loudness::silence);
    processor.pauseLoudness (false);
    CHECK_FALSE (processor.loudnessPaused());

    // None of the editor's view states is an undo step.
    auto& history = processor.session().editHistory();
    const bool couldUndo = history.canUndo();
    processor.setLoudnessShown (false);
    processor.setTrayOpen (true);
    processor.session().setView (plugkit::ui::Session::View::compact);
    processor.pauseLoudness (true);
    CHECK (history.canUndo() == couldUndo);
}

TEST_CASE ("The Full view opens at 1100 x 700 and resizes; the Compact view is 960 x 520 and doesn't")
{
    using limiter1::PluginProcessor;
    CHECK (PluginProcessor::window.defaultSize == juce::Point<int> { 1100, 700 });
    CHECK (PluginProcessor::window.minimum.x >= 960);
    CHECK (PluginProcessor::window.maximum.x > PluginProcessor::window.defaultSize.x);
    CHECK (PluginProcessor::compactWindow.defaultSize == juce::Point<int> { 960, 520 });
    CHECK (PluginProcessor::compactWindow.minimum == PluginProcessor::compactWindow.defaultSize);
    CHECK (PluginProcessor::compactWindow.maximum == PluginProcessor::compactWindow.defaultSize);
}

TEST_CASE ("A state of another plugin's type changes nothing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, limiter1::parameters::outputGainId, -3.0f);
    // Output Gain's range lands -3 dB a few float steps off on some platforms, so compare with the value as set.
    const float before = value (processor, limiter1::parameters::outputGainId);
    CHECK (before == Catch::Approx (-3.0f).margin (1.0e-4));
    juce::MemoryBlock other;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("not_limiter1"), other);
    processor.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    CHECK (value (processor, limiter1::parameters::outputGainId) == before);
}

TEST_CASE ("Every Factory Preset is bundled, and Default loads with Output Gain at 0 dB")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, limiter1::parameters::outputGainId, -6.0f);
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    // One bundled for each file in presets/factory.
    CHECK (factory.size()
           == static_cast<size_t> (juce::File (LIMITER1_FACTORY_PRESETS).getNumberOfChildFiles (juce::File::findFiles, "*.limiter1preset")));
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& preset) { return preset.name == "Default"; });
    REQUIRE (found != factory.end());
    REQUIRE (session.loadPreset (found->preset, found->name));
    CHECK (value (processor, limiter1::parameters::outputGainId) == 0.0f);
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (limiter1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}
