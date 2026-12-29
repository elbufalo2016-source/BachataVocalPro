cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
project(BachataVocalPro VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(BachataVocalPro
    COMPANY_NAME "Tu Nombre"            # <- cambia esto
    PLUGIN_MANUFACTURER_CODE Tunm
    PLUGIN_CODE Bvp1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Bachata Vocal Pro"
    MICROPHONE_PERMISSION_ENABLED TRUE)
target_sources(BachataVocalPro PRIVATE Source/Plugin.cpp)
target_compile_definitions(BachataVocalPro PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BachataVocalPro PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
