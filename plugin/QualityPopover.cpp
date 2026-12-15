#include "QualityPopover.h"

#include "Parameters.h"
#include "plugkit/ui/EditHistory.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <vector>

namespace limiter1
{

namespace
{
// Dither's codes: Off, then each depth with each Noise Shaping. Codes 1 and 2 are the widest texts, "16 bit (Strong)"
// and "24 bit (Strong)", as plugkit's ChoiceChip sizes its box by the texts of the parameter's own choices (Dither's
// three: codes 0 to 2).
struct DitherChoice
{
    DitherDepth depth;
    NoiseShaping shaping;
};
constexpr std::array<DitherChoice, 7> ditherChoices { { { DitherDepth::off, NoiseShaping::light },
                                                        { DitherDepth::bits16, NoiseShaping::strong },
                                                        { DitherDepth::bits24, NoiseShaping::strong },
                                                        { DitherDepth::bits16, NoiseShaping::flat },
                                                        { DitherDepth::bits16, NoiseShaping::light },
                                                        { DitherDepth::bits24, NoiseShaping::flat },
                                                        { DitherDepth::bits24, NoiseShaping::light } } };
// The menu's order: Off, 16 bit Flat, Light, Strong, then 24 bit the same.
constexpr std::array<int, 7> ditherMenuOrder { 0, 3, 4, 1, 5, 6, 2 };

const DitherChoice& ditherChoiceOf (int code) { return ditherChoices[static_cast<size_t> (std::clamp (code, 0, 6))]; }

float normalisedChoice (juce::RangedAudioParameter& parameter, int choice) { return parameter.convertTo0to1 (static_cast<float> (choice)); }

staple::ChoiceChip::Config ditherChip (PluginProcessor& processor)
{
    staple::ChoiceChip::Config config;
    config.offered = [] { return std::vector<int> (ditherMenuOrder.begin(), ditherMenuOrder.end()); };
    config.shown = [&processor] {
        const auto settings = processor.heldSettings();
        return QualityPopover::ditherCode (settings.dither, settings.noiseShaping);
    };
    config.text = config.item = [] (int code) { return QualityPopover::ditherText (code); };
    config.choose = [&processor] (int code) {
        const auto& choice = ditherChoiceOf (code);
        auto& state = processor.parameterState();
        auto& depth = *state.getParameter (parameters::ditherId);
        auto& shaping = *state.getParameter (parameters::noiseShapingId);
        // Off keeps the Noise Shaping it had, for the next time Dither goes on.
        std::vector<plugkit::ui::NewValue> values { { &depth, normalisedChoice (depth, static_cast<int> (choice.depth)) } };
        if (choice.depth != DitherDepth::off)
            values.push_back ({ &shaping, normalisedChoice (shaping, static_cast<int> (choice.shaping)) });
        processor.session().editHistory().setAsOneEdit (values);
    };
    // A step would write two parameters a step at a time; the menu picks.
    config.steps = false;
    return config;
}
} // namespace

int QualityPopover::ditherCode (DitherDepth depth, NoiseShaping shaping)
{
    if (depth == DitherDepth::off)
        return 0;
    for (size_t code = 1; code < ditherChoices.size(); ++code)
        if (ditherChoices[code].depth == depth && ditherChoices[code].shaping == shaping)
            return static_cast<int> (code);
    return 0;
}

juce::String QualityPopover::ditherText (int code)
{
    const auto& choice = ditherChoiceOf (code);
    if (choice.depth == DitherDepth::off)
        return "Off";
    const juce::String depth = choice.depth == DitherDepth::bits16 ? "16 bit" : "24 bit";
    const juce::String shaping = choice.shaping == NoiseShaping::flat ? "Flat" : choice.shaping == NoiseShaping::light ? "Light" : "Strong";
    return depth + " (" + shaping + ")";
}

QualityPopover::QualityPopover (PluginProcessor& p)
    : oversampling (*p.parameterState().getParameter (parameters::oversamplingId), p.session().editHistory(), "Oversampling"),
      dither (*p.parameterState().getParameter (parameters::ditherId), p.session().editHistory(), "Dither", ditherChip (p))
{
    setTitle ("Quality");
    for (auto* pill : { &truePeak, &dcFilter })
    {
        pill->setClickingTogglesState (true);
        pill->setTitle (pill->getName());
    }
    staple::setHelp (truePeak, "Also catches peaks between samples, which can clip after conversion; costs a little CPU.", "True Peak");
    staple::setHelp (oversampling, "Limits at a higher rate for cleaner peaks and less aliasing; higher costs more CPU.", "Oversampling");
    staple::setHelp (dither, "Adds quiet noise when you export to 16 or 24 bit, so fades stay smooth. Leave Off otherwise.", "Dither");
    staple::setHelp (dcFilter, "Removes any DC offset, which wastes headroom.", "DC Filter");
    truePeakAttachment = std::make_unique<juce::ButtonParameterAttachment> (*p.parameterState().getParameter (parameters::truePeakId), truePeak);
    dcFilterAttachment = std::make_unique<juce::ButtonParameterAttachment> (*p.parameterState().getParameter (parameters::dcFilterId), dcFilter);
    int order = 0;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &truePeak, &oversampling, &dither, &dcFilter })
    {
        addAndMakeVisible (*c);
        c->setExplicitFocusOrder (++order);
    }
    const int width = std::max ({ truePeak.idealWidth(), oversampling.getIdealWidth(), dither.getIdealWidth(), dcFilter.idealWidth() });
    const int rows = staple::PillButton::height * 2 + staple::tokens::footer::itemHeight * 2 + rowGap * 3;
    constexpr int edge = staple::tokens::popover::edge;
    setCardSize (width + 2 * (padding + edge), rows + 2 * (padding + edge));
    followProcessor();
}

QualityPopover::~QualityPopover() = default;

void QualityPopover::resized()
{
    constexpr int edge = staple::tokens::popover::edge;
    auto area = getCardBounds().reduced (edge + padding);
    const auto row = [&area] (juce::Component& c, int width, int height) {
        c.setBounds (area.removeFromTop (height).withWidth (std::min (area.getWidth(), width)));
        area.removeFromTop (rowGap);
    };
    row (truePeak, truePeak.idealWidth(), staple::PillButton::height);
    row (oversampling, oversampling.getIdealWidth(), staple::tokens::footer::itemHeight);
    row (dither, dither.getIdealWidth(), staple::tokens::footer::itemHeight);
    row (dcFilter, dcFilter.idealWidth(), staple::PillButton::height);
}

juce::String qualityText (const Settings& settings)
{
    juce::StringArray parts;
    if (settings.truePeak)
        parts.add ("TP");
    switch (settings.oversampling)
    {
        case Oversampling::x1: parts.add ("No OS"); break;
        case Oversampling::x2: parts.add ("2x"); break;
        case Oversampling::x4: parts.add ("4x"); break;
        case Oversampling::x8: parts.add ("8x"); break;
    }
    if (settings.dither != DitherDepth::off)
        parts.add (settings.dither == DitherDepth::bits16 ? "16 bit" : "24 bit");
    if (settings.dcFilter)
        parts.add ("DC");
    return parts.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 "));
}

} // namespace limiter1
