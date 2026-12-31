#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "AudioEngine.h"
#include "PluginHost.h"

// Window content: owns the audio engine, the plug-in host and its editor,
// restores/saves device + plug-in state, and hosts the settings dialog menu.
//
// Member declaration order below is load-bearing (destruction runs in
// reverse): pluginEditor dies before pluginHost (the editor belongs to the
// instance), and pluginHost dies before audioEngine (the player must stop
// referencing the processor first -- the destructor also detaches the
// processor explicitly before saving state / tearing down).
//
// Persisted files live in ~/Library/<plug-in name>/ (see .cpp):
// audio-device.xml and plugin-state.bin. Deleting that folder resets the
// app to defaults.
class MainComponent final : public juce::Component,
                            public juce::MenuBarModel
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void childBoundsChanged (juce::Component*) override;

    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex,
                                     const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

private:
    juce::File findBundledPluginComponent() const;
    void loadBundledPlugin();
    void openAudioSettings();
    void resizeWindowToPluginEditor();
    void showError (const juce::String& message);

    AudioEngine audioEngine;
    PluginHost pluginHost;
    std::unique_ptr<juce::AudioProcessorEditor> pluginEditor;
    juce::Component::SafePointer<juce::DialogWindow> audioSettingsWindow;

    static constexpr int fallbackWidth = 1100;
    static constexpr int fallbackHeight = 700;
    static constexpr int audioSettingsMenuItem = 1001;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
