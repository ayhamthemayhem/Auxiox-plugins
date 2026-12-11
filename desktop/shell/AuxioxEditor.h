// AuxioxEditor: the plugin's window. The MPC skin and the kit's page keys (SkinView), shown at a size
// where every art pixel lands on whole screen pixels (docs/ui/porting-the-ui.md, section 8): the
// offered sizes are those whose scale times the display's scale is a whole number. The chosen size is
// kept for every Auxiox plugin on this computer (~/Library/Application Support/Auxiox/Desktop.settings).
#pragma once

#include "AuxioxProcessor.h"
#include "skin/ParameterBridge.h"
#include "skin/SkinView.h"

namespace auxiox::desktop {

class AuxioxEditor final : public juce::AudioProcessorEditor
{
public:
    AuxioxEditor(AuxioxProcessor& owner, std::unique_ptr<SkinResources> files, std::unique_ptr<SkinModel> model);
    ~AuxioxEditor() override;

    void resized() override;

    // Builds the skin editor, or returns nullptr when the plugin carries no usable skin.
    static juce::AudioProcessorEditor* create(AuxioxProcessor& owner);

private:
    void setScale(float scale, bool remember);
    juce::Array<float> offeredScales() const;

    AuxioxProcessor& processor_;
    std::unique_ptr<SkinResources> files_;
    std::unique_ptr<SkinModel> model_;
    ParameterBridge bridge_;
    SkinView view_;
    float scale_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AuxioxEditor)
};

} // namespace auxiox::desktop
