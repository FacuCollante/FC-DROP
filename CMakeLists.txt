cmake_minimum_required(VERSION 3.22)

project(FCDrop VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(FCDrop
    COMPANY_NAME "Facu Collante"
    PLUGIN_MANUFACTURER_CODE FaCo
    PLUGIN_CODE Fdrp
    FORMATS VST3 Standalone
    PRODUCT_NAME "FC Drop"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx PitchShift
)

# La imagen del pedal queda incrustada en el binario (BinaryData::FC_DROP_jpg)
juce_add_binary_data(FCDrop_Assets SOURCES assets/FC_DROP.jpg)

target_sources(FCDrop PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(FCDrop PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(FCDrop
    PRIVATE
        FCDrop_Assets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
