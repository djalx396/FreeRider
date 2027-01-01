cmake_minimum_required(VERSION 3.22)

# Minimum macOS: 10.15 Catalina (Intel). The Apple Silicon half is 11.0, the first macOS that runs on Apple Silicon.
# This line must stay ABOVE project(), or CMake ignores it and the plug-in only loads on the build machine's macOS.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS")

project(FreeRider VERSION 0.5.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(FREERIDER_BUILD_NUMBER "local" CACHE STRING "Build number shown in the credits")

# JUCE: ./JUCE if present, JUCE_DIR if given, otherwise fetched
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# 396 Core 0.8.3 with Free Rider's edition (sidechain bus + zero latency; see modules/core396/INTEGRATION.md)
juce_add_module("${CMAKE_CURRENT_SOURCE_DIR}/modules/core396")

set(RIDER_FORMATS VST3)
if(APPLE)
    list(APPEND RIDER_FORMATS AU)
endif()

juce_add_plugin(FreeRider
    COMPANY_NAME "396"
    BUNDLE_ID "com.chris.freerider"
    PLUGIN_MANUFACTURER_CODE Chrs
    PLUGIN_CODE FRdr
    FORMATS ${RIDER_FORMATS}
    PRODUCT_NAME "Free Rider"
    DESCRIPTION "Automatic vocal gain rider"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(FreeRider PRIVATE
    Source/FreeRiderProcessor.cpp
    Source/FreeRiderEditor.cpp)

target_compile_definitions(FreeRider PUBLIC
    FREERIDER_BUILD="${FREERIDER_BUILD_NUMBER}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(FreeRider
    PRIVATE core396 juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# the factory presets (Presets/*.396preset), built into the plug-in (same helper as the 396-Core repository)
file(GLOB_RECURSE _fr_presets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Presets/*.396preset")
if(_fr_presets)
    juce_add_binary_data(FreeRider_FactoryPresets HEADER_NAME FactoryPresets.h NAMESPACE FactoryPresets SOURCES ${_fr_presets})
    set_target_properties(FreeRider_FactoryPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(FreeRider PRIVATE FreeRider_FactoryPresets)
    target_compile_definitions(FreeRider PRIVATE CORE396_FACTORY_PRESETS=1)
endif()

# Local tests (not built on GitHub): cmake -DFREERIDER_BUILD_TESTS=ON
option(FREERIDER_BUILD_TESTS "Build the local Free Rider tests" OFF)
if(FREERIDER_BUILD_TESTS)
    juce_add_console_app(FreeRiderTests PRODUCT_NAME "FreeRiderTests")
    target_sources(FreeRiderTests PRIVATE tests/plugin_tests.cpp Source/FreeRiderProcessor.cpp Source/FreeRiderEditor.cpp)
    target_compile_definitions(FreeRiderTests PRIVATE FREERIDER_BUILD="test" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="Free Rider" JucePlugin_VersionString="0.5.1" JucePlugin_Build_Standalone=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(FreeRiderTests PRIVATE core396 juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
        juce::juce_recommended_config_flags)
    if(_fr_presets)
        target_link_libraries(FreeRiderTests PRIVATE FreeRider_FactoryPresets)
        target_compile_definitions(FreeRiderTests PRIVATE CORE396_FACTORY_PRESETS=1)
    endif()
endif()
