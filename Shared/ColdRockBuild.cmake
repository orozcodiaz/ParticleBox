# Cold Rock Software: shared build options (identical in every plugin repo's Shared/).
# Call after juce_add_plugin:  crs_plugin_options(<target> <clap id> <clap features...>)
#
# 1) VST3 MIDI CC parameters. JUCE's VST3 wrapper adds 16 x 130 hidden "MIDI CC" parameters (about 2080) so a VST3
#    can receive CC / pitch bend / aftertouch, which VST3 only delivers as parameters. Effects take no MIDI, so they
#    turn this off (hosts then list only the real parameters). Instruments keep it: it is how mod wheel, pitch bend,
#    sustain and MIDI-learned CCs reach them in VST3 hosts.
#
# 2) CLAP. JUCE 9.0.6 has no native CLAP, so it comes from free-audio/clap-juce-extensions. Like JUCE it is not
#    committed: the build clones it next to CMakeLists.txt at the pinned commit below, with submodules:
#      git clone https://github.com/free-audio/clap-juce-extensions.git
#      git -C clap-juce-extensions checkout <CRS_CLAP_JUCE_EXTENSIONS_SHA>
#      git -C clap-juce-extensions submodule update --init --recursive
#    Without that folder the project builds AU / VST3 only. With it there is a <target>_CLAP target.
set(CRS_CLAP_JUCE_EXTENSIONS_SHA 1a1f724153f7fe9960804b045d8d708f3eb29ac3)

function(crs_plugin_options target clap_id)
    get_target_property(midi_in ${target} JUCE_NEEDS_MIDI_INPUT)
    if(NOT midi_in)
        target_compile_definitions(${target} PUBLIC JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)
    endif()

    set(cje "${CMAKE_CURRENT_SOURCE_DIR}/clap-juce-extensions")
    if(NOT EXISTS "${cje}/CMakeLists.txt")
        message(STATUS "${target}: no clap-juce-extensions folder, CLAP not built")
        return()
    endif()
    if(NOT TARGET clap_juce_sources)
        add_subdirectory("${cje}" "${CMAKE_CURRENT_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)
    endif()
    clap_juce_extensions_plugin(TARGET ${target}
        CLAP_ID "${clap_id}"
        CLAP_FEATURES ${ARGN}
        CLAP_MANUAL_URL "https://coldrocksoftware.com"
        CLAP_SUPPORT_URL "https://coldrocksoftware.com"
        # host automation is applied every 64 samples (the plugins smooth every parameter on top of that)
        CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 64)
    target_compile_definitions(${target} PUBLIC CRS_HAS_CLAP=1)   # the ABOUT screen lists CLAP
endfunction()
