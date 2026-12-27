#pragma once

#include <juce_core/juce_core.h>

// Loads and registers the AUv2 factory from a .component bundle shipped in
// this app's Resources/assets folder. The bundle remains loaded for process life.
juce::String registerBundledAudioUnit (const juce::File& componentBundle);
