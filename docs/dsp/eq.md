# EQ (seven-band mixing and mastering EQ)

Source: [AuxioxModules/dsp/eq.h](../../AuxioxModules/dsp/eq.h) · binding: [params/eq_params.h](../../AuxioxModules/params/eq_params.h) · used by: Adept

The EQ was written new for Adept ("the 7-band EQ (`dsp/eq.h`: RBJ bells and shelves, Butterworth cuts at 12 / 24 / 48 dB, gliding values, flat = bit-exact)"). Its bell and shelf designs are the RBJ Audio EQ Cookbook formulas, the same as `console.h` uses ([eq.h:15](../../AuxioxModules/dsp/eq.h#L15)). Binding helpers: [module-bindings.md](module-bindings.md).

## What it does

Seven bands in series: a Butterworth high-pass (LOW CUT), an RBJ low shelf, three RBJ bells, an RBJ high shelf and a Butterworth low-pass (HIGH CUT); the cuts are 12, 24 or 48 dB per octave. Every value glides (20 ms) and a band's coefficients are redesigned only while it moves. A bell or shelf at 0 dB and a cut at Off are skipped entirely, so the default (flat) EQ is bit-exact. Zero latency; stereo with shared coefficients; transposed direct form II in `double`.

## Signal flow

```mermaid
flowchart LR
  X([x L/R]) --> LC["LOW CUT<br/>1/2/4 RBJ HPF sections"]
  LC --> LS["LOW SHELF<br/>RBJ, S = 1"]
  LS --> LM["LOW MID<br/>RBJ bell"]
  LM --> MD["MID<br/>RBJ bell"]
  MD --> HM["HIGH MID<br/>RBJ bell"]
  HM --> HS["HIGH SHELF<br/>RBJ, S = 1"]
  HS --> HC["HIGH CUT<br/>1/2/4 RBJ LPF sections"]
  HC --> PW["power crossfade<br/>30 ms linear"]
  X --> PW
  PW --> Y([out])
  CT["control step every 16 samples:<br/>glide values, redesign moved bands"] -.-> LC & LS & LM & MD & HM & HS & HC
```

1. Every 16 samples (first sample of each control period), the control step glides every value one step and redesigns each band whose values moved.
2. LOW CUT: 1, 2 or 4 cascaded second-order high-pass sections (skipped while Off).
3. LOW SHELF, LOW MID, MID, HIGH MID, HIGH SHELF, in that order (each skipped while at 0 dB).
4. HIGH CUT: 1, 2 or 4 cascaded second-order low-pass sections (skipped while Off).
5. Module power crossfade against the unprocessed input.
6. End of block: if the summed `z1` states are not finite, all filter states are cleared.

## Settings and parameters

`EqSettings` ([eq.h:36-48](../../AuxioxModules/dsp/eq.h#L36)), with the clamps `setSettings()` applies ([eq.h:159-168](../../AuxioxModules/dsp/eq.h#L159)):

| Field | Type | Clamp in DSP | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `enabled` | bool | | true | | Module power |
| `lowCutHz` | float | 10..1000 | 10 | Hz | LOW CUT cutoff; below 10.01 Hz = Off |
| `lowCutSlope` | int | 0..2 | 1 | choice | 0 = 12, 1 = 24, 2 = 48 dB/oct |
| `lowShelfDb`, `lowShelfHz` | float | ±18; 20..1000 | 0; 100 | dB; Hz | Low shelf |
| `lowMidDb`, `lowMidHz`, `lowMidQ` | float | ±18; 40..2000; 0.3..10 | 0; 250; 1 | dB; Hz; – | Bell |
| `midDb`, `midHz`, `midQ` | float | ±18; 200..8000; 0.3..10 | 0; 1000; 1 | | Bell |
| `highMidDb`, `highMidHz`, `highMidQ` | float | ±18; 1000..16000; 0.3..10 | 0; 4000; 1 | | Bell |
| `highShelfDb`, `highShelfHz` | float | ±18; 1000..20000 | 0; 8000 | | High shelf |
| `highCutHz` | float | 1000..22000 | 22000 | Hz | HIGH CUT cutoff; above 21999 Hz = Off |
| `highCutSlope` | int | 0..2 | 1 | choice | as `lowCutSlope` |

Binding fields ([eq_params.h:46-72](../../AuxioxModules/params/eq_params.h#L46)). `n` = normalised host value; log = `min · (max/min)^n`, linear = `min + (max − min) n`, both evaluated in `float` by the SDK:

| Field | id | Name | Plain range | Default | normalised → plain | Value text |
|---|---|---|---|---|---|---|
| `kLowCut` | `eq_lc_hz` | Low Cut | 10..1000 Hz | 10 (Off) | log: `10 · 100^n` | "Off" below 10.01, else `text::hz` |
| `kLowCutSlope` | `eq_lc_slope` | LC Slope | 12 dB / 24 dB / 48 dB | 24 dB | `round(2n)` | choice |
| `kLowShelf` | `eq_ls_db` | Low Shelf | −18..18 dB | 0 | `−18 + 36n` | `text::signedDb` |
| `kLowShelfHz` | `eq_ls_hz` | LS Freq | 20..1000 Hz | 100 | log: `20 · 50^n` | `text::hz` |
| `kLowMid` | `eq_lm_db` | Low Mid | −18..18 dB | 0 | linear | signedDb |
| `kLowMidHz` | `eq_lm_hz` | LM Freq | 40..2000 Hz | 250 | log: `40 · 50^n` | hz |
| `kLowMidQ` | `eq_lm_q` | LM Q | 0.3..10 | 1.0 | log: `0.3 · (100/3)^n` | "%.2f" (< 9.995) / "%.1f" |
| `kMid` | `eq_md_db` | Mid | −18..18 dB | 0 | linear | signedDb |
| `kMidHz` | `eq_md_hz` | Mid Freq | 200..8000 Hz | 1000 | log: `200 · 40^n` | hz |
| `kMidQ` | `eq_md_q` | Mid Q | 0.3..10 | 1.0 | log | as LM Q |
| `kHighMid` | `eq_hm_db` | High Mid | −18..18 dB | 0 | linear | signedDb |
| `kHighMidHz` | `eq_hm_hz` | HM Freq | 1000..16000 Hz | 4000 | log: `1000 · 16^n` | hz |
| `kHighMidQ` | `eq_hm_q` | HM Q | 0.3..10 | 1.0 | log | as LM Q |
| `kHighShelf` | `eq_hs_db` | High Shelf | −18..18 dB | 0 | linear | signedDb |
| `kHighShelfHz` | `eq_hs_hz` | HS Freq | 1000..20000 Hz | 8000 | log: `1000 · 20^n` | hz |
| `kHighCut` | `eq_hc_hz` | High Cut | 1000..22000 Hz | 22000 (Off) | log: `1000 · 22^n` | "Off" above 21999, else hz |
| `kHighCutSlope` | `eq_hc_slope` | HC Slope | 12 dB / 24 dB / 48 dB | 24 dB | `round(2n)` | choice |
| `kOn` | `eq_on` | EQ On | Off/On | On | `n ≥ 0.5` | On/Off |

`text::hz`: "%.1f Hz" below 99.95, "%.0f Hz" below 999.5, "%.2f kHz" below 9995, else "%.1f kHz". `text::signedDb`: "0.0 dB" when |v| < 0.05, else "%+.1f dB". No display fields.

## Algorithm, stage by stage

### Constants ([eq.h:52-57](../../AuxioxModules/dsp/eq.h#L52))

| Name | Value | Use |
|---|---|---|
| `kCtrl` | 16 | samples per control step |
| `kSmoothMs` | 20 | glide time constant, ms |
| `kPowerMs` | 30 | power ramp, ms |
| `kLowCutOff`, `kHighCutOff` | 10, 22000 Hz | Off positions |
| `kOffTol` | 0.01 | `lowCutOff(hz) = hz < 10.01`; `highCutOff(hz) = hz > 21999` (uses a fixed 1 Hz, not `kOffTol`) |

### Glides ([eq.h:121-132](../../AuxioxModules/dsp/eq.h#L121), [eq.h:145](../../AuxioxModules/dsp/eq.h#L145))

Each band holds up to three `Glide`s: index 0 = gain in dB (or the cut frequency as log2 Hz), 1 = frequency as `log2(Hz)`, 2 = Q as `log2(Q)`. Targets are the clamped settings ([eq.h:158-168](../../AuxioxModules/dsp/eq.h#L158)).

```
kSm = 1 - exp(-16 / (0.020 · fs))          per control step (a 20 ms one-pole sampled every 16 samples)
tick: if cur == tgt: no move
      cur += (tgt - cur) · kSm
      if |tgt - cur| < 1e-6 · (1 + |tgt|): cur = tgt
```

Gains glide linearly in dB; frequencies and Qs glide linearly in log2 (exponential in Hz). When the module is not running (`power_ == 0`), `setSettings()` snaps every glide to its target.

### Control step ([eq.h:247-287](../../AuxioxModules/dsp/eq.h#L247))

Runs when `ctrl_ == 0` at the start of a sample; `ctrl_` then counts 0..15 and wraps. `ctrl_` persists across blocks (reset to 0 by `reset()`), and does not advance while the module is fully off (early return).

1. Tick all glides; `moved[b]` if any of band `b`'s values moved. If `dirty_` (set by every `setSettings()` and by `snapAll()`), every band counts as moved; `dirty_` is then cleared.
2. LOW CUT, if moved or its slope changed: `hz = 2^cur`; `on = !(hz < 10.01)`. If it turns on, clear all four section states. If the slope changed, clear the sections from the old section count up to 4 (sections that were in use keep their state). Design `kSections[slope]` sections with `cut(hz, kCutQ[slope][k], fs, highPass = true)`.
3. HIGH CUT: the same with `on = !(hz > 21999)` and `highPass = false`.
4. Each bell/shelf `b`, if moved: `db = cur`, `hz = 2^cur`; `on = |db| > 1e-9`; if it turns on, clear its state; design `lowShelf(hz, db)`, `highShelf(hz, db)` or `bell(hz, 2^Qcur, db)`.

The slope is not glided: a slope change takes effect at the next control step.

### Coefficient designs ([eq.h:65-104](../../AuxioxModules/dsp/eq.h#L65))

All normalised by `a0`; `ω = 2π · min(f, 0.45·fs) / fs` (the clamp applies to every design, cuts included).

RBJ peaking bell, `A = 10^(dB/40)`, `α = sin ω / (2Q)`:

```
b0 = 1 + α·A    b1 = -2 cos ω    b2 = 1 - α·A
a0 = 1 + α/A    a1 = -2 cos ω    a2 = 1 - α/A
```

RBJ low shelf, `A = 10^(dB/40)`, `α = sin ω / (2 · 0.7071067811865476)` (shelf slope S = 1), `c = cos ω`, `s = 2√A·α`:

```
b0 =    A·((A+1) - (A-1)c + s)    b1 = 2A·((A-1) - (A+1)c)    b2 = A·((A+1) - (A-1)c - s)
a0 =       (A+1) + (A-1)c + s     a1 = -2·((A-1) + (A+1)c)    a2 =    (A+1) + (A-1)c - s
```

RBJ high shelf (same `A`, `α`, `c`, `s`):

```
b0 =    A·((A+1) + (A-1)c + s)    b1 = -2A·((A-1) + (A+1)c)   b2 = A·((A+1) + (A-1)c - s)
a0 =       (A+1) - (A-1)c + s     a1 =  2·((A-1) - (A+1)c)    a2 =    (A+1) - (A-1)c - s
```

At the shelf frequency the gain is half the shelf gain in dB (measured: +3.00 dB for a +6 dB low shelf).

Cut sections (RBJ HPF / LPF with pole Q), `α = sin ω / (2Q)`, `c = cos ω`:

```
HPF: b = ((1+c)/2, -(1+c), (1+c)/2)    LPF: b = ((1-c)/2, 1-c, (1-c)/2)
     a = (1+α, -2c, 1-α)
```

Butterworth pole Qs per slope (`kCutQ`, [eq.h:101-104](../../AuxioxModules/dsp/eq.h#L101)):

| Slope | Sections | Qs, in cascade order |
|---|---|---|
| 12 dB/oct | 1 | 0.7071067811865476 |
| 24 dB/oct | 2 | 0.5411961001461970, 1.3065629648763766 |
| 48 dB/oct | 4 | 0.5097955791041592, 0.6013448869350453, 0.8999762231364156, 2.5629154477415055 |

The cascade is −3.01 dB at the cutoff for every slope.

### Filtering ([eq.h:107-118](../../AuxioxModules/dsp/eq.h#L107), [eq.h:189-204](../../AuxioxModules/dsp/eq.h#L189))

Transposed direct form II, `double`, one state pair per section per channel:

```
y  = b0·x + z1
z1 = b1·x - a1·y + z2
z2 = b2·x - a2·y
```

Per channel: LOW CUT sections (if active) → LS → LM → MD → HM → HS (each if active) → HIGH CUT sections (if active).

### Power ([eq.h:205-213](../../AuxioxModules/dsp/eq.h#L205))

`powerStep = 1/(0.030·fs)`, linear. Per sample, the power value **steps first**, then `out = (power ≥ 1) ? filtered : in + (filtered − in)·power`. When `power == 0` and the target is 0 the block returns untouched. Note the member's initial value is `power_ = 1.0`; `prepare()` → `reset()` sets it to `enabled`.

### Denormals and NaN

No denormal handling inside the module (the SDK flushes to zero around `process()`). After each block, `probe()` sums every section's `z1` for both channels; if the sum is not finite, every state is cleared ([eq.h:215](../../AuxioxModules/dsp/eq.h#L215)).

## Sample rate, block size, latency

- `fs` enters `ω`, `kSm` and the power step. The `0.45·fs` clamp means that at 44.1 kHz anything above 19845 Hz is designed at 19845 Hz (HS Freq above that; HIGH CUT between 19845 and 21999 Hz); at 48 kHz the limit is 21600 Hz. The RBJ bilinear designs cramp near Nyquist; there is no oversampling.
- Latency: 0.
- Output is independent of the block size: the control counter runs continuously across blocks. Only the times at which `setSettings()` is called (host-block starts, in Adept) shift glide onsets.

## State and reset

- State: TDF-II `z1/z2` per section per channel (7 band slots, 4 low-cut and 4 high-cut sections), the glides, `active_[]`, the designed slopes, `ctrl_`, `power_`.
- `prepare(fs)`: `kSm`, power step, then `reset()`.
- `reset()`: clear all states, snap all glides (sets `dirty_`), `power_ = enabled`, `ctrl_ = 0`. The first sample's control step designs every band.
- `setSettings()`: new targets; slope changes mark dirty; switching on while `power_ ≤ 0` clears state and snaps; while not running, glides snap.

## Design notes

The header comment says "bells and shelves are prewarped at their frequency, clamped below 0.45 fs"; in the code the 0.45 fs clamp (`omega()`) applies to the Butterworth cut sections too.

## Porting notes

- Use exactly the RBJ cookbook forms above (S = 1 shelves, `A = 10^(dB/40)`), TDF-II in `double`, and the same band order; a matched-z or oversampled EQ will not null near Nyquist.
- Keep the `0.45·fs` clamp on every design.
- Bit-exact flatness depends on skipping a band whose gain is exactly 0 dB (`|dB| > 1e-9`) and a cut at Off; a band's state is cleared when it becomes active again.
- Glide in the dB / log2 domains, sampled every 16 samples with the continuous counter; redesign only on control steps.
- Slope changes are not smoothed, and only the newly used sections are cleared.
- Power: ramp step before the mix (unlike FILTER, which mixes first).

## Tests

From Adept's [acceptance test](../../Adept/tests/acceptance_test.cpp) (measured 2026-11-30, 44.1 kHz):

| Check | Result |
|---|---|
| Flat defaults: bit-exact, every band skipped | PASS |
| Off with MID at +12 dB: untouched | PASS |
| Bell +6 dB, 1 kHz, Q 1 | 6.00 dB at 1 kHz, 0.07 at 100 Hz, 0.04 at 10 kHz |
| Low shelf +6 dB at 100 Hz | 5.99 dB at 20 Hz, 3.00 at 100 Hz, 0.00 at 5 kHz |
| High shelf −6 dB at 4 kHz | −6.00 at 16 kHz, −3.00 at 4 kHz, −0.00 at 200 Hz |
| Low cut 200 Hz, 12 / 24 / 48 dB | −3.0 dB at the cutoff; −12 / −24 / −48 dB an octave below |
| High cut 4 kHz, 24 dB | −3.01 dB at 4 kHz, −27.2 at 8 kHz, −0.00 at 500 Hz |
| Gain jump 0 → +12 dB under a 1 kHz sine | largest sample step 0.036 (no click) |

There is no `AuxioxModules/tests/eq_test.cpp`.
