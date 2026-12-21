juce_add_plugin(SunoStemPolish
    COMPANY_NAME "AetherAudio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Aeth
    PLUGIN_CODE Sspl
    FORMATS VST3 Standalone
    PRODUCT_NAME "SunoStemPolish"
)

juce_generate_juce_header(SunoStemPolish)

target_sources(SunoStemPolish PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(SunoStemPolish PRIVATE
    Source
    ${CMAKE_SOURCE_DIR}/shared/dsp
)

target_compile_definitions(SunoStemPolish PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(SunoStemPolish
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
