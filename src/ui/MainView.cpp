#include "MainView.h"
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
    constexpr int minRollHeight = 240;

    juce::File drumPacks()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("claude music master")
                   .getChildFile ("drumkits");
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

MainView::MainView() : browserModel (browserSettings())
{
    setWantsKeyboardFocus (true);

    playButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    playButton.setColour (juce::TextButton::textColourOffId, colours::background);
    playButton.onClick = [this] { grabKeyboardFocus(); togglePlay(); };

    tempo.setSliderStyle (juce::Slider::LinearHorizontal);
    tempo.setTextBoxStyle (juce::Slider::TextBoxLeft, true, 90, 28);
    tempo.setRange (60.0, 200.0, 1.0);
    tempo.setTextValueSuffix (" BPM");
    tempo.onValueChange = [this] { engine.setBpm (tempo.getValue()); };
    tempo.setValue (140.0, juce::sendNotificationSync);

    position.setJustificationType (juce::Justification::centred);
    position.setColour (juce::Label::backgroundColourId, colours::background);
    position.setColour (juce::Label::textColourId, juce::Colour (0xffa9d8c6));

    for (int p = 0; p < Engine::numPatterns; ++p)
    {
        auto& button = patternButtons[(size_t) p];
        button.setButtonText ("P" + juce::String (p + 1));
        button.setColour (juce::TextButton::buttonOnColourId, patternColour (p));
        button.onClick = [this, p] { grabKeyboardFocus(); choosePattern (p); };
    }

    loadButton.setButtonText (utf8 ("Wczytaj dźwięk"));
    loadButton.onClick = [this] { chooseSample(); };

    rackTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    soundName.setColour (juce::Label::textColourId, colours::muted);
    message.setColour (juce::Label::textColourId, colours::muted);

    rack.onChannelChosen = [this] (int) { grabKeyboardFocus(); showChannel(); openRoll(); };
    rack.onEdit = [this] { pianoRoll.grid().repaint(); };
    pianoRoll.onEdit = [this] { rack.repaint(); };
    pianoRoll.onClose = [this] { grabKeyboardFocus(); closeRoll(); };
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
    browser.onChoose = [this] (const juce::File& file) { load (rack.selectedChannel(), file, true); };
    browser.onStopPreview = [this] { engine.stopPreview(); };
    browser.onAddFolder = [this] { chooseFolder(); };
    browser.onFoldersChanged = [this] { scanFolders(); };
    browser.onLeaveSearch = [this] { grabKeyboardFocus(); };
    rack.onSilentChannel = [this] (int index)
    {
        showMessage (utf8 ("Kanał ") + channels[index].name
                     + utf8 (" nie ma dźwięku. Kliknij jego nazwę, potem „Wczytaj dźwięk”."));
    };

    // Nothing here takes the keyboard, so Space always means Play/Stop.
    juce::Array<juce::Component*> controls { &playButton, &tempo, &loadButton };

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

    const auto packs = drumPacks();
    lastFolder = packs.isDirectory() ? packs : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    const auto kit = defaultKit (packs);

    for (int i = 0; i < Engine::defaultChannels; ++i)
        if (kit[(size_t) i] != juce::File())
            load (i, kit[(size_t) i], false);

    rack.syncControls();
    scanFolders();
    choosePattern (0);
    showChannel();
    timerCallback();
    startTimerHz (30);

    player.setSource (&source);
    devices.addAudioCallback (&player);
    devices.addChangeListener (this);
    changeListenerCallback (nullptr);    // opens the sound card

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
    bar.removeFromLeft (170);                       // the title
    playButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (16);
    tempo.setBounds (bar.removeFromLeft (290));
    bar.removeFromLeft (16);
    position.setBounds (bar.removeFromLeft (80));
    bar.removeFromLeft (16);

    for (auto& button : patternButtons)
    {
        button.setBounds (bar.removeFromLeft (44));
        bar.removeFromLeft (4);
    }

    message.setBounds (getLocalBounds().removeFromBottom (statusHeight).reduced (margin, 4));
    browser.setBounds (belowBar (getLocalBounds()).removeFromLeft (browserWidth));

    auto right = belowBar (getLocalBounds());
    right.removeFromLeft (browserWidth + margin);

    // The rack takes what its channels need; with the piano roll open it leaves room for that.
    const int content = rack.preferredHeight();
    int room = right.getHeight() - headerHeight - 8;

    if (pianoRoll.isVisible())
        room = juce::jmax (3 * RackView::rowHeight, room - margin - minRollHeight);

    const int visible = juce::jmin (content, room);
    rackArea = right.removeFromTop (headerHeight + visible + 8);

    auto panel = rackArea.reduced (margin, 0);
    auto header = panel.removeFromTop (headerHeight).reduced (0, 6);
    rackTitle.setBounds (header.removeFromLeft (220));
    loadButton.setBounds (header.removeFromRight (150));
    header.removeFromRight (12);
    soundName.setBounds (header);
    soundName.setJustificationType (juce::Justification::centredRight);
    rackViewport.setBounds (panel.removeFromTop (visible));
    rack.setSize (rackViewport.getWidth() - (content > visible ? rackViewport.getScrollBarThickness() : 0), content);

    right.removeFromTop (margin);
    pianoRoll.setBounds (right);
}

void MainView::openRoll()
{
    const auto& strip = channels[rack.selectedChannel()];
    pianoRoll.setVisible (true);
    resized();                        // the size first, so the roll can centre itself
    pianoRoll.show (strip.slot, strip.name, juce::Colour (strip.colour));
    repaint();
    refreshMessage();
}

void MainView::closeRoll()
{
    pianoRoll.setVisible (false);
    resized();
    repaint();
    refreshMessage();
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        engine.stopPreview();
        return true;
    }

    if (key == juce::KeyPress::F7Key)
    {
        if (pianoRoll.isVisible())
            closeRoll();
        else
            openRoll();

        return true;
    }

    if (key != juce::KeyPress::spaceKey)
        return false;

    togglePlay();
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

    rack.select (3);
    openRoll();
    rack.repaint();
}

void MainView::waitForBackgroundWork()
{
    for (int tries = 0; tries < 5000 && (loader.isBusy() || scan.isBusy()); ++tries)
    {
        collectResults();
        juce::Thread::sleep (2);
    }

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
            channels.setSound (index, item.file);
            showChannel();
            rack.repaint();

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

    const int step = engine.getPlayingStep();
    position.setText (step < 0 ? juce::String ("-") : juce::String (step + 1) + " / 16", juce::dontSendNotification);

    if (silentHint && (! engine.isPlaying() || engine.patternIsAudible()))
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
            anySound = anySound || engine.hasSample (strip.slot);

        if (! anySound)
        {
            showMessage (utf8 ("Najpierw wczytaj dźwięk, potem naciśnij Play."));
            return;
        }
    }

    engine.setPlaying (! engine.isPlaying());
    playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");

    silentHint = engine.isPlaying() && ! engine.patternIsAudible();

    if (silentHint)
        showMessage (utf8 ("W tym patternie nic nie słychać: wstaw kroki na kanale, który ma dźwięk."));
}

void MainView::choosePattern (int pattern)
{
    engine.setPattern (pattern);

    for (int p = 0; p < Engine::numPatterns; ++p)
        patternButtons[(size_t) p].setToggleState (p == pattern, juce::dontSendNotification);

    rackTitle.setText ("Channel rack: Pattern " + juce::String (pattern + 1), juce::dontSendNotification);
    rack.refresh();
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

    soundName.setText (strip.name + ": " + (strip.sound == juce::File() ? utf8 ("brak dźwięku")
                                                                         : strip.sound.getFileName()),
                       juce::dontSendNotification);
}

void MainView::showMessage (const juce::String& text)
{
    status.setNote (text);
    refreshMessage();
}

void MainView::refreshMessage()
{
    const auto text = status.text();
    const auto hint = pianoRoll.isVisible()
        ? utf8 ("Piano roll: klik = nuta, przeciągnij w prawo = długość, prawy = usuń. Spacja: Play. F7: zamknij.")
        : utf8 ("Klik w nazwę kanału: piano roll. Dźwięk: dwuklik lub przeciągnij na kanał. Spacja: Play.");

    message.setText (text.isNotEmpty() ? text : hint, juce::dontSendNotification);
}
