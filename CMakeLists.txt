cmake_minimum_required(VERSION 3.22)

# Must be set before project()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(UnityFlow VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------- Fonts
# Open-source fonts (SIL OFL) from the official Google Fonts repository,
# pinned to a commit and verified with SHA-256 (same source as Peace Monitor).
set(UF_GF "https://raw.githubusercontent.com/google/fonts/659809eda7ec80537c26fcc286990c183a71dab0/ofl" CACHE STRING "Font source")
set(UF_FONTS
    "barlow/Barlow-Regular.ttf|95aa02c7c43096e0dd44d787ba6216864a67157e402adab59b35572e0c1577ea"
    "barlow/Barlow-Medium.ttf|f8906f762cb73dca441da034bc363b2d8e2e68bc10d5c05e58717646c20cc4b4"
    "barlow/Barlow-SemiBold.ttf|86577cb32f8abe3673db53ca0f4221e6856751a4f6730c867e00f720f8bb1fc5"
    "allura/Allura-Regular.ttf|9c142b2e515832c0dfc4ff8b8ea18f40314943bf937b72e2b23c4661bac14cc6")
set(UF_FONT_FILES "")
foreach(entry IN LISTS UF_FONTS)
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 rel)
    list(GET parts 1 hash)
    get_filename_component(fname "${rel}" NAME)
    set(dest "${CMAKE_CURRENT_SOURCE_DIR}/Resources/fonts/${fname}")
    if(EXISTS "${dest}")
        file(SHA256 "${dest}" have)
        if(NOT have STREQUAL hash)
            file(REMOVE "${dest}")
        endif()
    endif()
    if(NOT EXISTS "${dest}")
        message(STATUS "Downloading font ${fname}")
        file(DOWNLOAD "${UF_GF}/${rel}" "${dest}.part" EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON STATUS st)
        list(GET st 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE "${dest}.part")
            message(FATAL_ERROR "Could not download ${fname}: ${st}")
        endif()
        file(RENAME "${dest}.part" "${dest}")
    endif()
    list(APPEND UF_FONT_FILES "Resources/fonts/${fname}")
endforeach()

juce_add_binary_data(UnityFlowAssets SOURCES ${UF_FONT_FILES})

# ---------------------------------------------------------------- Plugin
juce_add_plugin(UnityFlow
    COMPANY_NAME                "Peace Audio Labs"
    COMPANY_COPYRIGHT           "Copyright (c) Peace Audio Labs"
    BUNDLE_ID                   "com.peaceaudiolabs.unityflow"
    PLUGIN_MANUFACTURER_CODE    Pcau
    PLUGIN_CODE                 Unfw
    FORMATS                     VST3
    PRODUCT_NAME                "UnityFlow"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Dynamics Tools
)

target_sources(UnityFlow PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(UnityFlow PRIVATE Source)

target_compile_definitions(UnityFlow PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(UnityFlow
    PRIVATE
        UnityFlowAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------- Engine tests (no JUCE)
option(UF_BUILD_TESTS "Build the offline engine tests" OFF)
if(UF_BUILD_TESTS)
    add_executable(UnityFlowEngineTests Tests/EngineTests.cpp)
    target_include_directories(UnityFlowEngineTests PRIVATE Source)
endif()
