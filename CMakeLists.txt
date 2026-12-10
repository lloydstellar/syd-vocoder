cmake_minimum_required(VERSION 3.25)

project(SydVocoder VERSION 1.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SYD_BUILD_PLUGIN "Build the JUCE plugin (off: only the core and its tests, no JUCE download)" ON)
option(SYD_SANITIZE "Build everything with -fsanitize=address,undefined (use with Debug and SYD_BUILD_PLUGIN=OFF)" OFF)

if(SYD_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "SYD_SANITIZE is only supported with GCC or Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Core DSP: plain C++, no JUCE, so it can be tested against the reference vectors.
add_library(syd_core STATIC
    src/core/dsp24.cpp
    src/core/vocoder.cpp
    src/core/osc_a.cpp
    src/core/adsr.cpp
    src/core/voice_allocator.cpp
    src/core/carrier_synth.cpp
    src/core/patch.cpp
    src/core/chain.cpp
    src/core/resampler.cpp
    src/core/engine.cpp
    src/core/converters.cpp
    src/core/json.cpp
    src/core/preset.cpp)
target_include_directories(syd_core PUBLIC src)
# Linked into the plugin's shared library.
set_target_properties(syd_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(syd_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Tests for the core DSP.
enable_testing()
add_executable(syd_core_tests tests/core_tests.cpp)
target_link_libraries(syd_core_tests PRIVATE syd_core)
target_compile_definitions(syd_core_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME core_tests COMMAND syd_core_tests)

add_executable(syd_vocoder_tests tests/vocoder_tests.cpp)
target_link_libraries(syd_vocoder_tests PRIVATE syd_core)
target_compile_definitions(syd_vocoder_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME vocoder_tests COMMAND syd_vocoder_tests)

add_executable(syd_synth_tests tests/synth_tests.cpp)
target_link_libraries(syd_synth_tests PRIVATE syd_core)
target_compile_definitions(syd_synth_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME synth_tests COMMAND syd_synth_tests)

# The whole island against the reference composition (tests/vectors/chain).
add_executable(syd_chain_tests tests/chain_tests.cpp)
target_link_libraries(syd_chain_tests PRIVATE syd_core)
target_compile_definitions(syd_chain_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME chain_tests COMMAND syd_chain_tests)

# Presets: loading, knob and morph laws, and the rendered presets against the reference
# composition (tests/vectors/presets).
add_executable(syd_preset_tests tests/preset_tests.cpp)
target_link_libraries(syd_preset_tests PRIVATE syd_core)
target_compile_definitions(syd_preset_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors"
                                                    SYD_PRESET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/presets")
add_test(NAME preset_tests COMMAND syd_preset_tests)

# CPU cost of the engine per chain configuration (not a test): build/syd_chain_bench
add_executable(syd_chain_bench tests/chain_bench.cpp)
target_link_libraries(syd_chain_bench PRIVATE syd_core)
target_compile_definitions(syd_chain_bench PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors"
    SYD_PRESET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/presets")

add_executable(syd_resampler_tests tests/resampler_tests.cpp)
target_link_libraries(syd_resampler_tests PRIVATE syd_core)
add_test(NAME resampler_tests COMMAND syd_resampler_tests)

# Offline render of the whole chain: writes build/syd_render_44k.wav, compares the
# 96 kHz host path with the core path and prints the CPU cost.
add_executable(syd_render_test tests/render_test.cpp)
target_link_libraries(syd_render_test PRIVATE syd_core)
add_test(NAME render_test COMMAND syd_render_test ${CMAKE_BINARY_DIR})

# CPU cost of the vocoder core (not a test): build/syd_vocoder_bench
add_executable(syd_vocoder_bench tests/vocoder_bench.cpp)
target_link_libraries(syd_vocoder_bench PRIVATE syd_core)

# Offline render of one preset (not a test), used for level measurements.
add_executable(syd_level_render tools/level_render.cpp)
target_link_libraries(syd_level_render PRIVATE syd_core)

include(cmake/blocks_carrier.cmake)
include(cmake/blocks_voice_output.cmake)
include(cmake/blocks_exact.cmake)
include(cmake/ramp.cmake)
include(cmake/converters.cmake)
include(cmake/blocks_archive.cmake)
include(cmake/blocks_candidates.cmake)
include(cmake/blocks_more.cmake)

if(NOT SYD_BUILD_PLUGIN)
    return()
endif()

include(FetchContent)

# JUCE 9.0.5, used under its AGPLv3 licence option (see LICENSE).
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.5
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# The update check shared by the Lloyd Stellar plugins (MIT, github.com/lloydstellar/update-check).
FetchContent_Declare(
    lloydstellar_update_check
    GIT_REPOSITORY https://github.com/lloydstellar/update-check.git
    GIT_TAG v1.0.0
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(lloydstellar_update_check)

# VST3 everywhere, plus the Audio Unit on macOS and LV2 on Linux.
set(SYD_FORMATS VST3)
if(APPLE)
    list(APPEND SYD_FORMATS AU)
elseif(UNIX)
    list(APPEND SYD_FORMATS LV2)
endif()

juce_add_plugin(SydVocoder
    PRODUCT_NAME "Syd Vocoder"
    COMPANY_NAME "Lloyd Stellar"
    PLUGIN_MANUFACTURER_CODE Lyst
    PLUGIN_CODE Syd1
    BUNDLE_ID com.lloydstellar.sydvocoder
    FORMATS ${SYD_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    LV2URI https://lloydstellar.nl/plugins/syd-vocoder
    NEEDS_CURL TRUE # https on Linux, for the update check
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(SydVocoder PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp
    src/plugin/ui/Skin.cpp
    src/plugin/ui/Widgets.cpp)

# Loads libcurl only when the check runs, so the plugin does not depend on it.
lloydstellar_add_update_check(SydVocoder)

# Interface assets (docs/ui/layout.md): the background in 2x and 3x, the embedded fonts
# (SIL Open Font License, assets/fonts/OFL.txt) and the rendered controls in
# assets/ui/controls/*.png when they exist. Controls without an image are drawn as
# vectors, so new renders only need to be dropped in (re-run CMake to pick them up).
set(SYD_UI_CONTROLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/controls" CACHE PATH
    "Folder with the rendered controls (<name>@2x.png, <name>@3x.png); change only to try other renders")
file(GLOB SYD_UI_CONTROLS CONFIGURE_DEPENDS ${SYD_UI_CONTROLS_DIR}/*.png)
juce_add_binary_data(SydVocoderUi
    HEADER_NAME UiData.h
    NAMESPACE UiData
    SOURCES
        assets/ui/background@2x.jpg
        assets/ui/background@3x.jpg
        assets/fonts/NotoSans-Bold.ttf
        assets/fonts/NotoSansMono-Bold.ttf
        assets/fonts/NotoSansMono-Medium.ttf
        ${SYD_UI_CONTROLS})
set_target_properties(SydVocoderUi PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Presets: presets/shipped.txt (program order) and the files it lists. Embedded as
# BinaryData and parsed once at plugin start.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS presets/shipped.txt)
file(STRINGS presets/shipped.txt SYD_SHIPPED_PRESETS REGEX "^[^#]")
set(SYD_PRESET_FILES presets/shipped.txt)
foreach(id IN LISTS SYD_SHIPPED_PRESETS)
    list(APPEND SYD_PRESET_FILES presets/${id}.json)
endforeach()
juce_add_binary_data(SydVocoderPresets SOURCES ${SYD_PRESET_FILES})
set_target_properties(SydVocoderPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(SydVocoder PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(SydVocoder
    PRIVATE
        syd_core
        SydVocoderPresets
        SydVocoderUi
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Plugin-level test: programs, state save and restore, preset switching. It links the
# plugin's shared code (which holds the compiled JUCE modules) and borrows its include
# paths and definitions, so no second copy of JUCE is built.
add_executable(syd_plugin_tests tests/plugin_tests.cpp)
target_include_directories(syd_plugin_tests PRIVATE $<TARGET_PROPERTY:SydVocoder,INCLUDE_DIRECTORIES>)
target_compile_definitions(syd_plugin_tests PRIVATE $<TARGET_PROPERTY:SydVocoder,COMPILE_DEFINITIONS>)
target_compile_features(syd_plugin_tests PRIVATE cxx_std_20)
target_link_libraries(syd_plugin_tests PRIVATE SydVocoder)
add_test(NAME plugin_tests COMMAND syd_plugin_tests)

# Editor checks (size, resizing, saved window size, preset menu). With
# `--snapshot <dir>` it writes screenshots of the editor: see docs/ui/layout.md.
add_executable(syd_editor_tests tests/editor_tests.cpp)
target_include_directories(syd_editor_tests PRIVATE $<TARGET_PROPERTY:SydVocoder,INCLUDE_DIRECTORIES>)
target_compile_definitions(syd_editor_tests PRIVATE $<TARGET_PROPERTY:SydVocoder,COMPILE_DEFINITIONS>)
target_compile_features(syd_editor_tests PRIVATE cxx_std_20)
target_link_libraries(syd_editor_tests PRIVATE SydVocoder)
add_test(NAME editor_tests COMMAND syd_editor_tests)
