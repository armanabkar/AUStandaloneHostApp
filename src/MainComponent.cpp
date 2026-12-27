#include "MainComponent.h"
#include "Settings.h"
#include <limits>

MainComponent::MainComponent()
{
    setSize (fallbackWidth, fallbackHeight);

    auto savedAudio = Settings::getAudioDeviceState();
    audioEngine.initialise (savedAudio.get());

   #if JUCE_MAC
    // Put all app commands in macOS's native application menu (the menu
    // bearing the app name). Do not create another top-level JUCE menu.
    juce::PopupMenu appMenu;
    appMenu.addItem (aboutMenuItem, "About Archetype Gojira X");
    appMenu.addItem (audioSettingsMenuItem, "Audio / MIDI Settings");
    juce::MenuBarModel::setMacMainMenu (this, &appMenu);
   #endif

    loadBundledPlugin();
}

MainComponent::~MainComponent()
{
   #if JUCE_MAC
    if (juce::MenuBarModel::getMacMainMenu() == this)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif

    // Persist the audio-device configuration exactly as before.
    if (auto state = audioEngine.getDeviceManager().createStateXml())
        Settings::setAudioDeviceState (*state);

    // Save the Audio Unit's opaque state before detaching or destroying it.
    // This captures the current preset and the plug-in's edited parameter values.
    if (auto* instance = pluginHost.getInstance())
    {
        juce::MemoryBlock pluginState;
        instance->getStateInformation (pluginState);
        if (! pluginState.isEmpty())
            Settings::savePluginState (pluginState);
    }

    audioEngine.setProcessor (nullptr);
    pluginEditor.reset();
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff111111));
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
    else if (menuItemID == aboutMenuItem)
        juce::AlertWindow::showMessageBoxAsync (
            juce::MessageBoxIconType::InfoIcon,
            "Archetype Gojira X",
            "A minimal standalone host for your installed Archetype Gojira X Audio Unit.");
    else if (menuItemID == quitMenuItem)
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

juce::File MainComponent::findBundledGojiraComponent() const
{
    juce::Array<juce::File> searchRoots;

    const auto application = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    if (application.isDirectory())
        searchRoots.add (application.getChildFile ("Contents/Resources/assets"));

    const auto executable = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    if (executable.existsAsFile())
    {
        const auto contents = executable.getParentDirectory().getParentDirectory();
        searchRoots.add (contents.getChildFile ("Resources/assets"));
    }

    searchRoots.add (juce::File::getCurrentWorkingDirectory().getChildFile ("assets"));

    juce::Array<juce::File> bundles;
    for (const auto& root : searchRoots)
    {
        if (! root.isDirectory())
            continue;

        juce::Array<juce::File> found;
        root.findChildFiles (found, juce::File::findDirectories, false, "*.component");
        for (const auto& bundle : found)
        {
            if (! bundles.contains (bundle))
                bundles.add (bundle);
        }
    }

    for (const auto& bundle : bundles)
        if (bundle.getFileName().containsIgnoreCase ("Gojira"))
            return bundle;

    // If the assets folder contains exactly one AU component, use it as the fixed plugin.
    return bundles.size() == 1 ? bundles.getFirst() : juce::File();
}

void MainComponent::loadBundledPlugin()
{
    const auto pluginFile = findBundledGojiraComponent();

    if (! pluginFile.isDirectory())
    {
        showError (
            "Gojira X AU was not found.\n\n"
            "Place the complete 'Gojira X.component' bundle inside the project's assets/ folder, "
            "then re-run CMake and build again.\n\n"
            "The AU bundle is not included in this source archive.");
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
        showError ("Gojira X was found but the Audio Unit instance could not be created.");
        return;
    }

    // Restore the last complete Audio Unit state before creating its editor,
    // so the plug-in GUI opens with the previously selected preset and controls.
    juce::MemoryBlock savedPluginState;
    if (Settings::loadPluginState (savedPluginState)
        && ! savedPluginState.isEmpty()
        && savedPluginState.getSize() <= static_cast<size_t> (std::numeric_limits<int>::max()))
    {
        instance->setStateInformation (
            savedPluginState.getData(),
            static_cast<int> (savedPluginState.getSize()));
    }

    pluginEditor.reset (instance->createEditorIfNeeded());
    if (pluginEditor == nullptr)
    {
        showError ("Gojira X loaded, but it did not provide an editor view.");
        return;
    }

    addAndMakeVisible (*pluginEditor);
    pluginEditor->setTopLeftPosition (0, 0);
    audioEngine.setProcessor (instance);

    const juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::MessageManager::callAsync ([safeThis]
    {
        if (safeThis != nullptr)
            safeThis->resizeWindowToPluginEditor();
    });
}

void MainComponent::openAudioSettings()
{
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
    options.launchAsync();
}

void MainComponent::resizeWindowToPluginEditor()
{
    if (pluginEditor == nullptr)
        return;

    const auto editorWidth = juce::jmax (1, pluginEditor->getWidth());
    const auto editorHeight = juce::jmax (1, pluginEditor->getHeight());

    if (getWidth() != editorWidth || getHeight() != editorHeight)
        setSize (editorWidth, editorHeight);

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
    {
        window->setContentComponentSize (editorWidth, editorHeight);

        window->centreWithSize (window->getWidth(), window->getHeight());
    }
}

void MainComponent::showError (const juce::String& message)
{
    juce::AlertWindow::showAsync (
        juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::WarningIcon)
            .withTitle ("Archetype Gojira X")
            .withMessage (message)
            .withButton ("OK"),
        nullptr);
}
