# Pinned third-party dependencies fetched with CPM.cmake.
# Set CPM_SOURCE_CACHE (env or cache var) to reuse downloads between builds.
include(CPM)

set(SUNWAVE_JUCE_VERSION 8.0.15)
set(SUNWAVE_CLAP_JUCE_EXT_COMMIT 3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74)
set(SUNWAVE_CATCH2_VERSION 3.8.1)

CPMAddPackage(
    NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG ${SUNWAVE_JUCE_VERSION}
    GIT_SHALLOW TRUE
    OPTIONS "JUCE_BUILD_EXAMPLES OFF" "JUCE_BUILD_EXTRAS OFF")

CPMAddPackage(
    NAME clap-juce-extensions
    GITHUB_REPOSITORY free-audio/clap-juce-extensions
    GIT_TAG ${SUNWAVE_CLAP_JUCE_EXT_COMMIT}
    GIT_SUBMODULES_RECURSE TRUE)

if(SUNWAVE_BUILD_TESTS)
    CPMAddPackage(
        NAME Catch2
        GITHUB_REPOSITORY catchorg/Catch2
        VERSION ${SUNWAVE_CATCH2_VERSION}
        GIT_SHALLOW TRUE
        OPTIONS "CATCH_INSTALL_DOCS OFF" "CATCH_INSTALL_EXTRAS OFF")
    list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")
endif()
