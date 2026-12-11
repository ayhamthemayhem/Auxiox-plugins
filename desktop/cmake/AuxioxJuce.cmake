# JUCE, pinned. Bump AUXIOX_JUCE_TAG deliberately, in its own change, and re-run the desktop tests
# and the null tests: the framework sits between the host and the sound.
#
# Licence: JUCE 9 modules are AGPLv3 or the commercial JUCE 9 EULA. The suite ships free downloads
# under AGPLv3, which means the desktop builds' complete source (this folder, the plugin classes and
# AuxioxModules, all MIT and AGPL-compatible) is published with each release.
#
# Offline or with a local checkout: -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)

set(AUXIOX_JUCE_TAG "9.0.6" CACHE STRING "JUCE release tag")   # 9.0.6 = commit 654bdbc7a9db, released 2026-11-19

FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        ${AUXIOX_JUCE_TAG}
  GIT_SHALLOW    TRUE
  GIT_PROGRESS   TRUE
  SYSTEM)
FetchContent_MakeAvailable(JUCE)
