# Reference renders and the null test

The reference renders are the sound of the MPC build, written down. Every built-in program of every plugin is rendered through one fixed test signal. A port, or a later change to the DSP, renders the same signal and is subtracted from the reference. What is left over (the residual) shows how far the sound has moved.

| File | Purpose |
|---|---|
| [tools/reference/render_reference.cpp](../tools/reference/render_reference.cpp) | Renders one plugin's programs; compiled once per plugin |
| [tools/reference/render_all.sh](../tools/reference/render_all.sh) | Builds and runs it for all four (or the plugins named) |
| [tools/reference/null_test.py](../tools/reference/null_test.py) | Compares two renders, or two folders of renders; standard-library Python |
| `reference/<Name>/manifest.json` | Committed: version, conditions, and per program the file name, peak, RMS and a 64-bit FNV-1a hash of the samples |
| `reference/<Name>/*.wav` | Not committed (about 2.5 MB each); regenerate them with `render_all.sh` |

## Render

```sh
plugins/tools/reference/render_all.sh                # all four, about 5 seconds
plugins/tools/reference/render_all.sh Calcinator     # one
```

Each plugin gets `reference/<Name>/input.wav`, then `00-init.wav`, `01-…` and so on, one per program, as 32-bit float stereo WAVs at 44.1 kHz, plus `manifest.json`.

## The test signal

The signal is generated in code with its own integer random generator, so the input is identical on every machine. A port should still read `input.wav` rather than regenerate it.

| Time | Content | Level | Exercises |
|---|---|---|---|
| 0–2 s | Drum loop at 120 BPM: kick (150 → 50 Hz glide), snare (190 Hz tone + noise), hats (differentiated noise); the noise is decorrelated between L and R | peak −6.6 dBFS | Transient detectors, compressors, saturation, the limiter, tempo-synced echoes |
| 2–4 s | Logarithmic sine sweep 20 Hz → 20 kHz, R leading L by 0.5 rad | −12 dBFS | EQ curves, filters, aliasing from the oversampled stages, stereo processing |
| 4–5 s | Pink-ish noise (Paul Kellet's economy filter), decorrelated | −20 dBFS RMS | Broadband tone, crossovers, width |
| 5–7 s | Silence | | Tails, echo and plate decay, noise floors (TAPE hiss, VINYL crackle) |

The host conditions are part of the reference. A port must use the same ones:
- 44.1 kHz in blocks of 128 frames.
- The transport playing at 120 BPM from ppq 0.
- Denormals flushed.
- A fresh instance for every program, in this order: construct → `prepare(44100, 512)` → `setProgram(k)` → `reset()` → process.

## Compare

```sh
python3 plugins/tools/reference/null_test.py reference/Adept  my-port/Adept      # every program, by file name
python3 plugins/tools/reference/null_test.py reference/Adept/02-master-glue.wav my-port/02.wav
```

The tool prints the residual's peak and RMS for each section (drums, sweep, noise, tail) and for the whole file, next to the reference's own RMS. A program passes when every section's residual RMS is below `--limit`, by default −90 dBFS. Use `--offset N` if the port is N samples late, because of extra latency on its side.

How to read the residual:

| Residual RMS | Meaning |
|---|---|
| −∞ (bit-identical) | Same code, same compiler and flags, same CPU family |
| below −90 dBFS | Same code; only floating-point rounding differs (another compiler, FMA contraction, another CPU). For scale: the MPC build compiled at `-O0` against `-O2` nulls to between −113 and −182 dBFS on every program |
| −90 to −60 dBFS | The maths differs somewhere: a different filter design or oversampler, smoothing in another place, double vs float. Find it before release |
| above −60 dBFS | A different sound: a wrong mapping, gain stage, chain order or program value |

The section breakdown points to the cause:
- **Drums only:** detectors and time constants.
- **Sweep only:** filters and oversampling.
- **Tail only:** decays and noise generators.

## Facts the references show (1.4.1)

- **Init is transparent in Adept and Azoth:** `00-init.wav` equals `input.wav` bit for bit once shifted by the plugin's latency.
  - Adept: 64 samples (the limiter's look-ahead).
  - Azoth: 95 samples (the HARMONICS look-ahead plus the OUTS FIR).

  Check it with `null_test.py reference/Adept/00-init.wav reference/Adept/input.wav --offset -64`.
- **Athanor's and Calcinator's Init colour the sound on purpose.** In Athanor, SLAP and PLATE are on at Init; in Calcinator, TAPE and VINYL are. Calcinator's **Clean Slate** program switches everything off and is bit-transparent after its latency of 577 samples at 44.1 kHz (`--offset -577`).
- **Every render is deterministic,** including TAPE's hiss and VINYL's crackle: two runs give identical hashes. The noise generators use fixed seeds, and Calcinator saves its distortion seed in the plugin state.
- **The committed manifests were rendered with Apple clang 17 on arm64 (macOS),** at `-O2`. Another compiler or CPU gives different hashes but the same sound: the residual stays below −90 dBFS. Compare by null test, not by hash.

## When the DSP changes

Re-render after any change that touches sound:
- Each plugin's spec, under `## Verification`, says what its acceptance test covers.
- Run `null_test.py` against the previous renders. Keep a copy of the old folder, or check out the previous commit and render it.
- Expect residuals only in the programs the change should affect.
- Commit the new manifests with the change, so the history shows when and how each program's sound moved.
