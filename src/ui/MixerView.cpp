#include "MixerView.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int headerHeight = 30;
    constexpr int gap = 4;
    constexpr int nameHeight = 18;
    constexpr int knobArea = 46;                 // the caption "Filtr" and the knob
    constexpr int switchHeight = 19;
    constexpr int numSwitches = 4;
}

struct MixerView::Strip : juce::Component
{
    Strip (const juce::String& text, juce::Colour c, bool isMaster) : name (text), colour (c), master (isMaster)
    {
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        fader.setRange (0.0, 100.0, 1.0);
        fader.setColour (juce::Slider::trackColourId, colour);

        filter.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        filter.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        filter.setRange (0.0, 1.0, 0.01);
        filter.setDoubleClickReturnValue (true, 1.0);
        filter.setColour (juce::Slider::rotarySliderFillColourId, colour);
        filter.setColour (juce::Slider::rotarySliderOutlineColourId, colours::button);

        // The wheel is left for scrolling the mixer; nothing here keeps the keyboard.
        for (auto* slider : { &fader, &filter })
        {
            slider->setScrollWheelEnabled (false);
            slider->setWantsKeyboardFocus (false);
        }

        fader.setTooltip (utf8 (master ? "Głośność całości (dwuklik: jak było)" : "Głośność (dwuklik: jak było)"));
        filter.setTooltip (utf8 ("Filtr: w lewo dźwięk jest przytłumiony"));
        addAndMakeVisible (fader);

        if (! master)
            addAndMakeVisible (filter);

        static const char* labels[] = { "Przester", "Pogłos", "Echo", "Sidechain" };

        for (int i = 0; i < (master ? 1 : numSwitches); ++i)
        {
            auto& button = switches[i];
            button.setButtonText (master ? juce::String ("Limiter") : utf8 (labels[i]));
            button.setClickingTogglesState (true);
            button.setColour (juce::TextButton::buttonOnColourId, colour);
            static const char* does[] = { "Przester: ostrzejszy, głośniejszy dźwięk", "Pogłos: jak w dużej sali",
                                          "Echo: powtórzenia w rytm tempa", "Sidechain: ścisza się przy każdym kicku" };
            button.setTooltip (utf8 (master ? "Limiter: pilnuje, żeby nic nie trzeszczało" : does[i]));
            button.setWantsKeyboardFocus (false);
            addAndMakeVisible (button);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff1c212a));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        g.setColour (colour);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (name, getLocalBounds().removeFromTop (nameHeight + 2).reduced (4, 0), juce::Justification::centred);

        if (! master)
        {
            g.setColour (colours::muted);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText ("Filtr", 0, nameHeight, getWidth(), 12, juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (5, 0);
        area.removeFromTop (nameHeight);
        auto knob = area.removeFromTop (knobArea);
        filter.setBounds (knob.withTrimmedTop (12));
        area.removeFromBottom (4);

        auto bottom = area.removeFromBottom (numSwitches * (switchHeight + 2));

        for (int i = 0; i < numSwitches; ++i)
        {
            switches[i].setBounds (bottom.removeFromTop (switchHeight));
            bottom.removeFromTop (2);
        }

        fader.setBounds (area.reduced (0, 2));
    }

    juce::String name;
    juce::Colour colour;
    bool master;
    int slot = 0;
    juce::Slider fader, filter;
    juce::TextButton switches[numSwitches];
};

//==============================================================================
MixerView::MixerView (Engine& e, ChannelList& l) : engine (e), list (l)
{
    title.setText ("Mikser", juce::dontSendNotification);
    title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    hint.setColour (juce::Label::textColourId, colours::muted);
    hint.setJustificationType (juce::Justification::centredRight);

    viewport.setViewedComponent (&row, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (8);
    viewport.setWantsKeyboardFocus (false);
    viewport.getHorizontalScrollBar().setWantsKeyboardFocus (false);
    viewport.getVerticalScrollBar().setWantsKeyboardFocus (false);

    addAndMakeVisible (title);
    addAndMakeVisible (hint);
    addAndMakeVisible (viewport);

    master = std::make_unique<Strip> ("Master", colours::accent, true);
    master->fader.setDoubleClickReturnValue (true, 100.0);
    master->fader.onValueChange = [this]
    {
        engine.setMasterVolume ((float) master->fader.getValue() / 100.0f);
        edited();
    };
    master->switches[0].onClick = [this]
    {
        engine.setLimiter (master->switches[0].getToggleState());
        edited();
    };
    row.addAndMakeVisible (*master);

    rebuild();
}

MixerView::~MixerView() = default;

void MixerView::rebuild()
{
    strips.clear();

    for (const auto& channel : list.strips())
    {
        auto strip = std::make_unique<Strip> (channel.name, juce::Colour (channel.colour), false);
        auto* made = strip.get();
        made->slot = channel.slot;
        made->fader.setDoubleClickReturnValue (true, channel.defaultVolume);

        made->fader.onValueChange = [this, made]
        {
            engine.setVolume (made->slot, (float) made->fader.getValue() / 100.0f);
            edited();
        };
        made->filter.onValueChange = [this, made]
        {
            engine.setFilter (made->slot, (float) made->filter.getValue());
            edited();
        };

        for (int i = 0; i < numSwitches; ++i)
            made->switches[i].onClick = [this, made, i]
            {
                engine.setEffect (made->slot, (Effect) i, made->switches[i].getToggleState());
                edited();
            };

        row.addAndMakeVisible (*made);
        strips.push_back (std::move (strip));
    }

    hint.setText (utf8 ("Sidechain: kanał cichnie przy każdym uderzeniu „") + list[0].name + utf8 ("”."),
                  juce::dontSendNotification);
    resized();
    sync();
}

void MixerView::sync()
{
    const auto show = [] (juce::Slider& slider, double value) { slider.setValue (value, juce::dontSendNotification); };

    show (master->fader, juce::roundToInt (engine.getMasterVolume() * 100.0f));
    master->switches[0].setToggleState (engine.getLimiter(), juce::dontSendNotification);

    for (auto& strip : strips)
    {
        show (strip->fader, juce::roundToInt (engine.getVolume (strip->slot) * 100.0f));
        show (strip->filter, engine.getFilter (strip->slot));

        for (int i = 0; i < numSwitches; ++i)
            strip->switches[i].setToggleState (engine.hasEffect (strip->slot, (Effect) i), juce::dontSendNotification);

        strip->switches[(int) Effect::sidechain].setEnabled (strip->slot != engine.getSidechainSource());
    }
}

juce::Slider& MixerView::fader (int index)              { return strips[(size_t) index]->fader; }
juce::Slider& MixerView::filter (int index)             { return strips[(size_t) index]->filter; }
juce::Button& MixerView::effect (int index, Effect e)   { return strips[(size_t) index]->switches[(int) e]; }
juce::Slider& MixerView::masterFader()                  { return master->fader; }
juce::Button& MixerView::limiter()                      { return master->switches[0]; }

void MixerView::edited()
{
    if (onEdit != nullptr)
        onEdit();
}

void MixerView::paint (juce::Graphics& g)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
}

void MixerView::resized()
{
    auto area = getLocalBounds().reduced (12, 0);
    auto header = area.removeFromTop (headerHeight).reduced (0, 3);
    title.setBounds (header.removeFromLeft (90));
    hint.setBounds (header);
    area.removeFromBottom (6);
    viewport.setBounds (area);

    const int height = juce::jmax (0, area.getHeight() - viewport.getScrollBarThickness() - 2);
    row.setSize ((int) (strips.size() + 1) * (stripWidth + gap), height);
    master->setBounds (0, 0, stripWidth, height);

    for (size_t i = 0; i < strips.size(); ++i)
        strips[i]->setBounds ((int) (i + 1) * (stripWidth + gap), 0, stripWidth, height);
}
