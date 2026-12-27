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
            view.showDemoBeat();
            view.waitForBackgroundWork();

            for (const auto size : { juce::Point<int> (1280, 800), juce::Point<int> (960, 600) })
            {
                view.setSize (size.x, size.y);
                const auto file = juce::File (folder).getChildFile ("window-" + juce::String (size.x) + ".png");
                file.deleteFile();
                juce::FileOutputStream stream (file);
                const auto picture = view.createComponentSnapshot (view.getLocalBounds(), true, 1.0f);
                expect (juce::PNGImageFormat().writeImageToStream (picture, stream));
            }
        }

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
};

static SnapshotTool snapshotTool;
