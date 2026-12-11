// SkinView: the MPC skin as a desktop editor page, plus the kit's page-key bar under it.
//
// Draws a SkinModel page the way the MPC does (docs/ui/porting-the-ui.md): the background, then every
// entry in z-order under its conditions (images, film strips by their parameter's step, value labels
// in Titillium Web, the IN / OUT meters, knobs, buttons, component instances). Images are drawn at
// whole pixels with nearest-neighbour sampling. A 30 Hz timer polls the parameters (read-outs and
// the Scene clock included) and repaints only the entries whose picture changed.
//
// What the MPC does with its hardware and overlays, the desktop does with the mouse: drag a knob
// (Shift: fine; Cmd- or Alt-click: default), the wheel, click a key or segment, hold a momentary key,
// double-click a knob to type a value or a list knob to pick a choice, right-click for a control's
// menu. The page keys under the page work like the MPC's function keys: a key's second press steps
// to its next page.
#pragma once

#include <functional>

#include "SkinModel.h"

namespace auxiox::desktop {

// What the view reads and writes: the plugin's parameters, by index (the skin's "Parameter k").
class SkinParams
{
public:
    virtual ~SkinParams() = default;
    virtual int count() const = 0;
    virtual float get(int index) const = 0;                                   // normalised
    virtual juce::String text(int index) const = 0;                           // the value text now
    virtual juce::String textFor(int index, float normalised) const = 0;
    virtual float fromText(int index, const juce::String& text) const = 0;
    virtual float defaultValue(int index) const = 0;
    virtual int steps(int index) const = 0;                                   // 0: continuous
    virtual juce::StringArray choices(int index) const = 0;
    virtual bool editable(int index) const = 0;                               // false for read-outs
    virtual void begin(int index) = 0;
    virtual void set(int index, float normalised) = 0;
    virtual void end(int index) = 0;
};

class SkinView final : public juce::Component, private juce::Timer
{
public:
    SkinView(const SkinModel& model, const SkinResources& files, SkinParams& params);
    ~SkinView() override;

    int pageIndex() const { return page_; }
    void setPageIndex(int index);
    std::function<void(int)> onPageChanged;
    std::function<void(juce::PopupMenu&)> addToMenu;   // the editor's own entries (window size) in the right-click menu

    void pollNow();                                     // refresh every value now (the snapshot tool)

    void paint(juce::Graphics& g) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    struct Placed { const SkinEntry* entry = nullptr; juce::Point<int> origin; const SkinEntry* instance = nullptr; };

    void timerCallback() override;
    int paramOf(const SkinHandle& h, const SkinEntry* instance) const;
    bool holds(const SkinEntry& e) const;
    juce::String valueText(int param) const;
    juce::Font fontFor(const SkinEntry& label) const;

    void drawEntry(juce::Graphics& g, const SkinEntry& e, juce::Point<int> origin, const SkinEntry* instance) const;
    void drawBar(juce::Graphics& g) const;
    juce::uint64 stateOf(const SkinEntry& e, const SkinEntry* instance) const;

    const SkinEntry* instanceAt(juce::Point<int> p) const;
    const SkinEntry* buttonAt(const SkinEntry& instance, juce::Point<int> p) const;
    const SkinEntry* labelOf(const SkinEntry& instance) const;
    int keyAt(juce::Point<int> p) const;
    void pressKey(int key);
    void setHover(const SkinEntry* instance);
    juce::Rectangle<int> areaOf(const SkinEntry& e) const { return e.bounds.expanded(2); }

    void showMenu(const SkinEntry* instance, juce::Point<int> at);
    void showChoices(const SkinEntry& instance, int param);
    void showValueEditor(const SkinEntry& instance, int param);
    void closeValueEditor(bool commit);
    void setValue(int param, float normalised);            // one gesture

    const SkinModel& model_;
    const SkinResources& files_;
    SkinParams& params_;
    juce::Typeface::Ptr regular_, semiBold_;
    juce::LookAndFeel_V4 look_;

    int page_ = 0;
    std::vector<int> lastSubOfKey_;
    std::vector<juce::uint64> state_;                      // per top-level entry of the page, last drawn

    const SkinEntry* hover_ = nullptr;
    const SkinEntry* active_ = nullptr;                    // the instance being dragged or pressed
    int dragParam_ = -1, heldParam_ = -1;
    float dragStartValue_ = 0.0f;
    juce::Point<float> dragStart_;
    bool dragFine_ = false;
    float wheelRest_ = 0.0f;

    std::unique_ptr<juce::TextEditor> editor_;
    int editorParam_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SkinView)
};

} // namespace auxiox::desktop
