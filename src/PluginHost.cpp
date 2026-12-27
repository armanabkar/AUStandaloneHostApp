#include "PluginHost.h"
#include "BundledAudioUnit.h"

PluginHost::PluginHost()
{
    formatManager.addDefaultFormats();
}

PluginHost::~PluginHost()
{
    unloadPlugin();
}

juce::String PluginHost::loadPlugin (const juce::File& pluginBundle,
                                     double sampleRate,
                                     int blockSize)
{
    unloadPlugin();

    if (! pluginBundle.isDirectory() || ! pluginBundle.hasFileExtension (".component"))
        return "The bundled Gojira X Audio Unit is not a valid .component bundle.";

    const auto registrationError = registerBundledAudioUnit (pluginBundle);
    if (registrationError.isNotEmpty())
        return registrationError;

    juce::OwnedArray<juce::PluginDescription> descriptions;
    bool foundAudioUnitFormat = false;

    for (auto* format : formatManager.getFormats())
    {
        if (format->getName().equalsIgnoreCase ("AudioUnit"))
        {
            foundAudioUnitFormat = true;
            format->findAllTypesForFile (descriptions, pluginBundle.getFullPathName());
            break;
        }
    }

    if (! foundAudioUnitFormat)
        return "This build does not contain JUCE's Audio Unit host format.";

    if (descriptions.isEmpty())
        return "The bundled AU was registered, but JUCE could not instantiate it. "
               "Check that the component is a compatible AUv2 bundle and matches this Mac's CPU architecture.";

    juce::String error;
    instance = formatManager.createPluginInstance (
        *descriptions.getFirst(), sampleRate, blockSize, error);

    if (instance == nullptr)
        return "Could not create the Gojira X Audio Unit instance: " + error;

    const auto configurationError = configureLoadedInstance (sampleRate, blockSize);
    if (configurationError.isNotEmpty())
    {
        unloadPlugin();
        return configurationError;
    }

    return {};
}

juce::String PluginHost::configureLoadedInstance (double sampleRate, int blockSize)
{
    if (instance == nullptr)
        return "The Gojira X Audio Unit instance is unavailable.";

    // Keep the Audio Unit's own advertised bus layout. Unlike the original
    // DAWless synth-oriented host, this host must preserve the guitar input bus.
    instance->enableAllBuses();

    if (instance->getTotalNumInputChannels() < 1)
        return "Gojira X did not expose an audio input bus. The bundled component may not be the expected amp-sim AU.";

    if (instance->getTotalNumOutputChannels() < 1)
        return "Gojira X did not expose an audio output bus.";

    instance->setNonRealtime (false);
    instance->prepareToPlay (sampleRate, blockSize);
    return {};
}

void PluginHost::unloadPlugin()
{
    if (instance != nullptr)
    {
        instance->releaseResources();
        instance.reset();
    }
}
