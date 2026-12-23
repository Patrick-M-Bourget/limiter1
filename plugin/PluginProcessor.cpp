#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/NoSubnormals.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <utility>
#include <vector>

namespace limiter1
{

namespace
{

const juce::Identifier versionProperty { "version" }, advancedProperty { "advanced" }, trayProperty { "tray" },
    loudnessProperty { "loudness" }, vuProperty { "vu" }, vuReferenceProperty { "vuReferenceIndex" };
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
}

// The Factory Presets the plugin bundles (presets/factory). Default is one file named Default; each other is named
// "Group – Name" and lists as Name in its group (Factory/Group in the Preset browser), the groups and their Presets in
// the spec's order by use, each with its one-line Try note, shown under the browser's list while it is highlighted.
const std::vector<plugkit::ui::PresetLibrary::FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<plugkit::ui::PresetLibrary::FactoryPresetInfo> info {
        { "Master", "Streaming", "Try: Releases for streaming; play the loudest part, then Match." },
        { "Master", "Apple Music", "Try: Masters for Apple Music's quieter target." },
        { "Master", "Loud master", "Try: Electronic and hip-hop masters that need density." },
        { "Master", "Club", "Try: Club tracks, keeping the kick's punch." },
        { "Master", "CD", "Try: 16-bit CD masters, with dither." },
        { "Mix bus", "Glue", "Try: The mix bus, holding it together without squashing." },
        { "Mix bus", "Peak catch", "Try: The last insert on a mix, catching stray peaks." },
        { "Drums", "Drum bus punch", "Try: A drum bus, louder with the hits kept." },
        { "Vocal", "Vocal peak catch", "Try: A lead vocal, after the compressor." },
        { "Speech", "Podcast", "Try: Podcast voices; play the loudest part, then Match." },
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

// listeningOff turns Unity and Delta off: a Preset always loads as it sounds, and a restored session too. Both run the
// migration, so it turns them off after it.
plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder, std::function<void()> listeningOff)
{
    plugkit::ui::Session::Config config;
    config.productName = "limiter1";
    // The root type is the saved state's, limiter1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".limiter1preset";
    config.factoryPresets = factoryPresets (config.presetFileExtension);
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = [listeningOff = std::move (listeningOff)] (juce::ValueTree& state) {
        migrate (state);
        listeningOff();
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
    monitorHold.store (false);
    loudestShortTerm.store (plugkit::loudness::silence);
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
    engine.process (main.getArrayOfWritePointers(), channels, samples);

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

    // Hold the programme (including Match) through monitor and bypass fades.
    const auto request = restartRequested.load();
    const bool restart = request != restartApplied.load();
    if (restart) loudness.askReset();
    loudness.setPaused (monitoring || userPaused.load());
    loudness.process (main.getArrayOfReadPointers(), channels, samples);
    // The meter sees every 100 ms step, even if one host callback spans several.
    loudestShortTerm.store (loudness.audioMeter().reading().loudestShortTerm);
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
    const bool waiting = restartRequested.load() != restartApplied.load();
    if (const auto* latest = loudness.takeLatest())
        shownLoudness = *latest;
    auto result = shownLoudness;
    if (waiting) result.clearProgramme();
    return result;
}

void PluginProcessor::restartLoudness()
{
    restartRequested.fetch_add (1);
}

double PluginProcessor::loudnessTargetLufs() const
{
    const auto target = heldSettings().target;
    return target == Target::off ? -std::numeric_limits<double>::infinity() : infoOf (target).lufs;
}

plugkit::ui::MatchPlan PluginProcessor::matchPlan() const
{
    if (measuringMonitor()) return { plugkit::ui::MatchPlan::State::monitoring };
    const auto settings = heldSettings();
    if (settings.autoGain) return { plugkit::ui::MatchPlan::State::compensated };
    if (settings.mix < 1.0) return { plugkit::ui::MatchPlan::State::parallel };
    const double loudest = loudestShortTermLufs();
    const auto& range = parameterRanges::gain;
    return plugkit::ui::planMatch (loudnessTargetLufs(), loudest, settings.gainDb, range.low, range.high);
}

bool PluginProcessor::match()
{
    const auto plan = matchPlan();
    if (plan.state != plugkit::ui::MatchPlan::State::ready) return false;
    auto* gain = parameters.getParameter (parameters::gainId);
    const auto next = gain->convertTo0to1 (static_cast<float> (plan.gainDb));
    if (juce::exactlyEqual (gain->getValue(), next)) return false;
    sessionState.editHistory().setAsOneEdit ({ { gain, next } });
    restartLoudness();
    return true;
}

void PluginProcessor::chooseStyle (Style style)
{
    // A checked menu item must not replace timing the user has since edited.
    if (heldSettings().style == style) return;
    const auto& own = plugkit::dynamics::settingsOf (style);
    const auto value = [this] (const char* id, double plain) {
        auto* parameter = parameters.getParameter (id);
        return plugkit::ui::NewValue { parameter, parameter->convertTo0to1 (static_cast<float> (plain)) };
    };
    sessionState.editHistory().setAsOneEdit ({ value (parameters::styleId, static_cast<double> (style)),
                                               value (parameters::attackId, own.attackMs),
                                               value (parameters::releaseId, own.releaseMs) });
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
        state.removeProperty (vuProperty, nullptr);
        state.removeProperty (vuReferenceProperty, nullptr);
        state.removeProperty (loudnessProperty, nullptr);
    });
    // Hosts can restore a different session into an already playing instance.
    // Neither the old programme nor its manual pause belongs to that session.
    restartLoudness();
    pauseLoudness (false);
}

} // namespace limiter1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new limiter1::PluginProcessor();
}
