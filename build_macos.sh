#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${ROOT}/build-xcode"
# Written by CMakeLists.txt at configure time.
APP_NAME_FILE="${BUILD_DIR}/.app-name"

# Only an emptiness pre-check with a friendly message; CMake resolves the
# actual bundle (and warns if there are several) during configure below.
shopt -s nullglob
AU_BUNDLES=("${ROOT}"/assets/*.component)
shopt -u nullglob

if [ ${#AU_BUNDLES[@]} -eq 0 ]; then
    echo "No .component bundle found in assets/. Copy your AUv2 plug-in bundle there first." >&2
    exit 1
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

cmake -S "$ROOT" -B "$BUILD_DIR" -G Xcode -DCMAKE_BUILD_TYPE=Release

if [ ! -f "$APP_NAME_FILE" ]; then
    echo "CMake did not write the resolved app name to ${APP_NAME_FILE}" >&2
    exit 1
fi
APP_NAME="$(cat "$APP_NAME_FILE")"

cmake --build "$BUILD_DIR" --config Release -j

APP_PATH="${BUILD_DIR}/AUStandaloneHost_artefacts/Release/${APP_NAME}.app"
if [ ! -d "$APP_PATH" ]; then
    shopt -s nullglob
    APPS=("${BUILD_DIR}"/AUStandaloneHost_artefacts/Release/*.app)
    shopt -u nullglob
    if [ ${#APPS[@]} -ne 1 ]; then
        # Zero: build produced nothing. More than one: CMake normally purges
        # orphaned apps from previous plug-ins, so launching an arbitrary
        # one (alphabetically first) could open the wrong host. Fail loudly.
        echo "Build finished, but expected exactly one .app in ${BUILD_DIR}/AUStandaloneHost_artefacts/Release, found ${#APPS[@]}:" >&2
        # Guarded expansion: "${APPS[@]}" on an empty array is an unbound
        # variable error under macOS's bash 3.2 + `set -u`.
        if [ ${#APPS[@]} -gt 0 ]; then
            printf '  %s\n' "${APPS[@]}" >&2
        fi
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
