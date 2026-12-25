cmake_minimum_required(VERSION 3.22)
project(TenDragonFire VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)

# La misma libreria de Windows (estatica) para TODO el proyecto
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(TenDragonFire
  PRODUCT_NAME "TEN DRAGON FIRE" COMPANY_NAME "TEN TEAM"
  PLUGIN_MANUFACTURER_CODE Tent PLUGIN_CODE Tdfm
  FORMATS VST3 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
  VST3_CATEGORIES Instrument Synth)

juce_add_binary_data(Art SOURCES Assets/fondo.jpg)
target_sources(TenDragonFire PRIVATE Source/Plugin.cpp)
target_compile_definitions(TenDragonFire PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TenDragonFire PRIVATE Art juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

if(MSVC)
  target_compile_options(TenDragonFire PUBLIC /utf-8)
endif()
