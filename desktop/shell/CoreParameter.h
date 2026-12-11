// CoreParameter: one parameter of a plugin core, seen by the DAW.
//
// The value lives in the core (mpc::Plugin keeps every parameter as an atomic normalised value),
// so there is exactly one copy and the MPC's mapping applies: the DAW's 0..1 value goes to
// setNormalised() unchanged and the core turns it into a plain value with Param::toPlain (linear,
// logarithmic, skewed, choice, bool), as on the MPC. No JUCE range or smoothing is involved.
//
// Identity: the parameter id is the MPC id (the "MPCP" state stores values by id, and JUCE derives
// the VST3 / AU parameter numbers from it). The version hint tells AU hosts in which version a
// parameter appeared; see ParamVersion in AuxioxProcessor.h.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin_core.h"

namespace auxiox::desktop {

class CoreParameter final : public juce::AudioProcessorParameterWithID
{
public:
    CoreParameter(mpc::Plugin& core, int index, int versionHint);

    int index() const { return index_; }
    const mpc::Param& descriptor() const { return core_.param(index_); }

    float getValue() const override { return core_.getNormalised(index_); }
    void setValue(float newValue) override { core_.setNormalised(index_, newValue); }
    float getDefaultValue() const override { return default_; }

    juce::String getText(float normalised, int maximumLength) const override;
    float getValueForText(const juce::String& text) const override;
    juce::String getLabel() const override { return {}; }   // units are part of the value text

    int getNumSteps() const override;
    bool isDiscrete() const override;
    bool isBoolean() const override;
    bool isAutomatable() const override { return descriptor().automatable; }   // read-outs are not
    juce::StringArray getAllValueStrings() const override;

private:
    juce::String textForPlain(float plain) const;

    mpc::Plugin& core_;
    const int index_;
    const float default_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CoreParameter)
};

} // namespace auxiox::desktop
