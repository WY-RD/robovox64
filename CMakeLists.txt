cmake_minimum_required(VERSION 3.22)

option(ROBOVOX_BUILD_PLUGIN "Build the JUCE VST3/AU/Standalone plugin (Phase 2)" ON)

# macOS settings must precede project(). Plugin builds default to a universal binary.
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
    if(ROBOVOX_BUILD_PLUGIN)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
    endif()
endif()

project(Robovox64 VERSION 3.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Pure C++20 DSP core (header-only, no JUCE).
add_library(robovox_dsp INTERFACE)
target_include_directories(robovox_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/dsp)

if(MSVC)
    set(ROBOVOX_WARNINGS /W4 /utf-8 /wd4244 /wd4267 /wd4305 /wd4996)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    set(ROBOVOX_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()

add_executable(robovox_cli src/cli/main_cli.cpp)
target_link_libraries(robovox_cli PRIVATE robovox_dsp)
target_compile_options(robovox_cli PRIVATE ${ROBOVOX_WARNINGS})
target_compile_definitions(robovox_cli PRIVATE ROBOVOX_VERSION_STRING="${PROJECT_VERSION}")

add_executable(robovox_tests tests/test_dsp_core.cpp)
target_link_libraries(robovox_tests PRIVATE robovox_dsp)
target_compile_options(robovox_tests PRIVATE ${ROBOVOX_WARNINGS})
target_compile_definitions(robovox_tests PRIVATE ROBOVOX_VERSION_STRING="${PROJECT_VERSION}")
if(MSVC)
    target_link_options(robovox_cli PRIVATE /STACK:8388608)
    target_link_options(robovox_tests PRIVATE /STACK:8388608)
endif()

enable_testing()
foreach(test_case svf_stability band_gain pitch_accuracy voicing block_invariance manual_silence no_nan
        latency fricative tonal_onset retro_character digital_love physical_modeling lpc_vocal_tract
        hardware_circuit_quasi_physical euro_vocalist scale_quantizer track2_features v2_router_and_engines
        v3_any_song_extensions kerotune97_engine)
    add_test(NAME dsp_${test_case} COMMAND robovox_tests ${test_case})
endforeach()

if(ROBOVOX_BUILD_PLUGIN)
    # Phase 2: JUCE plugin from the locally pre-cloned external/JUCE (no network, no FetchContent).
    set(ROBOVOX_JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE)
    if(NOT EXISTS ${ROBOVOX_JUCE_DIR}/CMakeLists.txt)
        message(FATAL_ERROR "ROBOVOX_BUILD_PLUGIN=ON but ${ROBOVOX_JUCE_DIR} is missing. "
                            "Configure with -DROBOVOX_BUILD_PLUGIN=OFF for the DSP/CLI build.")
    endif()
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Plugin.cmake)
endif()
