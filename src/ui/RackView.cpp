#include "RackView.h"
#include "Channels.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int lightWidth = 18, nameWidth = 110, knobWidth = 36;
    constexpr int gridLeft = lightWidth + 4 + nameWidth + 4 + knobWidth + 4;
    constexpr int cellGap = 3, groupGap = 5, cellHeight = 30;
}

//==============================================================================
class RackView::MuteLight : public juce::Button
{
public:
    MuteLight (Engine& e, int c) : juce::Button (utf8 ("Wycisz ") + utf8 (channelInfo (c).name)), engine (e), channel (c)
    {
        onClick = [this] { engine.setMuted (channel, ! engine.isMuted (channel)); repaint(); };
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (12.0f, 12.0f);
        const auto lit = juce::Colour (0xff55d39a);
        g.setColour (engine.isMuted (channel) ? colours::background : over ? lit.brighter (0.3f) : lit);
        g.fillEllipse (dot);
    }

private:
    Engine& engine;
    const int channel;
};

class RackView::NameButton : public juce::Button
{
public:
    NameButton (const RackView& o, int c) : juce::Button (utf8 (channelInfo (c).name)), owner (o), channel (c) {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto area = getLocalBounds().toFloat();
        const auto fill = owner.selected == channel ? juce::Colour (0xff3d4759) : juce::Colour (0xff2a313d);

        g.setColour (over ? fill.brighter (0.12f) : fill);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (channelInfo (channel).colour);
        g.fillRoundedRectangle (area.withWidth (4.0f), 2.0f);

        g.setColour (owner.engine.hasSample (channel) ? colours::text : colours::muted);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (12), juce::Justification::centredLeft);
    }

private:
    const RackView& owner;
    const int channel;
};

//==============================================================================
RackView::RackView (Engine& e) : engine (e)
{
    for (int c = 0; c < Engine::numChannels; ++c)
    {
        auto& row = rows[(size_t) c];

        row.mute = std::make_unique<MuteLight> (engine, c);
        row.name = std::make_unique<NameButton> (*this, c);
        row.name->onClick = [this, c] { choose (c); };

        row.volume = std::make_unique<juce::Slider> (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox);
        row.volume->setRange (0.0, 100.0, 1.0);
        row.volume->setDoubleClickReturnValue (true, channelInfo (c).volume);
        row.volume->setColour (juce::Slider::rotarySliderFillColourId, channelInfo (c).colour);
        row.volume->setColour (juce::Slider::rotarySliderOutlineColourId, colours::background);
        row.volume->setTooltip (utf8 ("Głośność: ") + utf8 (channelInfo (c).name));
        row.volume->onValueChange = [this, c]
        {
            engine.setVolume (c, (float) rows[(size_t) c].volume->getValue() / 100.0f);
        };

        // Nothing here takes the keyboard, so Space always means Play/Stop.
        for (auto* child : std::initializer_list<juce::Component*> { row.mute.get(), row.name.get(), row.volume.get() })
        {
            child->setWantsKeyboardFocus (false);
            child->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (child);
        }
    }

    syncControls();
    shownPattern = engine.getPattern();
    startTimerHz (60);
}

RackView::~RackView() = default;

juce::Rectangle<int> RackView::cellBounds (int channel, int step) const
{
    const int spacing = (Engine::numSteps - 1) * cellGap + (Engine::numSteps / 4 - 1) * groupGap;
    const int width = juce::jmax (1, (getWidth() - gridLeft - spacing) / Engine::numSteps);

    return { gridLeft + step * (width + cellGap) + (step / 4) * groupGap,
             channel * rowHeight + (rowHeight - cellHeight) / 2,
             width, cellHeight };
}

void RackView::paintAt (juce::Point<int> point, bool erase)
{
    const int pattern = engine.getPattern();

    for (int c = 0; c < Engine::numChannels; ++c)
        for (int s = 0; s < Engine::numSteps; ++s)
        {
            if (! cellBounds (c, s).contains (point))
                continue;

            if (engine.getStep (pattern, c, s) != erase)
                return;                                      // already as wanted

            engine.setStep (pattern, c, s, ! erase);
            repaint (cellBounds (c, s).expanded (3));

            if (! erase)
            {
                if (! engine.hasSample (c))
                {
                    if (onSilentChannel != nullptr)
                        onSilentChannel (c);
                }
                else if (! engine.isPlaying())
                {
                    engine.audition (c);
                }
            }

            return;
        }
}

void RackView::drag (juce::Point<int> from, juce::Point<int> to, bool erase)
{
    // Mouse events can be far apart; visit the cells in between too.
    const int pieces = juce::jmax (1, from.getDistanceFrom (to) / 8);

    for (int i = 0; i <= pieces; ++i)
        paintAt (from + (to - from) * i / pieces, erase);
}

void RackView::mouseDown (const juce::MouseEvent& event)
{
    painting = event.mods.isLeftButtonDown() || event.mods.isRightButtonDown();

    if (! painting)
        return;

    erasing = event.mods.isRightButtonDown();
    lastDrag = event.getPosition();
    paintAt (lastDrag, erasing);
}

void RackView::mouseDrag (const juce::MouseEvent& event)
{
    if (! painting)
        return;

    drag (lastDrag, event.getPosition(), erasing);
    lastDrag = event.getPosition();
}

void RackView::choose (int channel)
{
    selected = channel;
    engine.audition (channel);

    if (onChannelChosen != nullptr)
        onChannelChosen (channel);

    repaint();
}

void RackView::syncControls()
{
    for (int c = 0; c < Engine::numChannels; ++c)
        rows[(size_t) c].volume->setValue (juce::roundToInt (engine.getVolume (c) * 100.0f), juce::dontSendNotification);

    repaint();
}

void RackView::refresh()
{
    const int step = engine.getPlayingStep();
    const int pattern = engine.getPattern();

    if (step != shownStep || pattern != shownPattern)
    {
        shownStep = step;
        shownPattern = pattern;
        repaint();
    }
}

bool RackView::isInterestedInDragSource (const SourceDetails& details)
{
    return details.description.isString() && juce::File::isAbsolutePath (details.description.toString());
}

void RackView::itemDragMove (const SourceDetails& details)
{
    const int row = details.localPosition.y >= 0 ? details.localPosition.y / rowHeight : -1;

    if (row != dropRow)
    {
        dropRow = row;
        repaint();
    }
}

void RackView::itemDragExit (const SourceDetails&)
{
    dropRow = -1;
    repaint();
}

void RackView::itemDropped (const SourceDetails& details)
{
    const auto y = details.localPosition.y;
    const int channel = y >= 0 ? y / rowHeight : -1;

    dropRow = -1;
    repaint();

    if (channel < 0 || channel >= Engine::numChannels || ! isInterestedInDragSource (details))
        return;

    selected = channel;

    if (onFileDropped != nullptr)
        onFileDropped (channel, juce::File (details.description.toString()));
}

void RackView::paint (juce::Graphics& g)
{
    const int pattern = engine.getPattern();
    const int playing = engine.getPlayingStep();

    for (int c = 0; c < Engine::numChannels; ++c)
        for (int s = 0; s < Engine::numSteps; ++s)
        {
            const auto cell = cellBounds (c, s).toFloat();
            const auto empty = (s / 4) % 2 != 0 ? juce::Colour (0xff313846) : juce::Colour (0xff3a4252);

            g.setColour (engine.getStep (pattern, c, s) ? channelInfo (c).colour : empty);
            g.fillRoundedRectangle (cell, 6.0f);

            if (s == playing)
            {
                g.setColour (colours::text);
                g.drawRoundedRectangle (cell.expanded (1.0f), 7.0f, 2.0f);
            }
        }

    if (dropRow >= 0 && dropRow < Engine::numChannels)
    {
        g.setColour (channelInfo (dropRow).colour);
        g.drawRoundedRectangle (juce::Rectangle<int> (0, dropRow * rowHeight, getWidth(), rowHeight)
                                    .toFloat().reduced (1.0f), 8.0f, 2.0f);
    }
}

void RackView::resized()
{
    for (int c = 0; c < Engine::numChannels; ++c)
    {
        auto area = juce::Rectangle<int> (0, c * rowHeight, gridLeft, rowHeight).reduced (0, (rowHeight - cellHeight) / 2);
        auto& row = rows[(size_t) c];

        row.mute->setBounds (area.removeFromLeft (lightWidth));
        area.removeFromLeft (4);
        row.name->setBounds (area.removeFromLeft (nameWidth));
        area.removeFromLeft (4);
        row.volume->setBounds (area.removeFromLeft (knobWidth).expanded (0, 2));
    }
}
