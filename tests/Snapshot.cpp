#include <juce_audio_utils/juce_audio_utils.h>
#include "ui/MainView.h"
#include "ui/Theme.h"

/** Set SNAPSHOT_DIR to get pictures of the window without opening one. */
struct SnapshotTool : juce::UnitTest
{
    SnapshotTool() : juce::UnitTest ("Snapshot") {}

    void runTest() override
    {
        const auto folder = juce::SystemStats::getEnvironmentVariable ("SNAPSHOT_DIR", {});

        if (folder.isEmpty())
            return;

        beginTest ("pictures of the window");
        Theme theme;
        juce::LookAndFeel::setDefaultLookAndFeel (&theme);

        {
            MainView view;
            view.waitForBackgroundWork();
            expect (! view.hasUnsavedChanges());                  // a fresh start asks nothing on close
            view.showDemoBeat();
            expect (! view.hasUnsavedChanges());

            const auto picture = [&] (const juce::String& prefix, int width, int height)
            {
                view.setSize (width, height);
                const auto file = juce::File (folder).getChildFile (prefix + "-" + juce::String (width) + ".png");
                file.deleteFile();
                juce::FileOutputStream stream (file);
                const auto image = view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f);
                expect (juce::PNGImageFormat().writeImageToStream (image, stream));
            };

            picture ("window", 1280, 800);                        // with the playlist
            picture ("window", 960, 600);
            view.keyPressed (juce::KeyPress (juce::KeyPress::F7Key));
            picture ("roll", 1280, 800);
            picture ("roll", 960, 600);
            view.keyPressed (juce::KeyPress (juce::KeyPress::F9Key));
            picture ("mixer", 1280, 800);
            picture ("mixer", 960, 600);

            // Only without unsaved changes, so no question can appear on the screen.
            if (! view.hasUnsavedChanges())
            {
                view.keyPressed (juce::KeyPress ('n', juce::ModifierKeys::commandModifier, 0));
                view.waitForBackgroundWork();
                expect (! view.hasUnsavedChanges());
                picture ("new", 1280, 800);
            }
        }

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
};

static SnapshotTool snapshotTool;
