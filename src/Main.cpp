#include "ui/MainView.h"
#include "ui/Theme.h"

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow()
        : DocumentWindow ("44beats studio", colours::background, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);

        auto* content = new MainView();
        setContentOwned (content, true);

        setResizable (true, false);
        setResizeLimits (960, 600, 8192, 8192);
        centreWithSize (getWidth(), getHeight());

        // On a small or zoomed screen 1280x800 does not fit, so start maximised.
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            if (display->userBounds.getWidth() < 1280.0f || display->userBounds.getHeight() < 840.0f)
                setFullScreen (true);

        setVisible (true);

        content->grabKeyboardFocus();
        content->startMcpIfRemembered();
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

    // Closes the program, asking first when there is unsaved work.
    void requestClose()
    {
        if (isMinimised())
            setMinimised (false);

        if (auto* view = dynamic_cast<MainView*> (getContentComponent()))
            view->requestClose ([] { juce::JUCEApplication::quit(); });
        else
            juce::JUCEApplication::quit();
    }
};

class StudioApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "44beats studio"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise (const juce::String&) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        window = std::make_unique<MainWindow>();
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr)
            window->requestClose();
        else
            quit();
    }

    void shutdown() override
    {
        window.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

private:
    Theme theme;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (StudioApplication)
