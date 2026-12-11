# LIMIT (look-ahead peak limiter or clipper)

Source: [AuxioxModules/dsp/limit.h](../../AuxioxModules/dsp/limit.h) · binding: [params/limit_params.h](../../AuxioxModules/params/limit_params.h) · used by: Adept

The algorithm is the output stage of HARMONICS ([dsp/densify.h](../../AuxioxModules/dsp/densify.h), stage [11], Azoth), made a module of its own with a settable drive, ceiling and release (decided 2026-11-28; [limit.h:6-7](../../AuxioxModules/dsp/limit.h#L6)). The code is a separate copy, not shared with `densify.h`. Binding helpers: [module-bindings.md](module-bindings.md).

## What it does

A stereo-linked look-ahead limiter for the end of a master chain. A sliding minimum of the gain each sample needs, followed by a box average over the same 65-sample window, gives a gain ramp that reaches the required value just as the peak leaves a 64-sample delay; it attacks at once and releases with RELEASE. In LIMIT mode the delayed signal is multiplied by that gain; in CLIP mode it is clipped flat. A final clamp at the ceiling makes the ceiling a hard guarantee in both modes. Latency is a constant 64 samples, also when the module is off.

## Signal flow

```mermaid
flowchart LR
  X([x L/R]) --> DRV["× Drive<br/>(10 ms glide)"]
  DRV --> PK["peak = max(abs(L), abs(R))<br/>req = min(1, ceiling/peak)"]
  PK --> SMIN["sliding minimum<br/>65 samples"]
  SMIN --> BOX["box average<br/>65 samples"]
  BOX --> REL["attack at once,<br/>release one-pole → g"]
  DRV --> DL["64-sample delay<br/>(driven)"]
  DL --> LIM["LIMIT: clamp(x·g, ±ceiling)"]
  DL --> CLP["CLIP: clamp(x, ±ceiling)"]
  REL --> LIM
  LIM --> MX["mode crossfade<br/>(10 ms glide)"]
  CLP --> MX
  X --> RDL["64-sample delay<br/>(raw)"]
  MX --> PW["power crossfade<br/>30 ms linear"]
  RDL --> PW
  PW --> Y([out])
```

Per sample ([limit.h:94-138](../../AuxioxModules/dsp/limit.h#L94)):

1. Glide `drive`, `ceil`, `mode` one step towards their targets.
2. Drive both channels: `xL = inL·drive`, `xR = inR·drive`.
3. Required gain `req = peak > ceil ? ceil/peak : 1` into the sliding minimum and the box average.
4. Gain `g`: `avg < g ? avg : g + (avg − g)·rel`.
5. Read the delayed driven (`d0, d1`) and raw (`r0, r1`) samples, write the new ones.
6. Power step. If power ≤ 0: output the raw delayed samples and stop here.
7. Per channel: `clip`, `lim`, mode blend; track the gain-reduction minimum.
8. Power crossfade between the raw delayed sample and `y`.

## Settings and parameters

`LimitSettings` ([limit.h:33-40](../../AuxioxModules/dsp/limit.h#L33)):

| Field | Type | Clamp in DSP | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `enabled` | bool | | false | | Module power |
| `drive` | float | 0..24 | 0 | dB | Gain into the limiter |
| `ceiling` | float | −12..0 | −0.3 | dB | Highest peak that leaves it |
| `releaseMs` | float | 1..1000 | 100 | ms | Release time constant (LIMIT mode) |
| `mode` | int | 0 → Clip, anything else → Limit | 1 | choice | 0 Clip, 1 Limit |

Binding fields ([limit_params.h:24-42](../../AuxioxModules/params/limit_params.h#L24)); `n` = normalised value:

| Field | id | Name | Kind | Plain range | Default | normalised → plain | Value text |
|---|---|---|---|---|---|---|---|
| `kDrive` | `lim_drive` | Lim Drive | float | 0..24 dB | 0 | `24n` | "0.0 dB" below 0.05, else "+%.1f dB" |
| `kCeiling` | `lim_ceiling` | Lim Ceiling | float | −12..0 dB | −0.3 | `−12 + 12n` | "0.0 dB" above −0.05, else "%.1f dB" |
| `kRelease` | `lim_release` | Lim Release | float, log | 1..1000 ms | 100 | `1000^n` | `text::ms`: "%.1f ms" below 9.95, else "%.0f ms" |
| `kMode` | `lim_mode` | Lim Mode | choice | Clip, Limit | Limit | `round(n)` | choice |
| `kOn` | `limit_on` | Limit On | bool | Off/On | Off (Adept declares it On) | `n ≥ 0.5` | On/Off |
| `kGr` | `lim_gr` | Limit GR | display (read-only) | 0..20 dB | 0 | `20n` | "0.0 dB" below 0.05, else "-%.1f dB" |

## Algorithm, stage by stage

All `double`; I/O `float`.

### Constants and coefficients ([limit.h:42-49](../../AuxioxModules/dsp/limit.h#L42), [limit.h:56-64](../../AuxioxModules/dsp/limit.h#L56), [limit.h:146-154](../../AuxioxModules/dsp/limit.h#L146))

```
kLatency  = 64                        look-ahead delay, samples
kWindow   = 65                        sliding-minimum and box-average length (delay = window - 1)
kGlide    = 1 - exp(-1 / (0.010 · fs))         10 ms
powerStep = 1 / (0.030 · fs)                   30 ms, linear
tDrive    = 10^(clamp(drive, 0, 24) / 20)
tCeil     = 10^(clamp(ceiling, -12, 0) / 20)   (-0.3 dB -> 0.9660508789898133)
tMode     = (mode == 0) ? 0 : 1
rel       = 1 - exp(-1 / (0.001 · clamp(releaseMs, 1, 1000) · fs))
```

### Glides ([limit.h:96-101](../../AuxioxModules/dsp/limit.h#L96))

Per sample, on the linear values:

```
drive += (tDrive - drive) · kGlide;  if |drive - tDrive| < 1e-9: drive = tDrive
ceil  += (tCeil  - ceil)  · kGlide;  if |ceil  - tCeil|  < 1e-9: ceil  = tCeil
mode  += (tMode  - mode)  · kGlide;  if |mode  - tMode|  < 1e-6: mode  = tMode
```

### Detector: sliding minimum and box average ([limit.h:157-171](../../AuxioxModules/dsp/limit.h#L157))

```
peak = max(|xL|, |xR|)                         (driven, undelayed)
req  = (peak > ceil) ? ceil / peak : 1
```

The sliding minimum over the last 65 values of `req` (times `t − 64 … t`) is a monotonic deque in two 128-entry rings (`dqVal`, `dqTime`, index `& 127`): pop from the back while the back value `≥ req`, push `(req, t)`, pop from the front while its time `≤ t − 65`; `hold` = the front value. The box average keeps the last 65 `hold` values in a ring with a running sum: `boxSum += hold − box[pos]`. Each time the ring position wraps to 0 (every 65 samples, counted from `reset()`), `boxSum` is recomputed from scratch to stop drift.

```
avg = boxSum / 65
g   = (avg < g) ? avg : g + (avg - g) · rel
```

Why the ceiling holds: the sample leaving the delay now was driven at time `t − 64`; its `req` is inside the window of every one of the 65 `hold` values in the box (each covers `t' − 64 … t'` for `t' = t − 64 … t`), so `avg ≤ req(t − 64)` and `|d · g| ≤ ceil` (with the ceiling of that time). The final clamp catches the remainder (ceiling and drive glides, rounding).

### Delay lines ([limit.h:109-112](../../AuxioxModules/dsp/limit.h#L109))

Two 64-sample rings per channel, read before write at the same position: `dL/dR` hold the **driven** signal (drive at the time it entered), `rL/rR` the **raw** input (for the off path). The read value is the sample from 64 samples ago.

### Output ([limit.h:118-137](../../AuxioxModules/dsp/limit.h#L118))

```
clip = clamp(d, -ceil, ceil)
lim  = clamp(d · g, -ceil, ceil)
y    = (mode <= 0) ? clip : (mode >= 1 ? lim : clip + (lim - clip) · mode)
```

Gain-reduction read-out: for `|d| > 1e-9`, `grMin = min(grMin, |y| / |d|)` (the gain applied after the drive; it includes clipping). `takeGainMin()` returns it and resets it to 1.

### Power ([limit.h:113-116](../../AuxioxModules/dsp/limit.h#L113), [limit.h:132-137](../../AuxioxModules/dsp/limit.h#L132))

The detector and both delay lines always run. The power value steps first (linear, 30 ms); at `power ≤ 0` the output is the raw delayed input (bit-exact delay, no gain-reduction tracking); in between, `out = r + (y − r) · power`; at 1, `y`.

### Bit-exact transparency

With every `req = 1` (no driven peak above the ceiling), `boxSum` is exactly 65, `avg = 1`, `g = 1`, and `y = clamp(d, ±ceil) = d`. At drive 0 dB (`tDrive = 1` exactly) the output is the input delayed by 64 samples, bit for bit.

### NaN guard

If `g + boxSum` is not finite at the end of a block, `reset()` runs ([limit.h:139](../../AuxioxModules/dsp/limit.h#L139)).

## Sample rate, block size, latency

- Latency: 64 samples at every sample rate (1.45 ms at 44.1 kHz, 1.33 ms at 48 kHz, 0.67 ms at 96 kHz); the look-ahead window is therefore shorter in time at higher rates. Time constants (glides, power, release) scale with `fs`.
- Output is independent of the block size (all state is per sample; the box-sum refresh counts samples since `reset()`).

## State and reset

- State: delay rings `dL, dR, rL, rR` (64 each), deque (128 entries), `time`, box ring (65) and `boxSum`, `g`, the glided `drive, ceil, mode`, `power`, `grMin`.
- `prepare(fs)`: coefficients, targets, `reset()`.
- `reset()`: zero delays, empty deque, `time = 0`, box filled with 1 and `boxSum = 65`, `g = 1`, glides snapped to targets, `power = enabled`, `grMin = 1`.
- `setSettings()`: new targets only (no state change; switching on does not clear the delays, which always run).

## Design notes

Relative to `densify.h` stage [11] (the algorithm's origin: same 64-sample latency, 65-sample window, sliding minimum, box average and clip/limit blend), LIMIT has a settable drive, ceiling (densify's is fixed at −0.1 dBFS, `0.98855309465693886`) and release, no output gain after the clamp, and the raw-delay off path.

## Porting notes

- Report 64 samples of latency always, also when the module (or the whole plugin's processing) is bypassed.
- Keep the 65-sample sliding minimum **and** the 65-sample box average; the box-sum refresh every 65 samples affects only the last bits.
- Delay the driven signal, not the input with the current drive applied.
- Glides act on linear gains (not dB).
- In CLIP mode `g` is still computed but unused; RELEASE has no effect there.

## Tests

From Adept's [acceptance test](../../Adept/tests/acceptance_test.cpp) (measured 2026-11-30):

| Check | Result |
|---|---|
| Off: exact 64-sample delay | PASS at 44.1, 48, 96 kHz |
| On below the ceiling (−6 dB drums, −0.3 dB ceiling): bit-exact, only delayed | PASS at 44.1, 48, 96 kHz |
| +14 dB drive, −1 dB ceiling, CLIP and LIMIT | peak 0.891251 = the ceiling, at 44.1, 48, 96 kHz |
| Samples on the ceiling (100 Hz sine, +8 dB over a −6 dB ceiling) | CLIP 73.9 %, LIMIT 2.7 % |
| Release (0.5 sine, +12 dB drive, 50 ms) | −6.3 dB during the burst (needed −6.3), −0.00 dB 400 ms after |

There is no `AuxioxModules/tests/limit_test.cpp`.
