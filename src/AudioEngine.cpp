#include "AudioEngine.h"

AudioEngine::AudioEngine()
{
    deviceManager.addAudioCallback (&player);

    // An empty identifier means: forward MIDI from every enabled input.
    // JUCE handles device enable/disable changes, including devices connected later.
    deviceManager.addMidiInputDeviceCallback ({}, &player);
}

AudioEngine::~AudioEngine()
{
    deviceManager.removeMidiInputDeviceCallback ({}, &player);
    deviceManager.removeAudioCallback (&player);
}

void AudioEngine::initialise (const juce::XmlElement* savedState)
{
    // Amp-sim host: expose physical inputs as well as stereo outputs.
    // DAWless originally targeted synths and therefore initialised with 0 inputs.
    deviceManager.initialise (2, 2, savedState, true);

    // On the first launch, enable all connected MIDI inputs. On later launches,
    // restore the user's saved MIDI input selection from the device-state XML.
    if (savedState == nullptr)
    {
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
    }
}

void AudioEngine::setProcessor (juce::AudioProcessor* processor)
{
    player.setProcessor (processor);
}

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
