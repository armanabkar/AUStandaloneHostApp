#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class PluginHost final
{
public:
    PluginHost();
    ~PluginHost();

    juce::String loadPlugin (const juce::File& pluginBundle,
                             double sampleRate,
                             int blockSize);

    void unloadPlugin();
    juce::AudioPluginInstance* getInstance() noexcept { return instance.get(); }

private:
    juce::String configureLoadedInstance (double sampleRate, int blockSize);

    juce::AudioPluginFormatManager formatManager;
    std::unique_ptr<juce::AudioPluginInstance> instance;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginHost)
};
