juce_add_plugin(ArpeggiatorInTheStyleOf
    VERSION 1.0.1
    COMPANY_NAME "NorthwestcoderAudioPlugins"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD_DEFAULT}
    PLUGIN_MANUFACTURER_CODE Tyal
    PLUGIN_CODE Arps
    BUNDLE_ID "com.northwestcoderaudioplugins.arpeggiatorinthestyleof"
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Arpeggiator in the Style of"
    AU_EXPORT_PREFIX ArpeggiatorInTheStyleOfAU
    AU_SANDBOX_SAFE TRUE
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(ArpeggiatorInTheStyleOf
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/ArtistStyles.h
        Source/StyleArpEngine.h
        Source/AuditionSynth.h)

target_compile_definitions(ArpeggiatorInTheStyleOf
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(ArpeggiatorInTheStyleOf
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
