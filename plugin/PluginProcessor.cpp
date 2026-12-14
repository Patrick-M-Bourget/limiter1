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
    loudnessProperty { "loudness" };
const juce::String advancedOpenText { "open" }, advancedClosedText { "closed" }, shownText { "shown" }, hiddenText { "hidden" };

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
struct FactoryPresetInfo
{
    const char* group;
    const char* name;
    const char* hint;
};
const std::vector<FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<FactoryPresetInfo> info {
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
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    std::map<juce::String, plugkit::ui::PresetLibrary::FactoryPresetData> files; // by file name, without the extension
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        const auto fileName = juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (fileExtension, false, false);
        files[fileName] = { fileName, data, size };
    }
    std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> presets;
    for (const auto& [group, name, hint] : factoryPresetInfo())
        if (const auto found = files.extract (juce::String (group) + dash + name))
            presets.push_back ({ name, found.mapped().data, found.mapped().size, group, hint });
    // Default, and any file the table doesn't name, in Factory itself.
    for (const auto& [fileName, data] : files)
        presets.push_back (data);
    return presets;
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
    loudness.prepare (sampleRate, channels);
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
    engine.process (main.getArrayOfWritePointers(), channels, samples);

    for (int ch = 0; ch < std::min (channels, static_cast<int> (outputLevels.size())); ++ch)
    {
        auto& tap = outputLevels[static_cast<std::size_t> (ch)];
        tap.setTruePeak (settings.truePeak);
        tap.process (main.getReadPointer (ch), samples);
    }
    loudness.process (main.getArrayOfReadPointers(), channels, samples);
    // The loudest Short-term reading, for Match, kept here so no reading the editor misses is lost.
    const double shortTerm = loudness.audioMeter().reading().shortTerm;
    if (loudestRestartAsked.exchange (false))
        loudestShortTerm.store (plugkit::loudness::silence);
    if (shortTerm > loudestShortTerm.load())
        loudestShortTerm.store (shortTerm);
}

plugkit::OutputLevel PluginProcessor::readOutputLevel (int channel)
{
    if (channel < 0 || channel >= static_cast<int> (outputLevels.size()))
        return {};
    return clipLights.note (channel, outputLevels[static_cast<std::size_t> (channel)].read());
}

plugkit::loudness::Reading PluginProcessor::readLoudness()
{
    if (const auto* latest = loudness.takeLatest())
        shownLoudness = *latest;
    return shownLoudness;
}

void PluginProcessor::restartLoudness()
{
    loudness.askReset();
    loudestRestartAsked.store (true);
}

double PluginProcessor::loudnessTargetLufs() const
{
    const auto target = heldSettings().target;
    return target == Target::off ? -std::numeric_limits<double>::infinity() : infoOf (target).lufs;
}

void PluginProcessor::match()
{
    const double target = loudnessTargetLufs();
    const double loudest = loudestShortTermLufs();
    if (! std::isfinite (target) || ! std::isfinite (loudest))
        return;
    auto* gain = parameters.getParameter (parameters::gainId);
    const auto& range = parameterRanges::gain;
    const double newGain = std::clamp (heldSettings().gainDb + target - loudest, range.low, range.high);
    sessionState.editHistory().setAsOneEdit ({ { gain, gain->convertTo0to1 (static_cast<float> (newGain)) } });
    restartLoudness();
}

void PluginProcessor::chooseStyle (Style style)
{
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
    state.setProperty (advancedProperty, advancedOpen() ? advancedOpenText : advancedClosedText, nullptr);
    state.setProperty (trayProperty, trayOpen() ? advancedOpenText : advancedClosedText, nullptr);
    state.setProperty (loudnessProperty, loudnessShown() ? shownText : hiddenText, nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    // A session saved without the editor's view, or by a host that dropped it, opens with the advanced row and the tray
    // closed and the loudness meter shown.
    sessionState.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
        setAdvancedOpen (state.getProperty (advancedProperty).toString() == advancedOpenText);
        state.removeProperty (advancedProperty, nullptr);
        setTrayOpen (state.getProperty (trayProperty).toString() == advancedOpenText);
        state.removeProperty (trayProperty, nullptr);
        setLoudnessShown (state.getProperty (loudnessProperty).toString() != hiddenText);
        state.removeProperty (loudnessProperty, nullptr);
    });
}

} // namespace limiter1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new limiter1::PluginProcessor();
}
