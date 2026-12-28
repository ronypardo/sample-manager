cmake_minimum_required(VERSION 3.22)
project(SampleManager VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Runtime estatico: el .exe y el .vst3 no necesitan instalar nada extra en Windows
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(DEFINED JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SampleManager
  PRODUCT_NAME "Sample Manager"
  COMPANY_NAME "SampleManager"
  PLUGIN_MANUFACTURER_CODE Smgr
  PLUGIN_CODE Smg1
  FORMATS VST3 Standalone
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icono.png"
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  VST3_CATEGORIES Instrument Sampler)

target_sources(SampleManager PRIVATE Source/Plugin.cpp Source/Editor.cpp Source/Library.cpp)

target_compile_definitions(SampleManager PUBLIC
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(SampleManager
  PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
