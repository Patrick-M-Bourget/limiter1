#include "Plain.h"
#include "limiter1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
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
    settings.outputGainDb = db;
    settings.globalBypass = bypassed;
    return settings;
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

TEST_CASE ("Output Gain only cuts: a level over 0 dB plays at 0 dB")
{
    limiter1::Engine engine;
    engine.setSettings (withOutputGain (12.0));
    engine.prepare (48000.0, 512, 2);
    CHECK (playQuarters (engine, 4) == 0.25f);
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
