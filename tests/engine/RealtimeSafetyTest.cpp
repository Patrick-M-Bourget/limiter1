#include "limiter1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <plugkit/test/AllocationGuard.h>

#include <vector>

TEST_CASE ("Engine does not allocate while processing or taking new settings")
{
    constexpr int blockSize = 512;
    limiter1::Engine engine;
    engine.prepare (48000.0, blockSize, 2);
    std::vector<float> left (blockSize, 0.5f), right (blockSize, -0.5f);
    float* channels[] = { left.data(), right.data() };

    plugkit::test::AllocationGuard guard;
    for (int block = 0; block < 64; ++block)
    {
        // Every setting moving every block, and blocks of every length.
        limiter1::Settings settings;
        settings.gainDb = block % 13;
        settings.ceilingDb = -(block % 7);
        settings.style = static_cast<limiter1::Style> (block % 5);
        settings.truePeak = block % 2 == 0;
        settings.oversampling = static_cast<limiter1::Oversampling> (block % 4);
        settings.lookaheadMs = block % 6;
        settings.inflateEffectPercent = 10.0 * (block % 11);
        settings.clipDb = block % 7;
        settings.dither = static_cast<limiter1::DitherDepth> (block % 3);
        settings.noiseShaping = static_cast<limiter1::NoiseShaping> (block % 3);
        settings.dcFilter = block % 4 != 0;
        settings.output.gainDb = (block % 61) - 24.0;
        settings.output.pan = (block % 5 - 2) / 2.0;
        settings.output.panMode = static_cast<plugkit::PanMode> (block % 2);
        settings.output.phaseInvert = block % 6 == 2;
        settings.autoGain = block % 4 == 1;
        settings.globalBypass = block % 5 == 4;
        settings.unity = block % 9 == 1;
        settings.delta = block % 8 == 3;
        engine.setSettings (settings);
        engine.process (channels, 2, block % 3 == 0 ? blockSize : 1 + (block * 37) % blockSize);
        limiter1::LevelRecord records[64];
        engine.readLevels (records, 64);
    }

    REQUIRE (guard.allocations() == 0);
}
