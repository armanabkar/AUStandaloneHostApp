#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${ROOT}/build-xcode"
# Written by CMakeLists.txt at configure time; read here before configuring.
STAMP_FILE="${BUILD_DIR}/.bundled-au-name"

shopt -s nullglob
AU_BUNDLES=("${ROOT}"/assets/*.component)
shopt -u nullglob

if [ ${#AU_BUNDLES[@]} -eq 0 ]; then
    echo "No .component bundle found in assets/. Copy your AUv2 plug-in bundle there first." >&2
    exit 1
fi

AU_BUNDLE="${AU_BUNDLES[0]}"
AU_NAME="$(basename "$AU_BUNDLE" .component)"
# Must match what CMakeLists.txt writes into the stamp, extension included.
AU_BUNDLE_NAME="$(basename "$AU_BUNDLE")"

# Resolve the product name exactly the way CMake does, so we can pick the right
# .app out of the artefacts folder afterwards.
APP_NAME="$(plutil -extract CFBundleName raw -o - "$AU_BUNDLE/Contents/Info.plist" 2>/dev/null || true)"
if [ -z "$APP_NAME" ]; then
    APP_NAME="$(plutil -extract CFBundleDisplayName raw -o - "$AU_BUNDLE/Contents/Info.plist" 2>/dev/null || true)"
fi
if [ -z "$APP_NAME" ]; then
    APP_NAME="$AU_NAME"
fi

# Drop everything that belongs to the previous configuration while keeping
# _deps: it holds the JUCE checkout, which is several hundred MB and does not
# depend on which plug-in is bundled, so re-downloading it on every swap would
# only waste time. Two caches inside _deps pin absolute paths from an earlier
# configuration (a moved source tree leaves them pointing at the old location,
# which is a hard configure error), so they go as well; juceaide is a small
# host tool that rebuilds in seconds.
purge_build_dir()
{
    find "$BUILD_DIR" -mindepth 1 -maxdepth 1 ! -name _deps -exec rm -rf {} +
    rm -rf "$BUILD_DIR/_deps/juce-build" \
           "$BUILD_DIR/_deps/juce-subbuild/CMakeCache.txt" \
           "$BUILD_DIR/_deps/juce-subbuild/CMakeFiles"
}

# If the build dir was generated from a different source/location, purge it so
# CMake can reconfigure cleanly.
if [ -f "${BUILD_DIR}/CMakeCache.txt" ]; then
    CACHED_HOME="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "${BUILD_DIR}/CMakeCache.txt")"
    CACHED_HOME="${CACHED_HOME%%$'\n'*}"
    if [ -n "$CACHED_HOME" ] && [ "$CACHED_HOME" != "$ROOT" ]; then
        echo "Detected stale CMake cache (from $CACHED_HOME). Cleaning ${BUILD_DIR}..."
        purge_build_dir
    fi
fi

# A different .component in assets/ means a different plug-in: the product name,
# the generated AppConfig.h, the icon and the bundle embedded in Resources all
# change with it. Anything left over from the previous plug-in would still be
# rebuilt and launched, so purge the cache and build from scratch instead.
if [ -f "$STAMP_FILE" ]; then
    PREVIOUS_AU_NAME="$(cat "$STAMP_FILE")"
    if [ "$PREVIOUS_AU_NAME" != "$AU_BUNDLE_NAME" ]; then
        echo "Bundled plug-in changed (${PREVIOUS_AU_NAME} -> ${AU_BUNDLE_NAME})."
        echo "Purging ${BUILD_DIR} so the previous plug-in cannot be rebuilt or launched..."
        purge_build_dir
    fi
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Xcode -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --config Release -j

APP_PATH="${BUILD_DIR}/AUStandaloneHost_artefacts/Release/${APP_NAME}.app"
if [ ! -d "$APP_PATH" ]; then
    shopt -s nullglob
    APPS=("${BUILD_DIR}"/AUStandaloneHost_artefacts/Release/*.app)
    shopt -u nullglob
    if [ ${#APPS[@]} -eq 0 ]; then
        echo "Build finished, but no .app was found in ${BUILD_DIR}/AUStandaloneHost_artefacts/Release" >&2
        exit 1
    fi
    APP_PATH="${APPS[0]}"
fi

# The microphone permission is keyed to this signature, so a broken one means
# macOS will ask again on every launch. Warn rather than fail the build.
if ! codesign --verify --deep --strict "$APP_PATH" >/dev/null 2>&1; then
    echo "warning: ${APP_PATH} has an invalid code signature; microphone permission may be re-asked." >&2
fi

open "$APP_PATH"
