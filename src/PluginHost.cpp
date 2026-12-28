#include "PluginHost.h"
#include "BundledAudioUnit.h"

PluginHost::~PluginHost() = default;

juce::String PluginHost::loadPlugin (const juce::File& pluginBundle,
                                     double sampleRate,
                                     int blockSize)
{
    if (instance != nullptr)
        return "A Gojira X Audio Unit instance is already loaded.";

    if (! pluginBundle.isDirectory() || ! pluginBundle.hasFileExtension (".component"))
        return "The bundled Gojira X Audio Unit is not a valid .component bundle.";

    if (const auto registrationError = registerBundledAudioUnit (pluginBundle);
        registrationError.isNotEmpty())
        return registrationError;

    // JUCE's AU host derives the AudioComponentDescription from the .component
    // path, so no plugin scan / throwaway instance is needed.
    juce::PluginDescription description;
    description.pluginFormatName = "AudioUnit";
    description.fileOrIdentifier = pluginBundle.getFullPathName();

    juce::String error;
    instance = auFormat->createInstanceFromDescription (description, sampleRate, blockSize, error);

    if (instance == nullptr)
        return "Could not create the Gojira X Audio Unit instance: " + error;

    auto monoInputLayout = instance->getBusesLayout();
    if (! monoInputLayout.inputBuses.isEmpty())
    {
        monoInputLayout.inputBuses.set (
            0, juce::AudioChannelSet::mono());

        instance->setBusesLayout (monoInputLayout);
    }

    if (instance->getTotalNumInputChannels() < 1 || instance->getTotalNumOutputChannels() < 1)
    {
        return "Gojira X did not expose an audio input and output bus.";
    }

    return {};
}