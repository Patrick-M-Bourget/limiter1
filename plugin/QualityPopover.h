#pragma once

#include "PluginProcessor.h"
#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/staple/controls/PillButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace limiter1
{

// The Quality popover the footer's Quality readout opens (plugkit-ui's FooterPopoverFrame, as eq1's output popover
// opens from its readout): the set-once options of the limiter's quality and finish, top to bottom, which is Tab's
// order too: True Peak Limiting as an on/off pill; the Oversampling dropdown (Off, 2x, 4x, 8x); Dither, one dropdown that
// sets Noise Shaping with it ("16 bit (Light)"), as one undo step; and the DC Filter pill. Each writes its host
// parameter, so it follows an undo, a Preset and a restored session.
class QualityPopover final : public plugkit::ui::FooterPopoverFrame
{
public:
    explicit QualityPopover (PluginProcessor& processor);
    ~QualityPopover() override;

    staple::PillButton& truePeakButton() { return truePeak; }
    plugkit::ui::FooterSelector& oversamplingSelector() { return oversampling; }
    plugkit::ui::FooterSelector& ditherSelector() { return dither; }
    staple::PillButton& dcFilterButton() { return dcFilter; }

    void resized() override;

    // The Dither dropdown's choices: Off, then 16 bit and 24 bit each with Flat, Light and Strong Noise Shaping, as one
    // code each, read as "16 bit (Light)".
    static int ditherCode (DitherDepth depth, NoiseShaping shaping);
    static juce::String ditherText (int code);

    static constexpr int padding = 14, rowGap = 10;

private:
    void followProcessor() override {}

    staple::PillButton truePeak { "True Peak" };
    std::unique_ptr<juce::ButtonParameterAttachment> truePeakAttachment;
    plugkit::ui::FooterSelector oversampling, dither;
    staple::PillButton dcFilter { "DC Filter" };
    std::unique_ptr<juce::ButtonParameterAttachment> dcFilterAttachment;
};

// The Quality readout's text: what the popover holds, as it plays ("TP · 4x · 16 bit · DC"; "TP" while True Peak
// Limiting is on, the Oversampling, "No OS" without it, Dither's depth while on, "DC" while the DC Filter is on).
juce::String qualityText (const Settings& settings);

} // namespace limiter1
