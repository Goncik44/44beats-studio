#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace colours
{
    const juce::Colour background { 0xff171b22 };
    const juce::Colour panel      { 0xff212732 };
    const juce::Colour button     { 0xff2d3441 };
    const juce::Colour text       { 0xffe4e8ec };
    const juce::Colour muted      { 0xff9aa5b8 };
    const juce::Colour accent     { 0xffffa348 };
}

class Theme : public juce::LookAndFeel_V4
{
public:
    Theme()
    {
        setDefaultSansSerifTypefaceName ("Segoe UI");

        setColour (juce::ResizableWindow::backgroundColourId, colours::background);
        setColour (juce::TextButton::buttonColourId, colours::button);
        setColour (juce::TextButton::buttonOnColourId, colours::accent);
        setColour (juce::TextButton::textColourOffId, colours::text);
        setColour (juce::TextButton::textColourOnId, colours::background);
        setColour (juce::Label::textColourId, colours::text);
        setColour (juce::Slider::trackColourId, colours::accent);
        setColour (juce::Slider::backgroundColourId, colours::button);
        setColour (juce::Slider::thumbColourId, colours::text);
        setColour (juce::Slider::textBoxTextColourId, colours::accent);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour,
                               bool isOver, bool isDown) override
    {
        const auto fill = isDown ? colour.darker (0.2f) : isOver ? colour.brighter (0.12f) : colour;
        g.setColour (fill);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 8.0f);
    }
};
