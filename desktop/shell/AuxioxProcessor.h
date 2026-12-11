// AuxioxProcessor: the desktop shell around one plugin core (docs/porting.md, the wrap route).
//
// The core is the plugin's MPC class, compiled unchanged. The shell gives it a stand-in VST2 host,
// so audio runs through the framework's own mpc::Plugin::internalProcess, exactly as on the MPC:
// the same denormal guard, the same lazy prepare, the reset after a program or state load, the
// transport fetched through audioMasterGetTime, and parameter notifications through
// audioMasterAutomate. JUCE only translates: parameters (CoreParameter), programs, the "MPCP"
// state chunk (the MPC's own, so projects move between the two), latency, bypass, the play head.
//
// Threads: the DAW may set parameters on any thread (they are atomics in the core). The core may
// change an automatable parameter itself (a linked control, a monitor clear); the stand-in host
// flags it on the audio thread and a 30 Hz timer tells the DAW on the message thread.
#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "CoreParameter.h"
#include "plugin_core.h"

namespace auxiox::desktop {

// Parameters from index `firstIndex` on appeared in desktop parameter version `hint` (AU hosts use
// it to add parameters safely). Each plugin's list starts with {0, 1}; a later batch of appended
// parameters adds {its first index, the next hint}. Never change an existing entry.
struct ParamVersion { int firstIndex; int hint; };

class AuxioxProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    using Factory = std::unique_ptr<mpc::Plugin> (*)();

    AuxioxProcessor(Factory makeCore, const ParamVersion* versions, int numVersions);
    ~AuxioxProcessor() override;

    // ---- juce::AudioProcessor -------------------------------------------------------------
    const juce::String getName() const override;
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ---- For the editor -------------------------------------------------------------------
    mpc::Plugin& core() { return *core_; }
    int editorPage = 0;               // the page the editor shows; kept while the plugin lives (message thread)

private:
    static VstIntPtr hostCallback(AEffect* effect, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);
    void timerCallback() override;
    void readPlayHead();
    void parametersChangedAsWhole();

    std::unique_ptr<mpc::Plugin> core_;
    AEffect shim_ {};                 // the stand-in VST2 handle the core talks to (user = this)
    VstTimeInfo timeInfo_ {};         // filled from the DAW's play head before every block
    bool haveTime_ = false;

    std::vector<CoreParameter*> params_;                  // owned by juce::AudioProcessor
    std::unique_ptr<std::atomic<bool>[]> notifyPending_;  // core-initiated changes, per parameter
    std::atomic<bool> anyNotifyPending_ { false };
    std::atomic<bool> latencyChanged_ { false };
    std::atomic<bool> displayChanged_ { false };

    // Bypass keeps the plugin's latency, so a bypassed track stays aligned with the others.
    juce::AudioBuffer<float> bypassDelay_;
    int bypassPos_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AuxioxProcessor)
};

} // namespace auxiox::desktop
