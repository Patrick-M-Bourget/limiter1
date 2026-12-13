#pragma once

// limiter1's DSP Engine: plain C++, with no JUCE (tests/engine/NoJuce.cmake checks it). The Plugin Shell (plugin/) owns
// one, and feeds it its Settings and its audio on the audio thread, and tells the host its tail and its latency.
//
// A mastering limiter built from plugkit's pieces (the spec's Signal flow), in this order:
// - DC filter: plugkit's DcBlocker at 10 Hz, its on/off a crossfade (plugkit's Crossfade), so a switch never clicks.
// - The limiter: plugkit's TwoStageLimiter, which holds Gain, Inflate, Clip, the two stages, the true-peak catch,
//   Unity and Delta (plugkit/TwoStageLimiter.h).
// - The Output section: plugkit's OutputStage, eq1's: Output Gain plus Auto Gain, Output Pan in its Pan Mode and Phase
//   Invert. Auto Gain is plugkit's MeasuredAutoGain, the input as it arrived against the limiter's output, measured
//   while Global Bypass is off. Output Gain over 0 dB can take peaks over the Ceiling, which holds the limiter's output.
// - Dither: plugkit's Dither, the last stage that changes a sample; Off passes every sample bit for bit.
// - Global Bypass: a crossfade to the input as it arrived, delayed by the latency, so the switch lines up.
//
// The level history: one LevelRecord per 16-sample run (plugkit's run grid), for the editor's Peak History Graph and
// Gain Reduction meter. The limiter's input is recorded delayed by the latency, so it lines up sample for sample with
// the output and its Gain Reduction in the graph.
//
// Latency = the limiter's (Lookahead, Oversampling's filters and, with True Peak on, the catch's reserve).

#include "limiter1/Settings.h"

#include "plugkit/AudioBlock.h"
#include "plugkit/DelayLine.h"
#include "plugkit/Dither.h"
#include "plugkit/MeasuredAutoGain.h"
#include "plugkit/OnePole.h"
#include "plugkit/OutputLevel.h"
#include "plugkit/OutputStage.h"
#include "plugkit/RunGrid.h"
#include "plugkit/Smoother.h"
#include "plugkit/TapRing.h"
#include "plugkit/TwoStageLimiter.h"

#include <array>
#include <atomic>

namespace limiter1
{

using plugkit::AudioBlock;

// The levels of one completed run, in dB, the floor (plugkit::levelFloorDb) for silence. On mono the right channel's
// levels are the left's. Gain Reductions are 0 or more, exactly 0 with none.
struct LevelRecord
{
    // The limiter's input, after the DC filter and Gain, as a sample peak: what it is asked to hold under the Ceiling.
    double leftInputDb = plugkit::levelFloorDb, rightInputDb = plugkit::levelFloorDb;
    // The limiter's output, before the Output section and Dither, as a sample peak: what the Ceiling holds. Under
    // Delta, what
    // the limiter takes away.
    double leftOutputDb = plugkit::levelFloorDb, rightOutputDb = plugkit::levelFloorDb;
    // The most Gain Reduction in the run: both stages and the catch, and each stage alone.
    double gainReductionDb = 0.0;
    double transientDb = 0.0, releaseDb = 0.0;
};

class Engine
{
public:
    static constexpr int maxChannels = 2;
    static constexpr double dcFilterHz = 10.0;
    // How long the DC filter takes to fall under -120 dB once the input stops (plugkit's DcBlocker).
    static constexpr double dcFilterTailSeconds = 0.25;

    // Before the first block, and whenever the sample rate, the most samples a block holds, or the main channels (1 or
    // 2) change. Allocates whatever process() needs. Everything jumps to the current settings.
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    // The settings for the next block onward. Audio thread; allocates nothing.
    void setSettings (const Settings& settings);
    const Settings& settings() const { return current; }

    // How long the output rings on after the input stops, in seconds: the latency and Oversampling's filters' ringing
    // after it, at the lowest rate a host plays at, as the limiter plays out what it has delayed, and with the DC
    // filter on its fall to under -120 dB.
    static double tailSecondsFor (const Settings& settings);

    // How many samples the output lags the input by, with these settings at sampleRate: the limiter's. Global Bypass
    // plays the input delayed by the same. Any thread.
    static int latencySamplesFor (const Settings& settings, double sampleRate);

    // Plays block in place, a NaN or infinite input sample as silence. Audio thread; allocates nothing.
    void process (AudioBlock block);
    void process (float* const* audio, int numChannels, int numSamples) { process ({ audio, numChannels, numSamples }); }

    // The level history, to one reader thread (the editor's): copies up to maxRecords completed since the last read,
    // oldest first, and returns how many; skipLevels() drops what it holds; levelHistoryCapacity() is the most a read
    // returns at the rate last prepared. Lock-free, allocating nothing.
    int readLevels (LevelRecord* destination, int maxRecords) { return history.pop (destination, maxRecords); }
    void skipLevels() { history.skip(); }
    int levelHistoryCapacity() const { return history.capacity(); }

    // What Unity takes off now, in dB (0 or less), whether or not Unity is on. Audio thread.
    double unityOffsetDb() const { return limiter.unityOffsetDb(); }

    // Auto Gain's correction now, in dB: what the Output section adds to Output Gain while Auto Gain is on. Any thread.
    double autoGainDb() const { return autoGainNow.load (std::memory_order_relaxed); }

private:
    // Hands the current settings to every stage, at once with snap.
    void apply (bool snap);
    // Hands the Output section its settings and Auto Gain's correction.
    void applyOutput (bool snap);
    // A piece of at most a run, from the run grid's runPosition.
    void processPiece (AudioBlock piece);
    void endRun();

    Settings current;
    double sampleRate = 48000.0;
    int channels = 2;
    int runPosition = 0;

    plugkit::DcBlocker dcBlocker;
    plugkit::Smoother dcShare; // 0 plays the input as it is, 1 through the DC filter
    plugkit::dynamics::TwoStageLimiter limiter;
    plugkit::OutputStage output;
    plugkit::MeasuredAutoGain autoGain;
    std::atomic<double> autoGainNow { 0.0 };
    plugkit::Dither dither;
    plugkit::Smoother bypassShare; // 0 plays the limited output, 1 the delayed input
    plugkit::DelayLine bypassDelay;

    plugkit::DelayLine inputDelay; // the limiter's input, delayed by the latency, for the level history

    // A piece's buffers: the input kept for Global Bypass, and the limiter's input, delayed.
    std::array<std::array<float, plugkit::runSamples>, maxChannels> reference {}, limiterInput {};

    // The run in progress: its peaks, as linear amplitudes.
    std::array<float, maxChannels> runInputPeak {}, runOutputPeak {};
    plugkit::TapRing<LevelRecord, plugkit::runSamples> history;
};

} // namespace limiter1
