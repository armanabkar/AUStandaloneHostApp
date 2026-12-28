#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${ROOT}/build-xcode"

# If the build dir was generated from a different source/location, wipe it so CMake can reconfigure cleanly.
if [ -f "$BUILD_DIR/CMakeCache.txt" ]; then
    CACHED_HOME="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$BUILD_DIR/CMakeCache.txt" | head -n 1)"
    if [ -n "$CACHED_HOME" ] && [ "$CACHED_HOME" != "$ROOT" ]; then
        echo "Detected stale CMake cache (from $CACHED_HOME). Cleaning $BUILD_DIR..."
        rm -rf "$BUILD_DIR"
    fi
fi

shopt -s nullglob
AU_BUNDLES=("${ROOT}"/assets/*.component)
if [ ${#AU_BUNDLES[@]} -eq 0 ]; then
    echo "No .component bundle found in assets/. Copy your AUv2 plug-in bundle there first." >&2
    exit 1
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Xcode -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --config Release -j

shopt -s nullglob
APPS=("$BUILD_DIR"/AUStandaloneHost_artefacts/Release/*.app)
if [ ${#APPS[@]} -eq 0 ]; then
    echo "Build finished, but no .app was found in ${BUILD_DIR}/AUStandaloneHost_artefacts/Release" >&2
    exit 1
fi
open "${APPS[0]}"
