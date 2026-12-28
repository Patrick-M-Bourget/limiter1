// The tail and the latency the Engine reports, held against what it plays: under the Ceiling the output is the input
// delayed by exactly the latency, Global Bypass passes the input delayed by the same, and the output falls silent
// within the tail once the input stops, with Global Bypass on or off.

#include "Plain.h"
#include "limiter1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using limiter1::Oversampling;
using limiter1::Settings;
using limiter1::test::plain;

namespace
{

constexpr int blockSize = 512;

// Plays input through engine in blocks of blockSize, both channels the same, and returns the left channel.
std::vector<float> play (limiter1::Engine& engine, const std::vector<float>& input)
{
    std::vector<float> output (input.size());
    std::vector<float> left (blockSize), right (blockSize);
    for (std::size_t start = 0; start < input.size(); start += blockSize)
    {
        const auto length = std::min<std::size_t> (blockSize, input.size() - start);
        for (std::size_t i = 0; i < length; ++i)
            left[i] = right[i] = input[start + i];
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, static_cast<int> (length));
        for (std::size_t i = 0; i < length; ++i)
            output[start + i] = left[i];
    }
    return output;
}

// A deterministic noise-like signal in [-scale, scale].
std::vector<float> signal (std::size_t length, float scale = 0.5f)
{
    std::vector<float> samples (length);
    unsigned state = 12345u;
    for (auto& sample : samples)
    {
        state = state * 1664525u + 1013904223u;
        sample = 2.0f * scale * (static_cast<float> (state >> 8) / static_cast<float> (1u << 24) - 0.5f);
    }
    return samples;
}

// The layouts that set the latency: none, the defaults, and the longest.
Settings layout (int which)
{
    Settings settings;
    if (which == 0)
        return plain();
    if (which == 2)
    {
        settings.lookaheadMs = 5.0;
        settings.oversampling = Oversampling::x8;
    }
    settings.dcFilter = false;
    return settings;
}

} // namespace

TEST_CASE ("Under the Ceiling, the output is the input delayed by exactly the latency, bit for bit")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const int which = GENERATE (0, 1, 2);
    CAPTURE (sampleRate, which);
    const Settings settings = layout (which);
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto latency = static_cast<std::size_t> (limiter1::Engine::latencySamplesFor (settings, sampleRate));
    // Peaks at -12 dBFS, well under the -1 dB Ceiling.
    const auto input = signal (static_cast<std::size_t> (sampleRate / 4.0) + latency, 0.25f);
    const auto output = play (engine, input);
    for (std::size_t i = 0; i < latency; ++i)
        REQUIRE (output[i] == 0.0f);
    for (std::size_t i = latency; i < input.size(); ++i)
        REQUIRE (output[i] == input[i - latency]);
}

TEST_CASE ("Global Bypass passes the input delayed by exactly the Engine's latency")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const int which = GENERATE (0, 1, 2);
    CAPTURE (sampleRate, which);
    Settings settings = layout (which);
    settings.gainDb = 12.0;
    settings.dcFilter = true;
    settings.output.gainDb = -12.0;
    settings.dither = limiter1::DitherDepth::bits16;
    settings.globalBypass = true;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto latency = static_cast<std::size_t> (limiter1::Engine::latencySamplesFor (settings, sampleRate));
    const auto input = signal (static_cast<std::size_t> (sampleRate / 2.0) + latency);
    const auto output = play (engine, input);
    for (std::size_t i = latency; i < input.size(); ++i)
        REQUIRE (output[i] == input[i - latency]);
}

TEST_CASE ("The first Global Bypass fade sample uses the untrimmed input from before the switch")
{
    auto settings = layout (2);
    settings.inputPan = 1.0; // Mute the processed left channel. Only bypass can reproduce its impulse.
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);

    const auto latency = static_cast<std::size_t> (limiter1::Engine::latencySamplesFor (settings, 48000.0));
    REQUIRE (latency > 0);
    std::vector<float> input (2 * blockSize + latency + 3);
    input[input.size() - latency] = 0.25f;
    CHECK (play (engine, input).back() == 0.0f);

    settings.globalBypass = true;
    engine.setSettings (settings);
    const auto output = play (engine, std::vector<float> (2));
    CHECK (output.front() > 0.0f);
    CHECK (output.back() == 0.0f);
}

TEST_CASE ("The output falls silent within the Engine's tail once the input stops, with Global Bypass on or off")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const bool bypassed = GENERATE (false, true);
    const int which = GENERATE (0, 1, 2);
    const bool dcFilter = GENERATE (false, true);
    CAPTURE (sampleRate, bypassed, which, dcFilter);
    Settings settings = layout (which);
    settings.gainDb = 12.0;
    settings.dcFilter = dcFilter;
    settings.globalBypass = bypassed;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto stopsAt = static_cast<std::size_t> (sampleRate / 2.0);
    const auto silentFrom = stopsAt + static_cast<std::size_t> (std::ceil (limiter1::Engine::tailSecondsFor (settings) * sampleRate));
    auto input = signal (stopsAt);
    input.resize (silentFrom + static_cast<std::size_t> (sampleRate / 2.0));
    const auto output = play (engine, input);
    // The DC filter decays toward silence without reaching it: under -120 dBFS within its part of the tail.
    const float floor = dcFilter && ! bypassed ? 1.0e-6f : 0.0f;
    for (std::size_t i = silentFrom; i < output.size(); ++i)
        REQUIRE (std::abs (output[i]) <= floor);
}

TEST_CASE ("With no Lookahead, Oversampling Off and True Peak off there is no latency, and no tail without the DC filter")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    for (const bool bypassed : { false, true })
        for (const double gainDb : { 0.0, 12.0 })
        {
            Settings settings = plain();
            settings.gainDb = gainDb;
            settings.globalBypass = bypassed;
            CHECK (limiter1::Engine::tailSecondsFor (settings) == 0.0);
            CHECK (limiter1::Engine::latencySamplesFor (settings, sampleRate) == 0);
        }
}
