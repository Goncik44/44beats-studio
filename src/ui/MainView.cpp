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

    juce::File drumPacks()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("claude music master")
                   .getChildFile ("drumkits");
    }

    juce::Rectangle<int> rackPanel (juce::Rectangle<int> window)
    {
        window.removeFromTop (barHeight);
        return window.reduced (margin).removeFromTop (headerHeight + RackView::preferredHeight + margin);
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

    position.setJustificationType (juce::Justification::centred);
    position.setColour (juce::Label::backgroundColourId, colours::background);
    position.setColour (juce::Label::textColourId, juce::Colour (0xffa9d8c6));

    for (int p = 0; p < Engine::numPatterns; ++p)
    {
        auto& button = patternButtons[(size_t) p];
        button.setButtonText ("P" + juce::String (p + 1));
        button.setColour (juce::TextButton::buttonOnColourId, patternColour (p));
        button.onClick = [this, p] { choosePattern (p); };
    }

    loadButton.setButtonText (utf8 ("Wczytaj dźwięk"));
    loadButton.onClick = [this] { chooseSample(); };

    rackTitle.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    soundName.setColour (juce::Label::textColourId, colours::muted);
    message.setColour (juce::Label::textColourId, colours::muted);

    rack.onChannelChosen = [this] (int) { showChannel(); };
    rack.onSilentChannel = [this] (int channel)
    {
        showMessage (utf8 ("Kanał ") + utf8 (channelInfo (channel).name)
                     + utf8 (" nie ma dźwięku. Kliknij jego nazwę, potem „Wczytaj dźwięk”."));
    };

    // Nothing here takes the keyboard, so Space always means Play/Stop.
    juce::Array<juce::Component*> controls { &playButton, &tempo, &loadButton };

    for (auto& button : patternButtons)
        controls.add (&button);

    for (auto* c : controls)
    {
        c->setWantsKeyboardFocus (false);
        c->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (c);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &position, &rackTitle, &soundName, &message, &rack })
        addAndMakeVisible (c);

    const auto packs = drumPacks();
    lastFolder = packs.isDirectory() ? packs : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    const auto kit = defaultKit (packs);

    for (int c = 0; c < Engine::numChannels; ++c)
    {
        engine.setVolume (c, (float) channelInfo (c).volume / 100.0f);
        engine.setCutsItself (c, channelInfo (c).cutsItself);

        if (kit[(size_t) c] != juce::File())
            load (c, kit[(size_t) c]);
    }

    rack.syncControls();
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
    g.fillRoundedRectangle (rackPanel (getLocalBounds()).toFloat(), 8.0f);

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

    auto panel = rackPanel (getLocalBounds()).reduced (margin, 0);
    auto header = panel.removeFromTop (headerHeight).reduced (0, 6);
    rackTitle.setBounds (header.removeFromLeft (220));
    loadButton.setBounds (header.removeFromRight (150));
    header.removeFromRight (12);
    soundName.setBounds (header);
    soundName.setJustificationType (juce::Justification::centredRight);
    rack.setBounds (panel.removeFromTop (RackView::preferredHeight));
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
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
    put (2, { 0, 2, 4, 6, 8, 10, 12, 14, 15 });
    put (3, { 0, 7, 10 });
    rack.repaint();
}

void MainView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    status.setDeviceMissing (! keeper.check());
    refreshMessage();
}

void MainView::timerCallback()
{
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

        for (int c = 0; c < Engine::numChannels; ++c)
            anySound = anySound || engine.hasSample (c);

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
    const int channel = rack.selectedChannel();
    chooser = std::make_unique<juce::FileChooser> (utf8 ("Wybierz dźwięk: ") + utf8 (channelInfo (channel).name),
                                                   lastFolder, "*.wav;*.aif;*.aiff;*.flac;*.mp3");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, channel] (const juce::FileChooser& finished)
                          {
                              const auto file = finished.getResult();

                              if (file != juce::File())
                              {
                                  lastFolder = file.getParentDirectory();

                                  if (load (channel, file))
                                      engine.audition (channel);
                              }

                              grabKeyboardFocus();
                          });
}

bool MainView::load (int channel, const juce::File& file)
{
    std::shared_ptr<const Sample> sample;
    const auto result = loadSample (file, sample);

    if (result.failed())
    {
        showMessage (result.getErrorMessage());
        return false;
    }

    engine.setSample (channel, std::move (sample));
    soundNames[(size_t) channel] = file.getFileName();
    showChannel();
    showMessage ({});
    rack.repaint();
    return true;
}

void MainView::showChannel()
{
    const int channel = rack.selectedChannel();
    const auto& sound = soundNames[(size_t) channel];

    soundName.setText (utf8 (channelInfo (channel).name) + ": " + (sound.isEmpty() ? utf8 ("brak dźwięku") : sound),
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
    message.setText (text.isNotEmpty() ? text
                                       : utf8 ("Lewy przycisk: wstaw. Prawy: usuń. Spacja: Play. "
                                               "Klik w nazwę kanału: odsłuch i wybór."),
                     juce::dontSendNotification);
}
