cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(ParticleBox VERSION 1.0.0 LANGUAGES C CXX)

# Product version: the ONLY place it is set. The plugin reads it via JucePlugin_VersionString (shown on the ABOUT screen).
set(PARTICLEBOX_VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is cloned next to this file for the build (see README) and deleted afterwards
add_subdirectory(JUCE)

# instrument-size faceplate (Shared/ColdRockUI.h)
add_compile_definitions(CRS_LARGE_FACEPLATE=1)
set(CRA_SHARED Shared/ColdRockUI.cpp Shared/ColdRockEditor.cpp Shared/ColdRockProcessor.cpp Shared/ColdRockFeatures.cpp Shared/ColdRockMidiLearn.cpp)
set(CRA_PLUGIN_SOURCES ParticleBox/ParticleBoxProcessor.cpp ParticleBox/ParticleBoxEditor.cpp ParticleBox/ParticleStage.cpp)

juce_add_plugin(ParticleBox
    VERSION ${PARTICLEBOX_VERSION}
    COMPANY_NAME "Cold Rock Software"
    COMPANY_WEBSITE "https://coldrocksoftware.com"
    BUNDLE_ID com.coldrockaudio.particlebox
    PLUGIN_MANUFACTURER_CODE Crau
    PLUGIN_CODE Crpb
    FORMATS AU VST3
    PRODUCT_NAME "ParticleBox"
    DESCRIPTION "Granular sample-cloud synthesizer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth)
target_sources(ParticleBox PRIVATE ${CRA_PLUGIN_SOURCES} ${CRA_SHARED})
target_compile_definitions(ParticleBox PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ParticleBox
    PRIVATE juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# VST3 MIDI CC parameters only for instruments; CLAP when clap-juce-extensions is cloned here (see Shared/ColdRockBuild.cmake)
include(Shared/ColdRockBuild.cmake)
crs_plugin_options(ParticleBox "com.coldrockaudio.particlebox" instrument synthesizer stereo)

# Offline test / render tool (not shipped)
juce_add_console_app(CrsTest PRODUCT_NAME "CrsTest")
set_target_properties(CrsTest PROPERTIES OSX_ARCHITECTURES arm64)
target_sources(CrsTest PRIVATE Test/Main.cpp ${CRA_SHARED} ${CRA_PLUGIN_SOURCES})
target_compile_definitions(CrsTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 CRS_TEST_BUILD=1
    CRS_VERSION_PARTICLEBOX="${PARTICLEBOX_VERSION}"
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1)
target_link_libraries(CrsTest PRIVATE
    juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_basics juce::juce_dsp
    juce::juce_recommended_config_flags)
