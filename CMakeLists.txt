cmake_minimum_required(VERSION 3.22)
project(Ceramic VERSION 0.8.0 LANGUAGES C CXX)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.18-security GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
function(ceramic_effect target version bundle code name follow)
juce_add_plugin(${target}
    VERSION ${version}
    COMPANY_NAME "Arthur Kowskii"
    BUNDLE_ID "com.arthurkowskii.${bundle}"
    PLUGIN_MANUFACTURER_CODE Akow
    PLUGIN_CODE ${code}
    PRODUCT_NAME "${name}"
    FORMATS VST3
    IS_SYNTH FALSE
    VST3_CATEGORIES Fx Filter)
target_sources(${target} PRIVATE fx/plugin.cpp)
target_compile_features(${target} PRIVATE cxx_std_17)
target_compile_definitions(${target} PUBLIC CERAMIC_FOLLOW=${follow} JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(${target} PRIVATE juce::juce_audio_processors)
add_executable(${target}Check EXCLUDE_FROM_ALL fx/check.cpp)
target_compile_features(${target}Check PRIVATE cxx_std_17)
target_link_libraries(${target}Check PRIVATE ${target})
target_include_directories(${target}Check PRIVATE $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>)
target_compile_definitions(${target}Check PRIVATE $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>)
endfunction()

ceramic_effect(CeramicFX 1.0.0 ceramicfx1 Cfxb "Ceramic FX 1" 0)
ceramic_effect(CeramicFollow 1.9.0 ceramicfollow Cfsc "Ceramic Follow" 1)
target_compile_definitions(CeramicFollow PUBLIC CERAMIC_FM=1 CERAMIC_MODES=1)
ceramic_effect(CeramicFM 1.0.0 ceramicfm Cfmv "Ceramic FM" 1)
target_compile_definitions(CeramicFM PUBLIC CERAMIC_FM=1)

juce_add_plugin(CeramicSine
    VERSION 0.1.0
    COMPANY_NAME "Arthur Kowskii"
    BUNDLE_ID "com.arthurkowskii.ceramicsine"
    PLUGIN_MANUFACTURER_CODE Akow
    PLUGIN_CODE Csna
    PRODUCT_NAME "Ceramic Sine"
    FORMATS VST3
    IS_SYNTH FALSE
    VST3_CATEGORIES Fx)
target_sources(CeramicSine PRIVATE sine/plugin.cpp)
target_compile_features(CeramicSine PRIVATE cxx_std_17)
target_compile_definitions(CeramicSine PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(CeramicSine PRIVATE juce::juce_audio_processors juce::juce_dsp)

juce_add_gui_app(Experimental
    VERSION 1.0.0
    COMPANY_NAME "Arthur Kowskii"
    BUNDLE_ID "com.arthurkowskii.ceramiclab"
    PRODUCT_NAME "experimental")
target_sources(Experimental PRIVATE lab/main.cpp)
target_compile_features(Experimental PRIVATE cxx_std_17)
target_compile_definitions(Experimental PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(Experimental PRIVATE juce::juce_audio_utils)
add_custom_command(TARGET Experimental POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<TARGET_FILE:Experimental>" "${CMAKE_CURRENT_SOURCE_DIR}/experimental.exe")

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
