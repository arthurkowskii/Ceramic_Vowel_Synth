cmake_minimum_required(VERSION 3.22)
project(Ceramic VERSION 0.5.0 LANGUAGES C CXX)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.18-security GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(Ceramic
    COMPANY_NAME "Arthur Kowskii"
    BUNDLE_ID "com.arthurkowskii.ceramic"
    PLUGIN_MANUFACTURER_CODE Akow
    PLUGIN_CODE Cvwl
    PRODUCT_NAME "Ceramic Vowel Synth"
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth)
target_sources(Ceramic PRIVATE plugin.cpp voice.h)
target_compile_features(Ceramic PRIVATE cxx_std_17)
target_compile_definitions(Ceramic PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Ceramic PRIVATE juce::juce_audio_processors juce::juce_audio_formats)
