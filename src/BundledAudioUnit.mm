#include "BundledAudioUnit.h"

#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreFoundation/CoreFoundation.h>

#include <mutex>

namespace
{
    AudioComponentDescription bundledDescription {};
    AudioComponent bundledComponent = nullptr;
    CFBundleRef bundledBundle = nullptr;
    std::mutex registryMutex;

    // OSTypes are four ASCII characters packed big-endian; anything else in
    // an AudioComponents entry is invalid.
    OSType makeOSType (NSString* value)
    {
        if (value == nil || [value lengthOfBytesUsingEncoding:NSASCIIStringEncoding] != 4)
            return 0;

        const char* chars = [value cStringUsingEncoding:NSASCIIStringEncoding];
        if (chars == nullptr)
            return 0;

        return (static_cast<OSType> (static_cast<unsigned char> (chars[0])) << 24)
             | (static_cast<OSType> (static_cast<unsigned char> (chars[1])) << 16)
             | (static_cast<OSType> (static_cast<unsigned char> (chars[2])) << 8)
             |  static_cast<OSType> (static_cast<unsigned char> (chars[3]));
    }

    UInt32 numberFromDictionary (NSDictionary* dictionary, NSString* key, UInt32 fallback)
    {
        id value = dictionary[key];
        if ([value respondsToSelector:@selector(unsignedIntValue)])
            return static_cast<UInt32> ([value unsignedIntValue]);
        if ([value respondsToSelector:@selector(intValue)])
            return static_cast<UInt32> ([value intValue]);
        return fallback;
    }

    // The patched JUCE AU format asks for a component by description; hand
    // back only our exact registration, never another installed copy.
    bool descriptionsMatch (const AudioComponentDescription& lhs,
                            const AudioComponentDescription& rhs)
    {
        return lhs.componentType == rhs.componentType
            && lhs.componentSubType == rhs.componentSubType
            && lhs.componentManufacturer == rhs.componentManufacturer;
    }
}

juce::String registerBundledAudioUnit (const juce::File& componentBundle)
{
    {
        const std::lock_guard<std::mutex> lock (registryMutex);
        if (bundledComponent != nullptr)
            return {};
    }

    if (! componentBundle.isDirectory())
        return "The AU component folder does not exist: " + componentBundle.getFullPathName();

    const juce::String nativePath = componentBundle.getFullPathName();
    const char* const utf8Path = nativePath.toUTF8();
    NSString* bundlePath = [NSString stringWithUTF8String:utf8Path];
    if (bundlePath == nil)
        return "Could not convert the AU bundle path to a macOS path.";

    NSBundle* nsBundle = [NSBundle bundleWithPath:bundlePath];
    if (nsBundle == nil)
        return "macOS could not open the bundled AU component's Info.plist.";

    NSArray* components = [nsBundle infoDictionary][@"AudioComponents"];
    if (![components isKindOfClass:[NSArray class]] || components.count == 0)
        return "The selected component has no AudioComponents entry in its Info.plist.";

    // JUCE's AU format obtains the first AudioComponents entry from the bundle.
    // Register that exact factory and retain the AudioComponent reference returned
    // by Core Audio, so the host can instantiate this app-bundled copy explicitly.
    id firstItem = components.firstObject;
    if (![firstItem isKindOfClass:[NSDictionary class]])
        return "The first AudioComponents entry in the AU Info.plist is invalid.";

    NSDictionary* entry = (NSDictionary*) firstItem;
    AudioComponentDescription description {};
    description.componentType = makeOSType (entry[@"type"]);
    description.componentSubType = makeOSType (entry[@"subtype"]);
    description.componentManufacturer = makeOSType (entry[@"manufacturer"]);
    description.componentFlags = numberFromDictionary (entry, @"flags", 0);
    description.componentFlagsMask = numberFromDictionary (entry, @"flagsMask", 0);

    if (description.componentType == 0
        || description.componentSubType == 0
        || description.componentManufacturer == 0)
        return "The AU Info.plist does not contain a valid Audio Unit type/subtype/manufacturer description.";

    NSURL* bundleURL = [NSURL fileURLWithPath:bundlePath isDirectory:YES];
    CFBundleRef cfBundle = CFBundleCreate (kCFAllocatorDefault, (__bridge CFURLRef) bundleURL);
    if (cfBundle == nullptr)
        return "Core Foundation could not create a bundle reference for the AU.";

    // Load the executable so the factory function below is callable. The
    // bundle stays loaded for the process lifetime via the retained
    // registration (see BundledAudioUnit.h).
    if (! CFBundleLoadExecutable (cfBundle))
    {
        CFRelease (cfBundle);
        return "macOS could not load the AU executable from the bundled component. Check its signature, dependencies and CPU architecture.";
    }

    NSString* factoryName = entry[@"factoryFunction"];
    if (factoryName == nil || factoryName.length == 0)
    {
        CFRelease (cfBundle);
        return "The bundled AU does not declare a factoryFunction in its Info.plist.";
    }

    void* factoryPointer = CFBundleGetFunctionPointerForName (
        cfBundle, (__bridge CFStringRef) factoryName);
    if (factoryPointer == nullptr)
    {
        CFRelease (cfBundle);
        return "The AU factoryFunction could not be found in the bundled executable.";
    }

    NSString* displayName = entry[@"name"];
    if (displayName == nil || displayName.length == 0)
    {
        id bundleName = [nsBundle infoDictionary][@"CFBundleName"];
        displayName = (bundleName != nil) ? bundleName : @"Bundled Audio Unit";
    }

    const UInt32 version = numberFromDictionary (entry, @"version", 0);
    const auto factory = reinterpret_cast<AudioComponentFactoryFunction> (factoryPointer);
    const AudioComponent registered = AudioComponentRegister (
        &description, (__bridge CFStringRef) displayName, version, factory);

    if (registered == nullptr)
    {
        CFRelease (cfBundle);
        return "Core Audio did not return a component reference for the AU bundled inside this app. "
               "The embedded AU could not be registered for direct loading.";
    }

    {
        const std::lock_guard<std::mutex> lock (registryMutex);

        // Re-check under the lock: another caller may have registered while
        // this thread was loading the bundle above (not reachable with the
        // current single call site on the message thread, but overwriting
        // the globals would leak the winner's bundle and lose its component).
        if (bundledComponent != nullptr)
        {
            CFRelease (cfBundle);
            return {};
        }

        bundledDescription = description;
        bundledComponent = registered;
        bundledBundle = cfBundle;
    }

    return {};
}

// Called by the JUCE AU-host patch in cmake/patches/. Returning the retained
// component reference bypasses a global lookup that could select another installed
// copy with the same four-character Audio Unit identifier.
extern "C" AudioComponent AUStandaloneHostGetBundledAudioComponent (const AudioComponentDescription*);

extern "C" AudioComponent AUStandaloneHostGetBundledAudioComponent (
    const AudioComponentDescription* description)
{
    if (description == nullptr)
        return nullptr;

    const std::lock_guard<std::mutex> lock (registryMutex);
    if (bundledComponent == nullptr)
        return nullptr;

    return descriptionsMatch (bundledDescription, *description) ? bundledComponent : nullptr;
}
