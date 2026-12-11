# AMOUNT (chain helpers)

Source: [AuxioxModules/dsp/amount.h](../../AuxioxModules/dsp/amount.h) · binding: none (each plugin wires these to its own parameters) · used by: Calcinator (`ModuleAmount`, `SmoothGain`, `StereoWidth`; [calcinator.md](../plugins/calcinator.md)), Adept (`SmoothGain`; [adept.md](../plugins/adept.md)). Athanor and Azoth do not include it. These are Auxiox's own helpers.

## What it does

Three small stereo, in-place stages that sit between modules. `ModuleAmount` is a dry/wet crossfade around one module (or a whole chain) whose dry copy is delayed by that module's latency, so the two line up sample for sample; at full amount it is bit-exact. `SmoothGain` is a gain in dB with a 20 ms smoother. `StereoWidth` scales the side signal (0 = mono, 1 = unchanged, 2 = sides doubled). Each skips its loop entirely when it sits at its neutral value.

## Signal flow

```mermaid
flowchart LR
  IN["module input L/R"] --> CAP["ModuleAmount.capture<br/>ring buffer, delay = latency"]
  IN --> MOD["the module<br/>(latency samples)"]
  CAP --> DRY(("dry"))
  MOD --> WET(("wet"))
  DRY --> XF["out = dry + a·(wet − dry)<br/>a smoothed 20 ms"]
  WET --> XF
  XF --> OUT["out L/R"]
```

1. `capture(L, R, n)` on the module's **input**: write each sample into a ring, read back the sample `latency` samples old into a per-block dry buffer.
2. The module processes `L, R` in place.
3. `apply(L, R, n)` on the module's **output**: crossfade from the aligned dry copy to the module output by the smoothed amount `a`.

`SmoothGain::process` and `StereoWidth::process` are single in-place stages (`L, R` in and out).

## Settings and parameters

There is no binding; the plugin sets targets from its own parameters:

| Class | Setter | Range | Neutral | Notes |
|---|---|---|---|---|
| `ModuleAmount` | `setTarget(a)` | 0 … 1, clamped | 1 (module fully in) | `prepare(fs, latency, maxBlock)` fixes the latency and the largest block |
| `SmoothGain` | `setDb(dB)` | any | 0 dB | target `10^(dB/20)` (float `pow`) |
| `StereoWidth` | `set(w)` | 0 … 2, clamped | 1 | |

How the two hosting plugins use them (details in their specs):

- **Calcinator:** one `ModuleAmount` per module (DISTORT, CONSOLE, TAPE, VINYL), each prepared with that module's `latency()` and targeted at `module Amount % × Magnitude % / 10 000`; a fifth one (`mix_`) around the whole chain, prepared with the sum of the four latencies and targeted at `Mix / 100`; `SmoothGain` for Input (after `mix_.capture`, so the dry is pre-Input) and Output; `StereoWidth` at `Width / 100` before `mix_.apply`. Chunks of at most 512 frames ([Calcinator.cpp:223](../../Calcinator/src/Calcinator.cpp#L223)).
- **Adept:** `SmoothGain` for Input (before the chain) and Output (after LIMIT) only.

## Algorithm, stage by stage

### ModuleAmount ([amount.h:26](../../AuxioxModules/dsp/amount.h#L26))

- `prepare(sampleRate, latency, maxBlock)`: `lat = max(0, latency)`; ring size = the smallest power of two ≥ `lat + 1` (mask = size − 1); dry buffers of `max(maxBlock, 1)` floats per channel; `coef = exp(−1/(0.020·fs))` (fs = 44 100 if ≤ 0); then `reset()`. The only call that allocates.
- `reset()`: zero both rings, write index 0, `a = target` (the crossfade snaps).
- `capture(L, R, n)`, per sample `i`: `ring[w] = x[i]`; `dry[i] = ring[(w − lat) & mask]`; `w = (w + 1) & mask`. With `lat = 0` the dry copy is the current input. `n` must not exceed `maxBlock`.
- `apply(L, R, n)`: if `a == 1` and `target == 1`, return (the module's output passes bit-exact). Otherwise per sample: `a = target + (a − target)·coef`, `L = dryL + a·(L − dryL)`, `R = dryR + a·(R − dryR)`. After the block, `a` snaps to `target` when `|a − target| < 1e-5`.

`capture` always writes the ring, so the dry copy is valid the moment the amount leaves 1. At `a = 0` the output equals the input delayed by exactly `lat` samples (Calcinator's acceptance test checks Mix 0 % and AMOUNT 0 % bit-exact against the delayed input).

### SmoothGain ([amount.h:87](../../AuxioxModules/dsp/amount.h#L87))

- `prepare(fs)`: `coef = exp(−1/(0.020·fs))`, `g = target`. (No guard against `fs ≤ 0`.)
- `setDb(dB)`: `target = powf(10, dB/20)`. `snap()`: `g = target`.
- `process(L, R, n)`: skip when `g == 1` and `target == 1`. Otherwise per sample `g = target + (g − target)·coef`, `L ·= g`, `R ·= g`; after the block `g = target` when `|g − target| < 1e-6·(1 + target)`.

### StereoWidth ([amount.h:110](../../AuxioxModules/dsp/amount.h#L110))

- `prepare(fs)`: `coef = exp(−1/(0.020·fs))`, `w = target`.
- `process(L, R, n)`: skip when `w == 1` and `target == 1`. Otherwise per sample `w = target + (w − target)·coef`, `m = 0.5·(L + R)`, `s = 0.5·(L − R)·w`, `L = m + s`, `R = m − s`; after the block `w` snaps to `target` within 1e-5.

All three are float throughout, one-pole smoothed per sample (20 ms time constant), with no random numbers and no denormal handling (the framework flushes to zero).

## Sample rate, block size, latency

- The helpers add no latency. `ModuleAmount` delays only its dry copy, by the latency it was prepared with, which must equal the wrapped module's constant latency.
- Smoothing coefficients follow the sample rate; behaviour is otherwise rate-independent.
- `ModuleAmount::capture` / `apply` must be called in pairs with the same `n ≤ maxBlock`. The neutral-value skip and the end-of-block snap are evaluated per call, so a port that calls them with different block sizes can differ in the last bits while a value is gliding.

## State and reset

`ModuleAmount::reset()` clears the ring and snaps the crossfade; `SmoothGain::snap()` and `StereoWidth::snap()` snap their smoothers. Calcinator calls all three from its `reset()` (after a program or state load); Adept snaps its gains there.

## Design notes

The amount is a per-module dry / wet blend, written for the suite.

## Porting notes

- Port verbatim (header-only, `<algorithm>`, `<cmath>`, `<vector>`), and keep the dry copy aligned to each module's latency, or the crossfade will comb-filter.
- Report the plugin's total latency (the sum of the module latencies) to the host; the dry path through `mix_` carries the same delay.
- Keep the skip-at-neutral behaviour: at Amount 100 %, Width 100 % and 0 dB gains the output is the module output untouched, which the reference renders rely on for bit-exact nulls.

## Tests

No module test of its own. Covered by Calcinator's [acceptance_test.cpp](../../Calcinator/tests/acceptance_test.cpp): Mix 0 % with every module on gives only the dry signal, bit-exact and aligned; AMOUNT 0 % crossfades every module out bit-exactly; Width 0 % is mono. Adept's [acceptance_test.cpp](../../Adept/tests/acceptance_test.cpp) drives its Input `SmoothGain` at +18 dB with every module on and checks that the limiter's ceiling holds.
