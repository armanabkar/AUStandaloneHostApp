cmake_minimum_required(VERSION 3.22)
project(GojiraXStandalone VERSION 1.0.0 LANGUAGES C CXX)

if(NOT APPLE)
    message(FATAL_ERROR "Archetype Gojira X is a macOS Audio Unit host and must be built on macOS with Xcode.")
endif()

enable_language(OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# JUCE's stock AU host resolves components globally by type/subtype/manufacturer.
# That can pick up another installed copy when the same AU identifier exists in
# more than one location. Patch the pinned JUCE source so our fixed host first asks
# for the exact AudioComponent reference registered from this app's assets/ bundle.
set(JUCE_AU_FORMAT_SOURCE
    "${juce_SOURCE_DIR}/modules/juce_audio_processors/format_types/juce_AudioUnitPluginFormat.mm")
if(NOT EXISTS "${JUCE_AU_FORMAT_SOURCE}")
    message(FATAL_ERROR "Could not find JUCE's AudioUnitPluginFormat.mm to apply the bundled-AU host patch.")
endif()

file(READ "${JUCE_AU_FORMAT_SOURCE}" JUCE_AU_FORMAT_CONTENT)
if(NOT JUCE_AU_FORMAT_CONTENT MATCHES "GojiraHostGetBundledAudioComponent")
    set(JUCE_AU_NAMESPACE_ANCHOR "namespace juce\n{")
    set(JUCE_AU_NAMESPACE_PATCH
        "namespace juce\n{\nextern \"C\" AudioComponent GojiraHostGetBundledAudioComponent (const AudioComponentDescription*);\n")
    string(FIND "${JUCE_AU_FORMAT_CONTENT}" "${JUCE_AU_NAMESPACE_ANCHOR}" JUCE_AU_NAMESPACE_POSITION)
    if(JUCE_AU_NAMESPACE_POSITION EQUAL -1)
        message(FATAL_ERROR "JUCE AU source layout changed; could not insert the bundled-component declaration.")
    endif()
    string(REPLACE "${JUCE_AU_NAMESPACE_ANCHOR}" "${JUCE_AU_NAMESPACE_PATCH}" JUCE_AU_FORMAT_CONTENT "${JUCE_AU_FORMAT_CONTENT}")

    set(JUCE_AU_LOOKUP_ORIGINAL
        "if ((auComponent = AudioComponentFindNext (nullptr, &componentDesc)) == nullptr)")
    set(JUCE_AU_LOOKUP_PATCH
        "if ((auComponent = GojiraHostGetBundledAudioComponent (&componentDesc)) == nullptr)")
    string(FIND "${JUCE_AU_FORMAT_CONTENT}" "${JUCE_AU_LOOKUP_ORIGINAL}" JUCE_AU_LOOKUP_POSITION)
    if(JUCE_AU_LOOKUP_POSITION EQUAL -1)
        message(FATAL_ERROR "JUCE AU source layout changed; could not patch component resolution.")
    endif()
    string(REPLACE "${JUCE_AU_LOOKUP_ORIGINAL}" "${JUCE_AU_LOOKUP_PATCH}" JUCE_AU_FORMAT_CONTENT "${JUCE_AU_FORMAT_CONTENT}")
    file(WRITE "${JUCE_AU_FORMAT_SOURCE}" "${JUCE_AU_FORMAT_CONTENT}")
endif()

juce_add_gui_app(GojiraXStandalone
    PRODUCT_NAME              "Archetype Gojira X"
    BUNDLE_ID                 "com.gojirahost.standalone"
    COMPANY_NAME              "GojiraHost"
    MICROPHONE_PERMISSION_ENABLED TRUE
    HARDENED_RUNTIME_ENABLED  FALSE
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.png"
)

juce_generate_juce_header(GojiraXStandalone)

target_sources(GojiraXStandalone PRIVATE
    src/Main.cpp
    src/MainComponent.cpp
    src/PluginHost.cpp
    src/AudioEngine.cpp
    src/Settings.cpp
    src/BundledAudioUnit.mm
)

target_compile_definitions(GojiraXStandalone PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_AU=1
    JUCE_MODAL_LOOPS_PERMITTED=1
)

target_link_libraries(GojiraXStandalone PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_audio_devices
    juce::juce_graphics
    juce::juce_gui_extra
    juce::juce_core
    "-framework AudioToolbox"
    "-framework CoreAudio"
    "-framework CoreFoundation"
    "-framework Foundation"
    "-framework AppKit"
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# Bundle the user's own Gojira X AUv2 component inside the app's Resources.
# Put the complete .component directory in assets/ before configuring CMake.
file(GLOB GOJIRA_AU_BUNDLES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/*.component"
)

if(GOJIRA_AU_BUNDLES)
    add_custom_command(TARGET GojiraXStandalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_BUNDLE_DIR:GojiraXStandalone>/Contents/Resources/assets"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_BUNDLE_DIR:GojiraXStandalone>/Contents/Resources/assets"
        COMMENT "Embedding the AU component(s) from assets/ into the app bundle"
    )
else()
    message(FATAL_ERROR
        "No AUv2 .component bundle found in assets/. Put your Gojira X AU at "
        "assets/Gojira X.component, then re-run CMake. This fixed-plugin host cannot be built without it."
    )
endif()
