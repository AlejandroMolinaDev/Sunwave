# CPU benchmark + bit-exact regression dump (see SunwaveBench.cpp).
# Reuses the test helpers (TestHost, TestModules); sunwave_use_shared_code() is
# defined in tests/CMakeLists.txt.
add_executable(SunwaveBench SunwaveBench.cpp)
sunwave_use_shared_code(SunwaveBench)
target_include_directories(SunwaveBench PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(NOT MSVC)
    set_source_files_properties(SunwaveBench.cpp PROPERTIES COMPILE_OPTIONS "-Wno-float-equal;-Wno-missing-field-initializers")
endif()
