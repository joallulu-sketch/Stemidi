cmake_minimum_required(VERSION 3.22)
project(Stemidi VERSION 1.4.0 LANGUAGES C CXX)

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

# Eigen (header-only, MPL2) for the Demucs stem separator. Only headers are used; its CMake project is not built.
include(FetchContent)
set(A2M_EIGEN_COMMIT dd8c71e62852b2fe429edb6682ac91fd1c578a26)
FetchContent_Declare(eigen
  URL https://gitlab.com/libeigen/eigen/-/archive/${A2M_EIGEN_COMMIT}/eigen-${A2M_EIGEN_COMMIT}.tar.gz
  SOURCE_SUBDIR do-not-add-eigen-cmake)
FetchContent_MakeAvailable(eigen)

# Demucs v4 inference (demucs.cpp by Sevag H, MIT) + our wrapper, built with optimisation even in Debug.
file(GLOB A2M_DEMUCS_SOURCES CONFIGURE_DEPENDS ThirdParty/demucs/*.cpp)
add_library(a2m_demucs STATIC ${A2M_DEMUCS_SOURCES} Source/stems/Demucs.cpp)
target_include_directories(a2m_demucs PRIVATE ${eigen_SOURCE_DIR} ThirdParty/demucs)
target_compile_features(a2m_demucs PUBLIC cxx_std_17)
target_compile_definitions(a2m_demucs PRIVATE EIGEN_MPL2_ONLY _USE_MATH_DEFINES NOMINMAX)
set_target_properties(a2m_demucs PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(APPLE)
  target_compile_definitions(a2m_demucs PRIVATE EIGEN_USE_BLAS)
  target_link_libraries(a2m_demucs PUBLIC "-framework Accelerate")
endif()
if(MSVC)
  target_compile_options(a2m_demucs PRIVATE /O2 /fp:fast /bigobj /EHsc /wd4244 /wd4267 /wd4305)
else()
  target_compile_options(a2m_demucs PRIVATE -O3 -fno-math-errno -fno-signed-zeros -freciprocal-math -fno-trapping-math -w)
endif()
find_package(Threads REQUIRED)
target_link_libraries(a2m_demucs PUBLIC Threads::Threads)

# ML helpers (lead/backing vocal split, Basic Pitch note creation). No JUCE; ONNX Runtime is loaded at run time.
add_library(a2m_ml STATIC Source/ml/LeadBacking.cpp Source/ml/Transcribe.cpp)
target_include_directories(a2m_ml PRIVATE ${eigen_SOURCE_DIR})
target_compile_features(a2m_ml PUBLIC cxx_std_17)
target_compile_definitions(a2m_ml PRIVATE EIGEN_MPL2_ONLY _USE_MATH_DEFINES NOMINMAX)
set_target_properties(a2m_ml PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_options(a2m_ml PRIVATE /O2 /fp:fast /EHsc /wd4244 /wd4267 /wd4305)
else()
  target_compile_options(a2m_ml PRIVATE -O3 -fno-math-errno -fno-signed-zeros -freciprocal-math -fno-trapping-math)
endif()
target_link_libraries(a2m_ml PUBLIC Threads::Threads)

# Basic Pitch model (Spotify, Apache-2.0), 230 KB, built into the plug-in
juce_add_binary_data(a2m_binary SOURCES ThirdParty/basic-pitch/basicpitch_nmp.onnx)
set_target_properties(a2m_binary PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(A2M_ML_SOURCES Source/ml/Ort.cpp Source/ml/MlModels.cpp)

set(A2M_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND A2M_FORMATS AU)
endif()

set(A2M_ARA_TEST_DEFS JucePlugin_Enable_ARA=1 JucePlugin_ARAFactoryID="com.lusimmo.stemidi.factory" JucePlugin_ARADocumentArchiveID="com.lusimmo.stemidi.aradocumentarchive.1" JucePlugin_ARACompatibleArchiveIDs="" JucePlugin_ARAContentTypes=0 JucePlugin_ARATransformationFlags=0 JucePlugin_Manufacturer="LU SIMMO LLC" JucePlugin_ManufacturerWebsite="" JucePlugin_VersionString="1.5.0")
juce_set_ara_sdk_path("${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ARA_SDK")

juce_add_plugin(Stemidi
  IS_ARA_EFFECT TRUE
  COMPANY_NAME "LU SIMMO LLC"
  BUNDLE_ID "com.lusimmo.stemidi"
  PLUGIN_MANUFACTURER_CODE Lusm
  PLUGIN_CODE Stmd
  PRODUCT_NAME "Stemidi"
  FORMATS ${A2M_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT TRUE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Fx Analyzer
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(Stemidi)

target_sources(Stemidi PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/StemPanel.cpp
  Source/SamplerPanel.cpp
  Source/Theme.cpp
  Source/ProjectDrop.cpp
  Source/ara/StemidiARA.cpp
  Source/stems/StemSeparator.cpp
  Source/InstrumentHost.cpp
  ${A2M_ML_SOURCES})

target_compile_definitions(Stemidi PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_AU=1
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_USE_FLAC=1
  JUCE_USE_OGGVORBIS=1)

target_link_libraries(Stemidi
  PRIVATE juce::juce_audio_utils juce::juce_audio_processors a2m_demucs a2m_ml a2m_binary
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
  target_sources(A2MScreenshot PRIVATE tests/Screenshot.cpp tests/AraLibrary.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/StemPanel.cpp
    Source/SamplerPanel.cpp Source/Theme.cpp Source/ProjectDrop.cpp
    Source/ara/StemidiARA.cpp Source/stems/StemSeparator.cpp Source/InstrumentHost.cpp ${A2M_ML_SOURCES})
  target_compile_definitions(A2MScreenshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${A2M_ARA_TEST_DEFS}
    JucePlugin_Name="Stemidi" JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
  target_link_libraries(A2MScreenshot PRIVATE juce::juce_audio_utils juce::juce_audio_processors a2m_demucs a2m_ml a2m_binary PUBLIC juce::juce_recommended_config_flags)
endif()

option(A2M_BUILD_PROC_TEST "Build the engine test (sampler, preview, chords, VST-XML)" OFF)
if(A2M_BUILD_PROC_TEST)
  juce_add_console_app(A2MProcTest PRODUCT_NAME "A2MProcTest")
  juce_generate_juce_header(A2MProcTest)
  target_sources(A2MProcTest PRIVATE tests/ProcTest.cpp tests/AraLibrary.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/StemPanel.cpp
    Source/SamplerPanel.cpp Source/Theme.cpp Source/ProjectDrop.cpp Source/ara/StemidiARA.cpp Source/stems/StemSeparator.cpp Source/InstrumentHost.cpp ${A2M_ML_SOURCES})
  target_compile_definitions(A2MProcTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 ${A2M_ARA_TEST_DEFS}
    JucePlugin_Name="Stemidi" JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
  target_link_libraries(A2MProcTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors a2m_demucs a2m_ml a2m_binary PUBLIC juce::juce_recommended_config_flags)
endif()

# Stem separation test: separate a file, write stems + MIDI (needs a model file, see README)
option(A2M_BUILD_STEM_TEST "Build the stem separation test" OFF)
if(A2M_BUILD_STEM_TEST)
  juce_add_console_app(A2MStemTest PRODUCT_NAME "A2MStemTest")
  juce_generate_juce_header(A2MStemTest)
  target_sources(A2MStemTest PRIVATE tests/StemTest.cpp Source/stems/StemSeparator.cpp ${A2M_ML_SOURCES})
  target_compile_definitions(A2MStemTest PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
  target_link_libraries(A2MStemTest PRIVATE juce::juce_audio_utils a2m_demucs a2m_ml a2m_binary PUBLIC juce::juce_recommended_config_flags)
endif()

# BS-RoFormer engine check against the model's PyTorch reference
option(A2M_BUILD_ROFORMER_TEST "Build the BS-RoFormer test" OFF)
if(A2M_BUILD_ROFORMER_TEST)
  juce_add_console_app(A2MRoformerTest PRODUCT_NAME "A2MRoformerTest")
  juce_generate_juce_header(A2MRoformerTest)
  target_sources(A2MRoformerTest PRIVATE tests/RoformerTest.cpp ${A2M_ML_SOURCES})
  target_compile_definitions(A2MRoformerTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(A2MRoformerTest PRIVATE juce::juce_audio_utils a2m_demucs a2m_ml a2m_binary PUBLIC juce::juce_recommended_config_flags)
endif()

# Headless ARA2 host test: plays an audio event through Stemidi and measures the knobs' effect
option(A2M_BUILD_ARA_TEST "Build the ARA host test" OFF)
if(A2M_BUILD_ARA_TEST)
  juce_add_console_app(A2MAraTest PRODUCT_NAME "A2MAraTest")
  juce_generate_juce_header(A2MAraTest)
  target_sources(A2MAraTest PRIVATE tests/AraTest.cpp)
  target_include_directories(A2MAraTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/ARA_SDK")
  target_compile_definitions(A2MAraTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_ARA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(A2MAraTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors PUBLIC juce::juce_recommended_config_flags)
endif()
