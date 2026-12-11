// SkinModel: the MPC skin (TUI.json) and the desktop chrome (chrome.json) as data the editor draws.
//
// TUI.json is read as the MPC reads it (docs/ui/porting-the-ui.md, sections 3–5): pages with entries
// in z-order, component definitions instantiated with their "Data" handle remapped, visibility
// conditions (IndexedEnabling / RangedEnabling, all of an entry's must hold), film strips, value
// labels, meters, knobs and buttons. Nothing here is specific to one plugin.
#pragma once

#include <vector>

#include "SkinResources.h"

namespace auxiox::desktop {

// A parameter reference. "Parameter k" → param k; "Data" → the instance's remapped handle;
// "ResetOnGestureEnd/Parameter k" → param k, held on while touched (a momentary key).
struct SkinHandle
{
    int param = -1;
    bool data = false;
    bool momentary = false;
};

// IndexedEnabling/i/n/Parameter k  → lo = hi = i;  RangedEnabling/a/b/n/Parameter k → lo = a, hi = b.
// Holds while lo ≤ floor(normalised(k) × (n − 1) + 0.5) ≤ hi.
struct SkinCondition { int param = -1, lo = 0, hi = 0, steps = 2; };

enum class SkinKind { Image, FilmStrip, Label, Meter, Focus, Knob, Button, Instance, Ignored };

struct SkinEntry
{
    SkinKind kind = SkinKind::Ignored;
    juce::String name;
    juce::Rectangle<int> bounds;              // relative to the page, or to the instance inside a definition
    std::vector<SkinCondition> conditions;
    bool whenFocussed = false;

    juce::String image, image2;               // Image / FilmStrip / Knob: image; Button: on, off; Meter: inactive, lit
    int frames = 1;                           // FilmStrip, Knob
    bool invert = false;                      // Knob
    SkinHandle handle;                        // FilmStrip, Label, Knob, Button: the value; Meter: the level
    SkinHandle hold;                          // Meter: the peak hold

    juce::String fontStyle;                   // Label: "Regular" / "SemiBold"
    float fontHeight = 0.0f;                  // Label: the MPC's height (em = height / 1.525)
    juce::Colour colour;                      // Label text; Meter hold bar; Focus outline
    juce::Colour fill;                        // Focus background
    juce::Justification justification = juce::Justification::centredLeft;
    float inset = 0.0f, thickness = 1.0f;     // Focus
    int buttonId = 1, groupSize = 1;          // Button
    int holdSize = 2;                         // Meter

    int definition = -1;                      // Instance: index into SkinModel::definitions
    SkinHandle instanceHandle;                // Instance: what "Data" means inside it
};

struct SkinDefinition
{
    juce::String name;
    std::vector<SkinEntry> entries;
    bool ignoreMouse = false;
    juce::String doubleClick;                 // "knob overlay", "knob overlay bipolar", "menu overlay" or empty
    bool hasKnob = false;
};

struct SkinPage
{
    juce::String name;
    int key = 0, sub = 0;                     // fnKeyIndex, fnKeySubIndex
    juce::Colour background;
    juce::String backgroundImage;
    std::vector<SkinEntry> entries;
};

struct SkinChromeKey
{
    juce::String name, off, on;
    juce::Rectangle<int> bounds;              // in the bar
    juce::StringArray pages;
};

struct SkinChrome
{
    int width = 1280, pageHeight = 628, barHeight = 0;
    juce::String bar;
    std::vector<SkinChromeKey> keys;
    int dotSize = 6, dotPitch = 10, dotCentreX = 0, dotY = 0;
    juce::String dotOff, dotOn;
    juce::Colour ink, accent, accentLight, text, muted, dim, well;
};

struct SkinModel
{
    std::vector<SkinPage> pages;
    std::vector<SkinDefinition> definitions;
    std::map<int, juce::StringArray> replacementStrings;   // param → its value words (choices, switches)
    SkinChrome chrome;

    // Reads TUI.json and chrome.json; false (with a reason) if the skin cannot be used.
    bool load(const SkinResources& files, juce::String& error);

    // Every image a page shows, for SkinResources::release().
    juce::StringArray imagesOf(const SkinPage& page) const;
};

int skinStep(float normalised, int steps);   // floor(n × (steps − 1) + 0.5), clamped to the steps

} // namespace auxiox::desktop
