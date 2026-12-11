# Getting started

How to get from an empty computer to the four plugins built, tested and running on an MPC. Commands run from the **SDK folder** (`mpc-plugin-builder-sdk/`) unless a step says otherwise. They write `python3`; on Windows the command is usually `python`.

## 1. The SDK and this repository

```sh
git clone https://github.com/inmusic-software/mpc-plugin-builder-sdk.git
cd mpc-plugin-builder-sdk
rm -rf plugins && git clone https://github.com/ayhamthemayhem/auxiox-plugins.git plugins
```

The SDK's `.gitignore` ignores everything inside `plugins/` except its placeholder `.gitkeep`, and this repository ignores that placeholder. Each repository only sees its own files. Commit and push the plugins from inside `plugins/`, and the SDK from the SDK folder.

Why inside the SDK? The plugins include the SDK's framework (`framework/mpc_plugin.h`, plus `framework/dsp/biquad.h` in the transient shaper), and they are built with the SDK's `tools/build.py`. Paths between the plugins and `AuxioxModules/` are relative, so the folder layout must stay as it is.

What the SDK gives you, all linked from its [README](https://github.com/inmusic-software/mpc-plugin-builder-sdk#readme):

| You want | SDK file |
|---|---|
| First steps, requirements, toolchain | [GETTING_STARTED.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/GETTING_STARTED.md), [docs/building.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/building.md) |
| The workflow from idea to MPC | [docs/workflow.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/workflow.md) |
| Which MPCs load plugins, and how they differ | [docs/supported-devices.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/supported-devices.md) |
| The plugin folder and `plugin.json` | [docs/plugin-folder-format.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/plugin-folder-format.md) |
| What the MPC host does (load order, parameter 0, state, threads) | [docs/host-contract.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/host-contract.md) |
| The screen and Q-Link format (`TUI.json`, `Q-Links.json`) | [docs/ui-reference.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md) |
| MPC Sample Knob FX | [docs/knob-fx.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/knob-fx.md) |
| Testing and installing | [docs/install-and-test.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/install-and-test.md) |
| Presets | [docs/presets.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/presets.md) |
| Problems | [docs/troubleshooting.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/troubleshooting.md) |
| Licences, JUCE, legal | [docs/faq-and-legal.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/faq-and-legal.md) |

## 2. The agent (optional)

The suite was built with an AI coding agent, and the SDK is designed for one. To set it up:

1. Install **[Claude Code](https://claude.com/claude-code)** or **[OpenAI Codex](https://github.com/openai/codex)**.
2. Open the **SDK folder** in it, not `plugins/`. The agent then reads two sets of instructions:
   - The SDK's `AGENTS.md`, with its skills in `.claude/skills/` (Claude Code) or `.agents/skills/` (Codex): new plugin, DSP, UI, build, test, package, presets, deploy, troubleshoot.
   - This repository's [AGENTS.md](../AGENTS.md), with the suite rules: permanent identities, shared modules, the design rules, and what to update after a change.
3. Ask in plain language, for example: "Build and test all four Auxiox plugins", "Add a tilt control to Adept's EQ page", or "Install Calcinator on my MPC at 192.168.x.y".

The agent installs on an MPC only when you ask it to. That rule is in the SDK's `AGENTS.md`.

## 3. Build and test

```sh
python3 tools/build.py plugins/Calcinator       # one plugin: native + arm32 + arm64, validated
plugins/tools/check_all.sh                      # all four: build, host simulator, acceptance tests, module tests
plugins/tools/check_all.sh Azoth                # just one
```

Each build has three outputs:
- `plugins/<Name>/build/Auxiox - VST - <Name>/`: the plugin folder for the MPC.
- `plugins/<Name>/build/native/`: the build for your computer, which the tests use.
- `plugins/<Name>/build/params.json`: the parameter list, which the screen generator reads.

The checks:

| Check | What it proves |
|---|---|
| SDK host simulator (`.sdk-tools/host_sim <lib> test`) | The plugin loads the way the MPC loads it; state round trip, parameter sweeps, stability, CPU |
| `<Name>/tests/acceptance_test.cpp` | The plugin's own behaviour: parameter list, Init is transparent where it should be, chain order, programs, ceilings, CPU |
| `AuxioxModules/tests/*_test.cpp` | The shared modules on their own (console, distortion, enhancer, tape, vinyl, scene clock) |

All of them should pass, with one known warning: Calcinator's host-simulator run reports hiss at about −43 dBFS. That is TAPE and VINYL's noise, which is on at Init by design.

## 4. Install on an MPC

**By copying:** put `plugins/<Name>/build/Auxiox - VST - <Name>/` into a folder named `VST2 Plugins` at the top of a USB drive or SD card. Then load the plugin on the MPC from the browser's External Plugins. When you replace a plugin that is already installed, remove it from the track and add it again, and restart the MPC if the screens changed.

**Over the network:** the MPC must be in developer mode, as set out in the SDK's `mpc-plugin-deploy` skill.

```sh
python3 tools/mpc_remote.py --address <mpc-ip> doctor                      # checks the MPC's setup
python3 tools/mpc_remote.py --address <mpc-ip> --drive 1 update plugins/Adept plugins/Athanor plugins/Azoth plugins/Calcinator
```

After many app restarts the MPC can lose images: captions or small images go missing. A power cycle cures it. Do that before suspecting the skin.

**MPC Sample:** effects run there as Knob FX, with no screen. Each plugin maps 3 knobs, plus 3 more with SHIFT, in its `plugin.json`. Install through the MPC Sample's microSD card in SD Card Access mode ([docs/knob-fx.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/knob-fx.md)). The four plugins have not been checked on an MPC Sample yet.

**To share a plugin:** `python3 tools/package.py plugins/<Name>` writes a zip with install instructions into `plugins/<Name>/dist/`.

## 5. Regenerate the screens

The screens in `<Name>/skins/` are generated and committed, so a build doesn't need the generator. To change a screen, edit `<Name>/ui/make_skin.py` (layout) or `AuxioxModules/ui/` (the shared kit), then regenerate. The generator needs **Pillow**, because text and pixel art are drawn into the images:

```sh
python3 -m venv .sdk-tools/skin-env && .sdk-tools/skin-env/bin/pip install Pillow
python3 tools/build.py plugins/Adept                                        # writes build/params.json first
.sdk-tools/skin-env/bin/python3 plugins/Adept/ui/make_skin.py               # writes plugins/Adept/skins/
.sdk-tools/skin-env/bin/python3 plugins/Adept/ui/make_skin.py --preview /tmp/adept-previews --preview-power on
.sdk-tools/skin-env/bin/python3 plugins/Adept/ui/make_skin.py --update-readme   # refresh the README's screen map
python3 tools/build.py plugins/Adept                                        # copies the new skins into the plugin folder
```

[ui/skin-pipeline.md](ui/skin-pipeline.md) explains the generator, and [ui/design-language.md](ui/design-language.md) the rules the screens follow.

## 6. Before you change anything

- **Identity is permanent.** Never change a plugin's `uid`, a parameter's `id` string or the parameter order, because saved MPC projects depend on them. Add new parameters at the end. The MPC Sample Knob FX mapping is just as permanent.
- **Realtime rules.** `process()` must not allocate, lock, log or do I/O. Blocks are 32–512 frames. The MPC is a slow ARM device, so aim for a few percent of one core per instance.
- **Parameter 0** (Output in every suite plugin) is nudged by the MPC host on every load. Keep it harmless.
- After a DSP change, run `plugins/tools/check_all.sh`. Then re-render the references (`plugins/tools/reference/render_all.sh`) and commit the changed manifests together with the change, so the sound history stays traceable.
