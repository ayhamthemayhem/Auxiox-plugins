// Adept acceptance test: the new EQ (AuxioxModules/dsp/eq.h) and LIMIT (dsp/limit.h) modules against their
// textbook behaviour, the COMP binding (params/comp_params.h), and the plugin: its parameter list, that Init
// is transparent, the chain order, the ceiling, the header tag, the programs, robustness and CPU. FILTER, COMP
// and ENHANCE themselves were tested with Punchline and Patina (ENHANCE also by AuxioxModules/tests/
// enhancer_test.cpp). Standalone; from the SDK root:
//
//   c++ -std=c++17 -O2 -Iframework -Iplugins/Adept/src plugins/Adept/tests/acceptance_test.cpp \
//       -o plugins/Adept/build/acceptance_test && plugins/Adept/build/acceptance_test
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
#include "../src/Adept.cpp"
#undef private

namespace {

int g_failures = 0, g_passes = 0;
void check(bool ok, const char* what, const char* detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? ": " : "", detail);
    (ok ? g_passes : g_failures)++;
}

using Buf = std::vector<float>;
constexpr double kPi = 3.14159265358979323846;

void makeDrums(double fs, double seconds, Buf& L, Buf& R, double peakDb = -6.0, unsigned seed = 7)
{
    const size_t n = (size_t)(fs * seconds);
    L.assign(n, 0.0f); R.assign(n, 0.0f);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);
    const size_t hop = (size_t)(fs * 0.25);
    double amp = 0.5, t0 = 0.0, ph = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        if (i % hop == 0) { amp = 0.5 * (0.5 + 0.5 * (uni(rng) * 0.5 + 0.5)); t0 = (double)i; ph = 0.0; }
        const double t = ((double)i - t0) / fs;
        ph += 2.0 * kPi * 70.0 / fs;
        L[i] = (float)(amp * std::exp(-t / 0.12) * std::sin(ph) + amp * 0.6 * std::exp(-t / 0.01) * uni(rng));
        R[i] = (float)(0.9 * L[i] + 0.05 * uni(rng) * std::exp(-t / 0.05));
    }
    float pk = 0.0f;
    for (size_t i = 0; i < n; ++i) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i])));
    const float g = (float)(std::pow(10.0, peakDb / 20.0) / pk);
    for (size_t i = 0; i < n; ++i) { L[i] *= g; R[i] *= g; }
}

// The EQ's gain at f (dB): a sine through it, RMS of the second half against the input's.
double eqGainDb(const EqSettings& s, double f, double fs = 44100.0)
{
    Eq e;
    e.prepare(fs);
    e.setSettings(s);
    e.reset();
    const int n = (int)(0.5 * fs);
    std::vector<float> L((size_t)n), R((size_t)n);
    for (int i = 0; i < n; ++i) L[(size_t)i] = R[(size_t)i] = (float)(0.25 * std::sin(2.0 * kPi * f * i / fs));
    std::vector<float> in = L;
    for (int i = 0; i < n; i += 256) e.process(L.data() + i, R.data() + i, std::min(256, n - i));
    double a = 0.0, b = 0.0;
    for (int i = n / 2; i < n; ++i) { a += (double)L[(size_t)i] * L[(size_t)i]; b += (double)in[(size_t)i] * in[(size_t)i]; }
    return 10.0 * std::log10(a / b);
}

int idOf(const Adept& p, const char* id)
{
    for (int i = 0; i < p.numParams(); ++i) if (p.param(i).id == id) return i;
    return -1;
}

struct Rig
{
    Adept p;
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
        mpc::ScopedDenormalsOff ftz;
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
float peakOf(const Buf& v) { float p = 0.0f; for (float x : v) p = std::max(p, std::fabs(x)); return p; }

std::vector<std::pair<const char*, float>> everythingOn()
{
    return { { "filter_on", 1 }, { "flt_knob", 8.5f }, { "eq_lc_hz", 40 }, { "eq_ls_db", 3 }, { "eq_md_db", -2 },
             { "eq_hs_db", 2 }, { "eq_hc_hz", 16000 }, { "comp_on", 1 }, { "cp_threshold", 0 }, { "cp_makeup", 6 },
             { "enh_on", 1 }, { "en_gain_d", 10 }, { "en_gain_e", 14 }, { "lim_drive", 8 } };
}

} // namespace

int main()
{
    char buf[260];

    // =============================== EQ module ===============================
    {
        EqSettings flat;
        Buf L, R, oL, oR;
        makeDrums(44100.0, 1.0, L, R);
        Eq e; e.prepare(44100.0); e.setSettings(flat); e.reset();
        oL = L; oR = R;
        for (size_t i = 0; i < oL.size(); i += 128) e.process(oL.data() + i, oR.data() + i, (int)std::min<size_t>(128, oL.size() - i));
        check(oL == L && oR == R && e.activeBands() == 0, "EQ flat (the defaults): bit-exact, every band skipped");

        EqSettings off; off.enabled = false; off.midDb = 12.0f;
        Eq o; o.prepare(44100.0); o.setSettings(off); o.reset();
        oL = L; oR = R;
        for (size_t i = 0; i < oL.size(); i += 128) o.process(oL.data() + i, oR.data() + i, (int)std::min<size_t>(128, oL.size() - i));
        check(oL == L && oR == R, "EQ off: untouched");

        EqSettings bell; bell.midDb = 6.0f; bell.midHz = 1000.0f; bell.midQ = 1.0f;
        const double b1k = eqGainDb(bell, 1000.0), b100 = eqGainDb(bell, 100.0), b10k = eqGainDb(bell, 10000.0);
        std::snprintf(buf, sizeof buf, "+6 dB at 1 kHz: %.2f dB at 1 kHz, %.2f at 100 Hz, %.2f at 10 kHz", b1k, b100, b10k);
        check(std::fabs(b1k - 6.0) < 0.1 && std::fabs(b100) < 0.4 && std::fabs(b10k) < 0.4, "EQ bell", buf);

        EqSettings ls; ls.lowShelfDb = 6.0f; ls.lowShelfHz = 100.0f;
        const double l20 = eqGainDb(ls, 20.0), l100 = eqGainDb(ls, 100.0), l5k = eqGainDb(ls, 5000.0);
        std::snprintf(buf, sizeof buf, "+6 dB at 100 Hz: %.2f dB at 20 Hz, %.2f at 100 Hz (half), %.2f at 5 kHz", l20, l100, l5k);
        check(std::fabs(l20 - 6.0) < 0.5 && std::fabs(l100 - 3.0) < 0.3 && std::fabs(l5k) < 0.1, "EQ low shelf", buf);

        EqSettings hs; hs.highShelfDb = -6.0f; hs.highShelfHz = 4000.0f;
        const double h16 = eqGainDb(hs, 16000.0), h4 = eqGainDb(hs, 4000.0), h200 = eqGainDb(hs, 200.0);
        std::snprintf(buf, sizeof buf, "-6 dB at 4 kHz: %.2f dB at 16 kHz, %.2f at 4 kHz (half), %.2f at 200 Hz", h16, h4, h200);
        check(std::fabs(h16 + 6.0) < 0.5 && std::fabs(h4 + 3.0) < 0.3 && std::fabs(h200) < 0.1, "EQ high shelf", buf);

        bool slopesOk = true;
        std::string slopes;
        const double expect[3] = { -12.3, -24.1, -48.2 };   // Butterworth one octave below the cutoff
        for (int s = 0; s < 3; ++s)
        {
            EqSettings lc; lc.lowCutHz = 200.0f; lc.lowCutSlope = s;
            const double at = eqGainDb(lc, 200.0), below = eqGainDb(lc, 100.0), above = eqGainDb(lc, 2000.0);
            slopes += " " + std::to_string((int)std::lround(below)) + "/" + text::printf1("%.1f", at);
            if (std::fabs(at + 3.01) > 0.3 || std::fabs(below - expect[s]) > 1.5 || std::fabs(above) > 0.1) slopesOk = false;
        }
        std::snprintf(buf, sizeof buf, "200 Hz, 12 / 24 / 48 dB: one octave below / at the cutoff (dB):%s", slopes.c_str());
        check(slopesOk, "EQ low cut: -3 dB at the cutoff, the Butterworth slopes", buf);

        EqSettings hc; hc.highCutHz = 4000.0f; hc.highCutSlope = 1;
        const double c4 = eqGainDb(hc, 4000.0), c8 = eqGainDb(hc, 8000.0), c500 = eqGainDb(hc, 500.0);
        std::snprintf(buf, sizeof buf, "4 kHz, 24 dB: %.2f dB at 4 kHz, %.1f at 8 kHz, %.2f at 500 Hz", c4, c8, c500);
        check(std::fabs(c4 + 3.01) < 0.3 && c8 < -23.0 && std::fabs(c500) < 0.1, "EQ high cut", buf);

        // A band jumping 0 -> +12 dB under a sine: it glides, so no click.
        Eq g; g.prepare(44100.0); g.setSettings(EqSettings()); g.reset();
        const int n = 44100;
        Buf a((size_t)n), b((size_t)n);
        for (int i = 0; i < n; ++i) a[(size_t)i] = b[(size_t)i] = (float)(0.25 * std::sin(2.0 * kPi * 1000.0 * i / 44100.0));
        double worst = 0.0;
        for (int i = 0; i < n; i += 64)
        {
            if (i == n / 2) { EqSettings j; j.midDb = 12.0f; g.setSettings(j); }
            g.process(a.data() + i, b.data() + i, std::min(64, n - i));
        }
        for (int i = 1; i < n; ++i) worst = std::max(worst, (double)std::fabs(a[(size_t)i] - a[(size_t)i - 1]));
        std::snprintf(buf, sizeof buf, "largest step between samples %.3f (a 1 kHz sine at +12 dB moves at most %.3f)",
                      worst, 1.0 * 2.0 * kPi * 1000.0 / 44100.0);
        check(worst < 0.16, "EQ: a gain jump glides (no click)", buf);
    }

    // =============================== LIMIT module ===============================
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Buf L, R;
        makeDrums(fs, 1.0, L, R, -6.0);
        LimitSettings off;
        Limiter o; o.prepare(fs); o.setSettings(off); o.reset();
        Buf oL = L, oR = R;
        for (size_t i = 0; i < oL.size(); i += 100) o.process(oL.data() + i, oR.data() + i, (int)std::min<size_t>(100, oL.size() - i));
        std::snprintf(buf, sizeof buf, "%.0f Hz", fs);
        check(exactDelay(L, oL, Limiter::kLatency) && exactDelay(R, oR, Limiter::kLatency), "LIMIT off: an exact 64-sample delay", buf);

        LimitSettings on; on.enabled = true;   // ceiling -0.3 dB, no drive: the drums peak at -6 dB
        Limiter t; t.prepare(fs); t.setSettings(on); t.reset();
        oL = L; oR = R;
        for (size_t i = 0; i < oL.size(); i += 100) t.process(oL.data() + i, oR.data() + i, (int)std::min<size_t>(100, oL.size() - i));
        check(exactDelay(L, oL, Limiter::kLatency), "LIMIT on below the ceiling: bit-exact (only delayed)", buf);

        LimitSettings hot; hot.enabled = true; hot.drive = 14.0f; hot.ceiling = -1.0f;
        for (int mode : { 0, 1 })
        {
            hot.mode = mode;
            Limiter h; h.prepare(fs); h.setSettings(hot); h.reset();
            oL = L; oR = R;
            for (size_t i = 0; i < oL.size(); i += 100) h.process(oL.data() + i, oR.data() + i, (int)std::min<size_t>(100, oL.size() - i));
            const double ceil = std::pow(10.0, -1.0 / 20.0);
            std::snprintf(buf, sizeof buf, "%.0f Hz %s, +14 dB drive: peak %.6f, ceiling %.6f", fs, mode ? "LIMIT" : "CLIP",
                          (double)std::max(peakOf(oL), peakOf(oR)), ceil);
            check(std::max(peakOf(oL), peakOf(oR)) <= ceil + 1e-6, "LIMIT: never above the ceiling", buf);
        }
    }
    {
        // LIMIT turns peaks down; CLIP cuts them flat: count the samples sitting on the ceiling (a 100 Hz sine, +8 dB over).
        const double fs = 44100.0;
        Buf L((size_t)fs), R;
        for (size_t i = 0; i < L.size(); ++i) L[i] = (float)(0.5 * std::sin(2.0 * kPi * 100.0 * (double)i / fs));
        R = L;
        double flat[2];
        for (int mode : { 0, 1 })
        {
            LimitSettings s; s.enabled = true; s.drive = 8.0f; s.ceiling = -6.0f; s.mode = mode;
            Limiter h; h.prepare(fs); h.setSettings(s); h.reset();
            Buf a = L, b = R;
            for (size_t i = 0; i < a.size(); i += 128) h.process(a.data() + i, b.data() + i, (int)std::min<size_t>(128, a.size() - i));
            const double ceil = std::pow(10.0, -6.0 / 20.0);
            int on = 0, count = 0;
            for (size_t i = a.size() / 2; i < a.size(); ++i, ++count) if (std::fabs(a[i]) > ceil * 0.999) ++on;
            flat[mode] = (double)on / count;
        }
        std::snprintf(buf, sizeof buf, "samples on the ceiling: CLIP %.1f %%, LIMIT %.1f %%", 100.0 * flat[0], 100.0 * flat[1]);
        check(flat[0] > 0.2 && flat[1] < 0.05, "LIMIT turns peaks down, CLIP cuts them flat", buf);

        // Release: after a loud burst the gain comes back to 1 within a few release times.
        LimitSettings s; s.enabled = true; s.drive = 12.0f; s.releaseMs = 50.0f;
        Limiter h; h.prepare(fs); h.setSettings(s); h.reset();
        Buf a((size_t)(1.0 * fs), 0.0f), b;
        for (size_t i = 0; i < (size_t)(0.2 * fs); ++i) a[i] = (float)(0.5 * std::sin(2.0 * kPi * 200.0 * (double)i / fs));
        for (size_t i = (size_t)(0.2 * fs); i < a.size(); ++i) a[i] = (float)(0.01 * std::sin(2.0 * kPi * 200.0 * (double)i / fs));
        b = a;
        float grBurst = 1.0f, grLate = 1.0f;
        for (size_t i = 0; i < a.size(); i += 128)
        {
            h.process(a.data() + i, b.data() + i, (int)std::min<size_t>(128, a.size() - i));
            const float g = h.takeGainMin();
            if (i < (size_t)(0.2 * fs)) grBurst = std::min(grBurst, g);
            if (i > (size_t)(0.6 * fs)) grLate = std::min(grLate, g);
        }
        // A 0.5 sine with +12 dB of drive peaks at 1.99; the -0.3 dB ceiling needs 20 log(0.966 / 1.99) = -6.3 dB.
        const double need = 20.0 * std::log10(std::pow(10.0, -0.3 / 20.0) / (0.5 * std::pow(10.0, 12.0 / 20.0)));
        std::snprintf(buf, sizeof buf, "during the burst %.1f dB (needed %.1f), 400 ms after it %.2f dB",
                      20.0 * std::log10(grBurst), need, 20.0 * std::log10(grLate));
        check(std::fabs(20.0 * std::log10(grBurst) - need) < 0.3 && grLate > 0.99f, "LIMIT release: exactly the gain needed, then it recovers", buf);
    }

    // =============================== COMP binding ===============================
    {
        Adept p;
        check(p.param(p.compMap_.index[comp_params::kThreshold]).id == "cp_threshold"
              && p.param(p.compMap_.index[comp_params::kOn]).id == "comp_on"
              && p.param(p.compMap_.index[comp_params::kFadeTime]).id == "cp_fade_time",
              "COMP binding: Punchline's ids");
        p.set(p.compMap_.index[comp_params::kFadeTime], 500.0f);
        const CompSettings s = comp_params::settings(p, p.compMap_);
        std::snprintf(buf, sizeof buf, "fade knob 500 -> %.1f s", s.fadeTime);
        check(std::fabs(s.fadeTime - 10.0f) < 0.01f, "COMP binding: the fade time taper", buf);
    }

    // =============================== the plugin ===============================
    {
        Adept p;
        std::set<std::string> ids, names;
        bool idsOk = true, namesOk = true;
        for (int i = 0; i < p.numParams(); ++i)
        {
            if (!ids.insert(p.param(i).id).second) idsOk = false;
            if (!names.insert(p.param(i).name).second || p.param(i).name.size() > 12) namesOk = false;
        }
        std::snprintf(buf, sizeof buf, "%d parameters", p.numParams());
        check(p.numParams() == 86, "parameter count (1.1.0: 85 + Scene)", buf);
        check(p.param(83).id == "monitor_clear" && p.param(84).id == "anim" && p.param(84).name == "Anim"
              && p.param(84).min == 0.0f && p.param(84).max == 15.0f,
              "Anim (#84, 0..15, 1.0.1) after Monitor Off");
        const int sc = p.numParams() - 1;
        check(sc == 85 && sc == p.scene_.param && p.param(sc).id == "scene" && p.param(sc).name == "Scene"
              && p.param(sc).min == 0.0f && p.param(sc).max == 19.0f && p.param(sc).def == 16.0f && !p.param(sc).automatable,
              "Scene (#85, 0..19, default 16 = asleep, read-only) is appended last, after Anim");
        std::string txt;
        check(p.display_[sc] && p.display_[p.anim_.param] && !p.formatValue(sc, 3.0f, txt) && !p.formatValue(p.anim_.param, 3.0f, txt),
              "Scene is a display like Anim: the plugin writes it, the settings poll skips it, no value text");
        check(idsOk, "every parameter id unique");
        check(namesOk, "every name unique and at most 12 characters");
        check(p.param(0).id == "output" && p.param(0).def == 0.0f && p.param(0).max == 0.0f,
              "parameter 0 is Output at 0 dB, and it only turns down (the ceiling holds)");
        check(p.param(8).name == "Low Shelf" && p.param(19).name == "High Shelf" && p.param(0).name == "Output"
              && p.param(13).name == "Mid" && p.param(69).name == "Lim Drive" && p.param(70).name == "Lim Ceiling",
              "Knob FX indices (8, 19, 0; SHIFT 13, 69, 70) name Low Shelf, High Shelf, Output, Mid, Lim Drive, Lim Ceiling");
        check(p.getBool(idOf(p, "eq_on")) && p.getBool(idOf(p, "limit_on")) && !p.getBool(idOf(p, "filter_on"))
              && !p.getBool(idOf(p, "comp_on")) && !p.getBool(idOf(p, "enh_on")),
              "at Init EQ and LIMIT are on, FILTER, COMP and ENHANCE off");
        bool displaysOk = true;
        for (int i = 0; i < p.numParams(); ++i) if (p.display_[i] && p.param(i).automatable) displaysOk = false;
        check(displaysOk, "live displays are read-only (not automatable)");
        check(p.info().latencySamples == 64, "latency: 64 samples (LIMIT's look-ahead)");
    }

    for (double fs : { 44100.0, 48000.0 })
    {
        Buf L, R, oL, oR;
        makeDrums(fs, 1.5, L, R, -3.0);
        Rig init(fs, {});
        init.run(L, R, oL, oR);
        std::snprintf(buf, sizeof buf, "%.0f Hz, drums peaking at -3 dB", fs);
        check(exactDelay(L, oL, 64) && exactDelay(R, oR, 64), "Init is transparent: bit-exact, 64 samples late", buf);
        Rig clean(fs, { { "eq_on", 0 }, { "limit_on", 0 } });
        clean.run(L, R, oL, oR);
        check(exactDelay(L, oL, 64) && exactDelay(R, oR, 64), "everything off: an exact delay", buf);
    }

    // The ceiling holds whatever comes before it.
    {
        Buf L, R, oL, oR;
        makeDrums(44100.0, 1.5, L, R, 0.0);
        auto ps = everythingOn();
        ps.push_back({ "input", 18 });
        Rig rig(44100.0, ps);
        rig.run(L, R, oL, oR);
        const double ceil = std::pow(10.0, -0.3 / 20.0);
        std::snprintf(buf, sizeof buf, "Input +18 dB, every module on: peak %.6f, ceiling %.6f", (double)std::max(peakOf(oL), peakOf(oR)), ceil);
        check(std::max(peakOf(oL), peakOf(oR)) <= ceil + 1e-6, "the ceiling holds at the end of the chain", buf);
        check(rig.p.get(rig.p.limitMap_.index[limit_params::kGr]) > 1.0f && rig.p.get(rig.p.compMap_.index[comp_params::kGr]) > 0.5f,
              "the COMP and LIMIT gain-reduction meters move");
    }

    // Wiring: FILTER -> EQ -> COMP -> ENHANCE -> LIMIT, run by hand, bit-exact.
    {
        const double fs = 44100.0;
        Buf L, R, oL, oR;
        makeDrums(fs, 1.5, L, R, -2.0);
        Rig rig(fs, everythingOn());
        rig.run(L, R, oL, oR);
        const Adept& q = rig.p;
        OneKnobFilter f; Eq e; Compressor c; Enhancer h; Limiter l;
        f.prepare(fs); e.prepare(fs); c.prepare(fs); h.prepare(fs, 512); l.prepare(fs);
        f.setSettings(filter_params::settings(q, q.filterMap_));
        e.setSettings(eq_params::settings(q, q.eqMap_));
        c.setSettings(comp_params::settings(q, q.compMap_));
        h.setSettings(enhancer_params::settings(q, q.enhMap_));
        l.setSettings(limit_params::settings(q, q.limitMap_));
        f.reset(); e.reset(); c.reset(); h.reset(); l.reset();
        Buf hL = L, hR = R;
        for (size_t pos = 0; pos < hL.size(); pos += 128)
        {
            const int n = (int)std::min<size_t>(128, hL.size() - pos);
            float* a = hL.data() + pos; float* b = hR.data() + pos;
            mpc::ScopedDenormalsOff ftz;
            f.process(a, b, n); e.process(a, b, n); c.process(a, b, n); h.process(a, b, n); l.process(a, b, n);
        }
        double diff = 0.0;
        for (size_t i = 0; i < hL.size(); ++i) diff = std::max(diff, (double)std::fabs(hL[i] - oL[i]) + std::fabs(hR[i] - oR[i]));
        std::snprintf(buf, sizeof buf, "largest difference %.2e", diff);
        check(diff == 0.0, "FILTER -> EQ -> COMP -> ENHANCE -> LIMIT in that order, bit-exact", buf);
    }

    // The header tag: COMP's AUTO FADE OUT and an ENHANCE solo; its clear; a load is no press.
    {
        Buf L, R, oL, oR;
        makeDrums(44100.0, 0.5, L, R);
        Rig rig(44100.0, { { "comp_on", 1 }, { "cp_fade", 1 }, { "enh_on", 1 }, { "en_solo_c", 1 } });
        rig.run(L, R, oL, oR);
        std::snprintf(buf, sizeof buf, "tag \"%s\"", rig.p.displayText(rig.p.monitor_).c_str());
        check(rig.p.displayText(rig.p.monitor_) == "Comp Fade Out +1", "the tag names AUTO FADE OUT, +1 for the solo", buf);
        rig.p.set(rig.p.clear_, 1);
        rig.run(L, R, oL, oR);
        check(rig.p.getInt(idOf(rig.p, "cp_fade")) == 0 && !rig.p.getBool(idOf(rig.p, "en_solo_c")) && !rig.p.getBool(rig.p.clear_)
              && rig.p.displayText(rig.p.monitor_) == "-", "the tag's clear: AUTO FADE Off, the solo off, the clear back to Off");
        Rig load(44100.0, { { "en_solo_c", 1 }, { "monitor_clear", 1 } });
        load.run(L, R, oL, oR);
        check(load.p.getBool(idOf(load.p, "en_solo_c")), "prepare() and reset(): a saved Monitor Off does not act");
    }

    // Programs.
    {
        Adept p;
        const int n = p.numPrograms();
        std::snprintf(buf, sizeof buf, "%d programs", n);
        check(n >= 3 && n <= 8, "3 to 8 built-in programs", buf);
        std::vector<float> init((size_t)p.numParams());
        p.setProgram(0);
        bool initDefaults = true, distinct = true;
        for (int i = 0; i < p.numParams(); ++i)
        {
            init[(size_t)i] = p.get(i);
            if (init[(size_t)i] != p.param(i).toPlain(p.param(i).toNormalised(p.param(i).def))) initDefaults = false;
        }
        for (int k = 1; k < n; ++k)
        {
            p.setProgram(k);
            bool differs = false;
            for (int i = 0; i < p.numParams(); ++i) if (p.get(i) != init[(size_t)i]) differs = true;
            if (!differs) distinct = false;
        }
        check(initDefaults, "program 0 (Init) is the defaults");
        check(distinct, "every other program changes something");
        bool ok = true;
        float worst = 0.0f;
        Buf L, R, oL, oR;
        makeDrums(44100.0, 1.0, L, R, -3.0);
        for (int k = 0; k < n; ++k)
        {
            Rig rig(44100.0, {});
            rig.p.setProgram(k);
            rig.p.reset();
            rig.run(L, R, oL, oR);
            for (float v : oL) if (!std::isfinite(v)) ok = false;
            worst = std::max(worst, std::max(peakOf(oL), peakOf(oR)));
        }
        std::snprintf(buf, sizeof buf, "loudest peak %.3f", worst);
        check(ok && worst <= 1.0f, "every program plays finite audio under 0 dBFS", buf);
    }

    // Meters never change the audio.
    {
        Buf L, R, a, b, c, d;
        makeDrums(44100.0, 1.0, L, R);
        auto on = everythingOn();
        Rig m1(44100.0, on);
        m1.run(L, R, a, b);
        on.push_back({ "meters", 0 });
        Rig m0(44100.0, on);
        m0.run(L, R, c, d);
        check(a == c && b == d, "the Meters switch never changes the audio");
        check(m0.p.get(m0.p.outLevel_) == -60.0f && m0.p.get(m0.p.limitMap_.index[limit_params::kGr]) == 0.0f,
              "meters off: displays at rest");
    }

    // COMPRESSOR IN is off the screen since 1.0.3 and always In: a project saved with it Out compresses alike.
    {
        Buf L, R, a, b, c, d;
        makeDrums(44100.0, 1.0, L, R, -3.0);
        Rig in1(44100.0, { { "comp_on", 1 }, { "cp_threshold", -6 }, { "cp_in", 1 } });
        in1.run(L, R, a, b);
        Rig in0(44100.0, { { "comp_on", 1 }, { "cp_threshold", -6 }, { "cp_in", 0 } });
        in0.run(L, R, c, d);
        check(a == c && b == d, "COMPRESSOR IN is always In (Out compresses the same, bit-exact)");
    }

    // The windows' scene clock (Scene, 1.1.0; SceneClock itself: AuxioxModules/tests/scene_clock_test.cpp):
    // asleep (REST, 16..19) on silence, awake (LOOP 0..7 or HIT 8..15) with audio while METERS is on, every
    // value a strip index; still with METERS off. Anim stays at its default. Neither is ever in the audio.
    {
        for (double fs : { 44100.0, 48000.0 })
        {
            Rig rig(fs, {});
            const int sc = rig.p.scene_.param;
            Buf L, R;
            makeDrums(fs, 2.0, L, R, -6.0);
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
                if (rig.p.get(rig.p.anim_.param) != 0.0f) animStill = false;
            }
            std::snprintf(buf, sizeof buf, "%.0f Hz, 1 s of silence then drums at -6 dBFS, random blocks", fs);
            check(restWhileSilent && awake && exact, "Scene: REST (16..19) on silence, out of REST with audio, every value a frame", buf);
            check(animStill, "Anim stands at its default (0) with METERS on (Scene drives the windows since 1.1.0)", buf);
        }
        Rig off(44100.0, { { "meters", 0 } });
        Buf L, R;
        makeDrums(44100.0, 1.0, L, R, -6.0);
        for (size_t pos = 0; pos < L.size(); pos += 256) off.block(L.data() + pos, R.data() + pos, (int)std::min<size_t>(256, L.size() - pos));
        check(off.p.get(off.p.scene_.param) == 16.0f && off.p.get(off.p.anim_.param) == 0.0f,
              "METERS off: Scene stays asleep (16) through drums, no redraws");
    }

    // Random settings every block, random block sizes, three rates: finite, and under the ceiling while LIMIT is on.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Adept p;
        p.prepare(fs, 512);
        p.reset();
        std::mt19937 rng(23);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        Buf L(512), R(512);
        bool ok = true;
        float peak = 0.0f;
        const int limOn = p.limitMap_.index[limit_params::kOn];
        for (int blk = 0; blk < 3000 && ok; ++blk)
        {
            for (int k = 0; k < 4; ++k)
            {
                const int i = (int)(uni(rng) * (float)p.numParams());
                if (!p.display_[i] && i != limOn && i != p.clear_) p.setNormalised(i, uni(rng));
            }
            const int n = 1 + (int)(uni(rng) * 511.0f);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = uni(rng) * 2.0f - 1.0f; R[(size_t)i] = uni(rng) * 2.0f - 1.0f; }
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
        std::snprintf(buf, sizeof buf, "%.0f Hz: 3000 blocks of full-scale noise, peak %.3f", fs, peak);
        check(ok && peak <= 1.0f + 1e-6f, "random settings: finite, and LIMIT keeps every peak under 0 dBFS", buf);
    }

    // CPU: ns per stereo frame, every module on.
    {
        Rig rig(44100.0, everythingOn());
        Buf L, R;
        makeDrums(44100.0, 0.5, L, R);
        L.resize(256); R.resize(256);
        Buf wL(256), wR(256);
        const int blocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) { wL = L; wR = R; rig.block(wL.data(), wR.data(), 256); }
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / (blocks * 256.0);
        std::snprintf(buf, sizeof buf, "%.0f ns per stereo frame, all five modules on (desktop CPU)", ns);
        check(ns < 2000.0, "CPU", buf);
    }

    std::printf("Result: %s (%d passed, %d failed)\n", g_failures ? "FAIL" : "PASS", g_passes, g_failures);
    return g_failures ? 1 : 0;
}
