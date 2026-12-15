#include "Strip.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace limiter1
{

namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
namespace refined = staple::tokens::knob::refined;
using staple::LabelledKnob;

namespace
{
struct Sizes
{
    float large, medium, small;
    int height;
};

Sizes sizesOf (Strip::Variant v)
{
    if (v == Strip::Variant::compact)
        return { refined::largeCompact, 80.0f, 52.0f, 232 };
    return { refined::large, refined::medium, refined::small, 184 };
}

// Where the controls sit, from the artboards (Full A at 1200 wide, Compact A at 960): Gain's and Ceiling's centres in
// from the edges (a share of the width, within limits), and the six knobs between as one cluster centred on the strip,
// their centres from Lookahead's (Lookahead, Attack, Release, Transients, Effect, Clip), with the hairline between Timing
// and the rest. On a narrower window the cluster's pitches close up, never so far that knobs touch.
struct Places
{
    float wheelShare, wheelMin, wheelMax;
    std::array<float, 6> offsets;
    float middleLine;
    float narrowest;
};

Places placesOf (Strip::Variant v)
{
    if (v == Strip::Variant::compact)
        return { 92 / 960.f, 70.0f, 92.0f, { 0, 98, 196, 322, 418, 504 }, 262, 0.9f };
    return { 100 / 1200.f, 76.0f, 112.0f, { 0, 112, 224, 368, 482, 590 }, 306, 0.86f };
}

// A small or medium knob's reading, in eq1's readout look (plugkit::ui::valueText).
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

juce::StringArray styleNames()
{
    juce::StringArray names;
    for (int i = 0; i <= static_cast<int> (Style::safe); ++i)
        names.add (ids::styleName (static_cast<Style> (i)));
    return names;
}
} // namespace

juce::String Strip::gainText (double db) { return valueText::signedDb (db); }

juce::String Strip::ceilingText (double db, bool truePeakOn)
{
    return valueText::signedDb (db, { .unit = false }) + (truePeakOn ? " dBTP" : " dBFS");
}

Strip::Strip (PluginProcessor& p, Variant v)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      variant (v),
      gainWheel (parameter (ids::gainId), "Gain", sizesOf (v).large, [] (double db) { return gainText (db); },
                 "How much louder it goes into the limiter. Alt-drag moves the Ceiling the other way, so the loudness stays level"),
      ceilingWheel (parameter (ids::ceilingId), "Ceiling", sizesOf (v).large,
                    [&p] (double db) { return ceilingText (db, p.heldSettings().truePeak); }, "The highest peak out")
{
    setName ("Strip");
    addAndMakeVisible (ground);
    const auto sizes = sizesOf (v);

    // Gain and Ceiling: the large tier, their caption and value in the face (plugkit#393).
    for (auto* wheel : { &gainWheel, &ceilingWheel })
    {
        wheel->setLook (staple::Knob::Look::refined);
        wheel->setFaceCaption (wheel->labelText());
        addAndMakeVisible (*wheel);
    }

    // Style over Timing (plugkit#394's look; picking one sets its own Attack and Release with it, as one undo step,
    // through the processor, so the selector drives the processor rather than the bare parameter).
    styleSelector.setChoices (styleNames());
    styleSelector.setCaption ("Style");
    styleSelector.setChoiceHelp ({ "Clean, for most material", "Lets the transients hit harder", "Keeps the most movement",
                                   "As loud as it goes", "Slow and gentle, for safety" });
    styleSelector.onChange = [this] (int index) { processor.chooseStyle (static_cast<Style> (index)); };
    addAndMakeVisible (styleSelector);

    lookaheadKnob = &addKnob (ids::lookaheadId, "Lookahead", sizes.medium, staple::Icon::lookahead, "How far ahead it sees a peak coming");
    attackKnob = &addKnob (ids::attackId, "Attack", sizes.medium, staple::Icon::attack, "How fast it grabs a peak");
    releaseKnob = &addKnob (ids::releaseId, "Release", sizes.medium, staple::Icon::release, "How fast it lets go");
    transientLinkKnob = &addKnob (ids::transientLinkId, "Transients", sizes.small, staple::Icon::transients,
                                  "How much the two channels share their fast limiting; the ring, their slow");
    effectKnob = &addKnob (ids::inflateEffectId, "Effect", sizes.small, staple::Icon::inflate,
                           "How full it sounds; the ring, where in level it adds it");
    clipKnob = &addKnob (ids::clipId, "Clip", sizes.small, staple::Icon::clip, "How much of the peaks it clips before it limits");

    // The multi-function knobs (Pat, Dec 14) on hairline rings: Release Link on Transients', Inflate Curve on Effect's.
    releaseLinkOnRing = std::make_unique<staple::ParameterRing> (transientLinkKnob->knob(), parameter (ids::releaseLinkId));
    curveOnRing = std::make_unique<staple::ParameterRing> (effectKnob->knob(), parameter (ids::inflateCurveId), staple::ParameterRing::Fill::fromCentre);
    for (auto* ring : { releaseLinkOnRing.get(), curveOnRing.get() })
    {
        ring->setStyle (staple::ParameterRing::Style::hairline);
        addAndMakeVisible (*ring);
    }
    staple::setHelp (*releaseLinkOnRing, "How much the two channels share their slow limiting", "Release Link");
    staple::setHelp (*curveOnRing, "Where Inflate adds its fullness, low or high in level", "Inflate Curve");

    // Auto, an icon above Release (Pat, Dec 14: a knob's toggles are icons above it).
    autoRelease.setClickingTogglesState (true);
    autoRelease.setLitColour (staple::tokens::colour::curveMain);
    staple::setHelp (autoRelease, "Release follows the music", "Auto Release");
    autoReleaseAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::autoReleaseId), autoRelease);
    addAndMakeVisible (autoRelease);

    // limiter1#28: Alt-drag Gain moves the Ceiling the other way, 1:1 in dB, as one undo step (plugkit#397).
    linkedDrag = std::make_unique<staple::LinkedDrag> (gainWheel.knob(), ceilingWheel.knob(), parameter (ids::ceilingId), 1.0);

    tick (0.0);
}

Strip::~Strip() = default;

juce::RangedAudioParameter& Strip::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Strip::addKnob (const juce::String& id, const juce::String& label, float diameter, staple::Icon glyph, const juce::String& help)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (id), label, diameter, [id] (double plain) { return readingOf (id, plain); }, help));
    auto& k = *knobs.back();
    k.setLook (staple::Knob::Look::refined, glyph);
    addAndMakeVisible (k);
    return k;
}

LabelledKnob* Strip::knob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return k.get();
    return nullptr;
}

std::vector<juce::Component*> Strip::tabOrder()
{
    return { &gainWheel.knob(), &styleSelector, &lookaheadKnob->knob(), &attackKnob->knob(), &autoRelease, &releaseKnob->knob(),
             &transientLinkKnob->knob(), releaseLinkOnRing.get(), &effectKnob->knob(), curveOnRing.get(), &clipKnob->knob(),
             &ceilingWheel.knob() };
}

int Strip::idealHeight() const { return sizesOf (variant).height; }

void Strip::tick (double)
{
    // Style follows the host, automation and a Preset; the Ceiling's face its unit as True Peak turns on or off.
    const auto settings = processor.heldSettings();
    if (const int style = static_cast<int> (settings.style); style != styleSelector.getCurrent())
        styleSelector.setCurrent (style);
    if (settings.truePeak != truePeakShown)
    {
        truePeakShown = settings.truePeak;
        ceilingWheel.repaint();
    }
}

void Strip::resized()
{
    const auto bounds = getLocalBounds();
    ground.setBounds (bounds);
    ground.setBulge (0.0f, 0.0f);
    const auto places = placesOf (variant);
    const auto sizes = sizesOf (variant);
    const float width = static_cast<float> (bounds.getWidth());
    const float wheelX = juce::jlimit (places.wheelMin, places.wheelMax, places.wheelShare * width);
    // The cluster's span from Lookahead's left edge to Clip's right, and the room between the wheels for it.
    const float left = -sizes.medium / 2.0f, right = places.offsets.back() + sizes.small / 2.0f;
    const float room = width - 2.0f * (wheelX + sizes.large / 2.0f + 16.0f);
    const float pitch = juce::jlimit (places.narrowest, 1.0f, room / (right - left));
    const float origin = width / 2.0f - pitch * (left + right) / 2.0f;
    std::array<int, 8> centres {};
    centres[0] = juce::roundToInt (wheelX);
    for (size_t i = 0; i < 6; ++i)
        centres[i + 1] = juce::roundToInt (origin + pitch * places.offsets[i]);
    centres[7] = juce::roundToInt (width - wheelX);
    const auto x = [&] (int i) { return centres[static_cast<size_t> (i)]; };
    // Hairlines halfway between Gain and the cluster, Release and Transients, and the cluster and Ceiling.
    lines = { juce::roundToInt ((wheelX + sizes.large / 2.0f + origin + pitch * left) / 2.0f),
              juce::roundToInt (origin + pitch * places.middleLine),
              juce::roundToInt ((origin + pitch * right + width - wheelX - sizes.large / 2.0f) / 2.0f) };

    // Every name on one baseline near the strip's foot; each control's top follows from its own name line.
    const int nameTop = bounds.getBottom() - bottomPad - LabelledKnob::labelHeight;
    const auto placeWheel = [&] (staple::Wheel& w, int cx) {
        const int wWidth = w.idealWidth(), wHeight = w.idealHeight();
        w.setBounds (cx - wWidth / 2, nameTop - w.labelTop(), wWidth, wHeight);
    };
    const auto placeKnob = [&] (LabelledKnob& k, int cx) {
        const int kWidth = std::max (k.knob().getIdealSize() + 24, 96);
        k.setBounds (cx - kWidth / 2, nameTop - k.labelTop(), kWidth, k.idealHeight());
    };
    placeWheel (gainWheel, x (0));
    placeWheel (ceilingWheel, x (7));
    const std::array<LabelledKnob*, 6> row { lookaheadKnob, attackKnob, releaseKnob, transientLinkKnob, effectKnob, clipKnob };
    for (size_t i = 0; i < row.size(); ++i)
        placeKnob (*row[i], x (static_cast<int> (i) + 1));

    // The rings lie over their knobs' dials.
    releaseLinkOnRing->setBounds (getLocalArea (&transientLinkKnob->knob(), transientLinkKnob->knob().getLocalBounds()));
    curveOnRing->setBounds (getLocalArea (&effectKnob->knob(), effectKnob->knob().getLocalBounds()));

    // Auto above Release; Style centred over Timing, at the strip's top.
    const auto releaseDial = getLocalArea (&releaseKnob->knob(), releaseKnob->knob().getLocalBounds());
    autoRelease.setBounds (juce::Rectangle<int> (autoIcon, autoIcon).withCentre ({ releaseDial.getCentreX(), releaseDial.getY() - autoGap - autoIcon / 2 }));
    const int styleWidth = juce::roundToInt (staple::tokens::tab::selectorWidth);
    styleSelector.setBounds (x (2) - styleWidth / 2, bounds.getY() + 4, styleWidth, styleSelector.idealHeight());
}

void Strip::paintOverChildren (juce::Graphics& g)
{
    // Over the strip's ground (a child, so this paints after it): hairlines between the groups, and the captions over Channel Linking and Inflate.
    const float top = 22.0f, bottom = static_cast<float> (getHeight() - bottomPad);
    g.setColour (staple::tokens::colour::structure.withAlpha (0.55f));
    for (int line : lines)
        g.fillRect (juce::Rectangle<float> (static_cast<float> (line), top, 1.0f, bottom - top));

    g.setFont (staple::capsLabelFont());
    g.setColour (staple::tokens::colour::text3);
    for (auto [knob, caption] : { std::pair { transientLinkKnob, "CHANNEL LINKING" }, std::pair { effectKnob, "INFLATE" } })
    {
        const auto dial = getLocalArea (&knob->knob(), knob->knob().getLocalBounds());
        const int y = dial.getY() - 10 - captionHeight;
        g.drawText (caption, juce::Rectangle<int> (dial.getCentreX() - 70, y, 140, captionHeight), juce::Justification::centred, false);
    }
}

} // namespace limiter1
