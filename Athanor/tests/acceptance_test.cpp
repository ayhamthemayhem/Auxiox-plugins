// Athanor acceptance test: the ECHO module's DELAY line and line power (AuxioxModules/dsp/echo.h), and the
// echo binding's appended fields (AuxioxModules/params/echo_params.h). Standalone; from the SDK root:
//
//   c++ -std=c++17 -O2 -Iframework -Iplugins/Athanor/src plugins/Athanor/tests/acceptance_test.cpp \
//       -o plugins/Athanor/build/acceptance_test && plugins/Athanor/build/acceptance_test
//
// The classic ECHO (slap + plate, DELAY off) is checked bit-exact against its pre-refactor output by the
// golden fingerprint kept with the refactor; here: what Athanor adds.

#include "../src/Athanor.cpp"     // the plugin itself (Anim 1.0.1, Scene 1.1.0); it brings echo.h and echo_params.h

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace auxiox;

static int failures = 0, passes = 0;
static void check(bool ok, const char* what, const char* detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? ": " : "", detail);
    (ok ? passes : failures)++;
}

// Only DELAY heard: slap and plate off, wet only.
static EchoSettings delayOnly()
{
    EchoSettings s;
    s.enabled = true;
    s.mix = 100.0f;
    s.slapOn = false;
    s.plateOn = false;
    s.delayOn = true;
    s.delaySync = false;
    s.delayTime = 250.0f;
    s.delayFb = 0.0f;
    s.delayTape = 2;          // 30 ips: no tape low-pass, so the echo's peak sits on the delay
    return s;
}

// Runs an impulse (both channels) through and returns the outputs.
static void impulse(const EchoSettings& s, double fs, int frames, std::vector<float>& L, std::vector<float>& R, bool leftOnly = false)
{
    Echo e;
    e.prepare(fs);
    e.setSettings(s);
    e.reset();
    L.assign((size_t)frames, 0.0f);
    R.assign((size_t)frames, 0.0f);
    L[0] = 1.0f;
    if (!leftOnly) R[0] = 1.0f;
    for (int i = 0; i < frames; i += 256)
    {
        const int n = frames - i < 256 ? frames - i : 256;
        e.process(L.data() + i, R.data() + i, n, 120.0);
    }
}

static int peakIndex(const std::vector<float>& v, int from, int to)
{
    int best = from;
    for (int i = from; i < to && i < (int)v.size(); ++i) if (std::fabs(v[(size_t)i]) > std::fabs(v[(size_t)best])) best = i;
    return best;
}

static double energy(const std::vector<float>& v, int from, int to)
{
    double e = 0.0;
    for (int i = from; i < to && i < (int)v.size(); ++i) e += (double)v[(size_t)i] * v[(size_t)i];
    return e;
}

int main()
{
    char buf[200];
    for (double fs : { 44100.0, 48000.0 })
    {
        // 1. DELAY time: the first echo lands at Delay Time.
        std::vector<float> L, R;
        impulse(delayOnly(), fs, (int)(0.6 * fs), L, R);
        const int expect = (int)std::lround(0.250 * fs);
        const int got = peakIndex(L, 1, (int)(0.5 * fs));
        std::snprintf(buf, sizeof buf, "%.0f Hz: echo at %d samples, expected %d", fs, got, expect);
        check(std::abs(got - expect) <= 2, "DELAY time", buf);

        // 2. Nothing before the echo (the dry path is muted at Mix 100 %, the slap and plate are off).
        std::snprintf(buf, sizeof buf, "%.0f Hz: energy before the echo %.2e", fs, energy(L, 0, expect - 8));
        check(energy(L, 0, expect - 8) < 1e-12, "DELAY only: silent before the first echo", buf);

        // 3. Tempo sync: 1/4 at 120 BPM = 500 ms.
        EchoSettings sync = delayOnly();
        sync.delaySync = true;
        sync.delayDiv = 8;
        impulse(sync, fs, (int)(0.8 * fs), L, R);
        const int expect4 = (int)std::lround(0.5 * fs);
        const int got4 = peakIndex(L, 1, (int)(0.75 * fs));
        std::snprintf(buf, sizeof buf, "%.0f Hz: 1/4 at 120 BPM at %d samples, expected %d", fs, got4, expect4);
        check(std::abs(got4 - expect4) <= 2, "DELAY sync", buf);

        // 4. Ping-pong: the mono input goes out left first, then right.
        EchoSettings ping = delayOnly();
        ping.delayPing = true;
        ping.delayFb = 60.0f;
        impulse(ping, fs, (int)(0.7 * fs), L, R, true);
        const int a0 = (int)(0.2 * fs), a1 = (int)(0.3 * fs), b0 = (int)(0.45 * fs), b1 = (int)(0.55 * fs);
        const double l1 = energy(L, a0, a1), r1 = energy(R, a0, a1), l2 = energy(L, b0, b1), r2 = energy(R, b0, b1);
        std::snprintf(buf, sizeof buf, "%.0f Hz: 1st echo L %.2e R %.2e, 2nd echo L %.2e R %.2e", fs, l1, r1, l2, r2);
        check(l1 > 1e-6 && r1 < 1e-9 && r2 > 1e-7 && l2 < 1e-9, "DELAY ping-pong", buf);

        // 5. Feedback repeats decay; 100 % feedback stays bounded (the soft ceiling in the loop).
        EchoSettings fb = delayOnly();
        fb.delayFb = 100.0f;
        fb.delayTime = 30.0f;
        impulse(fb, fs, (int)(4.0 * fs), L, R);
        float mx = 0.0f;
        bool finite = true;
        for (float v : L) { if (!std::isfinite(v)) finite = false; mx = std::fmax(mx, std::fabs(v)); }
        std::snprintf(buf, sizeof buf, "%.0f Hz: peak %.3f over 4 s at 100 %% feedback", fs, mx);
        check(finite && mx < 8.0f, "DELAY feedback stays bounded", buf);

        // 6. Line power: Delay On off = silence from the delay (its routes fade out, then it stops).
        EchoSettings off = delayOnly();
        off.delayOn = false;
        impulse(off, fs, (int)(0.6 * fs), L, R);
        std::snprintf(buf, sizeof buf, "%.0f Hz: energy %.2e", fs, energy(L, 0, (int)L.size()));
        check(energy(L, 0, (int)L.size()) < 1e-12, "Delay On off: no delay", buf);

        // 7. DELAY into the plate: with only the plate heard, the delay's route feeds it (and the dry does not).
        EchoSettings toPlate = delayOnly();
        toPlate.plateOn = true;
        toPlate.delay2Plate = true;
        toPlate.delay2Out = false;
        toPlate.preDelay = 0.0f;
        impulse(toPlate, fs, (int)(0.6 * fs), L, R);
        const double before = energy(L, 0, expect - 8), after = energy(L, expect, (int)L.size());
        std::snprintf(buf, sizeof buf, "%.0f Hz: plate energy before the echo %.2e, after %.2e", fs, before, after);
        check(before < 1e-9 && after > 1e-5, "DELAY feeds the plate (series)", buf);

        // 8. Slap On off: the slap no longer sounds (classic defaults otherwise, plate off).
        EchoSettings noSlap;
        noSlap.enabled = true; noSlap.mix = 100.0f; noSlap.plateOn = false; noSlap.slapOn = false;
        impulse(noSlap, fs, (int)(0.4 * fs), L, R);
        std::snprintf(buf, sizeof buf, "%.0f Hz: energy %.2e", fs, energy(L, 0, (int)L.size()));
        check(energy(L, 0, (int)L.size()) < 1e-12, "Slap On off: no slap", buf);
    }

    // 9. Random settings every block, random block sizes, three rates: no NaN, Inf or runaway.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Echo e;
        e.prepare(fs);
        uint32_t r = 7u;
        auto rnd = [&r]() { r = r * 1664525u + 1013904223u; return (float)(r >> 8) / 16777216.0f; };
        std::vector<float> L(512), R(512);
        bool ok = true;
        float peak = 0.0f;
        for (int blk = 0; blk < 3000 && ok; ++blk)
        {
            EchoSettings s;
            s.enabled = rnd() > 0.05f;
            s.mix = rnd() * 100.0f; s.input = rnd() * 24.0f - 12.0f; s.output = rnd() * 24.0f - 12.0f;
            s.slapOn = rnd() > 0.3f; s.delayOn = rnd() > 0.3f; s.plateOn = rnd() > 0.3f;
            s.slapTime = 1.0f + rnd() * 4999.0f; s.slapSync = rnd() > 0.5f; s.slapDiv = (int)(rnd() * 15.0f);
            s.delayTime = 1.0f + rnd() * 4999.0f; s.delaySync = rnd() > 0.5f; s.delayDiv = (int)(rnd() * 15.0f);
            s.tape = (int)(rnd() * 3.0f); s.delayTape = (int)(rnd() * 3.0f);
            s.slapFb = rnd() * 100.0f; s.delayFb = rnd() * 100.0f;
            s.slapHP = 16.0f + rnd() * 334.0f; s.delayHP = 16.0f + rnd() * 334.0f;
            s.slapLP = 3.0f + rnd() * 18.0f; s.delayLP = 3.0f + rnd() * 18.0f;
            s.slapMod = rnd() * 100.0f; s.delayMod = rnd() * 100.0f; s.delayPing = rnd() > 0.5f;
            s.slap2Plate = rnd() > 0.5f; s.delay2Plate = rnd() > 0.5f; s.delay2Out = rnd() > 0.3f;
            s.delayLvl = rnd() * 58.0f - 48.0f; s.dSendPlate = rnd() * 58.0f - 48.0f; s.dSendOut = rnd() * 58.0f - 48.0f;
            s.delaySolo = rnd() > 0.9f; s.delayMute = rnd() > 0.9f;
            s.plateRT = 0.1f + rnd() * 19.9f; s.preDelay = rnd() * 1000.0f; s.plateMod = rnd() * 100.0f;
            e.setSettings(s);
            const int n = 1 + (int)(rnd() * 511.0f);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = rnd() * 2.0f - 1.0f; R[(size_t)i] = rnd() * 2.0f - 1.0f; }
            e.process(L.data(), R.data(), n, 60.0 + rnd() * 140.0);
            for (int i = 0; i < n; ++i)
            {
                if (!std::isfinite(L[(size_t)i]) || !std::isfinite(R[(size_t)i])) ok = false;
                peak = std::fmax(peak, std::fmax(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
            }
        }
        std::snprintf(buf, sizeof buf, "%.0f Hz: 3000 blocks, peak %.2f", fs, peak);
        check(ok && peak < 16.0f, "random settings: finite and bounded", buf);
    }

    // 10. The binding: ids unique, names at most 12 characters and unique, every user field mapped by settings().
    {
        std::set<std::string> ids, names;
        bool idsOk = true, namesOk = true;
        for (int f = 0; f < echo_params::kNumFields; ++f)
        {
            const mpc::Param p = echo_params::param(f);
            if (!ids.insert(p.id).second) idsOk = false;
            if (!names.insert(p.name).second || p.name.size() > 12) namesOk = false;
        }
        check(idsOk, "binding: every field id unique");
        check(namesOk, "binding: every name unique and at most 12 characters");
        check(echo_params::kClassicLast == echo_params::kClip && echo_params::kDelayTime == echo_params::kClip + 1,
              "binding: the appended fields come after the classic ones (Punchline, Patina unchanged)");
    }

    // 10b. The art windows: Anim (1.0.1) stays at its default since 1.1.0; Scene (1.1.0, the scene clock,
    //      AuxioxModules/tests/scene_clock_test.cpp) is appended last, read-only, asleep (REST, 16..19) on
    //      silence and awake (LOOP 0..7 or HIT 8..15) with audio while METERS is on; still with METERS off.
    {
        Athanor p;
        const int sc = p.numParams() - 1, a = sc - 1;
        std::snprintf(buf, sizeof buf, "%d parameters", p.numParams());
        check(p.numParams() == 63, "parameter count (1.1.0: 62 + Scene)", buf);
        check(p.param(a).id == "anim" && p.param(a - 1).id == "monitor_clear" && p.param(a).min == 0.0f
              && p.param(a).max == 15.0f && !p.param(a).automatable, "Anim (#61, 0..15, read-only, 1.0.1) after Monitor Off");
        check(sc == 62 && p.param(sc).id == "scene" && p.param(sc).name == "Scene" && p.param(sc).min == 0.0f
              && p.param(sc).max == 19.0f && p.param(sc).def == 16.0f && !p.param(sc).automatable,
              "Scene (#62, 0..19, default 16 = asleep, read-only) is appended last, after Anim");
        std::string txt;
        bool programsAtDefault = true;
        for (int k = 0; k < p.numPrograms(); ++k)
        {
            p.setProgram(k);
            if (p.get(sc) != 16.0f || p.get(a) != 0.0f) programsAtDefault = false;
        }
        check(!p.formatValue(sc, 3.0f, txt) && !p.formatValue(a, 3.0f, txt) && programsAtDefault,
              "Scene is a display like Anim: no value text, every program leaves it at its default");
        for (int meters = 1; meters >= 0; --meters)
        {
            Athanor q;
            for (int i = 0; i < q.numParams(); ++i) if (q.param(i).id == "meters") q.set(i, (float)meters);
            q.prepare(44100.0, 512);
            q.reset();
            std::vector<float> L(512, 0.0f), R(512, 0.0f);
            bool restWhileSilent = true, awake = false, exact = true, animStill = true;
            const int silent = 44100 / 256, total = 3 * 44100 / 256;   // 1 s of silence, then 2 s of a hit every 0.5 s
            for (int b = 0; b < total; ++b)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const long t = (long)(b - silent) * 256 + i;      // samples since the hits began
                    const double u = (double)(t % 22050) / 44100.0;
                    L[(size_t)i] = R[(size_t)i] = b < silent ? 0.0f : (float)(0.5 * std::exp(-u / 0.08) * std::sin(2.0 * 3.14159265358979 * 60.0 * u));
                }
                const float* ins[2] = { L.data(), R.data() };
                float* outs[2] = { L.data(), R.data() };
                mpc::ProcessContext ctx;
                ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2;
                ctx.numFrames = 256; ctx.sampleRate = 44100.0;
                q.process(ctx);
                const float v = q.get(sc);
                if (b < silent && (v < 16.0f || v > 19.0f)) restWhileSilent = false;
                if (b >= silent && v < 16.0f) awake = true;
                if (std::fabs(v - std::round(v)) > 1e-5f || v < 0.0f || v > 19.0f) exact = false;
                if (q.get(a) != 0.0f) animStill = false;
            }
            if (meters)
            {
                check(restWhileSilent && awake && exact, "Scene: REST (16..19) on silence, out of REST with audio, every value a frame");
                check(animStill, "Anim stands at its default (0) with METERS on (Scene drives the windows since 1.1.0)");
            }
            else check(q.get(sc) == 16.0f && animStill, "METERS off: Scene stays asleep (16) through the hits, no redraws");
        }
    }

    // 11. CPU: ns per stereo frame, all three lines on (defaults otherwise).
    {
        Echo e;
        e.prepare(44100.0);
        EchoSettings s;
        s.enabled = true; s.delayOn = true; s.delayPing = true; s.slap2Plate = true; s.delay2Plate = true;
        s.slapMod = 40.0f; s.delayMod = 40.0f; s.plateMod = 30.0f;
        e.setSettings(s);
        e.reset();
        std::vector<float> L(256), R(256);
        uint32_t r = 3u;
        for (int i = 0; i < 256; ++i) { r = r * 1664525u + 1013904223u; L[(size_t)i] = R[(size_t)i] = ((int)(r >> 9) - (1 << 22)) * 1e-7f; }
        const int blocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) e.process(L.data(), R.data(), 256, 120.0);
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (blocks * 256.0);
        std::snprintf(buf, sizeof buf, "%.0f ns per stereo frame with slap, delay (ping-pong) and plate on", ns);
        check(ns < 400.0, "CPU", buf);
    }

    std::printf("Result: %s (%d passed, %d failed)\n", failures ? "FAIL" : "PASS", passes, failures);
    return failures ? 1 : 0;
}
