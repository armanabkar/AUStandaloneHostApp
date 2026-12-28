cmake_minimum_required(VERSION 3.22)
project(AUStandaloneHost VERSION 1.0.0 LANGUAGES C CXX)

if(NOT APPLE)
    message(FATAL_ERROR "AUStandaloneHost is a macOS Audio Unit host and must be built on macOS with Xcode.")
endif()

enable_language(OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")

# The single .component in assets/ is the source of truth for the app name and icon.
file(GLOB BUNDLED_AU_BUNDLES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/*.component"
)
if(NOT BUNDLED_AU_BUNDLES)
    message(FATAL_ERROR
        "No AUv2 .component bundle found in assets/. Put your .component bundle there, then re-run CMake.")
endif()

list(LENGTH BUNDLED_AU_BUNDLES BUNDLED_AU_COUNT)
list(GET BUNDLED_AU_BUNDLES 0 AU_BUNDLE)
get_filename_component(AU_BUNDLE_NAME "${AU_BUNDLE}" NAME)
if(BUNDLED_AU_COUNT GREATER 1)
    message(WARNING "Multiple .component bundles in assets/; using ${AU_BUNDLE}")
endif()

set(AU_INFO_PLIST "${AU_BUNDLE}/Contents/Info.plist")
set(APP_NAME "")
if(EXISTS "${AU_INFO_PLIST}")
    foreach(PLIST_KEY IN ITEMS CFBundleName CFBundleDisplayName)
        execute_process(
            COMMAND plutil -extract ${PLIST_KEY} raw -o - "${AU_INFO_PLIST}"
            OUTPUT_VARIABLE PLIST_VALUE
            RESULT_VARIABLE PLIST_RESULT
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(PLIST_RESULT EQUAL 0 AND NOT PLIST_VALUE STREQUAL "")
            set(APP_NAME "${PLIST_VALUE}")
            break()
        endif()
    endforeach()
endif()
if(APP_NAME STREQUAL "")
    get_filename_component(APP_NAME "${AU_BUNDLE}" NAME_WE)
endif()

set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_DIR}")
string(REPLACE "\\" "\\\\" APP_PLUGIN_NAME "${APP_NAME}")
string(REPLACE "\"" "\\\"" APP_PLUGIN_NAME "${APP_PLUGIN_NAME}")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/AppConfig.h.in"
    "${GENERATED_DIR}/AppConfig.h" @ONLY)

# Prefer the icon inside the plug-in bundle; fall back to assets/app-icon.png.
set(APP_ICON "")
set(APP_ICON_SOURCE "")
if(EXISTS "${AU_INFO_PLIST}")
    execute_process(
        COMMAND plutil -extract CFBundleIconFile raw -o - "${AU_INFO_PLIST}"
        OUTPUT_VARIABLE ICON_FILE
        RESULT_VARIABLE ICON_RESULT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(ICON_RESULT EQUAL 0 AND NOT ICON_FILE STREQUAL "")
        if(NOT ICON_FILE MATCHES "\\.(icns|png|jpg|jpeg)$")
            set(ICON_FILE "${ICON_FILE}.icns")
        endif()
        set(PLUGIN_ICON "${AU_BUNDLE}/Contents/Resources/${ICON_FILE}")
        if(EXISTS "${PLUGIN_ICON}")
            if(ICON_FILE MATCHES "\\.icns$")
                set(CONVERTED_ICON "${GENERATED_DIR}/bundle-app-icon.png")
                execute_process(
                    COMMAND sips -s format png "${PLUGIN_ICON}" --out "${CONVERTED_ICON}"
                    RESULT_VARIABLE SIPS_RESULT
                    OUTPUT_QUIET ERROR_QUIET
                )
                if(SIPS_RESULT EQUAL 0 AND EXISTS "${CONVERTED_ICON}")
                    set(APP_ICON "${CONVERTED_ICON}")
                    set(APP_ICON_SOURCE "plug-in bundle (${ICON_FILE})")
                endif()
            else()
                set(APP_ICON "${PLUGIN_ICON}")
                set(APP_ICON_SOURCE "plug-in bundle (${ICON_FILE})")
            endif()
        endif()
    endif()
endif()
if(NOT APP_ICON AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.png")
    set(APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/app-icon.png")
    set(APP_ICON_SOURCE "assets/app-icon.png")
endif()
if(APP_ICON)
    list(APPEND APP_ICON_ARGS ICON_BIG "${APP_ICON}")
endif()

message(STATUS "Hosting plug-in: ${APP_NAME}")
message(STATUS "App icon: ${APP_ICON_SOURCE}")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# Patch JUCE's AudioUnitPluginFormat so it resolves only the bundled AU.
set(BUNDLED_AU_SYMBOL "AUStandaloneHostGetBundledAudioComponent")
set(JUCE_AU_FORMAT_SOURCE
    "${juce_SOURCE_DIR}/modules/juce_audio_processors/format_types/juce_AudioUnitPluginFormat.mm")
if(NOT EXISTS "${JUCE_AU_FORMAT_SOURCE}")
    message(FATAL_ERROR "Could not find JUCE's AudioUnitPluginFormat.mm to apply the bundled-AU host patch.")
endif()

file(READ "${JUCE_AU_FORMAT_SOURCE}" JUCE_AU_FORMAT_CONTENT)
if(NOT JUCE_AU_FORMAT_CONTENT MATCHES "${BUNDLED_AU_SYMBOL}")
    set(JUCE_AU_NAMESPACE_ANCHOR "namespace juce\n{")
    set(JUCE_AU_NAMESPACE_PATCH
        "namespace juce\n{\nextern \"C\" AudioComponent ${BUNDLED_AU_SYMBOL} (const AudioComponentDescription*);\n")
    string(FIND "${JUCE_AU_FORMAT_CONTENT}" "${JUCE_AU_NAMESPACE_ANCHOR}" JUCE_AU_NAMESPACE_POSITION)
    if(JUCE_AU_NAMESPACE_POSITION EQUAL -1)
        message(FATAL_ERROR "JUCE AU source layout changed; could not insert the bundled-component declaration.")
    endif()

    string(REPLACE "${JUCE_AU_NAMESPACE_ANCHOR}" "${JUCE_AU_NAMESPACE_PATCH}"
        JUCE_AU_FORMAT_CONTENT "${JUCE_AU_FORMAT_CONTENT}")

    set(JUCE_AU_LOOKUP_ORIGINAL
        "if ((auComponent = AudioComponentFindNext (nullptr, &componentDesc)) == nullptr)")
    set(JUCE_AU_LOOKUP_PATCH
        "if ((auComponent = ${BUNDLED_AU_SYMBOL} (&componentDesc)) == nullptr)")
    string(FIND "${JUCE_AU_FORMAT_CONTENT}" "${JUCE_AU_LOOKUP_ORIGINAL}" JUCE_AU_LOOKUP_POSITION)
    if(JUCE_AU_LOOKUP_POSITION EQUAL -1)
        message(FATAL_ERROR "JUCE AU source layout changed; could not patch component resolution.")
    endif()

    string(REPLACE "${JUCE_AU_LOOKUP_ORIGINAL}" "${JUCE_AU_LOOKUP_PATCH}"
        JUCE_AU_FORMAT_CONTENT "${JUCE_AU_FORMAT_CONTENT}")

    file(WRITE "${JUCE_AU_FORMAT_SOURCE}" "${JUCE_AU_FORMAT_CONTENT}")
endif()

juce_add_gui_app(AUStandaloneHost
    PRODUCT_NAME "${APP_NAME}"
    BUNDLE_ID "com.austandalonehost.app"
    COMPANY_NAME "AUStandaloneHost"
    MICROPHONE_PERMISSION_ENABLED TRUE
    HARDENED_RUNTIME_ENABLED FALSE
    ${APP_ICON_ARGS}
)

juce_generate_juce_header(AUStandaloneHost)

target_include_directories(AUStandaloneHost PRIVATE "${GENERATED_DIR}")

target_sources(AUStandaloneHost PRIVATE
    src/Main.cpp
    src/MainComponent.cpp
    src/PluginHost.cpp
    src/AudioEngine.cpp
    src/BundledAudioUnit.mm
    src/MacNativeTitleBar.mm
)

target_compile_definitions(AUStandaloneHost PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_AU=1
)

target_link_libraries(AUStandaloneHost PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# Bundle the plug-in inside the app's Resources.
add_custom_command(TARGET AUStandaloneHost POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_BUNDLE_DIR:AUStandaloneHost>/Contents/Resources/assets"
)

add_custom_command(TARGET AUStandaloneHost POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${AU_BUNDLE}"
        "$<TARGET_BUNDLE_DIR:AUStandaloneHost>/Contents/Resources/assets/${AU_BUNDLE_NAME}"
    COMMENT "Embedding ${AU_BUNDLE_NAME} into the app bundle"
)
