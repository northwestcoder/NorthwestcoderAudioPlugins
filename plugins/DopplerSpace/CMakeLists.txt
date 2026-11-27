juce_add_plugin(DopplerSpace
    COMPANY_NAME "NorthwestcoderAudioPlugins"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD_DEFAULT}
    PLUGIN_MANUFACTURER_CODE Tyal
    PLUGIN_CODE Dplr
    BUNDLE_ID "com.northwestcoderaudioplugins.dopplerspace"
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "DopplerSpace"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(DopplerSpace
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h)

target_compile_definitions(DopplerSpace
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DopplerSpace
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
