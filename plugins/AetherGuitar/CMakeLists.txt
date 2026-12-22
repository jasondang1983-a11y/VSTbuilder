juce_add_plugin(AetherGuitar
    COMPANY_NAME "AetherAudio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Aeth
    PLUGIN_CODE Agtr
    FORMATS VST3 Standalone
    PRODUCT_NAME "AetherGuitar"
)

juce_generate_juce_header(AetherGuitar)

target_sources(AetherGuitar PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(AetherGuitar PRIVATE
    Source
    ${CMAKE_SOURCE_DIR}/shared/dsp
)

target_compile_definitions(AetherGuitar PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(AetherGuitar
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
