cmake_minimum_required(VERSION 3.22)
project(VeitSynthZ VERSION 0.1.0)
if(NOT SYNTHZ_FORMATS)
  set(SYNTHZ_FORMATS VST3 Standalone)
endif()
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
if(JUCE_SOURCE_DIR)
  add_subdirectory(${JUCE_SOURCE_DIR} juce)
else()
FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(VeitSynthZ
    COMPANY_NAME "Veit"
    PLUGIN_MANUFACTURER_CODE Veit
    PLUGIN_CODE VsyZ
    FORMATS ${SYNTHZ_FORMATS}
    PRODUCT_NAME "Veit SynthZ"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE)
file(GLOB SYNTHZ_WAVS ${CMAKE_CURRENT_SOURCE_DIR}/Source/samples/*.wav)
juce_add_binary_data(SynthZData SOURCES ${SYNTHZ_WAVS})
target_sources(VeitSynthZ PRIVATE Source/PluginProcessor.cpp)
target_compile_definitions(VeitSynthZ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(VeitSynthZ PRIVATE SynthZData juce::juce_audio_processors juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
