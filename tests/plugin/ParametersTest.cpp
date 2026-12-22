// limiter1's host parameters (the spec's Controls): every one the spec lists, each with its range and default; True
// Peak, Oversampling and Lookahead, which change the latency, can't be automated; and the Output section is plugkit's
// and eq1's, Output Gain -inf to +36 dB.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <map>

using Catch::Matchers::WithinAbs;
namespace ids = limiter1::parameters;

namespace
{

std::map<juce::String, juce::RangedAudioParameter*> parametersOf (juce::AudioProcessor& processor)
{
    std::map<juce::String, juce::RangedAudioParameter*> all;
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            all[ranged->getParameterID()] = ranged;
    return all;
}

} // namespace

TEST_CASE ("Every control the spec lists is a host parameter, with the spec's range and default")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto all = parametersOf (processor);
    struct Expected
    {
        const char* id;
        float low, high, fallback;
    };
    for (const auto& [id, low, high, fallback] : { Expected { ids::gainId, 0.0f, 24.0f, 0.0f },
                                                   Expected { ids::ceilingId, -12.0f, 0.0f, -1.0f },
                                                   Expected { ids::attackId, 0.0f, 10.0f, 2.0f },
                                                   Expected { ids::releaseId, 1.0f, 1000.0f, 200.0f },
                                                   Expected { ids::transientLinkId, 0.0f, 100.0f, 100.0f },
                                                   Expected { ids::releaseLinkId, 0.0f, 100.0f, 100.0f },
                                                   Expected { ids::lookaheadId, 0.0f, 5.0f, 1.0f },
                                                   Expected { ids::inflateEffectId, 0.0f, 100.0f, 0.0f },
                                                   Expected { ids::inflateCurveId, -50.0f, 50.0f, 0.0f },
                                                   Expected { ids::clipId, 0.0f, 6.0f, 0.0f },
                                                   Expected { ids::inputGainId, -24.0f, 24.0f, 0.0f },
                                                   Expected { ids::inputPanId, -100.0f, 100.0f, 0.0f },
                                                   Expected { ids::mixId, 0.0f, 100.0f, 100.0f },
                                                   Expected { ids::outputGainId, -80.0f, 36.0f, 0.0f },
                                                   Expected { ids::outputPanId, -100.0f, 100.0f, 0.0f } })
    {
        CAPTURE (id);
        const auto it = all.find (id);
        REQUIRE (it != all.end());
        const auto& range = it->second->getNormalisableRange();
        CHECK_THAT (range.start, WithinAbs (low, 1.0e-6));
        CHECK_THAT (range.end, WithinAbs (high, 1.0e-6));
        CHECK_THAT (it->second->convertFrom0to1 (it->second->getDefaultValue()), WithinAbs (fallback, 1.0e-4));
    }
    for (const auto* id : { ids::styleId, ids::targetId, ids::autoReleaseId, ids::truePeakId, ids::oversamplingId, ids::ditherId,
                            ids::noiseShapingId, ids::dcFilterId, ids::panModeId, ids::phaseInvertId,
                            ids::globalBypassId })
    {
        CAPTURE (id);
        CHECK (all.count (id) == 1);
    }
    CHECK (all.count (ids::autoGainId) == 1);
    const auto settings = processor.heldSettings();
    CHECK (settings.style == limiter1::Style::transparent);
    CHECK (settings.target == limiter1::Target::streaming);
    CHECK (settings.autoRelease);
    CHECK (settings.truePeak);
    CHECK (settings.oversampling == limiter1::Oversampling::x4);
    CHECK (settings.dither == limiter1::DitherDepth::off);
    CHECK (settings.noiseShaping == limiter1::NoiseShaping::light);
    CHECK (settings.dcFilter);
    CHECK_FALSE (settings.unity);
    CHECK_FALSE (settings.delta);
}

TEST_CASE ("True Peak, Oversampling and Lookahead change the latency, so they can't be automated; the rest can")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    for (const auto& [id, parameter] : parametersOf (processor))
    {
        CAPTURE (id);
        const bool changesLatency = id == ids::truePeakId || id == ids::oversamplingId || id == ids::lookaheadId;
        CHECK (parameter->isAutomatable() == ! changesLatency);
    }
}

TEST_CASE ("Every parameter's text reads back to its own value")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    for (const auto& [id, parameter] : parametersOf (processor))
        for (const float normalised : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
        {
            CAPTURE (id, normalised);
            const auto text = parameter->getText (normalised, 64);
            CHECK (parameter->getText (parameter->getValueForText (text), 64) == text);
        }
}

TEST_CASE ("Unity and Delta are not host parameters, start off and are not saved with the session")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    CHECK (parametersOf (saved).count ("unity") == 0);
    CHECK (parametersOf (saved).count ("delta") == 0);
    saved.setUnity (true);
    saved.setDelta (true);
    CHECK (saved.heldSettings().unity);
    CHECK (saved.heldSettings().delta);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    host::TemporaryProcessor restored;
    restored.setUnity (true);
    restored.setDelta (true);
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (restored.heldSettings().unity);
    CHECK_FALSE (restored.heldSettings().delta);
}
