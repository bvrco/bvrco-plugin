# VST3 everywhere; AU only exists on macOS.
set(BVRCO_FORMATS VST3)
if(APPLE)
    list(APPEND BVRCO_FORMATS AU)
endif()

juce_add_plugin(bvrco_fx_plugin
    PRODUCT_NAME "bvrco FX"
    COMPANY_NAME "bvrco"
    BUNDLE_ID "com.bvrco.fx"
    PLUGIN_MANUFACTURER_CODE Bvrc
    PLUGIN_CODE BvFx
    FORMATS ${BVRCO_FORMATS}
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${BVRCO_COPY_AFTER_BUILD}
    VERSION ${PROJECT_VERSION})

target_sources(bvrco_fx_plugin PRIVATE
    ${BVRCO_DSP_SOURCES}
    PluginProcessor.cpp
    PluginEditor.cpp
    PresetManager.cpp
    ../UI/LookAndFeel.cpp
    ../UI/ModulePanel.cpp
    ../UI/SequencerView.cpp
    ../UI/ModulationPanel.cpp
    ../UI/Meters.cpp)

target_include_directories(bvrco_fx_plugin PRIVATE ${BVRCO_SOURCE_DIR})

target_compile_definitions(bvrco_fx_plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(bvrco_fx_plugin
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)
