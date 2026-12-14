#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterAdvanced.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace limiter1
{

// The footer along the editor's bottom, laid out with staple::tokens::footer as every plugin's is: Global Bypass at the
// far left, then the Style and Target dropdowns ("Style: Transparent", "Target: Streaming −14"), as every plugin's mode
// and type choices are; at the right the Advanced toggle, which opens the body's advanced row, the Output readout,
// draggable as Output Gain, which opens eq1's output popover (plugkit-ui's OutputPopover: Output Gain, Pan Mode, Output
// Pan and Phase Invert), and the UI Scale menu. A Style picked here sets its own Attack and Release with it, as one undo
// step (PluginProcessor::chooseStyle). It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::FooterSelector& styleSelector() { return style; }
    plugkit::ui::FooterSelector& targetSelector() { return target; }
    plugkit::ui::FooterAdvanced& advancedToggle() { return advanced; }
    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::OutputPopover& outputPopover() { return popover; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }

    // A Target as its selector reads it: its name and its loudness ("Streaming −14"), or "Off".
    static juce::String targetText (Target target);

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::FooterSelector style, target;
    plugkit::ui::FooterAdvanced advanced;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::OutputPopover popover;
    plugkit::ui::UiScaleMenu uiScale;
};

// limiter1's editor: plugkit's Editor Shell (the header, the Preset browser, A/B Compare, undo and redo, the UI Scale
// and the editor-wide keys) with the plugin's own body (Body.h): its display, meters and controls, and its footer.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    Body& body() { return bodyComponent; }
    Footer& footer() { return footerComponent; }

protected:
    void layOutBody (juce::Rectangle<int> area) override;

private:
    // The level records the display and the Gain Reduction meter share, read once a tick.
    plugkit::ui::LevelHistory<LevelRecord> history;
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace limiter1
