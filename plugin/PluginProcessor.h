#pragma once

#include "Parameters.h"
#include "limiter1/Engine.h"
#include "plugkit/Loudness.h"
#include "plugkit/VuDetector.h"
#include "plugkit/OutputLevelTap.h"
#include "plugkit/ui/ClipLights.h"
#include "plugkit/ui/LatencyReporter.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/LoudnessMatch.h"
#include "plugkit/ui/LoudnessSource.h"
#include "plugkit/ui/OutputLevelSource.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/staple/Tokens.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace limiter1
{

// The Plugin Shell: the JUCE processor around the Engine. It turns the host parameters into Settings once a block, and
// saves, restores and edits them through its Session: Presets, A/B Compare and undo and redo. It tells the host the
// Engine's tail and latency for the settings it plays, and tells it again when a setting changes the latency. Not final: a test's
// processor derives from it only to keep its per-user settings and User Presets in a folder of its own.
//
// The editor reads its meters through it: the Output Meter the Output Level (the true peak while True Peak is on) and
// Clip Lights, the Peak History Graph and Gain Reduction meter the Engine's level history, and the Loudness Meter the
// output's loudness against the Target. It also holds Unity and Delta, which no Preset or session keeps.
class PluginProcessor : public juce::AudioProcessor,
                        public plugkit::ui::OutputLevelSource,
                        public plugkit::ui::LevelHistorySource<LevelRecord>,
                        public plugkit::ui::LoudnessSource
{
public:
    // As it ships: the per-user settings in UserSettings::defaultFile ("limiter1"), and User Presets in
    // Documents/limiter1/Presets.
    PluginProcessor();
    // With the per-user settings file and the User Preset folder given, so a test keeps both in a folder of its own.
    PluginProcessor (juce::File userSettingsFile, juce::File presetFolder);

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlock;
    // The host's own bypass: played as processBlock() plays, with Global Bypass forced on, so it glides in and out
    // click-free. The Global Bypass host parameter isn't written.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // The Engine's tail for the settings the host parameters hold. Hosts read it when they choose, often as playback
    // starts.
    double getTailLengthSeconds() const override { return Engine::tailSecondsFor (heldSettings()); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The version of the saved state's format, and of a Preset's. Restoring a session or loading a Preset brings an
    // older one up to it one version at a time. Bump it, and add a step to the migration, whenever the format changes.
    // Version 1 is the parameters' state with its version; version 2 adds A/B Compare.
    static constexpr int stateVersion = 2;
    // The window's logical size (as at 100% UI Scale), and its limits: at the minimum the header's groups fit.
    // Full view shares Comp1's medium default while retaining its own resize limits.
    static constexpr plugkit::ui::Session::Window window { { staple::tokens::layout::editorMediumWidth, staple::tokens::layout::editorMediumHeight },
                                                       { 960, 640 }, { 2560, 1600 } };
    // Compact keeps Gain beside the live display and vertical meters at one fixed size.
    static constexpr plugkit::ui::Session::Window compactWindow { { 960, 520 }, { 960, 520 }, { 960, 520 } };

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The session state the editor edits through: the undo history, A/B Compare and the Preset Library.
    plugkit::ui::Session& session() { return sessionState; }
    // The host parameters, which the editor's controls attach to.
    juce::AudioProcessorValueTreeState& parameterState() { return parameters; }
    // The Settings the host parameters hold, as the Plugin Shell hands them to the Engine. Any thread.
    Settings heldSettings() const { return reader.read(); }
    // Brings the latency the host has up to the Engine's for the settings last played. Message thread: a timer does it
    // every plugkit::ui::LatencyReporter::intervalMs, and a test calls it as the timer would.
    void reportLatency() { latency.report(); }

    // Unity and Delta, the graph's pills: held by no host parameter, so never saved, and off again when a Preset loads
    // or a session is restored. Any thread.
    void setUnity (bool on) { reader.setUnity (on); }
    bool unityOn() const { return reader.unityOn(); }
    void setDelta (bool on) { reader.setDelta (on); }
    bool deltaOn() const { return reader.deltaOn(); }

    // Match: sets Gain so the loudest Short-term loudness played since the loudness last restarted meets the Target,
    // as far as Gain reaches, and restarts the loudness, so the next reading is the new Gain's. An estimate: limiting
    // harder takes back some of what more Gain adds, so a second press after a while lands closer. Does nothing with
    // Target Off or before a Short-term reading. Message thread; one undo step.
    plugkit::ui::MatchPlan matchPlan() const;
    bool match(); // true only when Gain changed and measurement restarted
    // Picks a Style in the editor: writes the Style with its own Attack and Release (plugkit::dynamics::settingsOf) as
    // one undo step, so the Style's sound is what plays. A host or a Preset writing the Style parameter moves neither,
    // and Attack or Release moved after a pick keeps its value until a different Style is picked. Message thread.
    void chooseStyle (Style style);

    // The Full layout's Timing tray is session state, independent of presets, A/B and undo.
    bool trayOpen() const { return tray.load(); }
    void setTrayOpen (bool open) { tray.store (open); }

    // New instances start in Level. Sessions remember the display and 0 VU reference.
    // Sessions predating the view preference retain their original loudness panel.
    int meterView() const { return meterSelection.load(); }
    void setMeterView (int index) { meterSelection.store (index >= 0 && index <= 2 ? index : 0); }
    int vuReference() const { return vuCalibration.load(); }
    void setVuReference (int index) { vuCalibration.store (index >= 0 && index <= 4 ? index : 2); }
    bool loudnessShown() const { return meterView() == 2; }
    void setLoudnessShown (bool shown) { setMeterView (shown ? 2 : 0); }

    // The loudest Short-term loudness since the loudness last restarted, in LUFS (minus infinity before one). Any
    // thread.
    double loudestShortTermLufs() const
    {
        return restartRequested.load() != restartApplied.load() ? plugkit::loudness::silence : loudestShortTerm.load();
    }

    // The Output Meter's source, on the message thread: the main bus's channels.
    int outputLevelChannels() const override { return std::clamp (getMainBusNumOutputChannels(), 1, plugkit::ui::ClipLights::numChannels); }
    plugkit::OutputLevel readOutputLevel (int channel) override;
    bool isClipLit (int channel) const override { return clipLights.isLit (channel); }
    void clearClipLights() override { clipLights.clear(); }

    // Message thread. Stereo linear sine-peak equivalents after output processing.
    std::array<float, 2> vuLevels() const;

    // The level history's source, on the message thread.
    int readLevels (LevelRecord* destination, int maxRecords) override;
    void skipLevels() override;
    // One final-output snapshot per history tick, shared by Full and Compact.
    double meterPeakDb (int channel) const { return meterPeaks[static_cast<std::size_t> (channel)]; }
    bool meterTruePeak() const { return meterTP; }
    int levelHistoryCapacity() const override { return engine.levelHistoryCapacity(); }

    // The Loudness Meter's source, on the message thread.
    plugkit::loudness::Reading readLoudness() override;
    void restartLoudness() override;
    double loudnessTargetLufs() const override;
    // The Loudness Panel's pause: the Tap holds every reading until it goes on. Like Unity and Delta, never saved: a
    // restored session or a new instance measures. Any thread.
    bool canPauseLoudness() const override { return true; }
    void pauseLoudness (bool paused) override { userPaused.store (paused); }
    bool loudnessPaused() const override { return userPaused.load() || measuringMonitor(); }

private:
    void play (juce::AudioBuffer<float>& buffer, bool hostBypassed);
    bool measuringMonitor() const { return unityOn() || deltaOn() || monitorHold.load() || heldSettings().globalBypass; }

    juce::AudioProcessorValueTreeState parameters;
    parameters::SettingsReader reader { parameters };
    plugkit::ui::Session sessionState;
    Engine engine;
    // The Settings last handed to the Engine, on the audio thread only.
    Settings publishedSettings;
    bool publishedSincePrepare = false;
    // The Engine's latency, posted from the audio thread and given to the host on the message thread.
    plugkit::ui::LatencyReporter latency { *this };
    // The meters' feeds, from the audio thread to the editor's.
    std::array<plugkit::OutputLevelTap, plugkit::ui::ClipLights::numChannels> outputLevels;
    // Invalidate old sample peaks when TP switches. A reader overlapping a change
    // discards that mixed frame, leaving the new mode's subsequent peaks intact.
    std::atomic<unsigned> peakGeneration { 0 };
    std::array<double, 2> meterPeaks { plugkit::levelFloorDb, plugkit::levelFloorDb };
    bool meterTP = true;
    plugkit::VuDetector vu;
    std::atomic<std::array<float, 2>> vuOutput { std::array<float, 2> {} };
    static_assert (decltype (vuOutput)::is_always_lock_free);
    std::atomic<unsigned> vuFrame { 0 };
    mutable unsigned lastVuFrame = 0;
    mutable double lastVuUpdateMs = 0;
    plugkit::ui::ClipLights clipLights;
    plugkit::loudness::Tap loudness;
    plugkit::loudness::Reading shownLoudness;
    std::atomic<double> loudestShortTerm { plugkit::loudness::silence };
    // A second restart requested during an audio block must survive its completion.
    std::atomic<unsigned> restartRequested { 0 }, restartApplied { 0 };
    std::atomic<bool> userPaused { false }, monitorHold { false };
    std::atomic<bool> tray { false };
    std::atomic<int> meterSelection { 0 }, vuCalibration { 2 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace limiter1
