// scene_clock_test.cpp - test of the Auxiox scene clock (params/display_publisher.h, SceneClock): the read-only
// "Scene" parameter the suite's pixel windows follow (0..7 LOOP at 6 fps, 8..15 HIT at 8 fps once, 16..19 REST
// at 2 fps).
//
// SPDX-License-Identifier: MIT
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/scene_clock_test.cpp -o /tmp/scene_clock_test && /tmp/scene_clock_test
//
// Every case runs at 44.1 and 48 kHz, with random block sizes (32..512 frames a call) and with fixed 32- and
// 512-frame blocks. The clock sits in a minimal plugin (one parameter, Scene) whose host callback records every
// notification, so the test sees exactly what the MPC would.
//
//   1  silence from load: REST frames only, stepping at 2 fps
//   2  a steady sine at -12 dBFS after a fade-in (60 Hz and 1 kHz): at most one HIT at its start, then LOOP at
//      6 fps through all 8 frames, no other HIT over 10 s; then 2 s of silence -> REST
//   3  kick-like bursts every 0.5 s: one onset and one HIT start per burst
//   4  bursts every 0.2 s: an onset per burst, but HIT restarts only from frame 11 on (never at 8..10)
//   5  the wake threshold: -45 dBFS leaves REST (LOOP, no HIT), -55 dBFS does not
//   6  run = false: no notification and no state change (a clock that never saw those blocks agrees)
//   7  notifications: one per frame change, none otherwise; a rewritten parameter is corrected on the next tick
//
// Prints one PASS / FAIL line per check and a final Result line; exit code 0 = all pass.

#include "../params/module_params.h"
#include "../params/display_publisher.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include <vector>

using namespace auxiox;

namespace {

int g_failures = 0, g_passes = 0;
void check(bool ok, const char* what, const char* detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? ": " : "", detail);
    (ok ? g_passes : g_failures)++;
}

constexpr double kPi = 3.14159265358979323846;

// The host side: every audioMasterAutomate the plugin sends.
struct Note { int index; float value; };
std::vector<Note> g_notes;
VstIntPtr hostCallback(AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt)
{
    if (opcode == audioMasterAutomate) g_notes.push_back({ index, opt });
    return 0;
}
AEffect g_effect = {};

mpc::PluginInfo stubInfo()
{
    mpc::PluginInfo info;
    info.name = "SceneStub"; info.vendor = "Auxiox"; info.numInputs = 2; info.numOutputs = 2;
    return info;
}

// A plugin with only the Scene parameter, at index 1 (index 0 is a dummy, as in the suite Scene is never 0).
struct Stub : mpc::Plugin
{
    SceneClock clock;
    Stub() : mpc::Plugin(stubInfo())
    {
        addParam(mpc::floatParam("output", "Output", -24.0f, 0.0f, 0.0f));
        clock.param = addParam(displayParam("scene", "Scene", 0.0f, (float)(SceneClock::kFrames - 1), 16.0f));
        host_ = hostCallback;
        effect_ = &g_effect;
    }
    void process(mpc::ProcessContext&) override {}
    int scene() const { return (int)std::lround(get(clock.param)); }
};

using Signal = std::function<float(double t)>;   // the left channel; the right is 0.9 x the left

// A host may pick a strip's frame from the normalised value by rounding or truncating value x (frames - 1)
// (in float or double), or by binning value x frames. All of them must give frame k.
bool hostsAgree(float n, int k)
{
    const int last = SceneClock::kFrames - 1;
    if (k < 0 || k > last) return false;
    const int bin = std::min((int)std::floor((double)n * SceneClock::kFrames), last);
    return (int)std::lround((double)n * last) == k && (int)std::floor((double)n * last) == k
        && (int)std::floor(n * (float)last) == k && bin == k;
}
std::set<int> g_seen;   // every frame shown in any run

// One run: the clock fed block by block; what the screen showed after each block.
struct Trace
{
    std::vector<double> t;        // time at the end of each block, s
    std::vector<int> frame;       // the Scene parameter after it
    bool notesOk = true;          // every block: one notification exactly when the parameter changed, of its value
    bool exact = true;            // every value a frame index 0..19, read alike by rounding and truncating hosts
    int  notes = 0;
    unsigned onsets = 0;
};

// blockMode: 0 random 32..512, else that fixed size.
Trace runClock(Stub& p, double fs, double seconds, const Signal& sig, int blockMode, unsigned seed = 1,
               double t0 = 0.0, bool run = true)
{
    Trace tr;
    std::mt19937 rng(seed);
    const long total = (long)(seconds * fs);
    std::vector<float> L(512), R(512);
    for (long pos = 0; pos < total; )
    {
        int n = blockMode > 0 ? blockMode : 32 + (int)(rng() % 481);
        if (n > total - pos) n = (int)(total - pos);
        for (int i = 0; i < n; ++i)
        {
            L[(size_t)i] = sig(t0 + (double)(pos + i) / fs);
            R[(size_t)i] = 0.9f * L[(size_t)i];
        }
        const float before = p.get(p.clock.param);
        g_notes.clear();
        p.clock.tick(p, SceneClock::peak(L.data(), R.data(), n), n, run);
        pos += n;
        const float after = p.get(p.clock.param);
        const bool changed = after != before;
        if (changed != (g_notes.size() == 1) || g_notes.size() > 1) tr.notesOk = false;
        if (g_notes.size() == 1 && (g_notes[0].index != p.clock.param || g_notes[0].value != p.getNormalised(p.clock.param)))
            tr.notesOk = false;
        tr.notes += (int)g_notes.size();
        if (!hostsAgree(p.getNormalised(p.clock.param), (int)std::lround(after)) || std::fabs(after - std::round(after)) > 1e-5f)
            tr.exact = false;
        g_seen.insert((int)std::lround(after));
        tr.t.push_back(t0 + (double)pos / fs);
        tr.frame.push_back((int)std::lround(after));
    }
    tr.onsets = p.clock.onsets();
    return tr;
}

bool isLoop(int f) { return f >= SceneClock::kLoopFirst && f < SceneClock::kLoopFirst + SceneClock::kLoop; }
bool isHit(int f)  { return f >= SceneClock::kHitFirst && f < SceneClock::kHitFirst + SceneClock::kHit; }
bool isRest(int f) { return f >= SceneClock::kRestFirst && f < SceneClock::kRestFirst + SceneClock::kRest; }

// Frame changes inside [a, b) seconds, and the set of frames shown there.
int stepsIn(const Trace& tr, double a, double b, std::set<int>* seen = nullptr)
{
    int steps = 0;
    for (size_t k = 1; k < tr.frame.size(); ++k)
    {
        if (tr.t[k] < a || tr.t[k] >= b) continue;
        if (seen) seen->insert(tr.frame[k]);
        if (tr.frame[k] != tr.frame[k - 1]) ++steps;
    }
    return steps;
}

// HIT starts: entries into frame 8 (LOOP and REST wrap within themselves, HIT only counts up from 8).
// prevBad counts restarts from 9 or 10 (the rule allows them from 11 on).
int hitStarts(const Trace& tr, int* prevBad = nullptr, double from = 0.0)
{
    int starts = 0, bad = 0;
    for (size_t k = 0; k < tr.frame.size(); ++k)
    {
        if (tr.t[k] < from) continue;
        const int prev = k > 0 ? tr.frame[k - 1] : 16;
        if (tr.frame[k] == SceneClock::kHitFirst && prev != SceneClock::kHitFirst)
        {
            ++starts;
            if (isHit(prev) && prev < SceneClock::kHitFirst + SceneClock::kRestartFrom) ++bad;
        }
    }
    if (prevBad) *prevBad = bad;
    return starts;
}

// A kick-like burst every `period` s from `start`: a 60 Hz sine, 10 ms linear attack, then an exponential
// decay (80 ms), peaking at -6 dBFS.
Signal kicks(double period, double start, double end = 1e9)
{
    auto raw = [](double u) {
        const double env = u < 0.01 ? u / 0.01 : std::exp(-(u - 0.01) / 0.08);
        return env * std::sin(2.0 * kPi * 60.0 * u);
    };
    double pk = 0.0;
    for (double u = 0.0; u < 0.1; u += 1e-6) pk = std::max(pk, std::fabs(raw(u)));
    const double g = 0.5 / pk;
    return [=](double t) -> float {
        if (t < start || t >= end) return 0.0f;
        return (float)(g * raw(std::fmod(t - start, period)));
    };
}

const char* modeName(int m) { return m == 0 ? "random blocks" : (m == 32 ? "32-frame blocks" : "512-frame blocks"); }

} // namespace

int main()
{
    char buf[300];
    bool notesOk = true, exact = true;
    auto keep = [&](const Trace& tr) { notesOk = notesOk && tr.notesOk; exact = exact && tr.exact; };

    {
        Stub p;
        check(p.param(p.clock.param).min == 0.0f && p.param(p.clock.param).max == 19.0f && p.param(p.clock.param).def == 16.0f
              && !p.param(p.clock.param).automatable, "the parameter: 0..19, default 16 (REST), read-only");
        check(SceneClock::kLoop == 8 && SceneClock::kHit == 8 && SceneClock::kRest == 4 && SceneClock::kFrames == 20
              && SceneClock::kLoopFps == 6.0 && SceneClock::kHitFps == 8.0 && SceneClock::kRestFps == 2.0
              && SceneClock::kHitFirst == 8 && SceneClock::kRestFirst == 16
              && SceneClock::kHitFirst + SceneClock::kRestartFrom == 11,
              "the layout: LOOP 0..7 at 6 fps, HIT 8..15 at 8 fps, REST 16..19 at 2 fps, restart from 11");
        bool agree = true, plain = true;
        for (int k = 0; k < SceneClock::kFrames; ++k)
        {
            const float n = p.clock.normalised(p, k);
            p.setNormalised(p.clock.param, n);
            if (!hostsAgree(n, k)) agree = false;
            if ((int)std::lround(p.get(p.clock.param)) != k || std::fabs(p.get(p.clock.param) - (float)k) > 1e-5f) plain = false;
        }
        check(agree && plain, "every frame 0..19 reads the same whether a host rounds or truncates value x 19 (or bins value x 20)");
    }

    for (double fs : { 44100.0, 48000.0 })
    for (int mode : { 0, 32, 512 })
    {
        // ---- 1. silence from load ----
        {
            Stub p; p.clock.prepare(fs);
            const Trace tr = runClock(p, fs, 12.0, [](double) { return 0.0f; }, mode, 11);
            keep(tr);
            bool rest = true;
            for (int f : tr.frame) if (!isRest(f)) rest = false;
            std::set<int> seen;
            const int steps = stepsIn(tr, 2.0, 12.0, &seen);
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s: %d steps in 2..12 s (expect 20), %d frames seen", fs, modeName(mode),
                          steps, (int)seen.size());
            check(rest && steps >= 19 && steps <= 21 && seen.size() == 4, "1 silence from load: REST only (16..19) at 2 fps", buf);
        }

        // ---- 2. a steady sine after a fade-in, then silence ----
        for (double hz : { 60.0, 1000.0 })
        {
            Stub p; p.clock.prepare(fs);
            const double a = std::pow(10.0, -12.0 / 20.0), on = 0.5, fade = 0.02, off = 10.5;
            const Signal sine = [=](double t) -> float {
                if (t < on || t >= off) return 0.0f;
                const double g = t < on + fade ? (t - on) / fade : 1.0;
                return (float)(a * g * std::sin(2.0 * kPi * hz * (t - on)));
            };
            const Trace tr = runClock(p, fs, 13.5, sine, mode, 21);
            keep(tr);
            const int starts = hitStarts(tr);
            bool lateHit = false, loopOnly = true;
            for (size_t k = 0; k < tr.frame.size(); ++k)
            {
                if (tr.t[k] >= on + 1.5 && tr.t[k] < off && isHit(tr.frame[k])) lateHit = true;
                if (tr.t[k] >= on + 1.5 && tr.t[k] < off && !isLoop(tr.frame[k])) loopOnly = false;
            }
            std::set<int> seen;
            const int steps = stepsIn(tr, 3.0, 10.0, &seen);
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s, %.0f Hz sine: %d HIT start(s), %u onset(s); %d steps in 3..10 s "
                          "(expect 42), %d LOOP frames seen", fs, modeName(mode), hz, starts, tr.onsets, steps, (int)seen.size());
            check(starts <= 1 && !lateHit && loopOnly && steps >= 41 && steps <= 43 && seen.size() == 8,
                  "2 steady sine at -12 dBFS: at most one HIT at its start, then LOOP 0..7 at 6 fps, no other HIT in 10 s", buf);
            // the sine stops at 10.5 s: REST after 2 s of silence (within a block), not before
            double restAt = -1.0;
            for (size_t k = 0; k < tr.frame.size(); ++k) if (tr.t[k] > off && isRest(tr.frame[k])) { restAt = tr.t[k] - off; break; }
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s, %.0f Hz sine: REST %.3f s after the sound stopped", fs, modeName(mode), hz, restAt);
            // (the block the sound ends in still counts as sound, and REST shows at the end of a block: two blocks late at most)
            check(restAt > 2.0 && restAt < 2.0 + 2.0 * 512.0 / fs + 1e-9, "2 silence after sound: REST once silent for more than 2 s", buf);
        }

        // ---- 3. kick-like bursts every 0.5 s (120 BPM) ----
        {
            Stub p; p.clock.prepare(fs);
            const int bursts = 20;
            const Trace tr = runClock(p, fs, 0.25 + 0.5 * bursts, kicks(0.5, 0.25, 0.25 + 0.5 * bursts), mode, 31);
            keep(tr);
            int bad = 0;
            const int starts = hitStarts(tr, &bad);
            bool barkOnly = true;   // after the first kick: always in HIT's first five frames (one bark per kick)
            for (size_t k = 0; k < tr.frame.size(); ++k)
                if (tr.t[k] > 0.3 && tr.t[k] < 0.25 + 0.5 * bursts && !(tr.frame[k] >= 8 && tr.frame[k] <= 12)) barkOnly = false;
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s: %d bursts, %u onsets, %d HIT starts", fs, modeName(mode), bursts, tr.onsets, starts);
            check((int)tr.onsets == bursts && starts == bursts && bad == 0 && barkOnly,
                  "3 a burst every 0.5 s: exactly one HIT start per burst (frames 8..12 only)", buf);
        }

        // ---- 4. bursts every 0.2 s: the restart rule ----
        {
            Stub p; p.clock.prepare(fs);
            const int bursts = 50;
            const Trace tr = runClock(p, fs, 0.25 + 0.2 * bursts, kicks(0.2, 0.25, 0.25 + 0.2 * bursts), mode, 41);
            keep(tr);
            int bad = 0;
            const int starts = hitStarts(tr, &bad);
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s: %d bursts, %u onsets, %d HIT starts (expect 25: every other burst), "
                          "%d from frames 9..10", fs, modeName(mode), bursts, tr.onsets, starts, bad);
            check((int)tr.onsets >= bursts - 2 && bad == 0 && starts >= 24 && starts <= 26,
                  "4 a burst every 0.2 s: HIT restarts only from frame 11 on, never at 8..10", buf);
        }

        // ---- 5. the wake threshold ----
        {
            const auto quiet = [](double db) {
                const double a = std::pow(10.0, db / 20.0);
                return Signal([=](double t) { return (float)(a * std::sin(2.0 * kPi * 440.0 * t)); });
            };
            Stub p45; p45.clock.prepare(fs);
            const Trace t45 = runClock(p45, fs, 2.0, quiet(-45.0), mode, 51);
            Stub p55; p55.clock.prepare(fs);
            const Trace t55 = runClock(p55, fs, 2.0, quiet(-55.0), mode, 52);
            keep(t45); keep(t55);
            bool loop45 = true, rest55 = true;
            for (int f : t45.frame) if (!isLoop(f)) loop45 = false;
            for (int f : t55.frame) if (!isRest(f)) rest55 = false;
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s", fs, modeName(mode));
            check(loop45 && t45.onsets == 0 && rest55, "5 -45 dBFS wakes REST into LOOP (no HIT: under -34 dBFS); -55 dBFS stays asleep", buf);
        }

        // ---- 6. run = false: nothing at all ----
        {
            const Signal drums = kicks(0.5, 0.1);
            Stub off; off.clock.prepare(fs);
            g_notes.clear();
            const Trace tOff = runClock(off, fs, 5.0, drums, mode, 61, 0.0, false);
            const bool still = tOff.notes == 0 && off.scene() == 16 && off.clock.frame() == 16 && off.clock.onsets() == 0;

            // A runs, stops for 3 s of loud kicks, runs again; B never sees the stopped stretch. They must agree.
            Stub a, b; a.clock.prepare(fs); b.clock.prepare(fs);
            const Trace a1 = runClock(a, fs, 2.0, drums, mode, 62, 0.0);
            const Trace b1 = runClock(b, fs, 2.0, drums, mode, 62, 0.0);
            const int frameBefore = a.clock.frame();
            const Trace a2 = runClock(a, fs, 3.0, kicks(0.13, 2.0), mode, 63, 2.0, false);
            const bool frozen = a2.notes == 0 && a.clock.frame() == frameBefore && a.scene() == frameBefore;
            const Trace a3 = runClock(a, fs, 6.0, drums, mode, 64, 5.0);
            const Trace b3 = runClock(b, fs, 6.0, drums, mode, 64, 5.0);
            keep(a1); keep(b1); keep(a3); keep(b3);
            const bool same = a3.frame == b3.frame && a3.onsets == b3.onsets;
            std::snprintf(buf, sizeof buf, "%.0f Hz, %s: %d notifications while stopped", fs, modeName(mode), tOff.notes + a2.notes);
            check(still && frozen && same, "6 run = false: no notification, no state change (agrees with a clock that never saw it)", buf);
        }
    }

    // ---- 7. notifications ----
    check(notesOk, "7 one notification exactly when the frame changes, carrying the new value; none otherwise (every run above)");
    check(exact, "7 every value a frame index 0..19 that rounding and truncating hosts read alike (every run above)");
    std::snprintf(buf, sizeof buf, "%d of 20 frames shown", (int)g_seen.size());
    check(g_seen.size() == 20, "7 the runs above show every frame 0..19", buf);
    {
        Stub p; p.clock.prepare(44100.0);
        std::vector<float> z(256, 0.0f);
        g_notes.clear();
        p.clock.tick(p, 0.0f, 256, true);
        const bool quietStart = g_notes.empty() && p.scene() == 16;
        p.set(p.clock.param, 3.0f);   // as a program or state load would
        g_notes.clear();
        p.clock.tick(p, 0.0f, 256, true);
        const bool corrected = g_notes.size() == 1 && p.scene() == 16;
        g_notes.clear();
        p.clock.tick(p, 0.0f, 256, true);
        check(quietStart && corrected && g_notes.empty(),
              "7 no notification while the frame holds; a rewritten parameter is put back once on the next tick");
    }

    // ---- 8. adopt: a program or state load carries on from the loaded frame ----
    for (double fs : { 44100.0, 48000.0 })
    {
        // host_sim's state check: load a chunk mid-HIT (12), then 2 blocks of a -12 dBFS sine with a noise burst
        // 1.7 ms in. The burst must not restart HIT (a load is no onset), and nothing may be redrawn.
        Stub p; p.clock.prepare(fs);
        p.set(p.clock.param, 12.0f);
        p.clock.adopt(p.get(p.clock.param));
        std::mt19937 noise(5);
        const Signal hs = [&](double t) -> float {
            float v = 0.251f * (float)std::sin(2.0 * kPi * 220.0 * t);
            if (t >= 0.0017 && t < 0.0517) v += 0.3f * ((float)(noise() & 0xffff) / 32768.0f - 1.0f);
            return v;
        };
        const Trace a = runClock(p, fs, 0.1, hs, 128, 81);
        bool held = a.notes == 0;
        for (int f : a.frame) if (f != 12) held = false;
        // then silence: HIT plays out (13, 14, 15), LOOP, and REST once silent for 2 s
        const Trace b = runClock(p, fs, 3.0, [](double) { return 0.0f; }, 0, 82, 0.1);
        keep(a); keep(b);
        std::vector<int> order;
        for (int f : b.frame) if (order.empty() || order.back() != f) order.push_back(f);
        if (!order.empty() && order[0] == 12) order.erase(order.begin());
        const bool playsOut = order.size() >= 5 && order[0] == 13 && order[1] == 14 && order[2] == 15 && isLoop(order[3])
                           && isRest(order.back());
        std::snprintf(buf, sizeof buf, "%.0f Hz: %d notifications in the 0.1 s after the load; then 12, %d, %d, %d, %d ... %d", fs,
                      a.notes, order.size() > 0 ? order[0] : -1, order.size() > 1 ? order[1] : -1, order.size() > 2 ? order[2] : -1,
                      order.size() > 3 ? order[3] : -1, order.empty() ? -1 : order.back());
        check(held && playsOut, "8 adopt: a load mid-HIT holds its frame (no redraw, the burst is no onset), then plays on", buf);

        Stub q; q.clock.prepare(fs);
        q.set(q.clock.param, 18.0f);
        q.clock.adopt(q.get(q.clock.param));
        const Trace c = runClock(q, fs, 0.6, [](double) { return 0.0f; }, 0, 83);
        keep(c);
        check(c.frame.front() == 18 && c.frame.back() == 19, "8 adopt: a load in REST carries on from its frame (18, then 19 after 0.5 s)");
    }

    std::printf("Result: %s (%d passed, %d failed)\n", g_failures ? "FAIL" : "PASS", g_passes, g_failures);
    return g_failures ? 1 : 0;
}
