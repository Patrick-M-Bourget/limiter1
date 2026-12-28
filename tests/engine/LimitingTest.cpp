// What the limiter holds, and what the level history reports: the Ceiling on the sample peak (True Peak off) and on
// the true peak (True Peak on) after Gain, Inflate and Clip, Output Gain under it, mono as stereo, and one record per
// 16-sample run whose input lines up with its output.

#include "Plain.h"
#include "limiter1/Engine.h"

#include "plugkit/RunGrid.h"
#include "plugkit/TruePeak.h"
#include "plugkit/Units.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using Catch::Matchers::WithinAbs;
using limiter1::Oversampling;
using limiter1::Settings;

namespace
{

constexpr int blockSize = 480;

struct Played
{
    std::vector<float> left, right;
};

// Plays a stereo input through engine in blocks of blockSize.
Played play (limiter1::Engine& engine, const Played& input, int numChannels = 2)
{
    Played output = input;
    for (std::size_t start = 0; start < input.left.size(); start += blockSize)
    {
        const auto length = static_cast<int> (std::min<std::size_t> (blockSize, input.left.size() - start));
        float* channels[] = { output.left.data() + start, output.right.data() + start };
        engine.process (channels, numChannels, length);
    }
    return output;
}

// Drums over a bass line, peaking at about -6 dBFS before Gain: a loud master's kind of signal.
Played music (double sampleRate, double seconds)
{
    const auto length = static_cast<std::size_t> (sampleRate * seconds);
    Played signal { std::vector<float> (length), std::vector<float> (length) };
    unsigned state = 99u;
    for (std::size_t n = 0; n < length; ++n)
    {
        const double t = static_cast<double> (n) / sampleRate;
        const double beat = std::fmod (t, 0.25);
        state = state * 1664525u + 1013904223u;
        const double noise = static_cast<double> (state >> 8) / static_cast<double> (1u << 24) - 0.5;
        const double kick = std::exp (-beat * 30.0) * std::sin (2.0 * std::numbers::pi * 55.0 * beat);
        const double hat = noise * std::exp (-beat * 200.0);
        const double bass = 0.25 * std::sin (2.0 * std::numbers::pi * 82.0 * t);
        signal.left[n] = static_cast<float> (0.35 * kick + 0.2 * hat + bass);
        signal.right[n] = static_cast<float> (0.35 * kick - 0.2 * hat + 0.8 * bass);
    }
    return signal;
}

double samplePeakDb (const std::vector<float>& samples, std::size_t from)
{
    float peak = 0.0f;
    for (std::size_t i = from; i < samples.size(); ++i)
        peak = std::max (peak, std::abs (samples[i]));
    return plugkit::gainToDecibels (static_cast<double> (peak));
}

double truePeakDb (const Played& played, std::size_t from)
{
    plugkit::truepeak::Meter meter;
    meter.prepare (2);
    const float* channels[] = { played.left.data() + from, played.right.data() + from };
    meter.process (channels, 2, static_cast<int> (played.left.size() - from));
    return plugkit::gainToDecibels (meter.take());
}

} // namespace

TEST_CASE ("With True Peak off, no sample passes the Ceiling, at any Gain, Style and Oversampling")
{
    const double sampleRate = GENERATE (44100.0, 96000.0);
    const auto oversampling = GENERATE (Oversampling::x1, Oversampling::x4);
    const auto style = GENERATE (limiter1::Style::transparent, limiter1::Style::loud, limiter1::Style::safe);
    const double ceilingDb = GENERATE (-1.0, -6.0);
    CAPTURE (sampleRate, oversampling, style, ceilingDb);
    Settings settings;
    settings.gainDb = 12.0;
    settings.ceilingDb = ceilingDb;
    settings.style = style;
    settings.truePeak = false;
    settings.oversampling = oversampling;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto output = play (engine, music (sampleRate, 2.0));
    CHECK (samplePeakDb (output.left, 0) <= ceilingDb + 1.0e-4);
    CHECK (samplePeakDb (output.right, 0) <= ceilingDb + 1.0e-4);
    // And it limits: the peaks reach close to the Ceiling.
    CHECK (samplePeakDb (output.left, 0) > ceilingDb - 1.0);
}

TEST_CASE ("With True Peak on, the true peak stays at the Ceiling, with Inflate and Clip in")
{
    const double sampleRate = GENERATE (44100.0, 48000.0);
    const auto oversampling = GENERATE (Oversampling::x1, Oversampling::x4);
    CAPTURE (sampleRate, oversampling);
    Settings settings;
    settings.gainDb = 15.0;
    settings.ceilingDb = -1.0;
    settings.oversampling = oversampling;
    settings.inflateEffectPercent = 50.0;
    settings.clipDb = 2.0;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    const auto output = play (engine, music (sampleRate, 2.0));
    // The true-peak estimate's own error allows a few hundredths of a dB.
    CHECK (truePeakDb (output, 0) <= -1.0 + 0.05);
}

TEST_CASE ("Output Gain lowers the limited output, so the Ceiling still holds")
{
    Settings settings;
    settings.gainDb = 12.0;
    settings.truePeak = false;
    settings.output.gainDb = -6.0;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);
    const auto output = play (engine, music (48000.0, 1.0));
    CHECK (samplePeakDb (output.left, 0) <= -7.0 + 1.0e-4);
    CHECK (samplePeakDb (output.left, 0) > -8.0);
}

TEST_CASE ("Mono limits as stereo's left channel does")
{
    Settings settings;
    settings.gainDb = 12.0;
    limiter1::Engine mono, stereo;
    for (auto* engine : { &mono, &stereo })
        engine->setSettings (settings);
    mono.prepare (48000.0, blockSize, 1);
    stereo.prepare (48000.0, blockSize, 2);

    auto input = music (48000.0, 1.0);
    input.right = input.left;
    const auto fromMono = play (mono, input, 1);
    const auto fromStereo = play (stereo, input, 2);
    for (std::size_t i = 0; i < input.left.size(); ++i)
        REQUIRE_THAT (fromMono.left[i], WithinAbs (fromStereo.left[i], 1.0e-6));
}

TEST_CASE ("Delta plays what the limiter takes away: the input after Gain, less the output")
{
    Settings settings = limiter1::test::plain();
    settings.gainDb = 6.0;
    limiter1::Engine limited, delta;
    limited.setSettings (settings);
    settings.delta = true;
    delta.setSettings (settings);
    limited.prepare (48000.0, blockSize, 2);
    delta.prepare (48000.0, blockSize, 2);

    const auto input = music (48000.0, 1.0);
    const auto output = play (limited, input);
    const auto removed = play (delta, input);
    const float gain = static_cast<float> (plugkit::decibelsToGain (6.0));
    for (std::size_t i = 0; i < input.left.size(); ++i)
        REQUIRE_THAT (removed.left[i], WithinAbs (input.left[i] * gain - output.left[i], 1.0e-5));
}

TEST_CASE ("The level history holds one record per run, Gain Reduction where the limiter works and none where it doesn't")
{
    const double sampleRate = 48000.0;
    // Loud uses a fast main release. The final true-peak catch has its own 200 ms release.
    Settings settings;
    settings.gainDb = 12.0;
    settings.style = limiter1::Style::loud;
    settings.attackMs = plugkit::dynamics::settingsOf (settings.style).attackMs;
    settings.releaseMs = plugkit::dynamics::settingsOf (settings.style).releaseMs;
    settings.autoRelease = false;
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (sampleRate, blockSize, 2);

    std::vector<limiter1::LevelRecord> records;
    std::vector<limiter1::LevelRecord> read (static_cast<std::size_t> (engine.levelHistoryCapacity()));
    auto input = music (sampleRate, 5.0);
    // Keep the loud section at half a second, then let both release stages settle.
    const auto drop = static_cast<std::size_t> (sampleRate / 2);
    for (std::size_t i = drop; i < input.left.size(); ++i)
    {
        input.left[i] *= 0.01f;
        input.right[i] *= 0.01f;
    }
    for (std::size_t start = 0; start < input.left.size(); start += blockSize)
    {
        float* channels[] = { input.left.data() + start, input.right.data() + start };
        engine.process (channels, 2, blockSize);
        const int got = engine.readLevels (read.data(), static_cast<int> (read.size()));
        records.insert (records.end(), read.begin(), read.begin() + got);
    }
    CHECK (records.size() == input.left.size() / plugkit::runSamples);

    const auto loudRuns = drop / plugkit::runSamples;
    double loudestReduction = 0.0;
    for (std::size_t r = 0; r < loudRuns; ++r)
    {
        const auto& record = records[r];
        loudestReduction = std::max (loudestReduction, record.gainReductionDb);
        CHECK (record.leftOutputDb <= -1.0 + 0.05);
        CHECK (record.gainReductionDb >= std::max (record.transientDb, record.releaseDb));
    }
    CHECK (loudestReduction > 6.0);
    // After one second the residual is tiny. Require exact rest after four seconds (20 catch time constants).
    const auto runsPerSecond = static_cast<std::size_t> (sampleRate) / plugkit::runSamples;
    for (std::size_t r = loudRuns + runsPerSecond; r < records.size(); ++r)
    {
        const auto& record = records[r];
        CHECK (record.gainReductionDb >= 0.0);
        CHECK (record.gainReductionDb < 0.0001);
        if (r >= loudRuns + 4 * runsPerSecond)
            CHECK (record.gainReductionDb == 0.0);
        CHECK_THAT (record.leftOutputDb, WithinAbs (record.leftInputDb, 0.01));
        CHECK_THAT (record.rightOutputDb, WithinAbs (record.rightInputDb, 0.01));
    }
}

TEST_CASE ("Turning on Lookahead keeps the previously undelayed input in the level history")
{
    auto settings = limiter1::test::plain();
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);
    settings.lookaheadMs = 1.0;
    const int latency = limiter1::Engine::latencySamplesFor (settings, 48000.0);
    REQUIRE (latency > 0);
    REQUIRE (latency <= blockSize);

    Played input { std::vector<float> (blockSize), std::vector<float> (blockSize) };
    input.left[static_cast<std::size_t> (blockSize - latency)] = -0.25f;
    play (engine, input);
    engine.skipLevels();

    engine.setSettings (settings);
    play (engine, { std::vector<float> (plugkit::runSamples), std::vector<float> (plugkit::runSamples) });
    limiter1::LevelRecord record;
    REQUIRE (engine.readLevels (&record, 1) == 1);
    CHECK_THAT (record.leftInputDb, WithinAbs (plugkit::gainToDecibels (0.25), 1.0e-6));
    CHECK (record.rightInputDb == plugkit::levelFloorDb);
}

TEST_CASE ("The DC filter takes a DC offset away, and Off passes it")
{
    for (const bool on : { false, true })
    {
        Settings settings = limiter1::test::plain();
        settings.dcFilter = on;
        limiter1::Engine engine;
        engine.setSettings (settings);
        engine.prepare (48000.0, blockSize, 1);
        std::vector<float> samples (48000, 0.1f);
        for (std::size_t start = 0; start < samples.size(); start += blockSize)
        {
            float* channels[] = { samples.data() + start };
            engine.process (channels, 1, blockSize);
        }
        CHECK_THAT (samples.back(), WithinAbs (on ? 0.0f : 0.1f, 1.0e-6f));
    }
}

TEST_CASE ("Gain reduction reports the deepest simultaneous cut on one channel, including the output catch")
{
    auto settings = limiter1::test::plain();
    settings.attackMs = 0.5;
    settings.transientLinkPercent = 0.0;
    settings.releaseLinkPercent = 0.0;
    settings.output.gainDb = GENERATE (0.0, 4.5);
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);

    // A short overshoot on the left and a sustained peak on the right:
    // the fast and slow stages reach their maxima on different channels.
    Played input { std::vector<float> (plugkit::runSamples, 0.15f), std::vector<float> (plugkit::runSamples, 1.8f) };
    input.left.front() = 2.0f;
    const auto output = play (engine, input);
    double deepest = 0.0;
    for (std::size_t i = 0; i < input.left.size(); ++i)
    {
        const double ratio = std::max (static_cast<double> (input.left[i]) / output.left[i], static_cast<double> (input.right[i]) / output.right[i]);
        deepest = std::max (deepest, settings.output.gainDb + plugkit::gainToDecibels (ratio));
    }
    limiter1::LevelRecord record;
    REQUIRE (engine.readLevels (&record, 1) == 1);
    CHECK_THAT (record.gainReductionDb, WithinAbs (deepest, 0.0001));
    if (settings.output.gainDb == 0.0)
        CHECK (record.gainReductionDb < record.transientDb + record.releaseDb - 0.1);
}

TEST_CASE ("Gain reduction history aligns the oversampled stages with the delayed output")
{
    auto settings = limiter1::test::plain();
    settings.oversampling = GENERATE (Oversampling::x1, Oversampling::x2, Oversampling::x4, Oversampling::x8);
    settings.truePeak = GENERATE (false, true);
    settings.attackMs = 0.0;
    constexpr double rate = 48000.0;
    const int latency = limiter1::Engine::latencySamplesFor (settings, rate);
    const int expectedRun = 1 + latency / plugkit::runSamples;
    const int at = expectedRun * plugkit::runSamples + 4 - latency;
    CAPTURE (settings.oversampling, settings.truePeak, latency);
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (rate, blockSize, 1);
    std::vector<float> samples (static_cast<std::size_t> (expectedRun + 1) * plugkit::runSamples);
    samples[static_cast<std::size_t> (at)] = 1.3f;
    for (auto& sample : samples)
    {
        float* channels[] = { &sample };
        engine.process (channels, 1, 1);
    }
    for (int run = 0; run <= expectedRun; ++run)
    {
        limiter1::LevelRecord record;
        REQUIRE (engine.readLevels (&record, 1) == 1);
        if (run < expectedRun)
            CHECK (record.releaseDb == 0.0);
        else
        {
            CHECK (record.releaseDb > 1.0);
            CHECK (record.gainReductionDb >= record.releaseDb);
        }
    }
}

TEST_CASE ("Programme metering excludes monitor and bypass transitions all the way back to dry settings")
{
    const auto mode = GENERATE (&Settings::unity, &Settings::delta, &Settings::globalBypass);
    auto settings = limiter1::test::plain();
    limiter1::Engine engine;
    engine.setSettings (settings);
    engine.prepare (48000.0, blockSize, 2);
    REQUIRE_FALSE (engine.monitoring());
    settings.*mode = true;
    engine.setSettings (settings);
    CHECK (engine.monitoring());
    const auto input = music (48000.0, 0.5);
    play (engine, input);
    CHECK (engine.monitoring());
    settings.*mode = false;
    engine.setSettings (settings);
    CHECK (engine.monitoring());
    play (engine, input);
    CHECK_FALSE (engine.monitoring());
}
