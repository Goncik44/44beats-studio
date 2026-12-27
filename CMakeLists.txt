cmake_minimum_required(VERSION 3.22)
project(Studio44beats VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8)
endif()

# The C++ runtime goes inside the program, so it starts on a computer with nothing extra installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Sources shared by the app and the tests. Later tasks append here.
set(ENGINE_SOURCES
    src/engine/BackgroundLoader.cpp
    src/browser/BrowserModel.cpp
    src/browser/LibraryScan.cpp
    src/browser/SoundLibrary.cpp
    src/engine/ChannelPlayer.cpp
    src/engine/Clock.cpp
    src/engine/DeviceKeeper.cpp
    src/engine/Engine.cpp
    src/model/ChannelList.cpp
    src/model/History.cpp
    src/model/Project.cpp
    src/model/ProjectActions.cpp
    src/model/WavExport.cpp
    src/plugins/Plugins.cpp
    src/remote/Mcp.cpp
    src/remote/McpServer.cpp
    src/engine/SampleLoader.cpp)
set(TEST_SOURCES
    tests/TestMain.cpp
    tests/BrowserTests.cpp
    tests/BrowserViewTests.cpp
    tests/ClockTests.cpp
    tests/DeviceTests.cpp
    tests/EngineTests.cpp
    tests/HistoryTests.cpp
    tests/InstrumentTests.cpp
    tests/EffectsTests.cpp
    tests/LoaderTests.cpp
    tests/McpTests.cpp
    tests/MixerTests.cpp
    tests/PianoRollTests.cpp
    tests/ProjectTests.cpp
    tests/PlaylistTests.cpp
    tests/PluginTests.cpp
    tests/RackTests.cpp
    tests/Snapshot.cpp)

juce_add_gui_app(Studio
    PRODUCT_NAME "44beats studio"
    COMPANY_NAME "44beats")
set(UI_SOURCES
    src/ui/BrowserView.cpp
    src/ui/DefaultKit.cpp
    src/ui/MainView.cpp
    src/ui/MixerView.cpp
    src/ui/PianoRollView.cpp
    src/ui/PluginWindows.cpp
    src/ui/PlaylistView.cpp
    src/ui/RackView.cpp)
target_sources(Studio PRIVATE src/Main.cpp ${UI_SOURCES} ${ENGINE_SOURCES})
target_include_directories(Studio PRIVATE src)
target_compile_definitions(Studio PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
target_link_libraries(Studio
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

juce_add_console_app(Tests)
target_sources(Tests PRIVATE ${TEST_SOURCES} ${UI_SOURCES} ${ENGINE_SOURCES})
target_include_directories(Tests PRIVATE src)
target_compile_definitions(Tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1
    "TEST_SYNTH_PATH=\"${CMAKE_BINARY_DIR}/TestSynth_artefacts/$<CONFIG>/VST3/44beats test synth.vst3\"")
target_link_libraries(Tests
    PRIVATE
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# A tiny instrument the tests load as a real VST3. Never installed anywhere.
juce_add_plugin(TestSynth
    PRODUCT_NAME "44beats test synth"
    COMPANY_NAME "44beats"
    PLUGIN_MANUFACTURER_CODE Ff44
    PLUGIN_CODE Tsyn
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth)
target_sources(TestSynth PRIVATE tests/testsynth/TestSynth.cpp)
target_compile_definitions(TestSynth PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TestSynth
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags)
add_dependencies(Tests TestSynth_VST3)
