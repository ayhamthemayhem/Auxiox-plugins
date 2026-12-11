// Azoth acceptance test: what Azoth adds around the shared modules (SHAPER, HARMONICS, OUTS, tested with
// Punchline): the chain wiring, the latency-matched Mix, Input and Output, LISTEN and the header tag, the
// programs, the parameter list, robustness and CPU. Standalone; from the SDK root:
//
//   c++ -std=c++17 -O2 -Iframework -Iplugins/Azoth/src plugins/Azoth/tests/acceptance_test.cpp \
//       -o plugins/Azoth/build/acceptance_test && plugins/Azoth/build/acceptance_test
//
// Exit code 0 = all checks pass.

#include "../src/Azoth.cpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace {

int g_failures = 0, g_passes = 0;
void check(bool ok, const char* what, const char* detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? ": " : "", detail);
    (ok ? g_passes : g_failures)++;
}

using Buf = std::vector<float>;
constexpr size_t kLat = (size_t)kChainLatency;

// Drum-like hits (noise + low sine, exponential decays) over a -90 dBFS noise floor.
void makeDrums(double fs, double seconds, Buf& L, Buf& R, unsigned seed = 7)
{
    const size_t n = (size_t)(fs * seconds);
    L.assign(n, 0.0f); R.assign(n, 0.0f);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);
    const size_t hop = (size_t)(fs * 0.25);
    double amp = 0.5, t0 = 0.0, ph = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        if (i % hop == 0) { amp = std::pow(10.0, (-18.0 + 18.0 * (uni(rng) * 0.5 + 0.5)) / 20.0); t0 = (double)i; ph = 0.0; }
        const double t = ((double)i - t0) / fs;
        ph += 2.0 * M_PI * 80.0 / fs;
        const double body  = amp * std::exp(-t / 0.12) * std::sin(ph);
        const double click = amp * std::exp(-t / 0.015) * uni(rng);
        L[i] = (float)(body + click) + 3e-5f * uni(rng);
        R[i] = (float)(0.8 * body + 1.1 * click) + 3e-5f * uni(rng);
    }
}

// An Azoth driven like the MPC drives it: in-place buffers, fixed blocks.
struct Rig
{
    Azoth p;
    double fs;
    Rig(double sampleRate, std::vector<std::pair<int, float>> params) : fs(sampleRate)
    {
        for (auto& kv : params) p.set(kv.first, kv.second);
        p.prepare(fs, 512);
        p.reset();
    }
    void block(float* L, float* R, int n)
    {
        const float* ins[2] = { L, R };
        float* outs[2] = { L, R };
        mpc::ProcessContext ctx;
        ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2;
        ctx.numFrames = n; ctx.sampleRate = fs;
        ctx.transport.bpm = 120.0; ctx.transport.tempoValid = true;
        mpc::ScopedDenormalsOff ftz;   // what the framework does around process()
        p.process(ctx);
    }
    // The whole signal in blocks; the output keeps the plugin's latency (out[i + 95] answers in[i]).
    void run(const Buf& L, const Buf& R, Buf& oL, Buf& oR, int blockSize = 128)
    {
        oL = L; oR = R;
        for (size_t pos = 0; pos < oL.size(); pos += (size_t)blockSize)
            block(oL.data() + pos, oR.data() + pos, (int)std::min<size_t>((size_t)blockSize, oL.size() - pos));
    }
};

// Largest |out[i + lat] - g * in[i]|.
double maxDiff(const Buf& in, const Buf& out, size_t lat, double g = 1.0)
{
    double d = 0.0;
    for (size_t i = 0; i + lat < out.size(); ++i) d = std::max(d, std::fabs((double)out[i + lat] - g * in[i]));
    return d;
}
bool exactDelay(const Buf& in, const Buf& out, size_t lat)
{
    for (size_t i = 0; i < lat && i < out.size(); ++i) if (out[i] != 0.0f) return false;
    for (size_t i = 0; i + lat < out.size(); ++i) if (out[i + lat] != in[i]) return false;
    return true;
}
double rms(const Buf& v, size_t from = 0)
{
    double e = 0.0;
    for (size_t i = from; i < v.size(); ++i) e += (double)v[i] * v[i];
    return std::sqrt(e / (double)std::max<size_t>(1, v.size() - from));
}

// Hard settings for every module (used where the modules must clearly do something).
std::vector<std::pair<int, float>> everythingOn()
{
    return { { kShaperOn, 1 }, { kAttack, 80 }, { kSustain, -40 }, { kAttShape, 0 }, { kShaperTrim, -3 }, { kGuard, 2 },
             { kHarmOn, 1 }, { kDnLow, 14 }, { kDnLowNote, 6 }, { kDnBody, 8 }, { kDnMagic, 60 }, { kDnFocus, 40 },
             { kDnPunch, 4 }, { kDnStImage, 10 }, { kDnHigh, 5 }, { kDnPusher, 9 }, { kDnMode, 0 },
             { kOutsOn, 1 }, { kOutsModel, 0 }, { kOutsAir, 70 } };
}
std::vector<std::pair<int, float>> allOff()
{
    return { { kShaperOn, 0 }, { kHarmOn, 0 }, { kOutsOn, 0 } };
}

} // namespace

int main()
{
    char buf[240];

    // ---- 1. The parameter list ----------------------------------------------------------------------
    {
        Azoth p;
        std::set<std::string> ids, names;
        bool idsOk = true, namesOk = true;
        for (int i = 0; i < p.numParams(); ++i)
        {
            if (!ids.insert(p.param(i).id).second) idsOk = false;
            if (!names.insert(p.param(i).name).second || p.param(i).name.size() > 12) namesOk = false;
        }
        std::snprintf(buf, sizeof buf, "%d parameters", p.numParams());
        check(p.numParams() == kNumParams && kNumParams == 55, "parameter count (1.1.0: 54 + Scene)", buf);
        check(kAnim == 53 && p.param(52).id == "monitor_clear" && p.param(kAnim).id == "anim" && p.param(kAnim).name == "Anim"
              && p.param(kAnim).min == 0.0f && p.param(kAnim).max == 15.0f && !p.param(kAnim).automatable,
              "Anim (#53, 0..15, read-only, 1.0.1) after Monitor Off");
        check(kScene == 54 && kScene == p.numParams() - 1 && p.param(kScene).id == "scene"
              && p.param(kScene).name == "Scene" && p.param(kScene).min == 0.0f && p.param(kScene).max == 19.0f
              && p.param(kScene).def == 16.0f && !p.param(kScene).automatable,
              "Scene (#54, 0..19, default 16 = asleep, read-only) is appended last, after Anim");
        std::string txt;
        check(isDisplayParam(kScene) && isDisplayParam(kAnim) && !p.formatValue(kScene, 3.0f, txt) && !p.formatValue(kAnim, 3.0f, txt),
              "Scene is a display like Anim: the plugin writes it, the settings poll skips it, no value text");
        check(idsOk, "every parameter id unique");
        check(namesOk, "every name unique and at most 12 characters");
        check(p.param(0).id == "output" && p.param(0).def == 0.0f, "parameter 0 is the master Output at 0 dB (harmless when nudged)");
        // plugin.json's MPC Sample Knob FX mapping points at these.
        check(p.param(4).name == "Attack" && p.param(8).name == "Sustain" && p.param(1).name == "Mix"
              && p.param(5).name == "Att Sens" && p.param(6).name == "Att Duration" && p.param(10).name == "Sus Duration",
              "Knob FX indices (4, 8, 1; SHIFT 5, 6, 10) name Attack, Sustain, Mix, Att Sens, Att Duration, Sus Duration");
        bool displaysOk = true;
        for (int i = kGainMeter; i <= kMonitor; ++i) if (p.param(i).automatable) displaysOk = false;
        check(displaysOk, "live displays are read-only (not automatable)");
    }

    for (double fs : { 44100.0, 48000.0 })
    {
        Buf L, R, oL, oR;
        makeDrums(fs, 2.0, L, R);

        // ---- 2. All modules off: an exact 95-sample delay (latency constant, bypasses bit-exact) ----
        {
            Rig rig(fs, allOff());
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz: out[i + %zu] == in[i]", fs, kLat);
            check(exactDelay(L, oL, kLat) && exactDelay(R, oR, kLat), "modules off: exact delay by the reported latency", buf);
        }

        // ---- 3. Mix 0 with every module on hard: exactly the dry signal, delayed ----
        {
            auto ps = everythingOn();
            ps.push_back({ kMix, 0 });
            Rig rig(fs, ps);
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz", fs);
            check(exactDelay(L, oL, kLat) && exactDelay(R, oR, kLat), "Mix 0 %: only the dry signal, bit-exact and aligned", buf);
        }

        // ---- 4. Mix 50 with the modules off: no comb filtering (the dry path is latency-matched) ----
        {
            auto ps = allOff();
            ps.push_back({ kMix, 50 });
            Rig rig(fs, ps);
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz: largest difference %.2e", fs, maxDiff(L, oL, kLat));
            check(maxDiff(L, oL, kLat) < 1e-7 && maxDiff(R, oR, kLat) < 1e-7, "Mix 50 %: dry and wet line up", buf);
        }

        // ---- 5. Wiring: Mix 100 equals SHAPER -> HARMONICS -> OUTS run by hand, bit-exact ----
        {
            Rig rig(fs, everythingOn());
            rig.run(L, R, oL, oR);
            // The modules get the values the plugin holds (after the host's 0..1 round trip: 8 ms reads 7.9999995).
            const Azoth& q = rig.p;
            TransientShaper sh; Densify dn; OutputColour os;
            ShaperSettings s;
            s.output = q.get(kShaperTrim); s.attack = (int)std::lround(q.get(kAttack)); s.attSens = q.get(kAttSens);
            s.attDur = q.get(kAttDur); s.attShape = q.getInt(kAttShape); s.sustain = (int)std::lround(q.get(kSustain));
            s.susSens = q.get(kSusSens); s.susDur = q.get(kSusDur); s.susShape = q.getInt(kSusShape); s.mix = 100.0f;
            s.guard = q.getInt(kGuard); s.ceiling = q.get(kCeiling); s.detHpf = q.get(kDetHpf); s.detLpf = q.get(kDetLpf);
            s.ratioExp = q.get(kRatioExp);
            DensifySettings d;
            d.enabled = true; d.low = q.get(kDnLow); d.lowNote = q.getInt(kDnLowNote); d.body = q.get(kDnBody);
            d.magic = q.get(kDnMagic); d.focus = q.get(kDnFocus); d.punch = q.get(kDnPunch); d.stImage = q.get(kDnStImage);
            d.high = q.get(kDnHigh); d.input = q.get(kDnInput); d.pusher = q.get(kDnPusher); d.output = q.get(kDnOutput);
            d.mode = q.getInt(kDnMode);
            sh.prepare(fs); dn.prepare(fs); os.prepare(fs);
            sh.setSettings(s); dn.setSettings(d); os.setTarget(true, kMpc2000, q.get(kOutsAir));
            sh.reset(); dn.reset(); os.reset();
            Buf hL(L), hR(R);
            for (size_t pos = 0; pos < hL.size(); pos += 128)
            {
                const int n = (int)std::min<size_t>(128, hL.size() - pos);
                sh.process(hL.data() + pos, hR.data() + pos, n);
                dn.process(hL.data() + pos, hR.data() + pos, n);
                os.process(hL.data() + pos, hR.data() + pos, n);
            }
            bool same = true;
            for (size_t i = 0; i < hL.size(); ++i) if (hL[i] != oL[i] || hR[i] != oR[i]) { same = false; break; }
            std::snprintf(buf, sizeof buf, "%.0f Hz: out rms %.4f, dry rms %.4f", fs, rms(oL), rms(L));
            check(same && rms(oL) > 0.0, "Mix 100 %: the chain in signal order, bit-exact", buf);
        }

        // ---- 6. Input and Output trims ----
        {
            auto ps = allOff();
            ps.push_back({ kInput, 6 });
            Rig a(fs, ps);
            a.run(L, R, oL, oR);
            const double g = std::pow(10.0, 6.0 / 20.0);
            std::snprintf(buf, sizeof buf, "%.0f Hz: largest error %.2e", fs, maxDiff(L, oL, kLat, g));
            check(maxDiff(L, oL, kLat, g) < 1e-6, "Input +6 dB", buf);
            ps = allOff();
            ps.push_back({ kOutput, -6 });
            Rig b(fs, ps);
            b.run(L, R, oL, oR);
            const double h = std::pow(10.0, -6.0 / 20.0);
            std::snprintf(buf, sizeof buf, "%.0f Hz: largest error %.2e", fs, maxDiff(L, oL, kLat, h));
            check(maxDiff(L, oL, kLat, h) < 1e-6, "Output -6 dB", buf);
        }
    }

    // ---- 7. LISTEN: the detector is heard alone (Mix held at 100 %), the tag shows it, its clear works ----
    {
        const double fs = 44100.0;
        Buf L, R, oL, oR;
        makeDrums(fs, 1.0, L, R);
        Rig rig(fs, { { kMix, 0 }, { kListen, 1 } });
        rig.run(L, R, oL, oR);
        const double diff = maxDiff(L, oL, kLat);
        std::snprintf(buf, sizeof buf, "largest difference from the dry signal %.3f", diff);
        check(diff > 0.01, "LISTEN at Mix 0 %: the detector, not the dry signal", buf);
        check(std::lround(rig.p.get(kMonitor)) == 1 && rig.p.displayText(kMonitor) == "Shaper Listen",
              "the header tag reads Shaper Listen");
        rig.p.set(kClearMonitor, 1);
        rig.run(L, R, oL, oR);
        check(!rig.p.getBool(kListen) && !rig.p.getBool(kClearMonitor) && std::lround(rig.p.get(kMonitor)) == 0,
              "the tag's clear: LISTEN off, the clear back to Off, the tag empty");
        rig.run(L, R, oL, oR);      // the next pass, once Mix has ramped back to 0 %
        check(maxDiff(L, oL, kLat) == 0.0, "after the clear: exactly the dry signal again (Mix 0 %)");
        // A load is no press: a saved "Monitor Off" does not switch a saved LISTEN off.
        Rig load(fs, { { kListen, 1 }, { kClearMonitor, 1 } });
        load.run(L, R, oL, oR);
        check(load.p.getBool(kListen), "reset(): a saved Monitor Off does not act");
    }

    // ---- 8. Programs ----
    {
        Azoth p;
        const int n = p.numPrograms();
        std::snprintf(buf, sizeof buf, "%d programs", n);
        check(n >= 3 && n <= 8, "3 to 8 built-in programs", buf);
        bool distinct = true;
        std::vector<float> init((size_t)p.numParams());
        p.setProgram(0);
        for (int i = 0; i < p.numParams(); ++i) init[(size_t)i] = p.get(i);
        bool initDefaults = true;
        for (int i = 0; i < p.numParams(); ++i) if (init[(size_t)i] != p.param(i).toPlain(p.param(i).toNormalised(p.param(i).def))) initDefaults = false;
        for (int k = 1; k < n; ++k)
        {
            p.setProgram(k);
            bool differs = false;
            for (int i = 0; i < p.numParams(); ++i) if (p.get(i) != init[(size_t)i]) differs = true;
            if (!differs) distinct = false;
        }
        check(initDefaults, "program 0 (Init) is the defaults");
        check(distinct, "every other program changes something");
        p.setProgram(6);
        check(std::string(p.programName(6)) == "Parallel Smash" && p.get(kMix) == 50.0f && p.getInt(kOutsModel) == kMpc3000,
              "Parallel Smash: Mix 50 %, MPC3000");
        p.setProgram(7);
        check(std::string(p.programName(7)) == "Full Chain" && p.getBool(kHarmOn) && p.getBool(kOutsOn) && p.getInt(kDnMode) == 1,
              "Full Chain: all three modules on, HARMONICS limiting");
        // Every program plays finite audio.
        bool finite = true;
        Buf L, R, oL, oR;
        makeDrums(44100.0, 0.5, L, R);
        for (int k = 0; k < n; ++k)
        {
            Rig rig(44100.0, {});
            rig.p.setProgram(k);
            rig.p.reset();
            rig.run(L, R, oL, oR);
            for (float v : oL) if (!std::isfinite(v) || std::fabs(v) > 4.0f) finite = false;
        }
        check(finite, "every program plays finite, sensible audio");
    }

    // ---- 9. Meters never change the audio; Meters off rests the displays ----
    {
        const double fs = 44100.0;
        Buf L, R, a, b, c, d;
        makeDrums(fs, 1.0, L, R);
        auto on = everythingOn();
        Rig m1(fs, on);
        m1.run(L, R, a, b);
        auto off = on;
        off.push_back({ kMeters, 0 });
        Rig m0(fs, off);
        m0.run(L, R, c, d);
        check(a == c && b == d, "the Meters switch never changes the audio");
        check(m1.p.get(kOutLevel) > -40.0f && m1.p.get(kDnExciteMeter) > kLevelFloorDb, "meters on: levels and HARMONICS activity move");
        check(m0.p.get(kOutLevel) == kLevelFloorDb && m0.p.get(kGainMeter) == 0.0f && m0.p.get(kDnOutGr) == 0.0f,
              "meters off: every display at rest");
    }

    // ---- 9b. The windows' scene clock (Scene, 1.1.0; SceneClock itself: AuxioxModules/tests/scene_clock_test.cpp):
    //          asleep (REST, 16..19) on silence, awake (LOOP 0..7 or HIT 8..15) with audio while METERS is on,
    //          every value a strip index; still with METERS off. Anim stays at its default ----
    {
        for (double fs : { 44100.0, 48000.0 })
        {
            Rig rig(fs, {});
            Buf L, R;
            makeDrums(fs, 2.0, L, R);
            Buf S((size_t)(fs * 1.0), 0.0f);
            L.insert(L.begin(), S.begin(), S.end());   // 1 s of silence first
            R.insert(R.begin(), S.begin(), S.end());
            bool restWhileSilent = true, awake = false, exact = true, animStill = true;
            std::mt19937 rng(3);
            for (size_t pos = 0; pos < L.size(); )
            {
                const int n = (int)std::min<size_t>(32 + rng() % 481, L.size() - pos);   // 32..512 frames per call
                rig.block(L.data() + pos, R.data() + pos, n);
                pos += (size_t)n;
                const float v = rig.p.get(kScene);
                if (pos <= S.size() && (v < 16.0f || v > 19.0f)) restWhileSilent = false;
                if (pos > S.size() && v < 16.0f) awake = true;
                if (std::fabs(v - std::round(v)) > 1e-5f || v < 0.0f || v > 19.0f) exact = false;
                if (rig.p.get(kAnim) != 0.0f) animStill = false;
            }
            std::snprintf(buf, sizeof buf, "%.0f Hz, 1 s of silence then drums, random blocks", fs);
            check(restWhileSilent && awake && exact, "Scene: REST (16..19) on silence, out of REST with audio, every value a frame", buf);
            check(animStill, "Anim stands at its default (0) with METERS on (Scene drives the windows since 1.1.0)", buf);
        }
        Rig off(44100.0, { { kMeters, 0 } });
        Buf L, R;
        makeDrums(44100.0, 1.0, L, R);
        for (size_t pos = 0; pos < L.size(); pos += 256) off.block(L.data() + pos, R.data() + pos, (int)std::min<size_t>(256, L.size() - pos));
        check(off.p.get(kScene) == 16.0f && off.p.get(kAnim) == 0.0f, "METERS off: Scene stays asleep (16) through drums, no redraws");
    }

    // ---- 10. Random settings every block, random block sizes, three rates: finite ----
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Azoth p;
        p.prepare(fs, 512);
        p.reset();
        std::mt19937 rng(11);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        Buf L(512), R(512);
        bool ok = true;
        float peak = 0.0f;
        for (int blk = 0; blk < 3000 && ok; ++blk)
        {
            for (int k = 0; k < 4; ++k)
            {
                const int i = (int)(uni(rng) * kMeters);    // user parameters only
                if (i != kListen) p.setNormalised(i, uni(rng));
            }
            const int n = 1 + (int)(uni(rng) * 511.0f);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = 0.5f * (uni(rng) * 2.0f - 1.0f); R[(size_t)i] = 0.5f * (uni(rng) * 2.0f - 1.0f); }
            const float* ins[2] = { L.data(), R.data() };
            float* outs[2] = { L.data(), R.data() };
            mpc::ProcessContext ctx;
            ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = n; ctx.sampleRate = fs;
            mpc::ScopedDenormalsOff ftz;
            p.process(ctx);
            for (int i = 0; i < n; ++i)
            {
                if (!std::isfinite(L[(size_t)i]) || !std::isfinite(R[(size_t)i])) ok = false;
                peak = std::max(peak, std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
            }
        }
        std::snprintf(buf, sizeof buf, "%.0f Hz: 3000 blocks, peak %.1f", fs, peak);
        check(ok, "random settings: finite", buf);
    }

    // ---- 11. CPU: ns per stereo frame with every module on ----
    {
        Rig rig(44100.0, everythingOn());
        Buf L, R;
        makeDrums(44100.0, 1.0, L, R);
        L.resize(256); R.resize(256);
        Buf wL(256), wR(256);
        const int blocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) { wL = L; wR = R; rig.block(wL.data(), wR.data(), 256); }
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (blocks * 256.0);
        std::snprintf(buf, sizeof buf, "%.0f ns per stereo frame, all three modules on (desktop CPU)", ns);
        check(ns < 1500.0, "CPU", buf);
    }

    std::printf("Result: %s (%d passed, %d failed)\n", g_failures ? "FAIL" : "PASS", g_passes, g_failures);
    return g_failures ? 1 : 0;
}
