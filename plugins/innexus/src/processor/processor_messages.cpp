// ==============================================================================
// Processor IMessage Handling & Display Data
// ==============================================================================

#include "processor.h"
#include "preset/preset_state_transport.h"
#include "display/display_bridge_log.h"

#include "pluginterfaces/vst/ivstdataexchange.h"

#include <algorithm>
#include <cstring>
#include <mutex>

namespace Innexus {

// ==============================================================================
// connect() -- DataExchange lifecycle
// ==============================================================================
Steinberg::tresult PLUGIN_API Processor::connect(
    Steinberg::Vst::IConnectionPoint* other)
{
    auto result = AudioEffect::connect(other);
    if (result == Steinberg::kResultTrue)
    {
        auto configCallback = [] (Steinberg::Vst::DataExchangeHandler::Config& config,
                                  const Steinberg::Vst::ProcessSetup& /*setup*/) {
            // sizeof(DisplayData) rounded UP to the alignment: the SDK fallback
            // allocates each block with std::aligned_alloc(alignment, blockSize),
            // and macOS returns null for a size that is not a multiple of the
            // alignment (636 % 32 = 28), so every lockBlock() failed and no
            // display frame ever reached the controller there.
            constexpr Steinberg::uint32 kAlignment = 32;
            constexpr Steinberg::uint32 kBlockSize =
                ((static_cast<Steinberg::uint32>(sizeof(DisplayData)) + kAlignment - 1u) /
                 kAlignment) * kAlignment;
            static_assert(kBlockSize % kAlignment == 0 && kBlockSize >= sizeof(DisplayData));
            config.blockSize = kBlockSize;
            config.numBlocks = 8;
            config.alignment = kAlignment;
            config.userContextID = 0;
            return true;
        };

        dataExchange_ = std::make_unique<Steinberg::Vst::DataExchangeHandler>(
            this, configCallback);
        dataExchange_->onConnect(other, getHostContext());
        KRATE_BRIDGE_LOG("Innexus::Processor::connect() — DataExchange created");
    }
    else
    {
        KRATE_BRIDGE_LOG("Innexus::Processor::connect() — base connect failed (result=%d)",
            static_cast<int>(result));
    }
    return result;
}

// ==============================================================================
// disconnect() -- DataExchange lifecycle
// ==============================================================================
Steinberg::tresult PLUGIN_API Processor::disconnect(
    Steinberg::Vst::IConnectionPoint* other)
{
    KRATE_BRIDGE_LOG("Innexus::Processor::disconnect()");
    if (dataExchange_)
    {
        dataExchange_->onDisconnect(other);
        dataExchange_.reset();
    }
    return AudioEffect::disconnect(other);
}

// ==============================================================================
// sendDisplayData() -- Display data pipeline (M7: FR-048)
// ==============================================================================
void Processor::sendDisplayData(Steinberg::Vst::ProcessData& data)
{
    if (data.numSamples <= 0)
        return;

    // Throttle display sends to ~30Hz (matching UI timer cadence) to avoid
    // overflowing the queue in hosts that drain the IMessage fallback slowly.
    if (displaySendIntervalSamples_ <= 0)
        displaySendIntervalSamples_ = std::max(1, static_cast<int>(sampleRate_ * 0.03));

    displaySendAccumulatorSamples_ += static_cast<int>(data.numSamples);
    if (displaySendAccumulatorSamples_ < displaySendIntervalSamples_)
        return;

    displaySendAccumulatorSamples_ %= displaySendIntervalSamples_;

    // Populate display buffer from current processor state
    const auto& frame = voice_.morphedFrame;
    const int numPartials = std::min(frame.numPartials,
        static_cast<int>(Krate::DSP::kMaxPartials));

    // Zero-initialize, then fill active partials from frame data
    for (size_t i = 0; i < Krate::DSP::kMaxPartials; ++i)
    {
        displayDataBuffer_.partialAmplitudes[i] = 0.0f;
        displayDataBuffer_.partialActive[i] = 0;
    }
    for (int i = 0; i < numPartials; ++i)
    {
        displayDataBuffer_.partialAmplitudes[i] = frame.partials[static_cast<size_t>(i)].amplitude;
        displayDataBuffer_.partialActive[i] =
            (filterMask_[static_cast<size_t>(i)] > 0.5f) ? 1 : 0;
    }
    displayDataBuffer_.activePartialCount = getActivePartialCount();

    displayDataBuffer_.f0 = frame.f0;
    displayDataBuffer_.f0Confidence = frame.f0Confidence;

    // Polyphonic voice data
    const auto& polyFrame = currentLivePolyFrame_;
    int numVoices = std::min(polyFrame.numSources, 8);
    displayDataBuffer_.numVoices = static_cast<uint8_t>(numVoices);
    // Auto-detection only applies in sidechain mode where the live pipeline
    // performs real-time mono/poly switching.  In sample mode, the offline
    // analyzer always produces monophonic frames, so report accordingly.
    const bool isSidechainMode =
        inputSource_.load(std::memory_order_relaxed) > 0.5f;
    if (isSidechainMode)
    {
        displayDataBuffer_.isPolyphonic = liveAnalysis_.isPolyphonicActive() ? 1 : 0;
        displayDataBuffer_.analysisMode = static_cast<uint8_t>(liveAnalysis_.getAnalysisMode());
    }
    else
    {
        displayDataBuffer_.isPolyphonic = 0;
        displayDataBuffer_.analysisMode = 0; // Mono (sample analysis is always monophonic)
    }

    for (int i = 0; i < numVoices; ++i)
    {
        displayDataBuffer_.voices[i].f0 = polyFrame.sources[static_cast<size_t>(i)].f0;
        displayDataBuffer_.voices[i].confidence = polyFrame.sources[static_cast<size_t>(i)].f0Confidence;
        displayDataBuffer_.voices[i].amplitude = polyFrame.sources[static_cast<size_t>(i)].globalAmplitude;
    }
    for (int i = numVoices; i < 8; ++i)
        displayDataBuffer_.voices[i] = {};

    // Memory slot status
    for (int i = 0; i < 8; ++i)
        displayDataBuffer_.slotOccupied[i] = memorySlots_[static_cast<size_t>(i)].occupied ? 1 : 0;

    // Evolution position
    displayDataBuffer_.evolutionPosition = evolutionEngine_.getPosition();
    displayDataBuffer_.manualMorphPosition = morphPosition_.load(std::memory_order_relaxed);

    // Modulator state
    displayDataBuffer_.mod1Phase = mod1_.getPhase();
    displayDataBuffer_.mod2Phase = mod2_.getPhase();
    displayDataBuffer_.mod1Active =
        (mod1Enable_.load(std::memory_order_relaxed) > 0.5f) &&
        (mod1Depth_.load(std::memory_order_relaxed) > 0.0f);
    displayDataBuffer_.mod2Active =
        (mod2Enable_.load(std::memory_order_relaxed) > 0.5f) &&
        (mod2Depth_.load(std::memory_order_relaxed) > 0.0f);

    // WI-9: ADSR playback state as copied scalars (previously shipped to the
    // controller as raw pointers to these atomics over IMessage).
    displayDataBuffer_.adsrEnvelopeOutput =
        adsrEnvelopeOutput_.load(std::memory_order_relaxed);
    displayDataBuffer_.adsrStage =
        static_cast<int32_t>(adsrStage_.load(std::memory_order_relaxed));
    displayDataBuffer_.adsrActive =
        adsrActive_.load(std::memory_order_relaxed) ? 1 : 0;

    // Increment monotonic frame counter
    displayDataBuffer_.frameCounter = ++displayFrameCounter_;

    // Also write to shared display buffer for Tier 3 fallback
    std::memcpy(&sharedDisplay_.buffer, &displayDataBuffer_, sizeof(DisplayData));
    sharedDisplay_.frameCounter.store(displayFrameCounter_, std::memory_order_release);

    // Tier 1/2: Send via DataExchangeHandler (if host called connect())
    if (!dataExchange_)
        return;

    auto block = dataExchange_->getCurrentOrNewBlock();
    if (block.blockID == Steinberg::Vst::InvalidDataExchangeBlockID
        || block.data == nullptr)
    {
        return;
    }

    std::memcpy(block.data, &displayDataBuffer_, sizeof(DisplayData));
    dataExchange_->sendCurrentBlock();
}

// ==============================================================================
// notify() -- IMessage handler (FR-029: JSON import via IMessage)
// ==============================================================================
// ==============================================================================
// Controller messages process() requested (message thread)
// ==============================================================================
// process() must not allocate an IMessage; it sets a pending flag and leaves the
// values in the adsr* atomics. exchange(false) takes the flag before the values
// are read, so a request that lands during this send is sent on the next flush.
void Processor::onTimer(Steinberg::Timer* /*timer*/)
{
    flushControllerMessages();
}

void Processor::flushControllerMessages()
{
    constexpr auto kRelaxed = std::memory_order_relaxed;
    const auto send = [this](const char* id, auto fill) {
        auto* msg = allocateMessage();
        if (!msg)
            return;
        msg->setMessageID(id);
        if (auto* attrs = msg->getAttributes())
            fill(*attrs);
        sendMessage(msg);
        msg->release();
    };

    if (recalledAdsrPending_.exchange(false, std::memory_order_acq_rel))
    {
        // Spec 124 FR-015: the recalled slot's 9 ADSR values, as process() stored them.
        send("RecalledADSR", [this](Steinberg::Vst::IAttributeList& attrs) {
            attrs.setFloat("attackMs", static_cast<double>(adsrAttackMs_.load(kRelaxed)));
            attrs.setFloat("decayMs", static_cast<double>(adsrDecayMs_.load(kRelaxed)));
            attrs.setFloat("sustainLevel", static_cast<double>(adsrSustainLevel_.load(kRelaxed)));
            attrs.setFloat("releaseMs", static_cast<double>(adsrReleaseMs_.load(kRelaxed)));
            attrs.setFloat("amount", static_cast<double>(adsrAmount_.load(kRelaxed)));
            attrs.setFloat("timeScale", static_cast<double>(adsrTimeScale_.load(kRelaxed)));
            attrs.setFloat("attackCurve", static_cast<double>(adsrAttackCurve_.load(kRelaxed)));
            attrs.setFloat("decayCurve", static_cast<double>(adsrDecayCurve_.load(kRelaxed)));
            attrs.setFloat("releaseCurve", static_cast<double>(adsrReleaseCurve_.load(kRelaxed)));
        });
    }

    if (detectedAdsrPending_.exchange(false, std::memory_order_acq_rel))
    {
        // Spec 124 T018: a sample analysis's detected ADSR (plain values; the controller normalizes).
        send("DetectedADSR", [this](Steinberg::Vst::IAttributeList& attrs) {
            attrs.setFloat("attackMs", static_cast<double>(adsrAttackMs_.load(kRelaxed)));
            attrs.setFloat("decayMs", static_cast<double>(adsrDecayMs_.load(kRelaxed)));
            attrs.setFloat("sustainLevel", static_cast<double>(adsrSustainLevel_.load(kRelaxed)));
            attrs.setFloat("releaseMs", static_cast<double>(adsrReleaseMs_.load(kRelaxed)));
            attrs.setFloat("amount", static_cast<double>(adsrAmount_.load(kRelaxed)));
        });
    }
}

Steinberg::tresult PLUGIN_API Processor::notify(Steinberg::Vst::IMessage* message)
{
    flushControllerMessages();  // a flush point when there is no message timer

    if (!message)
        return Steinberg::kInvalidArgument;

    if (strcmp(message->getMessageID(), "HarmonicSnapshotImport") == 0)
    {
        auto* attrs = message->getAttributes();
        if (!attrs)
            return Steinberg::kResultFalse;

        // Read slot index
        Steinberg::int64 slotIndex = 0;
        if (attrs->getInt("slotIndex", slotIndex) != Steinberg::kResultOk)
            return Steinberg::kResultFalse;

        // Validate range 0-7
        if (slotIndex < 0 || slotIndex >= 8)
            return Steinberg::kResultFalse;

        // Read binary snapshot data
        const void* data = nullptr;
        Steinberg::uint32 dataSize = 0;
        if (attrs->getBinary("snapshotData", data, dataSize) != Steinberg::kResultOk)
            return Steinberg::kResultFalse;

        // Validate size matches HarmonicSnapshot struct
        if (dataSize != sizeof(Krate::DSP::HarmonicSnapshot))
            return Steinberg::kResultFalse;

        // Handed to the audio thread, which writes the slot at its next process() call (BR-129; at once while
        // processing is stopped). This thread never writes a slot process() reads.
        const std::scoped_lock lifecycle(lifecycleMutex_);
        (void)acquirePendingLoad();
        PendingLoad& load = *pendingLoad_;
        const auto index = static_cast<size_t>(slotIndex);
        const auto bit = static_cast<std::uint8_t>(1u << index);
        std::memcpy(&load.slots[index].snapshot, data, sizeof(Krate::DSP::HarmonicSnapshot));
        if ((load.slotMask & bit) != 0u && (load.snapshotOnlyMask & bit) == 0u)
        {
            // A state still pending holds this slot whole: the import replaces its snapshot there
            load.slots[index].occupied = true;
        }
        else
        {
            load.slotMask = static_cast<std::uint8_t>(load.slotMask | bit);
            load.snapshotOnlyMask = static_cast<std::uint8_t>(load.snapshotOnlyMask | bit);
        }
        publishPendingLoad();

        return Steinberg::kResultOk;
    }

    // The shared preset state messages (state-path-audit): a save asks for
    // getState's bytes; a preset-browser load (R-200) hands over the whole
    // component state and takes the same path as a host load. Both run on the
    // message thread, like setState.
    {
        Steinberg::tresult result = Steinberg::kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result))
            return result;
    }

    // Load sample file from controller's file browser
    if (strcmp(message->getMessageID(), "LoadSampleFile") == 0)
    {
        auto* attrs = message->getAttributes();
        if (!attrs)
            return Steinberg::kResultFalse;

        const void* data = nullptr;
        Steinberg::uint32 dataSize = 0;
        if (attrs->getBinary("path", data, dataSize) != Steinberg::kResultOk
            || dataSize == 0)
            return Steinberg::kResultFalse;

        const std::string filePath(static_cast<const char*>(data),
                                   static_cast<size_t>(dataSize));
        {
            // getState reads the path (BR-129): a save on another thread finishes first
            const std::scoped_lock lifecycle(lifecycleMutex_);
            loadSample(filePath);
        }

        // Notify controller that the sample was loaded (for filename display)
        auto* reply = allocateMessage();
        if (reply)
        {
            reply->setMessageID("SampleFileLoaded");
            auto* replyAttrs = reply->getAttributes();
            replyAttrs->setBinary(
                "path", filePath.data(),
                static_cast<Steinberg::uint32>(filePath.size()));
            sendMessage(reply);
            reply->release();
        }

        return Steinberg::kResultOk;
    }

    return AudioEffect::notify(message);
}

} // namespace Innexus
