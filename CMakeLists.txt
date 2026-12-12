cmake_minimum_required(VERSION 3.22)
project(Pitchcraft VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(DEFINED JUCE_SOURCE_DIR)
    add_subdirectory(${JUCE_SOURCE_DIR} juce)
else()
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Pitchcraft
    COMPANY_NAME "Matyas Holata"
    PLUGIN_MANUFACTURER_CODE Mhol
    PLUGIN_CODE Pcft
    FORMATS VST3 Standalone
    PRODUCT_NAME "Pitchcraft"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Pitchcraft PRIVATE Source/PluginProcessor.cpp Source/PluginProcessor.h Source/AutoTuneCore.h)
target_compile_definitions(Pitchcraft PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DIRECT2D=0)
target_link_libraries(Pitchcraft PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# DSP unit tests (no JUCE needed)
add_executable(pitchcraft_tests tests/test_core.cpp)
