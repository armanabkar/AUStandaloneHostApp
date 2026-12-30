#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class PluginHost final
{
public:
    PluginHost() = default;
    ~PluginHost();

    juce::String loadPlugin (const juce::File& pluginBundle,
                             double sampleRate,
                             int blockSize);

    juce::AudioPluginInstance* getInstance() noexcept { return instance.get(); }

private:
    juce::AudioUnitPluginFormat auFormat;
    std::unique_ptr<juce::AudioPluginInstance> instance;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginHost)
};
