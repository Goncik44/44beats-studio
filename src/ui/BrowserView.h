#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "browser/BrowserModel.h"

/** The browser panel: a search box and the list of sounds. A click previews a sound,
    a double click or Enter picks it, dragging takes it to a channel. */
class BrowserView : public juce::Component,
                    private juce::ListBoxModel
{
public:
    juce::String countText() const                  { return count.getText(); }
    static constexpr int rowHeight = 24;

    explicit BrowserView (BrowserModel&);
    ~BrowserView() override;

    std::function<void (const juce::File&)> onPreview, onChoose;
    std::function<void()> onStopPreview, onAddFolder, onFoldersChanged, onLeaveSearch;

    void mouseDown (const juce::MouseEvent&) override    { leave(); }   // the panel's own empty space
    void refresh();                          // after the files in the model changed
    void setScanning (bool);
    void setSearch (const juce::String&);
    void clickRow (int row, int x, int numberOfClicks = 1);
    void selectRow (int row);
    int getSelectedRow() const;
    void chooseRow (int row);
    int getRowWidth() const;

    int getNumRows() override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    void returnKeyPressed (int row) override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRow) override;

    const BrowserRow* rowAt (int row) const;
    void leave();                            // gives the keyboard back to the window
    void showFolderMenu (const BrowserRow&);
    void updateCount();

    BrowserModel& model;
    juce::TextEditor search;
    juce::TextButton silence, favourites, addFolder;
    juce::ListBox list;
    juce::Label count;
    bool scanning = false;
    juce::String selectedPath;               // the selection follows its item, not its row number
    bool selectedIsFolder = false, restoring = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrowserView)
};
