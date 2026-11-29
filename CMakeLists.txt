cmake_minimum_required(VERSION 3.22)
project(Fretforge VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.6
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# Formats: AU + VST3 on macOS, VST3 on Windows/Linux, plus a Standalone app for testing.
if(APPLE)
    set(FF_FORMATS AU VST3 Standalone)
else()
    set(FF_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Fretforge
    COMPANY_NAME            "Fretforge"
    PLUGIN_MANUFACTURER_CODE Frfg
    PLUGIN_CODE             Ffg1
    FORMATS                 ${FF_FORMATS}
    PRODUCT_NAME            "Fretforge"
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        FALSE
    NEEDS_MIDI_OUTPUT       TRUE
    IS_MIDI_EFFECT          FALSE
    VST3_CATEGORIES         Fx Instrument Synth
    AU_MAIN_TYPE            kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Fretforge PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Fretforge PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Fretforge PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
