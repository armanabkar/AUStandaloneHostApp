#include "PluginHost.h"
#include "AppConfig.h"
#include "BundledAudioUnit.h"

PluginHost::~PluginHost() = default;

juce::String PluginHost::loadPlugin (const juce::File& pluginBundle,
                                     double sampleRate,
                                     int blockSize)
{
    if (instance != nullptr)
        return juce::String (appConfig::pluginName) + " Audio Unit instance is already loaded.";

    if (sampleRate <= 0.0 || blockSize <= 0)
        return "Cannot create the Audio Unit instance with an invalid sample rate or block size.";

    if (! pluginBundle.isDirectory() || ! pluginBundle.hasFileExtension (".component"))
        return "The bundled " + juce::String (appConfig::pluginName) + " Audio Unit is not a valid .component bundle.";

    if (const auto registrationError = registerBundledAudioUnit (pluginBundle);
        registrationError.isNotEmpty())
        return registrationError;

    // JUCE's AU host derives the AudioComponentDescription from the .component
    // path, so no plugin scan / throwaway instance is needed.
    juce::PluginDescription description;
    description.pluginFormatName = "AudioUnit";
    description.fileOrIdentifier = pluginBundle.getFullPathName();

    juce::String error;
    instance = auFormat.createInstanceFromDescription (description, sampleRate, blockSize, error);

    if (instance == nullptr)
        return "Could not create the " + juce::String (appConfig::pluginName) + " Audio Unit instance: " + error;

    // Amp sims take a mono guitar in. Force the first input bus to mono so a
    // stereo-input plug-in does not end up with a silent second channel, but
    // skip the Audio Unit reconfiguration entirely when it is already mono,
    // which is the normal case and costs an extra property round-trip.
    //
    // WARNING for future editors: this must stay here, before the caller
    // attaches the instance to AudioProcessorPlayer. Attaching prepares the
    // processor (AudioUnitInitialize), after which bus reconfiguration is
    // no longer legal.
    const auto inputLayout = instance->getBusesLayout();
    if (! inputLayout.inputBuses.isEmpty()
        && inputLayout.inputBuses.getFirst() != juce::AudioChannelSet::mono())
    {
        auto monoInputLayout = inputLayout;
        monoInputLayout.inputBuses.set (0, juce::AudioChannelSet::mono());

        if (! instance->setBusesLayout (monoInputLayout))
            DBG (appConfig::pluginName << ": could not reconfigure the first input bus to mono");
    }

    // An output bus is required to produce sound. An output-only plug-in is
    // still valid: AudioProcessorPlayer feeds silence to any missing inputs.
    if (instance->getTotalNumOutputChannels() < 1)
    {
        instance.reset();
        return juce::String (appConfig::pluginName) + " did not expose an audio output bus.";
    }

    return {};
}