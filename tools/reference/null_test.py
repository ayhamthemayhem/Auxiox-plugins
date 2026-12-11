#!/usr/bin/env python3
"""Null-test a port's render against an Auxiox reference render.

    python3 tools/reference/null_test.py reference/Adept/03-loud-and-clear.wav my-port/03.wav
    python3 tools/reference/null_test.py reference/Adept my-port-renders/      # every program

Both files must be stereo WAVs (32-bit float, or 16/24-bit PCM) at the same sample rate.
It subtracts the port from the reference and prints the residual's peak and RMS in dBFS,
overall and per section of the test signal (drums, sweep, noise, tail). A port whose
residual RMS stays below --limit (default −90 dBFS) in every section passes: the same
DSP code on another compiler or CPU nulls far deeper (the MPC build at -O0 against -O2:
−110 dBFS or below). docs/sound-reference.md explains how to read the numbers.

--offset N shifts the port by N samples (positive = the port is late), for a port that
reports a different latency. Standard library only; no numpy needed.
"""
import argparse
import array
import math
import os
import struct
import sys

SECTIONS = [("drums", 0.0, 2.0), ("sweep", 2.0, 4.0), ("noise", 4.0, 5.0), ("tail", 5.0, 7.0)]


def read_wav(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        sys.exit(f"{path}: not a WAV file")
    pos, fmt, raw = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
            if fmt[0] == 0xFFFE and len(body) >= 26:            # WAVE_FORMAT_EXTENSIBLE
                fmt = (struct.unpack("<H", body[24:26])[0],) + fmt[1:]
        elif cid == b"data":
            raw = body
        pos += 8 + size + (size & 1)
    if not fmt or raw is None:
        sys.exit(f"{path}: missing fmt or data chunk")
    tag, channels, rate, _, _, bits = fmt
    if channels != 2:
        sys.exit(f"{path}: {channels} channels; stereo expected")
    if tag == 3 and bits == 32:
        samples = array.array("f")
        samples.frombytes(raw[: len(raw) // 4 * 4])
        if sys.byteorder != "little":
            samples.byteswap()
        values = list(samples)
    elif tag == 1 and bits == 16:
        samples = array.array("h")
        samples.frombytes(raw[: len(raw) // 2 * 2])
        if sys.byteorder != "little":
            samples.byteswap()
        values = [v / 32768.0 for v in samples]
    elif tag == 1 and bits == 24:
        values = [int.from_bytes(raw[i:i + 3], "little", signed=True) / 8388608.0
                  for i in range(0, len(raw) - 2, 3)]
    else:
        sys.exit(f"{path}: format {tag}/{bits}-bit not supported (use 32-bit float or 16/24-bit PCM)")
    return rate, values


def db(v):
    return 20.0 * math.log10(v) if v > 0 else float("-inf")


def compare(ref_path, port_path, offset, limit):
    rate_a, a = read_wav(ref_path)
    rate_b, b = read_wav(port_path)
    if rate_a != rate_b:
        sys.exit(f"sample rates differ: {rate_a} vs {rate_b}")
    if offset > 0:
        b = b[2 * offset:]
    elif offset < 0:
        b = [0.0] * (-2 * offset) + b
    frames = min(len(a), len(b)) // 2
    if abs(len(a) - len(b)) > 2 * rate_a // 100:
        print(f"  note: lengths differ ({len(a) // 2} vs {len(b) // 2} frames); comparing the first {frames}")
    worst, rows = float("-inf"), []
    for name, t0, t1 in SECTIONS + [("all", 0.0, frames / rate_a)]:
        i0, i1 = int(t0 * rate_a) * 2, min(int(t1 * rate_a), frames) * 2
        if i1 <= i0:
            continue
        peak, total, ref_total = 0.0, 0.0, 0.0
        for i in range(i0, i1):
            d = a[i] - b[i]
            peak = max(peak, abs(d))
            total += d * d
            ref_total += a[i] * a[i]
        n = i1 - i0
        rms, ref_rms = math.sqrt(total / n), math.sqrt(ref_total / n)
        rows.append((name, db(peak), db(rms), db(ref_rms)))
        if name != "all":
            worst = max(worst, db(rms))
    ok = worst < limit
    print(f"{'PASS' if ok else 'FAIL'}  {os.path.basename(ref_path)}  (worst section residual {worst:.1f} dBFS RMS, limit {limit:.0f})")
    for name, pk, rms, ref in rows:
        print(f"  {name:6s} residual peak {pk:7.1f}  rms {rms:7.1f} dBFS   (reference rms {ref:6.1f})")
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("reference", help="a reference WAV, or a reference/<Plugin> folder")
    ap.add_argument("port", help="the port's WAV, or a folder with files of the same names")
    ap.add_argument("--offset", type=int, default=0, help="samples the port is late by (default 0)")
    ap.add_argument("--limit", type=float, default=-90.0, help="pass if every section's residual RMS is below this (dBFS)")
    args = ap.parse_args()
    if os.path.isdir(args.reference):
        names = sorted(n for n in os.listdir(args.reference) if n.endswith(".wav") and n != "input.wav")
        results = []
        for n in names:
            other = os.path.join(args.port, n)
            if not os.path.exists(other):
                print(f"MISSING  {n}")
                results.append(False)
                continue
            results.append(compare(os.path.join(args.reference, n), other, args.offset, args.limit))
        print(f"\n{sum(results)} of {len(results)} programs pass")
        sys.exit(0 if all(results) else 1)
    sys.exit(0 if compare(args.reference, args.port, args.offset, args.limit) else 1)


if __name__ == "__main__":
    main()
