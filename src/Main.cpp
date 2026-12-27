#include <juce_gui_basics/juce_gui_basics.h>

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow()
        : DocumentWindow ("44beats studio", juce::Colour (0xff171b22), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);

        auto* content = new juce::Component();
        content->setSize (1280, 800);
        setContentOwned (content, true);

        setResizable (true, false);
        setResizeLimits (960, 600, 8192, 8192);
        centreWithSize (getWidth(), getHeight());

        // On a small or zoomed screen 1280x800 does not fit, so start maximised.
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            if (display->userBounds.getWidth() < 1280.0f || display->userBounds.getHeight() < 840.0f)
                setFullScreen (true);

        setVisible (true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class StudioApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "44beats studio"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise (const juce::String&) override { window = std::make_unique<MainWindow>(); }
    void shutdown() override                       { window.reset(); }

private:
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (StudioApplication)
