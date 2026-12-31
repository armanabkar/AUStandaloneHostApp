#pragma once

#include <cstdint>
#include <juce_audio_utils/juce_audio_utils.h>

// Owns the audio device manager and the processor player that feeds the
// plug-in. All methods must be called on the message thread (the player
// itself handles audio-thread locking internally).
//
// Holds an IOPM idle-sleep assertion while a processor is attached to a live
// device, so the Mac does not sleep mid-session (the display may still turn
// off). The assertion is released in the destructor, so destroying the
// engine is enough to drop it.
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

    // Declaration order matters: `player` is destroyed before
    // `deviceManager`, and the destructor detaches the player from the
    // device manager before either member is destroyed.
    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;
    std::uint32_t powerAssertionID = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
