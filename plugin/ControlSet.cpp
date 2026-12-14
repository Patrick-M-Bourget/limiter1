#include "ControlSet.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <limits>

namespace limiter1
{

namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using staple::LabelledKnob;

namespace
{
// A small knob's reading, in eq1's readout look (plugkit::ui::valueText).
juce::String readingOf (const juce::String& id, double plain)
{
    if (id == ids::inflateEffectId || id == ids::transientLinkId || id == ids::releaseLinkId)
        return valueText::percent (plain);
    if (id == ids::inflateCurveId)
        return valueText::signedDb (plain, { .decimals = 0, .unit = false });
    if (id == ids::clipId)
        return plain <= 0.0 ? juce::String ("Off") : valueText::signedDb (plain, { .plus = false });
    return valueText::time (plain);
}
} // namespace

class ControlSet::Cell final : public juce::Component
{
public:
    Cell (LabelledKnob& k, juce::Component* iconAbove, juce::Component* ringOver) : knob (k), above (iconAbove), ring (ringOver)
    {
        setInterceptsMouseClicks (false, true);
        for (auto* c : { static_cast<juce::Component*> (&knob), above, ring })
            if (c != nullptr)
                addAndMakeVisible (*c);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        if (above != nullptr)
        {
            above->setBounds (area.removeFromTop (autoIcon).withSizeKeepingCentre (autoIcon, autoIcon));
            area.removeFromTop (autoGap);
        }
        // The knob at the cell's foot, so every cell's names line up whatever is above it.
        knob.setBounds (area.withTrimmedTop (std::max (0, area.getHeight() - knob.idealHeight())));
        // The ring lies over the knob's dial, which draws its lane; the ring itself is the keyboard's and the screen
        // reader's element for it.
        if (ring != nullptr)
            ring->setBounds (getLocalArea (&knob.knob(), knob.knob().getLocalBounds()));
    }

private:
    LabelledKnob& knob;
    juce::Component *above, *ring;
};

ControlSet::ControlSet (PluginProcessor& p, bool withClip) : processor (p)
{
    // What each does shows in the help strip (staple::setHelp).
    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead", "How far ahead it sees a peak coming");
    attackKnob = &addKnob (ids::attackId, "Attack", "How fast it grabs a peak");
    releaseKnob = &addKnob (ids::releaseId, "Release", "How fast it lets go");
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transients", "How much the two channels share their fast limiting; the ring, their slow");
    effectKnob = &addKnob (ids::inflateEffectId, "Effect", "How full it sounds; the ring, where in level it adds it");
    if (withClip)
        clipKnob = &addKnob (ids::clipId, "Clip", "How much of the peaks it clips before it limits");

    // The multi-function knobs (Pat, Dec 14): Release Link on Transients' ring, filling from the start as a percent;
    // Inflate Curve on Effect's, from 12 o'clock either way. Each reads as its own parameter, "Release Link" so it isn't
    // taken for Timing's Release.
    releaseLinkOnRing = std::make_unique<staple::ParameterRing> (transientLinkKnob->knob(), parameter (ids::releaseLinkId));
    curveOnRing = std::make_unique<staple::ParameterRing> (effectKnob->knob(), parameter (ids::inflateCurveId), staple::ParameterRing::Fill::fromCentre);
    staple::setHelp (*releaseLinkOnRing, "How much the two channels share their slow limiting", "Release Link");
    staple::setHelp (*curveOnRing, "Where Inflate adds its fullness, low or high in level", "Inflate Curve");

    // Auto, an icon above Release's knob (Pat, Dec 14: a knob's toggles are icons above it).
    autoRelease.setClickingTogglesState (true);
    autoRelease.setLitColour (staple::tokens::colour::curveMain);
    staple::setHelp (autoRelease, "Release follows the music", "Auto Release");
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);

    const auto cell = [this] (LabelledKnob* knob, juce::Component* above = nullptr, juce::Component* ring = nullptr) {
        cells.push_back (std::make_unique<Cell> (*knob, above, ring));
        return static_cast<juce::Component*> (cells.back().get());
    };
    const int ringCell = transientLinkKnob->knob().getIdealSize();
    std::vector<staple::ControlGroups::Group> groups { { "Timing", { cell (lookaheadKnob), cell (attackKnob), cell (releaseKnob, &autoRelease) } },
                                                       { "Channel Linking", { cell (transientLinkKnob, nullptr, releaseLinkOnRing.get()) }, ringCell },
                                                       { "Inflate", { cell (effectKnob, nullptr, curveOnRing.get()) }, ringCell } };
    if (clipKnob != nullptr)
        groups.push_back ({ "Clip", { cell (clipKnob) } });
    fit (std::numeric_limits<int>::max());
    rows.setGroups (std::move (groups));
}

ControlSet::~ControlSet() = default;

juce::RangedAudioParameter& ControlSet::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& ControlSet::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& help)
{
    // Its name under it; its reading in its Knob Readout; its help in the help strip.
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
                                                     [parameterId] (double plain) { return readingOf (parameterId, plain); }, help));
    return *knobs.back();
}

LabelledKnob* ControlSet::knob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return k.get();
    return nullptr;
}

std::vector<juce::Component*> ControlSet::tabOrder()
{
    std::vector<juce::Component*> order { &lookaheadKnob->knob(), &attackKnob->knob(), &autoRelease, &releaseKnob->knob(),
                                          &transientLinkKnob->knob(), releaseLinkOnRing.get(), &effectKnob->knob(), curveOnRing.get() };
    if (clipKnob != nullptr)
        order.push_back (&clipKnob->knob());
    return order;
}

void ControlSet::fit (int room)
{
    // As tall as Release with its icon, or a ringed knob, whichever is taller.
    const int height = std::max (lookaheadKnob->idealHeight() + autoIcon + autoGap, transientLinkKnob->idealHeight());
    int cell = cellWidth;
    rows.setCellSize (cell, height);
    while (cell > narrowestCell && rows.idealWidth() > room)
        rows.setCellSize (--cell, height);
}

} // namespace limiter1
