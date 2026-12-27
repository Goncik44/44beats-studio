#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/BrowserView.h"
#include "ui/RackView.h"
#include "model/ChannelList.h"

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

        beginTest ("an empty result says so instead of showing nothing");
        {
            view.setSearch ("zzz");
            expect (view.countText().startsWith ("Nic nie znaleziono"), view.countText());
            view.setSearch ({});
            expect (! view.countText().startsWith ("Nic nie znaleziono"));
        }

        beginTest ("typing in the search box narrows the list");
        {
            view.setSearch ("snare");
            expectEquals (view.getNumRows(), 1);
            view.setSearch ({});
            expectEquals (view.getNumRows(), 3);
        }

        beginTest ("the selected row stays selected when a folder opens or a star is clicked");
        {
            view.selectRow (0);
            view.clickRow (0, 40);                              // closes
            expectEquals (view.getSelectedRow(), 0);
            view.clickRow (0, 40);                              // opens
            expectEquals (view.getSelectedRow(), 0);
            view.selectRow (2);
            view.clickRow (2, view.getRowWidth() - 8);
            expectEquals (view.getSelectedRow(), 2);
            view.refresh();                                     // as after a new scan
            expectEquals (view.getSelectedRow(), 2);
        }

        beginTest ("the second click of a double click does not close the folder again");
        {
            view.clickRow (0, 40, 1);
            view.clickRow (0, 40, 2);
            expectEquals (view.getNumRows(), 1);
            view.clickRow (0, 40, 1);
            view.clickRow (0, 40, 2);
            expectEquals (view.getNumRows(), 3);
        }

        beginTest ("the panel buttons give the keyboard back, so Space is Play again");
        {
            int left = 0;
            view.onLeaveSearch = [&left] { ++left; };

            for (auto* child : view.getChildren())
                if (auto* button = dynamic_cast<juce::Button*> (child))
                    if (button->getButtonText() == "Cisza" || button->getButtonText() == "Ulubione")
                        button->onClick();

            expectEquals (left, 2);

            const juce::MouseEvent onEmptyPanel (juce::Desktop::getInstance().getMainMouseSource(), { 5.0f, 5.0f }, {},
                                                 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &view, &view, juce::Time(),
                                                 { 5.0f, 5.0f }, juce::Time(), 1, false);
            view.mouseDown (onEmptyPanel);
            expectEquals (left, 3);

            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);

            for (auto* child : rack.getChildren())
                expect (child->getMouseClickGrabsKeyboardFocus());   // the click climbs to the window
        }

        beginTest ("a sound dropped on a row of the rack goes to that channel");
        {
            Engine engine;
            ChannelList channels (engine);
            RackView rack (engine, channels);
            rack.setSize (672, rack.preferredHeight());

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
