# auxiox_add_desktop_plugin(<Name> VST3_CATEGORIES <cat>... [PARAM_VERSIONS "<first>,<hint>" ...])
#
# Builds Auxiox<Name>: the plugin's core inside the shared shell (shell/), as VST3, AU and a
# standalone app. Name, version and codes come from <Name>/plugin.json (auxiox_read_manifest).
#
# IDENTITY IS PERMANENT (decided 2026-12-05). DAW projects store these; changing
# one makes every saved set lose the plugin:
#   - manufacturer code AUXIOX_MANUFACTURER_CODE ("Axox") and plugin code = the MPC uid
#     (JUCE derives the VST3 class id and the AU subtype from the pair);
#   - bundle id com.auxiox.<name>; plugin name <Name> by Auxiox; bundle file "Auxiox <Name>";
#   - parameter ids = the MPC ids; PARAM_VERSIONS entries are appended, never edited.

set(AUXIOX_MANUFACTURER_CODE "Axox" CACHE INTERNAL "PERMANENT: the AU / VST3 manufacturer code")
set(AUXIOX_COMPANY "Auxiox")
set(AUXIOX_FORMATS VST3 AU Standalone CACHE STRING "Desktop formats to build")

# The skin player (shell/skin/), shared by the plugins and the snapshot tool, and the value font
# (Titillium Web, SIL OFL, from the kit) that the MPC draws its value labels in.
set(AUXIOX_SKIN_PLAYER_SOURCES
  "${AUXIOX_DESKTOP_DIR}/shell/skin/SkinResources.cpp"
  "${AUXIOX_DESKTOP_DIR}/shell/skin/SkinModel.cpp"
  "${AUXIOX_DESKTOP_DIR}/shell/skin/SkinView.cpp")
set(AUXIOX_SKIN_FONTS
  "${AUXIOX_SUITE_DIR}/AuxioxModules/ui/fonts/TitilliumWeb-Regular.ttf"
  "${AUXIOX_SUITE_DIR}/AuxioxModules/ui/fonts/TitilliumWeb-SemiBold.ttf")

function(auxiox_add_desktop_plugin NAME)
  cmake_parse_arguments(ARG "" "" "VST3_CATEGORIES;PARAM_VERSIONS" ${ARGN})
  if(NOT ARG_PARAM_VERSIONS)
    set(ARG_PARAM_VERSIONS "0,1")
  endif()
  set(target Auxiox${NAME})
  string(TOLOWER "${NAME}" lower)

  if(NOT AUXIOX_${NAME}_name STREQUAL NAME)
    message(FATAL_ERROR "Auxiox: ${NAME}/plugin.json says name \"${AUXIOX_${NAME}_name}\"")
  endif()
  if(NOT AUXIOX_${NAME}_manufacturer STREQUAL AUXIOX_COMPANY)
    message(FATAL_ERROR "Auxiox: ${NAME}/plugin.json says manufacturer \"${AUXIOX_${NAME}_manufacturer}\"")
  endif()

  juce_add_plugin(${target}
    PRODUCT_NAME "${AUXIOX_COMPANY} ${NAME}"
    PLUGIN_NAME "${NAME}"
    COMPANY_NAME "${AUXIOX_COMPANY}"
    COMPANY_WEBSITE "https://auxiox.com"
    DESCRIPTION "${AUXIOX_${NAME}_description}"
    VERSION ${AUXIOX_${NAME}_version}
    BUNDLE_ID com.auxiox.${lower}
    PLUGIN_MANUFACTURER_CODE ${AUXIOX_MANUFACTURER_CODE}
    PLUGIN_CODE ${AUXIOX_${NAME}_uid}
    FORMATS ${AUXIOX_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES ${ARG_VST3_CATEGORIES}
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

  set(AUX_PLUGIN_CLASS "${NAME}")
  string(REPLACE ";" " }, { " versions "${ARG_PARAM_VERSIONS}")
  set(AUX_PARAM_VERSIONS "{ ${versions} }")
  set(entry "${CMAKE_BINARY_DIR}/entries/${NAME}Entry.cpp")
  configure_file("${AUXIOX_DESKTOP_DIR}/shell/plugin_entry.cpp.in" "${entry}" @ONLY)

  target_sources(${target} PRIVATE
    "${entry}"
    "${AUXIOX_DESKTOP_DIR}/shell/AuxioxProcessor.cpp"
    "${AUXIOX_DESKTOP_DIR}/shell/CoreParameter.cpp"
    "${AUXIOX_DESKTOP_DIR}/shell/AuxioxEditor.cpp"
    ${AUXIOX_SKIN_PLAYER_SOURCES}
    "${AUXIOX_DESKTOP_DIR}/shell/skin/BinarySkinResources.cpp")
  target_include_directories(${target} PRIVATE "${AUXIOX_DESKTOP_DIR}/shell")

  # The editor's files, embedded: the MPC skin as generated (<Name>/skins), the desktop's page keys
  # (desktop/chrome/<Name>, make_skin.py --desktop-chrome) and the value font. Regenerating either
  # folder re-runs CMake (CONFIGURE_DEPENDS) and rebuilds the plugin with the new files.
  file(GLOB skin_files CONFIGURE_DEPENDS
    "${AUXIOX_SUITE_DIR}/${NAME}/skins/*.png"
    "${AUXIOX_SUITE_DIR}/${NAME}/skins/TUI.json"
    "${AUXIOX_DESKTOP_DIR}/chrome/${NAME}/*.png"
    "${AUXIOX_DESKTOP_DIR}/chrome/${NAME}/chrome.json")
  juce_add_binary_data(${target}Skin
    HEADER_NAME AuxioxSkinData.h
    NAMESPACE AuxioxSkinData
    SOURCES ${skin_files} ${AUXIOX_SKIN_FONTS})
  set_target_properties(${target}Skin PROPERTIES POSITION_INDEPENDENT_CODE ON FOLDER "Skins")
  target_link_libraries(${target} PRIVATE ${target}Skin)
  target_compile_definitions(${target} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(${target}
    PRIVATE
      juce::juce_audio_utils
      Auxiox::${NAME}Core
    PUBLIC
      juce::juce_recommended_config_flags
      juce::juce_recommended_warning_flags)
  set_target_properties(${target} PROPERTIES FOLDER "Plugins")

  # Seal every bundle with an ad-hoc signature (the linker only signs the binary inside). Enough
  # for Macs we copy to ourselves; public downloads need a Developer ID signature and notarisation.
  # Runs after JUCE's own post-build steps (the VST3 moduleinfo.json), so they are sealed too.
  if(APPLE)
    foreach(fmt IN ITEMS VST3 AU Standalone)
      if(TARGET ${target}_${fmt})
        add_custom_command(TARGET ${target}_${fmt} POST_BUILD
          COMMAND codesign --force --sign - --timestamp=none "$<TARGET_BUNDLE_DIR:${target}_${fmt}>"
          VERBATIM)
      endif()
    endforeach()
  endif()
endfunction()
