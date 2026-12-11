# Architecture

How the suite is put together: one shared library of modules, four thin plugins on top of it, and generated screens.

## Layers

```mermaid
flowchart LR
    subgraph AM["AuxioxModules/"]
        DSP["dsp/*.h<br/>audio modules"]
        PAR["params/*.h<br/>parameter bindings<br/>+ display_publisher.h"]
        UIK["ui/*.py<br/>skin kit, pixel art, fonts"]
        T["tests/*_test.cpp"]
    end
    subgraph P["Adept/ Athanor/ Azoth/ Calcinator/"]
        SRC["src/&lt;Name&gt;.cpp<br/>class &lt;Name&gt; : mpc::Plugin"]
        MS["ui/make_skin.py<br/>page layout"]
        SK["skins/<br/>generated screens"]
        AT["tests/acceptance_test.cpp"]
        PJ["plugin.json"]
    end
    SDK["MPC Plugin SDK<br/>framework/mpc_plugin.h<br/>tools/build.py"]
    SRC --> PAR --> DSP
    SRC --> SDK
    MS --> UIK
    MS --> SK
    SDK -->|"build.py"| OUT["build/Auxiox - VST - &lt;Name&gt;/<br/>arm32 + arm64 .so, Plugin Skins/, plugin.json"]
    SK --> OUT
    PJ --> OUT
```

## Who uses which module

| Module | Doc | Adept | Athanor | Azoth | Calcinator |
|---|---|:-:|:-:|:-:|:-:|
| FILTER (one-knob filter) | [dsp/filter.md](dsp/filter.md) | ● | | | |
| EQ (7 bands) | [dsp/eq.md](dsp/eq.md) | ● | | | |
| COMP (VCA bus compressor) | [dsp/comp.md](dsp/comp.md) | ● | | | |
| ENHANCE (5-band harmonic enhancer) | [dsp/enhancer.md](dsp/enhancer.md) | ● | | | |
| LIMIT (look-ahead limiter) | [dsp/limit.md](dsp/limit.md) | ● | | | |
| ECHO (tape slap and delay lines, plate) | [dsp/echo.md](dsp/echo.md) | | ● | | |
| SHAPER (transient shaper) | [dsp/transient-shaper.md](dsp/transient-shaper.md) | | | ● | |
| HARMONICS (densify) | [dsp/densify.md](dsp/densify.md) | | | ● | |
| OUTS (MPC2000 / MPC3000 output colour) | [dsp/output-colour.md](dsp/output-colour.md) | | | ● | |
| DISTORT (character distortion) | [dsp/distortion.md](dsp/distortion.md) | | | | ● |
| CONSOLE (saturator and compander) | [dsp/console.md](dsp/console.md) | | | | ● |
| TAPE (tape machine) | [dsp/tape.md](dsp/tape.md) | | | | ● |
| VINYL (record) | [dsp/vinyl.md](dsp/vinyl.md) | | | | ● |
| AMOUNT (a module's dry/wet amount with latency-aligned dry, smoothed gain, stereo width) | [dsp/amount.md](dsp/amount.md) | ● | | | ● |
| METERS (level read-outs) | [dsp/meters.md](dsp/meters.md) | ● | ● | ● | ● |
| Bindings and read-outs (`module_params.h`, `display_publisher.h`) | [dsp/module-bindings.md](dsp/module-bindings.md) | ● | ● | ● | ● |

## The pieces

**A module** (`AuxioxModules/dsp/<module>.h`) is a header-only class in namespace `auxiox`. It has a plain settings struct whose fields use the plain units and defaults documented on the module's page in [dsp/](README.md#dsp-modules), plus `prepare(sampleRate, maxBlock)`, `reset()`, `setSettings(...)` and an in-place stereo `process(L, R, n)`. Only `prepare()` may allocate. [AuxioxModules/MODULES.md](../AuxioxModules/MODULES.md) is the module contract. It was written when the library served the suite's predecessors, Punchline and Patina (since retired), so read their names as examples.

**A binding** (`AuxioxModules/params/<module>_params.h`) declares the module's parameters on a plugin (ids, names, ranges, mappings, choice lists), turns parameter values into the module's settings struct, and formats values for the screen. A plugin calls its bindings in chain order, so the parameter order follows the chain. [dsp/module-bindings.md](dsp/module-bindings.md) has the full pattern.

**A plugin** (`<Name>/src/<Name>.cpp`) is one class derived from the SDK's `mpc::Plugin`. It holds:
- its own global parameters: Output is parameter 0 in all four, plus Input, and Mix and Width where the plugin has them (Adept has no Mix);
- the modules' parameters, from their bindings;
- the read-out parameters the screens display: meters, gain reduction, header tags and the Scene clock that picks every window's frame (the older Anim parameter is kept for saved projects but has stayed at 0 since 1.1.0);
- the built-in programs;
- `process()`: input gain, the chain, a dry path delayed by the chain's latency where there is a Mix, output gain, and publishing the read-outs.

Its spec is in [plugins/](README.md#plugins).

**The screens** are not hand-made. `<Name>/ui/make_skin.py` lists the pages, panels and rows. The shared kit (`AuxioxModules/ui/skin_kit.py` and its helpers) draws every image and writes the MPC's `TUI.json` and `Q-Links.json` into `<Name>/skins/`. `tools/build.py` copies them into the plugin folder as `Plugin Skins/`. See [ui/skin-pipeline.md](ui/skin-pipeline.md).

## Versions and identity

| Plugin | FourCC `uid` | Version | Parameters | Programs |
|---|---|---|---|---|
| Adept | `AtDh` | 1.4.1 (`info.version = 1401`) | 86 | 8 |
| Athanor | `A6WC` | 1.4.2 (1402) | 63 | 7 |
| Azoth | `ATNf` | 1.4.1 (1401) | 55 | 8 |
| Calcinator | `AIca` | 1.4.1 (1401) | 131 | 8 |

- The version lives in two places, which must agree: `plugin.json` (`"version"`) and `info.version` in the `.cpp`.
- The changelog is at the end of each plugin's README.
- The `uid`, every parameter `id`, the parameter order and the MPC Sample Knob FX mapping are permanent, because saved MPC projects refer to them. New parameters are appended at the end.

## Tests

| Level | Where | Run |
|---|---|---|
| Module on its own | `AuxioxModules/tests/<module>_test.cpp` | `plugins/tools/check_all.sh` |
| Plugin behaviour | `<Name>/tests/acceptance_test.cpp` | `plugins/tools/check_all.sh` |
| Loading the way the MPC loads | SDK `host_sim … test` | `plugins/tools/check_all.sh` |
| Sound over time, and ports | `reference/<Name>/manifest.json` | `plugins/tools/reference/render_all.sh`, then [sound-reference.md](sound-reference.md) |
| On the hardware | captures on the MPC One, checked by eye | each plugin's README changelog records the check |

## Design records

- [DESIGN.md](../DESIGN.md) holds the suite's screen rules. [ui/design-language.md](ui/design-language.md) is the readable version, and its last section lists where the older design files disagree with the code.
- [PRODUCT.md](../PRODUCT.md) is the product brief.
- Each plugin's README ends with its changelog: every version, what changed and how it was checked on the device.
- The maintainers keep their planning notes, session log and design-review material (critiques, mocks, device captures) privately; they are not part of this repository.
