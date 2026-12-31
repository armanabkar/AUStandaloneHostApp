#include "AudioEngine.h"
#include "AppConfig.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/pwr_mgt/IOPMLib.h>

AudioEngine::AudioEngine()
{
    deviceManager.addChangeListener (this);
    deviceManager.addAudioCallback (&player);

    // An empty identifier means: forward MIDI from every enabled input.
    // JUCE handles device enable/disable changes, including devices connected later.
    deviceManager.addMidiInputDeviceCallback ({}, &player);
}

AudioEngine::~AudioEngine()
{
    deviceManager.removeMidiInputDeviceCallback ({}, &player);
    deviceManager.removeAudioCallback (&player);
    deviceManager.removeChangeListener (this);

    if (powerAssertionID != kIOPMNullAssertionID)
        IOPMAssertionRelease (powerAssertionID);
}

juce::String AudioEngine::initialise (const juce::XmlElement* savedState)
{
    // Amp-sim host: expose physical inputs as well as stereo outputs.
    // On the first launch leave the sample rate and buffer size at the device
    // defaults. Once a saved setup exists, restore the user's choices and never
    // replace missing values with hard-coded defaults.
    const bool hasSavedState = savedState != nullptr
                            && savedState->hasTagName ("DEVICESETUP");

    const auto error = deviceManager.initialise (
        2, 2, hasSavedState ? savedState : nullptr, true);

    // On the first launch (or with an unusable state file), enable all connected
    // MIDI inputs. On later launches the saved device-state XML restores the
    // user's MIDI input selection.
    if (! hasSavedState)
    {
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
    }

    return error;
}

void AudioEngine::setProcessor (juce::AudioProcessor* processor)
{
    player.setProcessor (processor);
    updatePowerAssertion();
}

void AudioEngine::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &deviceManager)
        updatePowerAssertion();
}

void AudioEngine::updatePowerAssertion()
{
    // Ask the player instead of mirroring state in a bool that could drift.
    const bool shouldHold = player.getCurrentProcessor() != nullptr
                         && deviceManager.getCurrentAudioDevice() != nullptr;
    const bool isHeld = powerAssertionID != kIOPMNullAssertionID;

    if (shouldHold == isHeld)
        return;

    if (! shouldHold)
    {
        IOPMAssertionRelease (powerAssertionID);
        powerAssertionID = kIOPMNullAssertionID;
        return;
    }

    // The display may turn off, but the system must not idle-sleep while the
    // amp is running.
    CFStringRef reason = CFStringCreateWithCString (
        kCFAllocatorDefault, appConfig::pluginName, kCFStringEncodingUTF8);
    if (reason == nullptr)
        return;

    IOPMAssertionID newAssertionID = kIOPMNullAssertionID;
    const IOReturn result = IOPMAssertionCreateWithName (
        kIOPMAssertPreventUserIdleSystemSleep,
        kIOPMAssertionLevelOn,
        reason,
        &newAssertionID);
    CFRelease (reason);

    if (result == kIOReturnSuccess)
        powerAssertionID = newAssertionID;
}

// Fallbacks used only before a device is open (the plug-in instance is
// created with them). Once a device starts, AudioProcessorPlayer
// re-prepares the plug-in at the real rate and block size, so these values
// never reach steady-state processing.
double AudioEngine::getSampleRate() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentSampleRate();

    return 48000.0;
}

int AudioEngine::getBlockSize() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentBufferSizeSamples();

    return 128;
}
