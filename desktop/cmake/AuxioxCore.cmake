# The sound side of the desktop build.
#
# auxiox_read_manifest(<Name>)
#   Reads <Name>/plugin.json and sets AUXIOX_<Name>_<key> for name, manufacturer, version, uid,
#   kind, shortName and description. plugin.json stays the one place the version and identity live; the desktop
#   build re-configures when it changes.
#
# auxiox_add_core(<Name>)
#   Builds <Name>Core (alias Auxiox::<Name>Core): a static library holding the plugin's MPC class,
#   compiled unchanged without its VST2 entry point, plus a factory
#   auxiox::desktop::create<Name>Core() (core/plugin_core.h). The engines are included through the
#   plugin's own #includes, so the compiler's dependency tracking rebuilds the core whenever any
#   AuxioxModules header changes.

# Flags that decide the sound. They match the MPC build (tools/build.py) and the reference renders
# (tools/reference/render_all.sh): C++17, -O2, no fast-math. Do not add -ffast-math, /fp:fast or
# -ffp-contract=fast here: they move the null test off -90 dBFS. Debug keeps the compiler's -O0;
# -O0 against -O2 still nulls below -110 dBFS (docs/sound-reference.md).
if(MSVC)   # also clang-cl, the Windows compiler this build is prepared for
  set(AUXIOX_SOUND_FLAGS "$<$<NOT:$<CONFIG:Debug>>:/O2>" /fp:precise)
else()
  set(AUXIOX_SOUND_FLAGS "$<$<NOT:$<CONFIG:Debug>>:-O2>" -fno-fast-math)
endif()

function(auxiox_read_manifest NAME)
  set(path "${AUXIOX_SUITE_DIR}/${NAME}/plugin.json")
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "Auxiox: ${path} not found")
  endif()
  file(READ "${path}" json)
  foreach(key IN ITEMS name manufacturer version uid kind shortName description)
    string(JSON value ERROR_VARIABLE err GET "${json}" ${key})
    if(err)
      set(value "")
    endif()
    set(AUXIOX_${NAME}_${key} "${value}" PARENT_SCOPE)
  endforeach()
  set_property(DIRECTORY "${AUXIOX_DESKTOP_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
endfunction()

function(auxiox_add_core NAME)
  set(AUX_PLUGIN_SRC "${AUXIOX_SUITE_DIR}/${NAME}/src/${NAME}.cpp")
  set(AUX_PLUGIN_CLASS "${NAME}")
  if(NOT EXISTS "${AUX_PLUGIN_SRC}")
    message(FATAL_ERROR "Auxiox: ${AUX_PLUGIN_SRC} not found")
  endif()
  set(generated "${CMAKE_BINARY_DIR}/cores/${NAME}Core.cpp")
  configure_file("${AUXIOX_DESKTOP_DIR}/core/plugin_core.cpp.in" "${generated}" @ONLY)

  add_library(${NAME}Core STATIC "${generated}" "${AUXIOX_DESKTOP_DIR}/core/plugin_core.h")
  add_library(Auxiox::${NAME}Core ALIAS ${NAME}Core)
  # The SDK framework is inMusic's code: SYSTEM keeps the desktop shell's strict warnings off it.
  target_include_directories(${NAME}Core SYSTEM PUBLIC "${AUXIOX_SDK_FRAMEWORK}")
  target_include_directories(${NAME}Core PUBLIC "${AUXIOX_DESKTOP_DIR}/core")
  target_compile_features(${NAME}Core PUBLIC cxx_std_17)
  target_compile_options(${NAME}Core PRIVATE ${AUXIOX_SOUND_FLAGS})
  set_target_properties(${NAME}Core PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
    # Hidden symbols: two Auxiox plugins loaded in one DAW must never share engine code by accident.
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    FOLDER "Cores")
endfunction()
