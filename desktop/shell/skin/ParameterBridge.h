// ParameterBridge: SkinParams over the plugin's DAW parameters (CoreParameter), so every edit made on
// the skin goes through the DAW (automation records it, the undo history sees it) and every value
// the skin shows is the core's own, read-outs included.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "SkinView.h"

namespace auxiox::desktop {

class ParameterBridge final : public SkinParams
{
public:
    explicit ParameterBridge(juce::Array<juce::AudioProcessorParameter*> params) : params_(std::move(params)) {}

    int count() const override { return params_.size(); }
    float get(int i) const override { return params_[i]->getValue(); }
    juce::String text(int i) const override { return params_[i]->getCurrentValueAsText(); }
    juce::String textFor(int i, float n) const override { return params_[i]->getText(n, 0); }
    float fromText(int i, const juce::String& t) const override { return params_[i]->getValueForText(t); }
    float defaultValue(int i) const override { return params_[i]->getDefaultValue(); }
    int steps(int i) const override { return params_[i]->isDiscrete() ? params_[i]->getNumSteps() : 0; }
    juce::StringArray choices(int i) const override { return params_[i]->getAllValueStrings(); }
    bool editable(int i) const override { return params_[i]->isAutomatable(); }
    void begin(int i) override { params_[i]->beginChangeGesture(); }
    void set(int i, float n) override { params_[i]->setValueNotifyingHost(n); }
    void end(int i) override { params_[i]->endChangeGesture(); }

private:
    juce::Array<juce::AudioProcessorParameter*> params_;
};

} // namespace auxiox::desktop
