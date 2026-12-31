#include "MainComponent.h"
#include "AppConfig.h"
#include <limits>

namespace
{
    // Built once: this is read several times during start-up and shutdown.
    const juce::File& settingsDirectory()
    {
        static const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile (juce::File::createLegalFileName (appConfig::pluginName));
        return dir;
    }

    juce::File audioDeviceStateFile() { return settingsDirectory().getChildFile ("audio-device.xml"); }
    juce::File pluginStateFile()      { return settingsDirectory().getChildFile ("plugin-state.bin"); }
}

MainComponent::MainComponent()
{
    setOpaque (true);
    setSize (fallbackWidth, fallbackHeight);

    auto savedAudio = juce::XmlDocument::parse (audioDeviceStateFile());
    if (const auto audioError = audioEngine.initialise (savedAudio.get());
        audioError.isNotEmpty())
        showError ("Could not open the audio device:\n\n" + audioError);

    // Put all app commands in macOS's native application menu (the menu
    // bearing the app name). Do not create another top-level JUCE menu.
    // JUCE copies this menu (JuceMainMenuHandler::setMenu), so the stack
    // local is safe -- it does not need to be a member.
    juce::PopupMenu appMenu;
    appMenu.addItem (audioSettingsMenuItem, "Audio / MIDI Settings");
    juce::MenuBarModel::setMacMainMenu (this, &appMenu);

    loadBundledPlugin();
}

MainComponent::~MainComponent()
{
    if (auto* settingsWindow = audioSettingsWindow.getComponent())
        delete settingsWindow;

    if (juce::MenuBarModel::getMacMainMenu() == this)
        juce::MenuBarModel::setMacMainMenu (nullptr);

    if (auto state = audioEngine.getDeviceManager().createStateXml())
    {
        settingsDirectory().createDirectory();
        if (! state->writeTo (audioDeviceStateFile()))
            DBG ("AUStandaloneHost: could not write audio device state to " << audioDeviceStateFile().getFullPathName());
    }

    if (auto* instance = pluginHost.getInstance())
    {
        juce::MemoryBlock pluginState;

        {
            // Hold the callback lock while capturing state: JUCE requires it
            // for state calls on a running processor, so the audio thread
            // cannot be inside processBlock at the same time.
            const juce::ScopedLock callbackLock (instance->getCallbackLock());
            instance->getStateInformation (pluginState);
        }

        if (! pluginState.isEmpty())
        {
            settingsDirectory().createDirectory();
            if (! pluginStateFile().replaceWithData (pluginState.getData(), pluginState.getSize()))
                DBG ("AUStandaloneHost: could not write plug-in state to " << pluginStateFile().getFullPathName());
        }
    }

    audioEngine.setProcessor (nullptr);
    pluginEditor.reset();
}

void MainComponent::paint (juce::Graphics& g)
{
    // Only visible before the editor loads or if the plug-in has no editor.
    static const juce::Colour background { 0xff111111 };
    g.fillAll (background);
}

void MainComponent::resized()
{
    if (pluginEditor != nullptr)
        pluginEditor->setBounds (getLocalBounds());
}

void MainComponent::childBoundsChanged (juce::Component* child)
{
    if (child == pluginEditor.get())
        resizeWindowToPluginEditor();
}

juce::StringArray MainComponent::getMenuBarNames()
{
    // The native macOS application menu is populated via extraAppleMenuItems
    // in setMacMainMenu(). Returning no regular menus prevents duplicate tabs.
    return {};
}

juce::PopupMenu MainComponent::getMenuForIndex (int, const juce::String&)
{
    return {};
}

void MainComponent::menuItemSelected (int menuItemID, int)
{
    if (menuItemID == audioSettingsMenuItem)
        openAudioSettings();
}

juce::File MainComponent::findBundledPluginComponent() const
{
    const auto assetsDir = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
        .getChildFile ("Contents/Resources/assets");

    // Prefer the bundle named after the configured plug-in, but accept any
    // single .component in assets/ so the bundle name does not have to match.
    const auto expected = assetsDir.getChildFile (juce::String (appConfig::pluginName) + ".component");
    if (expected.isDirectory())
        return expected;

    juce::Array<juce::File> bundles;
    assetsDir.findChildFiles (bundles, juce::File::findDirectories, false, "*.component");
    return bundles.getFirst();
}

void MainComponent::loadBundledPlugin()
{
    const auto pluginFile = findBundledPluginComponent();

    if (! pluginFile.isDirectory())
    {
        showError (
            juce::String (appConfig::pluginName) + " AU was not found.\n\n"
            "The app bundle is missing its bundled plug-in component. "
            "Rebuild or reinstall the app.");
        return;
    }

    const auto error = pluginHost.loadPlugin (
        pluginFile,
        audioEngine.getSampleRate(),
        audioEngine.getBlockSize());

    if (error.isNotEmpty())
    {
        showError (error);
        return;
    }

    auto* instance = pluginHost.getInstance();
    if (instance == nullptr)
    {
        showError (juce::String (appConfig::pluginName) + " was found but the Audio Unit instance could not be created.");
        return;
    }

    // Restore the last Audio Unit state before creating its editor,
    // so the plug-in GUI opens with the previously selected preset and controls.
    // No callback lock needed here: the instance is not attached to the
    // player yet, so the audio thread cannot be processing. Do not move
    // this after setProcessor() below without taking getCallbackLock().
    juce::MemoryBlock savedPluginState;
    if (pluginStateFile().loadFileAsData (savedPluginState)
        && ! savedPluginState.isEmpty()
        && savedPluginState.getSize() <= static_cast<size_t> (std::numeric_limits<int>::max()))
    {
        instance->setStateInformation (
            savedPluginState.getData(),
            static_cast<int> (savedPluginState.getSize()));
    }

    // Attach the processor as soon as its state is restored and before any
    // editor exists, so the amp stays audible even if the plug-in turns out
    // not to provide a view.
    audioEngine.setProcessor (instance);

    pluginEditor.reset (instance->createEditorIfNeeded());
    if (pluginEditor == nullptr)
    {
        showError (juce::String (appConfig::pluginName) + " loaded, but it did not provide an editor view.");
        return;
    }

    addAndMakeVisible (*pluginEditor);
    pluginEditor->setTopLeftPosition (0, 0);

    // Adopt the plug-in editor's exact size before the window is shown, so the
    // window never appears at the fallback size with an empty background border.
    const auto editorWidth = juce::jmax (1, pluginEditor->getWidth());
    const auto editorHeight = juce::jmax (1, pluginEditor->getHeight());
    setSize (editorWidth, editorHeight);
}

void MainComponent::openAudioSettings()
{
    if (audioSettingsWindow != nullptr)
    {
        audioSettingsWindow->toFront (true);
        return;
    }

    // Ownership transfers to the DialogWindow via setOwned() below; the
    // SafePointer member tracks it and is cleared automatically on close.
    auto* panel = new juce::AudioDeviceSelectorComponent (
        audioEngine.getDeviceManager(),
        /* minInputs */  1,
        /* maxInputs */  2,
        /* minOutputs */ 1,
        /* maxOutputs */ 2,
        /* showMidiInput */ true,
        /* showMidiOutput */ false,
        /* treatChannelsAsStereoPairs */ false,
        /* hideAdvancedOptionsWithButton */ false);

    panel->setSize (560, 520);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (panel);
    options.dialogTitle = "Audio / MIDI Settings";
    options.dialogBackgroundColour = juce::Colour (0xff202020);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    audioSettingsWindow = options.launchAsync();
}

void MainComponent::resizeWindowToPluginEditor()
{
    if (pluginEditor == nullptr)
        return;

    const auto editorWidth = juce::jmax (1, pluginEditor->getWidth());
    const auto editorHeight = juce::jmax (1, pluginEditor->getHeight());

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        // Skip when the window already has exactly this content size:
        // setContentComponentSize() unconditionally resizes, which would
        // re-enter resized() -> setBounds on the editor for no benefit.
        const auto border = window->getContentComponentBorder();
        const bool alreadySized = window->getWidth() == editorWidth + border.getLeftAndRight()
                               && window->getHeight() == editorHeight + border.getTopAndBottom();
        if (! alreadySized)
            window->setContentComponentSize (editorWidth, editorHeight);
    }
}

void MainComponent::showError (const juce::String& message)
{
    juce::AlertWindow::showAsync (
        juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::WarningIcon)
            .withTitle (appConfig::pluginName)
            .withMessage (message)
            .withButton ("OK"),
        nullptr);
}
