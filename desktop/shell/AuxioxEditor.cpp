#include "AuxioxEditor.h"

#include <cmath>

namespace auxiox::desktop {

namespace {

juce::PropertiesFile& settings()
{
    static juce::PropertiesFile file([] {
        juce::PropertiesFile::Options o;
        o.applicationName = "Desktop";
        o.folderName = "Auxiox";
        o.filenameSuffix = "settings";
        o.osxLibrarySubFolder = "Application Support";
        return o;
    }());
    return file;
}

float displayScale()
{
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) return (float)d->scale;
    return 1.0f;
}

} // namespace

juce::AudioProcessorEditor* AuxioxEditor::create(AuxioxProcessor& owner)
{
    auto files = makeEmbeddedSkinResources();
    auto model = std::make_unique<SkinModel>();
    juce::String error;
    if (!model->load(*files, error))
    {
        DBG("Auxiox: no skin editor: " << error);
        return nullptr;
    }
    return new AuxioxEditor(owner, std::move(files), std::move(model));
}

AuxioxEditor::AuxioxEditor(AuxioxProcessor& owner, std::unique_ptr<SkinResources> files, std::unique_ptr<SkinModel> model)
    : juce::AudioProcessorEditor(owner),
      processor_(owner),
      files_(std::move(files)),
      model_(std::move(model)),
      bridge_(owner.getParameters()),
      view_(*model_, *files_, bridge_)
{
    addAndMakeVisible(view_);
    view_.setPageIndex(processor_.editorPage);
    view_.onPageChanged = [this](int page) { processor_.editorPage = page; };
    view_.addToMenu = [this](juce::PopupMenu& menu) {
        juce::PopupMenu sizes;
        for (float s : offeredScales())
            sizes.addItem(juce::String(juce::roundToInt(s * 100.0f)) + " %", true, std::abs(s - scale_) < 0.001f, [this, s] { setScale(s, true); });
        menu.addSubMenu("Window size", sizes);
    };
    setResizable(false, false);
    const float saved = (float)settings().getDoubleValue("scale", 1.0);
    setScale(offeredScales().contains(saved) ? saved : 1.0f, false);
}

AuxioxEditor::~AuxioxEditor() = default;

juce::Array<float> AuxioxEditor::offeredScales() const
{
    // Scales that keep the art's pixels whole on this display (on a 2x display: 50, 100, 150, 200 %).
    juce::Array<float> out;
    const float display = displayScale();
    for (float s : { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f })
    {
        const float physical = s * display;
        if (std::abs(physical - std::round(physical)) < 0.001f || std::abs(s - 1.0f) < 0.001f) out.add(s);
    }
    return out;
}

void AuxioxEditor::setScale(float scale, bool remember)
{
    scale_ = scale;
    view_.setTransform(juce::AffineTransform::scale(scale));
    setSize(juce::roundToInt((float)view_.getWidth() * scale), juce::roundToInt((float)view_.getHeight() * scale));
    if (remember)
    {
        settings().setValue("scale", (double)scale);
        settings().saveIfNeeded();
    }
}

void AuxioxEditor::resized() { view_.setTopLeftPosition(0, 0); }

} // namespace auxiox::desktop
