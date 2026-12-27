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
        setColour (juce::TextEditor::backgroundColourId, colours::background);
        setColour (juce::TextEditor::textColourId, colours::text);
        setColour (juce::TextEditor::outlineColourId, colours::button);
        setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
        setColour (juce::CaretComponent::caretColourId, colours::accent);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff3d4759));
    }

    juce::Font getTextButtonFont (juce::TextButton& button, int height) override
    {
        if (height < 22)                                 // the two rows of pattern buttons
            return juce::FontOptions (13.0f, juce::Font::bold);

        return LookAndFeel_V4::getTextButtonFont (button, height);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour,
                               bool isOver, bool isDown) override
    {
        const auto fill = isDown ? colour.darker (0.2f) : isOver ? colour.brighter (0.12f) : colour;
        g.setColour (fill);
        g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 8.0f);
    }

    // A small knob like on a channel rack: the arc shows the level, the line points at it.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float value,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
        const auto centre = area.getCentre();
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 3.0f;
        const float angle = startAngle + value * (endAngle - startAngle);
        const juce::PathStrokeType stroke (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

        g.setColour (colours::button);
        g.fillEllipse (juce::Rectangle<float> (radius * 1.5f, radius * 1.5f).withCentre (centre));

        juce::Path track, filled;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        filled.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId));
        g.strokePath (track, stroke);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (filled, stroke);

        g.setColour (colours::text);
        g.drawLine ({ centre, centre.getPointOnCircumference (radius * 0.7f, angle) }, 2.0f);
    }
};
