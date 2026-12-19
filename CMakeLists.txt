cmake_minimum_required(VERSION 3.22)
project(LibertyNexusAI VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(NEXUS_BUILD_TESTS "Build engine tests" ON)
option(NEXUS_BUILD_PLUGIN "Build JUCE VST3/AU/Standalone plugin targets" OFF)
add_library(nexus_core STATIC
    src/core/AgentRegistry.cpp
    src/core/NeuralCoordinator.cpp
    src/core/LocalInference.cpp)
find_package(Threads REQUIRED)
target_link_libraries(nexus_core PUBLIC Threads::Threads)
target_include_directories(nexus_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(nexus_core PUBLIC cxx_std_20)
set_target_properties(nexus_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(nexus_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(nexus_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(NEXUS_BUILD_TESTS)
    enable_testing()
    add_executable(nexus_tests tests/core_tests.cpp)
    target_link_libraries(nexus_tests PRIVATE nexus_core)
    if(MSVC)
        target_compile_options(nexus_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(nexus_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME nexus_core_tests COMMAND nexus_tests)
    add_executable(nexus_local_tests tests/local_tests.cpp)
    target_link_libraries(nexus_local_tests PRIVATE nexus_core)
    if(MSVC)
        target_compile_options(nexus_local_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(nexus_local_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME nexus_local_tests COMMAND nexus_local_tests)
endif()
if(NEXUS_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
    if(APPLE)
        set(NEXUS_FORMATS AU VST3 Standalone)
    else()
        set(NEXUS_FORMATS VST3 Standalone)
    endif()
    juce_add_plugin(LibertyNexus
        COMPANY_NAME "Liberty Music Software"
        BUNDLE_ID "com.libertymusicsoftware.nexusai"
        PLUGIN_MANUFACTURER_CODE LbMS
        PLUGIN_CODE NxAI
        FORMATS ${NEXUS_FORMATS}
        PRODUCT_NAME "LIBERTY NEXUS AI"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(LibertyNexus PRIVATE src/plugin/PluginProcessor.cpp src/plugin/PluginEditor.cpp)
    target_include_directories(LibertyNexus PRIVATE include src/plugin)
    target_link_libraries(LibertyNexus PRIVATE nexus_core juce::juce_audio_utils juce::juce_dsp)
    target_compile_definitions(LibertyNexus PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0 PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
endif()
