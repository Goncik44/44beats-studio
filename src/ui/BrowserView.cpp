#include "BrowserView.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int starZone = 28;
    constexpr int indent = 14;
}

BrowserView::BrowserView (BrowserModel& m) : model (m)
{
    search.setTextToShowWhenEmpty (utf8 ("Szukaj dźwięku..."), colours::muted);
    search.onTextChange = [this] { setSearch (search.getText()); };
    search.onReturnKey = [this]
    {
        if (getNumRows() > 0)
        {
            list.grabKeyboardFocus();
            list.selectRow (0);
        }
    };
    search.onEscapeKey = [this]
    {
        search.setText ({}, false);
        setSearch ({});

        if (onStopPreview != nullptr)
            onStopPreview();

        leave();
    };

    silence.setButtonText ("Cisza");
    silence.setTooltip (utf8 ("Zatrzymaj odsłuch (Esc)"));
    silence.onClick = [this]
    {
        if (onStopPreview != nullptr)
            onStopPreview();

        leave();
    };

    favourites.setButtonText ("Ulubione");
    favourites.setClickingTogglesState (true);
    favourites.onClick = [this]
    {
        model.setFavouritesOnly (favourites.getToggleState());
        refresh();
        leave();
    };

    addFolder.setButtonText (utf8 ("Dodaj folder"));
    addFolder.onClick = [this]
    {
        if (onAddFolder != nullptr)
            onAddFolder();
    };

    search.setTooltip (utf8 ("Wpisz np. kick, 808, clap"));
    favourites.setTooltip (utf8 ("Pokaż tylko dźwięki z gwiazdką"));
    addFolder.setTooltip (utf8 ("Dodaj własny folder z dźwiękami (prawy klik na nim go usuwa)"));

    list.setModel (this);
    list.setRowHeight (rowHeight);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);

    count.setColour (juce::Label::textColourId, colours::muted);
    count.setFont (juce::FontOptions (12.0f));

    // Only the search box and the list take the keyboard; Space on the list still reaches Play.
    for (auto* button : { &silence, &favourites, &addFolder })
    {
        button->setWantsKeyboardFocus (false);
        button->setMouseClickGrabsKeyboardFocus (false);
    }

    setMouseClickGrabsKeyboardFocus (false);      // or a click on the panel would land in the search box

    for (auto* child : std::initializer_list<juce::Component*> { &search, &silence, &favourites, &addFolder, &list, &count })
        addAndMakeVisible (child);

    updateCount();
}

BrowserView::~BrowserView()
{
    list.setModel (nullptr);
}

const BrowserRow* BrowserView::rowAt (int row) const
{
    return row >= 0 && row < (int) model.rows().size() ? &model.rows()[(size_t) row] : nullptr;
}

int BrowserView::getNumRows()                  { return (int) model.rows().size(); }
int BrowserView::getRowWidth() const           { return list.getVisibleRowWidth(); }

void BrowserView::leave()
{
    if (onLeaveSearch != nullptr)
        onLeaveSearch();
}

void BrowserView::refresh()
{
    restoring = true;                // putting the selection back must not preview anything
    list.deselectAllRows();          // the old row number would now point at another file
    list.updateContent();

    for (int i = 0; i < getNumRows(); ++i)
    {
        const auto& row = model.rows()[(size_t) i];

        if (row.isFolder == selectedIsFolder && row.path == selectedPath && selectedPath.isNotEmpty())
        {
            list.selectRow (i, true);
            break;
        }
    }

    restoring = false;
    list.repaint();
    updateCount();
}

void BrowserView::setScanning (bool isScanning)
{
    scanning = isScanning;
    updateCount();
}

void BrowserView::setSearch (const juce::String& text)
{
    if (search.getText() != text)
        search.setText (text, false);

    model.setSearch (text);
    refresh();
    list.scrollToEnsureRowIsOnscreen (0);
}

void BrowserView::updateCount()
{
    const auto total = (int) model.files().size();

    const bool nothing = total > 0 && model.rows().empty();

    count.setText (scanning   ? utf8 ("Szukam dźwięków...")
                   : total == 0 ? utf8 ("Brak dźwięków. Dodaj folder.")
                   : nothing && search.getText().trim().isNotEmpty() ? utf8 ("Nic nie znaleziono.")
                   : nothing && model.isFavouritesOnly() ? utf8 ("Brak ulubionych: kliknij gwiazdkę.")
                                : utf8 ("Dźwięków: ") + juce::String (total),
                   juce::dontSendNotification);
}

void BrowserView::selectRow (int index)       { list.selectRow (index); }
int BrowserView::getSelectedRow() const       { return list.getSelectedRow(); }

void BrowserView::clickRow (int index, int x, int numberOfClicks)
{
    const auto* row = rowAt (index);

    if (row == nullptr)
        return;

    if (row->isFolder)
    {
        // Rows of empty folders have nothing to open; a double click must not close what it opened.
        if (row->path.isEmpty() || numberOfClicks > 1)
            return;

        selectedPath = row->path;
        selectedIsFolder = true;
        model.toggleFolder (juce::String (selectedPath));
        refresh();
        return;
    }

    const juce::File file (row->path);

    if (x >= getRowWidth() - starZone)
    {
        model.toggleFavourite (file);

        if (model.isFavouritesOnly())
            refresh();
        else
            list.repaint();
    }
    else if (onPreview != nullptr)
    {
        onPreview (file);
    }
}

void BrowserView::chooseRow (int index)
{
    if (const auto* row = rowAt (index); row != nullptr && ! row->isFolder && onChoose != nullptr)
        onChoose (juce::File (row->path));
}

void BrowserView::returnKeyPressed (int index)
{
    if (const auto* row = rowAt (index); row != nullptr && row->isFolder)
    {
        clickRow (index, 0);
    }
    else
    {
        chooseRow (index);
    }
}

void BrowserView::listBoxItemClicked (int index, const juce::MouseEvent& event)
{
    const auto* row = rowAt (index);

    if (row == nullptr)
        return;

    if (event.mods.isPopupMenu())
        showFolderMenu (*row);
    else
        clickRow (index, event.x, event.getNumberOfClicks());
}

void BrowserView::listBoxItemDoubleClicked (int index, const juce::MouseEvent& event)
{
    if (event.x < getRowWidth() - starZone)
        chooseRow (index);
}

void BrowserView::selectedRowsChanged (int index)
{
    const auto* row = rowAt (index);

    if (restoring || row == nullptr)
        return;

    selectedPath = row->path;
    selectedIsFolder = row->isFolder;

    // Arrow keys preview as they go. Mouse clicks are handled where they happen.
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return;

    if (! row->isFolder && onPreview != nullptr)
        onPreview (juce::File (row->path));
}

void BrowserView::showFolderMenu (const BrowserRow& row)
{
    // Only folders the user added can be taken off the list.
    if (! row.isFolder || row.depth != 0 || ! model.extraFolders().contains (row.root))
        return;

    juce::PopupMenu menu;
    menu.addItem (utf8 ("Usuń folder z listy (pliki zostają)"),
                  [safe = juce::Component::SafePointer<BrowserView> (this), folder = row.root]
                  {
                      if (safe == nullptr)
                          return;

                      safe->model.removeFolder (folder);
                      safe->refresh();

                      if (safe->onFoldersChanged != nullptr)
                          safe->onFoldersChanged();
                  });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

juce::var BrowserView::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    if (selected.size() == 1)
        if (const auto* row = rowAt (selected[0]); row != nullptr && ! row->isFolder)
            return row->path;

    return {};
}

void BrowserView::paintListBoxItem (int index, juce::Graphics& g, int width, int height, bool selected)
{
    const auto* row = rowAt (index);

    if (row == nullptr)
        return;

    if (selected)
    {
        g.setColour (juce::Colour (0xff3d4759));
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 1.0f, (float) width, (float) height - 2.0f), 5.0f);
    }

    const int left = 6 + row->depth * indent;
    const auto middle = (float) height * 0.5f;

    if (row->isFolder)
    {
        juce::Path arrow;
        arrow.addTriangle (0.0f, 0.0f, 7.0f, 4.0f, 0.0f, 8.0f);

        if (row->open)
            arrow.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, 3.5f, 4.0f));

        g.setColour (colours::muted);
        g.fillPath (arrow, juce::AffineTransform::translation ((float) left, middle - 4.0f));

        g.setColour (colours::text);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (row->text, left + 14, 0, width - left - 16, height, juce::Justification::centredLeft);
        return;
    }

    const juce::File file (row->path);
    const bool flat = model.isFavouritesOnly() || search.getText().trim().isNotEmpty();

    juce::AttributedString text;
    text.setJustification (juce::Justification::centredLeft);
    text.setWordWrap (juce::AttributedString::none);
    text.append (row->text, juce::FontOptions (13.0f), colours::text);

    if (flat && row->file >= 0)
        text.append ("  " + model.files()[(size_t) row->file].folder, juce::FontOptions (11.0f), colours::muted);

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (left + 4, 0, width - left - 4 - starZone, height);
        text.draw (g, juce::Rectangle<float> ((float) left + 4.0f, 0.0f, 2000.0f, (float) height));
    }

    juce::Path star;
    star.addStar ({ (float) (width - starZone / 2), middle }, 5, 3.0f, 6.5f);

    if (model.isFavourite (file))
    {
        g.setColour (colours::accent);
        g.fillPath (star);
    }
    else
    {
        g.setColour (colours::muted.withAlpha (0.45f));
        g.strokePath (star, juce::PathStrokeType (1.0f));
    }
}

void BrowserView::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff1c212a));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    g.setColour (colours::text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (utf8 ("Przeglądarka"), 10, 6, getWidth() - 80, 28, juce::Justification::centredLeft);
}

void BrowserView::resized()
{
    auto area = getLocalBounds().reduced (8, 6);

    silence.setBounds (area.removeFromTop (28).removeFromRight (64).reduced (0, 2));
    area.removeFromTop (4);
    search.setBounds (area.removeFromTop (28));
    area.removeFromTop (6);

    auto buttons = area.removeFromTop (28);
    favourites.setBounds (buttons.removeFromLeft ((buttons.getWidth() - 6) / 2));
    buttons.removeFromLeft (6);
    addFolder.setBounds (buttons);
    area.removeFromTop (6);

    count.setBounds (area.removeFromBottom (18));
    list.setBounds (area);
}
