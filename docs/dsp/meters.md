# METERS (screen ballistics)

Source: [AuxioxModules/dsp/meters.h](../../AuxioxModules/dsp/meters.h) · binding: none (the plugin publishes the results through read-only parameters, see [module-bindings.md](module-bindings.md#read-outs-display_publisherh)) · used by: Athanor (`PeakMeter`, `linToDb`), Azoth (`PeakMeter`, `HitDetector`, `GainHold`), Adept (`PeakMeter`), Calcinator (`PeakMeter`).

## What it does

Pure arithmetic on block peaks for the touch screen: no audio passes through it, it allocates nothing and calls no host function. `PeakMeter` jumps up to a new peak at once and falls at a fixed rate in dB per second, with an optional peak hold. `HitDetector` lights a flash when a short block's peak jumps well above a slow follower, then fades it. `GainHold` holds the largest boost or cut for a second, then eases back. A port that reimplements the screen can reuse these unchanged; none of them affects the sound.

## Signal flow

```mermaid
flowchart LR
  A["audio block<br/>(plugin)"] --> P["block peak<br/>max |x| over L, R"]
  P --> DB["linToDb(peak, floor)"]
  DB --> PM["PeakMeter.push(dB, seconds)<br/>level, hold"]
  P --> HD["HitDetector.push(peak, seconds)<br/>flash 0..1"]
  G["gain in dB<br/>(Azoth SHAPER)"] --> GH["GainHold.push(dB, seconds)"]
  PM --> PUB["DisplayPublisher<br/>(read-only parameters)"]
  HD --> PUB
  GH --> PUB
```

1. The plugin takes a block's peak (Athanor: `max(|L|, |R|)` over each `process()` call, before and after the echo).
2. It converts to dB with `linToDb` and pushes the value and the block's duration in seconds.
3. Every 1/25 s the plugin publishes `level()`, `hold()`, `flash()` or `value()` as read-only parameters.

## Settings and parameters

| Class | Constructor / constants | Used as |
|---|---|---|
| `PeakMeter(floorDb, fallDbPerSec, holdFallDbPerSec, holdSeconds = 1.5)` | per instance | level meters, gain-reduction meters (with floor 0 and positive dB values) |
| `HitDetector` | `kJumpDb 9`, `kGateDb −50`, `kFloorDb −70`, `kRiseMs 30`, `kFallMs 60`, `kFlashMs 120`, `kRefractoryMs 40` | Azoth's transient light, on 64-sample steps |
| `GainHold` | hold 1 s, return 30 dB/s | Azoth's SHAPER gain hold |

Instances in the suite:

| Plugin | Meter | floor, fall, hold fall, hold time |
|---|---|---|
| Athanor | In, Out | −60 dB, 20 dB/s, 20 dB/s, 1.5 s |
| Athanor | Slap, Delay, Plate levels | −60 dB, 24 dB/s, 24 dB/s, 0 s |
| Athanor | Echo Clip (clipper gain reduction) | 0 dB, 30 dB/s, 30 dB/s, 0 s |
| Adept, Azoth, Calcinator | In, Out | −60 dB, 20, 20, 1.5 s |
| Adept | Enhancer in, out | −60 dB, 24, 24, 0 s |
| Azoth | Harmonics, Exciter levels | −60 dB, 24, 24, 0 s |
| Azoth | Body GR, Out GR | 0 dB, 30, 30, 0 s |
| Calcinator | DISTORT and CONSOLE in / out levels (4) | −60 dB, 24, 24, 0 s |

## Algorithm, stage by stage

All arithmetic is `float`.

### linToDb ([meters.h:23](../../AuxioxModules/dsp/meters.h#L23))

`linToDb(a, floor) = a > 1e-6 ? 20·log10(a) : floor`.

### PeakMeter ([meters.h:29](../../AuxioxModules/dsp/meters.h#L29))

State `level`, `hold`, `holdLeft`; `reset()` sets `level = hold = floor`, `holdLeft = 0`. `push(v, seconds)`:

```
if !(v > floor): v = floor                      // also catches NaN
level = max(v, level − fall·seconds);  level = max(level, floor)
if level ≥ hold:        hold = level; holdLeft = holdTime
else if holdLeft > 0:   holdLeft −= seconds
else:                   hold = max(level, hold − holdFall·seconds)
```

The meter therefore has an instant attack and a linear-in-dB release; the hold value stays for `holdTime` seconds after its last rise, then falls at `holdFall`. Because the input is one peak per pushed block, the meter's time resolution is the host block (Athanor pushes once per `process()` call).

### HitDetector ([meters.h:65](../../AuxioxModules/dsp/meters.h#L65))

State `slow` (dB, starts at −70), `flash` (0…1), `quiet` (s). `push(peak, seconds)` for a short block (Azoth: every 64 samples):

```
db = linToDb(peak, −70)
if quiet > 0: quiet −= seconds
if db > −50 && db − slow > 9 && quiet ≤ 0:  flash = 1; quiet = 0.040
else:                                        flash ·= exp(−seconds/0.120)
tau  = (db > slow ? 0.030 : 0.060)
slow += (db − slow)·(1 − exp(−seconds/tau));   slow = max(slow, −70)
if !(flash ≥ 0): flash = 0
```

The follower is updated after the hit test, so a hit is judged against the follower as it was before the block.

### GainHold ([meters.h:102](../../AuxioxModules/dsp/meters.h#L102))

State `hold` (dB, sign kept), `left` (s). `push(g, seconds)`:

```
if !(|g| < 1e6): g = 0
if |g| ≥ |hold|:  hold = g; left = 1.0; return
if left > 0:      left −= seconds; return
step = 30·seconds; move hold toward g by at most step
```

## Sample rate, block size, latency

No latency and no effect on audio. Ballistics are in dB per second, so they hold at any rate; the granularity is the block the plugin pushes (Athanor and Adept: one push per host call; Azoth's hit detector: 64-sample steps).

## State and reset

`PeakMeter::reset()`, `HitDetector::reset()`, `GainHold::reset()` return to the floor / zero. The plugins reset all their meters when METERS switches and after a program or state load (Athanor: [`resetDisplays`](../../Athanor/src/Athanor.cpp#L270)).

## Design notes

These meters are the suite's own. ECHO has no meter law of its own: it reports block peaks and the plugin applies these ballistics (see [echo.md](echo.md#design-notes)).

## Porting notes

- A desktop port can run these on the audio thread exactly as here and hand `level()` / `hold()` to the editor through atomics, polled by a UI timer, instead of publishing them as host parameters. Keep the per-block push so the meters move the same way.
- The values are dB floats; the MPC skins quantise them for film strips (Athanor's line meters 1 dB steps from −60 to 0, the clip meter 0.5 dB steps from 0 to 24, the header meters the MPC's own Meter widget over −60 … +6 dB).
- The comment at the top of `meters.h` still points to `Punchline.cpp`, a retired plugin that is no longer in the repository; the Athanor, Azoth, Adept and Calcinator sources are the live examples.

## Tests

No dedicated test. Azoth's [acceptance_test.cpp](../../Azoth/tests/acceptance_test.cpp) checks that switching METERS never changes the audio and that its displays are read-only parameters; Athanor's checks that the Scene clock rests with METERS off (the meters share that switch).
