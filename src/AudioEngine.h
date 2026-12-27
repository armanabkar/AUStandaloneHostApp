#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>

class AudioEngine final
{
public:
    AudioEngine();
    ~AudioEngine();

    void initialise (const juce::XmlElement* savedState);
    void setProcessor (juce::AudioProcessor* processor);

    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    double getSampleRate() const;
    int getBlockSize() const;

private:
    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
