#include "Parameters.h"

#include "plugkit/ui/ParameterTable.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace limiter1::parameters
{

namespace
{

namespace table = plugkit::ui::parameterTable;
using table::fixedText;
using table::linear;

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

// The names of choices, in their order, which sessions save by index.
template <typename Choice, std::size_t count>
juce::StringArray namesOf (const std::array<Choice, count>& choices, const char* (*nameOf) (Choice))
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return names;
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
    using table::Bool;
    using table::Choice;
    using table::Float;
    const Settings defaults;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    table::addTo (layout, {
        Float { gainId, "Gain", linear (ranges::gain), defaults.gainDb, fixedText (1, "dB") },
        Float { ceilingId, "Ceiling", linear (ranges::ceiling), defaults.ceilingDb, fixedText (2, "dB") },
        Choice { styleId, "Style", namesOf (styles, styleName), static_cast<int> (defaults.style) },
        Choice { targetId, "Target", namesOf (targetChoices, targetName), static_cast<int> (defaults.target) },
        // Attack from 0 ms: even in the square root of the time, so the short attacks a limiter uses get most of the travel.
        Float { attackId, "Attack", table::squareRoot (ranges::attack), defaults.attackMs, fixedText (2, "ms") },
        Float { releaseId, "Release", table::logarithmic (ranges::release), defaults.releaseMs, fixedText (1, "ms") },
        Bool { autoReleaseId, "Auto Release", defaults.autoRelease },
        Float { transientLinkId, "Transient Link", linear (ranges::link), defaults.transientLinkPercent, fixedText (1, "%") },
        Float { releaseLinkId, "Release Link", linear (ranges::link), defaults.releaseLinkPercent, fixedText (1, "%") },
        Bool { truePeakId, "True Peak", defaults.truePeak, false },
        Choice { oversamplingId, "Oversampling", namesOf (oversamplings, oversamplingName), static_cast<int> (defaults.oversampling), false },
        Float { lookaheadId, "Lookahead", linear (ranges::lookahead), defaults.lookaheadMs, fixedText (2, "ms").withAutomatable (false) },
        Float { inflateEffectId, "Inflate Effect", linear (ranges::inflateEffect), defaults.inflateEffectPercent, fixedText (1, "%") },
        Float { inflateCurveId, "Inflate Curve", linear (ranges::inflateCurve), defaults.inflateCurve, fixedText (1, {}) },
        Float { clipId, "Clip", linear (ranges::clip), defaults.clipDb, clipText() },
        Choice { ditherId, "Dither", namesOf (depths, ditherName), static_cast<int> (defaults.dither) },
        Choice { noiseShapingId, "Noise Shaping", namesOf (shapings, noiseShapingName), static_cast<int> (defaults.noiseShaping) },
        Bool { dcFilterId, "DC Filter", defaults.dcFilter },
    });
    plugkit::ui::addOutputParameters (layout, plugkit::ui::OutputParameterIds::withoutAutoGain());
    table::addTo (layout, { Bool { globalBypassId, "Global Bypass", false } });
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters) : output (parameters, plugkit::ui::OutputParameterIds::withoutAutoGain())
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
             .output = output.read(),
             .globalBypass = isOn (globalBypass),
             .unity = unity.load(),
             .delta = delta.load() };
}

} // namespace limiter1::parameters
