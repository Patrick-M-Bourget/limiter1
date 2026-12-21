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

// Both views keep Unity and Delta in the footer. Full also shows Display and the loudness toggle.
// Quality opens the processing settings. Output opens the shared gain, pan and polarity controls.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);

    plugkit::ui::FooterSelector& styleSelector() { return style; }
    plugkit::ui::FooterReadout& qualityReadout() { return quality; }
    plugkit::ui::QualityPopover& qualityPopover() { return qualityCard; }

    // The footer's pieces, left to right, which is Tab's order too.
    std::vector<juce::Component*> items();

private:
    bool tickItems (const Reading& reading) override;

    PluginProcessor& processor;
    plugkit::ui::FooterSelector style;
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
