cmake_minimum_required (VERSION 3.22)
project (Azoth VERSION 1.2.0 LANGUAGES C CXX)
set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if (DEFINED JUCE_DIR_LOCAL)
    add_subdirectory (${JUCE_DIR_LOCAL} juce)
else()
    include (FetchContent)
    FetchContent_Declare (juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW ON)
    FetchContent_MakeAvailable (juce)
endif()

juce_add_plugin (Azoth
    PRODUCT_NAME "Azoth"
    COMPANY_NAME "Muircat"
    PLUGIN_MANUFACTURER_CODE Muir
    PLUGIN_CODE Azth
    BUNDLE_ID com.muircat.azoth
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx "Pitch Shift"
    IS_SYNTH FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header (Azoth)

file (GLOB AZOTH_ART CONFIGURE_DEPENDS art/*)
juce_add_binary_data (AzothArt HEADER_NAME AzothArt.h NAMESPACE Art SOURCES ${AZOTH_ART})

target_sources (Azoth PRIVATE src/Engine.cpp src/Processor.cpp src/Editor.cpp src/Look.cpp)
if (MSVC)
    set_source_files_properties (src/Engine.cpp PROPERTIES COMPILE_OPTIONS "/O2;/fp:fast")
else()
    set_source_files_properties (src/Engine.cpp PROPERTIES COMPILE_OPTIONS "-O3")
endif()
target_compile_definitions (Azoth PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries (Azoth
    PRIVATE AzothArt juce::juce_audio_utils juce::juce_audio_formats juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Trismigistus: the live version
juce_add_plugin (Trismigistus
    PRODUCT_NAME "Trismigistus"
    COMPANY_NAME "Muircat"
    PLUGIN_MANUFACTURER_CODE Muir
    PLUGIN_CODE Tris
    BUNDLE_ID com.muircat.trismigistus
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx "Pitch Shift"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header (Trismigistus)
target_sources (Trismigistus PRIVATE src/live/Tuner.cpp src/live/LiveProcessor.cpp src/live/LiveEditor.cpp src/Look.cpp)
target_include_directories (Trismigistus PRIVATE src)
if (MSVC)
    set_source_files_properties (src/live/Tuner.cpp PROPERTIES COMPILE_OPTIONS "/O2")
else()
    set_source_files_properties (src/live/Tuner.cpp PROPERTIES COMPILE_OPTIONS "-O3")
endif()
target_compile_definitions (Trismigistus PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries (Trismigistus
    PRIVATE AzothArt juce::juce_audio_utils juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option (AZOTH_TESTS "Build the mock host" OFF)
if (AZOTH_TESTS)
    foreach (pair "AzothHost;Azoth;host" "LiveHost;Trismigistus;live_host")
        list (GET pair 0 app)
        list (GET pair 1 plugin)
        list (GET pair 2 source)
        juce_add_console_app (${app} PRODUCT_NAME "${app}")
        juce_generate_juce_header (${app})
        target_sources (${app} PRIVATE tests/${source}.cpp)
        target_compile_definitions (${app} PRIVATE JucePlugin_VersionString="test" $<TARGET_PROPERTY:${plugin},COMPILE_DEFINITIONS>)
        target_include_directories (${app} PRIVATE src $<TARGET_PROPERTY:${plugin},INCLUDE_DIRECTORIES>)
        target_link_libraries (${app} PRIVATE ${plugin})
    endforeach()
endif()
