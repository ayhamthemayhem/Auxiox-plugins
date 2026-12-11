# Auxiox desktop

The suite's plugins for desktop DAWs: VST3, AU and a standalone app, built with JUCE. macOS now (one universal binary for Apple Silicon and Intel, macOS 12 or later); Windows is prepared and comes later.

**The rule: the sound is never written here.** Each plugin's MPC class (`../<Name>/src/<Name>.cpp`) and the shared engines (`../AuxioxModules/`) are compiled unchanged into one core library per plugin, with the MPC build's flags (C++17, `-O2`, no fast-math). The desktop shell only wraps that core. Change an engine, rebuild, and the MPC and desktop versions change together; the null test against the MPC reference renders ([../docs/sound-reference.md](../docs/sound-reference.md)) proves they still match.

## Build

Needs Xcode (27 or later), CMake 3.25+ and Ninja (`brew install cmake ninja`). From this folder:

```sh
cmake --preset mac                    # configure; the first run fetches JUCE (pinned) into .deps/
cmake --build --preset mac-release    # build everything
ctest --preset mac                    # desktop tests, arm64 and (under Rosetta) x86_64
```

Outputs land in `build/mac/Auxiox<Name>_artefacts/Release/` (`VST3/`, `AU/`, `Standalone/`), ad-hoc signed. Nothing is installed by the build (`COPY_PLUGIN_AFTER_BUILD` is off).

The editor shows the plugin's MPC skin, embedded in the binary, with the kit's page keys under it: drag a knob (Shift: fine, Cmd- or Alt-click: default, the wheel works too), click a key or segment, double-click a knob to type a value or a list knob to pick from its choices, press a page key twice for its next page, right-click for a control's default and the window size.

`ctest` runs `core_check` (every core under desktop conditions), `skin_<Name>` (the editor, above) and `null_<Name>`: each built VST3 renders the reference input at blocks of 128, 64 and 512 and must null against the MPC reference renders. Those tests are skipped until `../tools/reference/render_all.sh` has rendered the references on this machine (the WAVs are not committed).

## Install on the studio Mac

Only when the user asks for it (`../AGENTS.md`):

```sh
python3 tools/deploy.py --host <mac> list                         # what is installed there
python3 tools/deploy.py --host <mac> install --dry-run            # what an install would copy
python3 tools/deploy.py --host <mac> install Adept                # VST3 + AU into the user's Plug-Ins folders, auval
python3 tools/deploy.py --host <mac> verify                       # installed versions and signatures
python3 tools/deploy.py --host <mac> remove Adept
```

Needs SSH key login to that Mac. Apple's `auval` sees third-party Audio Units only in the logged-in desktop session, not over SSH, so `install` and `verify` print the `auval` commands to run in Terminal on that Mac. Then rescan in Live (Settings → Plug-Ins), or restart Live if a changed plug-in was open.

## Layout

| Path | What |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | The build. Presets `mac` (universal, Ninja Multi-Config) and `windows` (clang-cl, prepared, not yet built) |
| `cmake/AuxioxCore.cmake` | `auxiox_read_manifest(<Name>)` (version and identity from `plugin.json`) and `auxiox_add_core(<Name>)` (the sound library and its flags) |
| `cmake/AuxioxJuce.cmake` | JUCE, pinned to a release tag |
| `cmake/AuxioxDesktopPlugin.cmake` | `auxiox_add_desktop_plugin(<Name>)`: the VST3 / AU / Standalone target, its **permanent identities**, and the bundle signing |
| `core/` | `plugin_core.h` (one factory per plugin: `auxiox::desktop::create<Name>Core()`) and the template each core is generated from |
| `shell/` | The desktop shell shared by every plugin: `AuxioxProcessor` (gives the core a stand-in VST2 host so audio runs through the MPC's own `internalProcess`; programs, the "MPCP" state, latency, bypass, play head) and `CoreParameter` (the core's parameters as DAW parameters, the MPC's mapping and value text) |
| `shell/AuxioxEditor.*`, `shell/skin/` | The editor: a player for the MPC skin (`SkinModel` reads `TUI.json` and `chrome.json`, `SkinView` draws a page as the MPC does and turns the mouse into parameter changes, `ParameterBridge` routes every edit through the DAW). Sizes that keep the art's pixels whole (on a 2x display 50 to 200 %), kept for all Auxiox plugins in `~/Library/Application Support/Auxiox/Desktop.settings` |
| `chrome/<Name>/` | Generated, do not edit: the page-key bar under the page (`keybar.png`, `key_<i>_on/off.png`, `dot_*.png`, `chrome.json`), drawn by the kit in the plugin's family. Regenerate with `python3 <Name>/ui/make_skin.py --desktop-chrome desktop/chrome/<Name>` (from the suite folder) whenever a plugin's keys or pages change |
| `tests/core_check.cpp` | Runs every core as a desktop host does: 44.1 to 96 kHz, blocks of 1 to 512 frames, every program, random parameter moves, the MPC state chunk round trip, CPU |
| `tools/skin_snapshot.cpp` | Draws every page of a plugin's editor to PNG offscreen (after running the core over a drum loop, so meters and windows are live), and with `--selftest` drives every visible knob, key, segment and page key with the mouse (ctest `skin_<Name>`; snapshots in `build/mac/snapshots/<Name>/`) |
| `tools/render_desktop.cpp`, `tools/null_test.sh` | Loads a built plug-in binary like a DAW, renders the reference conditions, null-tests the result (also checks the name and a state round trip through the binary) |
| `tools/deploy.py` | Installs, lists and removes the plug-ins on the studio Mac over SSH |
| `tools/screenshots.sh` | Screenshots of every page of every plugin into `screenshots/<Name>/`: `NN-<page>.png` (1280 × 696), `NN-<page>@2x.png` and `overview.png`. Generated; rerun after a skin or editor change |
| `env-check/` | A pass-through JUCE plugin that proves the toolchain (`-DAUXIOX_BUILD_ENV_CHECK=ON`). Never installed; its codes are throwaway |

## Rules

- Never copy or edit DSP here. Sound changes go to `AuxioxModules/` or the plugin's `.cpp`, through the suite's rules (`../AGENTS.md`): appended parameters only, reference renders, null test.
- Don't add fast-math or contraction flags to the cores, and don't substitute JUCE's filters, oversamplers or smoothers for the engines' own.
- Bump JUCE (`AUXIOX_JUCE_TAG`) only in its own change, then run `ctest` and the null tests.
- Licence: JUCE 9 under AGPLv3 (free downloads), so a release publishes this folder's source with it. The suite's own code stays MIT.
