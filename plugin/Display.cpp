#include "Display.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace limiter1
{

namespace colour = staple::tokens::colour;
namespace valueText = plugkit::ui::valueText;
using staple::PillButton;

Display::Display (PluginProcessor& p, plugkit::ui::LevelHistory<LevelRecord>& history)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      peaks (history, &LevelRecord::leftOutputDb, &LevelRecord::rightOutputDb, &LevelRecord::leftInputDb, &LevelRecord::rightInputDb, p,
             *p.parameterState().getRawParameterValue (parameters::globalBypassId)),
      ceiling (*p.parameterState().getParameter (parameters::ceilingId))
{
    setName ("Display");
    addAndMakeVisible (peaks);
    addAndMakeVisible (ceiling);
    ceiling.setGraphTop (static_cast<float> (ceilingRoom));
    // One combined waveform (Pat, Dec 13, as Pro-L 2's): the louder channel rising from the bottom, what the limiter took
    // off hanging from the top with a tag on each half-second's deepest, and the Short-term loudness as an orange line,
    // with one Ceiling Line across it.
    peaks.setLayout (plugkit::ui::PeakHistoryGraph::Layout::combined);
    peaks.setLoudnessLine ([this] { return processor.readLoudness().shortTerm; });
    ceiling.setCombined (true);

    // Unity: hear the limiting at the level that went in. Delta: hear only what it takes away.
    // What each does shows in the help strip under the footer (staple::setHelp).
    for (auto [pill, help] : { std::pair { &unity, "Hear it at the level it went in, to judge the sound, not the loudness" },
                               std::pair { &delta, "Hear only what the limiter takes away" },
                               std::pair { &match, "Sets Gain so the loudness meets the Target" } })
    {
        pill->setCompact (std::nullopt);
        staple::setHelp (*pill, help, pill->getButtonText());
        addAndMakeVisible (*pill);
    }
    unity.setClickingTogglesState (true);
    delta.setClickingTogglesState (true);
    unity.setToggleState (processor.unityOn(), juce::dontSendNotification);
    delta.setToggleState (processor.deltaOn(), juce::dontSendNotification);
    unity.onClick = [this] { processor.setUnity (unity.getToggleState()); };
    delta.onClick = [this] {
        processor.setDelta (delta.getToggleState());
        peaks.setDelta (delta.getToggleState());
    };
    match.onClick = [this] { processor.match(); };

    // Tab, as the eye goes: the top bar left to right, then the Ceiling Line.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&unity), static_cast<juce::Component*> (&delta),
                                static_cast<juce::Component*> (&match), static_cast<juce::Component*> (&ceiling) })
        c->setExplicitFocusOrder (++order);
    setGainReduction (0.0);
    tick (0.0);
}

juce::String Display::stateTextFor (double gainReductionDb)
{
    if (! (gainReductionDb >= clearBelowDb))
        return "Clear";
    return valueText::signedDb (gainReductionDb, { .decimals = 1, .plus = false });
}

void Display::setGainReduction (double db)
{
    const auto text = stateTextFor (db);
    if (text == state)
        return;
    state = text;
    limiting = db >= clearBelowDb;
    repaint (topBar());
}

void Display::tick (double)
{
    // A load or a Preset turns Unity and Delta off (PluginProcessor's migrate): the pills follow.
    if (unity.getToggleState() != processor.unityOn())
        unity.setToggleState (processor.unityOn(), juce::dontSendNotification);
    if (delta.getToggleState() != processor.deltaOn())
        delta.setToggleState (processor.deltaOn(), juce::dontSendNotification);
    if (peaks.delta() != processor.deltaOn())
        peaks.setDelta (processor.deltaOn());
    if (const bool mono = processor.getMainBusNumOutputChannels() == 1; peaks.mono() != mono)
        peaks.setMono (mono);

    const auto settings = processor.heldSettings();
    const bool targeted = settings.target != Target::off;
    juce::String newLabel, newValue;
    if (targeted)
    {
        const double target = infoOf (settings.target).lufs;
        newLabel = juce::String::fromUTF8 ("Integrated \xc2\xb7 target ") + valueText::number (target);
        newValue = valueText::lufs (processor.readLoudness().integrated);
    }
    if (match.isVisible() != targeted)
    {
        match.setVisible (targeted);
        resized();
    }
    if (newLabel != label || newValue != value)
    {
        label = newLabel;
        value = newValue;
        repaint (topBar());
    }
}

juce::Rectangle<int> Display::topBar() const
{
    return { 0, topBarTop, getWidth(), PillButton::compactHeight };
}

void Display::resized()
{
    const auto bar = topBar().reduced (topBarSide, 0);
    // The pills after the State Light, its gap after the longest word it can show ("24.0 dB"), so they stay put as it
    // changes.
    const int word = std::max (staple::textWidth (staple::capsLabelFont(), "CLEAR"), staple::textWidth (staple::readoutValueFont(), "24.0 dB"));
    int x = bar.getX() + staple::stateLightWordInset + word + pillGap * 2;
    for (auto* pill : { &unity, &delta })
    {
        pill->setBounds (x, bar.getY(), pill->idealWidth(), PillButton::compactHeight);
        x += pill->idealWidth() + pillGap;
    }
    match.setBounds (bar.getRight() - match.idealWidth(), bar.getY(), match.idealWidth(), PillButton::compactHeight);

    // The graph fills the display, as eq1's and gate1's do, the top bar over it, with room for the Ceiling Line's pill at
    // the top.
    auto graphArea = getLocalBounds().withTrimmedTop (ceilingRoom);
    peaks.setBounds (graphArea);
    ceiling.setBounds (graphArea.withTop (graphArea.getY() - ceilingRoom));
}

void Display::paintOverChildren (juce::Graphics& g)
{
    const auto bar = topBar().reduced (topBarSide, 0).toFloat();
    // The State Light: curve-main with the Gain Reduction as a reading ("2.4 dB", in eq1's readout look) while the limiter
    // takes something off, quiet with the word "Clear" while it takes nothing.
    const auto light = bar.withWidth (static_cast<float> (unity.getX()) - bar.getX());
    staple::paintStateLight (g, light, limiting ? colour::curveMain : colour::text4, limiting ? juce::String() : state);
    if (limiting)
    {
        g.setFont (staple::readoutValueFont());
        g.setColour (colour::text1);
        g.drawText (state, light.withTrimmedLeft (static_cast<float> (staple::stateLightWordInset)), juce::Justification::centredLeft, false);
    }
    if (label.isNotEmpty())
    {
        auto right = bar.withRight (static_cast<float> (match.getX() - pillGap * 2));
        g.setFont (staple::readoutValueFont());
        g.setColour (colour::text1);
        const int valueWidth = staple::textWidth (staple::readoutValueFont(), value);
        g.drawText (value, right.removeFromRight (static_cast<float> (valueWidth)), juce::Justification::centredRight, false);
        right.removeFromRight (static_cast<float> (pillGap * 2));
        g.setFont (staple::readoutLabelFont());
        g.setColour (colour::text3);
        g.drawText (label, right, juce::Justification::centredRight, false);
    }
}

} // namespace limiter1
