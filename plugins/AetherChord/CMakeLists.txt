juce_add_plugin(AetherChord
    COMPANY_NAME "AetherAudio"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Aeth
    PLUGIN_CODE Achd
    FORMATS VST3 Standalone
    PRODUCT_NAME "AetherChord"
)

juce_generate_juce_header(AetherChord)

target_sources(AetherChord PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(AetherChord PRIVATE
    Source
    ${CMAKE_SOURCE_DIR}/shared/dsp
)

target_compile_definitions(AetherChord PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(AetherChord
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
