# render_desktop: loads a built plugin binary and renders the reference conditions (see the .cpp).
juce_add_console_app(auxiox_render_desktop PRODUCT_NAME "auxiox_render_desktop" VERSION 0.1.0)
target_sources(auxiox_render_desktop PRIVATE render_desktop.cpp)
target_compile_definitions(auxiox_render_desktop PRIVATE
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_AU=1
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0)
target_link_libraries(auxiox_render_desktop
  PRIVATE
    juce::juce_audio_processors_headless
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
set_target_properties(auxiox_render_desktop PROPERTIES FOLDER "Tools")

# skin_snapshot: renders every page of a plugin's editor to PNG, offscreen, from the files on disk.
juce_add_console_app(auxiox_skin_snapshot PRODUCT_NAME "auxiox_skin_snapshot" VERSION 0.1.0)
target_sources(auxiox_skin_snapshot PRIVATE
  skin_snapshot.cpp
  "${AUXIOX_DESKTOP_DIR}/shell/CoreParameter.cpp"
  ${AUXIOX_SKIN_PLAYER_SOURCES})
target_include_directories(auxiox_skin_snapshot PRIVATE "${AUXIOX_DESKTOP_DIR}/shell")
target_compile_definitions(auxiox_skin_snapshot PRIVATE
  AUXIOX_SUITE_DIR="${AUXIOX_SUITE_DIR}"
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0)
foreach(P IN LISTS AUXIOX_PLUGINS)
  target_link_libraries(auxiox_skin_snapshot PRIVATE Auxiox::${P}Core)
  target_compile_definitions(auxiox_skin_snapshot PRIVATE AUXIOX_HAS_${P}=1)
endforeach()
target_link_libraries(auxiox_skin_snapshot
  PRIVATE
    juce::juce_audio_processors
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
set_target_properties(auxiox_skin_snapshot PROPERTIES FOLDER "Tools")
