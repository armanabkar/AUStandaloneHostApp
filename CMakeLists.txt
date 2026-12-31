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

# --- React to a swapped plug-in in assets/ --------------------------------
# The .component file name drives the product name, AppConfig.h, the icon and
# the bundle embedded at build time. When a different plug-in is dropped in,
# everything generated for the previous one has to go, otherwise the old app
# bundle survives inside <target>_artefacts and is what gets launched.
set(AU_STAMP_FILE "${CMAKE_CURRENT_BINARY_DIR}/.bundled-au-name")
if(EXISTS "${AU_STAMP_FILE}")
    file(READ "${AU_STAMP_FILE}" PREVIOUS_AU_NAME)
else()
    set(PREVIOUS_AU_NAME "")
endif()

if(NOT PREVIOUS_AU_NAME STREQUAL AU_BUNDLE_NAME)
    if(PREVIOUS_AU_NAME)
        message(STATUS
            "Bundled plug-in changed (${PREVIOUS_AU_NAME} -> ${AU_BUNDLE_NAME}); "
            "purging the previous plug-in's build artefacts")
    endif()

    file(REMOVE_RECURSE
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
        "${CMAKE_CURRENT_BINARY_DIR}/AUStandaloneHost_artefacts"
    )

    file(WRITE "${AU_STAMP_FILE}" "${AU_BUNDLE_NAME}")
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

# A vendor CFBundleName could contain control characters, which would break
# the generated C string in AppConfig.h below. Flatten them to spaces.
string(REGEX REPLACE "[\r\n\t]" " " APP_NAME "${APP_NAME}")

# Self-healing sweep: remove .app bundles in the artefacts folder that do
# not match the current app name. The stamp purge above only fires when the
# .component *file name* changes, so an interrupted configure (stamp already
# advanced, generation never finished) or a same-file display-name change
# would otherwise leave the previous plug-in's app behind -- and build
# scripts that fall back to "the .app in Release/" could launch the wrong one.
file(GLOB ORPHANED_APPS LIST_DIRECTORIES true
    "${CMAKE_CURRENT_BINARY_DIR}/AUStandaloneHost_artefacts/*/*.app")
foreach(ORPHANED_APP IN LISTS ORPHANED_APPS)
    get_filename_component(ORPHANED_APP_NAME "${ORPHANED_APP}" NAME)
    if(NOT ORPHANED_APP_NAME STREQUAL "${APP_NAME}.app")
        message(STATUS "Removing orphaned app bundle from previous plug-in: ${ORPHANED_APP}")
        file(REMOVE_RECURSE "${ORPHANED_APP}")
    endif()
endforeach()

# build_macos.sh reads this instead of parsing the plug-in's Info.plist again.
set(APP_NAME_STAMP_FILE "${CMAKE_CURRENT_BINARY_DIR}/.app-name")
file(WRITE "${APP_NAME_STAMP_FILE}" "${APP_NAME}")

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

# JUCE's stock AU host resolves components globally by type/subtype/manufacturer,
# which can select another installed copy of the same AU. The pinned JUCE source
# is patched during FetchContent population so it asks our host for the exact
# AudioComponent registered from the app-bundled .component instead.
set(JUCE_VERSION "8.0.4")
set(JUCE_GIT_COMMIT "51d11a2be6d5c97ccf12b4e5e827006e19f0555a")
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${JUCE_GIT_COMMIT}
    GIT_SHALLOW TRUE
    PATCH_COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=<SOURCE_DIR>"
        "-DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/cmake/patches/juce-${JUCE_VERSION}-bundled-au.patch"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/apply-patch.cmake"
)
FetchContent_MakeAvailable(JUCE)

# Fail early with a clear message if a cached checkout was not patched.
set(BUNDLED_AU_SYMBOL "AUStandaloneHostGetBundledAudioComponent")
set(JUCE_AU_FORMAT_SOURCE
    "${juce_SOURCE_DIR}/modules/juce_audio_processors/format_types/juce_AudioUnitPluginFormat.mm")
if(NOT EXISTS "${JUCE_AU_FORMAT_SOURCE}")
    message(FATAL_ERROR "Could not find JUCE's AudioUnitPluginFormat.mm in ${juce_SOURCE_DIR}.")
endif()
file(READ "${JUCE_AU_FORMAT_SOURCE}" JUCE_AU_FORMAT_CONTENT)
if(NOT JUCE_AU_FORMAT_CONTENT MATCHES "${BUNDLED_AU_SYMBOL}")
    message(FATAL_ERROR
        "The JUCE checkout at ${juce_SOURCE_DIR} is missing the bundled-AU patch. "
        "Delete ${juce_SOURCE_DIR} and configure again.")
endif()

# macOS keys the microphone permission to this identifier plus the code
# signature, so it must stay identical for every build of every copy of the app.
set(APP_BUNDLE_ID "com.austandalonehost.app")

# Resolve the stable local signing identity once, at configure time. Without it
# the app would be signed ad-hoc, whose designated requirement is a per-build
# cdhash - macOS then treats every rebuild as a different app and re-asks for
# microphone permission on every launch. See scripts/ensure-signing-identity.sh.
set(APP_SIGN_IDENTITY "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/ensure-signing-identity.sh")
    execute_process(
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/ensure-signing-identity.sh"
        OUTPUT_VARIABLE APP_SIGN_IDENTITY
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE SIGNING_SETUP_RESULT
        ERROR_QUIET
    )
    if(NOT SIGNING_SETUP_RESULT EQUAL 0)
        set(APP_SIGN_IDENTITY "")
    endif()
endif()

if(APP_SIGN_IDENTITY STREQUAL "")
    message(STATUS "Code signing identity: none (ad-hoc; microphone permission will be re-asked after each rebuild)")
else()
    message(STATUS "Code signing identity: ${APP_SIGN_IDENTITY}")
endif()

juce_add_gui_app(AUStandaloneHost
    PRODUCT_NAME "${APP_NAME}"
    BUNDLE_ID "${APP_BUNDLE_ID}"
    COMPANY_NAME "AUStandaloneHost"
    MICROPHONE_PERMISSION_ENABLED TRUE
    HARDENED_RUNTIME_ENABLED FALSE
    ${APP_ICON_ARGS}
)

juce_generate_juce_header(AUStandaloneHost)

# Xcode would otherwise re-sign the bundle ad-hoc in its own build phase, after
# our POST_BUILD step, replacing the stable designated requirement with a
# per-build cdhash. The signature is produced exclusively by
# scripts/sign-app-bundle.sh so every generator yields the identical result.
set_target_properties(AUStandaloneHost PROPERTIES
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
)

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
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_LADSPA=0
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
    COMMAND ${CMAKE_COMMAND} -E rm -rf
        "$<TARGET_BUNDLE_DIR:AUStandaloneHost>/Contents/Resources/assets/${AU_BUNDLE_NAME}"
)
# copy_directory only adds/overwrites, so the rm above is what removes files
# that a newer version of the same-named .component no longer ships.
add_custom_command(TARGET AUStandaloneHost POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${AU_BUNDLE}"
        "$<TARGET_BUNDLE_DIR:AUStandaloneHost>/Contents/Resources/assets/${AU_BUNDLE_NAME}"
    COMMENT "Embedding ${AU_BUNDLE_NAME} into the app bundle"
)

# Must run last: signing before the plug-in is embedded would leave the bundle
# sealed with missing resources and macOS would reject it. Sealing costs
# ~5-8 s while hashing the bundle takes ~0.4 s, so previously made signatures
# are cached by content fingerprint and restored when the bundle is unchanged
# (see cmake/sign-if-needed.cmake). The copy above stays unconditional: on
# APFS it is nearly free (file clones) and always repairs the destination.
add_custom_command(TARGET AUStandaloneHost POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
            "-DAPP_BUNDLE_DIR=$<TARGET_BUNDLE_DIR:AUStandaloneHost>"
            "-DSIGN_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/scripts/sign-app-bundle.sh"
            "-DBUNDLE_ID=${APP_BUNDLE_ID}"
            "-DEXE_NAME=${APP_NAME}"
            "-DCACHE_DIR=${CMAKE_CURRENT_BINARY_DIR}/.sign-cache"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/sign-if-needed.cmake"
    COMMENT "Sealing ${APP_NAME} code signature"
)

# --- Tests (ctest) ---------------------------------------------------------
# Headless unit tests: plug-in validation and AU-registration error paths,
# exercised with throwaway fixture bundles. No real .component, audio
# device or plug-in instance is needed, so these run in CI. Disable with
# -DBUILD_TESTING=OFF if the extra target is unwanted.
include(CTest)
if(BUILD_TESTING)
    juce_add_console_app(AUStandaloneHostTests
        PRODUCT_NAME "AUStandaloneHostTests"
    )
    juce_generate_juce_header(AUStandaloneHostTests)

    target_sources(AUStandaloneHostTests PRIVATE
        tests/AUStandaloneHostTests.cpp
        src/PluginHost.cpp
        src/AudioEngine.cpp
        src/BundledAudioUnit.mm
    )

    target_include_directories(AUStandaloneHostTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${GENERATED_DIR}"
    )

    # Keep in sync with the AUStandaloneHost target above.
    target_compile_definitions(AUStandaloneHostTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=0
        JUCE_USE_OGGVORBIS=0
        JUCE_USE_MP3AUDIOFORMAT=0
        JUCE_MODAL_LOOPS_PERMITTED=0
        JUCE_PLUGINHOST_VST=0
        JUCE_PLUGINHOST_VST3=0
        JUCE_PLUGINHOST_LADSPA=0
        JUCE_PLUGINHOST_AU=1
    )

    target_link_libraries(AUStandaloneHostTests PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )

    add_test(NAME AUStandaloneHostTests COMMAND AUStandaloneHostTests)
    set_tests_properties(AUStandaloneHostTests PROPERTIES TIMEOUT 120)
endif()
