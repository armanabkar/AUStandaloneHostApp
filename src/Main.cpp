// Entry point. The main window's size is defined by the plug-in editor
// (MainComponent adopts its exact size), so the window is created
// non-resizable and only shown once the content exists.

#include <JuceHeader.h>
#include "AppConfig.h"
#include "MacNativeTitleBar.h"
#include "MainComponent.h"

class AUStandaloneHostApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return appConfig::pluginName; }
    const juce::String getApplicationVersion() override { return appConfig::version; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        // Load the Audio Unit and create its editor first, so the window is
        // created at the plug-in's exact size and only appears once ready.
        auto content = std::make_unique<MainComponent>();
        mainWindow = std::make_unique<MainWindow> (std::move (content));
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (std::unique_ptr<MainComponent> content)
            : juce::DocumentWindow (
                appConfig::pluginName,
                juce::Desktop::getInstance().getDefaultLookAndFeel()
                    .findColour (juce::ResizableWindow::backgroundColourId),
                juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content.release(), true);
            setResizable (false, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);

            if (auto* peer = getPeer())
                applyMacNativeTitleBarStyle (peer->getNativeHandle());
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (AUStandaloneHostApp)
