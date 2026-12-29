#include "AudioEngine.h"

namespace
{
    // First-launch buffer size. Audio interfaces default to large buffers
    // (often 512-4096 samples), which is plainly audible as latency when
    // playing through an amp sim. A saved device state always overrides this,
    // so whatever is chosen in Audio / MIDI Settings wins from then on.
    constexpr int firstRunBufferSize = 128;
}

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

juce::String AudioEngine::initialise (const juce::XmlElement* savedState)
{
    // Amp-sim host: expose physical inputs as well as stereo outputs.
    // DAWless originally targeted synths and therefore initialised with 0 inputs.
    //
    // The preferred setup is only consulted when there is no saved state, so
    // this costs no extra device open on later launches.
    juce::AudioDeviceManager::AudioDeviceSetup preferredSetup;
    preferredSetup.bufferSize = firstRunBufferSize;

    const auto error = deviceManager.initialise (2, 2, savedState, true, {}, &preferredSetup);

    // On the first launch, enable all connected MIDI inputs. On later launches,
    // restore the user's saved MIDI input selection from the device-state XML.
    if (savedState == nullptr)
    {
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
    }

    return error;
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
