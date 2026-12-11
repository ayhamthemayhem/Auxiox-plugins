#include "AuxioxProcessor.h"

#include "AuxioxEditor.h"

namespace auxiox::desktop {

namespace {

int versionHintFor(int index, const ParamVersion* versions, int numVersions)
{
    int hint = 1;
    for (int k = 0; k < numVersions; ++k)
        if (index >= versions[k].firstIndex) hint = std::max(hint, versions[k].hint);
    return hint;
}

const juce::AudioChannelSet kStereo = juce::AudioChannelSet::stereo();

} // namespace

AuxioxProcessor::AuxioxProcessor(Factory makeCore, const ParamVersion* versions, int numVersions)
    : juce::AudioProcessor(BusesProperties().withInput("Input", kStereo, true).withOutput("Output", kStereo, true)),
      core_(makeCore())
{
    const mpc::PluginInfo& info = core_->info();
    shim_.numParams = core_->numParams();
    shim_.numPrograms = core_->numPrograms();
    shim_.numInputs = info.numInputs;
    shim_.numOutputs = info.numOutputs;
    shim_.initialDelay = info.latencySamples;
    shim_.uniqueID = (VstInt32)info.uniqueId;
    shim_.version = info.version;
    shim_.object = core_.get();
    shim_.user = this;
    shim_.ioRatio = 1.0f;
    core_->effect_ = &shim_;
    core_->host_ = &AuxioxProcessor::hostCallback;

    const int n = core_->numParams();
    notifyPending_ = std::make_unique<std::atomic<bool>[]>((size_t)n);
    params_.reserve((size_t)n);
    for (int i = 0; i < n; ++i)
    {
        notifyPending_[(size_t)i].store(false);
        auto* p = new CoreParameter(*core_, i, versionHintFor(i, versions, numVersions));
        params_.push_back(p);
        addParameter(p);
    }
    setLatencySamples(info.latencySamples);
    startTimerHz(30);
}

AuxioxProcessor::~AuxioxProcessor()
{
    stopTimer();
    core_->host_ = nullptr;   // nothing may call back into a half-destroyed shell
    core_->effect_ = nullptr;
}

const juce::String AuxioxProcessor::getName() const { return juce::String(core_->info().name); }

// ---- Audio -------------------------------------------------------------------------------------

void AuxioxProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    const int maxBlock = std::max(1, maximumExpectedSamplesPerBlock);
    // The MPC's own sequence (effSetSampleRate, effSetBlockSize, effMainsChanged): prepare + reset.
    core_->internalSetSampleRate(sampleRate);
    core_->internalSetBlockSize(maxBlock);
    core_->internalResume();

    const int latency = core_->info().latencySamples;   // Calcinator's depends on the rate
    setLatencySamples(latency);
    latencyChanged_.store(false);

    bypassDelay_.setSize(2, std::max(1, latency), false, true, false);
    bypassDelay_.clear();
    bypassPos_ = 0;
}

bool AuxioxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == kStereo && layouts.getMainInputChannelSet() == kStereo;
}

void AuxioxProcessor::readPlayHead()
{
    haveTime_ = false;
    auto* head = getPlayHead();
    if (head == nullptr) return;
    const auto pos = head->getPosition();
    if (!pos.hasValue()) return;

    VstTimeInfo t {};
    VstInt32 flags = 0;
    t.sampleRate = getSampleRate();
    if (const auto s = pos->getTimeInSamples()) t.samplePos = (double)*s;
    if (const auto bpm = pos->getBpm()) { t.tempo = *bpm; flags |= kVstTempoValid; }
    if (const auto ppq = pos->getPpqPosition()) { t.ppqPos = *ppq; flags |= kVstPpqPosValid; }
    if (const auto bar = pos->getPpqPositionOfLastBarStart()) { t.barStartPos = *bar; flags |= kVstBarsValid; }
    if (const auto sig = pos->getTimeSignature())
    {
        t.timeSigNumerator = sig->numerator;
        t.timeSigDenominator = sig->denominator;
        flags |= kVstTimeSigValid;
    }
    if (const auto loop = pos->getLoopPoints())
    {
        t.cycleStartPos = loop->ppqStart;
        t.cycleEndPos = loop->ppqEnd;
        flags |= kVstCyclePosValid;
    }
    if (pos->getIsPlaying()) flags |= kVstTransportPlaying;
    if (pos->getIsRecording()) flags |= kVstTransportRecording;
    if (pos->getIsLooping()) flags |= kVstTransportCycleActive;
    t.flags = flags;
    timeInfo_ = t;
    haveTime_ = true;
}

void AuxioxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int numFrames = buffer.getNumSamples();
    if (numFrames <= 0 || buffer.getNumChannels() < 2) return;
    readPlayHead();
    float* channels[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
    core_->internalProcess(channels, channels, numFrames);   // in place, as the MPC calls it
}

void AuxioxProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int latency = core_->info().latencySamples;
    if (latency <= 0 || bypassDelay_.getNumSamples() != latency || buffer.getNumChannels() < 2) return;   // dry, untouched
    const int numFrames = buffer.getNumSamples();
    int pos = bypassPos_;
    for (int c = 0; c < 2; ++c)
    {
        float* io = buffer.getWritePointer(c);
        float* line = bypassDelay_.getWritePointer(c);
        pos = bypassPos_;
        for (int i = 0; i < numFrames; ++i)
        {
            const float delayed = line[pos];
            line[pos] = io[i];
            io[i] = delayed;
            if (++pos == latency) pos = 0;
        }
    }
    bypassPos_ = pos;
}

double AuxioxProcessor::getTailLengthSeconds() const
{
    const int tail = core_->info().tailSamples;
    const double rate = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
    return tail > 1 ? (double)tail / rate : 0.0;
}

// ---- The stand-in VST2 host -----------------------------------------------------------------------

VstIntPtr AuxioxProcessor::hostCallback(AEffect* effect, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float)
{
    auto* self = effect != nullptr ? static_cast<AuxioxProcessor*>(effect->user) : nullptr;
    if (self == nullptr) return 0;
    switch (opcode)
    {
        case audioMasterVersion:
            return 2400;
        case audioMasterGetTime:                 // the core's fetchTransport()
            return self->haveTime_ ? reinterpret_cast<VstIntPtr>(&self->timeInfo_) : 0;
        case audioMasterAutomate:                // audio thread: flag it, the timer tells the DAW
            if (index >= 0 && index < (VstInt32)self->params_.size() && self->core_->param(index).automatable)
            {
                self->notifyPending_[(size_t)index].store(true, std::memory_order_relaxed);
                self->anyNotifyPending_.store(true, std::memory_order_release);
            }
            return 0;                            // read-outs: the editor polls them, the DAW never hears
        case audioMasterIOChanged:
            self->latencyChanged_.store(true);
            return 1;
        case audioMasterUpdateDisplay:
            self->displayChanged_.store(true);
            return 1;
        case audioMasterGetSampleRate:
            return (VstIntPtr)self->getSampleRate();
        case audioMasterGetBlockSize:
            return (VstIntPtr)self->getBlockSize();
        default:
            return 0;
    }
}

void AuxioxProcessor::timerCallback()
{
    if (anyNotifyPending_.exchange(false, std::memory_order_acquire))
        for (size_t i = 0; i < params_.size(); ++i)
            if (notifyPending_[i].exchange(false, std::memory_order_relaxed))
            {
                CoreParameter* p = params_[i];
                p->beginChangeGesture();
                p->sendValueChangedMessageToListeners(p->getValue());
                p->endChangeGesture();
            }
    if (latencyChanged_.exchange(false)) setLatencySamples(core_->info().latencySamples);
    if (displayChanged_.exchange(false)) parametersChangedAsWhole();
}

void AuxioxProcessor::parametersChangedAsWhole()
{
    updateHostDisplay(ChangeDetails().withProgramChanged(true).withParameterInfoChanged(true));
}

// ---- Programs and state --------------------------------------------------------------------------

int AuxioxProcessor::getNumPrograms() { return std::max(1, core_->numPrograms()); }

int AuxioxProcessor::getCurrentProgram() { return core_->currentProgram(); }

void AuxioxProcessor::setCurrentProgram(int index)
{
    core_->setProgram(index);   // writes every parameter; the core resets before its next block
    if (juce::MessageManager::existsAndIsCurrentThread()) parametersChangedAsWhole();
    else displayChanged_.store(true);
}

const juce::String AuxioxProcessor::getProgramName(int index) { return juce::String(core_->programName(index)); }

// The DAW's state is the MPC's own chunk ("MPCP", values by parameter id), so a project's settings
// move between the MPC and the desktop. A later desktop-only container must keep accepting a bare
// "MPCP" chunk.
void AuxioxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const std::vector<uint8_t>& chunk = core_->internalSaveState();
    destData.replaceAll(chunk.data(), chunk.size());
}

void AuxioxProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    if (core_->internalLoadState(static_cast<const uint8_t*>(data), (size_t)sizeInBytes))
    {
        if (juce::MessageManager::existsAndIsCurrentThread()) parametersChangedAsWhole();
        else displayChanged_.store(true);
    }
}

// ---- Editor ------------------------------------------------------------------------------------

juce::AudioProcessorEditor* AuxioxProcessor::createEditor()
{
    // The MPC skin; JUCE's generic editor only if the plugin carries no usable skin.
    if (auto* editor = AuxioxEditor::create(*this)) return editor;
    return new juce::GenericAudioProcessorEditor(*this);
}

} // namespace auxiox::desktop
