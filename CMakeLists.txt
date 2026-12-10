cmake_minimum_required(VERSION 3.22)
project(AudioToMidi VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

# JUCE: use a local checkout if present, otherwise download it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
  add_subdirectory(JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
endif()

set(A2M_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND A2M_FORMATS AU)
endif()

juce_add_plugin(AudioToMidi
  COMPANY_NAME "LU SIMMO LLC"
  BUNDLE_ID "com.lusimmo.audiotomidi"
  PLUGIN_MANUFACTURER_CODE Lusm
  PLUGIN_CODE A2Md
  PRODUCT_NAME "AudioToMidi"
  FORMATS ${A2M_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT TRUE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Fx Analyzer
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(AudioToMidi)

target_sources(AudioToMidi PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/InstrumentHost.cpp)

target_compile_definitions(AudioToMidi PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_AU=1
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_USE_FLAC=1
  JUCE_USE_OGGVORBIS=1)

target_link_libraries(AudioToMidi
  PRIVATE juce::juce_audio_utils juce::juce_audio_processors
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Offline accuracy test for the detector (no JUCE needed)
option(A2M_BUILD_TESTS "Build analyzer tests" ON)
if(A2M_BUILD_TESTS)
  add_executable(AnalyzerTest tests/AnalyzerTest.cpp)
  target_compile_features(AnalyzerTest PRIVATE cxx_std_17)
endif()

# End-to-end host test (builds a tiny sine synth VST3 and a console host)
option(A2M_BUILD_HOST_TEST "Build the VST3 end-to-end host test" OFF)
if(A2M_BUILD_HOST_TEST)
  juce_add_plugin(A2MTestSynth
    COMPANY_NAME "LU SIMMO LLC" BUNDLE_ID "com.lusimmo.a2mtestsynth" PLUGIN_MANUFACTURER_CODE Lusm PLUGIN_CODE A2Ts
    PRODUCT_NAME "A2M Test Synth" FORMATS VST3 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE VST3_CATEGORIES Instrument Synth)
  juce_generate_juce_header(A2MTestSynth)
  target_sources(A2MTestSynth PRIVATE tests/TestSynth.cpp)
  target_compile_definitions(A2MTestSynth PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(A2MTestSynth PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

  juce_add_console_app(A2MHostTest PRODUCT_NAME "A2MHostTest")
  juce_generate_juce_header(A2MHostTest)
  target_sources(A2MHostTest PRIVATE tests/HostTest.cpp)
  target_compile_definitions(A2MHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(A2MHostTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
endif()

option(A2M_BUILD_SCREENSHOT "Build the editor screenshot tool" OFF)
if(A2M_BUILD_SCREENSHOT)
  juce_add_console_app(A2MScreenshot PRODUCT_NAME "A2MScreenshot")
  juce_generate_juce_header(A2MScreenshot)
  target_sources(A2MScreenshot PRIVATE tests/Screenshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/InstrumentHost.cpp)
  target_compile_definitions(A2MScreenshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="AudioToMidi" JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
  target_link_libraries(A2MScreenshot PRIVATE juce::juce_audio_utils juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
endif()
