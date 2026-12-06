cmake_minimum_required(VERSION 3.22)

project(KENEScratchGenerator VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Static MSVC runtime: end users need no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(KENE_BUILD_TESTS "Build the test and snapshot tools" ON)
set(KENE_JUCE_PATH "" CACHE PATH "Existing JUCE checkout. Empty = download JUCE.")

if(KENE_JUCE_PATH)
    add_subdirectory("${KENE_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.6
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(KeneScratchGenerator
    PRODUCT_NAME                "KENE Scratch Generator"
    COMPANY_NAME                "KENE Audio"
    BUNDLE_ID                   com.keneaudio.scratchgenerator
    PLUGIN_MANUFACTURER_CODE    Kene
    PLUGIN_CODE                 Ksg1
    FORMATS                     VST3
    VST3_CATEGORIES             Fx Generator
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE)

juce_add_binary_data(KeneAssets SOURCES
    Resources/Inter-Regular.otf
    Resources/Inter-Medium.otf)
set_target_properties(KeneAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(KeneScratchGenerator PRIVATE
    Source/AudioAnalyzer.cpp
    Source/AudioFileManager.cpp
    Source/ExportManager.cpp
    Source/KeneLookAndFeel.cpp
    Source/PluginEditor.cpp
    Source/PluginProcessor.cpp
    Source/PresetManager.cpp
    Source/ScratchEngine.cpp
    Source/WaveformDisplay.cpp)

target_include_directories(KeneScratchGenerator PUBLIC Source)

target_compile_definitions(KeneScratchGenerator PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

if(UNIX AND NOT APPLE)
    # Only needed for the Linux development build.
    target_compile_definitions(KeneScratchGenerator PUBLIC
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)
endif()

if(MSVC)
    target_compile_options(KeneScratchGenerator PUBLIC /utf-8)
endif()

target_link_libraries(KeneScratchGenerator
    PRIVATE
        KeneAssets
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(KENE_BUILD_TESTS)
    enable_testing()

    foreach(tool KeneTests KeneSnapshot)
        add_executable(${tool} Tests/${tool}.cpp)
        # The plugin's shared code already contains the compiled JUCE modules.
        target_link_libraries(${tool} PRIVATE KeneScratchGenerator KeneAssets)
        target_compile_definitions(${tool} PRIVATE
            $<TARGET_PROPERTY:KeneScratchGenerator,COMPILE_DEFINITIONS>)
        target_include_directories(${tool} PRIVATE
            $<TARGET_PROPERTY:KeneScratchGenerator,INCLUDE_DIRECTORIES>)
    endforeach()

    target_compile_definitions(KeneTests PRIVATE KENE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests/fixtures")
    add_test(NAME KeneTests COMMAND KeneTests)
endif()
