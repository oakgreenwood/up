cmake_minimum_required(VERSION 3.24)

# Change to your project name
project(ulichperc VERSION 1.0.5)


set(CMAKE_CXX_STANDARD 17)
set(CMAKE_XCODE_GENERATE_SCHEME OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if (APPLE)
    # Avoid host-only arm64 builds and host OS minimums leaking into the bundle.
    # This keeps releases discoverable on Intel Macs.
    option(ULICHPERC_MAC_BUILD_UNIVERSAL "Build universal macOS binaries (arm64 + x86_64)." ON)
    set(ULICHPERC_MAC_LEGACY_INTEL_MIN_OS "10.13" CACHE STRING "Minimum macOS target for x86_64-only builds.")

    if ("${CMAKE_OSX_ARCHITECTURES}" STREQUAL "")
        if (ULICHPERC_MAC_BUILD_UNIVERSAL)
            set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS target architectures" FORCE)
        endif()
    endif()

    if ("${CMAKE_OSX_DEPLOYMENT_TARGET}" STREQUAL "")
        set(_ULICHPERC_HAS_ARM64 FALSE)
        set(_ULICHPERC_HAS_X86_64 FALSE)
        foreach(_ULICHPERC_ARCH ${CMAKE_OSX_ARCHITECTURES})
            if (_ULICHPERC_ARCH STREQUAL "arm64")
                set(_ULICHPERC_HAS_ARM64 TRUE)
            endif()
            if (_ULICHPERC_ARCH STREQUAL "x86_64")
                set(_ULICHPERC_HAS_X86_64 TRUE)
            endif()
        endforeach()

        if (_ULICHPERC_HAS_ARM64)
            # arm64 macOS binaries require macOS 11.0+.
            set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS target version" FORCE)
        elseif(_ULICHPERC_HAS_X86_64)
            set(CMAKE_OSX_DEPLOYMENT_TARGET "${ULICHPERC_MAC_LEGACY_INTEL_MIN_OS}" CACHE STRING "Minimum macOS target version" FORCE)
        endif()
    endif()

    message(STATUS "ULICHPERC macOS architectures: ${CMAKE_OSX_ARCHITECTURES}")
    message(STATUS "ULICHPERC macOS deployment target: ${CMAKE_OSX_DEPLOYMENT_TARGET}")
endif()

if (MSVC)
    # Keep optimized Release builds while emitting external PDB files for crash symbolication.
    add_compile_options("$<$<CONFIG:Release>:/Zi>")
    add_link_options("$<$<CONFIG:Release>:/DEBUG:FULL>")
endif()

# We're going to use CPM as our package manager to bring in JUCE
# Check to see if we have CPM installed already.  Bring it in if we don't.
set(CPM_DOWNLOAD_VERSION 0.34.0)
set(CPM_DOWNLOAD_LOCATION "${CMAKE_BINARY_DIR}/cmake/CPM_${CPM_DOWNLOAD_VERSION}.cmake")

if (NOT EXISTS ${CPM_DOWNLOAD_LOCATION})
    message(STATUS "Downloading CPM.cmake to ${CPM_DOWNLOAD_LOCATION}")
    file(DOWNLOAD https://github.com/cpm-cmake/CPM.cmake/releases/download/v${CPM_DOWNLOAD_VERSION}/CPM.cmake ${CPM_DOWNLOAD_LOCATION})
endif ()

include(${CPM_DOWNLOAD_LOCATION})

# Bring in JUCE locally
CPMAddPackage(
    NAME juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 501c07674e1ad693085a7e7c398f205c2677f5da
)

if (APPLE)
    include(cmake/EnableAuRecording.cmake)
    ulichperc_enable_au_recording()
endif()

# Make sure you include any new source files here
set(SourceFiles
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/UI/Editor/EditorGrooves.cpp
        Source/UI/Editor/EditorPresets.cpp
        Source/UI/Editor/EditorLivePlay.cpp
        Source/UI/Editor/EditorNoiseImport.cpp
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/UI/BinaryImageLoader.h
        Source/UI/BinaryImageLoader.cpp
        Source/UI/OnboardingModal.h
        Source/UI/OnboardingModal.cpp
        Source/UI/InputRoutingGuide.h
        Source/UI/RotarySliderRenderer.h
        Source/UI/RotarySliderRenderer.cpp
        Source/UI/TempoSyncButtonRenderer.h
        Source/UI/TempoSyncButtonRenderer.cpp
        Source/UI/CustomLookAndFeel.h
        Source/UI/CustomLookAndFeel.cpp
        Source/UI/AbletonMidiBridgeClient.h
        Source/UI/AbletonMidiBridgeClient.cpp
        Source/UI/SampleGroupSelector.h
        Source/Midi/GrooveSession.cpp
        Source/Parameters/PluginPresets.cpp
        Source/UI/GroovePanel.cpp
        Source/UI/SampleGroupSelector.cpp
        Source/Parameters/PluginParameters.h
        Source/Parameters/PluginParameters.cpp
        Source/Parameters/SampleSpecificParameterState.h
        Source/Parameters/SampleSpecificParameterState.cpp
        Source/Parameters/SampleSpecificRealtimeCache.h
        Source/Parameters/SampleSpecificRealtimeCache.cpp
        Source/Midi/MidiNoteActivityState.h
        Source/Midi/MidiNoteActivityState.cpp
        Source/Midi/VirtualMidiProtocol.h
        Source/Midi/VirtualMidiClient.h
        Source/Midi/VirtualMidiClient.cpp
        Source/Effects/PsolaFormantShifter.h
        Source/Effects/PsolaFormantShifter.cpp
        Source/Effects/FormantShifter.h
        Source/Effects/FormantShifter.cpp
        Source/Effects/RzhavProcessor.h
        Source/Effects/RzhavProcessor.cpp
        Source/Effects/OttProcessor.h
        Source/Effects/OttProcessor.cpp
        Source/Effects/SampleEqualiser.h
        Source/Effects/SampleEqualiser.cpp
        Source/Effects/SampleSpectrum.h
        Source/Effects/NoiseSidechain.h
        Source/UI/SampleEqualiserEditor.h
        Source/UI/SampleEqualiserEditor.cpp
        Source/UI/NoisePanel.h
        Source/UI/NoisePanel.cpp
        Source/UI/NumericValueInput.h
        Source/UI/NumericValueInput.cpp
        Source/UI/SliderKeyboard.h
        Source/UI/SliderKeyboard.cpp
        Source/UI/NoiseWaveformEditor.h
        Source/UI/NoiseWaveformEditor.cpp
        Source/UI/SampleWaveformEditor.h
        Source/UI/SampleWaveformEditor.cpp
        Source/SampleLibrary/SampleNameParser.h
        Source/SampleLibrary/SampleNameParser.cpp
        Source/SampleLibrary/SampleVariationSelection.h
        Source/SampleLibrary/PercussionSampleLibrary.h
        Source/SampleLibrary/PercussionSampleLibrary.cpp
        Source/Tempo/HostTempoTracker.h
        Source/Tempo/HostTempoTracker.cpp
        Source/Tempo/HostRecordingCallbackReceiver.h
        Source/Warp/WarpCachePrewarmer.h
        Source/Warp/WarpCachePrewarmer.cpp
        Source/Playback/NoteStartDeclicker.h
        Source/Playback/NoteStartDeclicker.cpp
        Source/Playback/BackgroundNoisePlayer.h
        Source/Playback/BackgroundNoisePlayer.cpp
        Source/Playback/MetronomeClickPlayer.h
        Source/Playback/MetronomeClickPlayer.cpp
        Source/Playback/PunchEnvelope.h
        Source/Playback/PunchEnvelope.cpp
        Source/Playback/RealtimeWarpPlayer.h
        Source/Playback/RealtimeWarpPlayer.cpp
        Source/Playback/SamplePlaybackRenderer.h
        Source/Playback/SamplePlaybackRenderer.cpp
        Source/Playback/SustainTailShaper.h
        Source/Playback/SustainTailShaper.cpp
        Source/Playback/InputTrigger.h
        Source/Playback/VelocityLayerGain.h
        Source/Playback/VelocityLayerGain.cpp
        Source/SampleMetadata.h
        Source/SampleMetadata.cpp
        Source/PercussionSynthesiser.h
        Source/PercussionSynthesiser.cpp
        Source/PercussionSound.h
        Source/PercussionSound.cpp
        Source/PercussionVoice.h
        Source/PercussionVoice.cpp
)

if (WIN32)
    set(PLUGIN_FORMATS VST3)
elseif (APPLE)
    set(PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(PLUGIN_FORMATS VST3 Standalone)
endif()

# Change these to your own preferences
juce_add_plugin(${PROJECT_NAME}
        COMPANY_NAME shroomnoise
        IS_SYNTH TRUE
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "ulichperc uses audio input to trigger percussion in Live Play."
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        JUCE_VST3_CAN_REPLACE_VST2 FALSE
        COPY_PLUGIN_AFTER_BUILD TRUE
        PLUGIN_MANUFACTURER_CODE Tap1
        PLUGIN_CODE Reg0
        FORMATS ${PLUGIN_FORMATS}
        PRODUCT_NAME "Street Percussion"
        VST3_CATEGORIES Instrument
)

# How we want our SourceFiles to appear in our IDE
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SourceFiles})

set(RB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/rubberband)

# Make the SourceFiles buildable
target_sources(${PROJECT_NAME} PRIVATE 
    ${SourceFiles}
    ${RB_DIR}/single/RubberBandSingle.cpp
)


if (APPLE)
    enable_language(OBJCXX)
    set_target_properties(${PROJECT_NAME} PROPERTIES OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED YES)
    target_sources(${PROJECT_NAME} PRIVATE Source/UI/TrackpadPlayView.h Source/UI/TrackpadPlayView.mm)
endif()

# Headers live in external/rubberband/rubberband/...
# so we add external/rubberband to include path.
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${RB_DIR}
)

# These are some toggleable options from the JUCE CMake API
target_compile_definitions(${PROJECT_NAME}
    PUBLIC
        NOMINMAX=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        $<$<PLATFORM_ID:Windows>:NOMINMAX=1>
        $<$<PLATFORM_ID:Windows>:WIN32_LEAN_AND_MEAN=1>
)

file(GLOB SAMPLE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/audio/samples/*.wav")
file(GLOB TRANSIENT_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/transients/*.json")
file(GLOB NOISE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/audio/noise/*.wav")
file(GLOB METRONOME_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/audio/metronome/*.wav")
file(GLOB AUDIO_TRIGGER_IMAGES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/info/AUDIO TRIGGER/*.png")

# Keep the noise inventory separate from percussion samples and UI resources.
juce_add_binary_data(${PROJECT_NAME}NoiseData
    NAMESPACE NoiseBinaryData
    HEADER_NAME NoiseBinaryData.h
    SOURCES ${NOISE_FILES}
)

juce_add_binary_data(${PROJECT_NAME}MetronomeData
    NAMESPACE MetronomeBinaryData
    HEADER_NAME MetronomeBinaryData.h
    SOURCES ${METRONOME_FILES}
)

# Pass them to BinaryData
juce_add_binary_data(${PROJECT_NAME}Data
    SOURCES
        ui/grooves/chevron.svg
        ui/grooves/dragMidi.svg
        ui/grooves/filter.svg
        ui/grooves/groovePlay.svg
        ui/grooves/grooveSave.svg
        ui/grooves/search.svg
        ui/grooves/barsArrow.svg
        ui/grooves/barsDisabled.svg
        ui/grooves/grooveCursor.svg
        ui/grooves/headerDice.png
        ui/grooves/headerSettings.svg
        ui/Woodpecker-Back-v3.png
        ui/Woodpecker-Hit-v3.png
        ui/grooves/presetNext.svg
        ui/grooves/presetDivider.svg
        ui/grooves/presetPrev.svg
        ui/grooves/recordRing.svg
        ui/grooves/setupChevron.svg
        ui/bg.png
        ui/pomyatos.png
        ui/rzhav.png
        ui/tempo_on.png
        ui/tempo_off.png
        ${AUDIO_TRIGGER_IMAGES}
        ${SAMPLE_FILES}
        ${TRANSIENT_FILES}
)

# JUCE libraries to bring into our project
set(JUCE_LTO_TARGET juce::juce_recommended_lto_flags)
if (WIN32)
    # Keep Windows CI/runtime behavior deterministic and avoid aggressive LTO
    # in plugin binaries loaded by third-party hosts.
    set(JUCE_LTO_TARGET)
    set_target_properties(${PROJECT_NAME} PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)
endif()

target_link_libraries(${PROJECT_NAME}
        PUBLIC
        juce::juce_analytics
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_core
        juce::juce_data_structures
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        ${JUCE_LTO_TARGET}
        juce::juce_recommended_warning_flags
        ${PROJECT_NAME}Data
        ${PROJECT_NAME}NoiseData
        ${PROJECT_NAME}MetronomeData
)

# A separate process owns system MIDI devices. No MIDI Services SDK or helper
# lifetime is introduced into the VST3/AU audio process. On Windows, provision
# JUCE's compatible CppWinRT/MIDI Services packages before enabling this target.
option(ULICHPERC_BUILD_MIDI_COMPONENT "Build the system virtual MIDI component." ON)
if (ULICHPERC_BUILD_MIDI_COMPONENT)
    set(_ulichperc_needs_windows_midi FALSE)
    if (WIN32)
        set(_ulichperc_needs_windows_midi TRUE)
    endif()
    juce_add_gui_app(ULICHPERCMidi
        PRODUCT_NAME "ULICHPERC MIDI"
        COMPANY_NAME shroomnoise
        BUNDLE_ID com.shroomnoise.ulichpercs.midi
        VERSION 1.0.0
        NEEDS_WINDOWS_MIDI_SERVICES ${_ulichperc_needs_windows_midi}
        PLIST_TO_MERGE "<plist version=\"1.0\"><dict><key>LSUIElement</key><true/></dict></plist>"
    )
    target_sources(ULICHPERCMidi PRIVATE
        integrations/virtual-midi/HelperMain.cpp
        Source/Midi/VirtualMidiProtocol.h
    )
    target_include_directories(ULICHPERCMidi PRIVATE Source)
    target_compile_definitions(ULICHPERCMidi PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 NOMINMAX=1)
    target_link_libraries(ULICHPERCMidi PRIVATE
        juce::juce_audio_devices juce::juce_gui_basics
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    install(TARGETS ULICHPERCMidi
        BUNDLE DESTINATION virtual-midi/bin COMPONENT VirtualMidi
        RUNTIME DESTINATION virtual-midi/bin COMPONENT VirtualMidi)
    install(FILES integrations/virtual-midi/README.md
        DESTINATION virtual-midi COMPONENT VirtualMidi)
    if (APPLE)
        install(PROGRAMS integrations/virtual-midi/install-macos.command
            DESTINATION virtual-midi COMPONENT VirtualMidi)
    elseif (WIN32)
        install(FILES integrations/virtual-midi/install-windows.ps1
            DESTINATION virtual-midi COMPONENT VirtualMidi)
    endif()
endif()
