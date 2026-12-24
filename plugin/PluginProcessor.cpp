#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/NoSubnormals.h"
#include "plugkit/ui/LimiterFooter.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace limiter1
{

namespace
{

const juce::Identifier versionProperty { "version" }, advancedProperty { "advanced" }, trayProperty { "tray" },
    loudnessProperty { "loudness" }, vuProperty { "vu" }, vuReferenceProperty { "vuReferenceIndex" },
    momentaryProperty { "showMomentary" };
const juce::String openText { "open" }, closedText { "closed" }, shownText { "shown" }, hiddenText { "hidden" };

// Brings a saved state, or a Preset, from an older version up to stateVersion, one version at a time.
void migrate (juce::ValueTree& state)
{
    const int version = state.getProperty (versionProperty, 0);
    if (version < 1)
        state.setProperty (versionProperty, 1, nullptr);
    // 1 to 2: A/B Compare. The settings are side A's, B is a copy of them, and neither has a Loaded Preset.
    if (version < 2)
    {
        state.appendChild (plugkit::ui::ABCompare::initialState(), nullptr);
        state.setProperty (versionProperty, 2, nullptr);
    }
    if (version < 3)
    {
        // Unity is a listening mode. Never map a saved drive offset to it.
        const auto removeAutoGain = [] (juce::ValueTree snapshot) {
            for (int i = snapshot.getNumChildren(); --i >= 0;)
                if (const auto item = snapshot.getChild (i); item.hasType ("PARAM") && item.getProperty ("id").toString() == "auto_gain")
                    snapshot.removeChild (i, nullptr);
        };
        removeAutoGain (state);
        for (const auto& snapshot : state.getChildWithName (plugkit::ui::ABCompare::stateType))
            if (snapshot.hasType ("Side") || snapshot.hasType ("LoadedPreset"))
                removeAutoGain (snapshot);
        state.setProperty (versionProperty, 3, nullptr);
    }
}

// The Factory Presets the plugin bundles (presets/factory). Default is one file named Default; each other is named
// "Group – Name" and lists as Name in its group (Factory/Group in the Preset browser), the groups and their Presets in
// the spec's order by use, each with its one-line Try note, shown under the browser's list while it is highlighted.
const std::vector<plugkit::ui::PresetLibrary::FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<plugkit::ui::PresetLibrary::FactoryPresetInfo> info {
        { "Master", "Streaming", "Try: Play the full track and compare Integrated with the streaming target." },
        { "Master", "Apple Music", "Try: Masters for Apple Music's quieter target." },
        { "Master", "Loud master", "Try: Electronic and hip-hop masters that need density." },
        { "Master", "Club", "Try: Club tracks, keeping the kick's punch." },
        { "Master", "CD", "Try: 16-bit CD masters, with dither." },
        { "Mix bus", "Glue", "Try: The mix bus, holding it together without squashing." },
        { "Mix bus", "Peak catch", "Try: The last insert on a mix, catching stray peaks." },
        { "Drums", "Drum bus punch", "Try: A drum bus, louder with the hits kept." },
        { "Vocal", "Vocal peak catch", "Try: A lead vocal, after the compressor." },
        { "Speech", "Podcast", "Try: Measure the full episode and compare Integrated with the podcast target." },
        { "Speech", "Broadcast", "Try: TV and radio delivery to EBU R128." },
    };
    return info;
}

std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> factoryPresets (const juce::String& fileExtension)
{
    return plugkit::ui::PresetLibrary::bundledFactoryPresets (
        { FactoryPresets::namedResourceListSize, FactoryPresets::namedResourceList, FactoryPresets::originalFilenames, FactoryPresets::getNamedResource },
        fileExtension,
        factoryPresetInfo());
}

// A preset or restored session begins a fresh measurement with monitoring off.
plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder, std::function<void()> resetMonitoring)
{
    plugkit::ui::Session::Config config;
    config.productName = "limiter1";
    // The root type is the saved state's, limiter1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".limiter1preset";
    config.factoryPresets = factoryPresets (config.presetFileExtension);
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = [resetMonitoring = std::move (resetMonitoring)] (juce::ValueTree& state) {
        migrate (state);
        resetMonitoring();
    };
    config.window = PluginProcessor::window;
    config.compactWindow = PluginProcessor::compactWindow;
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}

} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor (plugkit::ui::UserSettings::defaultFile ("limiter1"), {}) {}

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "limiter1", parameters::createLayout()),
      sessionState (*this, parameters, sessionConfig (std::move (userSettingsFile), std::move (presetFolder), [this] {
                        setUnity (false);
                        setDelta (false);
                        restartLoudness();
                    }))
{
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    const int channels = getMainBusNumOutputChannels();
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, channels);
    for (auto& tap : outputLevels)
        tap.prepare (sampleRate);
    vu.prepare (sampleRate);
    vuOutput.store ({});
    loudness.prepare (sampleRate, channels);
    passStarted = false;
    mixedPass.store (false);
    monitorHold.store (false);
    publishedSincePrepare = false;
    latency.reportNow (Engine::latencySamplesFor (reader.read(), sampleRate));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono and stereo tracks, the same in and out.
    const auto& main = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet() == main && (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, false);
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, true);
}

void PluginProcessor::play (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    const plugkit::NoSubnormals noSubnormals;
    // Host Automation arrives on the audio thread, so the Settings are read here, once per block, and handed over
    // only when they differ from the last. The host's bypass rides along, as Global Bypass.
    auto settings = reader.read();
    settings.globalBypass = settings.globalBypass || hostBypassed;
    if (! publishedSincePrepare || settings.truePeak != publishedSettings.truePeak)
    {
        peakGeneration.fetch_add (1); // odd while switching
        for (auto& tap : outputLevels)
        {
            (void) tap.read();
            tap.setTruePeak (settings.truePeak);
        }
        // Even generation, with bit 1 identifying TP.
        const auto previous = peakGeneration.load();
        peakGeneration.store ((previous & ~3u) + 4u + (settings.truePeak ? 2u : 0u));
    }
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
        // A setting that changes the latency reaches the host from the message thread, a timer tick later.
        latency.post (Engine::latencySamplesFor (settings, getSampleRate()));
    }

    auto main = getBusBuffer (buffer, false, 0);
    const int channels = main.getNumChannels();
    const int samples = main.getNumSamples();
    const bool monitoring = engine.monitoring();
    monitorHold.store (monitoring);
    // A host can start a bounce mid-audition without preparing again. Mask
    // the final monitor mix immediately, including any residual crossfade.
    engine.process ({ main.getArrayOfWritePointers(), channels, samples }, ! isNonRealtime());

    for (int ch = 0; ch < std::min (channels, static_cast<int> (outputLevels.size())); ++ch)
    {
        auto& tap = outputLevels[static_cast<std::size_t> (ch)];
        tap.process (main.getReadPointer (ch), samples);
    }
    if (settings.globalBypass)
        vu.reset();
    else
        vu.process (main.getArrayOfReadPointers(), channels, samples);
    vuOutput.store (vu.levels(), std::memory_order_relaxed);
    vuFrame.fetch_add (1, std::memory_order_release);

    // Hold the programme and its history through monitor and bypass fades.
    const auto request = restartRequested.load();
    const bool restart = request != restartApplied.load();
    if (restart)
    {
        loudness.askReset();
        passStarted = false;
        mixedPass.store (false);
    }
    const bool held = monitoring || userPaused.load();
    if (! held && samples > 0 && ! mixedPass.load())
    {
        // Compare only blocks that actually enter the meter. Editing the
        // reference or briefly auditioning a signal is not a processing edit.
        auto processing = settings;
        processing.target = Target::off;
        processing.customTarget = 0;
        processing.globalBypass = processing.unity = processing.delta = false;
        if (! passStarted)
        {
            passSettings = processing;
            passStarted = true;
        }
        else if (processing != passSettings)
            mixedPass.store (true);
    }
    loudness.setPaused (held);
    loudness.process (main.getArrayOfReadPointers(), channels, samples);
    if (restart) restartApplied.store (request);
}

std::array<float, 2> PluginProcessor::vuLevels() const
{
    // Some hosts stop sending audio entirely on transport stop. Only the
    // message thread needs a clock. Leave time for a large callback interval.
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto frame = vuFrame.load (std::memory_order_acquire);
    if (frame != lastVuFrame)
    {
        lastVuFrame = frame;
        lastVuUpdateMs = now;
    }
    auto levels = vuOutput.load (std::memory_order_relaxed);
    const auto idleMs = now - lastVuUpdateMs - 150.0;
    if (idleMs > 0)
    {
        const float release = idleMs >= 500.0 ? 0.0f : static_cast<float> (std::exp (-idleMs / 65.0));
        for (float& level : levels) level *= release;
    }
    return levels;
}

void PluginProcessor::skipLevels()
{
    engine.skipLevels();
    for (auto& tap : outputLevels)
        (void) tap.read();
    meterPeaks.fill (plugkit::levelFloorDb);
    meterTP = heldSettings().truePeak;
}

int PluginProcessor::readLevels (LevelRecord* destination, int maxRecords)
{
    const auto generation = peakGeneration.load();
    const bool tp = heldSettings().truePeak;
    meterPeaks[0] = readOutputLevel (0).peakDb;
    meterPeaks[1] = outputLevelChannels() == 1 ? meterPeaks[0] : readOutputLevel (1).peakDb;
    if (generation != peakGeneration.load() || (generation & 1u) != 0 || ((generation & 2u) != 0) != tp)
        meterPeaks.fill (plugkit::levelFloorDb);
    meterTP = tp;
    return engine.readLevels (destination, maxRecords);
}

plugkit::OutputLevel PluginProcessor::readOutputLevel (int channel)
{
    if (channel < 0 || channel >= static_cast<int> (outputLevels.size()))
        return {};
    return clipLights.note (channel, outputLevels[static_cast<std::size_t> (channel)].read());
}

plugkit::loudness::Reading PluginProcessor::readLoudness()
{
    // A stopped host may not process the reset until playback resumes.
    if (restartRequested.load() != restartApplied.load())
    {
        shownLoudness.clearProgramme();
        return shownLoudness;
    }
    if (const auto* latest = loudness.takeLatest())
        shownLoudness = *latest;
    return shownLoudness;
}

void PluginProcessor::restartLoudness()
{
    restartRequested.fetch_add (1);
}

PluginProcessor::GainState PluginProcessor::loudnessGainState() const
{
    const auto settings = heldSettings();
    if (settings.gainDb <= parameterRanges::gain.low) return GainState::minimum;
    if (settings.gainDb >= parameterRanges::gain.high) return GainState::maximum;
    return GainState::adjustable;
}

double PluginProcessor::loudnessTargetLufs() const
{
    const auto settings = heldSettings();
    return plugkit::loudness::targetLufs (settings.target, settings.customTarget);
}

void PluginProcessor::chooseStyle (Style style)
{
    plugkit::ui::limiterFooter::chooseStyle (sessionState.editHistory(), *parameters.getParameter (parameters::styleId),
                                           *parameters.getParameter (parameters::attackId), *parameters.getParameter (parameters::releaseId),
                                           static_cast<int> (style));
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = sessionState.saved();
    state.setProperty (trayProperty, trayOpen() ? openText : closedText, nullptr);
    // Keep the old Loudness flag readable by earlier hosts. VU is an additional
    // choice when Loudness is hidden, independent of Full or Compact.
    const int selected = meterView();
    state.setProperty (loudnessProperty, selected == 2 ? shownText : hiddenText, nullptr);
    state.setProperty (vuProperty, selected == 1 ? shownText : hiddenText, nullptr);
    state.setProperty (vuReferenceProperty, vuReference(), nullptr);
    state.setProperty (momentaryProperty, showsMomentary(), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    // A session saved without the editor's view, or by a host that dropped it, opens with the tray closed and the
    // loudness meter shown. An older session's advanced row ("advanced") is gone with the row.
    sessionState.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
        state.removeProperty (advancedProperty, nullptr);
        setTrayOpen (state.getProperty (trayProperty).toString() == openText);
        state.removeProperty (trayProperty, nullptr);
        const bool loud = state.getProperty (loudnessProperty).toString() != hiddenText;
        const bool vuSelected = state.getProperty (vuProperty).toString() == shownText;
        setMeterView (loud ? 2 : vuSelected ? 1 : 0);
        setVuReference (static_cast<int> (state.getProperty (vuReferenceProperty, 2)));
        setShowMomentary (static_cast<bool> (state.getProperty (momentaryProperty, false)));
        state.removeProperty (momentaryProperty, nullptr);
        state.removeProperty (vuProperty, nullptr);
        state.removeProperty (vuReferenceProperty, nullptr);
        state.removeProperty (loudnessProperty, nullptr);
    });
    // A preset preserves a manual pause. A restored session starts measuring.
    pauseLoudness (false);
}

} // namespace limiter1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new limiter1::PluginProcessor();
}
