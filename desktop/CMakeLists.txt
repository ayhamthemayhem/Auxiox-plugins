# Auxiox desktop: the suite's plugins as VST3 / AU / Standalone for macOS, prepared for Windows.
#
# Nothing here re-implements the sound. Each plugin's MPC class (<Name>/src/<Name>.cpp) and the
# shared engines (AuxioxModules/) are compiled unchanged into a "core" library per plugin, with the
# same compiler flags as the MPC build, and the desktop shell (JUCE) wraps that core. Change an
# engine and both the MPC build and the desktop build pick it up; the null test against the MPC
# reference renders proves they still sound the same. See ../docs/porting.md.
#
#   cmake --preset mac                    # configure (fetches JUCE once into desktop/.deps/)
#   cmake --build --preset mac-release    # build
#   ctest --preset mac                    # run the desktop tests
cmake_minimum_required(VERSION 3.25)

# macOS defaults (the presets set them too): one universal binary for Apple Silicon and Intel Macs.
if(CMAKE_HOST_APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures of the macOS build")
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest macOS the plugins run on (Xcode 27 builds nothing older)")
endif()

project(AuxioxDesktop LANGUAGES C CXX)

# ---- Where things are -------------------------------------------------------------------------
set(AUXIOX_DESKTOP_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
get_filename_component(AUXIOX_SUITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)   # plugins/
get_filename_component(AUXIOX_SDK_DIR "${AUXIOX_SUITE_DIR}/.." ABSOLUTE)             # the SDK checkout
set(AUXIOX_SDK_FRAMEWORK "${AUXIOX_SDK_DIR}/framework")
if(NOT EXISTS "${AUXIOX_SDK_FRAMEWORK}/mpc_plugin.h")
  message(FATAL_ERROR "MPC Plugin SDK framework not found at ${AUXIOX_SDK_FRAMEWORK}. "
                      "This folder must sit at <SDK>/plugins/desktop.")
endif()

# ---- Options ----------------------------------------------------------------------------------
set(AUXIOX_PLUGINS "Adept;Athanor;Azoth;Calcinator" CACHE STRING "Suite plugins to build")
option(AUXIOX_WITH_JUCE "Fetch JUCE and build the desktop plugin shells" ON)
option(AUXIOX_BUILD_TESTS "Build the desktop tests (ctest)" ON)
option(AUXIOX_BUILD_ENV_CHECK "Build the toolchain check plugin (pass-through, never installed)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AuxioxCore)

# ---- The sound: one core library per plugin ---------------------------------------------------
foreach(P IN LISTS AUXIOX_PLUGINS)
  auxiox_read_manifest(${P})
  auxiox_add_core(${P})
  message(STATUS "Auxiox: ${P} ${AUXIOX_${P}_version} (uid ${AUXIOX_${P}_uid}, ${AUXIOX_${P}_kind})")
endforeach()

# ---- The desktop shells -----------------------------------------------------------------------
# VST3 categories per plugin (what a DAW's browser files them under).
set(AUXIOX_VST3_CATEGORIES_Adept      Fx EQ Dynamics Mastering)
set(AUXIOX_VST3_CATEGORIES_Athanor    Fx Delay Reverb Spatial)
set(AUXIOX_VST3_CATEGORIES_Azoth      Fx Dynamics Distortion)
set(AUXIOX_VST3_CATEGORIES_Calcinator Fx Distortion)

if(AUXIOX_WITH_JUCE)
  include(AuxioxJuce)
  include(AuxioxDesktopPlugin)
  foreach(P IN LISTS AUXIOX_PLUGINS)
    auxiox_add_desktop_plugin(${P} VST3_CATEGORIES ${AUXIOX_VST3_CATEGORIES_${P}})
  endforeach()
  add_subdirectory(tools)
  if(AUXIOX_BUILD_ENV_CHECK)
    add_subdirectory(env-check)
  endif()
endif()

# ---- Tests ------------------------------------------------------------------------------------
if(AUXIOX_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
  if(AUXIOX_WITH_JUCE AND "VST3" IN_LIST AUXIOX_FORMATS)
    # The sound proof: each built VST3 against the MPC reference renders, at blocks of 128 (the
    # reference's), 64 and 512 (block-size independence). Skipped until render_all.sh has run.
    foreach(P IN LISTS AUXIOX_PLUGINS)
      add_test(NAME null_${P}
        COMMAND sh "${AUXIOX_DESKTOP_DIR}/tools/null_test.sh"
                $<TARGET_FILE:auxiox_render_desktop>
                $<TARGET_BUNDLE_DIR:Auxiox${P}_VST3>
                ${P}
                "${CMAKE_BINARY_DIR}/renders/$<CONFIG>/${P}"
                128 64 512)
      set_tests_properties(null_${P} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
  endif()
  if(AUXIOX_WITH_JUCE)
    # The editor: every page drawn offscreen (PNG files in build/<preset>/snapshots/), then every visible
    # knob, key, segment and page key driven with mouse events and checked against its parameter.
    foreach(P IN LISTS AUXIOX_PLUGINS)
      add_test(NAME skin_${P}
        COMMAND $<TARGET_FILE:auxiox_skin_snapshot> ${P} "${CMAKE_BINARY_DIR}/snapshots/${P}" --selftest)
    endforeach()
  endif()
endif()
