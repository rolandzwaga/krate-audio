// ==============================================================================
// Disrumpo: a re-activated instance renders what a fresh one renders (block-rate audit T9.14)
// ==============================================================================
// Design 2.20 (live brought to fresh): after setActive(false) / setActive(true), and after setupProcessing + setState +
// setActive, the processor renders what a freshly constructed, set-up, state-loaded instance renders. The two moves of
// the shared probe (tests/test_helpers/block_rate_probe.h, checkReconfigureState moves 5 and 6), on two scenarios of
// block_rate_test.cpp: os-switch (the previous play ends at Oversample Max 2x) and band-count (it ends at 3 bands with
// a solo released). The live instance plays the scenario once, is deactivated, gets the initial state again and plays
// the scenario again; the residual against the fresh render stays below the B1 bar (-80 dB). One more case pins the
// member: a DistortionAdapter brought back by BandProcessor::reset after use renders every type as a fresh adapter
// does, allocation-free.
// ==============================================================================

#include "controller/controller.h"
#include "dsp/distortion_adapter.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state_codec.h"
#include "test_helpers/block_rate_probe.h"

#include <allocation_detector.h>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace Dis = Disrumpo;
namespace T = Krate::TestSupport;
namespace BRD = Krate::TestSupport::BlockRateProbeDetail;
namespace Sig = Krate::TestSupport::ProbeSignals;
using Hooks = T::BlockRateHooks<Dis::Controller, Dis::Processor>;
using InputFn = T::ProbeScenario::InputFn;
using DT = Dis::DistortionType;
using NPT = Dis::NodeParamType;
using BPT = Dis::BandParamType;

Hooks probeHooks() {
    Hooks h;
    h.plugin = "disrumpo";
    return h;
}

// ---- block_rate_test.cpp: the normalized values and the input signals of the two scenarios ----

double listNorm(int index, int count) { return Dis::listIndexToNorm(index, count); }
double typeNorm(DT t) { return listNorm(static_cast<int>(t), Dis::kDistortionTypeCount); }
double bandCountNorm(int bands) { return listNorm(bands - 1, 4); }
double oversampleNorm(int index) { return listNorm(index, 4); }
double crossoverNorm(double hz) { return Dis::crossoverHzToNormExact(static_cast<float>(hz)); }
double driveNorm(double drive) { return drive / 10.0; }

Steinberg::Vst::ParamID nodeId(int band, int node, NPT p) {
    return Dis::makeNodeParamId(static_cast<std::uint8_t>(band), static_cast<std::uint8_t>(node), p);
}
Steinberg::Vst::ParamID bandId(int band, BPT p) { return Dis::makeBandParamId(static_cast<std::uint8_t>(band), p); }
Steinberg::Vst::ParamID crossoverId(int index) { return Dis::makeCrossoverParamId(static_cast<std::uint8_t>(index)); }

InputFn mix(std::vector<InputFn> parts) {
    return [all = std::move(parts)](int bus, int channel, double t) {
        float v = 0.0f;
        for (const auto& f : all) v += f(bus, channel, t);
        return v;
    };
}

InputFn gatedSine(double hz, double amp, double t0, double t1) {
    return [=](int, int, double t) {
        if (t < t0 || t >= t1) return 0.0f;
        const double fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
        return static_cast<float>(amp * fade * std::sin(2.0 * std::numbers::pi * hz * (t - t0)));
    };
}

InputFn bed(std::uint32_t seed, double t0, double t1) {
    return mix({Sig::bandNoise(seed, 0.2, t0, t1, 64, 40.0, 15000.0), gatedSine(150.0, 0.3, t0, t1)});
}

/// A fresh processor's getState: the scenarios' initial state.
std::string defaultChunk() {
    const Hooks hooks = probeHooks();
    BRD::Instance<Dis::Controller, Dis::Processor> inst(hooks);
    std::string chunk = inst.saveState();
    REQUIRE_FALSE(chunk.empty());
    return chunk;
}

/// block_rate_test.cpp "os-switch": Oversample Max 8x -> 1x -> 4x -> 2x inside the render.
T::ProbeScenario osSwitchScenario() {
    T::ProbeScenario s;
    s.named("os-switch").state(defaultChunk()).lasting(2.5)
        .input(bed(17, 0.0, 2.4), 2.4)
        .param(0.0, Dis::kBandCountId, bandCountNorm(2))
        .param(0.0, crossoverId(0), crossoverNorm(600.0))
        .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Fuzz))
        .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(6.0))
        .param(0.0, nodeId(1, 0, NPT::kNodeType), typeNorm(DT::SineFold))
        .param(0.0, nodeId(1, 0, NPT::kNodeDrive), driveNorm(5.0))
        .param(0.0, Dis::kOversampleMaxId, oversampleNorm(3))
        .param(0.6037, Dis::kOversampleMaxId, oversampleNorm(0))
        .param(1.2011, Dis::kOversampleMaxId, oversampleNorm(2))
        .param(1.8003, Dis::kOversampleMaxId, oversampleNorm(1));
    return s;
}

/// block_rate_test.cpp "band-count": band count 4 -> 2 -> 1 -> 3, a crossover ramp and step, a solo on and off.
T::ProbeScenario bandCountScenario() {
    T::ProbeScenario s;
    s.named("band-count").state(defaultChunk()).lasting(2.6)
        .input(bed(13, 0.0, 2.5), 2.5)
        .param(0.0, crossoverId(0), crossoverNorm(120.0))
        .param(0.0, crossoverId(1), crossoverNorm(900.0))
        .param(0.0, crossoverId(2), crossoverNorm(4500.0))
        .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Tube))
        .param(0.0, nodeId(1, 0, NPT::kNodeType), typeNorm(DT::HardClip))
        .param(0.0, nodeId(2, 0, NPT::kNodeType), typeNorm(DT::SineFold))
        .param(0.0, nodeId(3, 0, NPT::kNodeType), typeNorm(DT::Bitcrush))
        .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(5.0))
        .param(0.0, nodeId(1, 0, NPT::kNodeDrive), driveNorm(5.0))
        .param(0.0, nodeId(2, 0, NPT::kNodeDrive), driveNorm(5.0))
        .param(0.0, nodeId(3, 0, NPT::kNodeDrive), driveNorm(5.0))
        .param(0.5013, Dis::kBandCountId, bandCountNorm(2))
        .ramp(0.6, 0.95, crossoverId(0), crossoverNorm(120.0), crossoverNorm(300.0))
        .param(1.0021, Dis::kBandCountId, bandCountNorm(1))
        .param(1.5007, Dis::kBandCountId, bandCountNorm(3))
        .param(1.7011, crossoverId(1), crossoverNorm(2000.0))
        .param(2.0003, bandId(2, BPT::kBandSolo), 1.0)
        .param(2.3009, bandId(2, BPT::kBandSolo), 0.0);
    return s;
}

enum class Move { Reactivate, SetStateAfterSetup };

/// The probe's move 5 (re-activation without setupProcessing) or 6 (setState between setupProcessing and
/// activation) at 44.1 kHz / 512: the live render's residual against a fresh instance's, in dB re its peak.
struct Residual {
    double db = 0.0;
    std::string detail;
};

Residual liveVersusFresh(const T::ProbeScenario& sc, Move move) {
    const Hooks hooks = probeHooks();
    constexpr double sr = BRD::kRefRate;
    const BRD::BlockPlan plan = BRD::fixedPlan(512);
    const BRD::ParamInfo info = BRD::resolveParamInfo<Dis::Controller>(sc.stateChunk);
    const BRD::Timeline tl = BRD::buildTimeline(sc, sr, BRD::MidiMap{}, info);
    REQUIRE(sc.automates());
    BRD::Render live;
    {
        BRD::Instance<Dis::Controller, Dis::Processor> inst(hooks);
        REQUIRE(inst.loadState(sc.stateChunk));
        REQUIRE(inst.configure(sr, plan.maxDeclared));
        (void)inst.play(tl, sc, plan);
        inst.deactivate();
        if (move == Move::SetStateAfterSetup) REQUIRE(inst.setup(sr, plan.maxDeclared));
        REQUIRE(inst.loadState(sc.stateChunk));
        inst.activate();
        live = inst.play(tl, sc, plan);
    }
    const BRD::Render fresh = BRD::freshRender(hooks, sc.stateChunk, sc, tl, sr, plan);
    REQUIRE(fresh.nonFinite == 0u);
    REQUIRE(live.nonFinite == 0u);
    const BRD::NullResult nr = BRD::compareRenders(fresh, live, live.length(), BRD::kNullBarLinear);
    CHECK(nr.refPeak > 0.01);
    return {nr.residualPeakDb, BRD::nullDetail(nr, tl, live)};
}

// ---- DistortionAdapter: restoreConstructionState() after use leaves every type processor as a fresh adapter's ----

constexpr double kAdapterRate = 44100.0;
constexpr int kAdapterBlock = 512;
constexpr int kAdapterMaxFactor = 8;

/// Settings away from every default, for the history a used adapter carries.
Dis::DistortionParams historyParams() {
    Dis::DistortionParams p;
    p.bias = 0.4f; p.sag = 0.7f; p.curve = 0.8f; p.knee = 0.2f; p.threshold = 0.4f; p.ceiling = 0.8f;
    p.satStage = 2; p.speed = 0.2f; p.tapeModel = 1; p.hfRoll = 0.8f; p.flutter = 0.6f;
    p.transistor = 1; p.octave = 1.0f; p.sustain = 0.9f; p.asymmetry = 0.7f; p.body = 0.8f;
    p.folds = 4.0f; p.shape = 0.6f; p.symmetry = 0.8f; p.angle = 0.2f; p.foldModel = 2; p.dcBlock = false;
    p.bitDepth = 6.0f; p.sampleRateRatio = 6.0f; p.smoothness = 0.5f; p.dither = 0.5f; p.bitcrushMode = 1;
    p.jitter = 0.5f; p.sampleMode = 1; p.quantLevels = 0.2f; p.quantOffset = 0.4f;
    p.bitwiseOp = 2; p.bitwiseIntensity = 0.9f; p.bitwisePattern = 0.3f;
    p.sensitivity = 0.9f; p.attackMs = 2.0f; p.releaseMs = 900.0f; p.dynamicMode = 3; p.dynamicCurve = 0.9f;
    p.dynamicDepth = 0.9f; p.hold = 0.7f;
    p.feedback = 1.1f; p.delayMs = 40.0f; p.stages = 3; p.modDepth = 0.9f; p.rsCurve = 0.8f; p.carrierType = 2;
    p.rsFreqSelect = 1; p.rsCarrierFreq = 0.8f; p.fbCurve = 0.2f; p.filterType = 1; p.filterFreq = 0.2f;
    p.limiter = false; p.limThreshold = 0.3f; p.fbDecay = 0.5f; p.freqShift = 800.0f;
    p.chaosAmount = 0.9f; p.attractorSpeed = 20.0f; p.chaosAttractor = 2; p.chaosCoupling = 0.9f;
    p.chaosXDrive = 0.9f; p.chaosYDrive = 0.1f;
    p.vowelSelect = 3; p.formantShift = 7.0f; p.formantCurve = 0.9f; p.formantReso = 0.9f; p.formantBW = 0.2f;
    p.formantCount = 3; p.formantGender = 0.9f; p.formantBlend = 0.8f;
    p.grainSizeMs = 90.0f; p.grainDensity = 0.9f; p.grainPVar = 0.6f; p.grainDVar = 0.6f; p.grainPos = 0.7f;
    p.grainCurve = 0.9f; p.grainEnvType = 2;
    p.spectralMode = 2; p.fftSize = 1024; p.spectralCurve = 0.9f; p.spectralTilt = 0.9f;
    p.spectralThreshold = 0.3f; p.magnitudeBits = 6; p.spectralMagMode = 1; p.spectralFreq = 0.8f;
    p.spectralPhase = 1;
    p.fractalMode = 2; p.iterations = 6; p.scaleFactor = 0.8f; p.frequencyDecay = 0.9f; p.fractalCurve = 0.9f;
    p.fractalFB = 0.5f; p.fractalBlend = 1; p.fractalDepth = 0.9f;
    p.stochasticCurve = 3; p.jitterAmount = 0.8f; p.jitterRate = 60.0f; p.coefficientNoise = 0.7f;
    p.stochasticDrift = 0.6f; p.stochasticCorr = 2; p.stochasticSmooth = 0.1f; p.stochasticNoiseColor = 3;
    p.allpassTopo = 2; p.resonantFreq = 1200.0f; p.allpassFeedback = 0.9f; p.decayTimeS = 4.0f;
    p.allpassDrive = 0.9f; p.allpassSatType = 2; p.allpassDamp = 0.7f;
    return p;
}

Dis::DistortionCommonParams commonParams(float drive, float mix, float toneHz) {
    Dis::DistortionCommonParams c;
    c.drive = drive;
    c.mix = mix;
    c.toneHz = toneHz;
    return c;
}

/// Noise and a 220 Hz sine, -12 dBFS: sample n of a fixed sequence.
float adapterInput(std::uint32_t& rng, int n) {
    rng = rng * 1664525u + 1013904223u;
    const float noise = static_cast<float>(rng >> 8) / 16777215.0f * 2.0f - 1.0f;
    return 0.25f * (0.5f * noise + std::sin(2.0f * std::numbers::pi_v<float> * 220.0f * static_cast<float>(n) /
                                            static_cast<float>(kAdapterRate)));
}

/// The adapter as BandProcessor leaves it: prepared at the host rate for every clock factor, the default type
/// with the bypassed common parameters.
std::unique_ptr<Dis::DistortionAdapter> preparedAdapter() {
    auto a = std::make_unique<Dis::DistortionAdapter>();
    a->prepare(kAdapterRate, kAdapterBlock * kAdapterMaxFactor, kAdapterMaxFactor);
    return a;
}

/// Back to the state a re-activation brings it to (BandProcessor::reset): host rate, default type and settings,
/// bypassed, then restoreConstructionState(). Returns the allocations it made.
std::size_t restAndRestore(Dis::DistortionAdapter& a) {
    a.setProcessingRate(kAdapterRate);
    a.setType(Dis::DistortionType::SoftClip);
    a.setParams(Dis::DistortionParams{});
    a.setCommonParams(commonParams(0.0f, 1.0f, 4000.0f));
    TestHelpers::ThreadScopedAllocationScope counted;
    a.restoreConstructionState();
    return counted.getAllocationCount();
}

/// The scenario's first sample: type @p type at its default settings with jitter and dither (the random sequences
/// run) and drive 5, then 8192 samples.
std::vector<float> playType(Dis::DistortionAdapter& a, Dis::DistortionType type) {
    Dis::DistortionParams p;
    p.jitter = 0.3f;
    p.dither = 0.3f;
    a.setType(type);
    a.setParams(p);
    a.setCommonParams(commonParams(5.0f, 1.0f, 4000.0f));
    constexpr int kLength = 8192;
    std::vector<float> in(kLength);
    std::vector<float> out(kLength);
    std::uint32_t rng = 0x2468ACE1u;
    for (int n = 0; n < kLength; ++n) in[static_cast<std::size_t>(n)] = adapterInput(rng, n);
    for (int n = 0; n < kLength; n += kAdapterBlock) a.processBlock(&in[static_cast<std::size_t>(n)],
                                                                    &out[static_cast<std::size_t>(n)], kAdapterBlock);
    return out;
}

/// Every type with the history settings, clocked at 2x for the second half, 2048 samples each.
void playHistory(Dis::DistortionAdapter& a) {
    std::vector<float> in(2048);
    std::vector<float> out(2048);
    std::uint32_t rng = 0x13579BDFu;
    for (std::size_t n = 0; n < in.size(); ++n) in[n] = 1.5f * adapterInput(rng, static_cast<int>(n));
    for (int t = 0; t < Dis::kDistortionTypeCount; ++t) {
        if (t == Dis::kDistortionTypeCount / 2) a.setProcessingRate(2.0 * kAdapterRate);
        a.setType(static_cast<Dis::DistortionType>(t));
        a.setParams(historyParams());
        a.setCommonParams(commonParams(7.0f, 0.8f, 2500.0f));
        for (std::size_t n = 0; n < in.size(); n += kAdapterBlock) a.processBlock(&in[n], &out[n], kAdapterBlock);
    }
}

}  // namespace

TEST_CASE("Disrumpo_ReactivateFresh_OsSwitch_Reactivate", "[disrumpo][reactivate]") {
    const Residual r = liveVersusFresh(osSwitchScenario(), Move::Reactivate);
    INFO("os-switch 44.1k/512 reactivate residual " << r.db << " dB; " << r.detail);
    CHECK(r.db <= BRD::kNullBarDb);
}

TEST_CASE("Disrumpo_ReactivateFresh_OsSwitch_SetStateAfterSetup", "[disrumpo][reactivate]") {
    const Residual r = liveVersusFresh(osSwitchScenario(), Move::SetStateAfterSetup);
    INFO("os-switch 44.1k/512 setState after setup residual " << r.db << " dB; " << r.detail);
    CHECK(r.db <= BRD::kNullBarDb);
}

TEST_CASE("Disrumpo_ReactivateFresh_BandCount_Reactivate", "[disrumpo][reactivate]") {
    const Residual r = liveVersusFresh(bandCountScenario(), Move::Reactivate);
    INFO("band-count 44.1k/512 reactivate residual " << r.db << " dB; " << r.detail);
    CHECK(r.db <= BRD::kNullBarDb);
}

TEST_CASE("Disrumpo_ReactivateFresh_BandCount_SetStateAfterSetup", "[disrumpo][reactivate]") {
    const Residual r = liveVersusFresh(bandCountScenario(), Move::SetStateAfterSetup);
    INFO("band-count 44.1k/512 setState after setup residual " << r.db << " dB; " << r.detail);
    CHECK(r.db <= BRD::kNullBarDb);
}

// The member behind the rows: a re-activation reset its adapters, which cleared the run state of their type
// processors but kept what each held at its last use (parameters, smoothers, Fuzz's transistor), so a type selected
// after a re-activation glided from the old use where a fresh adapter glides from the processor's defaults. Every
// type, after a history of every type at other settings and at 2x, against a fresh adapter; the restore allocates
// nothing.
TEST_CASE("Disrumpo_ReactivateFresh_AdapterRestoreEqualsFresh_EveryType", "[disrumpo][reactivate]") {
    std::vector<std::string> differing;
    std::vector<std::string> allocating;
    for (int t = 0; t < Dis::kDistortionTypeCount; ++t) {
        const auto type = static_cast<DT>(t);
        auto fresh = preparedAdapter();
        (void)restAndRestore(*fresh);
        const std::vector<float> ref = playType(*fresh, type);

        auto used = preparedAdapter();
        playHistory(*used);
        const std::size_t allocations = restAndRestore(*used);
        const std::vector<float> got = playType(*used, type);

        float peak = 0.0f;
        float residual = 0.0f;
        std::size_t first = ref.size();
        for (std::size_t n = 0; n < ref.size(); ++n) {
            peak = std::max(peak, std::abs(ref[n]));
            const float d = std::abs(got[n] - ref[n]);
            residual = std::max(residual, d);
            if (d > 0.0f && first == ref.size()) first = n;
        }
        REQUIRE(peak > 0.0f);
        const double db = residual > 0.0f ? 20.0 * std::log10(static_cast<double>(residual / peak)) : -600.0;
        if (db > BRD::kNullBarDb) {
            differing.push_back("type " + std::to_string(t) + ": residual " + std::to_string(db) +
                                " dB re peak, first differing sample " + std::to_string(first));
        }
        if (allocations > 0) {
            allocating.push_back("type " + std::to_string(t) + ": " + std::to_string(allocations) + " allocation(s)");
        }
    }
    {
        TestHelpers::ThreadScopedAllocationScope probe;
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0u);  // the detector counts in this binary
    }
    std::ostringstream report;
    for (const auto& line : differing) report << "\n  " << line;
    for (const auto& line : allocating) report << "\n  " << line;
    INFO("used adapter against fresh, after restoreConstructionState():" << report.str());
    CHECK(differing.empty());
    CHECK(allocating.empty());
}

}} // namespace KRATE_UNITY_ID
