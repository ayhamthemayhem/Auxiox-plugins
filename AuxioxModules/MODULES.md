# Auxiox modules: the shared effect library

Every Auxiox plugin (Punchline, Patina, ...) is a chain of **modules**. A module lives here once
and every plugin includes it, so a fix or improvement reaches all of them at the next build.

```
plugins/AuxioxModules/
  dsp/<module>.h            the DSP: header-only, namespace auxiox, standard C++ only (no framework)
  params/<module>_params.h  its parameters: descriptors, Settings conversion, value text
  tests/<module>_test.cpp   its acceptance test (standalone, runs on the computer)
  ui/                       shared skin kit (Python, Pillow) and fonts
```

Plugins include them by relative path, e.g. from `plugins/Patina/src/Patina.cpp`:
`#include "../../AuxioxModules/dsp/vinyl.h"` and `#include "../../AuxioxModules/params/vinyl_params.h"`
(build.py adds `-Iframework`, so the params headers can include `mpc_plugin.h`).

## The DSP contract (dsp/<module>.h)

Copy the shape of `dsp/filter.h` (small) and `dsp/echo.h` (large). Each module is documented on its
own page in [`../docs/dsp/`](../docs/dsp/): parameters with their units, ranges and defaults, times,
latency and tests. "The module's page" below means that page.

```cpp
namespace auxiox {
struct VinylSettings {          // one member per user parameter, in the page's plain units
    ...                         // defaults = the page's defaults
    bool enabled = false;       // module power, default Off
};
class Vinyl {
public:
    void prepare(double sampleRate, int maxBlockSize); // the ONLY place that may allocate
    void setSettings(const VinylSettings& s);           // audio thread, at block start, whenever any
                                                        // parameter moved: no allocation, no locks
    void reset();                                       // clear all state (after a program/state load);
                                                        // power snaps to s.enabled, smoothers snap
    void process(float* left, float* right, int numFrames);  // stereo, in place, 1..maxBlockSize frames
    int  latency() const;                               // samples; depends only on the sample rate
};
}
```

Rules:
- **Stereo in place.** The MPC always runs these 2 in / 2 out. Implement the stereo behaviour;
  mono-only details can be ignored.
- **Power.** `enabled = false` turns the module off with a crossfade (the bypass/fade time on the
  module's page, 30 ms if it gives none). Fully off = the input delayed by exactly `latency()` samples, bit-exact
  (zero latency: return early, untouched). Switching on from fully off clears the state first, so
  old tails never reappear.
- **Constant latency.** `latency()` must not change with settings or power (the MPC handles a
  changing latency badly). If the module has an optional latency (an HQ/oversampling switch), report
  the larger value always and delay the low-latency path to match. Dry paths inside the module
  (mix, bypass) are latency-aligned.
- **Real time.** No allocation, locks, I/O, logging, `rand()` or `std::random_device` in
  `setSettings`/`process`. Use a fixed-seed integer PRNG so renders are repeatable.
- **Sample rates.** Must be correct at 44.1 and 48 kHz (the MPC's rates); should work up to 96 kHz.
- **CPU.** The MPC is a slow ARM (MPC One: 32-bit Cortex-A17 class, roughly 10-40x slower than this
  Mac). Target <= 150 ns per stereo frame on this Mac at -O2 with the module fully on, less is
  better. No per-sample `exp/log/pow/sin/tan` in inner loops: use control-rate updates (every 8-32
  samples is fine unless the module needs per-sample updates), recurrences, small tables, polynomial
  fits. Keep double precision where the module needs it (IIR states).
- **Data.** Model tables and constants go in the header as `constexpr` arrays. No external files.
- **Denormals.** The plugin framework enables flush-to-zero around process(); tests should too, or
  add a tiny DC offset to recursive states.
- **Links and triggers.** A DSP module cannot move other parameters. Implement "link" behaviours
  (e.g. Link In/Out, Drive/Density link) inside the DSP as the equivalent effective value, and
  document it. Momentary triggers (Randomize, Stop/Start) are bool parameters acted on at their
  rising (or level) edge inside `setSettings`.
- **Not exposed:** meters/VU and meter selectors, external side-chain inputs (the MPC has none: use
  the internal source), "Trim"-style buttons that write parameters, GUI-only macros.

## The parameter binding (params/<module>_params.h)

Copy `params/filter_params.h`. One `enum Field` (module order; the power switch `kOn` is the last
user field; read-only display fields, if any, after it), `param(f)` descriptors, `declare()`,
`settings()` (reads only mapped fields, no allocation), `format()` (value text with units;
return false for choices and On/Off). Use the helpers in `module_params.h`.

- **Ids** are permanent once a plugin ships: lower case, module prefix (`vn_`, `tp_`, `ds_`, `cn_`,
  `en_`, ...), power switch `<module>_on`.
- **Names** are shown on the MPC (Q-Link sidebar, value lists): at most 12 characters and unique
  across a plugin that hosts every module. Prefix generic words with the module ("Vinyl Drive",
  "Tape Noise", not "Drive", "Noise"). The power switch is named after the module ("Vinyl On").
- Choices: short labels (<= 8 characters where possible), as the module's page lists them.
- Ranges, defaults and tapers exactly as the parameter table on the module's page (log taper ->
  `logParam`, skewed -> `floatParam(..., skew)`).

## The acceptance test (tests/<module>_test.cpp)

Standalone; build and run from the SDK root:

```
c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/<module>_test.cpp -o /tmp/<module>_test && /tmp/<module>_test
```

It must cover the behaviour documented on the module's page, plus:
- off = input delayed by `latency()`, bit-exact; on/off switching is click-free;
- no NaN/Inf/runaway with every parameter at its extremes, with random parameter changes every
  block and random block sizes 1..512, at 44.1, 48 and 96 kHz;
- the binding: every field's id unique, every name <= 12 characters, `settings()` maps each field;
- CPU in ns per stereo frame: defaults (module on) and the worst case.

Print one `PASS`/`FAIL` line per check and a final `Result:` line.
