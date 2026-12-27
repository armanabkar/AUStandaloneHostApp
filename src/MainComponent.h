#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "AudioEngine.h"
#include "PluginHost.h"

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
    juce::File findBundledGojiraComponent() const;
    void loadBundledPlugin();
    void openAudioSettings();
    void resizeWindowToPluginEditor();
    void showError (const juce::String& message);

    AudioEngine audioEngine;
    PluginHost pluginHost;
    std::unique_ptr<juce::AudioProcessorEditor> pluginEditor;

    static constexpr int fallbackWidth = 1100;
    static constexpr int fallbackHeight = 700;
    static constexpr int audioSettingsMenuItem = 1001;
    static constexpr int aboutMenuItem = 1002;
    static constexpr int quitMenuItem = 1003;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
