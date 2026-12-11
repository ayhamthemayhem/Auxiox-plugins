# ECHO

Source: [AuxioxModules/dsp/echo.h](../../AuxioxModules/dsp/echo.h) · binding: [AuxioxModules/params/echo_params.h](../../AuxioxModules/params/echo_params.h) · used by: Athanor ([plugin spec](../plugins/athanor.md))

The retired plugins Punchline and Patina also hosted this module (fields 0 to `kClassicLast`); they are no longer in this repository. Athanor is its only user.

## What it does

A stereo, zero-latency space processor with three lines summed into one output. **SLAP** is a tape-style delay line (time or tempo sync, a sine wow LFO, feedback through a 16 kHz low-pass with a soft ceiling, a fixed tape low-pass and −12 dB trim, then HP and LP). **DELAY** is a second line on the same engine (`echo_detail::TapeLine`) with its own settings and a ping-pong mode. **PLATE** is a mono-in, stereo-out plate reverb: pre-delay, decay-tilt pre-shelves, a fixed 11-band voicing EQ, HP/LP, a 6-line feedback delay network with two diffusion stages, 20-tap early reflections, and a post chorus. The wet sum is crossfaded with the dry signal, raised by a Mix-dependent make-up gain, hard-clipped at a threshold that follows Input, and scaled by Output. The module has a power switch with a 30 ms crossfade; fully off it returns without touching the buffers.

## Signal flow

```mermaid
flowchart LR
  IN["in L/R"] --> GIN["× Input gain"]
  GIN --> X(("x"))
  X --> SL["SLAP TapeLine<br/>delay + wow LFO<br/>loop: LP 16 kHz, soft ceiling"]
  SL --> SLO["tape LP 4 k / 2.5 k / flat<br/>× −12 dB · Slap HP · Slap LP"]
  X --> DL["DELAY TapeLine<br/>ping-pong option"]
  DL --> DLO["tape LP · × −12 dB<br/>Delay HP · Delay LP"]
  SLO -- "gS2P" --> PS(("plate in<br/>½(L+R)"))
  DLO -- "gDl2P" --> PS
  X -- "gD2P: dry, only while no line feeds the plate" --> PS
  PS --> PRE["pre-delay"] --> TILT["RT Low / RT High<br/>pre-shelves"] --> TONE["tone EQ 9 bands, +1 dB<br/>colour EQ 2 bells"] --> PF["Plate HP × 2<br/>Plate LP × 2"] --> ENG["plate engine<br/>6-line FDN + 20 ER taps<br/>mono in, stereo out"]
  ENG --> PL["× Plate Level gain"] --> CHO["chorus (Plate Mod)"]
  CHO --> WET(("wet"))
  SLO -- "gS2O" --> WET
  DLO -- "gDl2O" --> WET
  WET -- "× Mix" --> SUM(("+"))
  X -- "× (1 − Mix)" --> SUM
  SUM --> MK["× make-up(Mix)"] --> CLIP["hard clip ± threshold(Input)"] --> GOUT["× Output gain"] --> PWR["power crossfade 30 ms"] --> OUT["out L/R"]
```

Per sample, in the order of [`Echo::process`](../../AuxioxModules/dsp/echo.h#L669):

1. Advance every smoothed control one step (section [Smoothing](#smoothing)).
2. `x = in × gIn` per channel (Input). `x` is also the dry path.
3. **SLAP:** compute the read position (LFO), read both channels, write `x + fb × LP16k(y)` (soft-ceilinged) into the line, run the read value through tape LP, −12 dB trim, HP and LP → `s[L,R]`. The slap line runs every sample, also while SLAP is off, muted or soloed away.
4. **DELAY** (only while it runs): the same on its own line → `dl[L,R]`; in ping-pong the left line takes `½(xL + xR)`, the right line takes nothing, and each line feeds back the other's output.
5. **Plate input** (only while the plate is audible): one mono sample `½((sL + sR)·gS2P + (dlL + dlR)·gDl2P + (xL + xR)·gD2P)` into the pre-delay line; read it back `preDelay` samples later.
6. Pre-shelves (only at RT Low / RT High index 2), the 9 tone bands, ×1.12202 (+1 dB), the 2 colour bells, Plate HP (two sections), Plate LP (two sections), all in double precision.
7. **Plate engine:** tail (6-line FDN) and early reflections from that mono sample → stereo `pc[L,R]`, then `pc × gPOut` (Plate Level, line power, mute and solo).
8. **Chorus:** both channels written to the chorus lines; when Plate Mod is on (or still fading), two modulated taps through a 100 Hz low shelf are added and the sum scaled by −3 dB, crossfaded in over 20 ms.
9. `wet = pc + s × gS2O (+ dl × gDl2O)`; `y = (wet × wWet + x × wDry) × gMk`; hard clip at `±clip`; `o = y × gOut`.
10. Power crossfade between the untouched input and `o`.

Meter taps ([`Echo::Stats`](../../AuxioxModules/dsp/echo.h#L598)): the slap peak `max(|sL|,|sR|) × slapMeter` (after the line's chain, scaled by its level, mute, solo and power but not by the route trims), the delay peak in the same way, the plate peak after Plate Level and the chorus, and `clipOver = max |y| / clip` before the clipper. They are maxima per block, accumulated until the plugin calls `takeStats()`, and zeroed when the module ends a block fully off.

## Settings and parameters

`EchoSettings` ([echo.h:66](../../AuxioxModules/dsp/echo.h#L66)) holds every control in plain units. The binding ([echo_params.h](../../AuxioxModules/params/echo_params.h)) numbers them as *fields* (`enum Field`, [echo_params.h:25](../../AuxioxModules/params/echo_params.h#L25)); a plugin declares the fields in its own order (see [module-bindings.md](module-bindings.md) and, for Athanor's indices, [athanor.md](../plugins/athanor.md#parameters)).

Host value `n` (0–1) to plain value, from `mpc::Param::toPlain` in the SDK's `framework/mpc_plugin.h`:

| Kind | Formula |
|---|---|
| linear float | `min + (max − min)·n` (a reversed range such as 21 → 3 works the same way) |
| log float (`logParam`) | `min · (max/min)^n` |
| skewed float (skew 0.5) | `min + (max − min)·n²` |
| choice with N entries | `round(n·(N − 1))` |
| bool | `n ≥ 0.5` |

`settings()` ([echo_params.h:143](../../AuxioxModules/params/echo_params.h#L143)) reads only mapped fields: floats as plain values, choices as `lround(plain)`, bools as `plain ≥ 0.5`. Unmapped fields keep the struct defaults.

| Field | id | Name | `EchoSettings` member | Range, default | n → plain | Value text (`format`) |
|---|---|---|---|---|---|---|
| 0 `kMix` | `ec_mix` | Echo Mix | `mix` | 0 … 100 %, 50 | linear | `%.0f %` |
| 1 `kInput` | `ec_in` | Echo Input | `input` | −12 … +12 dB, 0 | linear | `0.0 dB` when \|v\| < 0.05, else `%+.1f dB` |
| 2 `kOutput` | `ec_out` | Echo Output | `output` | −12 … +12 dB, 0 | linear | as Input |
| 3 `kSlapTime` | `ec_slap_time` | Slap Time | `slapTime` | 1 … 5000 ms, 229 | log | `%.1f ms` below 9.95, else `%.0f ms` |
| 4 `kSlapSync` | `ec_slap_sync` | Slap Sync | `slapSync` | Off / On, Off | bool | Off / On |
| 5 `kSlapDiv` | `ec_slap_div` | Slap Div | `slapDiv` | 15 choices, 5 = 1/8 | choice | label |
| 6 `kTape` | `ec_tape` | Tape Speed | `tape` | 7.5 ips / 15 ips / 30 ips, 1 | choice | label |
| 7 `kSlapFb` | `ec_slap_fb` | Slap Fbk | `slapFb` | 0 … 100 %, 17.7 | linear | `%.1f %` |
| 8 `kSlapHP` | `ec_slap_hp` | Slap HP | `slapHP` | 16 … 350 Hz, 16 (off) | log | `Off` at ≤ 16.05, else `%.0f Hz` |
| 9 `kSlapLP` | `ec_slap_lp` | Slap Damp | `slapLP` | 21 … 3 kHz (reversed), 21 (off) | linear `21 − 18n` | `Off` at ≥ 20.95, else `%.1f kHz` |
| 10 `kSlapLvl` | `ec_slap_lvl` | Slap Level | `slapLvl` | −48 … +10 dB, 0 | linear | `-inf dB` at ≤ −47.95, else as Input |
| 11 `kSlapMod` | `ec_slap_mod` | Slap Mod | `slapMod` | 0 … 100, 0 | linear | `Off` below 0.1, else `%.0f %` |
| 12 `kSlap2Plate` | `ec_slap2plate` | Slap>Plate | `slap2Plate` | Off / On, Off | bool | Off / On |
| 13 `kSlap2Out` | `ec_slap2out` | Slap>Out | `slap2Out` | Off / On, On | bool | Off / On |
| 14 `kSendPlate` | `ec_send_plate` | Send Plate | `sendPlate` | −48 … +10 dB, 0 | linear | as Slap Level |
| 15 `kSendOut` | `ec_send_out` | Send Out | `sendOut` | −48 … +10 dB, 0 | linear | as Slap Level |
| 16 `kSlapMute` | `ec_slap_mute` | Slap Mute | `slapMute` | Off / On, Off | bool | Off / On |
| 17 `kSlapSolo` | `ec_slap_solo` | Slap Solo | `slapSolo` | Off / On, Off | bool | Off / On |
| 18 `kPreDelay` | `ec_predelay` | Pre-Delay | `preDelay` | 0 … 1000 ms, 150 | skew 0.5: `1000·n²` | `%.0f ms` |
| 19 `kPlateRT` | `ec_plate_rt` | Plate RT | `plateRT` | 0.1 … 20 s, 2.0 | log | `%.2f s` below 0.995, else `%.1f s` |
| 20 `kRtLow` | `ec_rt_low` | RT Low | `rtLow` | x0.25 / x1 / x4, 0 | choice | label |
| 21 `kRtHigh` | `ec_rt_high` | RT High | `rtHigh` | x0.25 / x1 / x4, 1 | choice | label |
| 22 `kPlateHP` | `ec_plate_hp` | Plate HP | `plateHP` | 16 … 500 Hz, 16 (off) | log | as Slap HP |
| 23 `kPlateLP` | `ec_plate_lp` | Plate Damp | `plateLP` | 21 … 1 kHz (reversed), 21 (off) | linear `21 − 20n` | as Slap Damp |
| 24 `kPlateLvl` | `ec_plate_lvl` | Plate Level | `plateLvl` | −48 … +10 dB, 0 | linear | as Slap Level |
| 25 `kPlateMod` | `ec_plate_mod` | Plate Mod | `plateMod` | 0 … 100, 0 | linear | as Slap Mod |
| 26 `kPlateMute` | `ec_plate_mute` | Plate Mute | `plateMute` | Off / On, Off | bool | Off / On |
| 27 `kPlateSolo` | `ec_plate_solo` | Plate Solo | `plateSolo` | Off / On, Off | bool | Off / On |
| 28 `kOn` | `echo_on` | Echo | `enabled` | Off / On, **Off** in the binding (Athanor declares it On) | bool | Off / On |
| 29 `kTime` | `ec_time` | Echo Time | read-out | 0 … 5000 ms, 229 | linear | as Slap Time |
| 30 `kSlapMeter` | `ec_slap_meter` | Slap Meter | read-out | −60 … 0 dB, −60 | linear | `-inf dB` at ≤ −59.95, else `%.1f dB` |
| 31 `kPlateMeter` | `ec_plate_meter` | Plate Meter | read-out | −60 … 0 dB, −60 | linear | as Slap Meter |
| 32 `kClip` | `ec_clip_gr` | Echo Clip | read-out | 0 … 24 dB, 0 | linear | `0.0 dB` below 0.05, else `-%.1f dB` |
| 33 `kDelayTime` | `ec_dly_time` | Delay Time | `delayTime` | 1 … 5000 ms, 375 | log | as Slap Time |
| 34 `kDelaySync` | `ec_dly_sync` | Delay Sync | `delaySync` | Off / On, **On** | bool | Off / On |
| 35 `kDelayDiv` | `ec_dly_div` | Delay Div | `delayDiv` | 15 choices, 8 = 1/4 | choice | label |
| 36 `kDelayTape` | `ec_dly_tape` | Delay Tape | `delayTape` | 7.5 / 15 / 30 ips, 1 | choice | label |
| 37 `kDelayFb` | `ec_dly_fb` | Delay Fbk | `delayFb` | 0 … 100 %, 35 | linear | `%.1f %` |
| 38 `kDelayHP` | `ec_dly_hp` | Delay HP | `delayHP` | 16 … 350 Hz, 16 | log | as Slap HP |
| 39 `kDelayLP` | `ec_dly_lp` | Delay Damp | `delayLP` | 21 … 3 kHz (reversed), 21 | linear `21 − 18n` | as Slap Damp |
| 40 `kDelayLvl` | `ec_dly_lvl` | Delay Level | `delayLvl` | −48 … +10 dB, 0 | linear | as Slap Level |
| 41 `kDelayMod` | `ec_dly_mod` | Delay Mod | `delayMod` | 0 … 100, 0 | linear | as Slap Mod |
| 42 `kDelayPing` | `ec_dly_ping` | Delay Ping | `delayPing` | Off / On, Off | bool | Off / On |
| 43 `kDelay2Plate` | `ec_dly2plate` | Delay>Plate | `delay2Plate` | Off / On, Off | bool | Off / On |
| 44 `kDelay2Out` | `ec_dly2out` | Delay>Out | `delay2Out` | Off / On, On | bool | Off / On |
| 45 `kDSendPlate` | `ec_dsend_plate` | DPlate Trim | `dSendPlate` | −48 … +10 dB, 0 | linear | as Slap Level |
| 46 `kDSendOut` | `ec_dsend_out` | DOut Trim | `dSendOut` | −48 … +10 dB, 0 | linear | as Slap Level |
| 47 `kDelayMute` | `ec_dly_mute` | Delay Mute | `delayMute` | Off / On, Off | bool | Off / On |
| 48 `kDelaySolo` | `ec_dly_solo` | Delay Solo | `delaySolo` | Off / On, Off | bool | Off / On |
| 49 `kSlapOn` | `ec_slap_on` | Slap On | `slapOn` | Off / On, On | bool | Off / On |
| 50 `kDelayOn` | `ec_dly_on` | Delay On | `delayOn` | Off / On, Off | bool | Off / On |
| 51 `kPlateOn` | `ec_plate_on` | Plate On | `plateOn` | Off / On, On | bool | Off / On |
| 52 `kDelayNow` | `ec_dly_now` | Delay Now | read-out | 0 … 5000 ms, 375 | linear | as Slap Time |
| 53 `kDelayMeter` | `ec_dly_meter` | Delay Meter | read-out | −60 … 0 dB, −60 | linear | as Slap Meter |

Division labels (fields 5 and 35), index 0–14: `1/16T 1/32D 1/16 1/8T 1/16D 1/8 1/4T 1/8D 1/4 1/2T 1/4D 1/2 1/1T 1/2D 1 bar`. Read-outs (`isDisplay`, [echo_params.h:116](../../AuxioxModules/params/echo_params.h#L116)) are fields 29–32, 52 and 53: `displayParam`s (not automatable, 1 decimal) that the plugin writes. Fields 33–53 were appended for Athanor after `kClassicLast = kClip` (32); a plugin that declares only 0–32 gets the classic ECHO (no DELAY, all line powers at their defaults).

### Binding helpers

- `TapePairing` ([echo_params.h:192](../../AuxioxModules/params/echo_params.h#L192)): when the user picks a **Tape Speed** (field 6) while Slap Sync is off and Slap Time did not move in the same parameter poll, it waits `kPairSec = 0.05` s (`(int)(0.05·sampleRate)` samples, counted in whole host blocks), then writes Slap Time = 332 / 166 / 83 ms (`kTapeTimeMs[tape]`) and notifies the host. A Slap Time change in between, a `baseline()` call (the plugin calls it from `prepare()` and `reset()`, so programs and state loads never pair) or Sync turning on cancels it. With Sync on a Tape Speed choice changes tone only. Delay Tape never moves Delay Time.
- `monitorFlags`, `lineMonitor`, `clearMonitor` ([echo_params.h:119](../../AuxioxModules/params/echo_params.h#L119)–[141](../../AuxioxModules/params/echo_params.h#L141)): which solos and mutes are on (all report nothing while `echo_on` is off), and a one-call "every solo and mute off".

## Algorithm, stage by stage

### Numeric conventions

- Audio samples, delay buffers, smoothers, gains, the plate engine and the chorus are `float`.
- Every biquad (`echo_detail::Bq`, [echo.h:166](../../AuxioxModules/dsp/echo.h#L166)) designs its coefficients **and runs** in `double` (transposed direct form II, `a0 = 1`): `y = b0·x + z1; z1 = b1·x − a1·y + z2; z2 = b2·x − a2·y`. The tape line converts its float read to double, filters, and casts back to float; the plate pre-chain (pre-delay output through Plate LP) is one `double` value cast to float before the engine.
- First-order sections (`echo_detail::Fo`, [echo.h:215](../../AuxioxModules/dsp/echo.h#L215)) are designed in double and run in float: `y = b0·x + b1·x[−1] − p·y[−1]`.
- Delay lines (`echo_detail::Line`, [echo.h:245](../../AuxioxModules/dsp/echo.h#L245)) are float ring buffers of a power-of-two size ≥ `maxDelay + 4`. `tap(d)` before `write()` returns the sample written `d` samples ago (so a read-then-write line of delay `d` outputs `x[n − d]`). `tapLinear(d)`: `i = (int)d`, `f = (float)(d − i)`, `a = buf[pos − i]`, `b = buf[pos − i − 1]`, result `a + (b − a)·f` (linear interpolation, no all-pass interpolation anywhere).
- `dbToGain(dB) = 10^(dB/20)` (double `pow`); `dbToGainOff(dB, floor) = 0` when `dB ≤ floor`. `kOffDb = −48`.
- `onePole(ms, fs) = exp(−1/(ms·0.001·fs))`.
- Piecewise-linear laws `law(points, v)` ([echo.h:133](../../AuxioxModules/dsp/echo.h#L133)): hold the first y below the first x and the last y above the last x; otherwise the first segment with `v ≤ x_i` is interpolated linearly. A repeated x is a jump, and at exactly the jump x the **left** value is returned. `kJ = 1e-9` is "the next breakpoint just after".
- The sine LFO table: 1025 floats, `sine_[i] = sin(2π·i/1024)`, `i = 0…1024`; lookup `idx = phase·1024`, `i = (int)idx`, `f = idx − i`, value `sine_[i] + (sine_[i+1] − sine_[i])·f`. Phases are `double` in [0, 1).
- No PRNG is used anywhere in the module.
- No denormal handling inside the module: the SDK framework sets flush-to-zero (ARM FZ bit; x86 FTZ and DAZ) around every `process()` call.

### Control update (`applySettings`, once per settings change)

[`applySettings`](../../AuxioxModules/dsp/echo.h#L814) recomputes every target and every coefficient from `EchoSettings`. It runs from `prepare()` and from every `setSettings()` call; the plugin calls `setSettings()` at the start of a host block whenever any parameter moved. Coefficients (filters, plate decay, LFO rates) change instantly at that block boundary; only the targets listed under [Smoothing](#smoothing) glide.

**Gains and laws:**

| Target | Formula |
|---|---|
| `gIn` | `dbToGain(input)` |
| `gOut` | `dbToGain(output·11/12)`: the ±12 dB control is a ±11 dB stage |
| `wWet`, `wDry` | `m = clamp(mix, 0, 100)/100`; `wWet = m`, `wDry = 1 − m` (linear, not equal-power) |
| `gMk` (make-up) | `dbToGain(law(kMakeupLaw, 100·m))`, points (Mix %, dB): (0, 0), (25.07, 3.0), (50, 6.1), (100, 7.0) |
| `clip` (threshold) | `dbToGain(law(kClipLaw, s))`, `s = 1000·(input + 12)/24`; points (s, dB): (0, 3.0), (750.75, 3.0), (792.79, −0.8), (833.80, −1.9), (874.65, −3.0), (916.90, −4.1), (957.75, −5.0), (1000, −9.0). So +3 dBFS (1.412538) up to Input +6.02 dB, falling to −9 dBFS at +12 dB |

**Routing, levels, solo, mute, line power** (DELAY included):

```
anySolo = slapSolo || plateSolo || delaySolo
ms = (anySolo ? slapSolo : 1) · (slapMute ? 0 : 1) · (slapOn ? 1 : 0)       // each factor 0 or 1
mp = (anySolo ? plateSolo : 1) · (plateMute ? 0 : 1) · (plateOn ? 1 : 0)
md = (anySolo ? delaySolo : 1) · (delayMute ? 0 : 1) · (delayOn ? 1 : 0)
route(on, send)  = (slapLvl  > −48 && send > −48 && on) ? 10^((slapLvl + send)/20)  : 0
routeD(on, send) = (delayLvl > −48 && send > −48 && on) ? 10^((delayLvl + send)/20) : 0
gS2P  = ms · route(slap2Plate, sendPlate)        gS2O  = ms · route(slap2Out, sendOut)
gDl2P = md · routeD(delay2Plate, dSendPlate)     gDl2O = md · routeD(delay2Out, dSendOut)
gD2P  = ((slap2Plate && slapOn) || (delay2Plate && delayOn)) ? 0 : 1          // switches only: not mute, solo or level
gPOut = mp · dbToGainOff(plateLvl, −48)
slapMeter = ms · dbToGainOff(slapLvl, −48)       dlyMeter = md · dbToGainOff(delayLvl, −48)
```

**Plate Level re-voices the engine:** `sp = 1000·(max(−48, plateLvl) + 48)/58`; `tailLvl = dbToGain(−20.2 + 20.2·sp/1000)`; `erLvl = dbToGain(−23.2 + 19.6·sp/1000)`. At 0 dB: tail −3.483 dB (0.669672), early reflections −6.979 dB (0.447749).

**Lines:** `TapeLine::design` for SLAP (`slapFb, tape, slapHP, slapLP, slapMod`) and DELAY (`delayFb, delayTape, delayHP, delayLP, delayMod`), see below.

**Plate:** `preDelay` target `clamp(preDelay, 0, 1000)·0.001·fs` samples; `PlateEngine::setDecay(clamp(plateRT, 0.1, 20), kRtRatio[rtLow], kRtRatio[rtHigh])` with `kRtRatio = {0.25, 1.0, 2.0}`; pre-shelves `tiltLo = shelf1(348 Hz, kRtLowShelfDb[rtLow], low)` and `tiltHi = shelf1(2000 Hz, kRtHighShelfDb[rtHigh], high)` with `kRtLowShelfDb = {0, 0, 3.9}`, `kRtHighShelfDb = {0, 0, 4.0}`, each bypassed while its gain is 0. The label "x4" is therefore ratio 2 plus a +3.9 / +4.0 dB pre-shelf. Plate HP: two identical Butterworth high-pass sections at `plateHP` Hz, on while `plateHP > 16`. Plate LP: two identical Butterworth low-pass sections at `plateLP·1000` Hz, on while `plateLP < 21`.

**Chorus:** `pm = 10·plateMod`; on while `pm ≥ 1.001`; depth `law(kPlateDepthLaw, pm)` ms, base delays `law(kTap1BaseLaw, pm)` and `law(kTap2BaseLaw, pm)` ms, rate `law(kPlateRateLaw, pm)` Hz (laws below); `choMaxD = 0.030·fs − 2` samples.

Finally `updateTime(lastBpm)` sets both lines' delay targets.

### Smoothing

All smoothers are one-pole, `cur = tgt + (cur − tgt)·c`, advanced once per sample ([`Sm`](../../AuxioxModules/dsp/echo.h#L278)). At the start of every `process()` call, `settleAll()` snaps gains within 1e-5 and delays/depths within 1e-3 samples of their target.

| Smoother | Coefficient | Time constant | Notes |
|---|---|---|---|
| `gIn gOut gMk wWet wDry clip gS2P gS2O gD2P gPOut tailLvl erLvl slapMeter`, slap LFO depth, chorus depth, both chorus base delays | `c20 = onePole(20 ms)` (0.998866856 at 44.1 kHz) | 20 ms | every sample |
| `gDl2P gDl2O dlyMeter`, DELAY LFO depth | `c20` | 20 ms | advanced **only while DELAY runs** |
| SLAP delay time, DELAY delay time (in samples) | `onePole(60 ms)` (0.999622166) | 60 ms | a time change glides, bending pitch like a tape machine |
| pre-delay (samples) | `onePole(50 ms)` (0.999546587) | 50 ms | |
| chorus wet amount `choMix` | linear, `1/(0.020·fs)` per sample | 20 ms ramp | toward 1 while Plate Mod is on, 0 while off |
| module power `power` | linear, `1/(0.030·fs)` per sample | 30 ms ramp | |

### Tape delay lines (SLAP and DELAY)

`echo_detail::TapeLine` ([echo.h:506](../../AuxioxModules/dsp/echo.h#L506)): two float lines (L, R), each allocated for `ceil((5000 + 1.4 + 2)·0.001·fs) + 4` samples (220 654 at 44.1 kHz; ring size 262 144). Maximum read delay `maxD = maxDelay − 2` samples.

**Delay time** ([`syncedMs`](../../AuxioxModules/dsp/echo.h#L577)). Manual: `ms = clamp(time, 1, 5000)`. Synced: `t = bpm` if `1 < bpm < 999`, else 120; `ms = round(beats[div]·60000/t)` with `beats = {1/6, 3/16, 1/4, 1/3, 3/8, 1/2, 2/3, 3/4, 1, 4/3, 3/2, 2, 8/3, 3, 4}` quarter notes (round half away from zero, whole milliseconds); while `ms > 5000` and `div > 0` step down one division and recompute; finally clamp to 1 … 5000. The delay target is `ms·0.001·fs` samples, not rounded to whole samples. The module remembers the last valid tempo (`lastBpm`, 120 at construction, never reset) and recomputes both times at the start of every `process()` call, also while the module is off, so the read-outs `timeMs()` and `delayMs()` follow the host tempo. Sync uses only the tempo; nothing is aligned to the song position.

At 120 BPM the 15 divisions give 83, 94, 125, 167, 188, 250, 333, 375, 500, 667, 750, 1000, 1333, 1500, 2000 ms. At 40 BPM "1 bar" (6000 ms) steps down to 1/2D = 4500 ms.

**Wow LFO.** `sm = 10·mod` (0 … 1000). On while `sm ≥ 1.001` (mod ≥ 0.1001). Depth target `law(kSlapDepthLaw, sm)·0.001·fs` samples while on, 0 while off; rate `inc = law(kSlapRateLaw, sm)/fs` cycles per sample.

| Law | Points (s, value) |
|---|---|
| `kSlapDepthLaw` (ms, peak deviation) | (0, 0.1) (249.25, 0.1) (250.70, 0.3) (500, 0.3) (500, 0.5) (750.70, 0.5) (750.70, 0.7) (1000, 0.7) |
| `kSlapRateLaw` (Hz) | (0, 1.01) (250.70, 9.92) (250.70+kJ, 1.04) (500, 9.92) (500+kJ, 1.01) (750.70, 9.92) (750.70+kJ, 0.99) (1000, 9.92) |

So each quarter of the knob is a zone of fixed depth (0.1 / 0.3 / 0.5 / 0.7 ms) in which the rate sweeps from about 1 Hz to 9.92 Hz. Per sample ([`lineDelay`](../../AuxioxModules/dsp/echo.h#L794)): `lfo = sine(phase)` if the smoothed depth ≠ 0, else 0; then `phase += inc` (wrapped) if the LFO is on or the depth is still non-zero; `d = delay + depth·lfo`, clamped to `[1, maxD]`. The LFO is centred on the delay time, and both channels share one phase.

**Per sample, both channels** ([`TapeLine::run`](../../AuxioxModules/dsp/echo.h#L556)):

```
y[ch] = buf[ch].tapLinear(d)                       // both read before either write
in    = ping ? (ch == 0 ? 0.5·(x[0] + x[1]) : 0) : x[ch]
w     = in + fb · fbLp[ch](y[ping ? 1 − ch : ch])  // fb = clamp(fbPct/100, 0, 1)
if |w| > 2:  e = |w| − 2;  w = sign(w) · (2 + e/(1 + e))   // soft ceiling above +6.02 dBFS, asymptote 3.0
buf[ch].write(w)
t = y[ch];  if tapeOn: t = tapeLp[ch](t);  t ·= 0.25118864315095801 (−12 dB)
if hpOn: t = hp[ch](t);  if lpOn: t = lp[ch](t)
out[ch] = t
```

- The feedback low-pass `fbLp` is a 2nd-order Butterworth at 16 kHz (at 44.1 kHz: b0 = b2 = 0.537138814805, b1 = 1.074277629610, a1 = 0.847139184544, a2 = 0.301416074677). It is the only filter inside the loop: the tape low-pass, trim, HP and LP act on the output only, so repeats are not progressively darkened by them. The loop is linear below |w| = 2.
- Tape stage (`kTapeLpHz`): index 0 (7.5 ips) 2nd-order Butterworth low-pass at **4000 Hz**, index 1 (15 ips) at **2500 Hz**, index 2 (30 ips) off. These values are deliberate: 7.5 ips is brighter than 15 ips. The −12 dB trim applies at every speed.
- HP: Butterworth high-pass at `hpHz`, on while `hpHz > 16`. LP: Butterworth low-pass at `lpKHz·1000`, on while `lpKHz < 21`.
- Ping-pong: the left line receives the mono input and the right line's filtered output; the right line receives only the left line's output. An impulse comes out left at `d`, right at `2d`, left at `3d`, … Each channel's `fbLp` filters the signal it feeds back, which in ping-pong is the other channel's.
- SLAP runs every sample regardless of Slap On, mute, solo or level; those only zero its gains, so switching SLAP back on reveals what its line holds.
- DELAY runs while `delayOn` is set or either of its route gains (`gDl2P`, `gDl2O`) has not yet faded to 0 (decided once per block). When it starts running from stopped, its lines and filters are cleared, its LFO phase returns to 0 (`TapeLine::clear`), and its delay and depth smoothers snap to target; switched on during playback, its route gains then fade in from 0 over 20 ms. While stopped it costs nothing and `dl = 0`.

**Design** ([`TapeLine::design`](../../AuxioxModules/dsp/echo.h#L528)) runs with every `applySettings`: the tape low-pass is redesigned only when the speed index changes, HP and LP whenever they are on.

### Plate input and pre-delay

The plate is skipped entirely while it is inaudible: `plateIdle = (gPOut target == 0 && gPOut current == 0)`, decided after `settleAll()` at the start of each block. On the block it becomes idle, the pre-delay, pre-shelves, voicing EQ, HP/LP and the whole engine are cleared, so a plate that comes back (unmute, Plate On, Level above −inf) starts empty. While idle, `pc = 0` and nothing is written to the pre-delay line.

While not idle, one mono float per sample is written to the pre-delay line ([echo.h:727](../../AuxioxModules/dsp/echo.h#L727)):

```
p = 0.5 · ((sL + sR)·gS2P + (dlL + dlR)·gDl2P + (xL + xR)·gD2P)     // the dl term only while DELAY runs
v = pre.tapLinear(preD + 1.0)                                       // after the write: exactly preD samples of delay
```

The pre-delay line holds `ceil((1000 + 2)·0.001·fs) + 4` samples. `preD` is the 50 ms-smoothed pre-delay in samples; changes glide with linear interpolation.

### Pre-shelves, voicing EQ and Plate HP / LP (mono, double)

All before the engine, in this order ([echo.h:730](../../AuxioxModules/dsp/echo.h#L730)): `tiltLo` (only at RT Low index 2), `tiltHi` (only at RT High index 2), `tone[0]` … `tone[8]`, `× toneOut` (`dbToGain(1.0)` = 1.122018), `tone[9]`, `tone[10]`, Plate HP section 1, section 2 (if on), Plate LP section 1, section 2 (if on). Fixed voicing, designed in `prepare()`:

| Stage | Design | f (Hz) | Q | Gain (dB) |
|---|---|---|---|---|
| `tone[0]` | bell | 26 | 5.3 | −6.0 |
| `tone[1]` | 1st-order low shelf | 20 | – | −6.0 |
| `tone[2]` | bell | 82 | 18.7 | −7.0 |
| `tone[3]` | bell | 129 | 39.8 | +1.9 |
| `tone[4]` | bell | 408 | 12.1 | +4.1 |
| `tone[5]` | bell | 1499.7 | 4.2 | −3.4 |
| `tone[6]` | 1st-order high shelf | 134 | – | −4.3 |
| `tone[7]` | Butterworth low-pass | 1499.7 | 1/√2 | – |
| `tone[8]` | bell | 700 | 1.5 | −1.5 |
| (gain) | × 1.122018 | | | +1.0 |
| `tone[9]` (colour) | bell | 300 | 3.9 | −3.0 |
| `tone[10]` (colour) | bell | 4000 | 2.7 | +6.0 |

The Q of the bells is the bandwidth parameter of the Regalia–Mitra design below, not an RBJ Q.

Coefficients at 44.1 kHz (b0, b1, b2, a1, a2), for checking a port:

```
tone[0]  0.998725929484 -1.994877900872 0.996165658696 -1.994877900872 0.994891588181
tone[1]  0.998998142435 -0.996984889144 0               -0.995983031578 0
tone[2]  0.998688869554 -1.995124661347 0.996571959775 -1.995124661347 0.995260829329
tone[3]  1.000276376956 -1.997401972403 0.997463005943 -1.997401972403 0.997739382899
tone[4]  1.006061395860 -1.976559826655 0.973842649978 -1.976559826655 0.979904045838
tone[5]  0.953652252515 -1.674855413517 0.760177253413 -1.674855413517 0.713829505927
tone[6]  0.612425477863 -0.597629812907 0               -0.985204335043 0
tone[7]  0.009887870380  0.019775740761 0.009887870380 -1.699667877882 0.739219359404
tone[8]  0.973712938001 -1.660230094698 0.694808414103 -1.660230094698 0.668521352104
tone[9]  0.990043859753 -1.930055523495 0.941776057817 -1.930055523495 0.931819917570
tone[10] 1.278745720971 -1.212290160945 0.161109045397 -1.212290160945 0.439854766368
```

**Filter designs** (all clamp `f ≤ 0.4999·fs`, `w = 2π·f/fs`):

- `Bq::butter(f, hp)` ([echo.h:179](../../AuxioxModules/dsp/echo.h#L179)): `c = cos w`, `α = sin w/(2·0.70710678118654752)`, `a0 = 1 + α`; low-pass `b0 = b2 = (1 − c)/2/a0`, `b1 = (1 − c)/a0`; high-pass `b0 = b2 = (1 + c)/2/a0`, `b1 = −(1 + c)/a0`; `a1 = −2c/a0`, `a2 = (1 − α)/a0`.
- `Bq::shelf1(f, G, low)` ([echo.h:189](../../AuxioxModules/dsp/echo.h#L189)), first order, identity when `G == 0`: `V = 10^(G/20)`, `r = (V − 1)/(V + 1)`, `k = low ? −r : r`, `p = (k − cos w)/(1 − k·cos w + sin w·√(1 − r²))`, `c = low ? (V − 1)/2 : (1 − V)/2`; `b0 = (1 + V)/2 + c·p`, `b1 = (1 + V)/2·p + c`, `b2 = 0`, `a1 = p`, `a2 = 0`. Low shelf: DC gain V; high shelf: Nyquist gain V.
- `Bq::bell(f, q, G)` ([echo.h:199](../../AuxioxModules/dsp/echo.h#L199)), identity when `G == 0`: if `f/q ≥ fs/3.999` then `q = f·3.999/fs`; `t = tan(min(w/(2q), 1.5))`, `a = (1 − t)/(1 + t)`, `β = −cos w`, `K = 10`; `N = [(1+K)/2 + a(1−K)/2, β(1+a), a(1+K)/2 + (1−K)/2]`, `D = [1, β(1+a), a]`; `V = 10^(G/20)`, `m = (V·K − 1)/((V + 1)(K − 1))`; `num = (1 − m)·D + m·N`, `den = (1 − m)·N + m·D`; `b0..b2 = num/den[0]`, `a1 = den[1]/den[0]`, `a2 = den[2]/den[0]`.
- `Fo::shelfKG(f, K, G, s)` ([echo.h:222](../../AuxioxModules/dsp/echo.h#L222)), first order from the extreme gain K (low shelf DC, high shelf Nyquist) and the gain G at the corner; `s = +1` high shelf, `−1` low shelf. If `|K − 1| ≤ 1e-12`, `p = 0`. Otherwise `w = 2π·min(f/fs, 0.49999999)`, `m = s·(2G² − K² − 1)/(1 − K²)`, `A = cos w − m`, `B = 2 − 2m·cos w`; if `|A| > 1e-15`: `d = √max(0, B² − 4A²)`, `r1 = (−B + d)/(2A)`, `r2 = (−B − d)/(2A)`, `p = |r1| ≤ 1 ? r1 : r2`, and `p = 0` unless `|p| < 1`. Then `b0 = ((1 + K) + s·p·(1 − K))/2`, `b1 = (s·(1 − K) + (1 + K)·p)/2`, run as `y = b0·x + b1·x[−1] − p·y[−1]`.

### Plate engine

`echo_detail::PlateEngine` ([echo.h:289](../../AuxioxModules/dsp/echo.h#L289)): 6 lines, mono in, stereo out.

**Lengths** ([`prepare`](../../AuxioxModules/dsp/echo.h#L294)). `primeBelow(x)` = the largest prime strictly below the integer `x` (trial division), 2 if none.

```
r      = [1.0, 1.20782937117763, 1.29209010195923, 1.44759950944365, 1.63082080620053, 1.82788232431711]
l45    = (int)(fs·0.045);   base = floor(0.711·l45);   p0 = primeBelow(base)
p1     = primeBelow((int)(0.121·base·0.5))                       // 0.121 = dispersion 0.101 + 0.02
len_i  = primeBelow((int)(r_i·p0));   d0_i = primeBelow((int)(p1·r_i));   d1_i = primeBelow((int)(1.20783·p1·r_i))
reorder all three by [0, 2, 4, 1, 3, 5]
seg1_i = max(1, len_i − min(len) + 1)                            // the split point (split ratio 1)
delta  = max(0, min(len at odd positions) − min(len at even positions))
```

| fs | `len` | `seg1` | `d0` | `d1` | `delta` |
|---|---|---|---|---|---|
| 44 100 | 1399 1811 2293 1699 2029 2557 | 1 413 895 301 631 1159 | 79 103 131 97 113 149 | 97 127 157 113 139 181 | 300 |
| 48 000 | 1523 1973 2477 1847 2213 2797 | 1 451 955 325 691 1275 | 83 113 139 103 127 157 | 103 137 173 127 151 193 | 324 |
| 96 000 | 3061 3947 4999 3701 4423 5591 | 1 887 1939 641 1363 2531 | 179 229 293 211 257 317 | 211 281 353 263 313 397 | 640 |

**Decay** ([`setDecay(rt, lfr, hfr)`](../../AuxioxModules/dsp/echo.h#L373); skipped when all three equal the last call's values):

```
att      = −60/(rt·fs)                                   // dB per sample
A1_i     = att·seg1_i;   A2_i = att·(len_i − seg1_i);   A_i = att·(len_i + d0_i + d1_i);   c = max_i A1_i
gLoop_i  = 10^((A1_i − c)/20);   gSplit_i = 10^((A2_i + c)/20)
gRow0_i  = 10^(att·d0_i/20);     gRow1_i  = 10^(att·d1_i/20)
dLo_i    = shelfKG(249 Hz,  K = 10^(((1/lfr) − 1)·A_i/20), G = 10^(((1 − lfr)/(1 + lfr))·A_i/20), s = −1)
dHi_i    = shelfKG(2000 Hz, K = 10^(((1/hfr) − 1)·A_i/20), G = 10^(((1 − hfr)/(1 + hfr))·A_i/20), s = +1)
g_i      = 10^(A_i/20);   gIn = 0.12589 + 0.87411·(1 − max_i g_i);   E = Σ_i 1/(1 − g_i²)
out      = min(1, 1.3/(gIn · E^(rt > 3 ? 0.5 : rt/6)))
chanEven = out·10^(att·delta/20);   chanOdd = out
erAbs_k  = 10^((−60/(rt·2·fs))·erD_k/20)
```

With ratio 1 a damping shelf is the identity (K = 1). Check values at 44.1 kHz, RT 2 s, RT Low x0.25, RT High x1: `gIn = 0.227329`, `chanEven = 0.976778`, `gLoop = 1.000000 0.968248 0.932378 0.976778 0.951856 0.913297`, `gSplit = 0.896221` (all six), `gRow0 = 0.993832 0.991966 0.989793 0.992432 0.991189 0.988398`, `gRow1 = 0.992432 0.990103 0.987779 0.991189 0.989173 0.985924`, `erAbs = 0.997419 0.984574`.

**Per sample** ([`PlateEngine::process`](../../AuxioxModules/dsp/echo.h#L409)), with `in` the voiced mono sample:

```
y_i  = line_i.tap(seg1_i)                                  // split-point outputs, read before any write
tL   = chanEven·(y_0 + y_2 + y_4);   tR = chanOdd·(y_1 + y_3 + y_5)
if delta > 0: offR.write(tR); tR = offR.tap(delta + 1)     // right tail delayed by delta samples
inj  = gIn·in
u_i  = gLoop_i · dHi_i(dLo_i(gSplit_i · line_i.tap(len_i))) + sgn_i·inj,   sgn = [+1, −1, +1, −1, +1, −1]
v_i  = AP(ap0_i, d0_i, 0.596)(u_i);   u_i = gRow0_i · Σ_j M_ij·v_j
v_i  = AP(ap1_i, d1_i, 0.421)(u_i);   u_i = gRow1_i · Σ_j M_ij·v_j
line_i.write(u_i)
```

`AP(line, d, g)(x)`: `w = line.tap(d); v = −g·x + w; line.write(x + g·v); return v` (Schroeder all-pass, `H(z) = (−g + z^−d)/(1 − g·z^−d)`). The diffusion matrix M (row-major, float):

```
-0.64377125 -0.01895164  0.15913290 -0.23515326  0.24494237 -0.66677006
 0.09422685 -0.43569707  0.22344080 -0.08677141 -0.81127452 -0.29269087
 0.12112691  0.70753006 -0.39287093  0.18740385 -0.34174673 -0.42245816
 0.28334939  0.48134766  0.72280218 -0.40572198  0.00586864  0.03049239
-0.40071655  0.16074259  0.45974961  0.74097632 -0.14899244  0.17599350
 0.56669878 -0.22732436  0.19128685  0.43404751  0.37790591 -0.50928907
```

There is no modulation inside the plate engine; it is linear and time-invariant between settings changes.

**Early reflections.** Setup: `erT = max(10, lround(0.070·fs))` (3087 at 44.1 kHz); `e = 10^0.23`; for `n = 1 … 20`: `t = (0.05·n)^e·erT`, `x = min(t/erT, 1)`, `pw = 1/(1 + (0.4·x)^5)`, `g = clamp(0.548 + 0.452·(1 − x^pw), 0, 1)`, position `clamp(lround(t + 1), 1, erT)`. Even `n` go to set A (left) with signs + − + − …, odd `n` to set B (right) with signs − + − + …. At 44.1 kHz (samples / gain):

```
A (L): 63/+0.9909 202/−0.9706 401/+0.9415 652/−0.9046 952/+0.8607 1298/−0.8101 1686/+0.7533 2114/−0.6904 2582/+0.6218 3087/−0.5480
B (R): 20/−0.9972 124/+0.9820 294/−0.9571 520/+0.9240 796/−0.8835 1119/+0.8362 1486/−0.7825 1895/+0.7226 2343/−0.6568 2830/+0.5855
```

Per sample: `eL = Σ gainA_k·er.tap(posA_k)`, `eR = Σ gainB_k·er.tap(posB_k)`, then `er.write(in)` (the un-scaled engine input, not `gIn·in`). Two diffusion stages, `k = 0, 1`, with `erD = [lround(0.0015·fs), lround(0.009·fs)]` (66 and 397 at 44.1 kHz): `a = AP(erAp[k][0], erD_k, 0.57735027)(eL)·erAbs_k`, `b = AP(erAp[k][1], erD_k, 0.57735027)(eR)·erAbs_k`, `eL = 0.70710678·(a − b)`, `eR = 0.70710678·(a + b)`. Then each channel through a first-order high shelf `shelfKG(1437.5 Hz, K = 10^(−6/20), G = √K, s = +1)`.

**Output:** `outL = tailLevel·tL + 0.5·erLevel·eL`, `outR = tailLevel·tR + 0.5·erLevel·eR`, then `× gPOut`.

### Chorus (Plate Mod)

Two float lines of `ceil(0.030·fs) + 4` samples (1327 at 44.1 kHz), written with `pc[L]` and `pc[R]` every sample whatever the chorus state. While `choMix ≠ 0` or the chorus is on ([echo.h:745](../../AuxioxModules/dsp/echo.h#L745)):

```
l      = sine(choPhase);   choPhase += choInc (wrapped)          // one LFO for both taps
sweep  = depth·(1 + l)                                           // 0 … 2·depth: the taps sweep up from their base
d1 = min(base1 + sweep, choMaxD);   d2 = min(base2 + sweep, choMaxD)
t1 = shelf_L(choL.tapLinear(d1 + 1));   t2 = shelf_R(choR.tapLinear(d2 + 1))   // read after the write
cL = 0.70794578·(pc[L] + t1);   cR = 0.70794578·(pc[R] + t2)    // −3 dB engine output
choMix ramps 20 ms toward (on ? 1 : 0);   pc += (c − pc)·choMix
```

Tap 1 reads the left plate channel into the left output, tap 2 the right into the right. The tap shelf is `Bq::shelf1(100 Hz, −3 dB, low)` copied into a float first-order section (at 44.1 kHz: b0 = 0.997547984, b1 = −0.985660613, p = −0.983208597). The phase does not advance while the chorus is fully bypassed; it restarts at 0 only on `clearState()`.

| Law (`s = 10·plateMod`) | Points (s, value) |
|---|---|
| `kPlateDepthLaw` (ms) | (0, 1.4) (250.70, 1.4) (250.70, 0.6) (500, 0.6) (500, 1.4) (750.70, 1.4) (750.70, 2.5) (1000, 2.5) |
| `kPlateRateLaw` (Hz) | (0, 0.05) (250.70, 20.0) (250.70+kJ, 0.05) (500, 20.0) (501.41, 0.05) (750.70, 20.0) (750.70+kJ, 0.05) (1000, 20.0) |
| `kTap1BaseLaw` (ms) | (0, 0.0) (250.70, 1.6) (250.70+kJ, 14.4) (1000, 14.4) |
| `kTap2BaseLaw` (ms) | (0, 0.0) (250.70, 0.0) (250.70+kJ, 14.4) (1000, 14.4) |

Depth and base delays are converted with `·0.001·fs` and smoothed (20 ms) in samples, so a zone change glides. Off (Plate Mod below 0.1001) and fully faded, the chorus is skipped and `pc` passes unchanged.

### Mix, make-up, clipper, output

Per channel ([echo.h:766](../../AuxioxModules/dsp/echo.h#L766)):

```
wet = pc + s·gS2O (+ dl·gDl2O while DELAY runs)
y   = (wet·wWet + x·wDry)·gMk                 // the dry path is x, after the Input gain
over = max(over, |y|/clip)                     // for the Echo Clip read-out
y   = clamp(y, −clip, +clip)                   // hard clip
o   = y·gOut
```

At Init (Mix 50 %) the dry path's gain is `0.5 × 10^(6.1/20) = 1.009183` (+0.08 dB).

### Power

The power target is `enabled`. If the module is fully off (`power == 0`) and its target is off, `process()` returns at once without writing the buffers. Otherwise `power` ramps linearly by `1/(0.030·fs)` per sample; at `power ≥ 1` the output is `o`, else `in + (o − in)·power` (`in` is the original, pre-Input sample). Switching on from fully off clears all state and snaps the smoothers first (`setSettings`), so old tails never return.

## Sample rate, block size, latency

- Latency: 0 samples (no look-ahead; the dry path is the input itself).
- Every length and coefficient derives from `fs` (plate line lengths through the prime search, ER positions, LFO increments, smoothing coefficients). The module is correct at any rate the host gives; Athanor's acceptance test runs it at 44.1, 48 and 96 kHz.
- Any block size works; nothing is block-quantised inside the module except the per-block decisions listed above (settle, plate idle, DELAY run/stop, tempo read). Settings change at the start of the `process()` call that follows `setSettings()`.
- Memory at 44.1 kHz: two tape lines × 2 channels × 262 144 floats, a 65 536-float pre-delay, two 2048-float chorus lines, the plate lines (each a power of two above its length) and the 4096-float ER line, about 4.6 MB in all.

## State and reset

- `prepare(fs)` ([echo.h:606](../../AuxioxModules/dsp/echo.h#L606)) allocates everything, designs the fixed filters, fills the sine table, applies the current settings, clears state and snaps smoothers. It is the only call that allocates.
- `setSettings(s)` recomputes targets and coefficients (no allocation). Power switching on from fully off clears and snaps first.
- `reset()` ([echo.h:654](../../AuxioxModules/dsp/echo.h#L654)) clears all state (both tape lines and their filters, both LFO phases to 0, the chorus lines, shelves and phase, the whole plate path, the stats), snaps every smoother to its target (delay times included, from the last tempo) and sets power straight to `enabled` (no fade). The plugin calls it after a program or state load and on transport resume.
- Not reset: `lastBpm` (the last valid tempo), `plateIdle` and `dlyRunning` (the plate and DELAY start/stop latches).

## Design notes

The header comment at [echo.h:31](../../AuxioxModules/dsp/echo.h#L31) lists the main design choices.

1. **Feedback soft ceiling:** `|w| > 2` is bent to `2 + e/(1 + e)` inside each tape loop, so 100 % feedback stays bounded.
2. **Plate kernel:** one delay line per network line, tapped at the split point for the output and at its end for the feedback; `gSplit` is applied at the end tap; the input is injected *before* the two diffusion stages (injected after them, it would leave the shortest line undiffused one sample later and sound like a discrete echo). There is no 0.29 / 0.71 "density blend" of `v` and `M·v`: it is not energy preserving and would shorten the decay below the set RT.
3. **Early reflections:** tap `t_0` is left out (it would be an undiffused copy of the pre-delayed input); each diffusion stage is a stereo all-pass with coefficient 1/√3, its output scaled by the absorption gain, followed by a 45° rotation.
4. **Plate path order:** the pre-delay, pre-shelves, tone and colour EQ and Plate HP / LP run once, in mono, *before* the engine. The engine takes a mono sum and is LTI, so this is the same response as running the EQ and HP / LP after it in stereo, in exact arithmetic (not bit-identical), at half the filtering cost.
5. **Plate LP:** both sections are active whenever LP is below 21 kHz.
6. **Tape Speed with Sync on** changes tone only and leaves Sync on, so a tone choice never breaks tempo sync; with Sync off it also sets Slap Time (332 / 166 / 83 ms). The pairing waits 50 ms and lives in the binding (`TapePairing`), not the DSP.
7. **Mix crossfade** uses a scale of exactly 1.0 (wet `mix`, dry `1 − mix`). Slap Time is clamped to ≥ 1 ms; 0 ms has no special case.
8. **Decay changes** (Plate RT, RT Low, RT High) take effect instantly at a block boundary, not smoothed or crossfaded.
9. **Plate idle:** a plate that cannot be heard is not computed and is cleared, so unmuting a plate starts from silence.
10. **Additions for Athanor:** the DELAY line (ping-pong, own routes, trims, mute and solo), the three line powers (`slapOn`, `delayOn`, `plateOn`, each acting like a mute), DELAY joining `anySolo`, and the dry-into-plate rule extended to "no line that is on feeds the plate".
11. **Meters:** the module has no meter law: it only reports block peaks, and the plugin runs its own ballistics ([meters.md](meters.md)).

## Porting notes

- **Reuse the header.** `echo.h` is standard C++17 (`<cmath>`, `<cstring>`, `<vector>`) with no framework dependency. A port that compiles it unchanged and drives it the same way should null against the MPC renders to below −90 dBFS ([sound-reference.md](../sound-reference.md)). Only the binding (`echo_params.h`) depends on the SDK's `mpc_plugin.h`.
- **Driving it:** `prepare(fs)` → `setSettings()` at the start of each host block whenever a parameter changed (never mid-block) → `process(L, R, n, bpm)` in place → `takeStats()` for meters. Call `reset()` after a program or state load. To null-test, apply parameter changes at the same block boundaries as the reference renders (128-frame blocks).
- **Enable flush-to-zero** around processing (JUCE `ScopedNoDenormals`), as the SDK does; the tails decay into the denormal range.
- **Tempo:** pass the host tempo each block; when the host has none, pass 120 (the module ignores values outside 1 … 999 and keeps the last valid one). There is no beat-position alignment.
- **Do not "fix" the voicing:** 7.5 ips at 4 kHz and 15 ips at 2.5 kHz, "x4" as ratio 2 plus a pre-shelf, Output applied as ±11 dB, and the make-up law are deliberate, and the reference renders depend on them.
- **Thresholds:** use the DSP's own on / off tests, not the value text: HP is on above 16.0 Hz (the text says Off up to 16.05), LP is on below 21.0 kHz (the text says Off from 20.95), the LFO and chorus are on from `10·mod ≥ 1.001` (the text says Off below 0.1).
- **The slap line always runs**; the delay line stops and clears; an inaudible plate is cleared. These states change what you hear when a line comes back.
- **Sample-rate change:** `PlateEngine::prepare` recomputes the lengths but calls `setDecay(2.0, 0.25, 1.0)`, which returns early when the cached values are equal. After a re-`prepare` at a new rate with Plate RT 2.0 s, RT Low x0.25 and RT High x1 (the defaults), the decay gains, damping shelves and ER absorption keep the old rate's values (measured: 44.1 → 96 kHz leaves `gIn = 0.227329`, fresh 96 kHz gives 0.227952). A port should invalidate that cache on every prepare; the MPC references never change rate, so this does not affect a null test.
- **CPU:** the plate engine dominates (two 6×6 matrices, 12 first-order shelves, 12 all-passes, 20 ER taps per sample), plus 17 double biquads in the plate path and up to 8 in each tape line. Measured on a Mac at -O2: 72 ns per stereo frame with all three lines on, ping-pong and both modulators on (Athanor acceptance test, 2026-11-30).

## Tests

There is no module test in `AuxioxModules/tests/`; the ECHO is tested through Athanor's [acceptance_test.cpp](../../Athanor/tests/acceptance_test.cpp) (30 checks, all passing on 2026-11-30):

- DELAY time: an impulse's first echo at exactly 250 ms (11 025 samples at 44.1 kHz, 12 000 at 48 kHz), silent before it; 1/4 at 120 BPM lands at 500 ms.
- Ping-pong: first echo only on the left, second only on the right.
- 100 % feedback at 30 ms stays bounded (peak 0.562 over 4 s).
- Delay On off, Slap On off: no output from that line. DELAY into the plate (series) feeds it while the dry does not.
- 3000 blocks of random settings, random block sizes and tempos at 44.1, 48 and 96 kHz: finite and bounded (peaks 3.33, 3.24, 2.66).
- The binding: unique ids, unique names of at most 12 characters, the appended fields after `kClassicLast`.
- CPU (see above).

The acceptance test's header says the classic ECHO (DELAY off) was checked bit-exact against its pre-refactor output with a 16-case golden fingerprint; that fingerprint test is not in this repository.
