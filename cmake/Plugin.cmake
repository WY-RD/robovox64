# ROBOVOX-64 Phase 2: JUCE VST3 / AU / Standalone plugin and the headless UI snapshot tool.
# Included from the top-level CMakeLists.txt when ROBOVOX_BUILD_PLUGIN=ON.

add_subdirectory(${ROBOVOX_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)

set(ROBOVOX_PLUGIN_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/PluginEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/RobovoxLookAndFeel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/UserPresetManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/SongProfilerClient.cpp)

set(ROBOVOX_JUCE_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    ROBOVOX_VERSION_STRING="${PROJECT_VERSION}")

# Project warnings apply to our sources only; JUCE module sources get JUCE's own flags.
set_source_files_properties(${ROBOVOX_PLUGIN_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/UiSnapshotMain.cpp
    PROPERTIES COMPILE_OPTIONS "${ROBOVOX_WARNINGS}")

set(ROBOVOX_PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(PREPEND ROBOVOX_PLUGIN_FORMATS AU)
endif()

juce_add_plugin(Robovox64
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Jarvis Lab"
    PLUGIN_NAME "ROBOVOX-64"
    PRODUCT_NAME "ROBOVOX-64"
    DESCRIPTION "Voice-input robot vocoder"
    BUNDLE_ID com.jarvislab.robovox64
    FORMATS ${ROBOVOX_PLUGIN_FORMATS}
    PLUGIN_MANUFACTURER_CODE Jrvs
    PLUGIN_CODE Rv64
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    AU_SANDBOX_SAFE TRUE
    VST3_CATEGORIES Fx
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "ROBOVOX-64 processes your voice from the audio input."
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Robovox64 PRIVATE ${ROBOVOX_PLUGIN_SOURCES})
target_compile_definitions(Robovox64 PUBLIC ${ROBOVOX_JUCE_DEFINITIONS})
target_link_libraries(Robovox64
    PRIVATE
        robovox_dsp
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless editor snapshot: renders the editor after feeding the voice fixture through the processor.
juce_add_console_app(robovox_ui_snapshot PRODUCT_NAME "robovox_ui_snapshot")
target_sources(robovox_ui_snapshot PRIVATE
    ${ROBOVOX_PLUGIN_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin/UiSnapshotMain.cpp)
target_compile_definitions(robovox_ui_snapshot PRIVATE ${ROBOVOX_JUCE_DEFINITIONS})
target_link_libraries(robovox_ui_snapshot
    PRIVATE
        robovox_dsp
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Host-free plugin-layer tests (bus layouts, state, MIDI slicing, oversized blocks).
juce_add_console_app(robovox_plugin_tests PRODUCT_NAME "robovox_plugin_tests")
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/tests/test_plugin.cpp
    PROPERTIES COMPILE_OPTIONS "${ROBOVOX_WARNINGS}")
target_sources(robovox_plugin_tests PRIVATE
    ${ROBOVOX_PLUGIN_SOURCES}
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_plugin.cpp)
target_include_directories(robovox_plugin_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/plugin)
target_compile_definitions(robovox_plugin_tests PRIVATE ${ROBOVOX_JUCE_DEFINITIONS})
target_link_libraries(robovox_plugin_tests
    PRIVATE
        robovox_dsp
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

add_test(NAME plugin_layer COMMAND robovox_plugin_tests)
add_test(NAME plugin_ui_snapshot COMMAND robovox_ui_snapshot
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/voice.wav ${CMAKE_BINARY_DIR}/ui_snapshot_test)

# End-to-end host: loads the built plugin BINARY (VST3 bundle / registered AU) like a DAW would.
# It deliberately does not link robovox_dsp or the plugin sources. Driven by tests/run_e2e.sh.
juce_add_console_app(robovox_e2e_host PRODUCT_NAME "robovox_e2e_host")
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e_host_main.cpp
    PROPERTIES COMPILE_OPTIONS "${ROBOVOX_WARNINGS}")
target_sources(robovox_e2e_host PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e_host_main.cpp)
target_compile_definitions(robovox_e2e_host PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(robovox_e2e_host
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
if(APPLE)
    target_link_libraries(robovox_e2e_host PRIVATE "-framework CoreAudioKit")  # AU hosting references AUGenericView
endif()
if(MSVC)
    target_link_options(robovox_ui_snapshot PRIVATE /STACK:8388608)
    target_link_options(robovox_plugin_tests PRIVATE /STACK:8388608)
    target_link_options(robovox_e2e_host PRIVATE /STACK:8388608)
endif()
add_dependencies(robovox_e2e_host Robovox64_VST3)
