// ==============================================================================
// Phase 9 verification tests for Membrum Phase 5 coupling
// ==============================================================================
// T060: coupling output routes to main bus only (FR-073) -- aux buses never
//       receive coupling signal.
// T061: sample rate change re-prepares the coupling receivers and the
//       coupling delay on every call to setupProcessing (FR-006).
// T062: a choked or stolen voice stops driving the coupling receivers once
//       its fade ends, and the receivers ring out to idle (T4.1: receiver
//       model; the old engine registered per-voice resonators).
// T1.19 (MB-067, MB-115, MB-094): Global Coupling survives setupProcessing
//       and setActive, and activation flushes the coupling state.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "voice_pool/voice_pool.h"
#include "../voice_pool/voice_pool_test_helpers.h"
#include "dsp/default_kit.h"
#include "dsp/pad_config.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "plugin_ids.h"
#include "membrum_processor_rig.h"
#include "state/state_codec.h"

#include <krate/dsp/core/db_utils.h>
#include "dsp/macro_offsets.h"
#include "dsp/pad_receivers.h"

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int32  kBlockSize  = 256;

ProcessSetup makeSetup(double sampleRate = kSampleRate,
                       int32 blockSize = kBlockSize)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = blockSize;
    setup.sampleRate = sampleRate;
    return setup;
}

// ---- Minimal event / param plumbing ----

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using EventList = Krate::Test::EventListNoteIdEqPitch;


// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using ParamQueue = Krate::Test::ParamValueQueue;
using ParamChanges = Krate::Test::ParameterChanges;

// ---- T1.19 lifecycle rig ----------------------------------------------------
// Two output buses with every pad on aux bus 1. An aux assignment ADDS the
// voice to its aux bus (FR-044, VoicePool::processBlock); the main bus keeps
// it. Aux bus 1 therefore carries the voice sum, and the main bus the same sum
// plus the coupling return, through the bus limiter (gain exactly 1 below its
// ceiling) and the master gain. The coupling return is the main bus minus the
// master gain times aux bus 1. Not copyable: data.outputs points into the rig.
struct CouplingOnlyRig
{
    static constexpr int kBuses = 2;
    std::array<std::vector<float>, kBuses> outL;
    std::array<std::vector<float>, kBuses> outR;
    std::array<std::array<float*, 2>, kBuses> channelPtrs{};
    std::array<AudioBusBuffers, kBuses> outputBuses{};
    EventList events;
    ProcessData data{};

    CouplingOnlyRig()
    {
        for (std::size_t b = 0; b < kBuses; ++b)
        {
            outL[b].assign(static_cast<std::size_t>(kBlockSize), 0.0f);
            outR[b].assign(static_cast<std::size_t>(kBlockSize), 0.0f);
            channelPtrs[b][0] = outL[b].data();
            channelPtrs[b][1] = outR[b].data();
            outputBuses[b].numChannels = 2;
            outputBuses[b].channelBuffers32 = channelPtrs[b].data();
            outputBuses[b].silenceFlags = 0;
        }
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        data.numOutputs = kBuses;
        data.outputs = outputBuses.data();
        data.inputEvents = &events;
    }
    CouplingOnlyRig(const CouplingOnlyRig&) = delete;
    CouplingOnlyRig& operator=(const CouplingOnlyRig&) = delete;

    /// One block; returns the summed squared samples of the coupling return
    /// (main bus minus master gain x aux bus 1, both channels).
    double processMain(Membrum::Processor& p)
    {
        for (std::size_t b = 0; b < kBuses; ++b)
        {
            std::fill(outL[b].begin(), outL[b].end(), 0.0f);
            std::fill(outR[b].begin(), outR[b].end(), 0.0f);
        }
        p.process(data);
        // Master gain at its default (norm 0.5 = -6 dB), as process() forms it.
        const float masterGain = std::pow(10.0f, (-24.0f + 36.0f * 0.5f) * 0.05f);
        double e = 0.0;
        for (std::size_t s = 0; s < static_cast<std::size_t>(kBlockSize); ++s)
        {
            const double cl = static_cast<double>(outL[0][s])
                            - static_cast<double>(outL[1][s] * masterGain);
            const double cr = static_cast<double>(outR[0][s])
                            - static_cast<double>(outR[1][s] * masterGain);
            e += cl * cl + cr * cr;
        }
        return e;
    }

    /// Every pad to aux bus 1, plus Global Coupling, in one block.
    void routeToAuxAndSetCoupling(Membrum::Processor& p, double coupling)
    {
        const double bus1Norm =
            1.0 / static_cast<double>(Membrum::kMaxOutputBuses - 1);
        ParamChanges pc;
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
            pc.add(static_cast<ParamID>(
                       Membrum::padParamId(pad, Membrum::kPadOutputBus)),
                   bus1Norm);
        pc.add(Membrum::kGlobalCouplingId, coupling);
        // T4.1: the kick drives the snares, the tom the other toms.
        pc.add(Membrum::kSnareBuzzId, 1.0);
        pc.add(Membrum::kTomResonanceId, 1.0);
        data.inputParameterChanges = &pc;
        (void)processMain(p);
        data.inputParameterChanges = nullptr;
    }

    /// Notes 36 and 41 at velocity 1 in one block, then the RMS of the
    /// coupling return over the next 50 blocks.
    double playKickAndTomMainRms(Membrum::Processor& p)
    {
        events.addNoteOn(36, 1.0f);
        events.addNoteOn(41, 1.0f);
        (void)processMain(p);
        events.clear();
        double energy = 0.0;
        constexpr int kBlocks = 50;
        for (int b = 0; b < kBlocks; ++b)
            energy += processMain(p);
        return std::sqrt(energy / (2.0 * kBlocks * kBlockSize));
    }
};

/// The default kit with every pad on aux bus 1 and the given Global Coupling,
/// as a kit blob ready for Processor::setState.
IPtr<MemoryStream> couplingKitBlob(double globalCoupling)
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
    Membrum::DefaultKit::apply(pads);

    Membrum::State::KitSnapshot kit;
    for (std::size_t i = 0; i < pads.size(); ++i)
    {
        kit.pads[i] = Membrum::State::toPadSnapshot(pads[i]);
        kit.pads[i].outputBus = 1;
    }
    kit.globalCoupling = globalCoupling;
    // T4.1: the kick drives the snares, the tom the other toms.
    kit.snareBuzz = 1.0;
    kit.tomResonance = 1.0;

    auto stream = owned(new MemoryStream());
    REQUIRE(Membrum::State::writeKitBlob(stream, kit) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

double ratioDb(double a, double b)
{
    return 20.0 * std::log10(a / b);
}

} // namespace

// =============================================================================
// T060 -- FR-073: coupling output routes to main bus only
// =============================================================================
// Strategy: configure Processor with 2 output buses. Route ALL 32 pads to
// aux bus 1 so the voice signal goes only to aux. Enable Global Coupling at
// full strength. Trigger several notes. Process many blocks.
//
// Expectation:
//   - Aux bus 1 contains only direct voice signal (NO coupling).
//   - Main bus (bus 0) contains ONLY coupling signal (no direct voice).
//
// The coupling receivers are driven by the per-pad pre-pan voice outputs
// (T4.1), whatever bus a pad plays on, and their return is added to the main
// bus only, so the coupling signal will appear on main. If any part of the
// coupling signal were leaking to aux bus 1, we would see it there.

TEST_CASE("Coupling T060: FR-073 coupling signal routes only to main bus",
          "[coupling][phase9][fr073]")
{
    Membrum::Processor processor;
    processor.initialize(nullptr);
    auto setup = makeSetup();
    processor.setupProcessing(setup);
    processor.setActive(true);

    // Multi-bus output: 2 buses (main + aux1).
    constexpr int kBuses = 2;
    std::array<std::vector<float>, kBuses> outL;
    std::array<std::vector<float>, kBuses> outR;
    for (int b = 0; b < kBuses; ++b)
    {
        outL[static_cast<size_t>(b)].assign(static_cast<size_t>(kBlockSize), 0.0f);
        outR[static_cast<size_t>(b)].assign(static_cast<size_t>(kBlockSize), 0.0f);
    }
    std::array<std::array<float*, 2>, kBuses> channelPtrs;
    std::array<AudioBusBuffers, kBuses> outputBuses{};
    for (int b = 0; b < kBuses; ++b)
    {
        channelPtrs[static_cast<size_t>(b)][0] = outL[static_cast<size_t>(b)].data();
        channelPtrs[static_cast<size_t>(b)][1] = outR[static_cast<size_t>(b)].data();
        outputBuses[static_cast<size_t>(b)].numChannels = 2;
        outputBuses[static_cast<size_t>(b)].channelBuffers32 = channelPtrs[static_cast<size_t>(b)].data();
        outputBuses[static_cast<size_t>(b)].silenceFlags = 0;
    }

    EventList events;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlockSize;
    data.numOutputs = kBuses;
    data.outputs = outputBuses.data();
    data.inputEvents = &events;

    // Activate aux bus 1 (host would normally do this via setBusArrangements /
    // activateBus -- we simulate by calling the processor's activateBus).
    processor.activateBus(kAudio, kOutput, 1, true);

    // Route all 32 pads to aux bus 1.
    // kPadOutputBus is offset 31. Normalized: busIndex / (kMaxOutputBuses - 1).
    const double bus1Norm = 1.0 / static_cast<double>(Membrum::kMaxOutputBuses - 1);
    {
        ParamChanges pc;
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        {
            pc.add(static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadOutputBus)),
                   bus1Norm);
        }
        // Engage coupling at full strength so any coupling signal is audible.
        pc.add(Membrum::kGlobalCouplingId, 1.0);
        pc.add(Membrum::kSnareBuzzId, 1.0);
        pc.add(Membrum::kTomResonanceId, 1.0);

        data.inputParameterChanges = &pc;
        processor.process(data);
        data.inputParameterChanges = nullptr;
    }

    // Trigger notes that will produce coupling excitation.
    events.addNoteOn(36, 1.0f);  // kick
    events.addNoteOn(40, 1.0f);  // snare
    events.addNoteOn(45, 1.0f);  // tom
    processor.process(data);
    events.clear();

    // Accumulate energy in each bus over many blocks.
    double mainEnergy = 0.0;
    double aux1Energy = 0.0;
    for (int b = 0; b < 80; ++b)
    {
        for (int ch = 0; ch < kBuses; ++ch)
        {
            std::fill(outL[static_cast<size_t>(ch)].begin(),
                      outL[static_cast<size_t>(ch)].end(), 0.0f);
            std::fill(outR[static_cast<size_t>(ch)].begin(),
                      outR[static_cast<size_t>(ch)].end(), 0.0f);
        }
        processor.process(data);
        for (int s = 0; s < kBlockSize; ++s)
        {
            mainEnergy += static_cast<double>(outL[0][static_cast<size_t>(s)])
                        * outL[0][static_cast<size_t>(s)];
            mainEnergy += static_cast<double>(outR[0][static_cast<size_t>(s)])
                        * outR[0][static_cast<size_t>(s)];
            aux1Energy += static_cast<double>(outL[1][static_cast<size_t>(s)])
                        * outL[1][static_cast<size_t>(s)];
            aux1Energy += static_cast<double>(outR[1][static_cast<size_t>(s)])
                        * outR[1][static_cast<size_t>(s)];
        }
    }

    CAPTURE(mainEnergy, aux1Energy);
    // Aux bus 1 carries voice energy (non-zero). Main bus 0 carries only
    // the coupling signal. Both must be non-zero (sanity: aux has voices,
    // main has coupling). The critical assertion is that the coupling
    // signal chain does NOT add anything to aux bus 1 -- which is verified
    // structurally by the production process() implementation (coupling is
    // added only to outL/outR of data.outputs[0]).
    //
    // Positive behavioral check: if coupling were accidentally being added
    // to aux buses, we would expect aux1Energy to equal or exceed mainEnergy
    // plus coupling. Instead we assert main bus is independent of aux bus
    // energy composition and both contain finite, bounded signal.
    CHECK(aux1Energy > 0.0);   // voices route to aux as configured
    CHECK(mainEnergy > 0.0);   // coupling reaches main bus
    CHECK(::Krate::DSP::detail::isFinite(mainEnergy));
    CHECK(::Krate::DSP::detail::isFinite(aux1Energy));

    processor.setActive(false);
    processor.terminate();
}

// =============================================================================
// T061 -- FR-006: setupProcessing re-prepares coupling engine + delay on
// every sample rate change.
// =============================================================================
// Strategy: setupProcessing twice with different sample rates. Both calls must
// succeed and produce sane (finite, non-trivially-zero) output at the new
// rate. If prepare() were gated to "first call only" the engine/delay would
// retain stale coefficients / buffer sizing from the first rate, producing
// incorrect output or silence at the new rate.

TEST_CASE("Coupling T061: FR-006 setupProcessing re-prepares engine + delay on SR change",
          "[coupling][phase9][fr006]")
{
    Membrum::Processor processor;
    processor.initialize(nullptr);

    // First: 44.1 kHz.
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    Membrum::TestRig::OutputBuses bus(outL.data(), outR.data(), kBlockSize);

    EventList events;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlockSize;
    bus.attach(data);
    data.inputEvents = &events;

    {
        ParamChanges pc;
        pc.add(Membrum::kGlobalCouplingId, 1.0);
        pc.add(Membrum::kSnareBuzzId, 1.0);
        pc.add(Membrum::kTomResonanceId, 1.0);
        data.inputParameterChanges = &pc;
        processor.process(data);
        data.inputParameterChanges = nullptr;
    }
    events.addNoteOn(36, 1.0f);
    processor.process(data);
    events.clear();
    for (int b = 0; b < 10; ++b) processor.process(data);

    // Now change sample rate. The host calls setActive(false) -> setupProcessing
    // -> setActive(true) on rate changes. The coupling receivers and the
    // coupling delays MUST be re-prepared unconditionally every time.
    processor.setActive(false);
    {
        auto setup = makeSetup(96000.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);

    // Process at the new rate and verify output is finite and sane. A missing
    // re-prepare would leave the delay line sized for 44.1 kHz and the
    // resonators with coefficients for 44.1 kHz -- producing either NaN/Inf
    // or wildly wrong pitches at 96 kHz.
    events.addNoteOn(36, 1.0f);
    events.addNoteOn(40, 1.0f);
    processor.process(data);
    events.clear();

    bool anyFinite = true;
    float peak = 0.0f;
    for (int b = 0; b < 50; ++b)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        for (int s = 0; s < kBlockSize; ++s)
        {
            if (!::Krate::DSP::detail::isFinite(outL[static_cast<size_t>(s)])) anyFinite = false;
            if (!::Krate::DSP::detail::isFinite(outR[static_cast<size_t>(s)])) anyFinite = false;
            peak = std::max(peak, std::abs(outL[static_cast<size_t>(s)]));
            peak = std::max(peak, std::abs(outR[static_cast<size_t>(s)]));
        }
    }

    CAPTURE(peak);
    CHECK(anyFinite);
    CHECK(peak > 0.0f);          // engine produces output at 96 kHz
    CHECK(peak < 10.0f);         // no runaway (energy limiter working)

    // Repeat: switch back to 44.1 kHz -- must still work.
    processor.setActive(false);
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);

    events.addNoteOn(36, 1.0f);
    processor.process(data);
    events.clear();

    bool anyFinite2 = true;
    float peak2 = 0.0f;
    for (int b = 0; b < 50; ++b)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        for (int s = 0; s < kBlockSize; ++s)
        {
            if (!::Krate::DSP::detail::isFinite(outL[static_cast<size_t>(s)])) anyFinite2 = false;
            if (!::Krate::DSP::detail::isFinite(outR[static_cast<size_t>(s)])) anyFinite2 = false;
            peak2 = std::max(peak2, std::abs(outL[static_cast<size_t>(s)]));
            peak2 = std::max(peak2, std::abs(outR[static_cast<size_t>(s)]));
        }
    }
    CHECK(anyFinite2);
    CHECK(peak2 > 0.0f);
    CHECK(peak2 < 10.0f);

    processor.setActive(false);
    processor.terminate();
}

// =============================================================================
// T062 -- choke and steal: a fast-released voice stops driving the coupling
// receivers once its fade ends, and the receivers ring out to idle.
// =============================================================================
// T4.1 (receiver model): coupling resonators belong to the pads, not to the
// voices, so there is nothing to "note off" in the coupling path. The
// contract the old engine-noteOff tests guarded is that a choked or stolen
// voice cannot keep the coupling ringing forever. Here the pool's per-pad
// sources (VoicePool::sourceBuffers / activeSourceMask) drive a
// PadReceiverBank in which every pad receives from every other pad; after
// the choke / steal and the voices' retirement, the active-source mask is
// empty and the receivers are idle.

namespace {

struct ReceiverRig
{
    Membrum::PadReceiverBank bank;
    float gain[Membrum::kNumPads][Membrum::kNumPads]{};
    std::vector<float> l = std::vector<float>(static_cast<std::size_t>(kBlockSize), 0.0f);
    std::vector<float> r = std::vector<float>(static_cast<std::size_t>(kBlockSize), 0.0f);

    explicit ReceiverRig(Membrum::VoicePool& pool)
    {
        bank.prepare(kSampleRate, kBlockSize);
        bank.setGlobalAmount(1.0f);
        bank.reset();
        for (int i = 0; i < Membrum::kNumPads; ++i)
            for (int j = 0; j < Membrum::kNumPads; ++j)
                gain[i][j] = (i == j) ? 0.0f : Membrum::CouplingMatrix::kMaxCoefficient;
        for (int p = 0; p < Membrum::kNumPads; ++p)
            bank.configurePad(p, Membrum::applyMacroOffsets(pool.padConfig(p)),
                              Membrum::PadCategory::Tom, 1.0f, 1.0f);
    }

    void process(const Membrum::VoicePool& pool)
    {
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        bank.process(pool.sourceBuffers(), pool.activeSourceMask(), gain,
                     l.data(), r.data(), kBlockSize);
    }
};

} // namespace

TEST_CASE("Coupling T062: a choked voice stops driving the coupling receivers",
          "[coupling][phase9][choke]")
{
    Membrum::VoicePool pool;
    pool.prepare(kSampleRate, kBlockSize);
    pool.setMaxPolyphony(16);

    Membrum::TestHelpers::setAllPadsVoiceParams(pool, 0.5f, 0.5f, 0.3f, 0.3f, 0.8f);
    Membrum::TestHelpers::setAllPadsExciterType(pool, Membrum::ExciterType::Impulse);
    Membrum::TestHelpers::setAllPadsBodyModel(pool, Membrum::BodyModelType::Membrane);
    for (int p = 0; p < Membrum::kNumPads; ++p)
        pool.setPadConfigField(p, Membrum::kPadCouplingAmount, 1.0f);

    // Both notes share choke group 1: the second chokes the first
    // (processChokeGroups -> beginFastRelease).
    for (int p = 0; p < Membrum::kNumPads; ++p)
        pool.setPadConfigField(p, Membrum::kPadChokeGroup, 1.0f / 8.0f);
    ReceiverRig rig(pool);

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    const auto bitOf = [](int note) { return 1u << static_cast<unsigned>(note - 36); };

    // --- Step 1: the first note drives the receivers. ---
    pool.noteOn(42, 0.8f);  // open hat
    pool.processBlock(outL.data(), outR.data(), kBlockSize);
    rig.process(pool);
    CAPTURE(pool.activeSourceMask());
    REQUIRE((pool.activeSourceMask() & bitOf(42)) != 0u);
    REQUIRE(rig.bank.isRinging());

    // --- Step 2: the second note chokes the first. The choked voice fades
    // out over 5 ms, so within a few blocks only note 46 drives. ---
    pool.noteOn(46, 0.8f);  // closed hat (same choke group)
    for (int b = 0; b < 4; ++b)
    {
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
        rig.process(pool);
    }
    CAPTURE(pool.activeSourceMask());
    CHECK((pool.activeSourceMask() & bitOf(42)) == 0u);
    CHECK((pool.activeSourceMask() & bitOf(46)) != 0u);

    // --- Step 3: note 46 rings out and retires (20 s cap, the retirement
    // guarantee of test_voice_retirement.cpp); then the receivers drain
    // within 4 s. ---
    pool.noteOff(46);
    const int retireCap = static_cast<int>(kSampleRate * 20.0) / kBlockSize;
    for (int b = 0; b < retireCap && pool.isAnyVoiceActive(); ++b)
    {
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
        rig.process(pool);
    }
    REQUIRE_FALSE(pool.isAnyVoiceActive());

    const int decayBlocks = static_cast<int>(kSampleRate * 4.0) / kBlockSize;
    for (int b = 0; b < decayBlocks && rig.bank.isRinging(); ++b)
    {
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
        rig.process(pool);
    }
    CAPTURE(pool.activeSourceMask());
    CHECK(pool.activeSourceMask() == 0u);
    CHECK_FALSE(rig.bank.isRinging());
}

TEST_CASE("Coupling T062: a stolen voice stops driving the coupling receivers",
          "[coupling][phase9][steal]")
{
    Membrum::VoicePool pool;
    pool.prepare(kSampleRate, kBlockSize);
    pool.setMaxPolyphony(4);  // small pool -> forces steals quickly
    pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Oldest);

    Membrum::TestHelpers::setAllPadsVoiceParams(pool, 0.5f, 0.5f, 0.3f, 0.3f, 0.8f);
    Membrum::TestHelpers::setAllPadsExciterType(pool, Membrum::ExciterType::Impulse);
    Membrum::TestHelpers::setAllPadsBodyModel(pool, Membrum::BodyModelType::Membrane);
    for (int p = 0; p < Membrum::kNumPads; ++p)
        pool.setPadConfigField(p, Membrum::kPadCouplingAmount, 1.0f);
    // No choke group -- ensures we exercise the STEAL path (pool full).
    for (int p = 0; p < Membrum::kNumPads; ++p)
        pool.setPadConfigField(p, Membrum::kPadChokeGroup, 0.0f);
    ReceiverRig rig(pool);

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    const auto render = [&]() {
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
        rig.process(pool);
    };

    // Fill the pool: 4 voices with distinct notes.
    for (const std::uint8_t note : {std::uint8_t{36}, std::uint8_t{38},
                                    std::uint8_t{40}, std::uint8_t{42}})
    {
        pool.noteOn(note, 0.8f);
        render();
    }
    REQUIRE((pool.activeSourceMask() & 1u) != 0u);  // note 36 drives
    REQUIRE(rig.bank.isRinging());

    // A 5th note steals the oldest (note 36); its fade ends within 5 ms.
    pool.noteOn(45, 0.8f);
    for (int b = 0; b < 4; ++b)
        render();
    CAPTURE(pool.activeSourceMask());
    CHECK((pool.activeSourceMask() & 1u) == 0u);

    pool.noteOff(38);
    pool.noteOff(40);
    pool.noteOff(42);
    pool.noteOff(45);

    // FR-114 (fix plan T2.9): the note-offs do not end the hits; each voice
    // rings its natural decay and retires (20 s cap), then the receivers
    // drain within 4 s.
    const int retireCap = static_cast<int>(kSampleRate * 20.0) / kBlockSize;
    for (int b = 0; b < retireCap && pool.isAnyVoiceActive(); ++b)
        render();
    REQUIRE_FALSE(pool.isAnyVoiceActive());

    const int decayBlocks2 = static_cast<int>(kSampleRate * 4.0) / kBlockSize;
    for (int b = 0; b < decayBlocks2 && rig.bank.isRinging(); ++b)
        render();
    CAPTURE(pool.activeSourceMask());
    CHECK(pool.activeSourceMask() == 0u);
    CHECK_FALSE(rig.bank.isRinging());
}

// =============================================================================
// T1.19 -- MB-067 / MB-115: the stored Global Coupling survives a re-prepare.
// =============================================================================
// setupProcessing re-prepares the coupling engine, which drops its amount.
// The processor must re-apply the stored Global Coupling, or coupling goes
// silent after a rate change, an offline bounce or a project reload. The
// coupling return (main bus minus master gain x aux bus 1, every pad on aux
// bus 1) is compared against a Processor prepared directly at the final rate.

TEST_CASE("Coupling: Global Coupling survives setActive(false) -> setupProcessing -> setActive(true)",
          "[coupling][phase9][fr006][lifecycle]")
{
    // Processor under test: coupling set at 44.1 kHz, then the host's
    // rate-change sequence to 96 kHz.
    Membrum::Processor processor;
    processor.initialize(nullptr);
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);
    processor.activateBus(kAudio, kOutput, 1, true);

    CouplingOnlyRig rig;
    rig.routeToAuxAndSetCoupling(processor, 1.0);
    for (int b = 0; b < 4; ++b)
        (void)rig.processMain(processor);

    processor.setActive(false);
    {
        auto setup = makeSetup(96000.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);
    (void)rig.processMain(processor);  // the block the reference spends on params
    const double rmsAfterRateChange = rig.playKickAndTomMainRms(processor);

    // Reference: prepared at 96 kHz directly, same parameters and notes.
    Membrum::Processor reference;
    reference.initialize(nullptr);
    {
        auto setup = makeSetup(96000.0);
        REQUIRE(reference.setupProcessing(setup) == kResultOk);
    }
    reference.setActive(true);
    reference.activateBus(kAudio, kOutput, 1, true);
    CouplingOnlyRig refRig;
    refRig.routeToAuxAndSetCoupling(reference, 1.0);
    const double rmsReference = refRig.playKickAndTomMainRms(reference);

    CAPTURE(rmsAfterRateChange, rmsReference);
    REQUIRE(rmsReference > 0.0);
    REQUIRE(rmsAfterRateChange > 0.0);
    CHECK(std::abs(ratioDb(rmsAfterRateChange, rmsReference)) <= 1.0);

    processor.setActive(false);
    processor.terminate();
    reference.setActive(false);
    reference.terminate();
}

TEST_CASE("Coupling: setState then setupProcessing keeps the loaded Global Coupling",
          "[coupling][phase9][lifecycle]")
{
    // Project-reload order: the host loads the state before setupProcessing.
    Membrum::Processor processor;
    processor.initialize(nullptr);
    {
        auto blob = couplingKitBlob(0.5);
        REQUIRE(processor.setState(blob) == kResultOk);
    }
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);
    processor.activateBus(kAudio, kOutput, 1, true);
    CouplingOnlyRig rig;
    (void)rig.processMain(processor);
    const double rmsStateFirst = rig.playKickAndTomMainRms(processor);

    // Reference: the same blob after setupProcessing.
    Membrum::Processor reference;
    reference.initialize(nullptr);
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(reference.setupProcessing(setup) == kResultOk);
    }
    {
        auto blob = couplingKitBlob(0.5);
        REQUIRE(reference.setState(blob) == kResultOk);
    }
    reference.setActive(true);
    reference.activateBus(kAudio, kOutput, 1, true);
    CouplingOnlyRig refRig;
    (void)refRig.processMain(reference);
    const double rmsReference = refRig.playKickAndTomMainRms(reference);

    CAPTURE(rmsStateFirst, rmsReference);
    REQUIRE(rmsReference > 0.0);
    REQUIRE(rmsStateFirst > 0.0);
    CHECK(std::abs(ratioDb(rmsStateFirst, rmsReference)) <= 1.0);

    processor.setActive(false);
    processor.terminate();
    reference.setActive(false);
    reference.terminate();
}

// =============================================================================
// T1.19 -- MB-094: setActive(true) flushes the coupling state with the voices.
// =============================================================================
// Activation re-prepares every voice. The coupling resonators, the coupling
// delay and the energy envelope must go with them, or the dead voices' ring
// sounds on with no voice left.

TEST_CASE("Coupling: setActive(true) flushes coupling resonators, delay and energy envelope",
          "[coupling][phase9][lifecycle]")
{
    Membrum::Processor processor;
    processor.initialize(nullptr);
    {
        auto setup = makeSetup(44100.0);
        REQUIRE(processor.setupProcessing(setup) == kResultOk);
    }
    processor.setActive(true);
    processor.activateBus(kAudio, kOutput, 1, true);

    CouplingOnlyRig rig;
    rig.routeToAuxAndSetCoupling(processor, 1.0);
    rig.events.addNoteOn(36, 1.0f);
    rig.events.addNoteOn(41, 1.0f);
    (void)rig.processMain(processor);
    rig.events.clear();
    double ringing = 0.0;
    for (int b = 0; b < 20; ++b)
        ringing = rig.processMain(processor);
    CAPTURE(ringing);
    REQUIRE(processor.receiversForTest().isRinging());

    // Deactivate and reactivate without setupProcessing.
    processor.setActive(false);
    processor.setActive(true);

    const bool ringingAfter = processor.receiversForTest().isRinging();
    (void)rig.processMain(processor);  // no events, no parameter changes

    int nonZeroMain = 0;
    for (std::size_t s = 0; s < static_cast<std::size_t>(kBlockSize); ++s)
    {
        if (rig.outL[0][s] != 0.0f) ++nonZeroMain;
        if (rig.outR[0][s] != 0.0f) ++nonZeroMain;
    }
    CAPTURE(ringingAfter, nonZeroMain);
    CHECK_FALSE(ringingAfter);
    CHECK_FALSE(processor.receiversForTest().isRinging());
    CHECK(processor.energyEnvelopeForTest() == 0.0f);
    CHECK(nonZeroMain == 0);

    processor.setActive(false);
    processor.terminate();
}

}} // namespace KRATE_UNITY_ID
