#include <IOKit/pwr_mgt/IOPMLib.h>
#include <JuceHeader.h>
#include "AppConfig.h"
#include "MainComponent.h"
#if JUCE_MAC
 #include "MacNativeTitleBar.h"
#endif

namespace
{
    // The display may turn off, but the system must not idle-sleep:
    // CoreAudio and the audio interface keep running so the amp stays audible.
    class AudioPowerGuard
    {
    public:
        AudioPowerGuard()
        {
            if (auto* reason = CFStringCreateWithCString (kCFAllocatorDefault,
                                                         appConfig::pluginName,
                                                         kCFStringEncodingUTF8))
            {
                IOPMAssertionCreateWithName (kIOPMAssertPreventUserIdleSystemSleep,
                                             kIOPMAssertionLevelOn,
                                             reason,
                                             &assertionID);
                CFRelease (reason);
            }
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

class AUStandaloneHostApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return appConfig::pluginName; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        // Load the Audio Unit and create its editor first, so the window is
        // created at the plug-in's exact size and only appears once ready.
        auto content = std::make_unique<MainComponent>();
        auto* mainComponent = content.get();
        mainWindow = std::make_unique<MainWindow> (std::move (content));

        // Only prevent idle sleep once both the audio device and the plug-in
        // are up; a failed load should not keep the Mac awake unnecessarily.
        if (mainComponent->isAudioRunning())
            powerGuard = std::make_unique<AudioPowerGuard>();
    }

    void shutdown() override
    {
        mainWindow.reset();
       #if JUCE_MAC
        teardownMacNativeTitleBarStyle();
       #endif
        powerGuard.reset();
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

           #if JUCE_MAC
            if (auto* peer = getPeer())
                applyMacNativeTitleBarStyle (peer->getNativeHandle());
           #endif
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

START_JUCE_APPLICATION (AUStandaloneHostApp)
