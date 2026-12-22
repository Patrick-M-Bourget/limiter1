#pragma once

// limiter1's host parameters: their IDs, which are permanent once released (hosts save sessions and automation by
// them), their layout, and the Engine's Settings read from them on the audio thread.
//
// True Peak, Oversampling and Lookahead change the latency, so they aren't automatable: a host would have to move every
// other track at each change. Unity and Delta are listening aids, held by no parameter and never saved.

#include "limiter1/Settings.h"

#include "plugkit/ui/OutputParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace limiter1::parameters
{

inline constexpr const char* gainId = "gain";
inline constexpr const char* ceilingId = "ceiling";
inline constexpr const char* styleId = "style";
inline constexpr const char* targetId = "target";
inline constexpr const char* attackId = "attack";
inline constexpr const char* releaseId = "release";
inline constexpr const char* autoReleaseId = "auto_release";
inline constexpr const char* transientLinkId = "transient_link";
inline constexpr const char* releaseLinkId = "release_link";
inline constexpr const char* truePeakId = "true_peak";
inline constexpr const char* oversamplingId = "oversampling";
inline constexpr const char* lookaheadId = "lookahead";
inline constexpr const char* inflateEffectId = "inflate_effect";
inline constexpr const char* inflateCurveId = "inflate_curve";
inline constexpr const char* clipId = "clip";
inline constexpr const char* ditherId = "dither";
inline constexpr const char* noiseShapingId = "noise_shaping";
inline constexpr const char* dcFilterId = "dc_filter";
// Existing output IDs keep their order. Input, Mix and Auto Gain are appended for host compatibility.
inline constexpr const char* outputGainId = "output_gain";
inline constexpr const char* outputPanId = "output_pan";
inline constexpr const char* panModeId = "pan_mode";
inline constexpr const char* phaseInvertId = "phase_invert";
// plugkit's: in no Preset or A/B side, and toggled by Cmd-B (plugkit/ui/PresetSettings.h).
inline constexpr const char* inputGainId = "input_gain";
inline constexpr const char* inputPanId = "input_pan";
inline constexpr const char* mixId = "mix";
inline constexpr const char* autoGainId = "auto_gain";
inline constexpr const char* globalBypassId = "global_bypass";

// The choices' names, in their stored order.
const char* styleName (Style style);
const char* oversamplingName (Oversampling oversampling);
const char* ditherName (DitherDepth depth);
const char* noiseShapingName (NoiseShaping shaping);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Reads the Engine's Settings from the host parameters: lock-free, so the audio thread reads it once per block. Unity
// and Delta are the editor's, set here from any thread.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);
    Settings read() const;

    void setUnity (bool on) { unity.store (on); }
    bool unityOn() const { return unity.load(); }
    void setDelta (bool on) { delta.store (on); }
    bool deltaOn() const { return delta.load(); }

private:
    std::atomic<float>*gain, *ceiling, *style, *target, *attack, *release, *autoRelease, *transientLink, *releaseLink, *truePeak,
        *oversampling, *lookahead, *inflateEffect, *inflateCurve, *clip, *dither, *noiseShaping, *dcFilter, *globalBypass;
    plugkit::ui::OutputParameterReader output;
    std::atomic<float>*inputGain, *inputPan, *mix;
    std::atomic<bool> unity { false }, delta { false };
};

} // namespace limiter1::parameters
