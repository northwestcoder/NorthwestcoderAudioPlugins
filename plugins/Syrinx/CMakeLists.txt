juce_add_plugin(Syrinx
    COMPANY_NAME "NorthwestcoderAudioPlugins"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_PLUGIN_AFTER_BUILD_DEFAULT}
    PLUGIN_MANUFACTURER_CODE Tyal
    PLUGIN_CODE Syrx
    BUNDLE_ID "com.northwestcoderaudioplugins.syrinx"
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Syrinx"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(Syrinx
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/InputTracker.cpp
        Source/InputTracker.h
        Source/BirdLibrary.cpp
        Source/BirdLibrary.h
        Source/SyrinxEngine.cpp
        Source/SyrinxEngine.h
        Source/BirdSamplerEngine.cpp
        Source/BirdSamplerEngine.h
        Source/SpectralMorphEngine.cpp
        Source/SpectralMorphEngine.h)

target_compile_definitions(Syrinx
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Syrinx
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
