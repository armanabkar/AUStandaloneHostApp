#pragma once

#include <cstdint>
#include <juce_audio_utils/juce_audio_utils.h>

class AudioEngine final : private juce::ChangeListener
{
public:
    AudioEngine();
    ~AudioEngine() override;

    juce::String initialise (const juce::XmlElement* savedState);
    void setProcessor (juce::AudioProcessor* processor);

    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
    double getSampleRate() const;
    int getBlockSize() const;

private:
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void updatePowerAssertion();

    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;
    std::uint32_t powerAssertionID = 0;
    bool processorAttached = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
