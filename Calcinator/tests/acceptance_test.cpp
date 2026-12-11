// Calcinator acceptance test: what Calcinator adds around the shared modules (DISTORT, CONSOLE, TAPE, VINYL,
// tested on their own in AuxioxModules/tests/): the chain order and wiring, the latency-aligned bypasses and Mix,
// that TAPE's echo is gone, the trims and Width, the header tag, the programs, the parameter list, the saved
// random curve, robustness and CPU. Standalone; from the SDK root:
//
//   c++ -std=c++17 -O2 -Iframework -Iplugins/Calcinator/src plugins/Calcinator/tests/acceptance_test.cpp \
//       -o plugins/Calcinator/build/acceptance_test && plugins/Calcinator/build/acceptance_test
//
// Exit code 0 = all checks pass.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>

#define private public          // the wiring check reads the plugin's own parameter maps
#include "../src/Calcinator.cpp"
#undef private

namespace {

int g_failures = 0, g_passes = 0;
void check(bool ok, const char* what, const char* detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? ": " : "", detail);
    (ok ? g_passes : g_failures)++;
}

using Buf = std::vector<float>;

// A short piece of music-like material: two detuned saws with a decaying envelope, a kick-ish sine, some noise.
void makeMusic(double fs, double seconds, Buf& L, Buf& R, unsigned seed = 5)
{
    const size_t n = (size_t)(fs * seconds);
    L.assign(n, 0.0f); R.assign(n, 0.0f);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);
    double p1 = 0.0, p2 = 0.0, pk = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double)i / fs, beat = std::fmod(t, 0.5);
        p1 = std::fmod(p1 + 110.0 / fs, 1.0);
        p2 = std::fmod(p2 + 110.7 / fs, 1.0);
        pk += 2.0 * M_PI * (50.0 + 80.0 * std::exp(-beat / 0.03)) / fs;
        const double env = 0.25 * std::exp(-beat / 0.25), kick = 0.5 * std::exp(-beat / 0.12) * std::sin(pk);
        L[i] = (float)(env * (2.0 * p1 - 1.0) + kick + 0.01 * uni(rng));
        R[i] = (float)(env * (2.0 * p2 - 1.0) + kick + 0.01 * uni(rng));
    }
}

int idOf(const Calcinator& p, const char* id)
{
    for (int i = 0; i < p.numParams(); ++i) if (p.param(i).id == id) return i;
    return -1;
}

// A Calcinator driven like the MPC drives it: in-place buffers, fixed blocks. Settings by parameter id.
struct Rig
{
    Calcinator p;
    double fs;
    Rig(double sampleRate, std::vector<std::pair<const char*, float>> params) : fs(sampleRate)
    {
        for (auto& kv : params)
        {
            const int i = idOf(p, kv.first);
            if (i < 0) std::printf("(test: unknown id %s)\n", kv.first);
            else p.set(i, kv.second);
        }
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
        mpc::ScopedDenormalsOff ftz;   // what the framework does around process()
        p.process(ctx);
    }
    void run(const Buf& L, const Buf& R, Buf& oL, Buf& oR, int blockSize = 128)
    {
        oL = L; oR = R;
        for (size_t pos = 0; pos < oL.size(); pos += (size_t)blockSize)
            block(oL.data() + pos, oR.data() + pos, (int)std::min<size_t>((size_t)blockSize, oL.size() - pos));
    }
};

bool exactDelay(const Buf& in, const Buf& out, size_t lat)
{
    for (size_t i = 0; i < lat && i < out.size(); ++i) if (out[i] != 0.0f) return false;
    for (size_t i = 0; i + lat < out.size(); ++i) if (out[i + lat] != in[i]) return false;
    return true;
}
double maxDiff(const Buf& in, const Buf& out, size_t lat, double g = 1.0)
{
    double d = 0.0;
    for (size_t i = 0; i + lat < out.size(); ++i) d = std::max(d, std::fabs((double)out[i + lat] - g * in[i]));
    return d;
}
double energy(const Buf& v, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i) e += (double)v[i] * v[i];
    return e;
}

// Every module on, hard enough to be heard.
std::vector<std::pair<const char*, float>> everythingOn()
{
    return { { "dist_on", 1 }, { "ds_char", 6 }, { "ds_drive", 6 }, { "ds_dyn_amt", 40 }, { "ds_fb_blend", 30 },
             { "ds_eq_mid_db", 4 }, { "console_on", 1 }, { "cn_drive", 70 }, { "cn_ratio", 3 }, { "cn_post_hi", 4 },
             { "tp_flux", 60 }, { "tp_wow", 80 }, { "vn_crackle", 50 }, { "vn_wow_depth", 20 }, { "vn_drive", 30 } };
}
std::vector<std::pair<const char*, float>> allOff() { return { { "tape_on", 0 }, { "vinyl_on", 0 } }; }

} // namespace

int main()
{
    char buf[240];

    // ---- 1. The parameter list ----------------------------------------------------------------------
    {
        Calcinator p;
        std::set<std::string> ids, names;
        bool idsOk = true, namesOk = true, noEcho = true;
        for (int i = 0; i < p.numParams(); ++i)
        {
            if (!ids.insert(p.param(i).id).second) idsOk = false;
            if (!names.insert(p.param(i).name).second || p.param(i).name.size() > 12) namesOk = false;
            if (p.param(i).id.rfind("tp_dly", 0) == 0) noEcho = false;
        }
        std::snprintf(buf, sizeof buf, "%d parameters", p.numParams());
        check(p.numParams() == 131, "parameter count (1.1.0: 130 + Scene)", buf);
        check(p.param(129).id == "dist_back" && p.param(129).name == "Dist Back", "Dist Back (#129, 1.0.3) after Anim");
        check(p.param(127).id == "monitor_clear" && p.param(128).id == "anim" && p.param(128).name == "Anim"
              && p.param(128).min == 0.0f && p.param(128).max == 15.0f && !p.param(128).automatable && p.display_[128],
              "Anim (#128, 0..15, read-only, 1.0.1) after Monitor Off");
        const int sc = p.numParams() - 1;
        check(sc == 130 && sc == p.scene_.param && p.param(sc).id == "scene" && p.param(sc).name == "Scene"
              && p.param(sc).min == 0.0f && p.param(sc).max == 19.0f && p.param(sc).def == 16.0f && !p.param(sc).automatable,
              "Scene (#130, 0..19, default 16 = asleep, read-only) is appended last, after Dist Back");
        std::string txt;
        check(p.display_[sc] && !p.formatValue(sc, 3.0f, txt) && !p.formatValue(128, 3.0f, txt),
              "Scene is a display like Anim: the plugin writes it, the settings poll skips it, no value text");
        check(idsOk, "every parameter id unique");
        check(namesOk, "every name unique and at most 12 characters");
        check(noEcho, "TAPE's echo fields are not declared (the suite's delays are Athanor's)");
        check(p.param(0).id == "output" && p.param(0).def == 0.0f, "parameter 0 is the master Output at 0 dB");
        check(p.param(1).name == "Amount" && p.param(97).name == "Crackle" && p.param(2).name == "Mix"
              && p.param(100).name == "Wow Depth" && p.param(84).name == "Tape Flux" && p.param(86).name == "Tape Noise",
              "Knob FX indices (1, 97, 2; SHIFT 100, 84, 86) name Amount, Crackle, Mix, Wow Depth, Tape Flux, Tape Noise");
        check(p.getBool(idOf(p, "tape_on")) && p.getBool(idOf(p, "vinyl_on")) && !p.getBool(idOf(p, "dist_on"))
              && !p.getBool(idOf(p, "console_on")), "at Init TAPE and VINYL are on, DISTORT and CONSOLE off");
        bool displaysOk = true;
        for (int i = 0; i < p.numParams(); ++i) if (p.display_[i] && p.param(i).automatable) displaysOk = false;
        check(displaysOk, "live displays are read-only (not automatable)");
        // The chain order of the declared modules: DISTORT, CONSOLE, TAPE, VINYL.
        check(p.moduleFirst_[mDist] < p.moduleFirst_[mConsole] && p.moduleFirst_[mConsole] < p.moduleFirst_[mTape]
              && p.moduleFirst_[mTape] < p.moduleFirst_[mVinyl], "modules declared in chain order");
    }

    for (double fs : { 44100.0, 48000.0 })
    {
        Buf L, R, oL, oR;
        makeMusic(fs, 1.5, L, R);

        // ---- 2. All modules off: an exact delay by the reported latency ----
        {
            Rig rig(fs, allOff());
            const size_t lat = (size_t)rig.p.info().latencySamples;
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz: out[i + %zu] == in[i]", fs, lat);
            check(exactDelay(L, oL, lat) && exactDelay(R, oR, lat), "modules off: exact delay by the reported latency", buf);
        }

        // ---- 3. Mix 0 with every module on: exactly the dry signal, aligned ----
        {
            auto ps = everythingOn();
            ps.push_back({ "mix", 0 });
            Rig rig(fs, ps);
            const size_t lat = (size_t)rig.p.info().latencySamples;
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz", fs);
            check(exactDelay(L, oL, lat) && exactDelay(R, oR, lat), "Mix 0 %: only the dry signal, bit-exact and aligned", buf);
        }

        // ---- 4. AMOUNT 0 with every module on: the same (every module's Amount scaled to 0) ----
        {
            auto ps = everythingOn();
            ps.push_back({ "magnitude", 0 });
            Rig rig(fs, ps);
            const size_t lat = (size_t)rig.p.info().latencySamples;
            rig.run(L, R, oL, oR);
            std::snprintf(buf, sizeof buf, "%.0f Hz: largest difference %.2e", fs, maxDiff(L, oL, lat));
            check(maxDiff(L, oL, lat) == 0.0, "AMOUNT 0 %: every module crossfaded out, bit-exact", buf);
        }
    }

    // ---- 5. Wiring: DISTORT -> CONSOLE -> TAPE -> VINYL run by hand, bit-exact; and the order matters ----
    {
        const double fs = 44100.0;
        Buf L, R, oL, oR;
        makeMusic(fs, 1.5, L, R);
        Rig rig(fs, everythingOn());
        rig.run(L, R, oL, oR);
        const Calcinator& q = rig.p;
        auto byHand = [&](bool consoleFirst, Buf& hL, Buf& hR) {
            CharacterDistortion d; Console c; TapeMachine t; Vinyl v;
            d.prepare(fs, 512); c.prepare(fs, 512); t.prepare(fs, 512); v.prepare(fs, 512);
            d.setSettings(distortion_params::settings(q, q.distMap_));
            c.setSettings(console_params::settings(q, q.consoleMap_));
            t.setSettings(tape_params::settings(q, q.tapeMap_));
            v.setSettings(vinyl_params::settings(q, q.vinylMap_));
            d.reset(); c.reset(); t.reset(); v.reset();
            hL = L; hR = R;
            for (size_t pos = 0; pos < hL.size(); pos += 128)
            {
                const int n = (int)std::min<size_t>(128, hL.size() - pos);
                float* a = hL.data() + pos; float* b = hR.data() + pos;
                mpc::ScopedDenormalsOff ftz;
                if (consoleFirst) { c.process(a, b, n); d.process(a, b, n); }
                else              { d.process(a, b, n); c.process(a, b, n); }
                t.process(a, b, n); v.process(a, b, n);
            }
        };
        Buf hL, hR, xL, xR;
        byHand(false, hL, hR);
        byHand(true, xL, xR);
        double diff = 0.0, other = 0.0;
        for (size_t i = 0; i < hL.size(); ++i)
        {
            diff = std::max(diff, (double)std::fabs(hL[i] - oL[i]) + std::fabs(hR[i] - oR[i]));
            other = std::max(other, (double)std::fabs(xL[i] - oL[i]));
        }
        std::snprintf(buf, sizeof buf, "largest difference %.2e (CONSOLE first instead: %.3f)", diff, other);
        check(diff == 0.0 && other > 1e-3, "Mix 100 %: DISTORT -> CONSOLE -> TAPE -> VINYL in that order, bit-exact", buf);
    }

    // ---- 6. TAPE has no echo: an impulse through TAPE alone dies away within 100 ms ----
    {
        const double fs = 44100.0;
        Rig rig(fs, { { "vinyl_on", 0 }, { "tp_noise", -41 } });   // TAPE on, its hiss off
        Buf L((size_t)(0.8 * fs), 0.0f), R, oL, oR;
        L[0] = 0.5f; R = L;
        rig.run(L, R, oL, oR);
        const size_t lat = (size_t)rig.p.info().latencySamples;
        const double head = energy(oL, 0, lat + (size_t)(0.1 * fs)), tail = energy(oL, lat + (size_t)(0.1 * fs), oL.size());
        std::snprintf(buf, sizeof buf, "energy after 100 ms %.2e of %.2e", tail, head);
        check(head > 1e-4 && tail < 1e-6 * head, "TAPE: no echo (an impulse has no repeats)", buf);
    }

    // ---- 7. Silence: hiss and record noise are the only sound at Init; off, silence stays silent ----
    {
        const double fs = 44100.0;
        Buf L((size_t)fs, 0.0f), R = L, oL, oR;
        Rig init(fs, {});
        init.run(L, R, oL, oR);
        const double eInit = energy(oL, (size_t)(0.5 * fs), oL.size());
        Rig quiet(fs, { { "tp_noise", -41 }, { "vn_noise", 0 } });
        quiet.run(L, R, oL, oR);
        const double eQuiet = energy(oL, 0, oL.size());
        std::snprintf(buf, sizeof buf, "Init %.1f dB, hiss and noise off %.1f dB (energy, dB)",
                      10.0 * std::log10(eInit + 1e-30), 10.0 * std::log10(eQuiet + 1e-30));
        check(eInit > 1e-6 && eQuiet < 1e-12, "silent input: only TAPE's hiss and VINYL's noise make sound", buf);
    }

    // ---- 8. Input, Output and Width ----
    {
        const double fs = 44100.0;
        Buf L, R, oL, oR;
        makeMusic(fs, 1.0, L, R);
        auto ps = allOff();
        ps.push_back({ "input", 6 });
        ps.push_back({ "output", -12 });
        Rig a(fs, ps);
        const size_t lat = (size_t)a.p.info().latencySamples;
        a.run(L, R, oL, oR);
        const double g = std::pow(10.0, -6.0 / 20.0);
        std::snprintf(buf, sizeof buf, "largest error %.2e", maxDiff(L, oL, lat, g));
        check(maxDiff(L, oL, lat, g) < 1e-5, "Input +6 dB and Output -12 dB", buf);
        ps = allOff();
        ps.push_back({ "width", 0 });
        Rig b(fs, ps);
        b.run(L, R, oL, oR);
        double side = 0.0;
        for (size_t i = (size_t)(0.2 * fs); i < oL.size(); ++i) side = std::max(side, (double)std::fabs(oL[i] - oR[i]));
        std::snprintf(buf, sizeof buf, "largest L - R %.2e", side);
        check(side < 1e-6, "Width 0 %: mono", buf);
    }

    // ---- 9. The header tag: DISTORT LISTEN and VINYL STOP; its clear; a load is no press ----
    {
        const double fs = 44100.0;
        Buf L, R, oL, oR;
        makeMusic(fs, 0.5, L, R);
        Rig rig(fs, { { "dist_on", 1 }, { "ds_sc_listen", 1 }, { "vn_stop", 1 } });
        rig.run(L, R, oL, oR);
        std::snprintf(buf, sizeof buf, "tag \"%s\"", rig.p.displayText(rig.p.monitor_).c_str());
        check(rig.p.displayText(rig.p.monitor_) == "Distort Listen +1", "the tag names the first monitor state, +1 more", buf);
        rig.p.set(rig.p.clear_, 1);
        rig.run(L, R, oL, oR);
        check(!rig.p.getBool(idOf(rig.p, "ds_sc_listen")) && !rig.p.getBool(idOf(rig.p, "vn_stop"))
              && !rig.p.getBool(rig.p.clear_) && rig.p.displayText(rig.p.monitor_) == "-",
              "the tag's clear: LISTEN and STOP off, the clear back to Off, the tag empty");
        Rig load(fs, { { "vn_stop", 1 }, { "monitor_clear", 1 } });
        load.run(L, R, oL, oR);
        check(load.p.getBool(idOf(load.p, "vn_stop")), "prepare() and reset(): a saved Monitor Off does not act");
    }

    // ---- 10. Programs ----
    {
        Calcinator p;
        const int n = p.numPrograms();
        std::snprintf(buf, sizeof buf, "%d programs", n);
        check(n >= 3 && n <= 8, "3 to 8 built-in programs", buf);
        std::vector<float> init((size_t)p.numParams());
        p.setProgram(0);
        bool initDefaults = true;
        for (int i = 0; i < p.numParams(); ++i)
        {
            init[(size_t)i] = p.get(i);
            if (init[(size_t)i] != p.param(i).toPlain(p.param(i).toNormalised(p.param(i).def))) initDefaults = false;
        }
        bool distinct = true;
        for (int k = 1; k < n; ++k)
        {
            p.setProgram(k);
            bool differs = false;
            for (int i = 0; i < p.numParams(); ++i) if (p.get(i) != init[(size_t)i]) differs = true;
            if (!differs) distinct = false;
        }
        check(initDefaults, "program 0 (Init) is the defaults");
        check(distinct, "every other program changes something");
        bool finite = true;
        float worst = 0.0f;
        Buf L, R, oL, oR;
        makeMusic(44100.0, 0.6, L, R);
        for (int k = 0; k < n; ++k)
        {
            Rig rig(44100.0, {});
            rig.p.setProgram(k);
            rig.p.reset();
            rig.run(L, R, oL, oR);
            for (float v : oL) { if (!std::isfinite(v)) finite = false; worst = std::max(worst, std::fabs(v)); }
        }
        std::snprintf(buf, sizeof buf, "loudest peak %.2f", worst);
        check(finite && worst < 4.0f, "every program plays finite, sensible audio", buf);
    }

    // ---- 11. DISTORT's random curve comes back with the project ----
    {
        Calcinator a;
        a.prepare(44100.0, 512);
        a.set(idOf(a, "ds_random"), 1);
        float L[64] = {}, R[64] = {};
        const float* ins[2] = { L, R }; float* outs[2] = { L, R };
        mpc::ProcessContext ctx; ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2;
        ctx.numFrames = 64; ctx.sampleRate = 44100.0;
        a.process(ctx);
        std::vector<uint8_t> state;
        a.saveExtraState(state);
        Calcinator b;
        b.prepare(44100.0, 512);
        b.loadExtraState(state.data(), state.size());
        b.reset();
        std::snprintf(buf, sizeof buf, "seed %u -> %u", a.dist_.randomSeed(), b.dist_.randomSeed());
        check(a.dist_.randomSeed() == b.dist_.randomSeed() && state.size() == 8, "the random curve's seed is saved and restored", buf);
    }

    // ---- 12. Meters never change the audio ----
    {
        const double fs = 44100.0;
        Buf L, R, a, b, c, d;
        makeMusic(fs, 1.0, L, R);
        auto on = everythingOn();
        Rig m1(fs, on);
        m1.run(L, R, a, b);
        auto off = on;
        off.push_back({ "meters", 0 });
        Rig m0(fs, off);
        m0.run(L, R, c, d);
        check(a == c && b == d, "the Meters switch never changes the audio");
        check(m1.p.get(m1.p.tapeVu_) > -30.0f && m1.p.get(m1.p.distOut_) > -60.0f && m1.p.get(m1.p.consOut_) > -60.0f,
              "meters on: Tape VU, DISTORT and CONSOLE levels move");
        check(m0.p.get(m0.p.outLevel_) == -60.0f && m0.p.get(m0.p.tapeVu_) == -30.0f, "meters off: displays at rest");
    }

    // ---- 12a. RANDOMIZE draws a new curve; BACK returns to the one before, and again to the new one ----
    {
        Rig rig(44100.0, { { "dist_on", 1 } });
        Buf L(4096, 0.0f), R = L;
        const int rnd = rig.p.distMap_.index[distortion_params::kRandomize], back = rig.p.back_;
        const uint32_t s0 = rig.p.dist_.randomSeed();
        rig.p.set(rnd, 1.0f); rig.block(L.data(), R.data(), 256); rig.p.set(rnd, 0.0f); rig.block(L.data(), R.data(), 256);
        const uint32_t s1 = rig.p.dist_.randomSeed();
        rig.p.set(back, 1.0f); rig.block(L.data(), R.data(), 256); rig.p.set(back, 0.0f); rig.block(L.data(), R.data(), 256);
        const uint32_t s2 = rig.p.dist_.randomSeed();
        rig.p.set(back, 1.0f); rig.block(L.data(), R.data(), 256); rig.p.set(back, 0.0f); rig.block(L.data(), R.data(), 256);
        const uint32_t s3 = rig.p.dist_.randomSeed();
        std::snprintf(buf, sizeof buf, "seeds %u -> %u, BACK -> %u, BACK -> %u", s0, s1, s2, s3);
        check(s1 != s0 && s2 == s0 && s3 == s1, "BACK swaps DISTORT's curve with the one RANDOMIZE replaced", buf);
    }

    // ---- 12b. The windows' scene clock (Scene, 1.1.0; SceneClock itself: AuxioxModules/tests/scene_clock_test.cpp):
    //           asleep (REST, 16..19) on silence (TAPE's hiss and VINYL's noise at Init do not wake it), awake
    //           (LOOP 0..7 or HIT 8..15) with audio while METERS is on, every value a strip index; still with
    //           METERS off. Anim stays at its default ----
    {
        for (double fs : { 44100.0, 48000.0 })
        {
            Rig rig(fs, {});
            const int sc = rig.p.scene_.param, a = rig.p.anim_.param;
            Buf L, R;
            makeMusic(fs, 2.0, L, R);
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
                const float v = rig.p.get(sc);
                if (pos <= S.size() && (v < 16.0f || v > 19.0f)) restWhileSilent = false;
                if (pos > S.size() && v < 16.0f) awake = true;
                if (std::fabs(v - std::round(v)) > 1e-5f || v < 0.0f || v > 19.0f) exact = false;
                if (rig.p.get(a) != 0.0f) animStill = false;
            }
            std::snprintf(buf, sizeof buf, "%.0f Hz, Init, 1 s of silence then music, random blocks", fs);
            check(restWhileSilent && awake && exact, "Scene: REST (16..19) on silence, out of REST with audio, every value a frame", buf);
            check(animStill, "Anim stands at its default (0) with METERS on (Scene drives the windows since 1.1.0)", buf);
        }
        Rig off(44100.0, { { "meters", 0 } });
        Buf L, R;
        makeMusic(44100.0, 1.0, L, R);
        for (size_t pos = 0; pos < L.size(); pos += 256) off.block(L.data() + pos, R.data() + pos, (int)std::min<size_t>(256, L.size() - pos));
        check(off.p.get(off.p.scene_.param) == 16.0f && off.p.get(off.p.anim_.param) == 0.0f,
              "METERS off: Scene stays asleep (16) through the music, no redraws");
    }

    // ---- 13. Random settings every block, random block sizes, three rates: finite ----
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Calcinator p;
        p.prepare(fs, 512);
        p.reset();
        std::mt19937 rng(17);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        Buf L(512), R(512);
        bool ok = true;
        float peak = 0.0f;
        for (int blk = 0; blk < 2000 && ok; ++blk)
        {
            for (int k = 0; k < 4; ++k)
            {
                const int i = (int)(uni(rng) * (float)p.numParams());
                if (!p.display_[i] && i != idOf(p, "vn_stop")) p.setNormalised(i, uni(rng));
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
        std::snprintf(buf, sizeof buf, "%.0f Hz: 2000 blocks, peak %.1f", fs, peak);
        check(ok, "random settings: finite", buf);
    }

    // ---- 14. CPU: ns per stereo frame with every module on ----
    {
        Rig rig(44100.0, everythingOn());
        Buf L, R;
        makeMusic(44100.0, 0.5, L, R);
        L.resize(256); R.resize(256);
        Buf wL(256), wR(256);
        const int blocks = 2000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) { wL = L; wR = R; rig.block(wL.data(), wR.data(), 256); }
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (blocks * 256.0);
        std::snprintf(buf, sizeof buf, "%.0f ns per stereo frame, all four modules on (desktop CPU)", ns);
        check(ns < 4000.0, "CPU", buf);
    }

    std::printf("Result: %s (%d passed, %d failed)\n", g_failures ? "FAIL" : "PASS", g_passes, g_failures);
    return g_failures ? 1 : 0;
}
