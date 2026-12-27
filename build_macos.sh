#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${ROOT}/build-xcode"

shopt -s nullglob
AU_BUNDLES=("${ROOT}"/assets/*.component)
if [ ${#AU_BUNDLES[@]} -eq 0 ]; then
    echo "Gojira X AU not found. Copy the complete Gojira X.component bundle into assets/ first." >&2
    exit 1
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Xcode -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --config Release -j
open "$BUILD_DIR/GojiraXStandalone_artefacts/Release/Archetype Gojira X.app"
