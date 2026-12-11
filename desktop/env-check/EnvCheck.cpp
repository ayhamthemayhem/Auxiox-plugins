// Auxiox Env Check: a pass-through JUCE plugin that holds one plugin core (see CMakeLists.txt).
// It only proves the toolchain; the real wrapper (the desktop shell, shell/) maps parameters,
// programs, state, latency and transport onto the core.
#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin_core.h"

class EnvCheckProcessor final : public juce::AudioProcessor
{
public:
    EnvCheckProcessor()
        : AudioProcessor(BusesProperties()
                             .withInput("Input", juce::AudioChannelSet::stereo(), true)
                             .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          core_(auxiox::desktop::AUXIOX_ENV_CORE())
    {
    }

    const juce::String getName() const override { return "Auxiox Env Check"; }

    void prepareToPlay(double sampleRate, int maxBlock) override
    {
        core_->prepare(sampleRate, maxBlock);   // links and runs the core's setup; audio stays untouched
        core_->reset();
    }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}   // pass-through

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
    }

    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

private:
    std::unique_ptr<mpc::Plugin> core_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EnvCheckProcessor)
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EnvCheckProcessor(); }
