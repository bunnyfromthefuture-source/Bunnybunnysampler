cmake_minimum_required(VERSION 3.22)
project(SamplePlayer94 VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
if(APPLE)
    # one binary that runs on Intel and Apple-silicon Macs
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.8
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

# NOTE: the file name of the plug-in is "Sample Player 94.vst3" (a ' in a product name breaks several build tools);
# the name shown inside the plug-in is "SAMPLE PLAYER '94". You may rename the .vst3 file after installing - the plug-in
# finds its Samples94 folder from its own location, whatever the file is called.
juce_add_plugin(SamplePlayer94
    COMPANY_NAME                "SamplePlayer94"
    PLUGIN_MANUFACTURER_CODE    Smp9
    PLUGIN_CODE                 Sp94
    FORMATS                     VST3
    PRODUCT_NAME                "Sample Player 94"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Synth Sampler)

juce_add_binary_data(S94Data SOURCES
    Assets/logo.png
    Assets/FiraSans-SemiBold.ttf
    Assets/AnonymousPro-Bold.ttf
    Resources/Samples94_map.json)

target_sources(SamplePlayer94 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI.cpp
    Source/Core/Engine.cpp
    Source/Core/Library.cpp)

target_compile_definitions(SamplePlayer94 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SamplePlayer94 PRIVATE
    S94Data
    juce::juce_audio_basics
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)
