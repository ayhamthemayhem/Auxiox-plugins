# Porting to desktop formats with the same sound

This guide covers taking Adept, Athanor, Azoth and Calcinator to VST3, AU, CLAP, AAX or a standalone app, so that a song mixed on the MPC sounds the same on a computer. JUCE is the worked example, but the method works with any framework (iPlug2, the CLAP SDK, DPF, a custom one).

**The rule: the same sound comes from the same code.** Don't re-implement a module from its description, and don't swap in a framework's filter, oversampler or compressor. Compile the suite's own C++ on the desktop, then use the [reference renders](sound-reference.md) to prove that the port nulls against the MPC build.

**The suite's own port follows this guide:** [../desktop/](../desktop/README.md) (JUCE 9: VST3, AU, Standalone) wraps each plugin class unchanged and nulls bit-identically against the references on Apple Silicon (2026-12-05).

## How the code is layered

```mermaid
flowchart TB
    subgraph MPC["MPC-specific (replace)"]
        ENTRY["MPC_PLUGIN_ENTRY(...)<br/>VST2 binary entry point"]
        SKIN["skins/ (TUI.json, Q-Links.json, images)<br/>the MPC's data-driven screens"]
        PJ["plugin.json<br/>folder manifest + Knob FX mapping"]
    end
    subgraph LAYER["Plugin layer (keep, wrap)"]
        CPP["&lt;Name&gt;/src/&lt;Name&gt;.cpp<br/>class &lt;Name&gt; : mpc::Plugin<br/>parameters, programs, chain, read-outs"]
        FW["SDK framework/mpc_plugin.h<br/>mpc::Plugin, Param, ProcessContext (MIT)"]
    end
    subgraph DSP["DSP (keep verbatim)"]
        MOD["AuxioxModules/dsp/*.h<br/>the audio modules"]
        BIND["AuxioxModules/params/*.h<br/>module settings ↔ parameters"]
    end
    CPP --> FW
    CPP --> BIND --> MOD
    ENTRY -.-> CPP
```

- **DSP** (`AuxioxModules/dsp/`): one header per module, plain C++17 with the standard library only. The exception is `transient_shaper.h`, which uses the SDK's `framework/dsp/biquad.h` and `mpc::clamp` from `framework/mpc_plugin.h`, both MIT. Copy those two files with it, or build against the SDK. Each module is documented algorithm by algorithm under [dsp/](README.md#dsp-modules).
- **Bindings** (`AuxioxModules/params/`): the code that declares a module's parameters and turns their values into the module's settings struct. [dsp/module-bindings.md](dsp/module-bindings.md) explains the pattern.
- **Plugin layer** (`<Name>/src/<Name>.cpp`): one class per plugin, derived from `mpc::Plugin`. It declares the parameters in a fixed order, defines the programs, runs the chain and publishes the read-outs the screens show. Its spec is in [plugins/](README.md#plugins).
- **MPC-specific parts:** the VST2 entry macro on the last line of each `.cpp`, the skins and `plugin.json`.

## Recommended route: wrap the plugin class, don't rewrite it

`framework/mpc_plugin.h` is header-only. Its VST2 binary interface is only switched on by the `MPC_PLUGIN_ENTRY` macro, so a desktop build can compile each plugin's `.cpp` unchanged and hold an instance inside a desktop processor:

```cpp
// AdeptCore.cpp: compiles the MPC plugin class for the desktop, without the MPC entry point
#include "mpc_plugin.h"                 // from the SDK's framework/
#undef  MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(PluginClass)   // the .cpp's own #include "mpc_plugin.h" is then a no-op (include guard)
#include "Adept/src/Adept.cpp"
```

The desktop processor then forwards each host call to that instance. In JUCE terms:

| Host side (JUCE) | Plugin class (`mpc::Plugin`) | Notes |
|---|---|---|
| Constructor: one `AudioParameterFloat` / `Choice` / `Bool` per parameter | `numParams()`, `param(i)` (kind, id, name, min, max, def, skew, logarithmic, choices) | Use `param(i).id` as the parameter ID. Keep the order. The normalised↔plain mapping must be `Param::toPlain` / `toNormalised`; build a `NormalisableRange` with those two functions as lambdas |
| Parameter changes | `setNormalised(i, value01)` (or `set(i, plain)`) | The class stores the host's 0–1 value and maps it with `Param::toPlain`, exactly as the MPC does. The modules smooth internally, so pass the raw value and don't add host-side smoothing |
| `prepareToPlay(fs, maxBlock)` | `prepare(fs, maxBlock)`, then `reset()` | After `prepare()`, report `info().latencySamples` with `setLatencySamples()`. Calcinator recomputes its latency there, and it varies slightly with sample rate |
| `processBlock(buffer, midi)` | `process(ctx)`, with `ctx.inputs` / `ctx.outputs` pointing at the buffer's channels (in place), `ctx.numFrames`, `ctx.sampleRate` and `ctx.transport` from the play head (playing, bpm, ppq) | Wrap the call in `juce::ScopedNoDenormals` (= `mpc::ScopedDenormalsOff`). Athanor's tempo sync reads `ctx.transport.bpm` |
| Programs | `numPrograms()`, `programName(i)`, `setProgram(i)` | Program 0 is Init, the defaults |
| `getStateInformation` / `setStateInformation` | `internalSaveState()` / `internalLoadState()`, the "MPCP" chunk | The chunk format is documented in `mpc_plugin.h` (`"MPCP" \| u32 version \| u32 nParams \| {u8 idLen, id, f32 plain, f32 normalised}* \| u32 extraLen \| extra`). Values are matched **by id**, so state written by the MPC loads on the desktop and the other way round. Calcinator adds 8 bytes of extra state (`"CLC1"` + its distortion's random seed) |
| Editor | the read-out parameters (meters, gain reduction, header tags, Scene) via `get(i)` on a UI timer | See [ui/porting-the-ui.md](ui/porting-the-ui.md) |

Read-out parameters are written by `process()` for the MPC screens to display. On the desktop:
- Hide them from host automation (not automatable, and not shown to the host where the format allows).
- Keep them in the list, because removing them would shift every later index and break state import.
- Each plugin spec marks them in its parameter table.

**A rewrite route** is possible: a new processor that uses the modules and bindings directly, without `mpc::Plugin`. It is more work, and the chain order, gain staging, dry-path delays and program values would all have to be re-implemented to match `<Name>.cpp` exactly. Choose it only for a framework that cannot host the class, and null-test it as below.

## What must match for an identical sound

| Item | MPC behaviour | What the port does |
|---|---|---|
| **Sample rate** | Always 44.1 kHz | Every module computes its coefficients from the sample rate, so other rates give the same design but not bit-identical output. Null-test at 44.1 kHz; listen at 48 / 96 kHz |
| **Block size** | 32–512 frames per call, varying | Pass whatever the host gives. The references are rendered in 128-frame blocks; render the port at 64 and 512 too to show block-size independence |
| **Parameter mapping** | `Param::toPlain`: linear, logarithmic (`min·(max/min)^n`) or skewed (`min + (max−min)·n^(1/skew)`); choices `lround(n·(count−1))`; bools `n ≥ 0.5` | Use the same functions; don't let the framework re-map ranges |
| **Smoothing** | Inside the modules (gliding values, per-module time constants) | Nothing extra on the host side |
| **Denormals** | Flush-to-zero around `process()` | `ScopedNoDenormals` or the equivalent |
| **Floating point** | Clang, `-O2`, no fast-math | No `-ffast-math`. Differences in fused multiply-add between compilers and CPUs leave residuals around −110 dBFS or lower, which is fine |
| **Oversampling, filters, saturation** | The modules' own code | Never substitute a framework's oversampler or filters |
| **Random generators** | Each module's own generator and fixed seeds (TAPE hiss, VINYL crackle, DISTORT's seed in state) | Same code, so the same noise. The references are deterministic: two runs give identical bits |
| **Latency** | Adept 64 samples, Azoth 95, Athanor 0, Calcinator the sum of its modules' latencies, which depends on the rate (577 samples at 44.1 kHz, 621 at 48 kHz); all constant whether modules are on or off | Report it to the host for delay compensation |
| **Transport** | Tempo from the MPC; Athanor syncs to it | Fill `ctx.transport` from the host's play head |
| **Parameter 0** | The MPC nudges it to 0 or 1 and back on every load | A desktop quirk-free host doesn't; nothing to do |
| **Channels** | Stereo in, stereo out | Offer stereo; for a mono track, feed the same signal to both inputs |
| **The Scene and Anim read-outs** | The MPC ignores animated film strips, so `process()` steps a Scene parameter that picks every window's frame: LOOP (frames 0–7 at 6 fps) while audio plays, HIT (8–15 once at 8 fps) on a transient, REST (16–19 at 2 fps) after 2 s of silence. Anim, the 1.0.1 version of this, stays at 0 since 1.1.0 but keeps its slot | Neither affects the audio. Keep them as hidden parameters, and either read Scene from the editor or run the same clock in the editor ([dsp/module-bindings.md](dsp/module-bindings.md)) |

## Identities on the desktop

- **Keep** every parameter `id`, the parameter order and the program list. They are what make MPC state and desktop state interchangeable.
- **New per format:** each format has its own identity rules.
  - **VST3:** a 16-byte class ID.
  - **AU:** a manufacturer code and a 4-character subtype. The MPC FourCCs (Adept `AtDh`, Athanor `A6WC`, Azoth `ATNf`, Calcinator `AIca`) can serve as subtypes.
  - **CLAP:** a reverse-DNS id such as `com.auxiox.adept`.

  Fix them once and never change them, as on the MPC.
- **The MPC Sample's Knob FX mapping** (3 + 3 knobs per plugin, in each `plugin.json`) names each plugin's six most important controls. It is a good default for a desktop "quick controls" row or for MIDI-learn defaults.

## Proving it: the null test

1. Render the MPC build's references: `plugins/tools/reference/render_all.sh` (see [sound-reference.md](sound-reference.md)). This writes `reference/<Name>/input.wav` and one WAV per program.
2. Render the port offline under the same conditions:
   - Use `input.wav` as the input; don't regenerate the signal.
   - 44.1 kHz, 128-frame blocks, transport playing at 120 BPM from ppq 0.
   - A fresh instance per program, in this order: construct → prepare → set program → reset → process.
3. Compare: `python3 plugins/tools/reference/null_test.py reference/Adept <port-renders>/`. Pass `--offset` if the port adds latency of its own.

With the wrap route, every program should pass the default −90 dBFS limit. A residual between −90 and −60 dBFS means the maths differs somewhere: a different filter design, a smoother in the wrong place, or a double where the original uses a float. A residual above −60 dBFS means the port has a different sound.

## Licences

The suite's code is MIT (see [LICENSE](../LICENSE)), and so is the SDK framework. The framework you port to brings its own licence, and so does each format's SDK (VST3, AU, CLAP, AAX). Check those terms before you release; the SDK's [faq-and-legal.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/faq-and-legal.md) discusses the JUCE question.
