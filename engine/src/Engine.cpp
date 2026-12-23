#include "limiter1/Engine.h"

#include "plugkit/Crossfade.h"
#include "plugkit/Glide.h"
#include "plugkit/NoSubnormals.h"
#include "plugkit/NonFinite.h"
#include "plugkit/Oversampler.h"
#include "plugkit/Units.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace limiter1
{

namespace
{
// The lowest sample rate a host plays at, where the latency is longest in seconds.
constexpr double lowestSampleRate = 44100.0;

double toDb (float amplitude)
{
    const double db = plugkit::gainToDecibels (static_cast<double> (amplitude));
    return db > plugkit::levelFloorDb ? db : plugkit::levelFloorDb;
}

// A reduction as recorded: 0 or more, and exactly 0 under the limiter's own rest.
double reductionOf (double db) { return db > 0.0 ? db : 0.0; }
} // namespace

void Engine::prepare (double newSampleRate, int maximumBlockSize, int numChannels)
{
    sampleRate = newSampleRate;
    channels = std::clamp (numChannels, 1, maxChannels);
    runPosition = 0;

    const double glide = plugkit::glideTimeConstantSeconds * sampleRate;
    for (auto* smoother : { &dcShare, &bypassShare })
        smoother->configure (glide, 1.0e-6);

    inputStage.prepare (sampleRate, channels);
    dcBlocker.prepare (channels, sampleRate, dcFilterHz);
    limiter.prepare (sampleRate, channels, std::max (maximumBlockSize, plugkit::runSamples), current.limiter());
    dither.prepare (sampleRate, channels);

    const int mostLatency = plugkit::dynamics::TwoStageLimiter::latencySamples (
        sampleRate, Oversampling::x8, plugkit::dynamics::TwoStageLimiter::mostLookaheadMs, true);
    bypassDelay.prepare (channels, mostLatency);
    inputDelay.prepare (channels, mostLatency);

    runInputPeak = {};
    runOutputPeak = {};
    limiter.takeReduction();
    history.prepare (sampleRate);

    apply (true);
}

void Engine::setSettings (const Settings& settings)
{
    if (settings == current)
        return;
    current = settings;
    apply (false);
}

void Engine::apply (bool snap)
{
    using plugkit::dynamics::glideTo;
    glideTo (dcShare, current.dcFilter ? 1.0 : 0.0, snap);
    inputStage.setSettings ({ current.inputGainDb, current.inputPan }, snap);
    limiter.set (current.limiter(), snap);
    limiter.setOutput (current.output, 0.0, snap);
    dither.set (current.dither, current.noiseShaping);
    glideTo (bypassShare, current.globalBypass ? 1.0 : 0.0, snap);
}

double Engine::tailSecondsFor (const Settings& settings)
{
    // Past the latency, Oversampling's filters ring on for up to their own delay again.
    const int ringing = plugkit::oversampling::pairDelaySamples (plugkit::oversamplingInForce (settings.oversampling, lowestSampleRate));
    return (latencySamplesFor (settings, lowestSampleRate) + ringing) / lowestSampleRate + (settings.dcFilter ? dcFilterTailSeconds : 0.0);
}

int Engine::latencySamplesFor (const Settings& settings, double sampleRate)
{
    return plugkit::dynamics::TwoStageLimiter::latencySamples (sampleRate, settings.oversampling, settings.lookaheadMs, settings.truePeak);
}

void Engine::process (AudioBlock block, bool allowMonitoring)
{
    const plugkit::NoSubnormals noSubnormals;
    // A NaN or infinite input sample plays as silence, before anything reads it: once inside a filter's state or a
    // detector, one would make every sample after it NaN.
    plugkit::silenceNonFinite (block);
    const int count = std::min (block.numChannels, channels);
    for (int start = 0; start < block.numSamples;)
    {
        const int n = std::min (plugkit::runSamples - runPosition, block.numSamples - start);
        std::array<float*, maxChannels> pointers {};
        for (int ch = 0; ch < count; ++ch)
            pointers[static_cast<std::size_t> (ch)] = block.channels[ch] + start;
        processPiece ({ pointers.data(), count, n }, allowMonitoring);
        start += n;
    }
}

void Engine::processPiece (AudioBlock piece, bool allowMonitoring)
{
    const int n = piece.numSamples;
    // The reference Global Bypass plays: the input as it arrived, delayed by the latency.
    std::array<float*, maxChannels> referencePointers { reference[0].data(), reference[1].data() };
    const AudioBlock referenceBlock { referencePointers.data(), piece.numChannels, n };
    for (int ch = 0; ch < piece.numChannels; ++ch)
        std::copy (piece.channels[ch], piece.channels[ch] + n, referenceBlock.channels[ch]);
    bypassDelay.process ({ referenceBlock.channels, referenceBlock.numChannels, n }, referenceBlock, limiter.latencySamples());

    inputStage.process (piece);
    std::array<const float*, maxChannels> dryPointers { dry[0].data(), dry[1].data() };
    for (int ch = 0; ch < piece.numChannels; ++ch)
        std::copy_n (piece.channels[ch], n, dry[static_cast<std::size_t> (ch)].data());

    // The DC filter, crossfading in and out: it runs whether on or off, so it is settled when it comes in.
    for (int i = 0; i < n; ++i)
    {
        const double share = dcShare.next();
        for (int ch = 0; ch < piece.numChannels; ++ch)
        {
            float& sample = piece.channels[ch][i];
            const float filtered = dcBlocker.process (ch, sample);
            sample = static_cast<float> (sample + share * (static_cast<double> (filtered) - sample));
        }
    }

    // The limiter's input level, after Gain, delayed by the latency so it lines up with the output.
    std::array<float*, maxChannels> inputPointers { limiterInput[0].data(), limiterInput[1].data() };
    const AudioBlock inputBlock { inputPointers.data(), piece.numChannels, n };
    inputDelay.process ({ piece.channels, piece.numChannels, n }, inputBlock, limiter.latencySamples());
    const auto gain = static_cast<float> (plugkit::decibelsToGain (std::clamp (current.gainDb, parameterRanges::gain.low, parameterRanges::gain.high)));
    for (int ch = 0; ch < piece.numChannels; ++ch)
    {
        auto& peak = runInputPeak[static_cast<std::size_t> (ch)];
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (inputBlock.channels[ch][i]) * gain);
    }

    limiter.process (piece, dryPointers.data(), allowMonitoring);

    for (int ch = 0; ch < piece.numChannels; ++ch)
    {
        auto& peak = runOutputPeak[static_cast<std::size_t> (ch)];
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (piece.channels[ch][i]));
    }

    dither.process (piece.channels, piece.numChannels, n);
    plugkit::crossfade (bypassShare, piece, { referenceBlock.channels, referenceBlock.numChannels, n });

    runPosition += n;
    if (runPosition == plugkit::runSamples)
        endRun();
}

void Engine::endRun()
{
    runPosition = 0;

    const auto reduction = limiter.takeReduction();
    const int right = channels > 1 ? 1 : 0;
    const LevelRecord record { .leftInputDb = toDb (runInputPeak[0]),
                               .rightInputDb = toDb (runInputPeak[static_cast<std::size_t> (right)]),
                               .leftOutputDb = toDb (runOutputPeak[0]),
                               .rightOutputDb = toDb (runOutputPeak[static_cast<std::size_t> (right)]),
                               .gainReductionDb = reductionOf (reduction.totalDb),
                               .transientDb = reductionOf (reduction.transientDb),
                               .releaseDb = reductionOf (reduction.releaseDb) };
    history.push (record);
    runInputPeak = {};
    runOutputPeak = {};
}

} // namespace limiter1
