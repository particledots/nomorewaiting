# The No More Waiting plugin wrapper: what Logic sees (AU, and VST3), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved projects'
# plugins by them). Plugin code Nmwt is used by no other particledots plugin (checked against every public repo, 2026-12-26).
# PRODUCT_NAME is the file name (NoMoreWaiting.component / .vst3); PLUGIN_NAME is the name Logic shows.

juce_add_plugin(NoMoreWaiting
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.nomorewaiting
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Nmwt
    FORMATS                     AU VST3
    PRODUCT_NAME                "NoMoreWaiting"
    PLUGIN_NAME                 "No More Waiting"
    DESCRIPTION                 "Three delay chips that feed one another in a ring (inspired by the Nonlinearcircuits Delay No More 3; not affiliated)"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Delay
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(NoMoreWaiting PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(NoMoreWaiting PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(NoMoreWaiting
    PRIVATE
        nomorewaiting_engine
        NoMoreWaitingFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
