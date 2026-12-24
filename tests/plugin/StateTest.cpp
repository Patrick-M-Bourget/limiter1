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

TEST_CASE ("Old Auto Gain is discarded across snapshots without enabling Unity or altering trim")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, limiter1::parameters::outputGainId, -3.0f);
    auto state = processor.session().saved();
    state.setProperty ("version", 2, nullptr);
    const juce::ValueTree legacy ("PARAM", { { "id", "auto_gain" }, { "value", 1.0 } });
    state.appendChild (legacy.createCopy(), nullptr);
    auto compare = state.getChildWithName (plugkit::ui::ABCompare::stateType);
    compare.appendChild (juce::ValueTree ("Side", {}, { legacy.createCopy() }), nullptr);
    compare.appendChild (juce::ValueTree ("LoadedPreset", { { "side", "A" } }, { legacy.createCopy() }), nullptr);
    processor.setUnity (true);
    REQUIRE (processor.session().restore (state));
    CHECK_FALSE (processor.unityOn());
    CHECK (value (processor, limiter1::parameters::outputGainId) == Catch::Approx (-3.0f).margin (0.00001));
    CHECK_FALSE (processor.session().saved().toXmlString().contains ("auto_gain"));
}

TEST_CASE ("The editor's view (Compact, the tray, the loudness meter) is saved with the session, and loudness pauses unsaved")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    CHECK_FALSE (saved.loudnessShown());
    CHECK_FALSE (saved.trayOpen());
    CHECK (saved.session().view() == plugkit::ui::Session::View::full);
    saved.setTrayOpen (true);
    saved.setLoudnessShown (true);
    saved.session().setView (plugkit::ui::Session::View::compact);
    REQUIRE (saved.canPauseLoudness());
    saved.pauseLoudness (true);
    CHECK (saved.loudnessPaused());
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.trayOpen());
    CHECK (restored.loudnessShown());
    CHECK (restored.session().view() == plugkit::ui::Session::View::compact);
    CHECK_FALSE (restored.loudnessPaused());

    // A session from before the Loudness toggle shows the loudness meter.
    host::TemporaryProcessor fresh;
    juce::MemoryBlock plain;
    fresh.getStateInformation (plain);
    auto xml = juce::AudioProcessor::getXmlFromBinary (plain.getData(), static_cast<int> (plain.getSize()));
    REQUIRE (xml != nullptr);
    xml->removeAttribute ("loudness");
    xml->removeAttribute ("vu");
    xml->removeAttribute ("vuReferenceIndex");
    restored.setVuReference (0);
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);
    restored.setLoudnessShown (false);
    restored.pauseLoudness (true);
    restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    CHECK (restored.loudnessShown());
    CHECK (restored.vuReference() == 2);
    CHECK_FALSE (restored.loudnessPaused());
}

TEST_CASE ("VU reference and selected meter survive a host session independently of the layout")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved, restored;
    CHECK (saved.meterView() == 0);
    CHECK (saved.vuReference() == 2);
    for (int view : { 1, 2, 0 })
    {
        saved.setMeterView (view);
        saved.setVuReference (4 - view);
        saved.setShowMomentary (view == 2);
        juce::MemoryBlock state;
        saved.getStateInformation (state);
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        CHECK (restored.meterView() == view);
        CHECK (restored.vuReference() == 4 - view);
        CHECK (restored.showsMomentary() == (view == 2));
        CHECK (restored.loudnessShown() == (view == 2));
    }
    restored.setVuReference (5);
    restored.setMeterView (-1);
    CHECK (restored.vuReference() == 2);
    CHECK (restored.meterView() == 0);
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
    processor.pauseLoudness (true);
    processor.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    CHECK (processor.loudnessPaused());
    CHECK (value (processor, limiter1::parameters::outputGainId) == before);
}

TEST_CASE ("Every Factory Preset is bundled, and Default preserves Output Gain")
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
    CHECK (value (processor, limiter1::parameters::outputGainId) == Catch::Approx (-6.0f).margin (1.0e-4));
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (limiter1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}

TEST_CASE ("The output snapshot follows the final buffer including true peaks and clears when its units change")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    constexpr int block = 480;
    processor.prepareToPlay (48000.0, block);
    processor.skipLevels();
    juce::AudioBuffer<float> audio (2, block);
    juce::MidiBuffer midi;
    limiter1::LevelRecord records[64];
    for (const bool tp : { true, false })
    {
        set (processor, limiter1::parameters::truePeakId, tp ? 1.0f : 0.0f);
        plugkit::truepeak::Meter reference;
        reference.prepare (2);
        double samplePeak = 0.0;
        for (int b = 0; b < 20; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                // A quarter-rate tone with peaks between samples.
                const float level = (i % 4 < 2 ? 1.0f : -1.0f) * (tp ? 0.2f : 0.05f);
                audio.setSample (0, i, level);
                audio.setSample (1, i, 0.5f * level);
            }
            processor.processBlock (audio, midi);
            if (b < 10)
            {
                reference.process (audio.getArrayOfReadPointers(), 2, block);
                (void) reference.take();
                processor.readLevels (records, 64);
                continue;
            }
            samplePeak = std::max (samplePeak, static_cast<double> (audio.getMagnitude (0, block)));
            reference.process (audio.getArrayOfReadPointers(), 2, block);
        }
        processor.readLevels (records, 64);
        const double db = processor.meterPeakDb (0);
        REQUIRE (reference.peak() > samplePeak * 1.25);
        CHECK (processor.meterTruePeak() == tp);
        CHECK (db == Catch::Approx (20.0 * std::log10 (tp ? reference.peak() : samplePeak)).margin (0.15));
        CHECK (processor.meterPeakDb (1) < db - 5.9);
        CHECK (processor.meterPeakDb (0) == db);
        processor.readLevels (records, 64);
        CHECK (processor.meterPeakDb (0) == plugkit::levelFloorDb);
    }
}

TEST_CASE ("Final output metering includes the ceiling catch on dry and parallel paths with positive trim")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    namespace ids = limiter1::parameters;
    constexpr int block = 480;
    constexpr float ceiling = -3.0f;
    juce::AudioBuffer<float> audio (2, block);
    juce::MidiBuffer midi;
    limiter1::LevelRecord records[64];
    for (const bool tp : { false, true })
        for (const float mix : { 0.f, 35.f, 100.f })
        {
            CAPTURE (tp, mix);
            host::TemporaryProcessor processor;
            processor.setNonRealtime (true);
            set (processor, ids::truePeakId, tp ? 1.f : 0.f);
            set (processor, ids::ceilingId, ceiling);
            set (processor, ids::mixId, mix);
            set (processor, ids::outputGainId, 12.f);
            set (processor, ids::ditherId, 0.f);
            processor.prepareToPlay (48000.0, block);
            plugkit::truepeak::Meter reference;
            reference.prepare (2);
            // The input is below Ceiling. The extra 12 dB of Out trim
            // alone pushes even the fully dry path well beyond it.
            for (int b = 0; b < 60; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const auto sample = 0.45f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * i / 48.0));
                    audio.setSample (0, i, sample);
                    audio.setSample (1, i, sample);
                }
                processor.processBlock (audio, midi);
                processor.readLevels (records, 64);
                reference.process (audio.getArrayOfReadPointers(), 2, block);
                if (b >= 50)
                {
                    const auto measured = tp ? reference.peak() : static_cast<double> (audio.getMagnitude (0, 0, block));
                    const auto db = juce::Decibels::gainToDecibels (measured);
                    CHECK (db <= ceiling + 0.1);
                    CHECK (db > ceiling - 1.0);
                    CHECK (processor.meterPeakDb (0) == Catch::Approx (db).margin (0.1));
                }
                (void) reference.take();
            }
        }
}

TEST_CASE ("Live output and sample peak follow Unity and Delta even with the editor closed")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    host::TemporaryProcessor p;
    constexpr int block = 480;
    p.setNonRealtime (false);
    set (p, limiter1::parameters::gainId, 12.0f);
    set (p, limiter1::parameters::truePeakId, 0.0f);
    p.prepareToPlay (48000.0, block);
    juce::AudioBuffer<float> audio (2, block);
    juce::MidiBuffer midi;
    limiter1::LevelRecord records[64];
    const auto render = [&] (bool unity, bool delta, bool bypass = false) {
        p.setUnity (unity);
        p.setDelta (delta);
        for (int b = 0; b < 100; ++b)
        {
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    audio.setSample (ch, i, 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * i / 48.0)));
            if (bypass) p.processBlockBypassed (audio, midi);
            else p.processBlock (audio, midi);
            p.readLevels (records, 64);
        }
        const auto peak = audio.getMagnitude (0, 0, block);
        if (! bypass)
            CHECK (p.meterPeakDb (0) == Catch::Approx (juce::Decibels::gainToDecibels (peak)).margin (0.01));
        return peak;
    };
    const auto limited = render (false, false);
    REQUIRE (limited > 0.65f);
    const auto unity = render (true, false);
    CHECK (unity < limited);
    const auto delta = render (false, true);
    // Delta follows the boosted reference minus the processed signal.
    CHECK (delta + limited == Catch::Approx (0.5f * juce::Decibels::decibelsToGain (12.f)).margin (0.04));
    CHECK (render (true, true) == Catch::Approx (delta * unity / limited).margin (0.03));
    CHECK (render (true, true, true) == Catch::Approx (0.5f).margin (0.001));
    CHECK (render (false, false) == Catch::Approx (limited).margin (0.01));
}

TEST_CASE ("Offline renders omit Unity and Delta from the first sample and retain live monitoring")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    namespace ids = limiter1::parameters;
    constexpr int block = 480;
    host::TemporaryProcessor live, reference;
    juce::AudioBuffer<float> audio (2, block), master (2, block);
    juce::MidiBuffer midi;
    for (auto* processor : { &live, &reference })
    {
        set (*processor, ids::gainId, 12.0f);
        set (*processor, ids::ditherId, 0.0f);
        processor->prepareToPlay (48000.0, block);
    }
    // The reference follows the same transport, audio and edits with both
    // switches off. Compare every sample, including the first block of a bounce.
    const auto sameOutput = [&] (bool offline, bool hostBypassed = false) {
        for (int i = 0; i < block; ++i)
        {
            const auto sample = 0.5f * static_cast<float> (std::cos (juce::MathConstants<double>::twoPi * i / 48.0));
            audio.setSample (0, i, sample);
            audio.setSample (1, i, sample * 0.6f);
        }
        master.makeCopyOf (audio);
        live.setNonRealtime (offline);
        reference.setNonRealtime (offline);
        if (hostBypassed)
        {
            live.processBlockBypassed (audio, midi);
            reference.processBlockBypassed (master, midi);
        }
        else
        {
            live.processBlock (audio, midi);
            reference.processBlock (master, midi);
        }
        for (int ch = 0; ch < 2; ++ch)
            if (! std::equal (audio.getReadPointer (ch), audio.getReadPointer (ch) + block, master.getReadPointer (ch)))
                return false;
        return true;
    };

    for (int i = 0; i < 30; ++i) REQUIRE (sameOutput (false));
    const auto before = live.readLoudness().seconds;
    REQUIRE (before > 0);
    for (int mode : { 1, 2, 3 })
    {
        CAPTURE (mode);
        const bool unity = mode != 2, delta = mode != 1;
        live.setUnity (unity);
        live.setDelta (delta);
        for (int i = 0; i < 16; ++i) sameOutput (false);
        REQUIRE_FALSE (sameOutput (false));
        CHECK (sameOutput (true));
        CHECK (sameOutput (true, true));
        for (auto* processor : { &live, &reference })
            set (*processor, ids::globalBypassId, 1);
        CHECK (sameOutput (true));
        for (auto* processor : { &live, &reference })
            set (*processor, ids::globalBypassId, 0);
        for (int i = 0; i < 16; ++i) CHECK (sameOutput (true));
        CHECK (live.unityOn() == unity);
        CHECK (live.deltaOn() == delta);
        CHECK (live.readLoudness().seconds == before);
        CHECK (live.measuringMonitor());
        CHECK_FALSE (sameOutput (false));
    }
    // Releasing the controls starts a live fade. No tail of that fade may print.
    live.setUnity (false);
    live.setDelta (false);
    CHECK (sameOutput (true));
    for (int i = 0; i < 30; ++i) CHECK (sameOutput (true));
    CHECK (sameOutput (false));
    CHECK (live.readLoudness().seconds > before);
}

TEST_CASE ("Programme settings flag tracks measured blocks only and survives Undo until Restart")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    constexpr int block = 480;
    processor.prepareToPlay (48000.0, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    const auto play = [&] {
        for (int b = 0; b < 50; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    buffer.setSample (ch, i, 0.1f * std::sin (0.13f * static_cast<float> (i)));
            processor.processBlock (buffer, midi);
        }
    };
    namespace ids = limiter1::parameters;
    play();
    set (processor, ids::targetId, 6);
    set (processor, ids::customTargetId, -18.5f);
    play();
    CHECK_FALSE (processor.settingsChangedDuringPass());
    processor.pauseLoudness (true);
    set (processor, ids::gainId, 4);
    play();
    CHECK_FALSE (processor.settingsChangedDuringPass());
    processor.pauseLoudness (false);
    play();
    CHECK (processor.settingsChangedDuringPass());
    set (processor, ids::gainId, 0);
    play();
    CHECK (processor.settingsChangedDuringPass());
    CHECK (processor.readLoudness().seconds > 1.9);
    processor.restartLoudness();
    CHECK_FALSE (processor.settingsChangedDuringPass());
    play();
    CHECK_FALSE (processor.settingsChangedDuringPass());
    set (processor, ids::truePeakId, 0);
    play();
    CHECK (processor.settingsChangedDuringPass());
}

TEST_CASE ("Programme history holds through monitoring and bypass and only draws fresh windows after restart")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    constexpr int block = 480;
    processor.prepareToPlay (48000.0, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    const auto play = [&] (int blocks, float amplitude, bool bypass = false) {
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    buffer.setSample (ch, i, amplitude * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * i / 48.0)));
            if (bypass) processor.processBlockBypassed (buffer, midi);
            else processor.processBlock (buffer, midi);
        }
    };
    play (310, 0.05f);
    const auto measured = processor.readLoudness();
    REQUIRE (measured.history.size() == 31);
    CHECK (measured.history[30].shortTerm == measured.shortTerm);
    // Changing a reference or switching views must not discard programme audio.
    set (processor, limiter1::parameters::targetId, 3.0f);
    processor.setMeterView (2);
    CHECK (processor.readLoudness().history.size() == 31);
    for (int mode : { 0, 1, 2, 3 })
    {
        processor.setUnity (mode == 0 || mode == 2);
        processor.setDelta (mode == 1 || mode == 2);
        play (30, 0.9f, mode == 3);
        CHECK (processor.loudnessPaused());
        const auto held = processor.readLoudness();
        CHECK (held.seconds == measured.seconds);
        REQUIRE (held.history.size() == measured.history.size());
        CHECK (held.history[30].shortTerm == measured.shortTerm);
    }
    play (50, 0.05f);
    CHECK_FALSE (processor.loudnessPaused());
    CHECK (processor.readLoudness().seconds > measured.seconds);
    processor.pauseLoudness (true);
    processor.restartLoudness();
    // Even a stopped host should show the reset before it sends the next block.
    CHECK (processor.readLoudness().truePeak == 0);
    CHECK (processor.readLoudness().seconds == 0);
    CHECK (processor.readLoudness().integrated == plugkit::loudness::silence);
    CHECK (processor.readLoudness().history.size() == 0);
    play (10, 0.8f);
    play (5, 0.01f); // Clear playback latency before measuring the quieter programme.
    CHECK (processor.readLoudness().history.size() == 0);
    processor.pauseLoudness (false);
    play (299, 0.01f);
    const auto partial = processor.readLoudness();
    REQUIRE (partial.history.size() == 29);
    CHECK (partial.history[28].shortTerm == plugkit::loudness::silence);
    play (1, 0.01f);
    const auto fresh = processor.readLoudness();
    CHECK (fresh.seconds == Catch::Approx (3.0));
    REQUIRE (fresh.history.size() == 30);
    CHECK (fresh.history[29].shortTerm == fresh.shortTerm);
    CHECK (fresh.shortTerm < measured.shortTerm - 8);
    set (processor, limiter1::parameters::globalBypassId, 1.0f);
    CHECK (processor.measuringMonitor());
    set (processor, limiter1::parameters::globalBypassId, 0.0f);

    processor.pauseLoudness (true);
    const auto factory = processor.session().presetLibrary().factoryPresets();
    REQUIRE_FALSE (factory.empty());
    REQUIRE (processor.session().loadPreset (factory.front().preset, factory.front().name));
    CHECK (processor.readLoudness().history.size() == 0);
    CHECK (processor.loudnessPaused());
}

TEST_CASE ("Final VU follows stereo output and clears on bypass")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    processor.prepareToPlay (48000.0, 480);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, 480);
    for (int b = 0; b < 100; ++b)
    {
        for (int i = 0; i < 480; ++i)
        {
            const float sine = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * i / 48.0));
            audio.setSample (0, i, 0.2f * sine);
            audio.setSample (1, i, 0.1f * sine);
        }
        processor.processBlock (audio, midi);
    }
    const auto levels = processor.vuLevels();
    CHECK (levels[0] == Catch::Approx (0.2).margin (0.002));
    CHECK (levels[1] == Catch::Approx (0.1).margin (0.002));
    processor.processBlockBypassed (audio, midi);
    CHECK (processor.vuLevels()[0] == 0.0f);
    CHECK (processor.vuLevels()[1] == 0.0f);
}
