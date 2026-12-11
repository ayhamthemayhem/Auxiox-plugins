# AGENTS.md: the Auxiox plugin suite

This repository is the `plugins/` folder of an [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) checkout. The SDK's own `AGENTS.md` (one folder up) and its skills govern the workflow: building, testing, UI, deploying and the hard rules. Read it first. The rules below add what is specific to this suite.

## Map

- `Adept/`, `Athanor/`, `Azoth/`, `Calcinator/`: one SDK project each. `AuxioxModules/`: the shared DSP, parameter bindings, skin kit and tests.
- `docs/README.md` is the documentation index. Each plugin has a full spec in `docs/plugins/`, and each module one in `docs/dsp/`.
- `DESIGN.md` holds the screen rules and `PRODUCT.md` the brief. Maintainers may keep private notes in their checkout, ignored through `.git/info/exclude` and never committed: `SUITE-PLAN.md` (the plan and its decisions), `NEXT-SESSION.md` (the session log), `DESKTOP-PLAN.md` (the desktop plan) and `.impeccable/` (the design tool's files). When they are present, read `NEXT-SESSION.md` first when resuming work.
- `desktop/` is the desktop build (JUCE: VST3, AU, Standalone). It compiles each plugin's class and `AuxioxModules/` unchanged; never put DSP there. After a sound change, also run `ctest --preset mac` in `desktop/`.

## Rules

- **Identity is permanent:** never change a plugin's `uid`, a parameter `id`, the parameter order or the MPC Sample Knob FX mapping. Append new parameters at the end. Read-out parameters count too.
- **A shared module change reaches every plugin that includes it.** After editing `AuxioxModules/`, build and test all affected plugins (`tools/check_all.sh`).
- **Sound changes are traceable:** after any DSP change, run `tools/reference/render_all.sh`, null-test against the previous renders (`tools/reference/null_test.py`), and commit the changed `reference/*/manifest.json` with the change.
- **Screens are generated:** edit `<Name>/ui/make_skin.py` or `AuxioxModules/ui/`, never the files in `<Name>/skins/`. Regenerate with a Pillow-enabled Python (`docs/getting-started.md`), then run `make_skin.py --update-readme` so the README's screen map stays true. When a plugin's keys or pages change, also regenerate its desktop page keys (`make_skin.py --desktop-chrome desktop/chrome/<Name>`); the desktop editor embeds both at its next build.
- **Follow `DESIGN.md`:** no explanatory text on screens, one name for one meaning, technical names, and the Q-Link and bottom-right-is-the-output rules.
- **Versions:** bump `plugin.json` `"version"` and `info.version` in the `.cpp` together, and add a changelog entry to the plugin's README.
- **Keep the docs true:** when a parameter, program, chain or screen changes, update the plugin's spec in `docs/plugins/` and the module's page in `docs/dsp/` in the same change.
- **Installs:** never install on an MPC (or on the studio Mac, `desktop/tools/deploy.py`) unless the user asks for that install, as the SDK's `AGENTS.md` says.
- **Releases** ([docs/releasing.md](docs/releasing.md)): one tag per plugin version, `<Plugin>-v<version>`, matching `plugin.json`; the plugin README's `## Release notes` → `### <version>` (written for players) is the release note; the Status changelog is the development log. Tag and push only when the user asks.
- **Public repository:** this repository is public. Never commit the maintainers' private notes (above) or anything that names their devices, hosts or private paths, a third-party product, or design documents outside the project. Run `tools/release/check_public.py` before pushing (`--install-hook` makes git run it on every push).
