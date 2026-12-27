#include "MainView.h"
#include "model/WavExport.h"
#include "model/Files.h"
#include "Channels.h"
#include "DefaultKit.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int barHeight = 60;
    constexpr int statusHeight = 32;
    constexpr int margin = 12;
    constexpr int headerHeight = 40;
    constexpr int browserWidth = 228;
    constexpr int previewTarget = -1;
    constexpr int minPanelHeight = 240;          // playlist or piano roll
    constexpr int minMixerHeight = 300;          // faders need room to move

    juce::File drumPacks()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("claude music master")
                   .getChildFile ("drumkits");
    }

    juce::File projectsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("44beats studio");
    }

    juce::File pluginFolderList()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("44beats studio")
                   .getChildFile ("plugin-folders.txt");
    }

    juce::File browserSettings()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("44beats studio")
                   .getChildFile ("browser.txt");
    }

    juce::Rectangle<int> belowBar (juce::Rectangle<int> window)
    {
        window.removeFromTop (barHeight);
        window.removeFromBottom (statusHeight);
        return window.reduced (margin);
    }
}

MainView::MainView (bool useSoundCard) : browserModel (browserSettings())
{
    setWantsKeyboardFocus (true);

    playButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    playButton.setColour (juce::TextButton::textColourOffId, colours::background);
    playButton.onClick = [this] { grabKeyboardFocus(); togglePlay(); };
    fileButton.onClick = [this] { grabKeyboardFocus(); showFileMenu(); };
    patButton.onClick = [this] { grabKeyboardFocus(); setSongMode (false); };
    songButton.onClick = [this] { grabKeyboardFocus(); setSongMode (true); };
    mixerButton.onClick = [this]
    {
        grabKeyboardFocus();

        if (mixer.isVisible())
            showPlaylist();
        else
            openMixer();
    };
    mixer.onEdit = [this]
    {
        rack.syncControls();
        titleWait = juce::jmin (titleWait, 3);     // soon, not on every step of a drag
    };

    tempo.setSliderStyle (juce::Slider::LinearHorizontal);
    tempo.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 80, 28);
    tempo.setRange (60.0, 200.0, 1.0);
    tempo.setTextValueSuffix (" BPM");
    tempo.onValueChange = [this] { engine.setBpm (tempo.getValue()); };
    tempo.setValue (140.0, juce::sendNotificationSync);

    fileButton.setTooltip (utf8 ("Nowy, otwórz, zapisz, eksport, cofnij"));
    playButton.setTooltip (utf8 ("Play / Stop (Spacja)"));
    patButton.setTooltip (utf8 ("Gra w kółko wybrany pattern (L)"));
    songButton.setTooltip (utf8 ("Gra utwór z playlisty (L)"));
    mixerButton.setTooltip (utf8 ("Głośność i efekty (F9)"));
    tempo.setTooltip (utf8 ("Tempo: przeciągnij albo kliknij liczbę i wpisz"));
    pluginButton.setTooltip (utf8 ("Instrumenty VST3, np. Surge XT"));
    helpButton.setTooltip (utf8 ("Pomoc i skróty (F1)"));
    helpButton.onClick = [this] { grabKeyboardFocus(); help.setVisible (true); help.toFront (false); };

    position.setJustificationType (juce::Justification::centred);
    position.setColour (juce::Label::backgroundColourId, colours::background);
    position.setColour (juce::Label::textColourId, juce::Colour (0xffa9d8c6));

    for (int p = 0; p < Engine::numPatterns; ++p)
    {
        auto& button = patternButtons[(size_t) p];
        button.setButtonText ("P" + juce::String (p + 1));
        button.setColour (juce::TextButton::buttonOnColourId, patternColour (p));
        button.setTooltip (utf8 ("Pattern ") + juce::String (p + 1) + utf8 (". Prawy klik: kopiuj albo wyczyść."));
        button.onChoose = [this, p] { grabKeyboardFocus(); choosePattern (p); };
        button.onMenu = [this, p] { grabKeyboardFocus(); showPatternMenu (p); };
    }

    loadButton.setButtonText (utf8 ("Wczytaj dźwięk"));
    loadButton.onClick = [this]
    {
        const auto& strip = channels[rack.selectedChannel()];

        switch (holds (engine, strip))
        {
            case Holds::plugin:         openPluginWindow(); break;
            case Holds::missingPlugin:  showMessage (missingPluginText (strip)); break;
            case Holds::sound:
            case Holds::nothing:        chooseSample(); break;
        }
    };
    pluginButton.onClick = [this] { grabKeyboardFocus(); showPluginMenu(); };
    session.makePlugin = [this] (const juce::String& description, const juce::MemoryBlock& state, juce::String& error)
    {
        juce::MouseCursor::showWaitCursor();
        std::shared_ptr<Instrument> restored = pluginHost.restore (description, state, error, pluginFolders());
        juce::MouseCursor::hideWaitCursor();
        return restored;
    };

    rackTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    soundName.setColour (juce::Label::textColourId, colours::muted);
    message.setColour (juce::Label::textColourId, colours::muted);

    rack.onChannelChosen = [this] (int) { grabKeyboardFocus(); showChannel(); openRoll(); };
    rack.onEdit = [this] { pianoRoll.grid().repaint(); };
    pianoRoll.onEdit = [this] { rack.repaint(); };
    playlist.onEdit = [this] { titleWait = juce::jmin (titleWait, 3); };

    actions.onReplaced = [this] { projectReplaced(); };
    actions.onSaved = [this]
    {
        showMessage (utf8 ("Zapisano: ") + session.file().getFileName());
        showTitle();
    };
    actions.onProblem = [this] (const juce::String& text)
    {
        showMessage (text);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle ("44beats studio")
                                          .withMessage (text)
                                          .withButton (juce::MessageBoxButtonOptions { "OK", 0 })
                                          .withAssociatedComponent (this),
                                      nullptr);
    };
    pianoRoll.onClose = [this] { grabKeyboardFocus(); showPlaylist(); };
    pianoRoll.onToolChosen = [this] (NoteType type)
    {
        grabKeyboardFocus();
        showMessage (type == NoteType::slide
                         ? utf8 ("Slide: grający dźwięk prześlizgnie się do tej wysokości. Wstaw go po zwykłej nucie.")
                         : type == NoteType::normal
                             ? juce::String()
                             : utf8 ("Rolka: dźwięk powtórzy się ") + juce::String ((int) type - (int) NoteType::roll2 + 2)
                                   + utf8 (" razy w każdym kroku nuty."));
    };
    rack.onFileDropped = [this] (int index, const juce::File& file) { dropSound (index, file); };
    rack.onAddChannel = [this] { grabKeyboardFocus(); addChannel(); };
    rack.onRemoveChannel = [this] (int index) { removeChannel (index); };

    browser.onPreview = [this] (const juce::File& file) { loader.request (previewTarget, file); };
    browser.onChoose = [this] (const juce::File& file) { chooseSound (file); };
    browser.onStopPreview = [this] { engine.stopPreview(); };
    browser.onAddFolder = [this] { chooseFolder(); };
    browser.onFoldersChanged = [this] { scanFolders(); };
    browser.onLeaveSearch = [this] { grabKeyboardFocus(); };
    rack.onSilentChannel = [this] (int index)
    {
        if (holds (engine, channels[index]) == Holds::missingPlugin)
        {
            showMessage (missingPluginText (channels[index]));
            return;
        }

        showMessage (utf8 ("Kanał ") + channels[index].name
                     + utf8 (" nie ma dźwięku. Kliknij jego nazwę, potem „Wczytaj dźwięk”."));
    };

    // Nothing here takes the keyboard, so Space always means Play/Stop.
    juce::Array<juce::Component*> controls { &fileButton, &playButton, &patButton, &songButton, &mixerButton, &tempo, &loadButton, &pluginButton, &helpButton };

    for (auto& button : patternButtons)
        controls.add (&button);

    // A click on any of these moves the keyboard from the search box back to the window.
    for (auto* c : controls)
    {
        c->setWantsKeyboardFocus (false);
        addAndMakeVisible (c);
    }

    rackViewport.setViewedComponent (&rack, false);
    rackViewport.setScrollBarsShown (true, false);
    rackViewport.setWantsKeyboardFocus (false);
    rackViewport.getVerticalScrollBar().setWantsKeyboardFocus (false);

    for (auto* c : std::initializer_list<juce::Component*> { &position, &rackTitle, &soundName, &message,
                                                             &rackViewport, &browser })
        addAndMakeVisible (c);

    addChildComponent (pianoRoll);
    addChildComponent (mixer);
    addAndMakeVisible (playlist);
    addChildComponent (help);

    const auto packs = drumPacks();
    lastFolder = packs.isDirectory() ? packs : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    giveDefaultKit();
    session.markSaved();                   // a fresh start has nothing to save
    rack.syncControls();
    scanFolders();
    choosePattern (0);
    showMode();
    showChannel();
    timerCallback();
    startTimerHz (30);
    history.reset();

    player.setSource (&source);

    if (useSoundCard)
    {
        devices.addAudioCallback (&player);
        devices.addChangeListener (this);
        changeListenerCallback (nullptr);    // opens the sound card
    }
    else
    {
        engine.prepare (44100.0, 512);
        refreshMessage();                    // the hint line, as with a sound card
    }

    setSize (1280, 800);
}

MainView::~MainView()
{
    devices.removeChangeListener (this);
    devices.removeAudioCallback (&player);
    player.setSource (nullptr);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    g.setColour (colours::panel);
    g.fillRect (getLocalBounds().removeFromTop (barHeight));
    g.fillRect (getLocalBounds().removeFromBottom (statusHeight));
    g.setColour (colours::panel);
    g.fillRoundedRectangle (rackArea.toFloat(), 8.0f);

    juce::AttributedString title;
    title.append ("44beats ", juce::FontOptions (20.0f, juce::Font::bold), colours::text);
    title.append ("studio", juce::FontOptions (20.0f), colours::muted);
    title.setJustification (juce::Justification::centredLeft);
    title.draw (g, getLocalBounds().removeFromTop (barHeight).withTrimmedLeft (16).toFloat());
}

void MainView::resized()
{
    auto area = getLocalBounds();

    auto bar = area.removeFromTop (barHeight).reduced (margin);
    bar.removeFromLeft (148);                       // the title
    fileButton.setBounds (bar.removeFromLeft (56));
    bar.removeFromLeft (10);
    playButton.setBounds (bar.removeFromLeft (76));
    bar.removeFromLeft (6);
    patButton.setBounds (bar.removeFromLeft (48));
    bar.removeFromLeft (2);
    songButton.setBounds (bar.removeFromLeft (56));
    bar.removeFromLeft (10);
    tempo.setBounds (bar.removeFromLeft (170));
    bar.removeFromLeft (10);
    position.setBounds (bar.removeFromLeft (72));
    bar.removeFromLeft (10);

    // The patterns in two rows of four.
    for (int p = 0; p < Engine::numPatterns; ++p)
    {
        constexpr int inRow = Engine::numPatterns / 2, width = 34, gap = 3;
        const int height = (bar.getHeight() - gap) / 2;
        patternButtons[(size_t) p].setBounds (bar.getX() + (p % inRow) * (width + gap),
                                              bar.getY() + (p / inRow) * (height + gap), width, height);
    }

    bar.removeFromLeft (Engine::numPatterns / 2 * 37 + 7);
    mixerButton.setBounds (bar.removeFromLeft (68));
    bar.removeFromLeft (6);
    helpButton.setBounds (bar.removeFromLeft (30));
    help.setBounds (getLocalBounds());

    message.setBounds (getLocalBounds().removeFromBottom (statusHeight).reduced (margin, 4));
    browser.setBounds (belowBar (getLocalBounds()).removeFromLeft (browserWidth));

    auto right = belowBar (getLocalBounds());
    right.removeFromLeft (browserWidth + margin);

    // The rack takes what its channels need and leaves room for the panel under it.
    const int content = rack.preferredHeight();
    const int room = juce::jmax (3 * RackView::rowHeight,
                                 right.getHeight() - headerHeight - 8 - margin
                                     - (mixer.isVisible() ? minMixerHeight : minPanelHeight));
    const int visible = juce::jmin (content, room);
    rackArea = right.removeFromTop (headerHeight + visible + 8);

    auto panel = rackArea.reduced (margin, 0);
    auto header = panel.removeFromTop (headerHeight).reduced (0, 6);
    rackTitle.setBounds (header.removeFromLeft (200));
    loadButton.setBounds (header.removeFromRight (132));
    header.removeFromRight (8);
    pluginButton.setBounds (header.removeFromRight (104));
    header.removeFromRight (12);
    soundName.setBounds (header);
    soundName.setJustificationType (juce::Justification::centredRight);
    rackViewport.setBounds (panel.removeFromTop (visible));
    rack.setSize (rackViewport.getWidth() - (content > visible ? rackViewport.getScrollBarThickness() : 0), content);

    right.removeFromTop (margin);
    pianoRoll.setBounds (right);
    playlist.setBounds (right);
    mixer.setBounds (right);
}

void MainView::openRoll()
{
    const auto& strip = channels[rack.selectedChannel()];
    playlist.setVisible (false);
    mixer.setVisible (false);
    pianoRoll.setVisible (true);
    mixerButton.setToggleState (false, juce::dontSendNotification);
    resized();                        // the size first, so the roll can centre itself
    pianoRoll.show (strip.slot, strip.name, juce::Colour (strip.colour));
    repaint();
    refreshMessage();
}

void MainView::openMixer()
{
    playlist.setVisible (false);
    pianoRoll.setVisible (false);
    mixer.sync();
    mixer.setVisible (true);
    mixerButton.setToggleState (true, juce::dontSendNotification);
    resized();
    repaint();
    refreshMessage();
}

void MainView::showPlaylist()
{
    pianoRoll.setVisible (false);
    mixer.setVisible (false);
    playlist.setVisible (true);
    mixerButton.setToggleState (false, juce::dontSendNotification);
    resized();
    repaint();
    refreshMessage();
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (help.isVisible() && (key == juce::KeyPress::escapeKey || key == juce::KeyPress::F1Key))
    {
        help.setVisible (false);
        return true;
    }

    if (key == juce::KeyPress::F1Key)
    {
        help.setVisible (true);
        help.toFront (false);
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        engine.stopPreview();
        return true;
    }

    constexpr auto ctrl = juce::ModifierKeys::commandModifier;

    if (key == juce::KeyPress ('z', ctrl, 0))
        takeBack (false);
    else if (key == juce::KeyPress ('y', ctrl, 0) || key == juce::KeyPress ('z', ctrl | juce::ModifierKeys::shiftModifier, 0))
        takeBack (true);
    else if (key == juce::KeyPress ('s', ctrl | juce::ModifierKeys::shiftModifier, 0))
        actions.saveAs();
    else if (key == juce::KeyPress ('s', ctrl, 0))
        actions.save();
    else if (key == juce::KeyPress ('o', ctrl, 0))
        actions.open();
    else if (key == juce::KeyPress ('n', ctrl, 0))
        actions.startNew();
    else if (key == juce::KeyPress ('l'))
        setSongMode (! engine.isSongMode());
    else if (key == juce::KeyPress ('e', ctrl, 0))
        chooseExportFile();
    else if (key == juce::KeyPress::F5Key)
        showPlaylist();
    else if (key == juce::KeyPress::F9Key)
    {
        if (mixer.isVisible())
            showPlaylist();
        else
            openMixer();
    }
    else if (key == juce::KeyPress::F7Key)
    {
        if (pianoRoll.isVisible())
            showPlaylist();
        else
            openRoll();
    }
    else if (key == juce::KeyPress::spaceKey)
    {
        if (! spaceHeld)
            togglePlay();

        spaceHeld = true;
    }
    else
        return false;

    return true;
}

void MainView::showDemoBeat()
{
    const auto put = [this] (int channel, std::initializer_list<int> steps)
    {
        for (const int step : steps)
            engine.setStep (0, channel, step, true);
    };

    put (0, { 0, 7, 10 });
    put (1, { 4, 12 });
    put (2, { 0, 2, 4, 6, 8, 10, 12, 14 });
    engine.setNote (0, 2, 11, 0, { 1, NoteType::roll2 });
    engine.setNote (0, 2, 15, 0, { 1, NoteType::roll3 });

    engine.setNote (0, 3, 0, 0, { 6 });                        // 808 with a slide and a second line
    engine.setNote (0, 3, 4, 7, { 2, NoteType::slide });
    engine.setNote (0, 3, 7, -2, { 3 });
    engine.setNote (0, 3, 10, 3, {});
    engine.setNote (0, 3, 14, -5, { 2 });

    engine.copyPattern (0, 1);
    engine.setStep (1, 1, 15, true);
    engine.setNote (2, 2, 0, 0, { 4, NoteType::roll4 });

    for (int bar = 0; bar < 8; ++bar)
        engine.setClip (0, bar, bar < 4 ? 0 : 1);

    for (int bar = 4; bar < 12; bar += 2)
        engine.setClip (1, bar, 2);

    engine.setClip (2, 8, 0);
    engine.setEffect (1, Effect::reverb, true);
    engine.setEffect (3, Effect::drive, true);
    engine.setEffect (3, Effect::sidechain, true);
    engine.setEffect (4, Effect::echo, true);
    engine.setFilter (2, 0.7f);
    session.markSaved();
    history.reset();
    rack.select (3);
    showChannel();
    rack.repaint();
    playlist.refresh();
}

void MainView::waitForBackgroundWork()
{
    for (int tries = 0; tries < 5000 && (loader.isBusy() || scan.isBusy()); ++tries)
    {
        collectResults();
        juce::Thread::sleep (2);
    }

    collectResults();                     // what finished before the first look
}

void MainView::openSomeSounds()
{
    // Open down to some sounds, for the picture.
    for (int row = 1; row < 5 && row < browser.getNumRows(); ++row)
        browser.clickRow (row, 0);
}

void MainView::collectResults()
{
    SoundIndex found;

    if (scan.take (found))
    {
        browserModel.setIndex (std::move (found));

        // The packs folder starts open, so the packs are there without a click.
        if (! packsOpened && drumPacks().isDirectory())
        {
            browserModel.toggleFolder (drumPacks().getFileName());
            packsOpened = true;
        }

        browser.setScanning (false);
        browser.refresh();
    }

    BackgroundLoader::Loaded item;

    while (loader.take (item))
    {
        if (item.result.failed())
        {
            showMessage (item.result.getErrorMessage());
        }
        else if (item.target == previewTarget)
        {
            engine.preview (std::move (item.sample));
        }
        else if (const int index = channels.indexOfSlot (item.target); index >= 0)
        {
            engine.setSample (item.target, std::move (item.sample));
            pluginWindows.sync();                          // the sound may have replaced a plugin
            const auto nameBefore = channels[index].name;
            channels.setSound (index, item.file);
            showChannel();
            rack.repaint();

            if (channels[index].name != nameBefore)
                mixer.rebuild();

            if (pianoRoll.isVisible() && pianoRoll.channelSlot() == item.target)
                pianoRoll.show (item.target, channels[index].name, juce::Colour (channels[index].colour));

            if (playWhenReady[(size_t) item.target])
            {
                showMessage ({});
                engine.audition (item.target);
            }
        }
    }
}

void MainView::scanFolders()
{
    juce::Array<juce::File> folders;

    if (drumPacks().isDirectory())
        folders.add (drumPacks());

    for (const auto& folder : browserModel.extraFolders())
        folders.addIfNotAlreadyThere (folder);

    browser.setScanning (true);
    scan.start (std::move (folders));
}

void MainView::chooseFolder()
{
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Wybierz folder z dźwiękami"), lastFolder);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& finished)
                          {
                              const auto folder = finished.getResult();

                              if (folder.isDirectory())
                              {
                                  browserModel.addFolder (folder);
                                  browser.refresh();
                                  scanFolders();
                              }

                              grabKeyboardFocus();
                          });
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    status.setDeviceMissing (! keeper.check());
    refreshMessage();
}

void MainView::timerCallback()
{
    collectResults();

    // A change is one step for undo once the mouse lets go and its sounds are in.
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && ! loader.isBusy())
        history.commit();

    if (spaceHeld && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey))
        spaceHeld = false;

    if (! silentHint && status.hasNote() && ++messageAge > 450)     // about 15 seconds
        showMessage ({});

    const int step = engine.getPlayingStep();
    const int bar = engine.getPlayingBar();
    position.setText (step < 0 ? juce::String ("-")
                          : bar >= 0 ? "takt " + juce::String (bar + 1)
                                     : juce::String (step + 1) + " / 16",
                      juce::dontSendNotification);

    if (--titleWait <= 0)
        showTitle();

    pluginWindows.sync();

    if (mixer.isVisible())
        mixer.sync();                       // the rack's knobs move the same settings

    if (silentHint && (! engine.isPlaying() || engine.somethingToHear()))
    {
        silentHint = false;
        showMessage ({});
    }
}

void MainView::togglePlay()
{
    if (! engine.isPlaying())
    {
        bool anySound = false;

        for (const auto& strip : channels.strips())
            anySound = anySound || engine.hasSound (strip.slot);

        if (! anySound)
        {
            showMessage (utf8 ("Najpierw wczytaj dźwięk, potem naciśnij Play."));
            return;
        }
    }

    engine.setPlaying (! engine.isPlaying());
    playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");

    silentHint = engine.isPlaying() && ! engine.somethingToHear();

    if (silentHint)
        showMessage (engine.isSongMode()
                         ? utf8 ("W playliście nic nie słychać: wstaw na ścieżkę pattern, który ma kroki.")
                         : utf8 ("W tym patternie nic nie słychać: wstaw kroki na kanale, który ma dźwięk."));
}

void MainView::choosePattern (int pattern)
{
    engine.setPattern (pattern);

    for (int p = 0; p < Engine::numPatterns; ++p)
        patternButtons[(size_t) p].setToggleState (p == pattern, juce::dontSendNotification);

    rackTitle.setText ("Channel rack: Pattern " + juce::String (pattern + 1), juce::dontSendNotification);
    rack.refresh();
    playlist.refresh();
}

void MainView::setSongMode (bool song)
{
    if (engine.isSongMode() == song)
        return;

    engine.setPlaying (false);                     // as in the mock-up: switching stops
    playButton.setButtonText ("Play");
    engine.setSongMode (song);
    silentHint = false;
    showMode();
    showMessage (song ? utf8 ("SONG: Play gra utwór ułożony w playliście.")
                      : utf8 ("PAT: Play gra w kółko wybrany pattern."));
}

void MainView::showMode()
{
    patButton.setToggleState (! engine.isSongMode(), juce::dontSendNotification);
    songButton.setToggleState (engine.isSongMode(), juce::dontSendNotification);
}

void MainView::showPatternMenu (int target)
{
    const int from = engine.getPattern();
    juce::PopupMenu menu;
    menu.addItem (1, utf8 ("Skopiuj tu Pattern ") + juce::String (from + 1)
                         + utf8 (" (zastąpi nuty w P") + juce::String (target + 1) + ")",
                  from != target);
    menu.addItem (2, utf8 ("Wyczyść nuty w P") + juce::String (target + 1));

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (patternButtons[(size_t) target]),
                        [safe = juce::Component::SafePointer<MainView> (this), from, target] (int chosen)
                        {
                            if (safe == nullptr || chosen <= 0)
                                return;

                            if (chosen == 1)
                                safe->engine.copyPattern (from, target);
                            else
                                safe->engine.clearPattern (target);

                            safe->choosePattern (target);
                            safe->rack.repaint();
                            safe->pianoRoll.grid().repaint();
                        });
}

void MainView::showFileMenu()
{
    juce::PopupMenu menu;
    const auto add = [&menu] (int id, const juce::String& text, const juce::String& keys)
    {
        juce::PopupMenu::Item item (text);
        item.itemID = id;
        item.shortcutKeyDescription = keys;
        menu.addItem (std::move (item));
    };

    add (1, "Nowy", "Ctrl+N");
    add (2, utf8 ("Otwórz..."), "Ctrl+O");
    add (3, "Zapisz", "Ctrl+S");
    add (4, "Zapisz jako...", "Ctrl+Shift+S");
    menu.addSeparator();
    add (5, "Eksportuj WAV...", "Ctrl+E");
    menu.addSeparator();
    add (7, utf8 ("Cofnij"), "Ctrl+Z");
    add (8, utf8 ("Przywróć"), "Ctrl+Y");
    menu.addSeparator();
    add (9, "Pomoc", "F1");
    menu.addItem (6, "Sterowanie przez Claude (MCP)", true, mcp.port() != 0);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton),
                        [safe = juce::Component::SafePointer<MainView> (this)] (int chosen)
                        {
                            if (safe == nullptr)
                                return;

                            if (chosen == 1)       safe->actions.startNew();
                            else if (chosen == 2)  safe->actions.open();
                            else if (chosen == 3)  safe->actions.save();
                            else if (chosen == 4)  safe->actions.saveAs();
                            else if (chosen == 5)  safe->chooseExportFile();
                            else if (chosen == 6)  safe->switchMcp (safe->mcp.port() == 0);
                            else if (chosen == 7)  safe->takeBack (false);
                            else if (chosen == 8)  safe->takeBack (true);
                            else if (chosen == 9)  safe->keyPressed (juce::KeyPress (juce::KeyPress::F1Key));
                        });
}

void MainView::chooseExportFile()
{
    if (loader.isBusy())
    {
        showMessage (utf8 ("Poczekaj chwilę: dźwięki jeszcze się wczytują."));
        return;
    }

    if (! engine.somethingToHear())
    {
        showMessage (utf8 ("Nie ma czego eksportować: w tym, co gra Play, nic nie słychać."));
        return;
    }

    const auto folder = projectsFolder();
    folder.createDirectory();
    const auto name = session.file() == juce::File() ? juce::String ("Nowy bit")
                                                     : session.file().getFileNameWithoutExtension();

    chooser = std::make_unique<juce::FileChooser> (utf8 ("Eksportuj do WAV"), folder.getChildFile (name + ".wav"), "*.wav");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& finished)
                          {
                              const auto file = finished.getResult();

                              if (file != juce::File())
                                  exportTo (file);

                              grabKeyboardFocus();
                          });
}

void MainView::exportTo (juce::File file)
{
    file = withEnding (file, "wav");

    juce::MouseCursor::showWaitCursor();
    const auto result = exportWav (engine, channels, file, session.makePlugin);
    juce::MouseCursor::hideWaitCursor();

    if (result.failed())
        actions.onProblem (result.getErrorMessage());
    else
    {
        const auto left = leftOutOfExport (engine, channels);
        showMessage (utf8 ("Zapisano WAV: ") + file.getFileName()
                     + (engine.isSongMode() ? utf8 (" (cały utwór).") : utf8 (" (pattern 4 razy)."))
                     + (left.isEmpty() ? juce::String()
                                       : utf8 (" Bez kanałów z brakującą wtyczką: ") + left.joinIntoString (", ") + "."));
    }
}

void MainView::giveDefaultKit()
{
    const auto kit = defaultKit (drumPacks());

    for (int i = 0; i < Engine::defaultChannels; ++i)
        if (kit[(size_t) i] != juce::File())
        {
            channels.setSound (i, kit[(size_t) i]);    // part of the project from the start
            load (i, kit[(size_t) i], false);
        }
}

void MainView::loadProjectSounds()
{
    juce::StringArray missing, plugins;

    for (int i = 0; i < channels.size(); ++i)
    {
        const auto file = channels[i].sound;

        if (channels[i].plugin.isNotEmpty() && engine.getInstrument (channels[i].slot) == nullptr)
            plugins.add (pluginName (channels[i]));

        if (file == juce::File())
            continue;

        if (file.existsAsFile())
            load (i, file, false);
        else
            missing.add (file.getFileName());
    }

    juce::StringArray notes;

    if (! missing.isEmpty())
        notes.add (utf8 ("Brakuje plików dźwięków: ") + missing.joinIntoString (", ")
                   + utf8 (". Wczytaj dźwięk na te kanały jeszcze raz."));

    if (! plugins.isEmpty())
        notes.add (utf8 ("Nie udało się wczytać wtyczek: ") + plugins.joinIntoString (", ")
                   + utf8 (". Ich ustawienia zostają w projekcie: wybierz tę wtyczkę z „Wtyczka...” na jej kanale."));

    if (! notes.isEmpty())
        showMessage (notes.joinIntoString (" "));
}

void MainView::projectReplaced()
{
    engine.setPlaying (false);
    engine.stopPreview();
    playButton.setButtonText ("Play");
    silentHint = false;

    // Sounds still on their way belong to the project that was closed.
    for (int slot = 0; slot < Engine::maxChannels; ++slot)
        loader.cancel (slot);

    playWhenReady.fill (false);
    showMessage ({});

    if (session.file() == juce::File())
    {
        giveDefaultKit();
        session.markSaved();
    }
    else
    {
        loadProjectSounds();
    }

    rack.rebuild();
    rack.syncControls();
    rack.select (0);
    rackViewport.setViewPosition (0, 0);
    tempo.setValue (engine.getBpm(), juce::dontSendNotification);
    choosePattern (engine.getPattern());
    showMode();
    mixer.rebuild();
    pluginWindows.sync();
    showPlaylist();
    playlist.showStart();
    showChannel();
    history.reset();
    showTitle();
}

void MainView::showTitle()
{
    titleWait = 15;                                // about twice a second

    // Reading a plugin's settings takes a moment, so with plugins look less often.
    for (const auto& strip : channels.strips())
        if (strip.plugin.isNotEmpty())
            titleWait = 60;

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        const auto name = session.file() == juce::File() ? juce::String ("Bez nazwy")
                                                         : session.file().getFileNameWithoutExtension();
        const auto title = name + (session.isDirty() ? " *" : "") + " - 44beats studio";

        if (window->getName() != title)
            window->setName (title);
    }
}

ProjectActions::Dialogs MainView::projectDialogs()
{
    const juce::Component::SafePointer<MainView> safe (this);
    using Answer = ProjectActions::Answer;

    return {
        [safe] (std::function<void (Answer)> reply)
        {
            const auto options = juce::MessageBoxOptions()
                                     .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                     .withTitle ("Niezapisane zmiany")
                                     .withMessage (utf8 ("Zapisać zmiany w projekcie?"))
                                     .withButton (juce::MessageBoxButtonOptions { "Zapisz", 1 }.setPreferredAction())
                                     .withButton (juce::MessageBoxButtonOptions { "Nie zapisuj", 2 })
                                     .withButton (juce::MessageBoxButtonOptions { "Anuluj", 0 }
                                                      .setRole (juce::MessageBoxButtonRole::cancel))
                                     .withAssociatedComponent (safe.getComponent());

            juce::AlertWindow::showAsync (options, [safe, reply] (int result)
            {
                if (safe != nullptr)
                    reply (result == 1 ? Answer::save : result == 2 ? Answer::discard : Answer::cancel);
            });
        },
        [safe] (std::function<void (juce::File)> reply) { safe->browseForProject (false, std::move (reply)); },
        [safe] (std::function<void (juce::File)> reply) { safe->browseForProject (true, std::move (reply)); }
    };
}

void MainView::browseForProject (bool saving, std::function<void (juce::File)> reply)
{
    const auto folder = projectsFolder();

    if (saving)
        folder.createDirectory();

    const auto start = session.file() != juce::File() ? session.file()
                           : saving ? folder.getChildFile ("Nowy bit.44beats") : folder;

    projectChooser = std::make_unique<juce::FileChooser> (saving ? utf8 ("Zapisz projekt") : utf8 ("Otwórz projekt"),
                                                          start, "*.44beats");

    const int mode = juce::FileBrowserComponent::canSelectFiles
                      | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                                : (int) juce::FileBrowserComponent::openMode);

    projectChooser->launchAsync (mode, [safe = juce::Component::SafePointer<MainView> (this), reply]
                                        (const juce::FileChooser& finished)
    {
        // Answered a moment later: the answer may open the next dialog, which replaces this chooser.
        juce::MessageManager::callAsync ([safe, reply, file = finished.getResult()]
        {
            if (safe == nullptr)
                return;

            reply (file);
            safe->grabKeyboardFocus();
        });
    });
}

void MainView::chooseSample()
{
    const int slot = channels[rack.selectedChannel()].slot;
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Wybierz dźwięk: ") + channels[rack.selectedChannel()].name,
                                                   lastFolder, "*.wav;*.aif;*.aiff;*.flac;*.mp3");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, slot] (const juce::FileChooser& finished)
                          {
                              const auto file = finished.getResult();

                              if (file != juce::File())
                              {
                                  lastFolder = file.getParentDirectory();
                                  load (channels.indexOfSlot (slot), file, true);
                              }

                              grabKeyboardFocus();
                          });
}

juce::Array<juce::File> MainView::pluginFolders() const
{
    auto folders = PluginHost::systemFolders();

    // Next to the drum packs there may be a portable Surge XT.
    folders.add (drumPacks().getSiblingFile ("surge"));

    juce::StringArray added;
    pluginFolderList().readLines (added);

    for (const auto& line : added)
        if (juce::File::isAbsolutePath (line))
            folders.addIfNotAlreadyThere (juce::File (line));

    return folders;
}

void MainView::showPluginMenu()
{
    const auto found = PluginHost::find (pluginFolders());
    juce::PopupMenu menu;

    for (int i = 0; i < found.size(); ++i)
        menu.addItem (i + 1, found[i].getFileNameWithoutExtension());

    if (found.isEmpty())
        menu.addItem (1, utf8 ("Nie znaleziono wtyczek VST3"), false);

    constexpr int addFolder = 100000;
    menu.addSeparator();
    menu.addItem (addFolder, utf8 ("Dodaj folder z wtyczkami..."));

    juce::StringArray added;
    pluginFolderList().readLines (added);
    added.removeEmptyStrings();

    if (! added.isEmpty())
    {
        juce::PopupMenu remove;

        for (int i = 0; i < added.size(); ++i)
            remove.addItem (addFolder + 1 + i, added[i]);

        menu.addSubMenu (utf8 ("Usuń folder z listy (pliki zostają)"), remove);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pluginButton),
                        [safe = juce::Component::SafePointer<MainView> (this), found, added] (int chosen)
                        {
                            if (safe == nullptr || chosen <= 0)
                                return;

                            if (chosen == addFolder)
                            {
                                safe->choosePluginFolder();
                            }
                            else if (chosen > addFolder)
                            {
                                auto kept = added;
                                kept.remove (chosen - addFolder - 1);
                                pluginFolderList().replaceWithText (kept.isEmpty() ? juce::String()
                                                                                  : kept.joinIntoString ("\n") + "\n");
                            }
                            else if (chosen <= found.size() && safe->putPlugin (found[chosen - 1]))
                            {
                                safe->openPluginWindow();
                            }
                        });
}

void MainView::choosePluginFolder()
{
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Wybierz folder z wtyczkami VST3"), lastFolder);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& finished)
                          {
                              const auto folder = finished.getResult();

                              if (folder.isDirectory())
                              {
                                  pluginFolderList().getParentDirectory().createDirectory();
                                  pluginFolderList().appendText (folder.getFullPathName() + "\n");
                                  showMessage (utf8 ("Dodano folder. Kliknij „Wtyczka...”, żeby wybrać wtyczkę."));
                              }

                              grabKeyboardFocus();
                          });
}

bool MainView::putPlugin (const juce::File& file)
{
    juce::String error;
    juce::MouseCursor::showWaitCursor();
    std::shared_ptr<PluginInstrument> plugin = pluginHost.load (file, error);
    juce::MouseCursor::hideWaitCursor();

    if (plugin == nullptr)
    {
        actions.onProblem (error);
        return false;
    }

    // Onto the selected channel when there is nothing on it to lose, else onto a new one.
    int index = rack.selectedChannel();
    const auto use = holds (engine, channels[index]);
    const bool comingBack = use == Holds::missingPlugin
                            && PluginHost::samePlugin (channels[index].plugin, plugin->description());

    if (comingBack)
    {
        plugin->setState (channels[index].pluginState);     // the plugin this channel was waiting for
    }
    else if (use != Holds::nothing)
    {
        index = channels.add();

        if (index < 0)
        {
            showMessage (utf8 ("Nie ma już wolnego kanału: usuń któryś i spróbuj jeszcze raz."));
            return false;
        }

        rack.rebuild();
    }

    const int slot = channels[index].slot;
    loader.cancel (slot);
    playWhenReady[(size_t) slot] = false;
    channels.setPlugin (index, plugin, plugin->description(), plugin->name());

    rack.select (index);
    rack.repaint();
    channelsChanged();
    rackViewport.setViewPosition (0, juce::jmax (0, index * RackView::rowHeight - rackViewport.getHeight() / 2));

    if (pianoRoll.isVisible())
        openRoll();

    showMessage ((channels[index].name == plugin->name()
                      ? utf8 ("Dodano kanał z wtyczką ") + plugin->name()
                      : plugin->name() + utf8 (" jest na kanale ") + channels[index].name)
                 + utf8 (". Kliknij nazwę kanału i wstaw nuty w piano rollu."));
    return true;
}

bool MainView::openPluginWindow()
{
    const auto& strip = channels[rack.selectedChannel()];

    if (engine.getInstrument (strip.slot) == nullptr)
        return false;

    if (pluginWindows.open (strip.slot, pluginName (strip) + " - " + strip.name, getTopLevelComponent()))
        return true;

    showMessage (utf8 ("Ta wtyczka nie ma własnego okna."));
    return false;
}

bool MainView::openProject (const juce::File& file)
{
    if (session.open (file).failed())
        return false;

    projectReplaced();
    return true;
}

void MainView::chooseSound (const juce::File& file)
{
    const auto& strip = channels[rack.selectedChannel()];

    // A double click must not throw a plugin and its settings away.
    switch (holds (engine, strip))
    {
        case Holds::plugin:
            showMessage (utf8 ("Na tym kanale jest wtyczka. Wybierz inny kanał (albo przeciągnij dźwięk na ten, żeby ją zastąpić)."));
            break;
        case Holds::missingPlugin:
            showMessage (missingPluginText (strip));
            break;
        case Holds::sound:
        case Holds::nothing:
            load (rack.selectedChannel(), file, true);
            break;
    }
}

juce::String MainView::missingPluginText (const ChannelStrip& strip) const
{
    return utf8 ("Brakuje wtyczki ") + pluginName (strip)
           + utf8 (", jej ustawienia czekają w projekcie. Dodaj jej folder przez „Wtyczka...” i otwórz projekt jeszcze raz.");
}

void MainView::load (int index, const juce::File& file, bool playIt)
{
    if (index < 0 || index >= channels.size())
        return;

    const int slot = channels[index].slot;
    playWhenReady[(size_t) slot] = playIt;
    loader.request (slot, file);      // the result is picked up by the timer
}

void MainView::dropSound (int index, const juce::File& file)
{
    if (index >= channels.size())
    {
        addChannel();
        index = rack.selectedChannel();
    }

    showChannel();

    if (pianoRoll.isVisible())
        openRoll();                 // it shows the channel the sound went to

    load (index, file, true);
}

void MainView::addChannel()
{
    const int index = channels.add();

    if (index < 0)
        return;

    rack.rebuild();
    rack.select (index);
    channelsChanged();
    rackViewport.setViewPosition (0, rack.getHeight());        // show the new row

    if (pianoRoll.isVisible())
        openRoll();
}

void MainView::removeChannel (int index)
{
    if (index < 0 || index >= channels.size())
        return;

    const int slot = channels[index].slot;

    if (channels.remove (index))
    {
        loader.cancel (slot);         // a sound still on its way must not land on a later channel
        rack.rebuild();
        channelsChanged();
    }
}

void MainView::channelsChanged()
{
    mixer.rebuild();
    pluginWindows.sync();
    resized();
    repaint();
    showChannel();

    if (pianoRoll.isVisible() && channels.indexOfSlot (pianoRoll.channelSlot()) < 0)
        openRoll();                                            // its channel is gone: show the selected one
    else
        pianoRoll.grid().repaint();
}

void MainView::showChannel()
{
    const auto& strip = channels[rack.selectedChannel()];

    const auto use = holds (engine, strip);
    const bool loaded = use == Holds::plugin;
    const auto what = loaded ? pluginName (strip) + utf8 (" (wtyczka)")
                      : use == Holds::missingPlugin ? utf8 ("brak wtyczki ") + pluginName (strip)
                      : strip.sound == juce::File() ? utf8 ("brak dźwięku")
                                                    : strip.sound.getFileName();

    soundName.setText (strip.name == pluginName (strip) && loaded ? strip.name + utf8 (" (wtyczka)")
                                                                   : strip.name + ": " + what,
                       juce::dontSendNotification);
    loadButton.setButtonText (loaded ? utf8 ("Okno wtyczki")
                              : use == Holds::missingPlugin ? utf8 ("Brak wtyczki") : utf8 ("Wczytaj dźwięk"));
    loadButton.setTooltip (loaded ? utf8 ("Otwiera okno instrumentu")
                           : use == Holds::missingPlugin ? utf8 ("Tej wtyczki nie ma na komputerze")
                                                         : utf8 ("Wybierz plik dźwiękowy dla zaznaczonego kanału"));
}

void MainView::showMessage (const juce::String& text)
{
    status.setNote (text);
    messageAge = 0;
    refreshMessage();
}

void MainView::refreshMessage()
{
    const auto text = status.text();
    const auto hint = pianoRoll.isVisible() && ! engine.hasSound (pianoRoll.channelSlot())
        ? utf8 ("Ten kanał nie ma dźwięku: dwuklik na dźwięku z lewej go doda.")
        : mixer.isVisible()
        ? utf8 ("Mikser: suwak = głośność, Filtr w lewo = przytłumiony dźwięk, dwuklik = jak było. F9: zamknij.")
        : pianoRoll.isVisible()
        ? utf8 ("Piano roll: klik = nuta, przeciągnij w prawo = długość, prawy = usuń. Spacja: Play. F5: playlista.")
        : utf8 ("Nazwa kanału: piano roll. Dźwięk: dwuklik lub przeciągnij. Spacja: Play. Ctrl+Z: cofnij. F1: pomoc.");

    message.setText (text.isNotEmpty() ? text : hint, juce::dontSendNotification);
}

static juce::File mcpSwitchFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("44beats studio").getChildFile ("mcp-on.txt");
}

void MainView::startMcpIfRemembered()
{
    if (mcpSwitchFile().existsAsFile())
        switchMcp (true);
}

void MainView::switchMcp (bool on)
{
    if (! on)
    {
        mcp.stop();
        mcpSwitchFile().deleteFile();
        showMessage (utf8 ("Sterowanie przez Claude wyłączone."));
        return;
    }

    if (! mcp.start())
    {
        showMessage (utf8 ("Nie udało się włączyć sterowania: port jest zajęty (drugie okno programu?)."));
        return;
    }

    mcpSwitchFile().create();
    showMessage (utf8 ("Claude może teraz sterować programem (tylko z tego komputera)."));
}

juce::String MainView::answerMcp (const juce::String& request)
{
    McpHost host { engine, channels,
                   [this] () -> const std::vector<SoundFile>& { return browserModel.files(); },
                   [this] (const juce::File& file)
                   {
                       if (loader.isBusy())
                           return juce::Result::fail ("Sounds are still loading, try again in a moment");

                       return exportWav (engine, channels, file, session.makePlugin);
                   },
                   [] { return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("44beats studio"); },
                   [this]
                   {
                       showAllAgain();
                       showMessage (utf8 ("Claude zmienił projekt (Ctrl+Z cofa)."));
                   },
                   [this] (int slot) { loader.cancel (slot); } };

    return handleMcp (request, host);
}

void MainView::showAllAgain()
{
    playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");
    silentHint = false;
    tempo.setValue (engine.getBpm(), juce::dontSendNotification);
    rack.rebuild();
    choosePattern (engine.getPattern());
    showMode();
    mixer.rebuild();
    pluginWindows.sync();
    pianoRoll.grid().repaint();
    playlist.refresh();
    resized();
    repaint();
    showChannel();
    showTitle();
}

bool MainView::keyStateChanged (bool)
{
    if (! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey))
        spaceHeld = false;

    return false;
}
void MainView::checkpoint()
{
    history.commit();
}

void MainView::takeBack (bool redo)
{
    if (! (redo ? history.redo() : history.undo()))
    {
        showMessage (redo ? utf8 ("Nie ma czego przywrócić.") : utf8 ("Nie ma czego cofnąć."));
        return;
    }

    for (const int index : history.waitingForSound())
        if (channels[index].sound.existsAsFile())
            load (index, channels[index].sound, false);

    showAllAgain();
    showMessage (redo ? utf8 ("Przywrócono.") : utf8 ("Cofnięto."));
}
