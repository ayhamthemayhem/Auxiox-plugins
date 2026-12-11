// core_check: the desktop build's first test.
//
// It runs each plugin's MPC class, compiled for this computer through the same core library the
// VST3 / AU wrappers link (cmake/AuxioxCore.cmake), under the conditions a desktop DAW creates and
// the MPC never does:
//   - sample rates 44.1, 48, 88.2 and 96 kHz (the MPC always runs at 44.1);
//   - block sizes from 1 to 512 frames, changing every call (the MPC gives 32 to 512);
//   - every built-in program, then random parameter moves while audio runs;
//   - a state round trip (the "MPCP" chunk the MPC writes, so projects move between the two);
//   - parameter ids unique (desktop formats derive their parameter ids from them).
// It proves the engines build and run here. It does not prove the sound: the null test against the
// MPC reference renders does that (docs/sound-reference.md).
//
// Output: PASS / FAIL / INFO lines, then "Result: PASS (n passed, 0 failed)". Exit code 1 on a FAIL.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "plugin_core.h"

namespace {

using Factory = std::unique_ptr<mpc::Plugin> (*)();
struct Entry { const char* name; Factory make; };

const Entry kPlugins[] = {
#if defined(AUXIOX_HAS_Adept)
    { "Adept", auxiox::desktop::createAdeptCore },
#endif
#if defined(AUXIOX_HAS_Athanor)
    { "Athanor", auxiox::desktop::createAthanorCore },
#endif
#if defined(AUXIOX_HAS_Azoth)
    { "Azoth", auxiox::desktop::createAzothCore },
#endif
#if defined(AUXIOX_HAS_Calcinator)
    { "Calcinator", auxiox::desktop::createCalcinatorCore },
#endif
};

constexpr double kRates[] = { 44100.0, 48000.0, 88200.0, 96000.0 };
constexpr int kMaxBlock = 512;
constexpr double kPi = 3.14159265358979323846;

int passed = 0, failed = 0;

void check(bool ok, const char* plugin, const std::string& what)
{
    std::printf("%s  %-11s %s\n", ok ? "PASS" : "FAIL", plugin, what.c_str());
    if (ok) ++passed; else ++failed;
}

void info(const char* plugin, const std::string& what) { std::printf("INFO  %-11s %s\n", plugin, what.c_str()); }

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

double toDb(double x) { return x > 1e-10 ? 20.0 * std::log10(x) : -200.0; }

struct Rng                                   // xorshift32: the same on every platform
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return (float)((double)next() / 4294967295.0); }
    float bipolar() { return unit() * 2.0f - 1.0f; }
    int range(int lo, int hi) { return lo + (int)(next() % (uint32_t)(hi - lo + 1)); }
};

// A stability signal (not the reference signal): a decaying 60 Hz thump every 0.5 s, a slow
// sine sweep and a little decorrelated noise, about -6 dBFS peak.
struct Signal
{
    double fs; long n = 0; Rng rng{ 12345u };
    explicit Signal(double rate) : fs(rate) {}
    void fill(float* L, float* R, int frames, bool silent)
    {
        for (int i = 0; i < frames; ++i, ++n)
        {
            if (silent) { L[i] = R[i] = 0.0f; continue; }
            const double t = (double)n / fs;
            const double beat = std::fmod(t, 0.5);
            const double thump = 0.35 * std::exp(-beat * 18.0) * std::sin(2.0 * kPi * 60.0 * beat);
            const double sweep = 0.12 * std::sin(2.0 * kPi * (80.0 * t + 400.0 * t * t));
            L[i] = (float)(thump + sweep + 0.03 * rng.bipolar());
            R[i] = (float)(thump + sweep + 0.03 * rng.bipolar());
        }
    }
};

struct RunStats { bool finite = true; float peak = 0.0f; float tailPeak = 0.0f; double cpuSeconds = 0.0; };

// Processes `seconds` of the signal (then `silenceSeconds` of silence) through p, in random block
// sizes 1..512 (or fixed `block` frames), transport playing at 120 BPM. With `sweep`, a few random
// automatable parameters move before every block.
RunStats run(mpc::Plugin& p, double fs, double seconds, double silenceSeconds, uint32_t seed,
             bool sweep = false, int block = 0)
{
    RunStats st;
    Rng rng(seed);
    Signal sig(fs);
    std::vector<float> L((size_t)kMaxBlock), R((size_t)kMaxBlock);
    float* io[2] = { L.data(), R.data() };
    const long sound = (long)(seconds * fs), total = sound + (long)(silenceSeconds * fs);
    const long tailFrom = total - (long)(0.1 * fs);
    double ppq = 0.0;
    long done = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (done < total)
    {
        int n = block > 0 ? block : rng.range(1, kMaxBlock);
        n = (int)std::min<long>(n, total - done);
        sig.fill(L.data(), R.data(), n, done >= sound);
        if (sweep)
            for (int k = 0; k < 3; ++k)
            {
                const int i = rng.range(0, p.numParams() - 1);
                if (p.param(i).automatable) p.setNormalised(i, rng.unit());
            }
        mpc::ProcessContext ctx;
        ctx.inputs = io; ctx.outputs = io;
        ctx.numInputs = 2; ctx.numOutputs = 2;
        ctx.numFrames = n; ctx.sampleRate = fs;
        ctx.transport.valid = ctx.transport.playing = ctx.transport.tempoValid = ctx.transport.ppqValid = true;
        ctx.transport.bpm = 120.0; ctx.transport.ppqPos = ppq; ctx.transport.samplePos = (double)done;
        {
            mpc::ScopedDenormalsOff noDenormals;
            p.process(ctx);
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float x = io[c][i];
                if (!std::isfinite(x)) { st.finite = false; continue; }
                st.peak = std::max(st.peak, std::fabs(x));
                if (done + i >= tailFrom) st.tailPeak = std::max(st.tailPeak, std::fabs(x));
            }
        ppq += (double)n / fs * 2.0;          // 120 BPM = 2 quarter notes a second
        done += n;
    }
    st.cpuSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

void checkPlugin(const Entry& e)
{
    // ---- Description ----------------------------------------------------------------------
    std::unique_ptr<mpc::Plugin> p = e.make();
    const int nParams = p->numParams(), nPrograms = p->numPrograms();
    int readOuts = 0;
    std::set<std::string> ids;
    bool idsOk = true;
    for (int i = 0; i < nParams; ++i)
    {
        if (!p->param(i).automatable) ++readOuts;
        idsOk = idsOk && !p->param(i).id.empty() && ids.insert(p->param(i).id).second;
    }
    check(nParams > 0 && nPrograms > 0, e.name, fmt("%.0f parameters (%.0f read-outs), %.0f programs", nParams, readOuts, nPrograms));
    check(idsOk, e.name, "parameter ids present and unique");
    check(std::string(p->programName(0)) == "Init", e.name, "program 0 is Init");

    // ---- Every program at every rate, random block sizes ----------------------------------
    for (double fs : kRates)
    {
        bool allFinite = true, noBlowUp = true;
        float worstPeak = 0.0f;
        int latency = 0;
        for (int prog = 0; prog < nPrograms; ++prog)
        {
            std::unique_ptr<mpc::Plugin> q = e.make();
            q->prepare(fs, kMaxBlock);
            q->setProgram(prog);
            q->reset();
            latency = q->info().latencySamples;
            const RunStats st = run(*q, fs, 1.0, 0.5, 1000u + (uint32_t)prog);
            allFinite = allFinite && st.finite;
            noBlowUp = noBlowUp && st.peak < 8.0f;          // +18 dBFS: far past anything musical
            worstPeak = std::max(worstPeak, st.peak);
        }
        check(allFinite && noBlowUp, e.name,
              fmt("%.1f kHz, all programs, blocks 1-512: finite, loudest peak %+.1f dBFS, latency %.0f", fs / 1000.0, toDb(worstPeak), latency));
    }

    // ---- Parameters moving while audio runs -----------------------------------------------
    // Random settings are not musical: Input and Output alone reach +24 dB each in Azoth and
    // Calcinator, so peaks of +20 to +30 dBFS are by design. The check is for runaway (a filter or
    // feedback loop blowing up), not loudness: finite, and below +60 dBFS.
    for (double fs : { 44100.0, 96000.0 })
    {
        std::unique_ptr<mpc::Plugin> q = e.make();
        q->prepare(fs, kMaxBlock);
        q->reset();
        const RunStats st = run(*q, fs, 3.0, 0.0, 777u, true);
        check(st.finite && st.peak < 1000.0f, e.name, fmt("%.1f kHz, random parameter moves every block: finite, no runaway (peak %+.1f dBFS)", fs / 1000.0, toDb(st.peak)));
    }

    // ---- State round trip (the MPC's own chunk) -------------------------------------------
    {
        Rng rng(4242u);
        std::unique_ptr<mpc::Plugin> a = e.make();
        for (int i = 0; i < nParams; ++i)
            if (a->param(i).automatable) a->setNormalised(i, rng.unit());
        const std::vector<uint8_t> chunk = a->internalSaveState();
        std::unique_ptr<mpc::Plugin> b = e.make();
        const bool loaded = b->internalLoadState(chunk.data(), chunk.size());
        int mismatches = 0;
        for (int i = 0; i < nParams; ++i)
            if (std::fabs(a->getNormalised(i) - b->getNormalised(i)) > 1e-6f) ++mismatches;
        const std::vector<uint8_t> again = b->internalSaveState();
        check(loaded && mismatches == 0, e.name, fmt("state round trip: %.0f of %.0f parameters restored", nParams - mismatches, nParams));
        check(again == chunk, e.name, fmt("state round trip: re-saved chunk byte-identical (%.0f bytes)", (double)chunk.size()));
    }

    // ---- Information: tail and CPU --------------------------------------------------------
    {
        std::unique_ptr<mpc::Plugin> q = e.make();
        q->prepare(48000.0, kMaxBlock);
        q->reset();
        const RunStats st = run(*q, 48000.0, 1.0, 4.0, 99u);
        info(e.name, fmt("Init, 48 kHz: last 100 ms of a 4 s silence peaks at %.1f dBFS", toDb(st.tailPeak)));
    }
    {
        std::unique_ptr<mpc::Plugin> q = e.make();
        const int last = nPrograms - 1;          // the last program tends to switch most modules on
        q->prepare(48000.0, kMaxBlock);
        q->setProgram(last);
        q->reset();
        const double seconds = 10.0;
        const RunStats st = run(*q, 48000.0, seconds, 0.0, 5u, false, 128);
        info(e.name, fmt("CPU, program %.0f at 48 kHz, 128-frame blocks: %.2f %% of one core", last, st.cpuSeconds / seconds * 100.0));
    }
}

} // namespace

int main()
{
    std::printf("core_check: %d plugin core(s), %s build\n", (int)(sizeof kPlugins / sizeof kPlugins[0]),
#if defined(__aarch64__) || defined(_M_ARM64)
                "arm64"
#elif defined(__x86_64__) || defined(_M_X64)
                "x86_64"
#else
                "other"
#endif
    );
    for (const Entry& e : kPlugins) checkPlugin(e);
    std::printf("Result: %s (%d passed, %d failed)\n", failed == 0 ? "PASS" : "FAIL", passed, failed);
    return failed == 0 ? 0 : 1;
}
