cmake_minimum_required(VERSION 3.22)

# MUST be set BEFORE project(), otherwise the Mac build comes out arm64-only (universal = Apple Silicon + Intel)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(BreakdownBuilder VERSION 1.11.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Audio effect: IS_SYNTH FALSE + IS_MIDI_EFFECT FALSE (never both TRUE - Ableton rejects that)
juce_add_plugin(BreakdownBuilder
    COMPANY_NAME "WOLLER"
    BUNDLE_ID "com.woller.breakdownbuilder"
    PLUGIN_MANUFACTURER_CODE Wolr
    PLUGIN_CODE Bdb1
    FORMATS VST3
    PRODUCT_NAME "Breakdown Builder"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Tools)

juce_generate_juce_header(BreakdownBuilder)

target_sources(BreakdownBuilder PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Model.cpp Source/Analyzer.cpp Source/Generator.cpp Source/Synth.cpp Source/LaneCards.cpp)

target_compile_definitions(BreakdownBuilder PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(BreakdownBuilder
    PRIVATE juce::juce_audio_utils juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional test tool (OFF by default, never part of the Mac build): -DBB_BUILD_TESTS=ON
option(BB_BUILD_TESTS "Build the BbTest tool" OFF)
if(BB_BUILD_TESTS)
    juce_add_console_app(BbTest PRODUCT_NAME "BbTest")
    juce_generate_juce_header(BbTest)
    target_sources(BbTest PRIVATE Tools/BbTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Model.cpp Source/Analyzer.cpp Source/Generator.cpp Source/Synth.cpp Source/LaneCards.cpp)
    target_include_directories(BbTest PRIVATE Source)
    target_compile_definitions(BbTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="Breakdown Builder" JucePlugin_VersionString="${PROJECT_VERSION}" BB_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(BbTest PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_recommended_config_flags)
endif()
