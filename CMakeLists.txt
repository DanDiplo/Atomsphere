cmake_minimum_required(VERSION 3.24)
project(Atomsphere VERSION 0.2.0 LANGUAGES C CXX)

add_library(atomsphere_core STATIC
    src/core/CaptureHistory.cpp
    src/core/Conductor.cpp
    src/core/DrumTemplate.cpp
    src/core/Ensemble.cpp
    src/core/Motion.cpp
    src/core/GrooveEngine.cpp
    src/core/Harmony.cpp
    src/core/MusicalDirector.cpp
    src/core/MidiFile.cpp)
target_include_directories(atomsphere_core PUBLIC src)
target_compile_features(atomsphere_core PUBLIC cxx_std_20)
set_target_properties(atomsphere_core PROPERTIES CXX_EXTENSIONS OFF)

add_executable(atomsphere_cli src/cli/Main.cpp)
target_link_libraries(atomsphere_cli PRIVATE atomsphere_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(atomsphere_core_tests tests/unit/HarmonyTests.cpp)
    target_link_libraries(atomsphere_core_tests PRIVATE atomsphere_core)
    add_test(NAME atomsphere_core_tests COMMAND atomsphere_core_tests)
    add_executable(atomsphere_ensemble_tests tests/unit/EnsembleTests.cpp)
    target_link_libraries(atomsphere_ensemble_tests PRIVATE atomsphere_core)
    add_test(NAME atomsphere_ensemble_tests COMMAND atomsphere_ensemble_tests)
    add_executable(atomsphere_performance_tests tests/unit/PerformanceTests.cpp)
    target_link_libraries(atomsphere_performance_tests PRIVATE atomsphere_core)
    add_test(NAME atomsphere_performance_tests COMMAND atomsphere_performance_tests)
    add_executable(atomsphere_conductor_tests tests/unit/ConductorTests.cpp)
    target_link_libraries(atomsphere_conductor_tests PRIVATE atomsphere_core)
    add_test(NAME atomsphere_conductor_tests COMMAND atomsphere_conductor_tests)
endif()

option(ATOMSPHERE_BUILD_VST3 "Build the JUCE VST3 plug-in" ON)
if(NOT ATOMSPHERE_BUILD_VST3)
    return()
endif()

set_target_properties(atomsphere_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
include(FetchContent)
set(ATOMSPHERE_JUCE_ARCHIVE
    "https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/9.0.7"
    CACHE STRING "JUCE 9.0.7 archive URL or local archive path")
FetchContent_Declare(JUCE
    URL "${ATOMSPHERE_JUCE_ARCHIVE}"
    URL_HASH SHA256=3c05d36036cd218d4102183e202175a73560b97b083ae3b31a39e02ea012d4d9
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Atomsphere
    COMPANY_NAME "Diplo Audio"
    BUNDLE_ID uk.co.diploaudio.atomsphere
    PLUGIN_MANUFACTURER_CODE DplA
    PLUGIN_CODE AtmS
    PRODUCT_NAME "Atomsphere"
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Instrument Generator
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(AtomsphereFonts SOURCES assets/fonts/Inter.ttf assets/fonts/SpaceGrotesk.ttf)
add_custom_command(TARGET Atomsphere_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Atomsphere_VST3>/../Resources/Fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/Inter-OFL.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/SpaceGrotesk-OFL.txt"
        "$<TARGET_FILE_DIR:Atomsphere_VST3>/../Resources/Fonts"
    VERBATIM)
target_sources(Atomsphere PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/ConductorPanel.cpp
    src/plugin/ConductorState.cpp
    src/plugin/OrbitalEditor.cpp
    src/plugin/UniverseBrowser.cpp
    src/plugin/PerformanceView.cpp
    src/plugin/AtomsphereLookAndFeel.cpp)
target_compile_features(Atomsphere PRIVATE cxx_std_20)
target_compile_definitions(Atomsphere PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Atomsphere PRIVATE
    atomsphere_core
    AtomsphereFonts
    juce::juce_audio_processors
    juce::juce_recommended_config_flags)

if(BUILD_TESTING)
    add_executable(atomsphere_editor_tests tests/unit/EditorTests.cpp)
    target_compile_features(atomsphere_editor_tests PRIVATE cxx_std_20)
    target_include_directories(atomsphere_editor_tests PRIVATE $<TARGET_PROPERTY:Atomsphere,INCLUDE_DIRECTORIES>)
    target_compile_definitions(atomsphere_editor_tests PRIVATE $<TARGET_PROPERTY:Atomsphere,COMPILE_DEFINITIONS>)
    target_link_libraries(atomsphere_editor_tests PRIVATE Atomsphere juce::juce_recommended_config_flags)
    add_test(NAME atomsphere_editor_tests COMMAND atomsphere_editor_tests)
endif()
