#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Creates and owns the single bundled AU instance.
//
// Lifetime contract: the instance must outlive both the editor shown in the
// window and any attachment to AudioProcessorPlayer. MainComponent declares
// its members in an order that guarantees this (pluginHost before
// pluginEditor) and detaches the processor before this object is destroyed.
// All calls are message-thread only.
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
