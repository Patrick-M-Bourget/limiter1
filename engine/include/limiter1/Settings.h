#pragma once

// What the Engine plays with: the settings the Plugin Shell reads from its host parameters once per block and hands to
// the audio thread. Plain C++, as the whole Engine is. Each control is the spec's (the limiter1 spec, Controls).

#include "plugkit/Dither.h"
#include "plugkit/OutputStage.h"
#include "plugkit/Oversampling.h"
#include "plugkit/TwoStageLimiter.h"

#include <array>
#include <cstddef>

namespace limiter1
{

// A parameter's range, in its own unit: the one place it is written, which the Plugin Shell's parameters and the
// Engine's tests read.
struct ParameterRange
{
    double low, high;
};

namespace parameterRanges
{
inline constexpr ParameterRange gain { 0.0, 24.0 };           // dB
inline constexpr ParameterRange ceiling { -12.0, 0.0 };       // dBTP with True Peak on, dBFS off
inline constexpr ParameterRange attack { 0.0, 10.0 };         // ms
inline constexpr ParameterRange release { 1.0, 1000.0 };      // ms
inline constexpr ParameterRange link { 0.0, 100.0 };          // %, Transient link and Release link
inline constexpr ParameterRange lookahead { 0.0, 5.0 };       // ms
inline constexpr ParameterRange inflateEffect { 0.0, 100.0 }; // %
inline constexpr ParameterRange inflateCurve { -50.0, 50.0 };
inline constexpr ParameterRange clip { 0.0, 6.0 }; // dB, 0 is off
} // namespace parameterRanges

using Style = plugkit::dynamics::LimiterStyle;
using Oversampling = plugkit::Oversampling;
using DitherDepth = plugkit::Dither::Depth;
using NoiseShaping = plugkit::Dither::Shaping;

// The loudness Target the Integrated reading is shown against, and Match aims Gain at. In this order, which never
// changes, so a session stores it. The Engine doesn't read it.
enum class Target
{
    streaming,
    appleMusic,
    podcast,
    broadcast,
    loudMaster,
    off,
};

struct TargetInfo
{
    const char* name;
    double lufs; // unused for Off
};

inline constexpr std::array<TargetInfo, 6> targets { {
    { "Streaming", -14.0 },
    { "Apple Music", -16.0 },
    { "Podcast", -16.0 },
    { "Broadcast", -23.0 },
    { "Loud master", -9.0 },
    { "Off", 0.0 },
} };

inline const TargetInfo& infoOf (Target target) { return targets[static_cast<std::size_t> (target)]; }

struct Settings
{
    // Front.
    double gainDb = 0.0;
    double ceilingDb = -1.0;
    Style style = Style::transparent;
    Target target = Target::streaming;
    // Limiting: Attack and Release start at the Style's, and a move of either stays until a Style is picked again.
    double attackMs = 2.0;
    double releaseMs = 200.0;
    bool autoRelease = true;
    double transientLinkPercent = 100.0;
    double releaseLinkPercent = 100.0;
    // Quality.
    bool truePeak = true;
    Oversampling oversampling = Oversampling::x4;
    double lookaheadMs = 1.0;
    // Character.
    double inflateEffectPercent = 0.0;
    double inflateCurve = 0.0;
    double clipDb = 0.0;
    // Finish.
    DitherDepth dither = DitherDepth::off;
    NoiseShaping noiseShaping = NoiseShaping::light;
    bool dcFilter = true;
    // The Output section, plugkit's and eq1's, last of all (plugkit's OutputStage): Output Gain (-infinity to +36 dB),
    // Output Pan, Pan Mode and Phase Invert. Output Gain over 0 dB, or a pan in M/S, can take peaks over the Ceiling:
    // the Ceiling holds what the limiter puts out, before the Output section.
    plugkit::OutputSettings output;
    // Auto Gain: the output brought back to the input's loudness, as plugkit's MeasuredAutoGain measures it, with
    // Output Gain a trim on top.
    bool autoGain = false;
    // Global Bypass, or the host's bypass: the input plays as it is, delayed by the latency so switching lines up.
    bool globalBypass = false;
    // The graph's pills, held by no host parameter and never saved.
    bool unity = false;
    bool delta = false;

    // The limiter's own settings.
    plugkit::dynamics::TwoStageSettings limiter() const
    {
        return { .gainDb = gainDb,
                 .ceilingDb = ceilingDb,
                 .style = style,
                 .attackMs = attackMs,
                 .releaseMs = releaseMs,
                 .autoRelease = autoRelease,
                 .transientLink = transientLinkPercent / 100.0,
                 .releaseLink = releaseLinkPercent / 100.0,
                 .truePeak = truePeak,
                 .oversampling = oversampling,
                 .lookaheadMs = lookaheadMs,
                 .inflateEffect = inflateEffectPercent / 100.0,
                 .inflateCurve = inflateCurve / 50.0,
                 .clipDb = clipDb,
                 .unity = unity,
                 .delta = delta };
    }

#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wfloat-equal" // exactly equal: settings that changed nothing are skipped
#endif
    bool operator== (const Settings&) const = default;
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif
};

} // namespace limiter1
