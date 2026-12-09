cmake_minimum_required(VERSION 3.22)
project(SamplePlayer94 VERSION 1.1.0 LANGUAGES C CXX)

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

juce_add_plugin(SamplePlayer94
    COMPANY_NAME                "SamplePlayer94"
    PLUGIN_MANUFACTURER_CODE    Smp9
    PLUGIN_CODE                 Sp94
    FORMATS                     VST3
    PRODUCT_NAME                "Sample Player '94"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Synth Sampler)

# MSBuild on Windows breaks on an apostrophe in the name of the internal static library,
# so that library gets a plain name. The plugin itself is still "Sample Player '94".
set_target_properties(SamplePlayer94 PROPERTIES
    OUTPUT_NAME "SamplePlayer94_SharedCode"
    ARCHIVE_OUTPUT_NAME "SamplePlayer94_SharedCode")

juce_add_binary_data(S94Data SOURCES
    Assets/logo.png
    Assets/FiraSansSemiBold.ttf
    Assets/AnonymousProBold.ttf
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
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(SamplePlayer94 PRIVATE
    S94Data
    juce::juce_audio_basics
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)
