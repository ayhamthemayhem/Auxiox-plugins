# Documentation

These docs are for anyone who builds, changes or ports the Auxiox plugins: a developer, a designer, or an AI agent. The plugin READMEs (`../<Name>/README.md`) describe each plugin for the person playing it; these pages give the exact behaviour behind them.

## Start

| Page | For |
|---|---|
| [getting-started.md](getting-started.md) | The SDK, the agent, building, testing, installing on an MPC, regenerating the screens |
| [architecture.md](architecture.md) | How modules, bindings, plugins and screens fit together; who uses which module; versions and tests |

## Plugins

Full specs: what each plugin is for, its signal flow, every parameter (id, range, default, mapping), the programs, the MPC Sample mapping, its screens and its MPC-specific behaviour.

| Plugin | Role |
|---|---|
| [Adept](plugins/adept.md) | EQ and master: FILTER, EQ, COMP, ENHANCE, LIMIT |
| [Athanor](plugins/athanor.md) | Room, delay and space: SLAP, DELAY, PLATE |
| [Azoth](plugins/azoth.md) | Drum punch: SHAPER, HARMONICS, OUTS |
| [Calcinator](plugins/calcinator.md) | Retro colour: DISTORT, CONSOLE, TAPE, VINYL |

## DSP modules

Algorithm specs, detailed enough to reproduce each module: every stage, constant, filter, curve, smoother and random generator, plus sample-rate behaviour, latency and porting notes.

| Module | Used by |
|---|---|
| [filter](dsp/filter.md) · [eq](dsp/eq.md) · [comp](dsp/comp.md) · [enhancer](dsp/enhancer.md) · [limit](dsp/limit.md) | Adept |
| [echo](dsp/echo.md) | Athanor |
| [transient-shaper](dsp/transient-shaper.md) · [densify](dsp/densify.md) · [output-colour](dsp/output-colour.md) | Azoth |
| [distortion](dsp/distortion.md) · [console](dsp/console.md) · [tape](dsp/tape.md) · [vinyl](dsp/vinyl.md) | Calcinator |
| [amount](dsp/amount.md) · [meters](dsp/meters.md) · [module-bindings](dsp/module-bindings.md) | shared |

Each module page has a "Design notes" section on the choices its code makes.

## Screens

| Page | For |
|---|---|
| [ui/design-language.md](ui/design-language.md) | The suite's visual and verbal language: colour, type, 8-bit chrome, the grid, Q-Link rules, windows and naming |
| [ui/skin-pipeline.md](ui/skin-pipeline.md) | How the MPC screens are generated from `make_skin.py`, and the hardware limits that shaped the generator |
| [ui/porting-the-ui.md](ui/porting-the-ui.md) | Rebuilding the same editor on desktop |

## Beyond the MPC

| Page | For |
|---|---|
| [porting.md](porting.md) | Taking the plugins to VST3 / AU / CLAP with the same sound: wrap the plugin class, what must match, identities |
| [sound-reference.md](sound-reference.md) | The reference renders and the null test that proves a port, or a DSP change, keeps the sound |
| [releasing.md](releasing.md) | Releases: tags, the pipeline, the release files, `release.json` for the website, the check before every push |

## From the SDK

The MPC side of everything (the plugin format, the host, the screen JSON, building, installing) is documented in the [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk). [getting-started.md](getting-started.md#1-the-sdk-and-this-repository) has a table of its pages.
