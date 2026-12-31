# Code-sign the app bundle, reusing a cached signature when the exact same
# bundle content was already sealed before.
#
# Measured on this project (warm page cache): sealing the ~243 MB bundle
# with codesign takes ~5-8 s (it hashes every resource file into
# CodeResources), copying the embedded plug-in takes ~0.04 s (APFS clones),
# hashing the bundle takes ~0.4 s. Xcode only runs this POST_BUILD step after
# a relink, and the freshly linked executable is unsigned, so a naive
# "skip if the bundle fingerprint matches the last signed state" can never
# trigger. Instead, signatures are cached by content:
#
#   * The fingerprint of the unsigned bundle (everything except the
#     _CodeSignature directory, which is signing output) plus the signing
#     identity found in the keychain form the cache key.
#   * On a hit, the previously signed executable and _CodeSignature are
#     restored from the cache and verified with
#     `codesign --verify --deep --strict`. A signature is valid for exactly
#     the bytes it was made over, so the restored bundle is sealed correctly.
#   * On a miss (real code change, new plug-in, identity change), the bundle
#     is signed as before, verified, and the signed artifacts are cached.
#   * If a cache restore fails verification, signing runs as a fallback.
#
# The plug-in-swap purge in CMakeLists.txt deletes the artefacts; the new
# bundle content then misses the cache and is signed fresh.
#
# Cache growth: one entry (signed executable + _CodeSignature, tens of MB)
# is kept per distinct bundle content and is never pruned automatically.
# That is deliberate -- rebuilding an older revision should hit the cache --
# but delete <build>/.sign-cache by hand if it ever grows uncomfortable;
# a miss simply re-signs.
#
# Required -D variables:
#   APP_BUNDLE_DIR  the finished .app bundle
#   EXE_NAME        executable name inside Contents/MacOS (may contain spaces)
#   SIGN_SCRIPT     scripts/sign-app-bundle.sh
#   BUNDLE_ID       bundle identifier passed to the signing script
#   CACHE_DIR       writable directory for cached signed artifacts

if(NOT APP_BUNDLE_DIR OR NOT EXE_NAME OR NOT SIGN_SCRIPT OR NOT BUNDLE_ID OR NOT CACHE_DIR)
    message(FATAL_ERROR "sign-if-needed.cmake: missing required -D variables")
endif()

# MD5 fingerprint of the bundle's signable content: sorted
# "relative/path:md5" lines hashed together, excluding _CodeSignature
# (signing output, restored from cache on a hit). Symlinks are followed
# (file(MD5) reads through them), matching what the build steps produce.
function(bundle_fingerprint DIR OUTPUT_VAR)
    file(GLOB_RECURSE entries LIST_DIRECTORIES false RELATIVE "${DIR}" "${DIR}/*")
    list(SORT entries)
    set(lines "")
    foreach(entry IN LISTS entries)
        if(NOT entry MATCHES "^_CodeSignature/")
            file(MD5 "${DIR}/${entry}" digest)
            string(APPEND lines "${entry}:${digest}\n")
        endif()
    endforeach()
    string(MD5 fingerprint "${lines}")
    set(${OUTPUT_VAR} "${fingerprint}" PARENT_SCOPE)
endfunction()

function(run_checked)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "Command failed (${rc}): ${ARGN}\n${out}\n${err}")
    endif()
endfunction()

set(EXE_PATH "${APP_BUNDLE_DIR}/Contents/MacOS/${EXE_NAME}")
set(SIG_DIR "${APP_BUNDLE_DIR}/Contents/_CodeSignature")

# The signing identity is part of a signature's validity (it determines the
# designated requirement macOS uses for the microphone grant), so cached
# signatures must never be reused across identity changes. Only the line for
# our own identity counts -- the same selection scripts/sign-app-bundle.sh
# makes -- so unrelated identities in the keychain (e.g. a personal
# development certificate) do not needlessly bust the cache.
execute_process(
    COMMAND "/usr/bin/security" find-identity -p codesigning
            "$ENV{HOME}/Library/Keychains/login.keychain-db"
    OUTPUT_VARIABLE identity_out ERROR_QUIET
    RESULT_VARIABLE identity_rc)
set(identity_material "adhoc-fallback")
if(identity_rc EQUAL 0)
    string(REPLACE "\n" ";" identity_lines "${identity_out}")
    foreach(identity_line IN LISTS identity_lines)
        if(identity_line MATCHES "AUStandaloneHost Local Signing")
            set(identity_material "${identity_line}")
            break()
        endif()
    endforeach()
endif()
string(MD5 identity_key "${identity_material}")

bundle_fingerprint("${APP_BUNDLE_DIR}" fingerprint)
set(CACHE_ENTRY "${CACHE_DIR}/${fingerprint}-${identity_key}")

set(restored FALSE)
if(EXISTS "${CACHE_ENTRY}/exe" AND EXISTS "${CACHE_ENTRY}/_CodeSignature")
    file(REMOVE_RECURSE "${SIG_DIR}")
    run_checked("/bin/cp" "-p" "${CACHE_ENTRY}/exe" "${EXE_PATH}")
    run_checked("/bin/cp" "-R" "${CACHE_ENTRY}/_CodeSignature" "${APP_BUNDLE_DIR}/Contents/")
    execute_process(
        COMMAND "/usr/bin/codesign" --verify --deep --strict "${APP_BUNDLE_DIR}"
        RESULT_VARIABLE verify_rc OUTPUT_QUIET ERROR_QUIET)
    if(verify_rc EQUAL 0)
        set(restored TRUE)
        message(STATUS "Restored cached code signature for unchanged bundle")
    else()
        message(STATUS "Cached signature failed verification; re-signing")
    endif()
endif()

if(NOT restored)
    message(STATUS "Sealing ${APP_BUNDLE_DIR} code signature")
    execute_process(
        COMMAND "${SIGN_SCRIPT}" "${APP_BUNDLE_DIR}" "${BUNDLE_ID}"
        RESULT_VARIABLE sign_rc
        OUTPUT_VARIABLE sign_out ERROR_VARIABLE sign_err)
    if(NOT sign_rc EQUAL 0)
        message(FATAL_ERROR "Code signing failed: ${sign_err}")
    endif()

    execute_process(
        COMMAND "/usr/bin/codesign" --verify --deep --strict "${APP_BUNDLE_DIR}"
        RESULT_VARIABLE verify_rc OUTPUT_QUIET ERROR_QUIET)
    if(NOT verify_rc EQUAL 0)
        message(FATAL_ERROR "Code signing produced an invalid signature for ${APP_BUNDLE_DIR}")
    endif()

    file(MAKE_DIRECTORY "${CACHE_ENTRY}")
    run_checked("/bin/cp" "-p" "${EXE_PATH}" "${CACHE_ENTRY}/exe")
    run_checked("/bin/cp" "-R" "${SIG_DIR}" "${CACHE_ENTRY}/")
endif()
