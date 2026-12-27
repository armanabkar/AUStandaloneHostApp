#include "Settings.h"

namespace
{
    constexpr const char* rootTag = "GojiraXStandalone";
    constexpr const char* audioTag = "AudioDevice";
    constexpr const char* windowTag = "WindowBounds";
}

juce::File Settings::getSettingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("GojiraXStandalone")
        .getChildFile ("settings.xml");
}

std::unique_ptr<juce::XmlElement> Settings::loadRoot()
{
    const auto file = getSettingsFile();
    if (file.existsAsFile())
        if (auto xml = juce::XmlDocument::parse (file))
            return xml;

    return std::make_unique<juce::XmlElement> (rootTag);
}

void Settings::saveRoot (const juce::XmlElement& root)
{
    const auto file = getSettingsFile();
    file.getParentDirectory().createDirectory();
    root.writeTo (file);
}

std::unique_ptr<juce::XmlElement> Settings::getAudioDeviceState()
{
    auto root = loadRoot();
    if (auto* wrapper = root->getChildByName (audioTag))
        if (auto* child = wrapper->getFirstChildElement())
            return std::make_unique<juce::XmlElement> (*child);

    return nullptr;
}

void Settings::setAudioDeviceState (const juce::XmlElement& state)
{
    auto root = loadRoot();
    if (auto* previous = root->getChildByName (audioTag))
        root->removeChildElement (previous, true);

    auto* wrapper = root->createNewChildElement (audioTag);
    wrapper->addChildElement (new juce::XmlElement (state));
    saveRoot (*root);
}


bool Settings::loadPluginState (juce::MemoryBlock& state)
{
    const auto file = getSettingsFile().getSiblingFile ("plugin-state.bin");
    return file.existsAsFile() && file.loadFileAsData (state);
}

bool Settings::savePluginState (const juce::MemoryBlock& state)
{
    if (state.isEmpty())
        return false;

    const auto file = getSettingsFile().getSiblingFile ("plugin-state.bin");
    file.getParentDirectory().createDirectory();
    return file.replaceWithData (state.getData(), state.getSize());
}

juce::Rectangle<int> Settings::getWindowBounds()
{
    auto root = loadRoot();
    if (auto* element = root->getChildByName (windowTag))
    {
        const auto x = element->getIntAttribute ("x", 0);
        const auto y = element->getIntAttribute ("y", 0);
        const auto width = element->getIntAttribute ("width", 0);
        const auto height = element->getIntAttribute ("height", 0);

        if (width > 0 && height > 0)
            return { x, y, width, height };
    }

    return {};
}

void Settings::setWindowBounds (juce::Rectangle<int> bounds)
{
    if (bounds.isEmpty())
        return;

    auto root = loadRoot();
    if (auto* previous = root->getChildByName (windowTag))
        root->removeChildElement (previous, true);

    auto* element = root->createNewChildElement (windowTag);
    element->setAttribute ("x", bounds.getX());
    element->setAttribute ("y", bounds.getY());
    element->setAttribute ("width", bounds.getWidth());
    element->setAttribute ("height", bounds.getHeight());
    saveRoot (*root);
}
