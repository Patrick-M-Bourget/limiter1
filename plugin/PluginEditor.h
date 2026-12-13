#pragma once

#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace limiter1
{

// The footer along the editor's bottom, laid out with staple::tokens::footer: Global Bypass at the far left, where a
// choice the plugin shows in its footer follows as a plugkit::ui::FooterSelector, then the Output readout, draggable as
// Output Gain, and the UI Scale menu at the right. It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::UiScaleMenu uiScale;
};

// limiter1's editor: plugkit's Editor Shell (the header, the Preset browser, A/B Compare, undo and redo, the UI Scale
// and the editor-wide keys) with the plugin's own body, empty for now, and its footer.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // The body's area: what the plugin's own controls fill.
    juce::Component& body() { return bodyComponent; }
    Footer& footer() { return footerComponent; }

protected:
    void layOutBody (juce::Rectangle<int> area) override;

private:
    juce::Component bodyComponent;
    Footer footerComponent;
};

} // namespace limiter1
