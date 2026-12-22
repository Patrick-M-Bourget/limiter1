#include "Plain.h"
#include "limiter1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using limiter1::test::plain;

namespace
{

// Plays blocks of a constant 0.25 (under the Ceiling) through engine and returns the last sample of the last block.
float playQuarters (limiter1::Engine& engine, int blocks, int blockSize = 512)
{
    std::vector<float> left, right;
    for (int block = 0; block < blocks; ++block)
    {
        left.assign (static_cast<size_t> (blockSize), 0.25f);
        right.assign (static_cast<size_t> (blockSize), 0.25f);
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, blockSize);
    }
    return left.back();
}

limiter1::Settings withOutputGain (double db, bool bypassed = false)
{
    limiter1::Settings settings = plain();
    settings.output.gainDb = db;
    settings.globalBypass = bypassed;
    return settings;
}

// Plays seconds of a 1 kHz sine of amplitude through engine, on both channels, and returns the last block's peak.
float playSine (limiter1::Engine& engine, double seconds, float amplitude, double sampleRate = 48000.0)
{
    constexpr int blockSize = 480;
    std::vector<float> left (blockSize), right (blockSize);
    float peak = 0.0f;
    long n = 0;
    for (int block = 0; block < static_cast<int> (seconds * sampleRate / blockSize); ++block)
    {
        for (int i = 0; i < blockSize; ++i, ++n)
            left[static_cast<size_t> (i)] = right[static_cast<size_t> (i)]
                = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (n) / sampleRate));
        float* channels[] = { left.data(), right.data() };
        engine.process (channels, 2, blockSize);
        peak = 0.0f;
        for (const float s : left)
            peak = std::max (peak, std::abs (s));
    }
    return peak;
}

} // namespace

TEST_CASE ("Output Gain starts at its level and settles at each new level")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (-6.0));
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playQuarters (engine, 1), WithinRel (0.25f * std::pow (10.0f, -6.0f / 20.0f), 1.0e-5f));

    engine.setSettings (withOutputGain (-18.0));
    // plugkit's glide time constant is 7 ms: 100 blocks of 512 at 48 kHz is over a second.
    CHECK_THAT (playQuarters (engine, 100), WithinRel (0.25f * std::pow (10.0f, -18.0f / 20.0f), 1.0e-5f));
}

TEST_CASE ("Output Gain reaches +36 dB, eq1's range, yet nothing passes the Ceiling, and its bottom is silence")
{
    limiter1::Engine engine;
    auto settings = withOutputGain (36.0);
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    // The Output section plays before the catch: +36 dB lifts 0.25 far over the Ceiling, which holds it.
    const float ceiling = static_cast<float> (std::pow (10.0, settings.ceilingDb / 20.0));
    const float held = playQuarters (engine, 4);
    CHECK (held <= ceiling);
    CHECK (held > ceiling * 0.9f);
    CHECK (playSine (engine, 1.0, 0.5f) <= ceiling);

    engine.setSettings (withOutputGain (-std::numeric_limits<double>::infinity()));
    CHECK (playQuarters (engine, 100) == 0.0f);
}

TEST_CASE ("With True Peak on, +36 dB of Output Gain still leaves the output at the Ceiling")
{
    limiter1::Engine engine;
    auto settings = withOutputGain (36.0);
    settings.truePeak = true;
    engine.setSettings (settings);
    engine.prepare (48000.0, 480, 2);
    const float ceiling = static_cast<float> (std::pow (10.0, settings.ceilingDb / 20.0));
    CHECK (playSine (engine, 1.0, 0.5f) <= ceiling);
}

TEST_CASE ("At 0 dB, centred and not inverted, the Output section passes the limiter's output bit for bit")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (0.0));
    engine.prepare (48000.0, 512, 2);
    CHECK (playQuarters (engine, 4) == 0.25f);
}

TEST_CASE ("Phase Invert flips the output, and Output Pan in L/R turns the far side down")
{
    limiter1::Engine engine;
    auto settings = withOutputGain (0.0);
    settings.output.phaseInvert = true;
    settings.output.pan = -1.0;
    engine.setSettings (settings);
    engine.prepare (48000.0, 512, 2);
    std::vector<float> left (512, 0.25f), right (512, 0.25f);
    float* channels[] = { left.data(), right.data() };
    engine.process (channels, 2, 512);
    CHECK (left.back() == -0.25f);
    CHECK (right.back() == 0.0f);
}

TEST_CASE ("Mix blends before the final catch and Auto Gain compensates drive independently of Unity")
{
    auto settings = plain();
    settings.inputGainDb = -6.020599913279624;
    settings.gainDb = 6.020599913279624;
    settings.inputPan = -1.0;
    const auto played = [&] {
        limiter1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 2);
        return playQuarters (engine, 20);
    };
    for (double mix : { 0.0, 0.5, 1.0 })
    {
        settings.mix = mix;
        settings.autoGain = false;
        CHECK_THAT (played(), WithinAbs (0.125 * (1.0 + mix), 1.0e-6));
        settings.autoGain = true;
        CHECK_THAT (played(), WithinAbs (0.125, 1.0e-6));
    }
    settings.mix = 0.0;
    settings.inputGainDb = 12.0;
    settings.ceilingDb = -6.0;
    CHECK (played() <= 0.502f);
    settings.globalBypass = true;
    CHECK_THAT (played(), WithinAbs (0.25, 1.0e-6));
}

TEST_CASE ("Parallel dry stays aligned through lookahead, oversampling and the true peak catch")
{
    for (double mix : { 0.0, 0.5, 1.0 })
    {
        limiter1::Settings settings;
        settings.mix = mix;
        settings.dcFilter = false;
        settings.lookaheadMs = 3.0;
        settings.truePeak = true;
        settings.oversampling = limiter1::Oversampling::x4;
        settings.inputPan = 1.0;
        limiter1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, 512, 2);
        std::vector<float> left (512), right (512);
        left[0] = right[0] = 0.125f;
        float* channels[] { left.data(), right.data() };
        engine.process (channels, 2, 512);
        const auto latency = static_cast<std::size_t> (limiter1::Engine::latencySamplesFor (settings, 48000.0));
        REQUIRE (latency < right.size());
        CHECK_THAT (right[latency], WithinAbs (0.125, 1.0e-6));
        right[latency] = 0.0f;
        CHECK (std::all_of (left.begin(), left.end(), [] (float x) { return std::abs (x) < 1.0e-6f; }));
        CHECK (std::all_of (right.begin(), right.end(), [] (float x) { return std::abs (x) < 1.0e-6f; }));
    }
}
