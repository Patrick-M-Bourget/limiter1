// The Factory Presets (presets/factory, the spec's Factory presets): Default, and eleven more in five groups by use,
// each listed by its name in its group (Factory/Group in the Preset browser), in the spec's order, with its Try note.
// Each loads and sets every host parameter it names to the value it holds, and every other one to its default, so
// loading one never leaves a setting behind; none holds Global Bypass. Each Preset's Style sets its own Attack and
// Release, and each plays loud music without its output passing its Ceiling.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <map>

using Catch::Matchers::WithinAbs;
namespace ids = limiter1::parameters;
using plugkit::test::Channels;

namespace
{

float plainValue (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getValue()); }
float plainDefault (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getDefaultValue()); }

// Each PARAM a Preset holds, by its ID.
std::map<juce::String, float> settingsOf (const juce::ValueTree& preset)
{
    std::map<juce::String, float> settings;
    for (const auto& child : preset)
        if (child.hasType ("PARAM"))
            settings[child.getProperty ("id").toString()] = static_cast<float> (child.getProperty ("value").toString().getDoubleValue());
    return settings;
}

// Moves every host parameter but Global Bypass off its default, so a load that leaves one alone shows.
void moveEverything (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() != ids::globalBypassId)
            ranged->setValueNotifyingHost (ranged->getDefaultValue() < 0.5f ? 0.9f : 0.1f);
}

const juce::StringArray groups { "Master", "Mix bus", "Drums", "Vocal", "Speech" };

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

// Plays input through a new processor with the Factory Preset named name loaded, in host blocks, and returns the
// output with the Ceiling it held.
struct Played
{
    Channels output;
    double ceilingDb;
    bool truePeak;
};
Played playPreset (const juce::String& name, const Channels& input)
{
    host::TemporaryProcessor processor;
    const auto factory = processor.session().presetLibrary().factoryPresets();
    const auto found = std::find_if (factory.begin(), factory.end(), [&name] (const auto& preset) { return preset.name == name; });
    REQUIRE (found != factory.end());
    REQUIRE (processor.session().loadPreset (found->preset, found->name));
    processor.prepareToPlay (sampleRate, blockSize);
    const int length = static_cast<int> (input[0].size());
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    Played played { Channels (2, std::vector<float> (static_cast<std::size_t> (length))), 0.0, false };
    for (int start = 0; start < length; start += blockSize)
    {
        const int n = std::min (blockSize, length - start);
        buffer.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            buffer.copyFrom (ch, 0, input[static_cast<std::size_t> (ch)].data() + start, n);
        processor.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            std::copy_n (buffer.getReadPointer (ch), n, played.output[static_cast<std::size_t> (ch)].data() + start);
    }
    const auto settings = processor.heldSettings();
    played.ceilingDb = settings.ceilingDb;
    played.truePeak = settings.truePeak;
    processor.releaseResources();
    return played;
}

} // namespace

TEST_CASE ("Default and eleven Factory Presets in five groups by use are bundled, in the spec's order, each with its Try note")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto& library = processor.session().presetLibrary();
    juce::StringArray listed;
    for (const auto& entry : library.listing())
        if (entry.folder.startsWith ("Factory"))
        {
            listed.add (entry.folder + ": " + entry.name);
            CAPTURE (entry.name);
            if (entry.name == "Default")
                CHECK (entry.hint.isEmpty());
            else
            {
                CHECK (entry.hint.startsWith ("Try: "));
                CHECK_FALSE (entry.hint.containsChar ('\n'));
            }
        }
    CHECK (listed
           == juce::StringArray ({ "Factory: Default",
                                   "Factory/Master: Streaming",
                                   "Factory/Master: Apple Music",
                                   "Factory/Master: Loud master",
                                   "Factory/Master: Club",
                                   "Factory/Master: CD",
                                   "Factory/Mix bus: Glue",
                                   "Factory/Mix bus: Peak catch",
                                   "Factory/Drums: Drum bus punch",
                                   "Factory/Vocal: Vocal peak catch",
                                   "Factory/Speech: Podcast",
                                   "Factory/Speech: Broadcast" }));

    juce::StringArray folders;
    for (const auto& folder : plugkit::ui::PresetLibrary::folders (library.listing()))
        folders.add (folder.path);
    juce::StringArray expected { "Factory" };
    for (const auto& group : groups)
        expected.add ("Factory/" + group);
    expected.add ("User");
    CHECK (folders == expected);
}

TEST_CASE ("Factory presets preserve utility trims, load stored settings and reset other processing parameters")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    REQUIRE (factory.size() == 12);
    for (const auto& preset : factory)
    {
        CAPTURE (preset.name);
        const auto held = settingsOf (preset.preset);
        CHECK (held.count (ids::globalBypassId) == 0);
        moveEverything (processor);
        std::map<juce::String, float> trims;
        for (const auto* id : { ids::inputGainId, ids::inputPanId, ids::outputGainId, ids::outputPanId, ids::phaseInvertId, ids::panModeId })
            trims[id] = plainValue (*processor.parameterState().getParameter (id));
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        for (auto* p : processor.getParameters())
        {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
            if (ranged == nullptr || ranged->getParameterID() == ids::globalBypassId)
                continue;
            CAPTURE (ranged->getParameterID());
            if (const auto trim = trims.find (ranged->getParameterID()); trim != trims.end())
            {
                CHECK_THAT (plainValue (*ranged), WithinAbs (trim->second, 1.0e-4));
                continue;
            }
            const auto it = held.find (ranged->getParameterID());
            CHECK_THAT (plainValue (*ranged), WithinAbs (it != held.end() ? it->second : plainDefault (*ranged), 1.0e-4));
        }
    }
}

TEST_CASE ("Each Factory Preset's Attack and Release are its Style's own, and each Target Preset has its Target")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const std::map<juce::String, limiter1::Target> targetOf {
        { "Streaming", limiter1::Target::streaming },   { "Apple Music", limiter1::Target::appleMusic },
        { "Loud master", limiter1::Target::loudMaster }, { "Club", limiter1::Target::loudMaster },
        { "Podcast", limiter1::Target::podcast },       { "Broadcast", limiter1::Target::broadcast },
    };
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        const auto settings = processor.heldSettings();
        const auto& style = plugkit::dynamics::settingsOf (settings.style);
        CHECK_THAT (settings.attackMs, WithinAbs (style.attackMs, 1.0e-4));
        CHECK_THAT (settings.releaseMs, WithinAbs (style.releaseMs, 1.0e-3));
        if (const auto it = targetOf.find (preset.name); it != targetOf.end())
            CHECK (settings.target == it->second);
        else if (preset.name != "Default")
            CHECK (settings.target == limiter1::Target::off);
    }
}

TEST_CASE ("Every Factory Preset plays loud music without its output passing its Ceiling")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    // Pink noise at -12 dB RMS with peaks near full scale: hot enough that every Preset's Gain drives it hard.
    const auto input = plugkit::test::pinkNoise (2, static_cast<int> (sampleRate * 2.0), -12.0);
    host::TemporaryProcessor listing;
    for (const auto& preset : listing.session().presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        const auto played = playPreset (preset.name, input);
        const double peakDb = juce::Decibels::gainToDecibels (played.truePeak ? plugkit::test::truePeak (played.output)
                                                                              : plugkit::test::samplePeak (played.output), -200.0);
        CAPTURE (peakDb, played.ceilingDb);
        // The true peak within the spec's 0.2 dB of the BS.1770 reference with True Peak on.
        CHECK (peakDb <= played.ceilingDb + (played.truePeak ? 0.2 : 1.0e-4));
        // And it is loud: within 6 dB of its Ceiling.
        CHECK (peakDb > played.ceilingDb - 6.0);
    }
}
