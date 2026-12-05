cmake_minimum_required(VERSION 3.22)
project(SP1200Chopper VERSION 0.1.0)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SP1200Chopper
    COMPANY_NAME "Local"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    PLUGIN_MANUFACTURER_CODE Locl
    PLUGIN_CODE Sp12
    FORMATS VST3
    VST3_CATEGORIES Instrument Sampler
    PRODUCT_NAME "SP1200 Chopper"
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(SP1200Chopper PRIVATE Source/PluginProcessor.cpp Source/PluginProcessor.h Source/PluginEditor.h Source/Dsp.h)
target_compile_definitions(SP1200Chopper PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SP1200Chopper
    PRIVATE juce::juce_audio_utils juce::juce_audio_formats
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
