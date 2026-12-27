#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/BrowserView.h"
#include "ui/RackView.h"

struct BrowserViewTests : juce::UnitTest
{
    BrowserViewTests() : juce::UnitTest ("Browser view") {}

    void runTest() override
    {
        const auto folder = juce::File::createTempFile ("view");
        const auto settings = folder.getChildFile ("browser.txt");
        const auto kick = folder.getChildFile ("Kick.wav"), snare = folder.getChildFile ("Snare.wav");

        BrowserModel model (settings);
        model.setFiles ({ { kick, "Pack", "Kick", "pack/kick" }, { snare, "Pack", "Snare", "pack/snare" } });

        BrowserView view (model);
        view.setSize (240, 500);

        juce::File previewed, chosen;
        int previews = 0;
        view.onPreview = [&] (const juce::File& file) { previewed = file; ++previews; };
        view.onChoose = [&] (const juce::File& file) { chosen = file; };

        beginTest ("a click opens a folder, then a click on a sound previews it");
        {
            expectEquals (view.getNumRows(), 1);
            view.clickRow (0, 40);
            expectEquals (view.getNumRows(), 3);
            view.clickRow (1, 40);
            expect (previewed == kick);
            expect (chosen == juce::File());
        }

        beginTest ("a double click or Enter picks the sound for a channel");
        {
            view.chooseRow (2);
            expect (chosen == snare);
            chosen = juce::File();
            view.returnKeyPressed (0);                     // a folder: nothing to pick, it closes
            expect (chosen == juce::File());
            expectEquals (view.getNumRows(), 1);
            view.returnKeyPressed (0);
            expectEquals (view.getNumRows(), 3);
        }

        beginTest ("the star toggles a favourite without playing");
        {
            view.refresh();
            view.setSize (240, 500);
            const int before = previews;
            view.clickRow (1, view.getRowWidth() - 8);
            expect (model.isFavourite (kick));
            expectEquals (previews, before);
        }

        beginTest ("only sounds can be dragged");
        {
            juce::SparseSet<int> folderRow, fileRow;
            folderRow.addRange ({ 0, 1 });
            fileRow.addRange ({ 1, 2 });
            expect (view.getDragSourceDescription (folderRow).isVoid());
            expectEquals (view.getDragSourceDescription (fileRow).toString(), kick.getFullPathName());
        }

        beginTest ("typing in the search box narrows the list");
        {
            view.setSearch ("snare");
            expectEquals (view.getNumRows(), 1);
            view.setSearch ({});
            expectEquals (view.getNumRows(), 3);
        }

        beginTest ("a sound dropped on a row of the rack goes to that channel");
        {
            Engine engine;
            RackView rack (engine);
            rack.setSize (672, RackView::preferredHeight);

            int channel = -1;
            juce::File dropped;
            rack.onFileDropped = [&] (int c, const juce::File& file) { channel = c; dropped = file; };

            const juce::DragAndDropTarget::SourceDetails onHat (kick.getFullPathName(), nullptr,
                                                                rack.cellBounds (2, 9).getCentre());
            expect (rack.isInterestedInDragSource (onHat));
            rack.itemDropped (onHat);
            expectEquals (channel, 2);
            expect (dropped == kick);
            expectEquals (rack.selectedChannel(), 2);

            channel = -1;
            rack.itemDropped ({ kick.getFullPathName(), nullptr, { 100, 4000 } });
            expectEquals (channel, -1);
            expect (! rack.isInterestedInDragSource ({ 42, nullptr, {} }));
        }

        folder.deleteRecursively();
    }
};

static BrowserViewTests browserViewTests;
