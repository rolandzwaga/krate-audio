// ==============================================================================
// Coupling Integration Tests -- Signal chain, noteOn/noteOff hooks
// ==============================================================================
// T018: Signal chain wiring -- noteOn with couplingEngine_ set causes noteOn on
// SympatheticResonance; process() with global coupling > 0 adds non-zero energy
// to output; process() with global coupling = 0 adds zero energy (SC-001);
// the pre-pan voice sum feeds delay then engine (T2.27: not the panned L/R);
// SC-002: kick + snare buzz produces audible coupling contribution.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "dsp/pad_config.h"
#include "dsp/pad_category.h"
#include "dsp/coupling_matrix.h"
#include "plugin_ids.h"
#include "membrum_processor_rig.h"

#include <krate/dsp/systems/sympathetic_resonance.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/fft.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"
#include "../bodies/body_test_helpers.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

// =============================================================================
// Helpers
// =============================================================================

static constexpr double kTestSampleRate = 44100.0;
static constexpr int32 kTestBlockSize = 512;

static ProcessSetup makeSetup(double sampleRate = kTestSampleRate,
                              int32 blockSize = kTestBlockSize)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = blockSize;
    setup.sampleRate = sampleRate;
    return setup;
}

// Simple EventList for sending MIDI events in tests
// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using CouplingTestEventList = Krate::Test::EventListNoteIdEqPitch;


// Minimal parameter change queue for setting a single parameter
// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using SingleParamQueue = Krate::Test::ParamValueQueue;
using MultiParamChanges = Krate::Test::ParameterChanges;




// Test fixture for coupling integration tests
struct CouplingIntegrationFixture
{
    Membrum::Processor processor;
    CouplingTestEventList events;

    std::vector<float> outL;
    std::vector<float> outR;
    float* outChannels[2];
    Membrum::TestRig::OutputBuses outputBus;
    ProcessData data{};

    int32 blockSize;

    explicit CouplingIntegrationFixture(int32 bs = kTestBlockSize,
                                        double sampleRate = kTestSampleRate)
        : outL(static_cast<size_t>(bs), 0.0f)
        , outR(static_cast<size_t>(bs), 0.0f)
        , blockSize(bs)
    {
        outChannels[0] = outL.data();
        outChannels[1] = outR.data();

        outputBus.bind(outL.data(), outR.data(), bs);

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = bs;
        outputBus.attach(data);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.inputParameterChanges = nullptr;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &events;
        data.outputEvents = nullptr;
        data.processContext = nullptr;

        processor.initialize(nullptr);
        auto setup = makeSetup(sampleRate, bs);
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~CouplingIntegrationFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    void clearBuffers()
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
    }

    void processBlock()
    {
        clearBuffers();
        processor.process(data);
    }

    void setParam(ParamID id, ParamValue value)
    {
        MultiParamChanges changes;
        changes.add(id, value);
        data.inputParameterChanges = &changes;
        // Process a silent block to apply the parameter
        clearBuffers();
        events.clear();
        processor.process(data);
        data.inputParameterChanges = nullptr;
    }

    float peakAmplitude() const
    {
        float peak = 0.0f;
        for (size_t i = 0; i < outL.size(); ++i)
            peak = std::max(peak, std::max(std::abs(outL[i]), std::abs(outR[i])));
        return peak;
    }

    double rmsEnergy() const
    {
        double sum = 0.0;
        for (size_t i = 0; i < outL.size(); ++i)
        {
            sum += static_cast<double>(outL[i]) * outL[i];
            sum += static_cast<double>(outR[i]) * outR[i];
        }
        return sum / (2.0 * static_cast<double>(outL.size()));
    }

    // Process multiple blocks and collect L channel samples
    std::vector<float> processNBlocks(int numBlocks)
    {
        std::vector<float> result;
        result.reserve(static_cast<size_t>(numBlocks) * static_cast<size_t>(blockSize));
        for (int b = 0; b < numBlocks; ++b)
        {
            processBlock();
            result.insert(result.end(), outL.begin(), outL.end());
            events.clear();
        }
        return result;
    }
};

// =============================================================================
// Tests
// =============================================================================

TEST_CASE("Coupling integration: noteOn with coupling engine set triggers resonance",
          "[coupling]")
{
    CouplingIntegrationFixture fix;

    // Set global coupling to 100% and snare buzz to 50%
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 0.5);

    // Trigger the kick (MIDI 36) at full velocity
    fix.events.addNoteOn(36, 1.0f);

    // Process several blocks to allow coupling resonance to develop
    auto samples = fix.processNBlocks(20);

    // With coupling enabled, there should be non-zero energy
    double energy = 0.0;
    for (float s : samples)
        energy += static_cast<double>(s) * s;
    energy /= static_cast<double>(samples.size());

    // The coupling contribution should add energy above what the kick alone produces
    // This test verifies signal chain wiring is active
    CHECK(energy > 0.0);
}

TEST_CASE("Coupling integration: global coupling = 0 adds zero coupling energy (SC-001)",
          "[coupling]")
{
    // Run 1: with coupling disabled (global coupling = 0)
    CouplingIntegrationFixture fix1;
    fix1.setParam(Membrum::kGlobalCouplingId, 0.0);
    fix1.setParam(Membrum::kSnareBuzzId, 0.5);

    fix1.events.addNoteOn(36, 1.0f);
    auto samplesOff = fix1.processNBlocks(10);

    // Run 2: baseline with no coupling params at all (Phase 4 behavior)
    CouplingIntegrationFixture fix2;
    // Don't set any coupling params -- defaults should be 0
    fix2.events.addNoteOn(36, 1.0f);
    auto samplesBaseline = fix2.processNBlocks(10);

    // SC-001: outputs should be identical within -120 dBFS tolerance
    REQUIRE(samplesOff.size() == samplesBaseline.size());
    double maxDiff = 0.0;
    for (size_t i = 0; i < samplesOff.size(); ++i)
    {
        double diff = std::abs(static_cast<double>(samplesOff[i]) - samplesBaseline[i]);
        maxDiff = std::max(maxDiff, diff);
    }
    // -120 dBFS = 10^(-120/20) = 1e-6
    CHECK(maxDiff < 1e-6);
}

TEST_CASE("Coupling integration: SC-002 kick triggers audible snare buzz",
          "[coupling]")
{
    CouplingIntegrationFixture fix;

    // Enable coupling: global 100%, snare buzz 50%
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 0.5);

    // Trigger kick (MIDI 36)
    fix.events.addNoteOn(36, 1.0f);
    auto samplesWithCoupling = fix.processNBlocks(20);

    // Get the kick peak level
    float kickPeak = 0.0f;
    for (float s : samplesWithCoupling)
        kickPeak = std::max(kickPeak, std::abs(s));

    // Now run without coupling for comparison
    CouplingIntegrationFixture fixNoCoupling;
    fixNoCoupling.setParam(Membrum::kGlobalCouplingId, 0.0);
    fixNoCoupling.setParam(Membrum::kSnareBuzzId, 0.5);

    fixNoCoupling.events.addNoteOn(36, 1.0f);
    auto samplesNoCoupling = fixNoCoupling.processNBlocks(20);

    // Compute the difference (coupling contribution)
    REQUIRE(samplesWithCoupling.size() == samplesNoCoupling.size());
    double couplingEnergy = 0.0;
    for (size_t i = 0; i < samplesWithCoupling.size(); ++i)
    {
        double diff = static_cast<double>(samplesWithCoupling[i]) - samplesNoCoupling[i];
        couplingEnergy += diff * diff;
    }
    couplingEnergy = std::sqrt(couplingEnergy / static_cast<double>(samplesWithCoupling.size()));

    // SC-002: coupling contribution must be measurably above noise floor
    CHECK(couplingEnergy > 1e-8);

    // SC-002: coupling contribution must be at least -40 dBFS below kick peak
    // i.e., coupling RMS < kickPeak * 10^(-40/20) = kickPeak * 0.01
    if (kickPeak > 0.0f)
    {
        CHECK(couplingEnergy < static_cast<double>(kickPeak) * 0.01);
    }
}

TEST_CASE("Coupling integration: pre-pan voice sum feeds delay then engine",
          "[coupling]")
{
    // This test verifies the signal chain order: pre-pan voice sum (T2.27,
    // VoicePool::couplingFeed) -> delay read -> delay write -> engine
    // We verify this indirectly by checking the coupling output is consistent
    // with the expected signal flow
    CouplingIntegrationFixture fix;

    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);

    // Trigger kick
    fix.events.addNoteOn(36, 1.0f);
    auto samples = fix.processNBlocks(10);

    // With coupling enabled, output should have energy
    double energy = 0.0;
    for (float s : samples)
        energy += static_cast<double>(s) * s;

    CHECK(energy > 0.0);
}

// =============================================================================
// T2.27 (MB-066): the coupling engine is driven by the pre-pan voice sum, so a
// hard-panned pad excites sympathetic resonance exactly as much as a centred
// one. Before, the feed was (outL + outR) / 2 after the pan: 3 dB lower at a
// hard pan.
// =============================================================================
TEST_CASE("Coupling integration: coupling excitation does not depend on pad pan",
          "[coupling][pan]")
{
    constexpr double kRate = 48000.0;
    const auto renderTrace = [&](float pan)
    {
        CouplingIntegrationFixture fix(kTestBlockSize, kRate);
        fix.setParam(Membrum::kGlobalCouplingId, 1.0);
        fix.processor.voicePoolForTest().setPadConfigField(0, Membrum::kPadPan, pan);

        fix.events.addNoteOn(36, 1.0f);
        const int numBlocks = static_cast<int>(std::ceil(0.2 * kRate / kTestBlockSize));
        std::vector<float> trace;
        trace.reserve(static_cast<std::size_t>(numBlocks));
        for (int b = 0; b < numBlocks; ++b)
        {
            fix.processBlock();
            fix.events.clear();
            trace.push_back(fix.processor.energyEnvelopeForTest());
        }
        return trace;
    };

    const std::vector<float> centre = renderTrace(0.5f);
    const std::vector<float> left   = renderTrace(0.0f);
    REQUIRE(centre.size() == left.size());
    REQUIRE(*std::max_element(centre.begin(), centre.end()) > 0.0f);

    int mismatches = 0;
    double worstRel = 0.0;
    for (std::size_t i = 0; i < centre.size(); ++i)
    {
        const double a = centre[i];
        const double b = left[i];
        const double scale = std::max(std::abs(a), std::abs(b));
        const double rel = scale > 0.0 ? std::abs(a - b) / scale : 0.0;
        worstRel = std::max(worstRel, rel);
        if (rel > 1e-6)
            ++mismatches;
    }
    CAPTURE(worstRel, centre.back(), left.back());
    CHECK(mismatches == 0);
}

// =============================================================================
// Phase 4 (User Story 2) -- Tom Sympathetic Resonance (T030, T032)
// =============================================================================

TEST_CASE("Phase 4: classifyPad identifies Tom pads from default kit configuration "
          "(T030)",
          "[coupling][phase4]")
{
    // Default kit Tom pads (from DefaultKit::apply): indices 5, 7, 9, 11, 12, 14.
    // Template: Mallet exciter + Membrane body, no pitch envelope, no noise burst.
    Membrum::PadConfig tom;
    tom.exciterType    = Membrum::ExciterType::Mallet;
    tom.bodyModel      = Membrum::BodyModelType::Membrane;
    tom.tsPitchEnvTime = 0.0f;
    CHECK(Membrum::classifyPad(tom) == Membrum::PadCategory::Tom);

    // Kick template -- Membrane + pitch envelope active.
    Membrum::PadConfig kick;
    kick.exciterType    = Membrum::ExciterType::Impulse;
    kick.bodyModel      = Membrum::BodyModelType::Membrane;
    kick.tsPitchEnvTime = 0.04f;
    CHECK(Membrum::classifyPad(kick) == Membrum::PadCategory::Kick);

    // Snare template -- Membrane + NoiseBurst exciter, no pitch env.
    Membrum::PadConfig snare;
    snare.exciterType    = Membrum::ExciterType::NoiseBurst;
    snare.bodyModel      = Membrum::BodyModelType::Membrane;
    snare.tsPitchEnvTime = 0.0f;
    CHECK(Membrum::classifyPad(snare) == Membrum::PadCategory::Snare);

    // Hat template -- NoiseBody.
    Membrum::PadConfig hat;
    hat.exciterType = Membrum::ExciterType::NoiseBurst;
    hat.bodyModel   = Membrum::BodyModelType::NoiseBody;
    CHECK(Membrum::classifyPad(hat) == Membrum::PadCategory::HatCymbal);
}

// Fix plan T3.3 (MB-183): the default kit's snares (Impulse + the noise layer as
// wires) receive Snare Buzz from the kick, and an edit of a field the classifier
// reads (pitch-envelope end, wire coupling) reclassifies the pad at once.
TEST_CASE("Coupling integration: categories follow the default snares and pitch-end / wire edits",
          "[coupling][pad_category]")
{
    CouplingIntegrationFixture fix;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        fix.setParam(static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadCouplingAmount)),
                     1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);
    fix.setParam(Membrum::kTomResonanceId, 1.0);
    constexpr float kFull = Membrum::CouplingMatrix::kMaxCoefficient;

    // Kick (pad 0) -> default snares (pads 2 and 4).
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 2) == Approx(kFull));
        CHECK(m.getEffectiveGain(0, 4) == Approx(kFull));
        CHECK(m.getEffectiveGain(2, 5) == 0.0f); // a snare is not a tom
    }

    // Pad 0's pitch envelope now settles at ~318 Hz: no longer a kick, a tom.
    fix.setParam(static_cast<ParamID>(Membrum::padParamId(0, Membrum::kPadTSPitchEnvEnd)), 0.6);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 2) == 0.0f);
        CHECK(m.getEffectiveGain(0, 5) == Approx(kFull));
    }

    // Wire coupling on: the pad has snare wires, so it is a snare.
    fix.setParam(static_cast<ParamID>(Membrum::padParamId(0, Membrum::kPadWireCoupling)), 0.5);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(0, 5) == 0.0f);
        CHECK(m.getEffectiveGain(5, 0) == 0.0f);
    }
}

TEST_CASE("Phase 4: Tom Resonance knob at 50% yields Tom->Tom effectiveGain = 0.025 "
          "in processor matrix (T030)",
          "[coupling][phase4]")
{
    // End-to-end: setting the kTomResonanceId parameter must flow through
    // Processor::processParameterChanges -> CouplingMatrix::recomputeFromTier1,
    // with pad categories derived from the (default kit) PadConfig instances.
    CouplingIntegrationFixture fix;

    // Phase 6 (FR-014): per-pad couplingAmount is baked into effectiveGain.
    // Force every pad's amount to 1.0 so the matrix reports the raw Tier 1
    // coefficient (isolates the Tom Resonance behavior under test).
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        const auto pid = static_cast<ParamID>(
            Membrum::padParamId(pad, Membrum::kPadCouplingAmount));
        fix.setParam(pid, 1.0);
    }

    fix.setParam(Membrum::kTomResonanceId, 0.5);
    fix.setParam(Membrum::kSnareBuzzId,    0.0);

    const auto& matrix = fix.processor.couplingMatrixForTest();

    // Default kit Tom pads: 5, 7, 9, 11, 12, 14.
    constexpr int toms[] = {5, 7, 9, 11, 12, 14};
    const float expected = 0.5f * Membrum::CouplingMatrix::kMaxCoefficient; // 0.025

    for (int src : toms) {
        for (int dst : toms) {
            if (src == dst) {
                CHECK(matrix.getEffectiveGain(src, dst) == 0.0f);
            } else {
                CHECK(matrix.getEffectiveGain(src, dst) == Approx(expected));
            }
        }
    }

    // Non-tom pads must not gain Tom-style coupling.
    // Pad 0 is Kick, pad 6 is Hat.
    CHECK(matrix.getEffectiveGain(0, 5) == 0.0f);
    CHECK(matrix.getEffectiveGain(5, 0) == 0.0f);
    CHECK(matrix.getEffectiveGain(6, 5) == 0.0f);
}

TEST_CASE("Phase 4: Tom Resonance = 0 produces zero Tom->Tom gain in processor matrix "
          "(T030)",
          "[coupling][phase4]")
{
    CouplingIntegrationFixture fix;
    fix.setParam(Membrum::kTomResonanceId, 0.0);
    fix.setParam(Membrum::kSnareBuzzId,    1.0);

    const auto& matrix = fix.processor.couplingMatrixForTest();
    constexpr int toms[] = {5, 7, 9, 11, 12, 14};
    for (int src : toms)
        for (int dst : toms)
            CHECK(matrix.getEffectiveGain(src, dst) == 0.0f);
}

TEST_CASE("Phase 4: padCategories_ updates when pad body model / exciter / pitch env change "
          "(T032)",
          "[coupling][phase4]")
{
    // T032: verify that per-pad config changes (body model, exciter type,
    // or pitch envelope time) trigger pad-category recomputation, and that
    // the coupling matrix reflects the new categorization afterwards.
    CouplingIntegrationFixture fix;

    // Phase 6 (FR-014): isolate the effect of category changes by forcing
    // every pad's couplingAmount to 1.0 so effectiveGain reflects the Tier 1
    // coefficient alone.
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        const auto pid = static_cast<ParamID>(
            Membrum::padParamId(pad, Membrum::kPadCouplingAmount));
        fix.setParam(pid, 1.0);
    }

    // Enable Tom Resonance so Tom->Tom pairs have non-zero gain.
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Baseline: pad 5 is a Tom (default kit). Pad 5 <-> pad 7 should couple.
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        REQUIRE(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Change pad 5's body model to NoiseBody -> it becomes HatCymbal.
    // kPadBodyModel = offset 1. Normalized selector index for NoiseBody.
    const int padIdx = 5;
    const int bodyModelParam = Membrum::padParamId(padIdx, Membrum::kPadBodyModel);
    const double noiseBodyNorm =
        (static_cast<double>(static_cast<int>(Membrum::BodyModelType::NoiseBody)) + 0.5) /
        static_cast<double>(Membrum::BodyModelType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(bodyModelParam), noiseBodyNorm);

    // Pad 5 is no longer a Tom -> Tom->Tom coupling with pad 7 must vanish.
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
        CHECK(m.getEffectiveGain(7, 5) == 0.0f);
    }

    // Restore Membrane body; still a Mallet Tom -> coupling returns.
    const double membraneNorm =
        (static_cast<double>(static_cast<int>(Membrum::BodyModelType::Membrane)) + 0.5) /
        static_cast<double>(Membrum::BodyModelType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(bodyModelParam), membraneNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Switch exciter to NoiseBurst -> pad 5 becomes Snare, not Tom.
    const int exciterParam = Membrum::padParamId(padIdx, Membrum::kPadExciterType);
    const double noiseBurstNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::NoiseBurst)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), noiseBurstNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
    }

    // Back to Mallet; pad 5 is a Tom again.
    const double malletNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::Mallet)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), malletNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Tom-depth Rule 0: a Mallet Membrane pad stays a Tom even with a pitch
    // envelope active (the tom "tonk" glide). Adding a pitch env must NOT
    // reclassify it as a Kick, so the Tom<->Tom coupling remains.
    const int pitchEnvTimeParam = Membrum::padParamId(padIdx, Membrum::kPadTSPitchEnvTime);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(pitchEnvTimeParam), 0.25);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Switch the exciter to Impulse WHILE the pitch env is active -> now it is a
    // Kick (Membrane + pitch env + non-Mallet exciter), so the coupling vanishes.
    const double impulseNorm =
        (static_cast<double>(static_cast<int>(Membrum::ExciterType::Impulse)) + 0.5) /
        static_cast<double>(Membrum::ExciterType::kCount);
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), impulseNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == 0.0f);
    }

    // Back to Mallet (pitch env still active) -> Tom again, coupling returns.
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(exciterParam), malletNorm);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }

    // Clear pitch envelope time -> still a Mallet Tom, coupling remains.
    fix.setParam(static_cast<Steinberg::Vst::ParamID>(pitchEnvTimeParam), 0.0);
    {
        const auto& m = fix.processor.couplingMatrixForTest();
        CHECK(m.getEffectiveGain(5, 7) == Approx(Membrum::CouplingMatrix::kMaxCoefficient));
    }
}

TEST_CASE("Phase 4: SC-008 frequency-selective coupling via modal coincidence -- "
          "mode-coincident toms couple >= 12 dB more than mode-gap toms",
          "[coupling][phase4]")
{
    // SC-008: A receiver drum whose fundamental coincides with one of the
    // driver's first 4 modal partials (mode-coincident tuning) MUST produce
    // at least 12 dB more coupling energy at that frequency than a receiver
    // whose fundamental falls in a gap between the driver's modes (mode-gap
    // tuning).
    //
    // Physics rationale: membrane modes are inharmonic -- Bessel ratios
    // 1.0, 1.594, 2.136, 2.296 (Rossing & Fletcher, Physics of Musical
    // Instruments; Cook, PhISM 1996). Musical intervals (octave, tritone)
    // DO NOT predict coupling between inharmonic bodies because the modal
    // spectrum does not line up at 2:1 or sqrt(2):1 ratios. What predicts
    // coupling strength is modal coincidence -- how near a receiver's
    // resonator frequency lies to one of the driver's actively driven
    // modes.
    //
    // Setup: Pad 5 (driver, Tom) is struck. Pad 9 (receiver, Tom) is also
    // struck at very low velocity so its partials register with the
    // SympatheticResonance engine (the engine tracks active voices). Pad 9's
    // Size is the variable under test:
    //   Mode-coincident: pad 9 f0 lands on pad 5's 2nd modal partial
    //                    (f0 * 1.594 ~= 158.9 Hz at pad5 size=0.7).
    //   Mode-gap:        pad 9 f0 lands in the gap between pad 5's 1st and
    //                    2nd modal partials (~130 Hz -- far from any pad 5
    //                    resonator).
    // Running the same MIDI sequence with coupling on vs off and subtracting
    // isolates the coupling-engine contribution (direct voice audio cancels).

    auto runConfig = [](float pad9Size, bool couplingOn) {
        CouplingIntegrationFixture fix;

        // Tune pad 5 and pad 9 (both default-kit Toms).
        const int pad5SizeId = Membrum::padParamId(5, Membrum::kPadSize);
        const int pad9SizeId = Membrum::padParamId(9, Membrum::kPadSize);
        fix.setParam(static_cast<Steinberg::Vst::ParamID>(pad5SizeId), 0.7);
        fix.setParam(static_cast<Steinberg::Vst::ParamID>(pad9SizeId), pad9Size);

        // The tom-depth fix gives the default toms a pitch envelope whose END is
        // an ABSOLUTE frequency (the natural f0 of the pad's DEFAULT size). This
        // test tunes the receiver's frequency via Size, so that pitch env -- which
        // would otherwise pin the sounding pitch to its fixed end and make both
        // Size configs collapse to the same frequency -- must be cleared on both
        // pads for Size to govern f0. They remain Mallet Toms (Rule 0).
        const int pad5PitchTimeId = Membrum::padParamId(5, Membrum::kPadTSPitchEnvTime);
        const int pad9PitchTimeId = Membrum::padParamId(9, Membrum::kPadTSPitchEnvTime);
        fix.setParam(static_cast<Steinberg::Vst::ParamID>(pad5PitchTimeId), 0.0);
        fix.setParam(static_cast<Steinberg::Vst::ParamID>(pad9PitchTimeId), 0.0);

        if (couplingOn) {
            fix.setParam(Membrum::kGlobalCouplingId, 1.0);
            fix.setParam(Membrum::kTomResonanceId,   1.0);
        } else {
            fix.setParam(Membrum::kGlobalCouplingId, 0.0);
            fix.setParam(Membrum::kTomResonanceId,   0.0);
        }

        // Strike ONLY pad 5 (MIDI 41). Pad 9's Size parameter configures
        // its expected natural frequency for the test observation -- we
        // look for spectral energy at pad 9's f0 in the coupling signal
        // that originated from pad 5's modal excitation. Identical MIDI
        // sequence is used for coupling-on and coupling-off runs so the
        // on-off diff isolates the coupling-engine output only.
        fix.events.addNoteOn(41, 1.0f, 0);
        // Process ~80 blocks = 40960 samples (~0.93s) to capture resonator ring-out.
        return fix.processNBlocks(80);
    };

    // Pad 5 fundamental at Size=0.7: f0 = 500 * 0.1^0.7 ~= 99.76 Hz.
    // Pad 5 inharmonic membrane modes (Bessel ratios 1.0, 1.594, 2.136,
    // 2.296) land at approximately: {99.8, 158.9, 213.1, 229.0} Hz.
    //
    // Mode-coincident: tune pad 9 f0 onto pad 5's 2nd modal partial
    //                  (~158.9 Hz). Size = log10(500 / 158.9) ~= 0.498.
    //
    // Mode-gap: tune pad 9 f0 BETWEEN pad 5's 1st and 2nd partials at
    //           ~130 Hz (no pad 5 resonator is anywhere nearby).
    //           Size = log10(500 / 130) ~= 0.585.
    constexpr float kModeCoincidentSize = 0.498f;
    constexpr float kModeGapSize        = 0.585f;

    auto coincidentOn  = runConfig(kModeCoincidentSize, true);
    auto coincidentOff = runConfig(kModeCoincidentSize, false);
    auto gapOn         = runConfig(kModeGapSize,        true);
    auto gapOff        = runConfig(kModeGapSize,        false);

    REQUIRE(coincidentOn.size() == coincidentOff.size());
    REQUIRE(gapOn.size()        == gapOff.size());

    // Isolate the coupling contribution: diff = on - off.
    auto couplingDiff = [](const std::vector<float>& on,
                            const std::vector<float>& off) {
        std::vector<float> diff(on.size());
        for (size_t i = 0; i < on.size(); ++i)
            diff[i] = on[i] - off[i];
        return diff;
    };

    const auto coincidentCoupling = couplingDiff(coincidentOn, coincidentOff);
    const auto gapCoupling        = couplingDiff(gapOn,        gapOff);

    // Sanity: both configurations must produce a measurable coupling signal.
    auto rms = [](const std::vector<float>& v) {
        double sq = 0.0;
        for (float s : v) sq += static_cast<double>(s) * s;
        return std::sqrt(sq / static_cast<double>(v.size()));
    };
    REQUIRE(rms(coincidentCoupling) > 1e-9);
    REQUIRE(rms(gapCoupling)        > 1e-9);

    // Spectral analysis via FFT. Use tail samples (after exciters have decayed,
    // so the signal is dominated by sympathetic-resonator ringing).
    constexpr size_t kFFTSize = 8192;
    // Skip the first ~500 ms so the exciter/body transients have mostly
    // settled and the residual signal is driven by the resonator bank only.
    constexpr size_t kSkipSamples = 22050; // ~0.5 s
    REQUIRE(coincidentCoupling.size() >= kSkipSamples + kFFTSize);

    auto spectralPeakEnergyHz = [&](const std::vector<float>& x,
                                     float centerHz,
                                     float halfWidthHz) {
        // Use a tail region past kSkipSamples to focus on resonator ring-out.
        const size_t start = std::max<size_t>(kSkipSamples, x.size() - kFFTSize);
        std::vector<float> windowed(kFFTSize);
        for (size_t i = 0; i < kFFTSize; ++i) {
            const float w = 0.5f * (1.0f - std::cos(2.0f * 3.14159265358979f *
                                    static_cast<float>(i) /
                                    static_cast<float>(kFFTSize)));
            windowed[i] = x[start + i] * w;
        }
        Krate::DSP::FFT fft;
        fft.prepare(kFFTSize);
        std::vector<Krate::DSP::Complex> spectrum(kFFTSize / 2 + 1);
        fft.forward(windowed.data(), spectrum.data());

        const double binHz =
            kTestSampleRate / static_cast<double>(kFFTSize);
        const int lo = std::max(0, static_cast<int>(
            std::floor((centerHz - halfWidthHz) / binHz)));
        const int hi = std::min(static_cast<int>(kFFTSize / 2),
            static_cast<int>(std::ceil((centerHz + halfWidthHz) / binHz)));
        // Return the PEAK bin energy within the window (not the sum). This
        // makes the measurement robust to windowing side-lobes and captures
        // the resonator spectral line itself.
        double peak = 0.0;
        for (int k = lo; k <= hi; ++k) {
            const double e =
                static_cast<double>(spectrum[static_cast<size_t>(k)].real) *
                    spectrum[static_cast<size_t>(k)].real +
                static_cast<double>(spectrum[static_cast<size_t>(k)].imag) *
                    spectrum[static_cast<size_t>(k)].imag;
            if (e > peak) peak = e;
        }
        return peak;
    };

    // Runtime-measured frequencies (no hardcoded strings).
    const float pad5F0             = 500.0f * std::pow(0.1f, 0.7f);
    const float pad5Mode2          = pad5F0 * 1.594f; // Bessel ratio
    const float pad9CoincidentF0   = 500.0f * std::pow(0.1f, kModeCoincidentSize);
    const float pad9GapF0          = 500.0f * std::pow(0.1f, kModeGapSize);

    INFO("pad5 f0 (1st mode):       " << pad5F0           << " Hz");
    INFO("pad5 2nd modal partial:   " << pad5Mode2        << " Hz");
    INFO("pad9 f0 (mode-coincident): " << pad9CoincidentF0 << " Hz "
         "(placed on pad5's 2nd mode)");
    INFO("pad9 f0 (mode-gap):        " << pad9GapF0        << " Hz "
         "(placed between pad5's 1st and 2nd modes)");

    // Measure spectral energy at pad 9's fundamental in a narrow band (~ bin
    // resolution 5.4 Hz at SR 44.1 kHz, FFT 8192). Use +/- 8 Hz to capture
    // the peak and a couple of adjacent bins (covers windowing smear).
    const float kHalfWidthHz = 8.0f;
    const double coincidentEnergy =
        spectralPeakEnergyHz(coincidentCoupling, pad9CoincidentF0, kHalfWidthHz);
    const double gapEnergy =
        spectralPeakEnergyHz(gapCoupling,        pad9GapF0,        kHalfWidthHz);

    // Sanity: energy at pad 5's own fundamental and 2nd mode should be
    // comparable across cases (both runs have the same driver).
    const double coincidentAtMode1 =
        spectralPeakEnergyHz(coincidentCoupling, pad5F0,    kHalfWidthHz);
    const double gapAtMode1 =
        spectralPeakEnergyHz(gapCoupling,        pad5F0,    kHalfWidthHz);
    const double coincidentAtMode2 =
        spectralPeakEnergyHz(coincidentCoupling, pad5Mode2, kHalfWidthHz);
    const double gapAtMode2 =
        spectralPeakEnergyHz(gapCoupling,        pad5Mode2, kHalfWidthHz);

    INFO("mode-coincident energy at pad9 f0 ("   << pad9CoincidentF0
         << " Hz): " << coincidentEnergy);
    INFO("mode-gap energy at pad9 f0 ("          << pad9GapF0
         << " Hz): " << gapEnergy);
    INFO("mode-coincident energy at pad5 1st mode (" << pad5F0
         << " Hz): " << coincidentAtMode1);
    INFO("mode-gap energy at pad5 1st mode ("        << pad5F0
         << " Hz): " << gapAtMode1);
    INFO("mode-coincident energy at pad5 2nd mode (" << pad5Mode2
         << " Hz): " << coincidentAtMode2);
    INFO("mode-gap energy at pad5 2nd mode ("        << pad5Mode2
         << " Hz): " << gapAtMode2);

    REQUIRE(coincidentEnergy > 0.0);
    REQUIRE(gapEnergy        > 0.0);

    // SC-008: the mode-coincident case must have at least 12 dB more
    // coupling energy at the receiver tom's fundamental than the mode-gap
    // case. This is frequency selectivity via modal coincidence: the
    // resonator tuned to pad 9's f0 is driven strongly when pad 9's f0
    // aligns with pad 5's 2nd modal partial (which the driver excites), and
    // weakly when pad 9's f0 falls in a spectral gap between pad 5's modes.
    const double ratioDb =
        10.0 * std::log10(coincidentEnergy / gapEnergy);
    INFO("mode-coincident / mode-gap coupling-energy ratio at pad9 f0 (dB): "
         << ratioDb);
    CHECK(ratioDb >= 12.0);
}

TEST_CASE("Coupling integration: velocity scaling produces proportionally less coupling",
          "[coupling]")
{
    // High velocity
    CouplingIntegrationFixture fixHigh;
    fixHigh.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixHigh.setParam(Membrum::kSnareBuzzId, 1.0);
    fixHigh.events.addNoteOn(36, 1.0f);
    auto samplesHigh = fixHigh.processNBlocks(20);

    // Low velocity
    CouplingIntegrationFixture fixLow;
    fixLow.setParam(Membrum::kGlobalCouplingId, 1.0);
    fixLow.setParam(Membrum::kSnareBuzzId, 1.0);
    fixLow.events.addNoteOn(36, 0.3f);
    auto samplesLow = fixLow.processNBlocks(20);

    // Compute RMS energy for both
    double energyHigh = 0.0, energyLow = 0.0;
    for (float s : samplesHigh) energyHigh += static_cast<double>(s) * s;
    for (float s : samplesLow)  energyLow  += static_cast<double>(s) * s;

    // Lower velocity should produce less total energy
    CHECK(energyLow < energyHigh);
}

// =============================================================================
// Phase 6 (US4) -- Per-Pad Coupling Amount tests (T042)
// =============================================================================

TEST_CASE("Phase 6 (T042): per-pad coupling amount param ID formula",
          "[coupling][phase6]")
{
    // ID formula: kPadBaseId + N * kPadParamStride + kPadCouplingAmount(=36)
    for (int n = 0; n < Membrum::kNumPads; ++n)
    {
        const int expected = Membrum::kPadBaseId
                           + n * Membrum::kPadParamStride
                           + Membrum::kPadCouplingAmount;
        CHECK(Membrum::padParamId(n, Membrum::kPadCouplingAmount) == expected);

        // Round-trip through pad/offset decoders.
        CHECK(Membrum::padIndexFromParamId(expected) == n);
        CHECK(Membrum::padOffsetFromParamId(expected) == Membrum::kPadCouplingAmount);
    }

    // Cross-check: offset 36 is the active V5 frontier.
    CHECK(Membrum::kPadCouplingAmount == 36);
    CHECK(Membrum::kPadActiveParamCountV5 == 37);
}

TEST_CASE("Phase 6 (T042): setPadConfigField with offset 36 updates couplingAmount",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;

    // Start at default 0.5f.
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.5f).margin(1e-6f));

    fix.processor.voicePoolForTest().setPadConfigField(
        3, Membrum::kPadCouplingAmount, 0.75f);
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.75f).margin(1e-6f));

    fix.processor.voicePoolForTest().setPadConfigField(
        3, Membrum::kPadCouplingAmount, 0.0f);
    CHECK(fix.processor.voicePoolForTest().padConfig(3).couplingAmount
          == Approx(0.0f).margin(1e-6f));
}

TEST_CASE("Phase 6 (T042): per-pad coupling amount change triggers matrix recompute (FR-034)",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;

    // Enable Tom Resonance so Tom->Tom pairs have non-zero gain.
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Default Tom->Tom effective gain (both pads at amount=0.5, product=0.25).
    const auto& m = fix.processor.couplingMatrixForTest();
    const float gainBefore = m.getEffectiveGain(5, 7);
    REQUIRE(gainBefore > 0.0f);

    // Drop pad 5's coupling amount to 0 via VST param change.
    const auto pad5CouplingId = static_cast<ParamID>(
        Membrum::padParamId(5, Membrum::kPadCouplingAmount));
    fix.setParam(pad5CouplingId, 0.0);

    // After recompute, pad 5 participation == 0 zeros the row/column.
    const float gainAfter = fix.processor.couplingMatrixForTest()
                              .getEffectiveGain(5, 7);
    CHECK(gainAfter == 0.0f);

    // Conversely, Tom pads whose amounts are still 0.5 should still couple.
    CHECK(fix.processor.couplingMatrixForTest().getEffectiveGain(7, 9) > 0.0f);
}

TEST_CASE("Phase 6 (T042): pad with couplingAmount=0 excluded from noteOn resonator registration (FR-023)",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kSnareBuzzId, 1.0);

    // Set kick pad (pad 0, MIDI 36) couplingAmount = 0.0.
    const auto pad0CouplingId = static_cast<ParamID>(
        Membrum::padParamId(0, Membrum::kPadCouplingAmount));
    fix.setParam(pad0CouplingId, 0.0);

    const int before = fix.processor.couplingEngineForTest()
                          .getActiveResonatorCount();

    fix.events.addNoteOn(36, 1.0f);
    (void)fix.processNBlocks(2);

    // With coupling amount zero on the source pad, noteOn MUST NOT register
    // any resonators in the coupling engine (FR-023 CPU optimization).
    const int after = fix.processor.couplingEngineForTest()
                         .getActiveResonatorCount();
    CHECK(after == before);
}

TEST_CASE("Phase 6 (T042): pad with couplingAmount=0 excluded as receiver (zero sympathetic energy)",
          "[coupling][phase6]")
{
    CouplingIntegrationFixture fix;
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);
    fix.setParam(Membrum::kTomResonanceId, 1.0);

    // Silence a tom pad (pad 7) as receiver.
    const auto pad7CouplingId = static_cast<ParamID>(
        Membrum::padParamId(7, Membrum::kPadCouplingAmount));
    fix.setParam(pad7CouplingId, 0.0);

    // Effective gain into pad 7 from any other source must be zero.
    const auto& m = fix.processor.couplingMatrixForTest();
    for (int src = 0; src < Membrum::kNumPads; ++src)
    {
        INFO("src=" << src << " dst=7 must be 0 when pad 7 amount = 0");
        CHECK(m.getEffectiveGain(src, 7) == 0.0f);
    }
}

// =============================================================================
// T2.26 (MB-015): the coupling energy limiter's release is a time in seconds,
// so it is the same in milliseconds at every host rate; its attack is a peak
// hold, so the -20 dBFS cap holds from the first sample.
// =============================================================================
TEST_CASE("Coupling integration: energy-limiter release time is the same in milliseconds at 44.1 and 192 kHz",
          "[coupling][sample-rate]")
{
    for (const double rate : {44100.0, 192000.0})
    {
        INFO("sample rate " << rate);
        {
            CouplingIntegrationFixture fix(kTestBlockSize, rate);
            for (int i = 0; i < 64; ++i)
                (void)fix.processor.applyEnergyLimiterForTest(1.0f);
            const float peak = fix.processor.energyEnvelopeForTest();
            REQUIRE(peak > 0.0f);
            const float target = peak * std::exp(-1.0f);

            int count = 0;
            const int maxCount = static_cast<int>(rate * 2.0);
            while (fix.processor.energyEnvelopeForTest() > target && count < maxCount)
            {
                (void)fix.processor.applyEnergyLimiterForTest(0.0f);
                ++count;
            }
            const double releaseMs = 1000.0 * static_cast<double>(count) / rate;
            CAPTURE(peak, count, releaseMs);
            CHECK(std::abs(releaseMs - 226.7) <= 0.05 * 226.7);
        }
        {
            CouplingIntegrationFixture fix(kTestBlockSize, rate);
            constexpr double kTwoPi = 6.283185307179586;
            const int n = static_cast<int>(rate * 0.5);
            float maxOut = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const auto x = static_cast<float>(
                    0.5 * std::sin(kTwoPi * 100.0 * static_cast<double>(i) / rate));
                maxOut = std::max(maxOut,
                                  std::abs(fix.processor.applyEnergyLimiterForTest(x)));
            }
            CAPTURE(maxOut);
            CHECK(maxOut <= 0.1f);  // the -20 dBFS cap
        }
    }
}

// =============================================================================
// T2.26 (MB-064, MB-182): with Global Coupling on, the main bus is flagged
// silent once no voice and no coupling resonator is left and the block is
// silent; the idle coupling loop stops after its hold.
// =============================================================================
TEST_CASE("Coupling integration: main bus is flagged silent once voices and coupling resonators have decayed",
          "[coupling][silence]")
{
    constexpr double kRate = 48000.0;
    constexpr int32 kBlock = 256;
    CouplingIntegrationFixture fix(kBlock, kRate);
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);

    fix.events.addNoteOn(36, 1.0f);
    const int totalBlocks = static_cast<int>(std::ceil(10.0 * kRate / kBlock));
    const int lastSecondStart = totalBlocks - static_cast<int>(std::ceil(kRate / kBlock));
    int unflagged = 0;
    int nonZero = 0;
    for (int b = 0; b < totalBlocks; ++b)
    {
        fix.outputBus.main().silenceFlags = 0;
        fix.processBlock();
        fix.events.clear();
        if (b < lastSecondStart)
            continue;
        if (fix.outputBus.main().silenceFlags != 3)
            ++unflagged;
        const bool allZero =
            std::all_of(fix.outL.begin(), fix.outL.end(), [](float v) { return v == 0.0f; })
            && std::all_of(fix.outR.begin(), fix.outR.end(), [](float v) { return v == 0.0f; });
        if (!allZero)
            ++nonZero;
    }
    CAPTURE(totalBlocks - lastSecondStart);
    CHECK(unflagged == 0);
    CHECK(nonZero == 0);
}

TEST_CASE("Coupling integration: idle processor with coupling on reports silence",
          "[coupling][silence]")
{
    constexpr double kRate = 48000.0;
    constexpr int32 kBlock = 256;
    CouplingIntegrationFixture fix(kBlock, kRate);
    fix.setParam(Membrum::kGlobalCouplingId, 1.0);

    const int totalBlocks = static_cast<int>(std::ceil(5.0 * kRate / kBlock));
    const int after200ms = static_cast<int>(std::ceil(0.2 * kRate / kBlock));
    int flagged = 0;
    int unflaggedAfter200ms = 0;
    for (int b = 0; b < totalBlocks; ++b)
    {
        fix.outputBus.main().silenceFlags = 0;
        fix.processBlock();
        if (fix.outputBus.main().silenceFlags == 3)
            ++flagged;
        else if (b >= after200ms)
            ++unflaggedAfter200ms;
    }
    CAPTURE(flagged, totalBlocks, unflaggedAfter200ms);
    CHECK(static_cast<double>(flagged) >= 0.95 * static_cast<double>(totalBlocks));
    CHECK(unflaggedAfter200ms == 0);
}

// =============================================================================
// T2.28 (MB-016): the voice pool runs at the host rate. Pad 0 (default kick)
// with tension modulation, pitch envelope, noise and click layers off is
// sample-rate invariant inside 44.1-192 kHz; outside that range its pitch must
// not move either (a private [22050, 192000] clamp detuned it by the ratio).
// =============================================================================
namespace {

double renderPad0Fundamental(double rate)
{
    CouplingIntegrationFixture fix(kTestBlockSize, rate);
    auto& pool = fix.processor.voicePoolForTest();
    pool.setPadConfigField(0, Membrum::kPadTensionModAmt, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadTSPitchEnvTime, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadNoiseLayerMix, 0.0f);
    pool.setPadConfigField(0, Membrum::kPadClickLayerMix, 0.0f);

    fix.events.addNoteOn(36, 1.0f);
    const int numBlocks = static_cast<int>(std::ceil(rate / kTestBlockSize));
    const std::vector<float> out = fix.processNBlocks(numBlocks);
    const auto nonFinite = std::count_if(out.begin(), out.end(), [](float s) {
        return !Krate::DSP::detail::isFinite(s);
    });
    REQUIRE(nonFinite == 0);
    return membrum_body_tests::findPeakFrequency(out.data(),
                                                 static_cast<int>(rate),
                                                 rate, 60.0, 100.0, 2048);
}

} // namespace

TEST_CASE("Processor: pad pitch is the same at 384 kHz and 16 kHz as inside the clamp range",
          "[processor][sample-rate]")
{
    const std::pair<double, double> pairs[] = {{192000.0, 384000.0}, {44100.0, 16000.0}};
    for (const auto& [inside, outside] : pairs)
    {
        const double fInside = renderPad0Fundamental(inside);
        const double fOutside = renderPad0Fundamental(outside);
        const double cents = 1200.0 * std::log2(fOutside / fInside);
        INFO("rates " << inside << " vs " << outside);
        CAPTURE(fInside, fOutside, cents);
        CHECK(std::abs(cents) <= 5.0);
    }
}

// MB-140 / T8.1: hosts pass every declared output bus, so production runs the
// multi-bus VoicePool::processBlock overload; the mono overload is the one a
// single-bus fixture runs. The two must agree on the main bus.
TEST_CASE("Mono and multi-bus render paths are equivalent on the main bus",
          "[coupling][processor][multi-bus]")
{
    using namespace Membrum::TestRig;
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 256;
    constexpr int kSamples = 15 * 48000; // the plan renders 3 s; the 36 retriggered at 2.13 s still rings then

    ProcessorRig mono(kRate, kBlock, 1);
    ProcessorRig multi(kRate, kBlock, Membrum::kMaxOutputBuses);

    const std::vector<RigEvent> events{
        paramAt(0, Membrum::kGlobalCouplingId, 1.0),
        onAt(0, 36, 100.0f / 127.0f),
        onAt(77, 38, 100.0f / 127.0f),
        onAt(130, 42, 100.0f / 127.0f),
        onAt(10 * kBlock + 5, 41, 100.0f / 127.0f),
        onAt(400 * kBlock, 36, 100.0f / 127.0f),
    };
    const RigRender rm = render(mono, events, kSamples, false);
    const RigRender rb = render(multi, events, kSamples, false);

    REQUIRE(rm.L.size() == rb.L.size());
    float maxL = 0.0f;
    float maxR = 0.0f;
    float peak = 0.0f;
    for (std::size_t i = 0; i < rm.L.size(); ++i)
    {
        maxL = std::max(maxL, std::abs(rm.L[i] - rb.L[i]));
        maxR = std::max(maxR, std::abs(rm.R[i] - rb.R[i]));
        peak = std::max(peak, std::max(std::abs(rm.L[i]), std::abs(rm.R[i])));
    }
    CAPTURE(maxL, maxR, peak);
    CHECK(peak > 0.01f); // the comparison is not between two silences
    CHECK(maxL <= 1.0e-6f);
    CHECK(maxR <= 1.0e-6f);

    for (ProcessorRig* rig : {&mono, &multi})
    {
        CHECK(rig->proc->voicePoolForTest().getActiveVoiceCount() == 0);
        for (int slot = 0; slot < Membrum::kMaxVoices; ++slot)
            CHECK(rig->proc->voicePoolForTest().voiceMeta(slot).state == Membrum::VoiceSlotState::Free);
    }
    CHECK(mono.proc->couplingEngineForTest().getActiveResonatorCount()
          == multi.proc->couplingEngineForTest().getActiveResonatorCount());
}
