#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/QualityPopover.h"
#include "plugkit/ui/FooterReadout.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/LevelHistory.h"
#include "plugkit/ui/PluginFooter.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace limiter1
{

// The footer keeps the product wording for oversampling Off ("No OS").
juce::String qualityText (const Settings& settings);

// The footer along the editor's bottom, laid out with staple::tokens::footer as every plugin's is, holding only the
// set-once options: Global Bypass at the far left, as in every plugin; at the right the Quality
// readout, which opens the Quality popover (True Peak Limiting, Oversampling, Dither with its Noise Shaping, DC Filter),
// the Output readout, draggable as Output Gain, which opens eq1's output popover (plugkit-ui's OutputPopover: Output
// Gain, Pan Mode, Output Pan and Phase Invert), plugkit's Full | Compact switch and the UI Scale menu. Tab goes left to
// right. Style moved onto the strip, over Timing.
// Unity and Delta stay on the display's top bar (Pat, Dec 14: the spec's ten items need about 1350 px, and the
// Compact view is 960). It reads the processor on the editor's tick.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);

    plugkit::ui::FooterReadout& qualityReadout() { return quality; }
    plugkit::ui::QualityPopover& qualityPopover() { return qualityCard; }

    // The footer's pieces, left to right, which is Tab's order too.
    std::vector<juce::Component*> items();

private:
    bool tickItems (const Reading& reading) override;

    PluginProcessor& processor;
    plugkit::ui::FooterReadout quality { "Quality", "Quality", "True Peak, Oversampling, Dither and DC Filter. Click to change them." };
    plugkit::ui::QualityPopover qualityCard;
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
