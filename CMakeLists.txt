cmake_minimum_required(VERSION 3.22)
project(Ceramic VERSION 0.8.0 LANGUAGES C CXX)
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
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth)
juce_add_binary_data(Singers SOURCES larynx.bin presets/Bubblegum.ceramic)
target_sources(Ceramic PRIVATE plugin.cpp voice.h larynx.h clay.h)
target_compile_features(Ceramic PRIVATE cxx_std_17)
target_compile_definitions(Ceramic PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(Ceramic PRIVATE Singers juce::juce_audio_processors juce::juce_audio_formats juce::juce_audio_utils)
add_custom_command(TARGET Ceramic_Standalone POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:Ceramic_Standalone>" "${CMAKE_CURRENT_SOURCE_DIR}/Ceramic_Vowel_Synth_${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.exe")
add_custom_command(TARGET Ceramic_VST3 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/VOCALSET.txt" "$<TARGET_FILE_DIR:Ceramic_VST3>/../Resources/VOCALSET.txt")
