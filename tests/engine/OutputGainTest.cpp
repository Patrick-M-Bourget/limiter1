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

TEST_CASE ("Output Gain reaches +36 dB, eq1's range, after the limiter, and its bottom is silence")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (12.0));
    engine.prepare (48000.0, 512, 2);
    // Past the limiter: +12 dB lifts 0.25 to about 1.0, over the Ceiling the limiter held it under.
    CHECK_THAT (playQuarters (engine, 4), WithinRel (0.25f * std::pow (10.0f, 12.0f / 20.0f), 1.0e-5f));

    engine.setSettings (withOutputGain (-std::numeric_limits<double>::infinity()));
    CHECK (playQuarters (engine, 100) == 0.0f);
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

TEST_CASE ("Auto Gain brings the output back to the input's loudness, with Output Gain a trim on top")
{
    limiter1::Engine engine;
    auto settings = withOutputGain (0.0);
    // 12 dB of Gain on a sine well under the Ceiling: no limiting, only 12 dB louder.
    settings.gainDb = 12.0;
    settings.autoGain = true;
    engine.setSettings (settings);
    engine.prepare (48000.0, 480, 2);
    const float amplitude = 0.05f;
    CHECK_THAT (playSine (engine, 12.0, amplitude), WithinRel (amplitude, 0.06f));
    CHECK_THAT (engine.autoGainDb(), WithinAbs (-12.0, 0.5));

    settings.output.gainDb = -6.0;
    engine.setSettings (settings);
    CHECK_THAT (playSine (engine, 1.0, amplitude), WithinRel (amplitude * std::pow (10.0f, -6.0f / 20.0f), 0.06f));

    // Off, the correction no longer applies.
    settings.autoGain = false;
    settings.output.gainDb = 0.0;
    engine.setSettings (settings);
    CHECK_THAT (playSine (engine, 1.0, amplitude), WithinRel (amplitude * std::pow (10.0f, 12.0f / 20.0f), 0.01f));
}

TEST_CASE ("Output Gain glides to a new level, with no jump")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (0.0));
    engine.prepare (48000.0, 512, 1);
    engine.setSettings (withOutputGain (-24.0));
    std::vector<float> samples (512, 0.25f);
    float* channels[] = { samples.data() };
    engine.process (channels, 1, 512);
    CHECK (samples.front() > 0.24f);
    for (size_t i = 1; i < samples.size(); ++i)
        CHECK (samples[i] <= samples[i - 1]);
}

TEST_CASE ("Global Bypass plays the input at unity, whatever Output Gain is")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (-24.0, true));
    engine.prepare (48000.0, 512, 2);
    CHECK_THAT (playQuarters (engine, 1), WithinAbs (0.25f, 1.0e-7f));
}
