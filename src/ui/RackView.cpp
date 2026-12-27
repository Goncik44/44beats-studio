#include "RackView.h"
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
    MuteLight (Engine& e, const ChannelStrip& strip)
        : juce::Button (utf8 ("Wycisz ") + strip.name), engine (e), channel (strip.slot)
    {
        setTooltip (utf8 ("Wycisz albo włącz: ") + strip.name);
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
    NameButton (RackView& o, int i) : juce::Button (o.list[i].name), owner (o), index (i)
    {
        setTooltip (utf8 ("Klik: piano roll. Prawy klik: więcej opcji."));
    }

    void clicked (const juce::ModifierKeys& mods) override
    {
        if (mods.isPopupMenu())
            owner.showMenu (index);
        else
            owner.choose (index);
    }

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto& strip = owner.list[index];
        const auto area = getLocalBounds().toFloat();
        const auto fill = owner.selected == index ? juce::Colour (0xff3d4759) : juce::Colour (0xff2a313d);

        g.setColour (over ? fill.brighter (0.12f) : fill);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (juce::Colour (strip.colour));
        g.fillRoundedRectangle (area.withWidth (4.0f), 2.0f);

        g.setColour (owner.engine.hasSound (strip.slot) ? colours::text : colours::muted);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (strip.name, getLocalBounds().withTrimmedLeft (12).withTrimmedRight (4),
                    juce::Justification::centredLeft);
    }

private:
    RackView& owner;
    const int index;
};

//==============================================================================
RackView::RackView (Engine& e, ChannelList& l) : engine (e), list (l)
{
    addButton.setButtonText (utf8 ("+ Dodaj kanał"));
    addButton.setTooltip (utf8 ("Nowy, pusty kanał (najwyżej 16)"));
    addButton.setWantsKeyboardFocus (false);
    addButton.onClick = [this]
    {
        if (onAddChannel != nullptr)
            onAddChannel();
    };
    addAndMakeVisible (addButton);

    rebuild();
    shownPattern = engine.getPattern();
    startTimerHz (60);
}

RackView::~RackView() = default;

void RackView::rebuild()
{
    rows.clear();
    rows.resize ((size_t) list.size());

    for (int i = 0; i < list.size(); ++i)
    {
        auto& row = rows[(size_t) i];
        const auto& strip = list[i];
        const int slot = strip.slot;

        row.mute = std::make_unique<MuteLight> (engine, strip);
        row.name = std::make_unique<NameButton> (*this, i);

        row.volume = std::make_unique<juce::Slider> (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox);
        row.volume->setRange (0.0, 100.0, 1.0);
        row.volume->setScrollWheelEnabled (false);       // the wheel scrolls the rack
        row.volume->setDoubleClickReturnValue (true, strip.defaultVolume);
        row.volume->setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (strip.colour));
        row.volume->setColour (juce::Slider::rotarySliderOutlineColourId, colours::background);
        row.volume->onValueChange = [this, slot, knob = row.volume.get()]
        {
            engine.setVolume (slot, (float) knob->getValue() / 100.0f);
            nameVolume (*knob);
        };

        // Nothing here keeps the keyboard: a click passes it to the window, so Space means Play/Stop.
        for (auto* child : std::initializer_list<juce::Component*> { row.mute.get(), row.name.get(), row.volume.get() })
        {
            child->setWantsKeyboardFocus (false);
            addAndMakeVisible (child);
        }
    }

    const int same = list.indexOfSlot (selectedSlot);
    select (same >= 0 ? same : selected);                // a removed one leaves its neighbour
    addButton.setEnabled (list.size() < Engine::maxChannels);
    resized();
    syncControls();
}

void RackView::select (int index)
{
    selected = juce::jlimit (0, list.size() - 1, index);
    selectedSlot = list[selected].slot;
    repaint();
}

juce::Rectangle<int> RackView::cellBounds (int index, int step) const
{
    const int spacing = (Engine::numSteps - 1) * cellGap + (Engine::numSteps / 4 - 1) * groupGap;
    const int width = juce::jmax (1, (getWidth() - gridLeft - spacing) / Engine::numSteps);

    return { gridLeft + step * (width + cellGap) + (step / 4) * groupGap,
             index * rowHeight + (rowHeight - cellHeight) / 2,
             width, cellHeight };
}

void RackView::paintAt (juce::Point<int> point, bool erase)
{
    const int pattern = engine.getPattern();

    for (int i = 0; i < list.size(); ++i)
        for (int s = 0; s < Engine::numSteps; ++s)
        {
            if (! cellBounds (i, s).contains (point))
                continue;

            const int slot = list[i].slot;

            if (engine.getStep (pattern, slot, s) != erase)
                return;                                      // already as wanted

            engine.setStep (pattern, slot, s, ! erase);
            repaint (cellBounds (i, s).expanded (3));

            if (onEdit != nullptr)
                onEdit();

            if (! erase)
            {
                if (! engine.hasSound (slot))
                {
                    if (onSilentChannel != nullptr)
                        onSilentChannel (i);
                }
                else if (! engine.isPlaying())
                {
                    engine.audition (slot);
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

void RackView::choose (int index)
{
    select (index);
    engine.audition (list[index].slot);

    if (onChannelChosen != nullptr)
        onChannelChosen (index);
}

void RackView::showMenu (int index)
{
    const int slot = list[index].slot;
    const auto safe = juce::Component::SafePointer<RackView> (this);

    // The menu answers later; the channel is looked up again by its slot then.
    juce::PopupMenu menu;
    menu.addItem (utf8 ("Piano roll"), [safe, slot]
    {
        if (safe != nullptr && safe->list.indexOfSlot (slot) >= 0)
            safe->choose (safe->list.indexOfSlot (slot));
    });
    menu.addItem (utf8 ("Nowy dźwięk ucina poprzedni"), true, engine.getCutsItself (slot), [safe, slot]
    {
        if (safe != nullptr)
            safe->engine.setCutsItself (slot, ! safe->engine.getCutsItself (slot));
    });
    menu.addSeparator();
    menu.addItem (utf8 ("Usuń kanał (z nutami)"), list.size() > 1, false, [safe, slot]
    {
        if (safe != nullptr && safe->onRemoveChannel != nullptr && safe->list.indexOfSlot (slot) >= 0)
            safe->onRemoveChannel (safe->list.indexOfSlot (slot));
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void RackView::nameVolume (juce::Slider& knob)
{
    knob.setTooltip (utf8 ("Głośność: ") + juce::String (juce::roundToInt (knob.getValue())) + "%");
}

void RackView::syncControls()
{
    for (int i = 0; i < list.size() && i < (int) rows.size(); ++i)
    {
        auto& knob = *rows[(size_t) i].volume;
        knob.setValue (juce::roundToInt (engine.getVolume (list[i].slot) * 100.0f), juce::dontSendNotification);
        nameVolume (knob);
    }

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

int RackView::dropTarget (juce::Point<int> point) const
{
    if (point.y < 0 || point.y >= preferredHeight())
        return -1;

    const int row = point.y / rowHeight;
    return row < list.size() || list.size() < Engine::maxChannels ? row : -1;
}

bool RackView::isInterestedInDragSource (const SourceDetails& details)
{
    return details.description.isString() && juce::File::isAbsolutePath (details.description.toString());
}

void RackView::itemDragMove (const SourceDetails& details)
{
    const int row = dropTarget (details.localPosition);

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
    const int row = dropTarget (details.localPosition);

    dropRow = -1;
    repaint();

    if (row < 0 || ! isInterestedInDragSource (details))
        return;

    if (row < list.size())
        select (row);

    if (onFileDropped != nullptr)
        onFileDropped (row, juce::File (details.description.toString()));
}

void RackView::paintNotes (juce::Graphics& g, int index, int step, juce::Rectangle<float> cell) const
{
    const int pattern = engine.getPattern();
    const int slot = list[index].slot;
    const auto dark = colours::background.withAlpha (0.75f);
    const float range = (float) (Engine::maxPitch - Engine::minPitch);

    for (int pitch = Engine::minPitch; pitch <= Engine::maxPitch; ++pitch)
    {
        const auto note = engine.getNote (pattern, slot, step, pitch);

        // A plain step needs no mark.
        if (! note.has_value() || (pitch == 0 && note->length == 0 && note->type == NoteType::normal))
            continue;

        g.setColour (dark);

        if (note->type >= NoteType::roll2)
        {
            const int parts = (int) note->type - (int) NoteType::roll2 + 2;

            for (int i = 1; i < parts; ++i)
                g.fillRect (cell.getX() + cell.getWidth() * (float) i / (float) parts - 1.0f,
                            cell.getY() + 3.0f, 2.0f, cell.getHeight() - 6.0f);
        }

        // Where the bar sits says how high the note is.
        const float y = cell.getBottom() - 6.0f - (cell.getHeight() - 10.0f) * (float) (pitch - Engine::minPitch) / range;
        g.fillRoundedRectangle (cell.getX() + 3.0f, y, cell.getWidth() - 6.0f, 3.0f, 1.5f);
    }
}

void RackView::paint (juce::Graphics& g)
{
    const int pattern = engine.getPattern();
    const int playing = engine.getPlayingStep();

    for (int i = 0; i < list.size(); ++i)
        for (int s = 0; s < Engine::numSteps; ++s)
        {
            const auto cell = cellBounds (i, s).toFloat();
            const auto empty = (s / 4) % 2 != 0 ? juce::Colour (0xff313846) : juce::Colour (0xff3a4252);
            const bool on = engine.getStep (pattern, list[i].slot, s);

            g.setColour (on ? juce::Colour (list[i].colour) : empty);
            g.fillRoundedRectangle (cell, 6.0f);

            if (on)
                paintNotes (g, i, s, cell);

            if (s == playing)
            {
                g.setColour (colours::text);
                g.drawRoundedRectangle (cell.expanded (1.0f), 7.0f, 2.0f);
            }
        }

    if (dropRow >= 0)
    {
        g.setColour (dropRow < list.size() ? juce::Colour (list[dropRow].colour) : colours::accent);
        g.drawRoundedRectangle (juce::Rectangle<int> (0, dropRow * rowHeight, getWidth(), rowHeight)
                                    .toFloat().reduced (1.0f), 8.0f, 2.0f);
    }
}

void RackView::resized()
{
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto area = juce::Rectangle<int> (0, i * rowHeight, gridLeft, rowHeight).reduced (0, (rowHeight - cellHeight) / 2);
        auto& row = rows[(size_t) i];

        row.mute->setBounds (area.removeFromLeft (lightWidth));
        area.removeFromLeft (4);
        row.name->setBounds (area.removeFromLeft (nameWidth));
        area.removeFromLeft (4);
        row.volume->setBounds (area.removeFromLeft (knobWidth).expanded (0, 2));
    }

    addButton.setBounds (lightWidth + 4, (int) rows.size() * rowHeight + 4, nameWidth, rowHeight - 8);
}
