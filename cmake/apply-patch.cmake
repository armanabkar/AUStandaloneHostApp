# Applies a unified diff inside SOURCE_DIR. Intended for FetchContent's
# PATCH_COMMAND; re-running it is safe because an already-applied patch is
# detected before applying.

if(NOT DEFINED SOURCE_DIR OR NOT DEFINED PATCH_FILE)
    message(FATAL_ERROR "SOURCE_DIR and PATCH_FILE are required.")
endif()
if(NOT EXISTS "${PATCH_FILE}")
    message(FATAL_ERROR "Patch file not found: ${PATCH_FILE}")
endif()

find_program(GIT_EXECUTABLE NAMES git REQUIRED)

execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --reverse --check --whitespace=nowarn "${PATCH_FILE}"
    WORKING_DIRECTORY "${SOURCE_DIR}"
    RESULT_VARIABLE ALREADY_APPLIED
    OUTPUT_QUIET
    ERROR_QUIET
)
if(ALREADY_APPLIED EQUAL 0)
    message(STATUS "JUCE bundled-AU patch already applied")
    return()
endif()

execute_process(
    COMMAND "${GIT_EXECUTABLE}" apply --whitespace=nowarn "${PATCH_FILE}"
    WORKING_DIRECTORY "${SOURCE_DIR}"
    RESULT_VARIABLE APPLY_RESULT
    OUTPUT_VARIABLE APPLY_OUTPUT
    ERROR_VARIABLE APPLY_OUTPUT
)
if(NOT APPLY_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to apply ${PATCH_FILE}:\n${APPLY_OUTPUT}")
endif()
message(STATUS "Applied JUCE bundled-AU patch")
