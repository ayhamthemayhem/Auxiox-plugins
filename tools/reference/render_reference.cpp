// render_reference: renders every built-in program of one Auxiox plugin through a fixed,
// deterministic test signal and writes one 32-bit float WAV per program plus a manifest.
//
// Why: these renders are the sound of the MPC build. A port (VST3 / AU / CLAP / desktop) renders
// the same signal through the same program and is null-tested against them with
// tools/reference/null_test.py. See docs/sound-reference.md.
//
// Build and run through tools/reference/render_all.sh, or by hand from the SDK root:
//
//   c++ -std=c++17 -O2 -Iframework \
//       -DAUX_PLUGIN_SRC='"../../Adept/src/Adept.cpp"' -DAUX_PLUGIN_CLASS=Adept \
//       plugins/tools/reference/render_reference.cpp -o plugins/Adept/build/render_reference
//   plugins/Adept/build/render_reference plugins/reference/Adept
//
// The test signal is generated here, not read from a file, with its own integer random
// generator, so it is bit-identical on every platform. It is 44.1 kHz stereo (the MPC's rate):
//    0.0 – 2.0 s  drum loop at 120 BPM (kick, snare, hats), peak −6.6 dBFS, hats and snare noise decorrelated
//    2.0 – 4.0 s  logarithmic sine sweep 20 Hz → 20 kHz at −12 dBFS (R leads L by 0.5 rad)
//    4.0 – 5.0 s  decorrelated pink-ish noise, −20 dBFS RMS
//    5.0 – 7.0 s  silence (tails, echoes, noise floors, the REST state)
// The input itself is written as input.wav.
//
// Host conditions (match these in a port): sample rate 44100, blocks of 128 frames, the
// transport playing at 120 BPM from ppq 0, denormals flushed, a fresh instance per program,
// order: construct → prepare(44100, 512) → setProgram(k) → reset() → process.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef AUX_PLUGIN_SRC
#error "define AUX_PLUGIN_SRC (the plugin's .cpp, relative to this file) and AUX_PLUGIN_CLASS"
#endif
#include "mpc_plugin.h"
#undef  MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(PluginClass)     // no VST2 entry point: the same trick a desktop port uses (docs/porting.md)
#include AUX_PLUGIN_SRC

namespace {

constexpr double kFs = 44100.0;
constexpr int kBlock = 128;
constexpr double kBpm = 120.0;
constexpr double kPi = 3.14159265358979323846;

struct Rng                      // xorshift32: identical on every platform
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bipolar() { return (float)((double)next() / 4294967295.0 * 2.0 - 1.0); }
};

void makeSignal(std::vector<float>& L, std::vector<float>& R)
{
    const int n = (int)(kFs * 7.0);
    L.assign((size_t)n, 0.0f);
    R.assign((size_t)n, 0.0f);

    // 0–2 s: drums, 16 eighth notes at 120 BPM (beat = 22050 samples).
    Rng rng(0xA0C1u);
    const double beat = kFs * 60.0 / kBpm;
    for (int step = 0; step < 16; ++step)
    {
        const int at = (int)std::floor(step * beat / 2.0);   // 8th notes over 2 s (4 beats)
        const bool kick = (step % 4 == 0) || step == 11;
        const bool snare = (step % 8 == 4);
        if (kick)
            for (int i = 0; i < (int)(0.35 * kFs) && at + i < (int)(2.0 * kFs); ++i)
            {
                const double t = i / kFs;
                // frequency glides 150 → 50 Hz: f(t) = 50 + 100·e^(−30t), phase = 2π∫f
                const double ph = 2.0 * kPi * (50.0 * t + 100.0 * (1.0 - std::exp(-t * 30.0)) / 30.0);
                const float v = (float)(0.5 * std::sin(ph) * std::exp(-t * 9.0));
                L[(size_t)(at + i)] += v; R[(size_t)(at + i)] += v;
            }
        if (snare)
            for (int i = 0; i < (int)(0.2 * kFs) && at + i < (int)(2.0 * kFs); ++i)
            {
                const double t = i / kFs;
                const double env = std::exp(-t * 22.0);
                const float tone = (float)(0.18 * std::sin(2.0 * kPi * 190.0 * t) * std::exp(-t * 35.0));
                L[(size_t)(at + i)] += tone + (float)(0.22 * env) * rng.bipolar();
                R[(size_t)(at + i)] += tone + (float)(0.22 * env) * rng.bipolar();
            }
        // hats on every 8th, the noise first-differenced (a crude high-pass)
        float prevL = 0.0f, prevR = 0.0f;
        for (int i = 0; i < (int)(0.05 * kFs) && at + i < (int)(2.0 * kFs); ++i)
        {
            const double env = std::exp(-(i / kFs) * 90.0) * (step % 2 ? 0.07 : 0.1);
            const float nl = rng.bipolar(), nr = rng.bipolar();
            L[(size_t)(at + i)] += (float)env * (nl - prevL);
            R[(size_t)(at + i)] += (float)env * (nr - prevR);
            prevL = nl; prevR = nr;
        }
    }

    for (int i = 0; i < (int)(2.0 * kFs); ++i) { L[(size_t)i] *= 0.5f; R[(size_t)i] *= 0.5f; }   // drum peak −6.6 dBFS

    // 2–4 s: log sweep 20 Hz → 20 kHz at −12 dBFS.
    {
        const int a = (int)(2.0 * kFs), len = (int)(2.0 * kFs);
        const double f0 = 20.0, f1 = 20000.0, T = len / kFs, k = std::log(f1 / f0);
        const double amp = std::pow(10.0, -12.0 / 20.0);
        for (int i = 0; i < len; ++i)
        {
            const double t = i / kFs;
            const double ph = 2.0 * kPi * f0 * T / k * (std::exp(t / T * k) - 1.0);
            const double fade = std::min(1.0, std::min(t / 0.01, (T - t) / 0.01));
            L[(size_t)(a + i)] = (float)(amp * fade * std::sin(ph));
            R[(size_t)(a + i)] = (float)(amp * fade * std::sin(ph + 0.5));
        }
    }

    // 4–5 s: pink-ish noise (Paul Kellet's economy filter), decorrelated.
    {
        Rng nl(0x51A7u), nr(0x7E11u);
        double bl[3] = {0, 0, 0}, br[3] = {0, 0, 0};
        const int a = (int)(4.0 * kFs), len = (int)(1.0 * kFs);
        for (int i = 0; i < len; ++i)
        {
            const double wl = nl.bipolar(), wr = nr.bipolar();
            bl[0] = 0.99765 * bl[0] + wl * 0.0990460; bl[1] = 0.96300 * bl[1] + wl * 0.2965164; bl[2] = 0.57000 * bl[2] + wl * 1.0526913;
            br[0] = 0.99765 * br[0] + wr * 0.0990460; br[1] = 0.96300 * br[1] + wr * 0.2965164; br[2] = 0.57000 * br[2] + wr * 1.0526913;
            const double fade = std::min(1.0, std::min(i / (0.01 * kFs), (len - i) / (0.01 * kFs)));
            L[(size_t)(a + i)] = (float)(0.06 * fade * (bl[0] + bl[1] + bl[2] + wl * 0.1848));
            R[(size_t)(a + i)] = (float)(0.06 * fade * (br[0] + br[1] + br[2] + wr * 0.1848));
        }
    }
}

bool writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint32_t frames = (uint32_t)L.size(), data = frames * 8u;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36u + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(3 /* IEEE float */); u16(2); u32((uint32_t)kFs);
    u32((uint32_t)kFs * 8u); u16(8); u16(32);
    std::fwrite("data", 1, 4, f); u32(data);
    for (uint32_t i = 0; i < frames; ++i) { std::fwrite(&L[i], 4, 1, f); std::fwrite(&R[i], 4, 1, f); }
    std::fclose(f);
    return true;
}

uint64_t fnv1a(const std::vector<float>& L, const std::vector<float>& R)
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const float& v) {
        unsigned char b[4]; std::memcpy(b, &v, 4);
        for (unsigned char c : b) { h ^= c; h *= 1099511628211ull; }
    };
    for (size_t i = 0; i < L.size(); ++i) { mix(L[i]); mix(R[i]); }
    return h;
}

double dbfs(double v) { return v > 0.0 ? 20.0 * std::log10(v) : -999.0; }

std::string fileSafe(const std::string& s)
{
    std::string o;
    for (char c : s) o += (std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '-');
    return o;
}

std::string jsonEscape(const std::string& s)
{
    std::string o;
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
    return o;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: %s <output folder>\n", argv[0]); return 1; }
    const std::string out = argv[1];

    std::vector<float> inL, inR;
    makeSignal(inL, inR);
    writeWav(out + "/input.wav", inL, inR);

    AUX_PLUGIN_CLASS probe;
    const int programs = probe.numPrograms();
    std::string manifest = "{\n  \"plugin\": \"" + std::string(probe.info().name) + "\",\n";
    manifest += "  \"version\": " + std::to_string(probe.info().version) + ",\n";
    manifest += "  \"sampleRate\": 44100, \"block\": 128, \"bpm\": 120, \"seconds\": 7,\n";
    manifest += "  \"input\": {\"file\": \"input.wav\", \"fnv1a64\": \"" + [&] { char b[20]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)fnv1a(inL, inR)); return std::string(b); }() + "\"},\n";
    manifest += "  \"programs\": [\n";

    for (int k = 0; k < programs; ++k)
    {
        AUX_PLUGIN_CLASS p;
        p.prepare(kFs, 512);
        p.setProgram(k);
        p.reset();

        std::vector<float> L = inL, R = inR;
        double ppq = 0.0;
        for (size_t pos = 0; pos < L.size(); pos += kBlock)
        {
            const int n = (int)std::min<size_t>(kBlock, L.size() - pos);
            const float* ins[2] = { L.data() + pos, R.data() + pos };
            float* outs[2] = { L.data() + pos, R.data() + pos };
            mpc::ProcessContext ctx;
            ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2;
            ctx.numFrames = n; ctx.sampleRate = kFs;
            ctx.transport.valid = true; ctx.transport.playing = true;
            ctx.transport.tempoValid = true; ctx.transport.bpm = kBpm;
            ctx.transport.ppqValid = true; ctx.transport.ppqPos = ppq;
            ctx.transport.samplePos = (double)pos;
            mpc::ScopedDenormalsOff ftz;
            p.process(ctx);
            ppq += n / kFs * kBpm / 60.0;
        }

        double peak = 0.0, sum = 0.0;
        bool finite = true;
        for (size_t i = 0; i < L.size(); ++i)
        {
            if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
            peak = std::max(peak, (double)std::max(std::fabs(L[i]), std::fabs(R[i])));
            sum += (double)L[i] * L[i] + (double)R[i] * R[i];
        }
        const double rms = std::sqrt(sum / (2.0 * L.size()));
        char name[160];
        std::snprintf(name, sizeof name, "%02d-%s.wav", k, fileSafe(p.programName(k)).c_str());
        writeWav(out + "/" + name, L, R);
        char line[512];
        std::snprintf(line, sizeof line,
                      "    {\"index\": %d, \"name\": \"%s\", \"file\": \"%s\", \"peakDbfs\": %.2f, \"rmsDbfs\": %.2f, \"finite\": %s, \"fnv1a64\": \"%016llx\"}%s\n",
                      k, jsonEscape(p.programName(k)).c_str(), name, dbfs(peak), dbfs(rms), finite ? "true" : "false",
                      (unsigned long long)fnv1a(L, R), k + 1 < programs ? "," : "");
        manifest += line;
        std::printf("%-12s %2d %-18s peak %7.2f dBFS  rms %7.2f dBFS%s\n", probe.info().name, k,
                    p.programName(k), dbfs(peak), dbfs(rms), finite ? "" : "  NON-FINITE");
    }
    manifest += "  ]\n}\n";
    FILE* f = std::fopen((out + "/manifest.json").c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s/manifest.json\n", out.c_str()); return 1; }
    std::fputs(manifest.c_str(), f);
    std::fclose(f);
    return 0;
}
