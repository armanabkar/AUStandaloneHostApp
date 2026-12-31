#pragma once

#include <juce_core/juce_core.h>

// Loads and registers the AUv2 factory from a .component bundle shipped in
// this app's Resources/assets folder. The bundle remains loaded for process life.
//
// Contract: exactly one bundle can be registered per process. Registering
// the same bundle again is a no-op success; registering a different bundle
// returns an error string. Returns an empty string on success.
juce::String registerBundledAudioUnit (const juce::File& componentBundle);
