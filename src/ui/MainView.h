#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include "browser/BrowserModel.h"
#include "browser/LibraryScan.h"
#include "engine/BackgroundLoader.h"
#include "engine/DeviceKeeper.h"
#include "engine/Engine.h"
#include "model/ProjectActions.h"
#include "plugins/Plugins.h"
#include "remote/Mcp.h"
#include "remote/McpServer.h"
#include "BrowserView.h"
#include "ChannelUse.h"
#include "HelpView.h"
#include "model/History.h"
#include "MixerView.h"
#include "PianoRollView.h"
#include "PlaylistView.h"
#include "PluginWindows.h"
#include "RackView.h"
#include "StatusLine.h"

/** A pattern's button: click chooses it, the right button offers a copy. */
class PatternButton : public juce::TextButton
{
public:
    std::function<void()> onChoose, onMenu;

    void clicked (const juce::ModifierKeys& modifiers) override
    {
        if (const auto& action = modifiers.isPopupMenu() ? onMenu : onChoose; action != nullptr)
            action();
    }
};

/** The whole window content: the file menu, transport and patterns, the sound browser,
    the channel rack, under it the playlist, piano roll or mixer, and a message line.
    Owns the engine, the project and the audio device. */
class MainView : public juce::Component,
                 public juce::DragAndDropContainer,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit MainView (bool useSoundCard = true);          // tests run without one, silently
    ~MainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void requestClose (std::function<void()> quit)          { actions.close (std::move (quit)); }
    bool hasUnsavedChanges() const                          { return session.isDirty(); }

    bool keyStateChanged (bool isKeyDown) override;
    void checkpoint();                                     // what changed since the last one can be undone
    void tick()                                            { timerCallback(); }
    juce::String statusText() const                        { return message.getText(); }
    bool isHelpShown() const                               { return help.isVisible(); }

    void showDemoBeat();                                   // a simple beat in P1, for pictures of the window
    void waitForBackgroundWork();                          // for those pictures: sounds and list in place
    void openSomeSounds();                                 // once, for the same pictures
    bool putPlugin (const juce::File&);                    // on the selected channel if empty, else a new one
    bool openProject (const juce::File&);
    void startMcpIfRemembered();                           // control by Claude, if left switched on
    juce::String answerMcp (const juce::String&);          // one MCP message, on the window thread
    void chooseSound (const juce::File&);                  // a double click on it in the browser

private:
    struct EngineSource : juce::AudioSource
    {
        explicit EngineSource (Engine& e) : engine (e) {}

        void prepareToPlay (int blockSize, double sampleRate) override { engine.prepare (sampleRate, blockSize); }
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            // A view of the device buffer: nothing is copied or allocated.
            juce::AudioBuffer<float> block (info.buffer->getArrayOfWritePointers(),
                                            info.buffer->getNumChannels(),
                                            info.startSample, info.numSamples);
            engine.process (block);
        }

        Engine& engine;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;   // the audio device changed
    void timerCallback() override;                                     // position display, background results
    void togglePlay();
    void choosePattern (int pattern);
    void chooseSample();
    void showPluginMenu();
    void switchMcp (bool on);
    void showAllAgain();                                   // after undo, or after Claude changed something
    void takeBack (bool redo);
    void choosePluginFolder();
    juce::Array<juce::File> pluginFolders() const;
    bool openPluginWindow();                               // of the selected channel
    juce::String missingPluginText (const ChannelStrip&) const;
    void load (int index, const juce::File&, bool playWhenReady);   // index in the channel list
    void dropSound (int index, const juce::File&);         // index past the end: a new channel
    void addChannel();
    void removeChannel (int index);
    void channelsChanged();
    void openRoll();                                       // for the selected channel
    void openMixer();
    void showPlaylist();                                   // instead of the piano roll or the mixer
    void chooseExportFile();
    void exportTo (juce::File);
    void setSongMode (bool);
    void showMode();                                       // PAT or SONG lit
    void showFileMenu();
    void showPatternMenu (int pattern);
    void giveDefaultKit();
    void loadProjectSounds();
    void projectReplaced();                                // after New or Open
    void showTitle();                                      // project name in the window's title bar
    ProjectActions::Dialogs projectDialogs();
    void browseForProject (bool saving, std::function<void (juce::File)>);
    void collectResults();                                 // from the loader and the folder scan
    void scanFolders();
    void chooseFolder();
    void showChannel();                                    // the header follows the selected channel
    void showMessage (const juce::String&);
    void refreshMessage();

    PluginHost pluginHost;                                 // outlives the engine, which holds the plugins
    Engine engine;
    EngineSource source { engine };
    juce::AudioDeviceManager devices;
    DeviceKeeper keeper { devices };
    juce::AudioSourcePlayer player;
    StatusLine status;

    juce::TextButton fileButton { "Plik" }, playButton { "Play" }, patButton { "PAT" }, songButton { "SONG" },
                     mixerButton { "Mikser" };
    juce::Slider tempo;
    juce::Label position;
    std::array<PatternButton, Engine::numPatterns> patternButtons;
    juce::Label rackTitle, soundName, message;
    juce::TextButton loadButton, pluginButton { "Wtyczka..." }, helpButton { "?" };
    ChannelList channels { engine };
    RackView rack { engine, channels };
    juce::Viewport rackViewport;
    PianoRollView pianoRoll { engine };
    PlaylistView playlist { engine };
    MixerView mixer { engine, channels };
    PluginWindows pluginWindows { engine };
    ProjectSession session { engine, channels };
    ProjectActions actions { session, projectDialogs() };
    juce::Rectangle<int> rackArea;                         // the panel behind the rack
    BrowserModel browserModel;
    BrowserView browser { browserModel };
    BackgroundLoader loader;
    LibraryScan scan;
    std::array<bool, Engine::maxChannels> playWhenReady {};   // by engine slot
    bool packsOpened = false;
    std::unique_ptr<juce::FileChooser> chooser, projectChooser;
    int titleWait = 0;                                     // timer ticks until the title is checked
    juce::File lastFolder;
    bool silentHint = false;                               // "nothing to hear" is on screen
    bool spaceHeld = false;                                // a held key repeats: act once
    int messageAge = 0;                                    // timer ticks the note has been shown
    History history { engine, channels };
    HelpView help;
    juce::TooltipWindow tooltips { this, 500 };
    McpServer mcp { [this] (const juce::String& m) { return answerMcp (m); } };   // last: stops first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainView)
};
