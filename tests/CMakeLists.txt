# Unit tests (Catch2) and render harness.
#
# Both link the plugin's shared-code static library (`Sunwave`), so they test
# exactly the code that ships. JUCE modules are linked PRIVATE to `Sunwave`,
# so their include directories and definitions are taken from the target.

function(sunwave_use_shared_code target)
    target_link_libraries(${target} PRIVATE Sunwave)
    target_include_directories(${target} PRIVATE
        $<TARGET_PROPERTY:Sunwave,INCLUDE_DIRECTORIES>
        ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE
        $<TARGET_PROPERTY:Sunwave,COMPILE_DEFINITIONS>)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 20)
endfunction()

file(GLOB SUNWAVE_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/unit/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/helpers/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/helpers/*.h")

add_executable(SunwaveTests ${SUNWAVE_TEST_SOURCES})
sunwave_use_shared_code(SunwaveTests)
target_link_libraries(SunwaveTests PRIVATE Catch2::Catch2)

include(Catch)
catch_discover_tests(SunwaveTests DISCOVERY_MODE PRE_TEST)

add_executable(SunwaveRender
    render/RenderMain.cpp
    helpers/SignalGen.h)
sunwave_use_shared_code(SunwaveRender)

# Tests compare floats exactly on purpose (bit-exact null checks). Source-level
# options come after the interface flags inherited from JUCE, so they win.
if(NOT MSVC)
    set_source_files_properties(${SUNWAVE_TEST_SOURCES} render/RenderMain.cpp
        PROPERTIES COMPILE_OPTIONS "-Wno-float-equal")
endif()
