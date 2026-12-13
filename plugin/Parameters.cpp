#include "Parameters.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace limiter1::parameters
{

namespace
{

juce::NormalisableRange<float> linearRange (ParameterRange range) { return { static_cast<float> (range.low), static_cast<float> (range.high) }; }

// Even in log space, as times are heard: each doubling takes the same travel. The maths runs in double, so a value set
// by the host survives save and reload exactly.
juce::NormalisableRange<float> logRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 return static_cast<float> (start * std::pow (double { end } / start, double { normalised }));
             },
             [] (float start, float end, float value) {
                 return static_cast<float> (std::log (double { value } / start) / std::log (double { end } / start));
             },
             [] (float, float, float value) { return value; } };
}

// Attack, from 0 ms: even in the square root of the time, so the short attacks a limiter uses get most of the travel.
juce::NormalisableRange<float> squareRootRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 const double root = std::sqrt (double { start }) + normalised * (std::sqrt (double { end }) - std::sqrt (double { start }));
                 return static_cast<float> (root * root);
             },
             [] (float start, float end, float value) {
                 return static_cast<float> ((std::sqrt (double { value }) - std::sqrt (double { start }))
                                            / (std::sqrt (double { end }) - std::sqrt (double { start })));
             },
             [] (float, float, float value) { return value; } };
}

// Fixed-precision text, so value -> text -> value -> text round-trips.
juce::AudioParameterFloatAttributes withText (int decimals, const juce::String& label)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (label)
        .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// Clip's text: dB with one decimal, or "Off" at 0.
juce::AudioParameterFloatAttributes clipText()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("dB")
        .withStringFromValueFunction ([] (float value, int) { return value <= 0.0f ? juce::String ("Off") : juce::String (value, 1); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            return text.trim().equalsIgnoreCase ("off") ? 0.0f : text.getFloatValue();
        });
}

std::unique_ptr<juce::AudioParameterFloat> floatParameter (const char* id,
                                                           const juce::String& name,
                                                           juce::NormalisableRange<float> range,
                                                           double defaultValue,
                                                           juce::AudioParameterFloatAttributes attributes)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, std::move (range), static_cast<float> (defaultValue), std::move (attributes));
}

std::unique_ptr<juce::AudioParameterBool> onOff (const char* id, const juce::String& name, bool defaultValue, bool automatable = true)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue, juce::AudioParameterBoolAttributes().withAutomatable (automatable));
}

template <typename Choice, std::size_t count>
std::unique_ptr<juce::AudioParameterChoice> choiceParameter (const char* id,
                                                             const juce::String& name,
                                                             const std::array<Choice, count>& choices,
                                                             const char* (*nameOf) (Choice),
                                                             Choice defaultValue,
                                                             bool automatable = true)
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, names, static_cast<int> (defaultValue),
                                                         juce::AudioParameterChoiceAttributes().withAutomatable (automatable));
}

constexpr std::array styles { Style::transparent, Style::punchy, Style::dynamic, Style::loud, Style::safe };
constexpr std::array targetChoices { Target::streaming, Target::appleMusic, Target::podcast, Target::broadcast, Target::loudMaster, Target::off };
constexpr std::array oversamplings { Oversampling::x1, Oversampling::x2, Oversampling::x4, Oversampling::x8 };
constexpr std::array depths { DitherDepth::off, DitherDepth::bits16, DitherDepth::bits24 };
constexpr std::array shapings { NoiseShaping::flat, NoiseShaping::light, NoiseShaping::strong };

const char* targetName (Target target) { return infoOf (target).name; }

bool isOn (const std::atomic<float>* value) { return value->load() >= 0.5f; }

template <typename Choice, std::size_t count>
Choice choiceOf (const std::atomic<float>* value, const std::array<Choice, count>& choices)
{
    return choices[static_cast<std::size_t> (std::clamp (juce::roundToInt (value->load()), 0, static_cast<int> (count) - 1))];
}

double plainOf (const std::atomic<float>* value) { return static_cast<double> (value->load()); }

} // namespace

const char* styleName (Style style)
{
    switch (style)
    {
        case Style::transparent: return "Transparent";
        case Style::punchy: return "Punchy";
        case Style::dynamic: return "Dynamic";
        case Style::loud: return "Loud";
        case Style::safe: return "Safe";
    }
    return "";
}

const char* oversamplingName (Oversampling oversampling)
{
    switch (oversampling)
    {
        case Oversampling::x1: return "Off";
        case Oversampling::x2: return "2x";
        case Oversampling::x4: return "4x";
        case Oversampling::x8: return "8x";
    }
    return "";
}

const char* ditherName (DitherDepth depth)
{
    switch (depth)
    {
        case DitherDepth::off: return "Off";
        case DitherDepth::bits16: return "16 bit";
        case DitherDepth::bits24: return "24 bit";
    }
    return "";
}

const char* noiseShapingName (NoiseShaping shaping)
{
    switch (shaping)
    {
        case NoiseShaping::flat: return "Flat";
        case NoiseShaping::light: return "Light";
        case NoiseShaping::strong: return "Strong";
    }
    return "";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    const Settings defaults;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (floatParameter (gainId, "Gain", linearRange (ranges::gain), defaults.gainDb, withText (1, "dB")),
                floatParameter (ceilingId, "Ceiling", linearRange (ranges::ceiling), defaults.ceilingDb, withText (2, "dB")),
                choiceParameter (styleId, "Style", styles, styleName, defaults.style),
                choiceParameter (targetId, "Target", targetChoices, targetName, defaults.target),
                floatParameter (attackId, "Attack", squareRootRange (ranges::attack), defaults.attackMs, withText (2, "ms")),
                floatParameter (releaseId, "Release", logRange (ranges::release), defaults.releaseMs, withText (1, "ms")),
                onOff (autoReleaseId, "Auto Release", defaults.autoRelease),
                floatParameter (transientLinkId, "Transient Link", linearRange (ranges::link), defaults.transientLinkPercent, withText (1, "%")),
                floatParameter (releaseLinkId, "Release Link", linearRange (ranges::link), defaults.releaseLinkPercent, withText (1, "%")),
                onOff (truePeakId, "True Peak", defaults.truePeak, false),
                choiceParameter (oversamplingId, "Oversampling", oversamplings, oversamplingName, defaults.oversampling, false),
                floatParameter (lookaheadId, "Lookahead", linearRange (ranges::lookahead), defaults.lookaheadMs, withText (2, "ms").withAutomatable (false)),
                floatParameter (inflateEffectId, "Inflate Effect", linearRange (ranges::inflateEffect), defaults.inflateEffectPercent, withText (1, "%")),
                floatParameter (inflateCurveId, "Inflate Curve", linearRange (ranges::inflateCurve), defaults.inflateCurve, withText (1, {})),
                floatParameter (clipId, "Clip", linearRange (ranges::clip), defaults.clipDb, clipText()),
                choiceParameter (ditherId, "Dither", depths, ditherName, defaults.dither),
                choiceParameter (noiseShapingId, "Noise Shaping", shapings, noiseShapingName, defaults.noiseShaping),
                onOff (dcFilterId, "DC Filter", defaults.dcFilter),
                floatParameter (outputGainId, "Output Gain", linearRange (ranges::outputGain), defaults.outputGainDb, withText (2, "dB")),
                onOff (globalBypassId, "Global Bypass", false));
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
{
    const auto raw = [&parameters] (const char* id) { return parameters.getRawParameterValue (id); };
    gain = raw (gainId);
    ceiling = raw (ceilingId);
    style = raw (styleId);
    target = raw (targetId);
    attack = raw (attackId);
    release = raw (releaseId);
    autoRelease = raw (autoReleaseId);
    transientLink = raw (transientLinkId);
    releaseLink = raw (releaseLinkId);
    truePeak = raw (truePeakId);
    oversampling = raw (oversamplingId);
    lookahead = raw (lookaheadId);
    inflateEffect = raw (inflateEffectId);
    inflateCurve = raw (inflateCurveId);
    clip = raw (clipId);
    dither = raw (ditherId);
    noiseShaping = raw (noiseShapingId);
    dcFilter = raw (dcFilterId);
    outputGain = raw (outputGainId);
    globalBypass = raw (globalBypassId);
}

Settings SettingsReader::read() const
{
    return { .gainDb = plainOf (gain),
             .ceilingDb = plainOf (ceiling),
             .style = choiceOf (style, styles),
             .target = choiceOf (target, targetChoices),
             .attackMs = plainOf (attack),
             .releaseMs = plainOf (release),
             .autoRelease = isOn (autoRelease),
             .transientLinkPercent = plainOf (transientLink),
             .releaseLinkPercent = plainOf (releaseLink),
             .truePeak = isOn (truePeak),
             .oversampling = choiceOf (oversampling, oversamplings),
             .lookaheadMs = plainOf (lookahead),
             .inflateEffectPercent = plainOf (inflateEffect),
             .inflateCurve = plainOf (inflateCurve),
             .clipDb = plainOf (clip),
             .dither = choiceOf (dither, depths),
             .noiseShaping = choiceOf (noiseShaping, shapings),
             .dcFilter = isOn (dcFilter),
             .outputGainDb = plainOf (outputGain),
             .globalBypass = isOn (globalBypass),
             .unity = unity.load(),
             .delta = delta.load() };
}

} // namespace limiter1::parameters
