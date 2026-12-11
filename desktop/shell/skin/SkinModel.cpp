#include "SkinModel.h"

#include <cmath>

namespace auxiox::desktop {

int skinStep(float normalised, int steps)
{
    if (steps <= 1) return 0;
    const int s = (int)std::floor(juce::jlimit(0.0f, 1.0f, normalised) * (float)(steps - 1) + 0.5f);
    return juce::jlimit(0, steps - 1, s);
}

namespace {

juce::Colour colourOf(const juce::var& v)
{
    const juce::String s = v.toString().trim();
    if (s.isEmpty() || s == "0") return juce::Colours::transparentBlack;
    return juce::Colour((juce::uint32)s.getHexValue64());
}

juce::Rectangle<int> rectOf(const juce::var& v)
{
    juce::StringArray parts;
    parts.addTokens(v.toString(), " ", "");
    parts.removeEmptyStrings();
    if (parts.size() != 4) return {};
    return { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), parts[3].getIntValue() };
}

SkinHandle handleOf(juce::String s)
{
    SkinHandle h;
    s = s.trim();
    if (s == "Data") { h.data = true; return h; }
    if (s.startsWith("ResetOnGestureEnd/")) { h.momentary = true; s = s.fromFirstOccurrenceOf("/", false, false); }
    if (s.startsWith("Parameter ")) h.param = s.fromFirstOccurrenceOf(" ", false, false).getIntValue();
    return h;
}

bool conditionOf(const juce::String& s, SkinCondition& c)
{
    juce::StringArray p;
    p.addTokens(s, "/", "");
    if (p[0] == "IndexedEnabling" && p.size() == 4)
    {
        c.lo = c.hi = p[1].getIntValue();
        c.steps = p[2].getIntValue();
        c.param = handleOf(p[3]).param;
        return c.param >= 0;
    }
    if (p[0] == "RangedEnabling" && p.size() == 5)
    {
        c.lo = p[1].getIntValue();
        c.hi = p[2].getIntValue();
        c.steps = p[3].getIntValue();
        c.param = handleOf(p[4]).param;
        return c.param >= 0;
    }
    return false;
}

juce::Justification justificationOf(const juce::String& s)
{
    if (s.contains("right")) return juce::Justification::centredRight;
    if (s.contains("horizontallyCentred")) return juce::Justification::centred;
    return juce::Justification::centredLeft;
}

SkinEntry entryOf(const juce::var& e, const std::map<juce::String, int>& definitionIndex)
{
    SkinEntry out;
    const juce::var cd = e["componentData"];
    const juce::var data = cd["data"];
    const juce::var b = e["bounds"];
    const juce::String type = cd["type"].toString();
    out.name = cd["name"].toString();
    out.bounds = rectOf(b["bounds"]);
    out.whenFocussed = b["whenVisible"].toString() == "WhenFocussed";
    if (const auto* handles = b["additionalInvalidatingHandles"].getArray())
        for (const auto& h : *handles)
        {
            SkinCondition c;
            if (conditionOf(h.toString(), c)) out.conditions.push_back(c);
        }

    if (type == "Image")
    {
        out.image = data["image"].toString();
        if (data["imageType"].toString() == "FilmStrip")
        {
            out.kind = SkinKind::FilmStrip;
            out.frames = juce::jmax(1, (int)data["numFrames"]);
            out.handle = handleOf(data["handleName"].toString());
        }
        else
            out.kind = SkinKind::Image;
    }
    else if (type == "Label")
    {
        out.kind = SkinKind::Label;
        const juce::var style = data["textStyle"];
        out.fontStyle = style["font"]["style"].toString();
        out.fontHeight = (float)(double)style["font"]["height"];
        out.colour = colourOf(style["colour"]);
        out.justification = justificationOf(style["justification"].toString());
        out.handle = handleOf(data["handleName"].toString());
    }
    else if (type == "Meter")
    {
        out.kind = SkinKind::Meter;
        out.image = data["inactiveImage"].toString();
        out.image2 = data["peakImage"].toString();
        out.handle = handleOf(data["peakHandle"].toString());
        out.hold = handleOf(data["peakHoldHandle"].toString());
        out.holdSize = juce::jmax(1, (int)data["peakHoldSize"]);
        out.colour = colourOf(data["peakHoldColour"]);
    }
    else if (type == "Focus")
    {
        out.kind = SkinKind::Focus;
        out.fill = colourOf(data["backgroundColour"]);
        out.colour = colourOf(data["outlineColour"]);
        out.inset = (float)(double)data["backgroundInset"];
        out.thickness = (float)(double)data["outlineThickness"];
    }
    else if (type == "Knob")
    {
        out.kind = SkinKind::Knob;
        out.image = data["filmStrip"].toString();
        out.frames = juce::jmax(1, (int)data["numFrames"]);
        out.invert = (bool)data["invert"];
        out.handle = handleOf(data["handleName"].toString());
    }
    else if (type == "Button")
    {
        out.kind = SkinKind::Button;
        out.image = data["onImage"].toString();
        out.image2 = data["offImage"].toString();
        out.buttonId = (int)data["buttonId"];
        out.groupSize = juce::jmax(1, (int)data["numButtonsInGroup"]);
        out.handle = handleOf(data["handleName"].toString());
    }
    else if (auto it = definitionIndex.find(type); it != definitionIndex.end())
    {
        out.kind = SkinKind::Instance;
        out.definition = it->second;
        if (const auto* map = e["handle remapping"]["map"].getArray())
            for (const auto& m : *map)
                if (m["key"].toString() == "Data") out.instanceHandle = handleOf(m["value"].toString());
    }
    return out;   // anything else (the MPC's own overlays) is Ignored
}

std::vector<SkinEntry> entriesOf(const juce::var& list, const std::map<juce::String, int>& definitionIndex)
{
    std::vector<SkinEntry> out;
    if (const auto* arr = list.getArray())
        for (const auto& e : *arr)
        {
            SkinEntry entry = entryOf(e, definitionIndex);
            if (entry.kind != SkinKind::Ignored) out.push_back(std::move(entry));
        }
    return out;
}

} // namespace

bool SkinModel::load(const SkinResources& files, juce::String& error)
{
    // TUI.json repeats "version" keys by design; JUCE's parser keeps the last, as the MPC does.
    const juce::var root = juce::JSON::parse(files.text("TUI.json"));
    const juce::var page = root["pageData"];
    if (!page.isObject()) { error = "TUI.json not found or not readable"; return false; }

    if (const auto* list = page["replacementStrings"].getArray())
        for (const auto& r : *list)
        {
            const SkinHandle h = handleOf(r["key"].toString());
            juce::StringArray words;
            if (const auto* values = r["value"].getArray())
                for (const auto& v : *values) words.add(v.toString());
            if (h.param >= 0) replacementStrings[h.param] = words;
        }

    std::map<juce::String, int> definitionIndex;
    const juce::Array<juce::var>* defs = page["componentDefinitions"]["localComponentDefinitions"].getArray();
    if (defs != nullptr)
        for (const auto& d : *defs) definitionIndex.emplace(d["key"].toString(), (int)definitionIndex.size());
    definitions.resize(definitionIndex.size());
    if (defs != nullptr)
        for (const auto& d : *defs)
        {
            SkinDefinition& def = definitions[(size_t)definitionIndex[d["key"].toString()]];
            const juce::var v = d["value"];
            def.name = d["key"].toString();
            def.entries = entriesOf(v["componentsData"], definitionIndex);
            def.ignoreMouse = (bool)v["ignoreMousePresses"];
            if (const auto* actions = v["actions"].getArray())
                for (const auto& a : *actions)
                    if (a["onAction"].toString() == "Double Click" && a["handler"].toString() == "Show Overlay")
                        def.doubleClick = a["additionalData"].toString();
            for (const auto& e : def.entries) def.hasKnob = def.hasKnob || e.kind == SkinKind::Knob;
        }

    if (const auto* tabs = page["tabs"].getArray())
        for (const auto& t : *tabs)
        {
            SkinPage p;
            p.name = t["tabName"].toString();
            p.key = (int)t["fnKeyIndex"];
            p.sub = (int)t["fnKeySubIndex"];
            const juce::var cd = t["componentDefinition"];
            const juce::var bg = cd["backgroundData"]["unfocussed"];
            p.background = colourOf(bg["colour"]);
            p.backgroundImage = bg["image"].toString();
            p.entries = entriesOf(cd["componentsData"], definitionIndex);
            pages.push_back(std::move(p));
        }
    if (pages.empty()) { error = "TUI.json has no pages"; return false; }

    const juce::var c = juce::JSON::parse(files.text("chrome.json"));
    if (!c.isObject()) { error = "chrome.json not found (run make_skin.py --desktop-chrome)"; return false; }
    chrome.width = (int)c["width"];
    chrome.pageHeight = (int)c["pageHeight"];
    chrome.barHeight = (int)c["barHeight"];
    chrome.bar = c["bar"].toString();
    if (const auto* keys = c["keys"].getArray())
        for (const auto& k : *keys)
        {
            SkinChromeKey key;
            key.name = k["key"].toString();
            key.off = k["off"].toString();
            key.on = k["on"].toString();
            key.bounds = { (int)k["x"], (int)k["y"], (int)k["w"], (int)k["h"] };
            if (const auto* names = k["pages"].getArray())
                for (const auto& n : *names) key.pages.add(n.toString());
            chrome.keys.push_back(key);
        }
    const juce::var dot = c["dot"];
    chrome.dotSize = (int)dot["size"];
    chrome.dotPitch = (int)dot["pitch"];
    chrome.dotCentreX = (int)dot["centreX"];
    chrome.dotY = (int)dot["y"];
    chrome.dotOff = dot["off"].toString();
    chrome.dotOn = dot["on"].toString();
    const juce::var colours = c["colours"];
    chrome.ink = colourOf(colours["ink"]);
    chrome.accent = colourOf(colours["accent"]);
    chrome.accentLight = colourOf(colours["accentLight"]);
    chrome.text = colourOf(colours["text"]);
    chrome.muted = colourOf(colours["muted"]);
    chrome.dim = colourOf(colours["dim"]);
    chrome.well = colourOf(colours["well"]);
    return true;
}

juce::StringArray SkinModel::imagesOf(const SkinPage& page) const
{
    juce::StringArray names;
    names.add(page.backgroundImage);
    std::function<void(const std::vector<SkinEntry>&)> walk = [&](const std::vector<SkinEntry>& entries) {
        for (const auto& e : entries)
        {
            if (e.image.isNotEmpty()) names.addIfNotAlreadyThere(e.image);
            if (e.image2.isNotEmpty()) names.addIfNotAlreadyThere(e.image2);
            if (e.kind == SkinKind::Instance) walk(definitions[(size_t)e.definition].entries);
        }
    };
    walk(page.entries);
    names.add(chrome.bar);
    names.add(chrome.dotOff);
    names.add(chrome.dotOn);
    for (const auto& k : chrome.keys) { names.add(k.off); names.add(k.on); }
    return names;
}

} // namespace auxiox::desktop
