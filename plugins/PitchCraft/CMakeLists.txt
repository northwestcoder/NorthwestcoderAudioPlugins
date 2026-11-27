juce_add_plugin(PitchCraft
    COMPANY_NAME "NorthwestcoderAudioPlugins"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD_DEFAULT}
    PLUGIN_MANUFACTURER_CODE Tyal
    PLUGIN_CODE Pcrf
    BUNDLE_ID "com.northwestcoderaudioplugins.pitchcraft"
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "PitchCraft"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(PitchCraft
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/PitchGridComponent.cpp
        Source/PitchGridComponent.h
        Source/MusicalScale.h
        Source/NoteModel.h
        Source/AudioAnalyzer.h
        Source/PhaseVocoderEngine.h)

target_compile_definitions(PitchCraft
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PitchCraft
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
