cmake_minimum_required(VERSION 3.24)
project(MixAuraPitchCorrector VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 7.0.12
    GIT_SUBMODULES_RECURSE TRUE
)
FetchContent_MakeAvailable(JUCE)

FetchContent_Declare(
    signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 57b93f4e9206a089a45387eaa39bdc9f310d3308
)
FetchContent_MakeAvailable(signalsmith-stretch)

add_library(MixAuraPitchCorrectorDSP STATIC Source/PitchCorrectorEngine.cpp)
target_include_directories(MixAuraPitchCorrectorDSP PUBLIC Source ${signalsmith-stretch_SOURCE_DIR})
target_link_libraries(MixAuraPitchCorrectorDSP PUBLIC signalsmith-stretch)
target_compile_features(MixAuraPitchCorrectorDSP PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(MixAuraPitchCorrectorDSP PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(MixAuraPitchCorrectorDSP PRIVATE -Wall -Wextra -Wpedantic)
endif()

juce_add_plugin(MixAuraPitchCorrect
    COMPANY_NAME "SONIVEX AUDIO LABS"
    COMPANY_WEBSITE "https://mixaura.app"
    PLUGIN_MANUFACTURER_CODE Mxau
    PLUGIN_CODE MxPc
    PRODUCT_NAME "Mix Aura Pitch Correct"
    BUNDLE_ID com.sonivex.mixaura.pitchcorrect
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(MixAuraPitchCorrect PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
)
target_include_directories(MixAuraPitchCorrect PRIVATE Source)
target_compile_definitions(MixAuraPitchCorrect PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(MixAuraPitchCorrect PRIVATE
    MixAuraPitchCorrectorDSP
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

option(MIXAURA_PITCH_BUILD_TESTS "Build DSP unit tests" ON)
if(MIXAURA_PITCH_BUILD_TESTS)
    enable_testing()
    add_executable(MixAuraPitchCorrectorDSPTests Tests/EngineTests.cpp)
    target_link_libraries(MixAuraPitchCorrectorDSPTests PRIVATE MixAuraPitchCorrectorDSP)
    add_test(NAME MixAuraPitchCorrectorDSPTests COMMAND MixAuraPitchCorrectorDSPTests)
endif()
