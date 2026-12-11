#include "CoreParameter.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace auxiox::desktop {

namespace {

using Kind = mpc::Param::Kind;

// The first number in a text ("x1.20" → 1.2, "-3.5 dB" → -3.5) and its unit letters ("x", "dB",
// "kHz", "%"). Returns false when the text has no number.
bool parseValueText(const juce::String& text, double& number, juce::String& unit)
{
    const std::string s = text.toStdString();
    size_t i = 0;
    while (i < s.size() && std::string("+-.0123456789").find(s[i]) == std::string::npos) ++i;
    if (i == s.size()) return false;
    char* end = nullptr;
    number = std::strtod(s.c_str() + i, &end);
    if (end == s.c_str() + i) return false;
    unit.clear();
    for (char c : s)
        if (std::isalpha((unsigned char)c) || c == '%') unit << juce::String::charToString((juce::juce_wchar)(unsigned char)c);
    return true;
}

bool closeEnough(double a, double b) { return std::fabs(a - b) <= 0.051 + 1e-3 * std::fabs(b); }

} // namespace

CoreParameter::CoreParameter(mpc::Plugin& core, int index, int versionHint)
    : juce::AudioProcessorParameterWithID(juce::ParameterID(juce::String(core.param(index).id), versionHint),
                                          juce::String(core.param(index).name)),
      core_(core),
      index_(index),
      default_(core.param(index).toNormalised(core.param(index).def))
{
}

juce::String CoreParameter::textForPlain(float plain) const
{
    std::string s;
    if (!core_.formatValue(index_, plain, s)) s = descriptor().display(plain);   // the MPC's own text
    return juce::String(s);
}

juce::String CoreParameter::getText(float normalised, int maximumLength) const
{
    const juce::String s = textForPlain(descriptor().toPlain(juce::jlimit(0.0f, 1.0f, normalised)));
    return maximumLength > 0 ? s.substring(0, maximumLength) : s;
}

float CoreParameter::getValueForText(const juce::String& typed) const
{
    const mpc::Param& p = descriptor();
    const juce::String text = typed.trim();

    // Discrete parameters: a choice label, a switch word ("TAPE ON"), On / Off, or a step's own text.
    if (isDiscrete())
    {
        const int steps = getNumSteps();
        for (int k = 0; k < steps; ++k)
        {
            const float n = steps > 1 ? (float)k / (float)(steps - 1) : 0.0f;
            if (getText(n, 0).equalsIgnoreCase(text)) return n;
        }
        if (p.kind == Kind::Choice)
            for (size_t k = 0; k < p.choices.size(); ++k)
                if (text.equalsIgnoreCase(juce::String(p.choices[k]))) return p.toNormalised((float)k);
        if (p.kind == Kind::Bool)
        {
            if (text.equalsIgnoreCase("on") || text.equalsIgnoreCase("yes") || text.equalsIgnoreCase("true")) return 1.0f;
            if (text.equalsIgnoreCase("off") || text.equalsIgnoreCase("no") || text.equalsIgnoreCase("false")) return 0.0f;
        }
    }

    double number = 0.0;
    juce::String unit;
    if (!parseValueText(text, number, unit)) return getValue();

    // The value text may show the plain value scaled (Hz shown as kHz, 0..1 shown as %, seconds as
    // ms). Try the likely scales and keep the first whose own text reads back as what was typed.
    const float lo = std::min(p.min, p.max), hi = std::max(p.min, p.max);
    for (double scale : { 1.0, 0.01, 1000.0, 0.001, 100.0 })
    {
        const double plain = number * scale;
        if (plain < lo - 1e-6 || plain > hi + 1e-6) continue;
        double shown = 0.0;
        juce::String shownUnit;
        if (!parseValueText(textForPlain((float)plain), shown, shownUnit)) continue;
        if (closeEnough(shown, number) && (unit.isEmpty() || unit.equalsIgnoreCase(shownUnit)))
            return p.toNormalised((float)plain);
    }
    return p.toNormalised(juce::jlimit(lo, hi, (float)number));
}

int CoreParameter::getNumSteps() const
{
    const mpc::Param& p = descriptor();
    switch (p.kind)
    {
        case Kind::Choice: return std::max(2, (int)p.choices.size());
        case Kind::Bool:   return 2;
        case Kind::Int:    return std::max(2, (int)std::lround(std::fabs(p.max - p.min)) + 1);
        case Kind::Float:  break;
    }
    return juce::AudioProcessor::getDefaultNumParameterSteps();
}

bool CoreParameter::isDiscrete() const { return descriptor().kind != Kind::Float; }

bool CoreParameter::isBoolean() const { return descriptor().kind == Kind::Bool; }

juce::StringArray CoreParameter::getAllValueStrings() const
{
    juce::StringArray all;
    if (!isDiscrete()) return all;
    const int steps = getNumSteps();
    for (int k = 0; k < steps; ++k) all.add(getText(steps > 1 ? (float)k / (float)(steps - 1) : 0.0f, 0));
    return all;
}

} // namespace auxiox::desktop
