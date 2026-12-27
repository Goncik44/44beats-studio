#include "MainView.h"
#include "Theme.h"
#include "Text.h"

namespace
{
    constexpr int barHeight = 60;
    constexpr int statusHeight = 32;

    juce::File startFolder()
    {
        // The drum packs that are already on this computer, if they are still there.
        const auto packs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getChildFile ("claude music master")
                               .getChildFile ("drumkits");

        return packs.isDirectory() ? packs
                                   : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    }
}

MainView::MainView()
{
    setWantsKeyboardFocus (true);

    playButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    playButton.setColour (juce::TextButton::textColourOffId, colours::background);
    playButton.onClick = [this] { togglePlay(); };

    tempo.setSliderStyle (juce::Slider::LinearHorizontal);
    tempo.setTextBoxStyle (juce::Slider::TextBoxLeft, true, 90, 28);
    tempo.setRange (60.0, 200.0, 1.0);
    tempo.setTextValueSuffix (" BPM");
    tempo.onValueChange = [this] { engine.setBpm (tempo.getValue()); };
    tempo.setValue (140.0, juce::sendNotificationSync);

    loadButton.setButtonText (utf8 ("Wczytaj dźwięk"));
    loadButton.onClick = [this] { chooseSample(); };

    fileName.setText (utf8 ("Brak dźwięku"), juce::dontSendNotification);
    fileName.setColour (juce::Label::textColourId, colours::muted);
    message.setColour (juce::Label::textColourId, colours::muted);

    // Buttons and the slider must not take the keyboard, so Space always means Play/Stop.
    for (auto* c : std::initializer_list<juce::Component*> { &playButton, &tempo, &loadButton })
    {
        c->setWantsKeyboardFocus (false);
        c->setMouseClickGrabsKeyboardFocus (false);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &playButton, &tempo, &loadButton, &fileName, &message })
        addAndMakeVisible (c);

    lastFolder = startFolder();

    player.setSource (&source);
    devices.addAudioCallback (&player);
    devices.addChangeListener (this);

    const auto error = devices.initialiseWithDefaultDevices (0, 2);
    juce::ignoreUnused (error);
    changeListenerCallback (nullptr);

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

    juce::AttributedString title;
    title.append ("44beats ", juce::FontOptions (20.0f, juce::Font::bold), colours::text);
    title.append ("studio", juce::FontOptions (20.0f), colours::muted);
    title.setJustification (juce::Justification::centredLeft);
    title.draw (g, getLocalBounds().removeFromTop (barHeight).withTrimmedLeft (16).toFloat());
}

void MainView::resized()
{
    auto area = getLocalBounds();

    auto bar = area.removeFromTop (barHeight).reduced (12);
    bar.removeFromLeft (170);                       // the title
    playButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (16);
    tempo.setBounds (bar.removeFromLeft (340));

    message.setBounds (area.removeFromBottom (statusHeight).reduced (12, 4));

    auto row = area.reduced (24).removeFromTop (40);
    loadButton.setBounds (row.removeFromLeft (170));
    row.removeFromLeft (16);
    fileName.setBounds (row);
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::spaceKey)
        return false;

    togglePlay();
    return true;
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const bool missing = devices.getCurrentAudioDevice() == nullptr;

    if (missing)
        showMessage (utf8 ("Nie znaleziono urządzenia audio"));
    else if (deviceMissing)
        showMessage ({});

    deviceMissing = missing;
}

void MainView::togglePlay()
{
    if (! engine.isPlaying() && ! hasSample)
    {
        showMessage (utf8 ("Najpierw wczytaj dźwięk, potem naciśnij Play."));
        return;
    }

    engine.setPlaying (! engine.isPlaying());
    playButton.setButtonText (engine.isPlaying() ? "Stop" : "Play");
}

void MainView::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Wybierz dźwięk"), lastFolder,
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& finished)
                          {
                              const auto file = finished.getResult();

                              if (file != juce::File())
                                  load (file);

                              grabKeyboardFocus();
                          });
}

void MainView::load (const juce::File& file)
{
    lastFolder = file.getParentDirectory();

    std::shared_ptr<const Sample> sample;
    const auto result = loadSample (file, sample);

    if (result.failed())
    {
        showMessage (result.getErrorMessage());
        return;
    }

    engine.setSample (std::move (sample));
    hasSample = true;
    fileName.setText (file.getFileName(), juce::dontSendNotification);
    showMessage ({});
}

void MainView::showMessage (const juce::String& text)
{
    message.setText (text, juce::dontSendNotification);
}
