cmake_minimum_required(VERSION 3.25)

# macOS: universal binary and deployment target must be set before project().
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary" FORCE)
    endif()
endif()

project(Sunwave VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Static MSVC runtime: no VC++ redistributable needed on the owner's machine.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(SUNWAVE_BUILD_TESTS "Build unit tests and render harness" ON)
option(SUNWAVE_COPY_PLUGIN "Copy plugins to the system plugin folders after build" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(SunwaveDeps)      # JUCE, clap-juce-extensions, Catch2 (pinned, via CPM)

# ----------------------------------------------------------------------------
# Plugin
# ----------------------------------------------------------------------------
juce_add_plugin(Sunwave
    PRODUCT_NAME "Sunwave"
    COMPANY_NAME "Sunwave"
    BUNDLE_ID "com.sunwave.sunwave"
    PLUGIN_MANUFACTURER_CODE SwAu
    PLUGIN_CODE Snwv
    FORMATS VST3 AU Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${SUNWAVE_COPY_PLUGIN}
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    VST3_CATEGORIES Fx
    DESCRIPTION "Tropical summer FX for synths")

clap_juce_extensions_plugin(TARGET Sunwave
    CLAP_ID "com.sunwave.sunwave"
    CLAP_FEATURES audio-effect stereo mono)

file(GLOB_RECURSE SUNWAVE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(Sunwave PRIVATE ${SUNWAVE_SOURCES})
juce_add_binary_data(SunwaveFonts HEADER_NAME SunwaveFonts.h NAMESPACE SunwaveFonts SOURCES
    resources/fonts/Nunito-Regular.ttf
    resources/fonts/Nunito-Bold.ttf)
set_target_properties(SunwaveFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(Sunwave PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/source")

target_compile_definitions(Sunwave PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
    SUNWAVE_VERSION_STRING="${PROJECT_VERSION}")

# JUCE modules are linked PRIVATE (JUCE's recommended pattern): the format
# wrappers link the shared-code target and must not recompile the modules.
# Tests reuse the compiled shared-code library (see tests/CMakeLists.txt).
target_link_libraries(Sunwave
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        SunwaveFonts
        clap_juce_extensions
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ----------------------------------------------------------------------------
# Tests and render harness
# ----------------------------------------------------------------------------
if(SUNWAVE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
    add_subdirectory(tools/bench)
endif()
