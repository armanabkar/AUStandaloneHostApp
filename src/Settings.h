#pragma once

#include <juce_core/juce_core.h>

class Settings final
{
public:
    static juce::File getSettingsFile();
    static std::unique_ptr<juce::XmlElement> getAudioDeviceState();
    static void setAudioDeviceState (const juce::XmlElement& state);

    static bool loadPluginState (juce::MemoryBlock& state);
    static bool savePluginState (const juce::MemoryBlock& state);

private:
    static std::unique_ptr<juce::XmlElement> loadRoot();
    static void saveRoot (const juce::XmlElement& root);
};
