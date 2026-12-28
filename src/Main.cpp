#include <IOKit/pwr_mgt/IOPMLib.h>
#include <JuceHeader.h>
#include "MainComponent.h"

namespace
{
    // The display may turn off, but the system must not idle-sleep:
    // CoreAudio and the audio interface keep running so the amp stays audible.
    class AudioPowerGuard
    {
    public:
        AudioPowerGuard()
        {
            IOPMAssertionCreateWithName (kIOPMAssertPreventUserIdleSystemSleep,
                                         kIOPMAssertionLevelOn,
                                         CFSTR ("Archetype Gojira X audio"),
                                         &assertionID);
        }

        ~AudioPowerGuard()
        {
            if (assertionID != kIOPMNullAssertionID)
                IOPMAssertionRelease (assertionID);
        }

    private:
        IOPMAssertionID assertionID = kIOPMNullAssertionID;
        JUCE_DECLARE_NON_COPYABLE (AudioPowerGuard)
    };
}

class GojiraXStandaloneApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Archetype Gojira X"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        powerGuard = std::make_unique<AudioPowerGuard>();
        mainWindow = std::make_unique<MainWindow>();
    }

    void shutdown() override
    {
        mainWindow.reset();
        powerGuard.reset();
    }

    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow()
            : juce::DocumentWindow (
                "Archetype Gojira X",
                juce::Desktop::getInstance().getDefaultLookAndFeel()
                    .findColour (juce::ResizableWindow::backgroundColourId),
                juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (false, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    std::unique_ptr<AudioPowerGuard> powerGuard;
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (GojiraXStandaloneApp)
