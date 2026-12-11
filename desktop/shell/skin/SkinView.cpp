#include "SkinView.h"

#include <cmath>

namespace auxiox::desktop {

namespace {

constexpr float kLineEm = 1.525f;       // the MPC draws a label's text at em = height / 1.525
constexpr int kLabelInset = 5;          // and insets it 5 px left and right
constexpr float kDragRange = 250.0f;    // px of mouse travel for a knob's whole range (Shift: 6x finer)

juce::uint64 mix(juce::uint64 h, juce::uint64 v) { return (h ^ v) * 1099511628211ull; }

} // namespace

SkinView::SkinView(const SkinModel& model, const SkinResources& files, SkinParams& params)
    : model_(model), files_(files), params_(params)
{
    regular_ = files_.typeface("TitilliumWeb-Regular.ttf");
    semiBold_ = files_.typeface("TitilliumWeb-SemiBold.ttf");
    const SkinChrome& c = model_.chrome;
    setSize(c.width, c.pageHeight + c.barHeight);
    setOpaque(true);
    lastSubOfKey_.assign(juce::jmax((size_t)6, c.keys.size()), 0);

    // Menus and the value entry in the family's colours, in Titillium (DESIGN.md: cream is what you read).
    look_.setColour(juce::PopupMenu::backgroundColourId, c.ink);
    look_.setColour(juce::PopupMenu::textColourId, c.text);
    look_.setColour(juce::PopupMenu::highlightedBackgroundColourId, c.accent.withAlpha(0.45f));
    look_.setColour(juce::PopupMenu::highlightedTextColourId, c.text);
    look_.setColour(juce::TextEditor::backgroundColourId, c.ink);
    look_.setColour(juce::TextEditor::textColourId, c.text);
    look_.setColour(juce::TextEditor::outlineColourId, c.accentLight);
    look_.setColour(juce::TextEditor::focusedOutlineColourId, c.accentLight);
    look_.setColour(juce::TextEditor::highlightColourId, c.accent.withAlpha(0.5f));
    look_.setColour(juce::CaretComponent::caretColourId, c.accentLight);
    if (semiBold_ != nullptr) look_.setDefaultSansSerifTypeface(semiBold_);
    setLookAndFeel(&look_);

    setPageIndex(0);
    startTimerHz(30);
}

SkinView::~SkinView()
{
    stopTimer();
    editor_.reset();
    setLookAndFeel(nullptr);
}

// ---- State ---------------------------------------------------------------------------------------

int SkinView::paramOf(const SkinHandle& h, const SkinEntry* instance) const
{
    const int p = h.data ? (instance != nullptr ? instance->instanceHandle.param : -1) : h.param;
    return p >= 0 && p < params_.count() ? p : -1;
}

bool SkinView::holds(const SkinEntry& e) const
{
    for (const auto& c : e.conditions)
    {
        if (c.param < 0 || c.param >= params_.count()) return false;
        const int s = skinStep(params_.get(c.param), c.steps);
        if (s < c.lo || s > c.hi) return false;
    }
    return true;
}

juce::String SkinView::valueText(int param) const
{
    if (param < 0) return {};
    if (auto it = model_.replacementStrings.find(param); it != model_.replacementStrings.end() && it->second.size() > 0)
        return it->second[skinStep(params_.get(param), it->second.size())];
    return params_.text(param);
}

juce::Font SkinView::fontFor(const SkinEntry& label) const
{
    juce::Typeface::Ptr face = label.fontStyle == "SemiBold" ? semiBold_ : regular_;
    juce::FontOptions options = face != nullptr ? juce::FontOptions(face) : juce::FontOptions();
    return juce::Font(options.withPointHeight(juce::jmax(1.0f, label.fontHeight / kLineEm)));
}

void SkinView::setPageIndex(int index)
{
    closeValueEditor(false);
    page_ = juce::jlimit(0, (int)model_.pages.size() - 1, index);
    const SkinPage& p = model_.pages[(size_t)page_];
    if (p.key >= 0 && p.key < (int)lastSubOfKey_.size()) lastSubOfKey_[(size_t)p.key] = p.sub;
    files_.release(model_.imagesOf(p));       // keep only this page's decoded images
    hover_ = active_ = nullptr;
    state_.assign(p.entries.size(), 0);
    pollNow();
    repaint();
    if (onPageChanged) onPageChanged(page_);
}

juce::uint64 SkinView::stateOf(const SkinEntry& e, const SkinEntry* instance) const
{
    if (!holds(e)) return 1;
    juce::uint64 h = mix(1469598103934665603ull, (juce::uint64)e.kind + 2);
    switch (e.kind)
    {
        case SkinKind::FilmStrip:
        case SkinKind::Knob:
            h = mix(h, (juce::uint64)skinStep(params_.get(juce::jmax(0, paramOf(e.handle, instance))), e.frames) + 7);
            break;
        case SkinKind::Label:
            h = mix(h, (juce::uint64)valueText(paramOf(e.handle, instance)).hashCode64());
            break;
        case SkinKind::Meter:
        {
            const int level = paramOf(e.handle, instance), hold = paramOf(e.hold, instance);
            h = mix(h, (juce::uint64)std::lround((level >= 0 ? params_.get(level) : 0.0f) * (float)e.bounds.getWidth()));
            h = mix(h, (juce::uint64)std::lround((hold >= 0 ? params_.get(hold) : 0.0f) * (float)e.bounds.getWidth()) + 977);
            break;
        }
        case SkinKind::Button:
        {
            const int p = paramOf(e.handle, instance);
            const float v = p >= 0 ? params_.get(p) : 0.0f;
            h = mix(h, e.groupSize <= 1 ? (v >= 0.5f ? 3 : 5) : (skinStep(v, e.groupSize) == e.buttonId ? 3 : 5));
            break;
        }
        case SkinKind::Focus:
            h = mix(h, instance != nullptr && (instance == hover_ || instance == active_) ? 11 : 13);
            break;
        case SkinKind::Instance:
            for (const auto& child : model_.definitions[(size_t)e.definition].entries) h = mix(h, stateOf(child, &e));
            break;
        case SkinKind::Image:
        case SkinKind::Ignored:
            break;
    }
    return h;
}

void SkinView::pollNow()
{
    const SkinPage& p = model_.pages[(size_t)page_];
    for (size_t i = 0; i < p.entries.size(); ++i)
    {
        const juce::uint64 s = stateOf(p.entries[i], nullptr);
        if (s != state_[i])
        {
            state_[i] = s;
            repaint(areaOf(p.entries[i]));
        }
    }
}

void SkinView::timerCallback() { pollNow(); }

// ---- Drawing -------------------------------------------------------------------------------------

void SkinView::paint(juce::Graphics& g)
{
    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);   // whole pixels, nearest neighbour
    const SkinChrome& c = model_.chrome;
    const SkinPage& p = model_.pages[(size_t)page_];
    g.fillAll(c.ink);
    g.setColour(p.background);
    g.fillRect(0, 0, c.width, c.pageHeight);
    if (p.backgroundImage.isNotEmpty()) g.drawImageAt(files_.image(p.backgroundImage), 0, 0);
    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(0, 0, c.width, c.pageHeight);
        for (const auto& e : p.entries) drawEntry(g, e, {}, nullptr);
    }
    drawBar(g);
}

void SkinView::drawEntry(juce::Graphics& g, const SkinEntry& e, juce::Point<int> origin, const SkinEntry* instance) const
{
    const juce::Rectangle<int> r = e.bounds + origin;
    if (!g.clipRegionIntersects(r.expanded(2)) || !holds(e)) return;
    switch (e.kind)
    {
        case SkinKind::Image:
            g.drawImageAt(files_.image(e.image), r.getX(), r.getY());
            break;
        case SkinKind::FilmStrip:
        case SkinKind::Knob:
        {
            const juce::Image strip = files_.image(e.image);
            const int p = paramOf(e.handle, instance);
            if (!strip.isValid() || p < 0) break;
            int frame = skinStep(params_.get(p), e.frames);
            if (e.invert) frame = e.frames - 1 - frame;
            const int fh = strip.getHeight() / e.frames;
            g.drawImage(strip, r.getX(), r.getY(), r.getWidth(), r.getHeight(), 0, frame * fh, strip.getWidth(), fh);
            break;
        }
        case SkinKind::Label:
        {
            const int p = paramOf(e.handle, instance);
            if (p < 0) break;
            g.setColour(e.colour);
            g.setFont(fontFor(e));
            g.drawText(valueText(p), r.reduced(kLabelInset, 0), e.justification, false);
            break;
        }
        case SkinKind::Meter:     // the MPC's Meter widget (version 3): dark bed, lit part, hold bar
        {
            const juce::Image off = files_.image(e.image), lit = files_.image(e.image2);
            const int level = paramOf(e.handle, instance), hold = paramOf(e.hold, instance);
            g.drawImageAt(off, r.getX(), r.getY());
            const int w = (int)std::lround((level >= 0 ? params_.get(level) : 0.0f) * (float)r.getWidth());
            if (w > 0 && lit.isValid()) g.drawImage(lit, r.getX(), r.getY(), w, r.getHeight(), 0, 0, w, r.getHeight());
            if (hold >= 0)
            {
                const int x = r.getX() + (int)std::lround(params_.get(hold) * (float)(r.getWidth() - e.holdSize));
                g.setColour(e.colour);
                g.fillRect(x, r.getY(), e.holdSize, r.getHeight());
            }
            break;
        }
        case SkinKind::Focus:
            if (instance != nullptr && (instance == hover_ || instance == active_))
            {
                const auto box = r.toFloat().reduced(e.inset);
                g.setColour(e.fill);
                g.fillRect(box);
                g.setColour(e.colour);
                g.drawRect(box, e.thickness);
            }
            break;
        case SkinKind::Button:
        {
            const int p = paramOf(e.handle, instance);
            const float v = p >= 0 ? params_.get(p) : 0.0f;
            const bool on = e.groupSize <= 1 ? v >= 0.5f : skinStep(v, e.groupSize) == e.buttonId;
            g.drawImageAt(files_.image(on ? e.image : e.image2), r.getX(), r.getY());
            break;
        }
        case SkinKind::Instance:
            for (const auto& child : model_.definitions[(size_t)e.definition].entries) drawEntry(g, child, r.getPosition(), &e);
            break;
        case SkinKind::Ignored:
            break;
    }
}

void SkinView::drawBar(juce::Graphics& g) const
{
    const SkinChrome& c = model_.chrome;
    const int y0 = c.pageHeight;
    if (!g.clipRegionIntersects({ 0, y0, c.width, c.barHeight })) return;
    g.drawImageAt(files_.image(c.bar), 0, y0);
    const int current = model_.pages[(size_t)page_].key;
    const juce::Image dotOn = files_.image(c.dotOn), dotOff = files_.image(c.dotOff);
    for (size_t k = 0; k < c.keys.size(); ++k)
    {
        const SkinChromeKey& key = c.keys[k];
        const juce::Rectangle<int> r = key.bounds.translated(0, y0);
        g.drawImageAt(files_.image((int)k == current ? key.on : key.off), r.getX(), r.getY());
        const int n = key.pages.size();
        if (n < 2) continue;
        const int x0 = r.getX() + c.dotCentreX - (n * c.dotPitch - (c.dotPitch - c.dotSize)) / 2;
        for (int i = 0; i < n; ++i)
            g.drawImageAt(i == lastSubOfKey_[k] ? dotOn : dotOff, x0 + i * c.dotPitch, r.getY() + c.dotY);
    }
}

// ---- Hit testing ---------------------------------------------------------------------------------

const SkinEntry* SkinView::instanceAt(juce::Point<int> p) const
{
    if (p.y >= model_.chrome.pageHeight) return nullptr;
    const auto& entries = model_.pages[(size_t)page_].entries;
    for (auto it = entries.rbegin(); it != entries.rend(); ++it)    // the topmost first
        if (it->kind == SkinKind::Instance && it->bounds.contains(p) && holds(*it)
            && !model_.definitions[(size_t)it->definition].ignoreMouse)
            return &*it;
    return nullptr;
}

const SkinEntry* SkinView::buttonAt(const SkinEntry& instance, juce::Point<int> p) const
{
    const auto& entries = model_.definitions[(size_t)instance.definition].entries;
    const juce::Point<int> local = p - instance.bounds.getPosition();
    for (auto it = entries.rbegin(); it != entries.rend(); ++it)
        if (it->kind == SkinKind::Button && it->bounds.contains(local) && holds(*it)) return &*it;
    return nullptr;
}

const SkinEntry* SkinView::labelOf(const SkinEntry& instance) const
{
    for (const auto& e : model_.definitions[(size_t)instance.definition].entries)
        if (e.kind == SkinKind::Label && e.handle.data) return &e;
    return nullptr;
}

int SkinView::keyAt(juce::Point<int> p) const
{
    const SkinChrome& c = model_.chrome;
    for (size_t k = 0; k < c.keys.size(); ++k)
        if (c.keys[k].bounds.translated(0, c.pageHeight).contains(p)) return (int)k;
    return -1;
}

void SkinView::pressKey(int key)
{
    const int current = model_.pages[(size_t)page_].key;
    const int pages = model_.chrome.keys[(size_t)key].pages.size();
    const int sub = key == current ? (lastSubOfKey_[(size_t)key] + 1) % juce::jmax(1, pages) : lastSubOfKey_[(size_t)key];
    for (size_t i = 0; i < model_.pages.size(); ++i)
        if (model_.pages[i].key == key && model_.pages[i].sub == sub) { setPageIndex((int)i); return; }
    for (size_t i = 0; i < model_.pages.size(); ++i)
        if (model_.pages[i].key == key) { setPageIndex((int)i); return; }
}

void SkinView::setHover(const SkinEntry* instance)
{
    if (instance == hover_) return;
    if (hover_ != nullptr) repaint(areaOf(*hover_));
    hover_ = instance;
    if (hover_ != nullptr) repaint(areaOf(*hover_));
}

// ---- Mouse ---------------------------------------------------------------------------------------

void SkinView::setValue(int param, float normalised)
{
    if (param < 0 || !params_.editable(param)) return;
    params_.begin(param);
    params_.set(param, juce::jlimit(0.0f, 1.0f, normalised));
    params_.end(param);
    pollNow();
}

void SkinView::mouseMove(const juce::MouseEvent& e)
{
    const juce::Point<int> p = e.getPosition();
    setHover(instanceAt(p));
    setMouseCursor(hover_ != nullptr || keyAt(p) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void SkinView::mouseExit(const juce::MouseEvent&) { setHover(nullptr); }

void SkinView::mouseDown(const juce::MouseEvent& e)
{
    closeValueEditor(true);
    const juce::Point<int> p = e.getPosition();
    const SkinEntry* inst = instanceAt(p);
    if (e.mods.isPopupMenu()) { showMenu(inst, p); return; }
    if (const int key = keyAt(p); key >= 0) { pressKey(key); return; }
    if (inst == nullptr) return;

    const SkinDefinition& def = model_.definitions[(size_t)inst->definition];
    const int param = paramOf(inst->instanceHandle, nullptr);
    active_ = inst;
    if (def.hasKnob && param >= 0 && params_.editable(param))
    {
        if (e.mods.isCommandDown() || e.mods.isAltDown()) { setValue(param, params_.defaultValue(param)); return; }
        dragParam_ = param;
        dragStart_ = e.position;
        dragStartValue_ = params_.get(param);
        dragFine_ = e.mods.isShiftDown();
        params_.begin(param);
        return;
    }
    const SkinEntry* button = buttonAt(*inst, p);
    if (button == nullptr) return;
    const int bp = paramOf(button->handle, inst);
    if (bp < 0 || !params_.editable(bp)) return;
    if (inst->instanceHandle.momentary)                    // held on while the mouse is down
    {
        heldParam_ = bp;
        params_.begin(bp);
        params_.set(bp, 1.0f);
        pollNow();
        return;
    }
    if (button->groupSize <= 1) setValue(bp, params_.get(bp) >= 0.5f ? 0.0f : 1.0f);
    else setValue(bp, (float)button->buttonId / (float)(button->groupSize - 1));
}

void SkinView::mouseDrag(const juce::MouseEvent& e)
{
    if (dragParam_ < 0) return;
    if (e.mods.isShiftDown() != dragFine_)       // switching fine mode mid-drag continues from here
    {
        dragFine_ = e.mods.isShiftDown();
        dragStart_ = e.position;
        dragStartValue_ = params_.get(dragParam_);
    }
    const float travel = (dragStart_.y - e.position.y) + (e.position.x - dragStart_.x) * 0.5f;
    float v = juce::jlimit(0.0f, 1.0f, dragStartValue_ + travel / (kDragRange * (dragFine_ ? 6.0f : 1.0f)));
    if (const int steps = params_.steps(dragParam_); steps > 1) v = (float)skinStep(v, steps) / (float)(steps - 1);
    params_.set(dragParam_, v);
    pollNow();
}

void SkinView::mouseUp(const juce::MouseEvent&)
{
    if (dragParam_ >= 0) params_.end(dragParam_);
    if (heldParam_ >= 0)
    {
        params_.set(heldParam_, 0.0f);
        params_.end(heldParam_);
    }
    dragParam_ = heldParam_ = -1;
    const SkinEntry* was = active_;
    active_ = nullptr;
    if (was != nullptr) repaint(areaOf(*was));
    pollNow();
}

void SkinView::mouseDoubleClick(const juce::MouseEvent& e)
{
    const SkinEntry* inst = instanceAt(e.getPosition());
    if (inst == nullptr) return;
    const int param = paramOf(inst->instanceHandle, nullptr);
    if (param < 0 || !params_.editable(param)) return;
    const juce::String& overlay = model_.definitions[(size_t)inst->definition].doubleClick;
    if (overlay == "menu overlay") showChoices(*inst, param);
    else if (overlay.startsWith("knob overlay")) showValueEditor(*inst, param);
}

void SkinView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const SkinEntry* inst = instanceAt(e.getPosition());
    if (inst == nullptr || !model_.definitions[(size_t)inst->definition].hasKnob) return;
    const int param = paramOf(inst->instanceHandle, nullptr);
    if (param < 0 || !params_.editable(param)) return;
    const float delta = (wheel.isReversed ? -wheel.deltaY : wheel.deltaY) + wheel.deltaX * 0.0f;
    if (const int steps = params_.steps(param); steps > 1)
    {
        wheelRest_ += delta;
        if (std::fabs(wheelRest_) < 0.12f) return;
        const int s = juce::jlimit(0, steps - 1, skinStep(params_.get(param), steps) + (wheelRest_ > 0 ? 1 : -1));
        wheelRest_ = 0.0f;
        setValue(param, (float)s / (float)(steps - 1));
        return;
    }
    setValue(param, params_.get(param) + delta * (e.mods.isShiftDown() ? 0.04f : 0.2f));
}

// ---- Menus and value entry -----------------------------------------------------------------------

void SkinView::showMenu(const SkinEntry* instance, juce::Point<int> at)
{
    juce::PopupMenu menu;
    const int param = instance != nullptr ? paramOf(instance->instanceHandle, nullptr) : -1;
    if (param >= 0 && params_.editable(param))
    {
        menu.addItem("Default", [this, param] { setValue(param, params_.defaultValue(param)); });
        if (params_.steps(param) > 1 && params_.choices(param).size() > 0)
        {
            juce::PopupMenu choices;
            const juce::StringArray words = params_.choices(param);
            const int now = skinStep(params_.get(param), words.size());
            for (int i = 0; i < words.size(); ++i)
                choices.addItem(words[i], true, i == now, [this, param, i, n = words.size()] { setValue(param, (float)i / (float)juce::jmax(1, n - 1)); });
            menu.addSubMenu("Value", choices);
        }
        else
            menu.addItem("Type a value", [this, instance, param] { showValueEditor(*instance, param); });
    }
    if (addToMenu) addToMenu(menu);
    if (menu.getNumItems() > 0)
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(juce::Rectangle<int>(at, at).expanded(1))));
}

void SkinView::showChoices(const SkinEntry& instance, int param)
{
    const juce::StringArray words = params_.choices(param);
    if (words.isEmpty()) { showValueEditor(instance, param); return; }
    juce::PopupMenu menu;
    const int now = skinStep(params_.get(param), words.size());
    for (int i = 0; i < words.size(); ++i)
        menu.addItem(words[i], true, i == now, [this, param, i, n = words.size()] { setValue(param, (float)i / (float)juce::jmax(1, n - 1)); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(instance.bounds)));
}

void SkinView::showValueEditor(const SkinEntry& instance, int param)
{
    closeValueEditor(false);
    const SkinEntry* label = labelOf(instance);
    const juce::Rectangle<int> area = label != nullptr ? label->bounds + instance.bounds.getPosition()
                                                       : instance.bounds.withSizeKeepingCentre(instance.bounds.getWidth(), 44);
    editor_ = std::make_unique<juce::TextEditor>();
    editorParam_ = param;
    if (label != nullptr) editor_->setFont(fontFor(*label));
    editor_->setJustification(juce::Justification::centredLeft);
    editor_->setIndents(kLabelInset, 0);
    editor_->setText(params_.text(param), false);
    editor_->selectAll();
    editor_->onReturnKey = [this] { closeValueEditor(true); };
    editor_->onEscapeKey = [this] { closeValueEditor(false); };
    editor_->onFocusLost = [this] { closeValueEditor(true); };
    addAndMakeVisible(*editor_);
    editor_->setBounds(area);
    editor_->grabKeyboardFocus();
}

void SkinView::closeValueEditor(bool commit)
{
    if (editor_ == nullptr) return;
    auto done = std::move(editor_);                // a focus change while closing must not close it twice
    const int param = editorParam_;
    editorParam_ = -1;
    if (commit && param >= 0) setValue(param, params_.fromText(param, done->getText()));
    removeChildComponent(done.get());
    juce::MessageManager::callAsync([keep = std::shared_ptr<juce::TextEditor>(std::move(done))] {});   // delete after its callback returns
}

} // namespace auxiox::desktop
