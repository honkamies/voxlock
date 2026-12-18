cmake_minimum_required(VERSION 3.22)

project(VoxLock VERSION 2.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if (APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    if (NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures (arm64 for Apple Silicon M-series, or arm64;x86_64 for Universal)")
    endif()
endif()

# Use sibling third_party/JUCE if available, otherwise fetch JUCE 8.0.15 cleanly (e.g. on macOS / CI)
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../third_party/JUCE" "${CMAKE_CURRENT_BINARY_DIR}/JUCE")
elseif (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

set(VOXLOCK_FORMATS VST3 Standalone)
if (APPLE)
    list(APPEND VOXLOCK_FORMATS AU)
endif()

juce_add_plugin(VoxLock
    COMPANY_NAME "FluxAudio"
    PLUGIN_MANUFACTURER_CODE FlxA
    PLUGIN_CODE VxLk
    FORMATS ${VOXLOCK_FORMATS}
    PRODUCT_NAME "VoxLock"
    BUNDLE_ID "com.fluxaudio.voxlock"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx" "Pitch Shift" "Tools"
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_AUTO_MANIFEST FALSE
)

target_sources(VoxLock
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/Parameters.h
        Source/DSP/AlignmentTypes.h
        Source/DSP/FeatureAnalyzer.h
        Source/DSP/WarpPathSolver.h
        Source/DSP/VocalWarper.h
        Source/DSP/AlignmentEngine.h
        Source/DSP/VoxLockLinkHub.h
        Source/UI/VoxLookAndFeel.h
        Source/UI/VoxKnob.h
        Source/UI/WaveformAlignView.h
        Source/UI/UpdateChecker.h
        Source/UI/HowToGuideDialog.h
)

target_include_directories(VoxLock
    PRIVATE
        Source
)

target_compile_definitions(VoxLock
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(VoxLock
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Automated headless DSP verification suite
add_executable(VoxLockDspTests
    Tests/VoxLockDspTest.cpp
    Source/Parameters.h
    Source/DSP/AlignmentTypes.h
    Source/DSP/FeatureAnalyzer.h
    Source/DSP/WarpPathSolver.h
    Source/DSP/VocalWarper.h
    Source/DSP/AlignmentEngine.h
    Source/DSP/VoxLockLinkHub.h
    Source/UI/UpdateChecker.h
)

target_include_directories(VoxLockDspTests
    PRIVATE
        Source
)

target_compile_definitions(VoxLockDspTests
    PRIVATE
        JUCE_STANDALONE_APPLICATION=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(VoxLockDspTests
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_core
)
