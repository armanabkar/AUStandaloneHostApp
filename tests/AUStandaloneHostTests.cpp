#include "AppConfig.h"
#include "AudioEngine.h"
#include "BundledAudioUnit.h"
#include "PluginHost.h"

#include <cstdio>

namespace
{
    int numChecks = 0;
    int numFailures = 0;

    void check (bool condition, const juce::String& what)
    {
        ++numChecks;
        if (! condition)
        {
            ++numFailures;
            const auto message = "FAIL: " + what;
            std::printf ("%s\n", message.toRawUTF8());
        }
    }

    void checkErrorContains (const juce::String& error, const char* expectedSubstring,
                             const juce::String& what)
    {
        check (error.contains (expectedSubstring),
               what + " (expected substring \"" + expectedSubstring + "\", got \"" + error + "\")");
    }

    juce::String plistWithAudioComponent (const juce::String& componentEntryXml)
    {
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
               "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
               "<plist version=\"1.0\">\n<dict>\n"
               "    <key>CFBundleName</key><string>FixtureAmp</string>\n"
               "    <key>CFBundleExecutable</key><string>FixtureAmp</string>\n"
               "    <key>AudioComponents</key>\n    <array>\n"
               + componentEntryXml +
               "\n    </array>\n</dict>\n</plist>\n";
    }

    const char* validOstypesEntry =
        "        <dict>\n"
        "            <key>type</key><string>aufx</string>\n"
        "            <key>subtype</key><string>STUB</string>\n"
        "            <key>manufacturer</key><string>STUB</string>\n"
        "            <key>factoryFunction</key><string>FixtureFactory</string>\n"
        "        </dict>";

    // Creates <root>/<name>/Contents/Info.plist (unless infoPlist is empty)
    // and returns the bundle directory.
    juce::File makeComponentBundle (const juce::File& root, const juce::String& name,
                                    const juce::String& infoPlist)
    {
        const auto bundle = root.getChildFile (name);
        bundle.createDirectory();

        if (infoPlist.isNotEmpty())
        {
            const auto contents = bundle.getChildFile ("Contents");
            contents.createDirectory();
            contents.getChildFile ("Info.plist").replaceWithText (infoPlist);
        }

        return bundle;
    }

    void runRegistrationTests (const juce::File& root)
    {
        // Every case here must fail *before* registration succeeds: a process
        // may register only one bundle (see BundledAudioUnit.h), so a success
        // would poison the remaining cases. All of these return an error
        // string instead and leave the registry empty.
        checkErrorContains (registerBundledAudioUnit (root.getChildFile ("Missing.component")),
                            "does not exist",
                            "register: nonexistent bundle");

        const auto emptyBundle = makeComponentBundle (root, "Empty.component", {});
        check (registerBundledAudioUnit (emptyBundle).isNotEmpty(),
               "register: bundle without Info.plist errors");

        const auto noAudioComponents = makeComponentBundle (
            root, "NoAudioComponents.component",
            plistWithAudioComponent (""));
        checkErrorContains (registerBundledAudioUnit (noAudioComponents),
                            "no AudioComponents entry",
                            "register: empty AudioComponents array");

        const auto stringEntry = makeComponentBundle (
            root, "StringEntry.component",
            plistWithAudioComponent ("        <string>oops</string>"));
        checkErrorContains (registerBundledAudioUnit (stringEntry),
                            "first AudioComponents entry",
                            "register: non-dictionary AudioComponents entry");

        const auto shortOstypes = makeComponentBundle (
            root, "ShortOSType.component",
            plistWithAudioComponent (
                "        <dict>\n"
                "            <key>type</key><string>au</string>\n"
                "            <key>subtype</key><string>STUB</string>\n"
                "            <key>manufacturer</key><string>STUB</string>\n"
                "        </dict>"));
        checkErrorContains (registerBundledAudioUnit (shortOstypes),
                            "valid Audio Unit type/subtype/manufacturer",
                            "register: OSType shorter than four characters");

        const auto numericOstypes = makeComponentBundle (
            root, "NumericOSType.component",
            plistWithAudioComponent (
                "        <dict>\n"
                "            <key>type</key><integer>1635085520</integer>\n"
                "            <key>subtype</key><string>STUB</string>\n"
                "            <key>manufacturer</key><string>STUB</string>\n"
                "        </dict>"));
        checkErrorContains (registerBundledAudioUnit (numericOstypes),
                            "valid Audio Unit type/subtype/manufacturer",
                            "register: numeric (non-string) OSType");

        const auto noExecutable = makeComponentBundle (
            root, "NoExecutable.component",
            plistWithAudioComponent (validOstypesEntry));
        checkErrorContains (registerBundledAudioUnit (noExecutable),
                            "could not load the AU executable",
                            "register: valid OSTypes but no executable in bundle");
    }

    void runPluginHostTests (const juce::File& root)
    {
        PluginHost host;
        const auto validLookingBundle = makeComponentBundle (
            root, "FixtureAmp.component", plistWithAudioComponent (validOstypesEntry));
        const auto noAudioComponents = makeComponentBundle (
            root, "HostNoAudioComponents.component",
            plistWithAudioComponent (""));

        checkErrorContains (host.loadPlugin (validLookingBundle, 0.0, 128),
                            "invalid sample rate or block size",
                            "PluginHost: zero sample rate");
        checkErrorContains (host.loadPlugin (validLookingBundle, -48000.0, 128),
                            "invalid sample rate or block size",
                            "PluginHost: negative sample rate");
        checkErrorContains (host.loadPlugin (validLookingBundle, 48000.0, 0),
                            "invalid sample rate or block size",
                            "PluginHost: zero block size");
        checkErrorContains (host.loadPlugin (validLookingBundle, 48000.0, -128),
                            "invalid sample rate or block size",
                            "PluginHost: negative block size");

        checkErrorContains (host.loadPlugin (root.getChildFile ("Missing.component"), 48000.0, 128),
                            "is not a valid .component bundle",
                            "PluginHost: nonexistent bundle");

        const auto regularFile = root.getChildFile ("Regular.component");
        regularFile.replaceWithText ("not a bundle");
        checkErrorContains (host.loadPlugin (regularFile, 48000.0, 128),
                            "is not a valid .component bundle",
                            "PluginHost: regular file with .component extension");

        const auto wrongExtension = makeComponentBundle (root, "FixtureAmp.app", {});
        checkErrorContains (host.loadPlugin (wrongExtension, 48000.0, 128),
                            "is not a valid .component bundle",
                            "PluginHost: directory without .component extension");

        // Registration failures are propagated unchanged to the caller.
        checkErrorContains (host.loadPlugin (noAudioComponents, 48000.0, 128),
                            "no AudioComponents entry",
                            "PluginHost: registration error for bundle without AudioComponents");
        checkErrorContains (host.loadPlugin (validLookingBundle, 48000.0, 128),
                            "could not load the AU executable",
                            "PluginHost: registration error for bundle without executable");

        check (host.getInstance() == nullptr,
               "PluginHost: no instance after failed loads");
    }

    void runAudioEngineTests()
    {
        AudioEngine engine;

        // No device has been opened (initialise() was not called), so the
        // documented fallbacks used before a device starts must apply.
        check (engine.getDeviceManager().getCurrentAudioDevice() == nullptr,
               "AudioEngine: no current device before initialise");
        check (engine.getSampleRate() == 48000.0,
               "AudioEngine: fallback sample rate is 48000");
        check (engine.getBlockSize() == 128,
               "AudioEngine: fallback block size is 128");

        engine.setProcessor (nullptr); // must be a safe no-op
        check (engine.getDeviceManager().getCurrentAudioDevice() == nullptr,
               "AudioEngine: setProcessor(nullptr) leaves device untouched");
    }
}

int main (int, char**)
{
    // Message thread for AudioDeviceManager / AudioProcessorPlayer. Declared
    // first so it outlives every test object below.
    const juce::ScopedJuceInitialiser_GUI guiInitialiser;

    check (juce::String (appConfig::pluginName).isNotEmpty(),
           "AppConfig: plug-in name is generated from the bundled .component");
    check (juce::String (appConfig::version).isNotEmpty(),
           "AppConfig: version is generated");

    const auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("AUStandaloneHostTests-"
                                             + juce::String (juce::Random::getSystemRandom().nextInt()));
    tempRoot.createDirectory();

    runRegistrationTests (tempRoot);
    runPluginHostTests (tempRoot);
    runAudioEngineTests();

    const auto cleanedUp = tempRoot.deleteRecursively();
    check (cleanedUp, "fixtures cleaned up: " + tempRoot.getFullPathName());

    std::printf ("%d checks, %d failures\n", numChecks, numFailures);
    return numFailures == 0 ? 0 : 1;
}
