cmake_minimum_required(VERSION 3.22)
project(DrumForge VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")

option(DRUMFORGE_TESTS "Build the offline test" OFF)

# Uses a local JUCE folder if you pass -DJUCE_DIR=..., otherwise downloads it
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FORMATS AU)
endif()

juce_add_plugin(DrumForge
    PRODUCT_NAME "DrumForge"
    COMPANY_NAME "DrumForge"
    PLUGIN_MANUFACTURER_CODE Dfrg
    PLUGIN_CODE Df01
    FORMATS ${FORMATS}
    VST3_CATEGORIES Fx Dynamics EQ
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
set(DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

target_sources(DrumForge PRIVATE ${SOURCES})
target_compile_definitions(DrumForge PUBLIC ${DEFS})
target_link_libraries(DrumForge
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(DRUMFORGE_TESTS)
    juce_add_console_app(DrumForgeTest)
    target_sources(DrumForgeTest PRIVATE Tests/Test.cpp ${SOURCES})
    target_compile_definitions(DrumForgeTest PRIVATE ${DEFS})
    target_link_libraries(DrumForgeTest PRIVATE juce::juce_audio_utils juce::juce_dsp
                                        PUBLIC juce::juce_recommended_config_flags)
endif()
