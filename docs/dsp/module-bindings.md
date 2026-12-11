# Module bindings and display read-outs

Sources: [AuxioxModules/params/module_params.h](../../AuxioxModules/params/module_params.h) (how a module's settings become plugin parameters) and [AuxioxModules/params/display_publisher.h](../../AuxioxModules/params/display_publisher.h) (how the plugin writes the read-outs the screens show) · used by: all four plugins. Adept and Calcinator declare their modules through bindings; Athanor declares the ECHO binding in its own order; Azoth's modules have no binding (its parameters are its own), but it uses the monitor, `displayParam` and text helpers and the whole display publisher.

This page is the pattern every plugin shares. The module pages in this folder list each binding's fields; the plugin pages in [../plugins/](../plugins/) list each plugin's parameter order.

## The pattern

A DSP module (`dsp/<module>.h`) knows nothing about parameters: it takes a `<Module>Settings` struct of plain values. Its **binding** (`params/<module>_params.h`) describes the module's controls once, as numbered **fields**, and converts parameter values into that struct. A plugin declares the fields it wants, in its **own permanent parameter order**, and keeps a `FieldMap` from field number to parameter index. So two plugins can give the same module different parameter numbers, and a field appended to a module later goes at the end of each plugin's list without moving anything.

Once per host block the plugin compares every parameter with its last value; if any moved, it rebuilds the settings struct from the binding and hands it to the module. Read-out parameters (meters, the time in use, the header tag, the Scene frame) go the other way: the plugin writes them from the audio thread and tells the host, which redraws the bound screen widgets.

## Bindings (module_params.h)

### What a binding provides

Each `params/<module>_params.h` (copy-pattern: `filter_params.h`; the largest: [echo_params.h](../../AuxioxModules/params/echo_params.h)) contains:

| Piece | Role |
|---|---|
| `enum Field` | the module's controls in module order; the power switch `kOn` is the last user field; read-only display fields follow it; fields added later are appended after everything, never inserted |
| `using Map = FieldMap<kNumFields>` | field → parameter index (`-1` = not declared) |
| `mpc::Param param(int f)` | the field's descriptor: id, name, kind, range, default, taper |
| `declare(plugin, map, first, last)` | `declareFields`: `addParam(param(f))` for fields `first..last` in field order, recording each index |
| `isDisplay(f)` | true for read-out fields, which the plugin writes and never polls |
| `settings(plugin, map)` | builds the `Settings` struct from the mapped parameters; unmapped fields keep the struct's defaults; no allocation |
| `format(f, plain, out)` | the value text with its unit; returns false for bools and choices (the framework shows On / Off or the choice label) |
| `monitorFlags`, `clearMonitor` | which listen / solo / mute / stop states are on, and a one-call clear (only in modules that have such controls) |

### FieldMap, declareFields, FieldReader

- `FieldMap<N>` ([module_params.h:34](../../AuxioxModules/params/module_params.h#L34)): `int index[N]` initialised to −1; `has(f)` is `index[f] ≥ 0`; `field(paramIndex)` is a linear search back from a parameter index to its field (used by `formatValue`).
- `declareFields` ([module_params.h:51](../../AuxioxModules/params/module_params.h#L51)) declares a contiguous field range in field order. Plugins that need another order or another default call `addParam(binding::param(f))` themselves and fill `map.index[f]`: Athanor walks its own `kOrder` list ([Athanor.cpp:55](../../Athanor/src/Athanor.cpp#L55)); Adept and Calcinator use a local `declareWith(map, param, onField, on)` that declares the fields in field order and sets the power switch's default per plugin (Calcinator's leaves out TAPE's four echo fields, so they stay unmapped and keep the struct's defaults).
- `FieldReader` ([module_params.h:58](../../AuxioxModules/params/module_params.h#L58)) does the conversions inside `settings()`: `f()` copies the plain value (float or double), `i()` takes `lround(plain)` (choices), `b()` takes `plain ≥ 0.5` (bools). Each does nothing for an unmapped field.

### Parameter descriptors and the 0–1 mapping

Descriptors are the SDK framework's `mpc::Param` (`framework/mpc_plugin.h`, one folder above this repository). The host sees a normalised value `n` in 0 … 1; the plugin reads plain values through `toPlain`:

| Constructor | Kind | `toPlain(n)` | `toNormalised(plain)` |
|---|---|---|---|
| `floatParam(id, name, min, max, def, unit, decimals)` | float, linear | `min + (max − min)·n` | `(plain − min)/(max − min)`, plain clamped to the range first |
| `floatParam(…, skew)` with `skew ≠ 1` | float, skewed | `min + (max − min)·n^(1/skew)` | `((plain − min)/(max − min))^skew` |
| `logParam(id, name, min, max, def, unit, decimals)` | float, logarithmic (`min > 0`) | `min·(max/min)^n` | `ln(plain/min)/ln(max/min)` |
| `intParam` | int | `round(min + n·(max − min))` | linear |
| `boolParam(id, name, def)` | bool | `n ≥ 0.5 ? 1 : 0` | `plain ≥ 0.5 ? 1 : 0` |
| `choiceParam(id, name, {labels}, def)` | choice | `clamp(lround(n·(N − 1)), 0, N − 1)` | `plain/(N − 1)` |
| `displayParam(id, name, lo, hi, def)` ([module_params.h:108](../../AuxioxModules/params/module_params.h#L108)) | float, linear, 1 decimal, **not automatable** | linear | linear |

`n` is clamped to 0 … 1 on every write. A reversed range (`min > max`, used for the "Damp" low-passes that darken to the right) maps linearly in the same way. The parameter's `unit` string is empty throughout the suite: the MPC shows the value text and not the unit, so units are part of the text from `format()`.

### Ids, names, ordering

- **Ids** are lower case with a module prefix (`ec_`, `vn_`, `tp_`, `ds_`, `cn_`, `en_`, …); a module's power switch is `<module>_on` (`echo_on`). Ids are what the plugin's saved state stores (see [State](#state-and-programs)), so they are permanent.
- **Names** are at most 12 characters and unique within a plugin; generic words carry the module ("Slap Level", "Tape Noise").
- **Order:** the plugin's parameter order is permanent once it ships: the MPC addresses parameters by index (Q-Links, the skins' `Parameter N` handles, the Knob FX mapping), while the state chunk stores them by id. New parameters, including new read-outs, are appended at the end of the plugin's list. Parameter 0 is a master output level in every suite plugin, because the MPC nudges parameter 0 on every load.

### Power and enable switches

- Every module's binding has a `kOn` field that maps to `Settings.enabled`. The binding's default may differ from the plugin's: Athanor overrides `echo_on` to On ([Athanor.cpp:88](../../Athanor/src/Athanor.cpp#L88)); Adept and Calcinator set each module's default with `declareWith`.
- The module, not the binding, implements power: a crossfade (30 ms unless the module's page in this folder says otherwise), bit-exact bypass when fully off (delayed by the module's constant latency), and a state clear when it switches on from fully off ([MODULES.md](../../AuxioxModules/MODULES.md)).
- Sub-switches inside a module (ECHO's `ec_slap_on`, `ec_dly_on`, `ec_plate_on`; section IN switches elsewhere) are ordinary bool fields read into the settings struct.

### Monitor states and the header tag

`namespace monitor` ([module_params.h:73](../../AuxioxModules/params/module_params.h#L73)) turns solo / mute / listen / stop switches into one read-out, so every page's header can show a tag and one tap clears them:

- Flags `kListen = 1`, `kSolo = 2`, `kMute = 4`, `kStop = 8`.
- `tagCode(active[], n)`: with the plugin's `n` sources listed in chain order, the code is `first active index + 1`, plus `n` for every further active source; 0 when none. Codes run 0 … n². Athanor's six sources (Slap Solo, Slap Mute, Delay Solo, Delay Mute, Plate Solo, Plate Mute) give 0 … 36; "Delay Mute" alone is 4, "Slap Solo" plus two more is 1 + 12 = 13.
- `tagText(code, names, n)`: `names[(code − 1) % n]`, plus `" +k"` with `k = (code − 1)/n`; `"-"` for 0 or out of range.
- `switchOff(plugin, index)`: sets a bool or choice parameter to 0 if it is not already, and notifies the host (audio-thread safe). The header tag's tap is a momentary bool ("Monitor Off"): on its rising edge the plugin calls the bindings' `clearMonitor`, then switches the momentary itself off, so it is never saved pressed.

### Value text

`text::` ([module_params.h:116](../../AuxioxModules/params/module_params.h#L116)) gives every module one format: `signedDb` (`0.0 dB` when |v| < 0.05, else `%+.1f dB`), `db`, `percent` (`%.0f %`), `percent1`, `ms` (`%.1f ms` below 9.95, else `%.0f ms`), `seconds` (`%.2f s` below 0.995, else `%.1f s`), `hz` (`%.1f Hz` below 99.95, `%.0f Hz` below 999.5, `%.2f kHz` below 9995, else `%.1f kHz`), `plain1`. A plugin's `formatValue(index, plain, out)` asks `map.field(index)` and the binding's `format()`; when it returns false the framework's default text is used (On / Off, the choice label, or `%.<decimals>f`).

## Worked example: Slap Time in Athanor

The ECHO field `kSlapTime`, from declaration to sound, screen text and read-out.

1. **Descriptor.** `echo_params::param(kSlapTime)` returns `logParam("ec_slap_time", "Slap Time", 1.0f, 5000.0f, 229.0f, "", 0)` ([echo_params.h:54](../../AuxioxModules/params/echo_params.h#L54)): a logarithmic float from 1 to 5000 ms, default 229 ms.
2. **Declaration.** Athanor's constructor walks `kOrder` (Echo Output, Echo Mix, Echo Input, Slap On, **Slap Time**, …) and calls `addParam(echo_params::param(f))` for each field, storing `echoMap_.index[kSlapTime] = 4` ([Athanor.cpp:85](../../Athanor/src/Athanor.cpp#L85)). Field 3 of the module is parameter 4 of the plugin; field 0 (`kMix`) is parameter 1, and field 2 (`kOutput`) is parameter 0.
3. **Default.** `addParam` stores `toNormalised(229) = ln 229 / ln 5000 = 0.637971`, the value the host sees.
4. **Host to plain.** The host writes a normalised value, say `n = 0.5`; `get(4)` returns `1·5000^0.5 = 70.71 ms`.
5. **Change detection.** At the start of the next `process()` call `pollParameters()` ([Athanor.cpp:207](../../Athanor/src/Athanor.cpp#L207)) compares the normalised value of every non-display parameter with the last one it saw. Parameter 4 moved, so it calls `echo_.setSettings(echo_params::settings(*this, echoMap_))`.
6. **Settings.** `settings()` runs `r.f(kSlapTime, e.slapTime)`: `e.slapTime = get(4) = 70.71`. Every other mapped field is read the same way in the same call ([echo_params.h:143](../../AuxioxModules/params/echo_params.h#L143)).
7. **DSP.** `Echo::setSettings` → `applySettings` → `updateTime`: with Slap Sync off, `syncedMs` clamps to 1 … 5000 ms, and the slap line's delay target becomes `70.71·0.001·fs` samples, which the line's 60 ms smoother glides to ([echo.md](echo.md#tape-delay-lines-slap-and-delay)).
8. **Value text.** When the MPC asks for parameter 4's text, `formatValue(4, 70.71)` finds `echoMap_.field(4) == kSlapTime` and calls `echo_params::format`, which uses `text::ms`: `"71 ms"` ([Athanor.cpp:186](../../Athanor/src/Athanor.cpp#L186)).
9. **Read-out.** The time actually in use (the synced value when Slap Sync is on) is the read-out field `kTime` ("Echo Time", parameter 48, `displayParam` 0 … 5000). Its index is marked as a display so step 5 ignores it, and a `ReadOut` with tolerance 0.49 ms writes `echo_.timeMs()` into it at most 25 times a second ([Athanor.cpp:262](../../Athanor/src/Athanor.cpp#L262)). The SLAP page's strip binds a value label to parameter 48.
10. **A linked control.** `TapePairing` ([echo_params.h:192](../../AuxioxModules/params/echo_params.h#L192)) shows how a binding links two parameters without the DSP knowing: when the user picks a Tape Speed with Sync off, 50 ms later it writes Slap Time = 332 / 166 / 83 ms with `set()` and `notifyHostParameterChanged()`, and the plugin re-polls. A program or state load calls `baseline()` from `reset()`, so a loaded Tape Speed never overwrites a loaded Slap Time.
11. **Programs and state.** A program is a list of plain values by parameter id ([Athanor.cpp:282](../../Athanor/src/Athanor.cpp#L282)): Slapback sets `ec_slap_time` to 110. The state chunk stores `ec_slap_time` with its plain and normalised value.

## Change detection in the plugin

All four plugins follow the same polling loop (Athanor's is [`pollParameters`](../../Athanor/src/Athanor.cpp#L207)):

- It runs once at the start of each `process()` call (and from `prepare()` and `reset()` with `force_` set), never per sample or per internal chunk.
- A `display_[]` mask excludes read-outs, so the plugin's own meter writes do not look like user changes.
- If any other parameter's normalised value differs from `lastNorm_[]`, the whole settings struct is rebuilt and handed to the module (Adept and Calcinator track a dirty flag per module and update only the modules whose parameters moved). Coefficient changes therefore land on host block boundaries.
- The momentary "Monitor Off" is edge-detected here, and the header tag's code is recomputed.

## Read-outs (display_publisher.h)

The MPC draws a film strip or a value label bound to a parameter and redraws it when the plugin reports that parameter as changed (VST2 `audioMasterAutomate`). The plugin therefore writes read-only parameters from the audio thread at the end of `process()`: `set(index, plain)` (an atomic store of the normalised value) followed by `notifyHostParameterChanged(index)`. Redraws load the MPC's screen thread, so the publisher limits how often and how many.

### DisplayPublisher&lt;N&gt; ([display_publisher.h:28](../../AuxioxModules/params/display_publisher.h#L28))

- `slot(k, param, step, rest)`: slot `k` shows parameter `param`; it is re-sent after moving at least `step` (plain units) and its idle value is `rest`.
- `prepare(fs)`: `period = (int)(fs/25)` samples (`kHz = 25`); `reset()`.
- `due(numFrames)`: adds the block's frames to a counter; true (and the counter back to 0) once it reaches `period`. So updates come at most every 40 ms, on block boundaries.
- `publish(plugin, v[N], live, budget = 8)`: starting at a rotating slot (`turn`, advanced by one each update), for each slot: `x = live ? v[k] : rest[k]`; `set(param, x)` always; notify the host only if `|x − sent| ≥ step` or `x` has just reached `rest`; at most `budget` notifications per update, the rest wait (and are flagged pending). With `live = false` (METERS off) it publishes the rest values and stops once they have all been sent.
- `reset()` sets every `sent` to 1e30 (so everything is re-sent) and clears the idle latch.

### ReadOut ([display_publisher.h:100](../../AuxioxModules/params/display_publisher.h#L100))

A single value sent whenever it moves by more than `tolerance`, meters on or off: Athanor's Echo Time and Delay Now (0.49 ms) and the header tag (`Monitor`, 0.5). `reset()` forces the next send.

### Header tag, meters, times: what Athanor publishes

| When | What | How |
|---|---|---|
| every `process()` call, METERS on | In / Out peaks of the call, the echo's line peaks and clip ratio pushed into `PeakMeter`s | [meters.md](meters.md) |
| every 1/25 s (`due`) | Echo Time (#48), Delay Now (#49) | `ReadOut`, tolerance 0.49 ms, also with METERS off |
| every 1/25 s | Monitor (#59), the header tag's code | `ReadOut`, tolerance 0.5, also with METERS off |
| every 1/25 s | In Level, In Hold, Out Level, Out Hold (#55–58), step 0.5 dB, rest −60; Slap, Delay, Plate Meter (#50–52), step 1 dB, rest −60; Echo Clip (#53), step 0.25 dB, rest 0 | `DisplayPublisher<8>`; rest values once when METERS goes off |
| every `process()` call, METERS on | Scene (#62) | `SceneClock::tick`, only when the frame changes |
| never (since 1.1.0) | Anim (#61) | stays at 0 |

### FrameClock: the Anim parameter ([display_publisher.h:122](../../AuxioxModules/params/display_publisher.h#L122))

The MPC One ignores a film strip's `animated` flag and always shows the frame its parameter selects, so the suite animated its art windows by stepping a read-only parameter itself. `FrameClock` steps `param` through `0 … frames − 1` (16 frames), `kFps = 8` times a second (`period = (int)(fs/8)` samples, counted in whole blocks), while `run` is true, writing and notifying on every step. All four plugins appended **Anim** in 1.0.1 and stepped it while METERS was on. Since 1.1.0 no plugin calls `tick()`: the `FrameClock` member stays only so its parameter keeps its index, and Anim stays at its default 0.

### SceneClock: the Scene parameter ([display_publisher.h:183](../../AuxioxModules/params/display_publisher.h#L183))

One read-only parameter, `displayParam("scene", "Scene", 0, 19, 16)`, appended last in each plugin (Adept #85, Athanor #62, Azoth #54, Calcinator #130), whose value is the frame every art window shows:

| Frames | Scene | Rate | Behaviour |
|---|---|---|---|
| 0 … 7 | LOOP | 6 fps (`period = (long)(fs/6)`) | while audio plays; a 1.33 s loop; its phase holds still during a HIT |
| 8 … 15 | HIT | 8 fps (`fs/8`) | on an onset; plays once, then back to LOOP where it left off |
| 16 … 19 | REST | 2 fps (`fs/2`) | after more than 2 s of silence; a 2 s loop; also the state after `prepare()` |

`tick(plugin, inputPeak, numFrames, run)`, once per `process()` call at its end, with `inputPeak` = max |x| of the call's **input** over both channels (Athanor: the IN meter's peak, before the Input gain):

```
if param < 0 || !run || n ≤ 0: return                    // METERS off: no state change, nothing sent
pk = clamp(inputPeak, 0, 16)  (NaN → 0)
onset = pk > 0.02 (−34 dBFS) && pk > 2·slow && sinceOnset ≥ holdOff (0.12 s)
slow += (pk − slow)·(1 − exp(−n/((pk > slow ? 0.2 : 0.4)·fs)))       // follower, judged before this update
sinceOnset = onset ? n : min(sinceOnset + n, holdOff)
silence = pk < 0.001 (−60 dBFS) ? min(silence + n, restAfter + 1) : 0     // restAfter = 2 s
if REST:                       if pk ≥ 0.0031623 (−50 dBFS): LOOP     // LOOP resumes its own phase
else if silence > restAfter:   REST, restFrame = 0, restClock = 0
if onset && scene != REST && (scene != HIT || hitFrame ≥ 3): HIT, hitFrame = 0, hitClock = 0
advance the current scene's clock by n samples: steps = clock/period, clock −= steps·period
  LOOP: loopFrame = (loopFrame + steps) % 8;  REST: restFrame = (restFrame + steps) % 4
  HIT:  if steps ≥ 8 − hitFrame: LOOP, hitFrame = 0  else hitFrame += steps
frame = LOOP ? loopFrame : HIT ? 8 + hitFrame : 16 + restFrame
if lround(get(param)) != frame: setNormalised(param, normalised(frame)); notify host
```

- A new onset restarts HIT only from its 4th frame (11) on (`kRestartFrom = 3`), so a kick every half second gives one bark per kick, not a stutter.
- `normalised(f)`: `toNormalised(f)` (= f/19), nudged up one float step (`nextafter`) where `min + n·(max − min)` lands below `f` (frames 3, 6, 7, 11, 12, 14, 17), so a host that truncates `value·19` shows the same frame as one that rounds.
- `adopt(value)` (from the plugin's `reset()`): continue from the frame the parameter holds after a program or state load: that scene and frame, its clock from 0, the next onset held off 0.12 s; the follower and silence timer are kept. So a project opens on its saved frame.
- `reset()` (from `prepare()`): REST at frame 16, all clocks, the follower and the silence timer cleared.
- Constant work per call (one `exp`), no allocation.

### When the writes happen

Everything above runs at the **end** of `process()`, after the audio: the parameters' atomics are written on the audio thread and the host is notified from the audio thread (`audioMasterAutomate`, which is how the MPC learns to redraw). Nothing writes a read-out from any other thread. After a program or state load the plugin's `reset()` resets the meters and publishers (everything is re-sent) and calls `scene_.adopt()`.

## State and programs

- The state chunk is the SDK framework's (`internalSaveState` in `framework/mpc_plugin.h`): `"MPCP"`, version 2, the parameter count, then per parameter its id (length-prefixed), plain value and normalised value, then an extra-state block (empty in Athanor). On load each id is matched by name; the normalised value is used when it agrees with the plain value, otherwise the plain value. Read-outs are saved like any parameter (Scene's saved frame is what `adopt()` picks up).
- Programs are full lists of plain values in parameter order, built from every parameter's default plus the changes the program names by id ([Athanor.cpp:282](../../Athanor/src/Athanor.cpp#L282)). `setProgram` writes them all, then the framework calls `reset()` on the audio thread before the next block.

## What a port does instead

- **Parameters:** declare the same parameters, in the same order, with the same ids, ranges, defaults and tapers (the mapping table above), so programs, saved values and automation curves mean the same thing. In JUCE: `AudioParameterFloat` with a `NormalisableRange` built from the formulas above (log: `convertFrom0to1 = min·(max/min)^n`; skew 0.5: `min + (max − min)·n²`), `AudioParameterChoice`, `AudioParameterBool`. Use the bindings' `format()` text for `getText` and add text-to-value parsing.
- **Settings:** keep the per-block "rebuild settings when anything moved" model, or update per parameter, but apply changes at block starts to match the MPC's timing in a null test.
- **Read-outs:** do not expose meters, times, the monitor code, Anim or Scene as automatable host parameters. Keep the parameter slots so ids and indices stay compatible (VST3: read-only `kIsReadOnly`; CLAP: no automation flag; AU: read-only), and feed the editor from atomics on a UI timer at about 25–30 Hz instead of `DisplayPublisher`.
- **Animation:** drive the art windows from the editor's own timer; port `SceneClock`'s onset / silence logic to the UI side if the windows should react the same way (it only needs each block's input peak, passed through an atomic). Anim needs nothing.
- **Monitor tag and momentary clear:** ordinary editor state; the clear can call the same switch-off logic on the message thread.

## Tests

- [AuxioxModules/tests/scene_clock_test.cpp](../../AuxioxModules/tests/scene_clock_test.cpp): 65 checks (all passing on 2026-11-30): the parameter (0 … 19, default 16, read-only), the frame layout and rates, every frame read alike by rounding and truncating hosts, silence → REST in 2 … 2.016 s, steady sines give at most one HIT then LOOP at 6 fps, one HIT per burst at 0.5 s spacing, restarts only from frame 11 at 0.2 s spacing, −45 dBFS wakes REST without a HIT and −55 dBFS does not, nothing sent while stopped, one notification exactly per frame change, `adopt()` after loads mid-HIT and in REST; at 44.1 and 48 kHz with random, 32- and 512-frame blocks.
- Each plugin's acceptance test checks its parameter list: every id unique, every name unique and at most 12 characters, the read-outs not automatable, Anim and Scene in place (0 … 15 and 0 … 19, default 16). Athanor's checks the ECHO binding's fields and its appended fields ([athanor.md](../plugins/athanor.md#verification)).
- The SDK host simulator's state round trip checks that every parameter, read-outs included, survives a save and load.
