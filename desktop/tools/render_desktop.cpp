// render_desktop: renders the reference conditions through a built desktop plugin binary.
//
// The MPC reference renders (tools/reference/render_reference.cpp) run the plugin class directly.
// This tool loads the shipping binary instead (a .vst3 bundle, or an installed .component), the
// way a DAW does, and renders the same input under the same host conditions:
//   44.1 kHz, the transport playing at 120 BPM from ppq 0, a fresh instance per program,
//   prepare → set program → process, in blocks of --block frames (128 for the reference).
// The WAVs it writes carry the reference's file names, so tools/reference/null_test.py can
// compare the two folders (desktop/tools/null_test.sh does both steps).
//
// It also checks what a DAW relies on: the plugin's name, a state round trip through the binary,
// and the latency it reports.
//
// usage: auxiox_render_desktop <plugin> <input.wav> <out folder> [--block N] [--max-block N] [--expect-name NAME]

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr double kFs = 44100.0;
constexpr double kBpm = 120.0;

bool readWav(const std::string& path, std::vector<float>& L, std::vector<float>& R)
{
    juce::MemoryBlock data;
    if (!juce::File(path).loadFileAsData(data) || data.getSize() < 12) return false;
    const auto* b = static_cast<const uint8_t*>(data.getData());
    if (std::memcmp(b, "RIFF", 4) != 0 || std::memcmp(b + 8, "WAVE", 4) != 0) return false;
    auto u16 = [&](size_t at) { return (uint32_t)b[at] | ((uint32_t)b[at + 1] << 8); };
    auto u32 = [&](size_t at) { return u16(at) | (u16(at + 2) << 16); };
    size_t pos = 12;
    uint32_t tag = 0, channels = 0, rate = 0, bits = 0;
    while (pos + 8 <= data.getSize())
    {
        const uint32_t size = u32(pos + 4);
        const size_t body = pos + 8;
        if (std::memcmp(b + pos, "fmt ", 4) == 0) { tag = u16(body); channels = u16(body + 2); rate = u32(body + 4); bits = u16(body + 14); }
        else if (std::memcmp(b + pos, "data", 4) == 0)
        {
            if (tag != 3 || channels != 2 || bits != 32 || rate != (uint32_t)kFs) return false;
            const size_t frames = std::min<size_t>(size, data.getSize() - body) / 8;
            L.resize(frames); R.resize(frames);
            for (size_t i = 0; i < frames; ++i)
            {
                std::memcpy(&L[i], b + body + i * 8, 4);
                std::memcpy(&R[i], b + body + i * 8 + 4, 4);
            }
            return true;
        }
        pos = body + size + (size & 1);
    }
    return false;
}

bool writeWav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint32_t frames = (uint32_t)L.size(), bytes = frames * 8u;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36u + bytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(3); u16(2); u32((uint32_t)kFs); u32((uint32_t)kFs * 8u); u16(8); u16(32);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < frames; ++i) { std::fwrite(&L[i], 4, 1, f); std::fwrite(&R[i], 4, 1, f); }
    std::fclose(f);
    return true;
}

std::string fileSafe(const std::string& s)   // as render_reference.cpp names its files
{
    std::string o;
    for (char c : s) o += (std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '-');
    return o;
}

double dbfs(double v) { return v > 0.0 ? 20.0 * std::log10(v) : -999.0; }

// The reference's transport: playing at 120 BPM, ppq advancing by each block's length.
class ReferencePlayHead final : public juce::AudioPlayHead
{
public:
    double ppq = 0.0;
    juce::int64 samples = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying(true);
        p.setBpm(kBpm);
        p.setPpqPosition(ppq);
        p.setTimeInSamples(samples);
        return p;
    }
};

struct Args
{
    std::string plugin, input, out, expectName;
    int block = 128, maxBlock = 512;
};

bool parse(int argc, char** argv, Args& a)
{
    std::vector<std::string> pos;
    for (int i = 1; i < argc; ++i)
    {
        const std::string s = argv[i];
        if (s == "--block" && i + 1 < argc) a.block = std::atoi(argv[++i]);
        else if (s == "--max-block" && i + 1 < argc) a.maxBlock = std::atoi(argv[++i]);
        else if (s == "--expect-name" && i + 1 < argc) a.expectName = argv[++i];
        else pos.push_back(s);
    }
    if (pos.size() != 3 || a.block < 1 || a.maxBlock < a.block) return false;
    a.plugin = pos[0]; a.input = pos[1]; a.out = pos[2];
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    Args args;
    if (!parse(argc, argv, args))
    {
        std::fprintf(stderr, "usage: %s <plugin.vst3|plugin.component> <input.wav> <out folder> [--block N] [--max-block N] [--expect-name NAME]\n", argv[0]);
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::vector<float> inL, inR;
    if (!readWav(args.input, inL, inR)) { std::fprintf(stderr, "cannot read %s (32-bit float stereo 44.1 kHz expected)\n", args.input.c_str()); return 1; }
    juce::File(args.out).createDirectory();

    juce::AudioPluginFormatManager formats;
    juce::addHeadlessDefaultFormatsToManager(formats);
    juce::OwnedArray<juce::PluginDescription> types;
    const juce::String pluginPath(juce::File(args.plugin).getFullPathName());
    for (auto* format : formats.getFormats())
        if (format->fileMightContainThisPluginType(pluginPath)) format->findAllTypesForFile(types, pluginPath);
    if (types.isEmpty()) { std::fprintf(stderr, "no plugin found in %s\n", args.plugin.c_str()); return 1; }
    const juce::PluginDescription desc = *types[0];

    int failures = 0;
    auto check = [&failures](bool ok, const std::string& what) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str()); if (!ok) ++failures; };

    juce::String error;
    std::unique_ptr<juce::AudioPluginInstance> probe = formats.createPluginInstance(desc, kFs, args.maxBlock, error);
    if (probe == nullptr) { std::fprintf(stderr, "cannot load %s: %s\n", args.plugin.c_str(), error.toRawUTF8()); return 1; }
    const int programs = std::max(1, probe->getNumPrograms());
    probe->prepareToPlay(kFs, args.maxBlock);
    std::printf("%s by %s (%s %s): %d parameters, %d programs, latency %d at 44.1 kHz, block %d\n",
                desc.name.toRawUTF8(), desc.manufacturerName.toRawUTF8(), desc.pluginFormatName.toRawUTF8(),
                desc.version.toRawUTF8(), probe->getParameters().size(), programs, probe->getLatencySamples(), args.block);
    if (!args.expectName.empty()) check(desc.name.toStdString() == args.expectName && desc.manufacturerName == "Auxiox", "name and manufacturer as in plugin.json");

    // State round trip through the binary: random values in, a fresh instance restores them all.
    // The format adds parameters of its own (VST3: Bypass and the program list); they are the
    // host's business, so only the plugin's parameters are compared. The host wraps the state in
    // its own container, so the plugin's "MPCP" chunk is looked for inside it.
    {
        const auto& a = probe->getParameters();
        auto isPluginParameter = [&](const juce::AudioProcessorParameter* p) {
            return p != probe->getBypassParameter() && p->getName(64) != "Program";
        };
        juce::Random rng(4242);
        int compared = 0;
        for (auto* p : a)
            if (p->isAutomatable() && isPluginParameter(p)) p->setValue(rng.nextFloat());
        juce::MemoryBlock state;
        probe->getStateInformation(state);
        std::unique_ptr<juce::AudioPluginInstance> other = formats.createPluginInstance(desc, kFs, args.maxBlock, error);
        other->setStateInformation(state.getData(), (int)state.getSize());
        int mismatches = 0;
        const auto& b = other->getParameters();
        for (int i = 0; i < a.size() && i < b.size(); ++i)
        {
            if (!isPluginParameter(a[i])) continue;
            ++compared;
            if (std::fabs(a[i]->getValue() - b[i]->getValue()) > 1e-6f)
            {
                ++mismatches;
                std::printf("      mismatch #%d %s: %.6f vs %.6f\n", i, a[i]->getName(64).toRawUTF8(), a[i]->getValue(), b[i]->getValue());
            }
        }
        // A JUCE host keeps a VST3's state as XML holding the component's own state in base64; that
        // state must be the bare MPC chunk. A format without the wrapper (AU) hands it over as is.
        bool hasChunk = state.getSize() >= 4 && std::memcmp(state.getData(), "MPCP", 4) == 0;
        if (auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), (int)state.getSize()))
            for (auto* part : xml->getChildIterator())
            {
                juce::MemoryBlock decoded;
                if (decoded.fromBase64Encoding(part->getAllSubText().trim()) && decoded.getSize() >= 4
                    && std::memcmp(decoded.getData(), "MPCP", 4) == 0)
                    hasChunk = true;
            }
        check(a.size() == b.size() && mismatches == 0 && hasChunk,
              "state round trip through the binary: " + std::to_string(compared - mismatches) + " of "
                  + std::to_string(compared) + " plugin parameters restored, \"MPCP\" chunk inside ("
                  + std::to_string(state.getSize()) + " bytes)");
    }
    probe.reset();

    for (int k = 0; k < programs; ++k)
    {
        std::unique_ptr<juce::AudioPluginInstance> inst = formats.createPluginInstance(desc, kFs, args.maxBlock, error);
        if (inst == nullptr) { std::fprintf(stderr, "cannot load: %s\n", error.toRawUTF8()); return 1; }
        ReferencePlayHead head;
        inst->setPlayHead(&head);
        inst->prepareToPlay(kFs, args.maxBlock);
        inst->setCurrentProgram(k);
        const std::string programName = inst->getProgramName(k).toStdString();

        std::vector<float> L = inL, R = inR;
        juce::MidiBuffer midi;
        double ppq = 0.0;
        for (size_t pos = 0; pos < L.size(); pos += (size_t)args.block)
        {
            const int n = (int)std::min<size_t>((size_t)args.block, L.size() - pos);
            float* channels[2] = { L.data() + pos, R.data() + pos };
            juce::AudioBuffer<float> view(channels, 2, n);
            head.ppq = ppq;
            head.samples = (juce::int64)pos;
            inst->processBlock(view, midi);
            midi.clear();
            ppq += n / kFs * kBpm / 60.0;
        }
        inst->releaseResources();

        double peak = 0.0, sum = 0.0;
        bool finite = true;
        for (size_t i = 0; i < L.size(); ++i)
        {
            if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
            peak = std::max(peak, (double)std::max(std::fabs(L[i]), std::fabs(R[i])));
            sum += (double)L[i] * L[i] + (double)R[i] * R[i];
        }
        char name[160];
        std::snprintf(name, sizeof name, "%02d-%s.wav", k, fileSafe(programName).c_str());
        writeWav(args.out + "/" + name, L, R);
        std::printf("  %2d %-18s peak %7.2f dBFS  rms %7.2f dBFS%s\n", k, programName.c_str(), dbfs(peak),
                    dbfs(std::sqrt(sum / (2.0 * (double)L.size()))), finite ? "" : "  NON-FINITE");
        if (!finite) ++failures;
    }
    return failures == 0 ? 0 : 1;
}
