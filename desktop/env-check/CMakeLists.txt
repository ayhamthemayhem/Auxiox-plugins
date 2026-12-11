# The toolchain check: a pass-through JUCE plugin that also links one plugin core. A clean build
# proves JUCE, VST3 / AU / Standalone packaging, the universal binary and the core libraries work
# together on this machine (the VST3 build step loads the finished binary to write its
# moduleinfo.json). It is never installed and its codes are throwaway, not the suite's identities.
list(GET AUXIOX_PLUGINS 0 AUXIOX_ENV_CORE)

juce_add_plugin(AuxioxEnvCheck
  COMPANY_NAME "Auxiox"
  PRODUCT_NAME "Auxiox Env Check"
  VERSION 0.0.1
  BUNDLE_ID com.auxiox.desktop.envcheck
  PLUGIN_MANUFACTURER_CODE Axdv
  PLUGIN_CODE Xenv
  FORMATS VST3 AU Standalone
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  VST3_CATEGORIES Fx
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AuxioxEnvCheck PRIVATE EnvCheck.cpp)
target_compile_definitions(AuxioxEnvCheck PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  AUXIOX_ENV_CORE=create${AUXIOX_ENV_CORE}Core)
target_link_libraries(AuxioxEnvCheck
  PRIVATE
    juce::juce_audio_utils
    Auxiox::${AUXIOX_ENV_CORE}Core
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
