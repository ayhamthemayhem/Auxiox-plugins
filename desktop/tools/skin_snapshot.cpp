// skin_snapshot: renders every page of a plugin's desktop editor to PNG files, offscreen, from the
// same skin files and the same SkinView code the plugin uses. It first runs the plugin's core over
// a short drum signal, so meters, read-outs and the Scene clock show live values.
//
// Use it to check the editor against the kit's previews (make_skin.py --preview) after a change to
// the skin, the kit or the view, without opening a DAW.
//
// usage: auxiox_skin_snapshot <Name> <out folder> [--scale S] [--silent]
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>

#include "CoreParameter.h"
#include "plugin_core.h"
#include "skin/ParameterBridge.h"
#include "skin/SkinView.h"

using namespace auxiox::desktop;

namespace {

std::unique_ptr<mpc::Plugin> makeCore(const juce::String& name)
{
#if defined(AUXIOX_HAS_Adept)
    if (name == "Adept") return createAdeptCore();
#endif
#if defined(AUXIOX_HAS_Athanor)
    if (name == "Athanor") return createAthanorCore();
#endif
#if defined(AUXIOX_HAS_Azoth)
    if (name == "Azoth") return createAzothCore();
#endif
#if defined(AUXIOX_HAS_Calcinator)
    if (name == "Calcinator") return createCalcinatorCore();
#endif
    return nullptr;
}

// 1.5 s of a kick-and-hats loop at 120 BPM, about -8 dBFS peak: enough for meters and the Scene clock.
void run(mpc::Plugin& core, double fs)
{
    constexpr int kBlock = 128;
    float l[kBlock], r[kBlock];
    float* io[2] = { l, r };
    juce::Random noise(7);
    const int total = (int)(1.5 * fs);
    double ppq = 0.0;
    for (int pos = 0; pos < total; pos += kBlock)
    {
        for (int i = 0; i < kBlock; ++i)
        {
            const double t = (pos + i) / fs, beat = std::fmod(t, 0.5), eighth = std::fmod(t, 0.25);
            const double kick = 0.4 * std::exp(-beat * 9.0) * std::sin(2.0 * juce::MathConstants<double>::pi * (50.0 * beat + 100.0 * (1.0 - std::exp(-beat * 30.0)) / 30.0));
            const double hat = 0.05 * std::exp(-eighth * 90.0);
            l[i] = (float)(kick + hat * noise.nextFloat());
            r[i] = (float)(kick + hat * noise.nextFloat());
        }
        mpc::ProcessContext ctx;
        ctx.inputs = io; ctx.outputs = io; ctx.numInputs = 2; ctx.numOutputs = 2;
        ctx.numFrames = kBlock; ctx.sampleRate = fs;
        ctx.transport.valid = ctx.transport.playing = ctx.transport.tempoValid = ctx.transport.ppqValid = true;
        ctx.transport.bpm = 120.0; ctx.transport.ppqPos = ppq;
        mpc::ScopedDenormalsOff ftz;
        core.process(ctx);
        ppq += kBlock / fs * 2.0;
    }
}

// ---- --selftest: drives the view with mouse events, as a user would, on every page -------------------

juce::MouseEvent mouse(juce::Component& c, juce::Point<int> at, juce::Point<int> down, bool command = false, int clicks = 1, bool dragged = false)
{
    const juce::ModifierKeys mods(juce::ModifierKeys::leftButtonModifier | (command ? juce::ModifierKeys::commandModifier : 0));
    const juce::Time now = juce::Time::getCurrentTime();
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            &c, &c, now, down.toFloat(), now, clicks, dragged);
}

bool holds(const SkinEntry& e, const SkinParams& params)
{
    for (const auto& c : e.conditions)
    {
        const int s = skinStep(params.get(c.param), c.steps);
        if (s < c.lo || s > c.hi) return false;
    }
    return true;
}

// The instance the view would hit at p: the topmost visible one (as SkinView::instanceAt).
const SkinEntry* topmostAt(const SkinPage& page, const SkinModel& model, const SkinParams& params, juce::Point<int> p)
{
    for (auto it = page.entries.rbegin(); it != page.entries.rend(); ++it)
        if (it->kind == SkinKind::Instance && it->bounds.contains(p) && holds(*it, params)
            && !model.definitions[(size_t)it->definition].ignoreMouse)
            return &*it;
    return nullptr;
}

int runSelfTest(SkinView& view, const SkinModel& model, ParameterBridge& params)
{
    int knobs = 0, buttons = 0, keys = 0, covered = 0, failed = 0;
    auto fail = [&failed](const juce::String& what) { std::printf("FAIL  %s\n", what.toRawUTF8()); ++failed; };
    auto click = [&view](juce::Point<int> p, bool command = false) {
        view.mouseDown(mouse(view, p, p, command));
        view.mouseUp(mouse(view, p, p, command));
    };

    for (int pi = 0; pi < (int)model.pages.size(); ++pi)
    {
        view.setPageIndex(pi);
        const SkinPage& page = model.pages[(size_t)pi];
        for (const auto& e : page.entries)
        {
            if (e.kind != SkinKind::Instance || !holds(e, params)) continue;
            const SkinDefinition& def = model.definitions[(size_t)e.definition];
            const int param = e.instanceHandle.param;
            if (def.ignoreMouse || param < 0 || !params.editable(param)) continue;
            const juce::String where = page.name + " / " + e.name;

            if (def.hasKnob)
            {
                const juce::Point<int> c = e.bounds.getCentre();
                if (topmostAt(page, model, params, c) != &e) { ++covered; continue; }
                const float before = params.get(param);
                params.set(param, 0.25f);
                view.mouseDown(mouse(view, c, c));
                view.mouseDrag(mouse(view, c.translated(0, -50), c, false, 1, true));    // 50 px up: a fifth of the range
                view.mouseUp(mouse(view, c.translated(0, -50), c));
                const int steps = params.steps(param);
                const float want = steps > 1 ? (float)skinStep(0.45f, steps) / (float)(steps - 1) : 0.45f;
                if (std::fabs(params.get(param) - want) > 0.011f)
                    fail(where + ": drag gave " + juce::String(params.get(param), 3) + ", expected " + juce::String(want, 3));
                click(c, true);                                                          // Cmd-click: the default
                if (std::fabs(params.get(param) - params.defaultValue(param)) > 1e-6f) fail(where + ": Cmd-click did not restore the default");
                params.set(param, before);
                ++knobs;
                continue;
            }
            for (const auto& b : def.entries)
            {
                if (b.kind != SkinKind::Button || !holds(b, params)) continue;
                const int bp = b.handle.data ? param : b.handle.param;
                if (bp < 0 || !params.editable(bp)) continue;
                const juce::Point<int> c = b.bounds.getCentre() + e.bounds.getPosition();
                if (topmostAt(page, model, params, c) != &e) { ++covered; continue; }
                const float before = params.get(bp);
                if (e.instanceHandle.momentary)
                {
                    view.mouseDown(mouse(view, c, c));
                    const bool held = params.get(bp) >= 0.5f;
                    view.mouseUp(mouse(view, c, c));
                    if (!held || params.get(bp) >= 0.5f) fail(where + ": momentary key not held while pressed, or not released");
                }
                else if (b.groupSize <= 1)
                {
                    click(c);
                    if ((params.get(bp) >= 0.5f) == (before >= 0.5f)) fail(where + ": switch did not toggle");
                }
                else
                {
                    click(c);
                    if (skinStep(params.get(bp), b.groupSize) != b.buttonId)
                        fail(where + ": segment " + juce::String(b.buttonId) + " did not select itself");
                }
                params.set(bp, before);
                ++buttons;
            }
        }
    }
    for (size_t k = 0; k < model.chrome.keys.size(); ++k)
    {
        click(model.chrome.keys[k].bounds.getCentre().translated(0, model.chrome.pageHeight));
        if (model.pages[(size_t)view.pageIndex()].key != (int)k) fail("page key " + model.chrome.keys[k].name + " did not open its page");
        ++keys;
    }
    std::printf("selftest: %d knobs, %d keys and segments, %d page keys driven (%d under another control, skipped)\n", knobs, buttons, keys, covered);
    std::printf("Result: %s (%d failed)\n", failed == 0 ? "PASS" : "FAIL", failed);
    return failed == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add(argv[i]);
    float scale = 1.0f;
    if (const int i = args.indexOf("--scale"); i >= 0 && i + 1 < args.size()) { scale = args[i + 1].getFloatValue(); args.removeRange(i, 2); }
    const bool silent = args.contains("--silent");
    args.removeString("--silent");
    const bool selfTest = args.contains("--selftest");
    args.removeString("--selftest");
    if (args.size() != 2) { std::fprintf(stderr, "usage: %s <Name> <out folder> [--scale S] [--silent] [--selftest]\n", argv[0]); return 2; }
    const juce::String name = args[0];
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(args[1]));
    out.createDirectory();

    std::unique_ptr<mpc::Plugin> core = makeCore(name);
    if (core == nullptr) { std::fprintf(stderr, "unknown plugin %s\n", name.toRawUTF8()); return 1; }
    core->prepare(44100.0, 512);
    core->reset();
    if (!silent) run(*core, 44100.0);

    std::vector<std::unique_ptr<CoreParameter>> owned;
    juce::Array<juce::AudioProcessorParameter*> raw;
    for (int i = 0; i < core->numParams(); ++i)
    {
        owned.push_back(std::make_unique<CoreParameter>(*core, i, 1));
        raw.add(owned.back().get());
    }
    ParameterBridge bridge(raw);

    const juce::File suite(AUXIOX_SUITE_DIR);
    FolderSkinResources files({ suite.getChildFile(name).getChildFile("skins"),
                                suite.getChildFile("desktop").getChildFile("chrome").getChildFile(name),
                                suite.getChildFile("AuxioxModules").getChildFile("ui").getChildFile("fonts") });
    SkinModel model;
    juce::String error;
    if (!model.load(files, error)) { std::fprintf(stderr, "%s: %s\n", name.toRawUTF8(), error.toRawUTF8()); return 1; }

    SkinView view(model, files, bridge);
    for (int p = 0; p < (int)model.pages.size(); ++p)
    {
        view.setPageIndex(p);
        const juce::Image img = view.createComponentSnapshot(view.getLocalBounds(), true, scale);
        // The page's own name (the kit's, from chrome.json: "EQ HIGH", "DYNAMICS"); TUI.json repeats the key's name on sub-pages.
        const SkinPage& page = model.pages[(size_t)p];
        juce::String pageName = page.name;
        if (page.key >= 0 && page.key < (int)model.chrome.keys.size() && page.sub < model.chrome.keys[(size_t)page.key].pages.size())
            pageName = model.chrome.keys[(size_t)page.key].pages[page.sub];
        const juce::String suffix = std::abs(scale - 1.0f) < 0.001f ? juce::String() : "@" + juce::String(scale, 0) + "x";
        const juce::File file = out.getChildFile(juce::String(p).paddedLeft('0', 2) + "-" + pageName.toLowerCase().replace(" ", "_") + suffix + ".png");
        file.deleteFile();
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat png;
        if (!stream.openedOk() || !png.writeImageToStream(img, stream)) { std::fprintf(stderr, "cannot write %s\n", file.getFullPathName().toRawUTF8()); return 1; }
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    return selfTest ? runSelfTest(view, model, bridge) : 0;
}
