// ==============================================================================
// Iterum: block size and sample rate (bars B1..B4 of 2026-12-02, specs/block-rate-audit/)
// ==============================================================================
// The real Processor driven through the shared probe (tests/test_helpers/block_rate_probe.h) via
// checkBlockRateInvariance: B1 the render at any block size 1..8192 and at varying sizes nulls against the 512
// render, B2 the six rates 44.1..192 kHz do the same thing in physical units, B3 44.1 kHz is the voicing reference,
// B4 no crash, NaN or silence at any rate x block, zero-length blocks and live re-configuration. Rows that fail today
// are listed in plugins/iterum/tests/block_rate_baseline.txt (a failing row that is not listed fails the test, and so
// does a listed row that now passes); the baseline only shrinks.
// Iterum: 1 stereo audio input, 1 stereo audio output, no event bus, latency 0, infinite tail. Each mode scenario
// starts from a component state built by the real Processor (stateWith: a zero-length process() carrying the
// settings, then getState), so the scenario does not start with a mode crossfade.
// Scenarios: the default state with input bursts (echo times), parameter automation, a sweep + filtered noise,
// transport (tempo change, stop, play) on a synced Digital delay and on Freeze, each of the ten modes with its own
// parameters off their defaults, a rhythmic MultiTap pattern under a tempo change, feedback at its maximum, a
// delay-time ramp, the dry / wet mix, Freeze Harmonic Drones / Noise Bursts / Granular Scatter, a clean Shimmer pitch
// definition check; every factory preset as a BROAD scenario.
// Per push: block-null, contract, reconfigure and state, the rate check at 48 and 192 kHz. Tagged [long]: the
// factory-preset sweeps and the rates 88.2, 96 and 176.4 kHz. The hidden ReferenceFingerprint case writes the 44.1 kHz /
// 512 fingerprint of every scenario (BLOCK_RATE_FINGERPRINT_DIR) for tools/compare-block-rate-fingerprints.js.
// ==============================================================================

#include "controller/controller.h"
#include "delay_mode.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/core/note_value.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace I = Iterum;
namespace T = Krate::TestSupport;
namespace S = Krate::TestSupport::ProbeSignals;
using Hooks = T::BlockRateHooks<I::Controller, I::Processor>;
using Steinberg::Vst::ParamID;
using InputFn = T::ProbeScenario::InputFn;
using Settings = std::vector<std::pair<ParamID, double>>;

// ---- normalized values, through the handlers' own laws (parameters/*_params.h) ----
double modeNorm(I::DelayMode m) { return static_cast<double>(static_cast<int>(m)) / 9.0; }   // processor.cpp:465
double listNorm(int index, int count) { return static_cast<double>(index) / static_cast<double>(count - 1); }
double noteNorm(int dropdownIndex) { return listNorm(dropdownIndex, 30); }  // kNoteValueDropdownCount = 30
double linNorm(double plain, double lo, double hi) { return (plain - lo) / (hi - lo); }
double logHzNorm(double hz) { return std::log10(hz / 20.0) / 3.0; }  // 20 * 1000^n
double tapeLevelNorm(double db) { return (db + 30.0) / 36.0; }
double panNorm(double pan) { return (pan + 1.0) / 2.0; }

// Note-value dropdown indices (dsp/include/krate/dsp/core/note_value.h:137)
constexpr int kNote16th = 7;
constexpr int kNote8th = 10;
constexpr int kNote8thDotted = 11;
constexpr int kNoteQuarter = 13;

/// The component state of a fresh Processor after one zero-length process() carrying @p settings (each a point at
/// offset 0, in order): the state a host would save after those edits.
std::string stateWith(const Settings& settings) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    HostApplication host;
    auto proc = owned(new I::Processor());
    REQUIRE(proc->initialize(&host) == kResultOk);
    ProcessSetup setup{.processMode = kRealtime, .symbolicSampleSize = kSample32, .maxSamplesPerBlock = 512,
                       .sampleRate = 44100.0};
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(true) == kResultOk);
    ParameterChanges changes(static_cast<int32>(settings.size()) + 1);
    for (const auto& [id, value] : settings) {
        int32 queueIndex = 0;
        IParamValueQueue* q = changes.addParameterData(id, queueIndex);
        REQUIRE(q != nullptr);
        int32 pointIndex = 0;
        REQUIRE(q->addPoint(0, value, pointIndex) == kResultOk);
    }
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 0;
    data.inputParameterChanges = &changes;
    REQUIRE(proc->process(data) == kResultOk);
    MemoryStream stream;
    REQUIRE(proc->getState(&stream) == kResultOk);
    std::string bytes(stream.getData(), static_cast<std::size_t>(stream.getSize()));
    proc->setActive(false);
    proc->terminate();
    REQUIRE_FALSE(bytes.empty());
    return bytes;
}

InputFn sumOf(std::vector<InputFn> fns) {
    return [fns = std::move(fns)](int bus, int channel, double t) {
        float v = 0.0f;
        for (const auto& f : fns) v += f(bus, channel, t);
        return v;
    };
}

/// Hann-windowed tone bursts at @p times (onsets registered); the input ends after the last burst.
void addBursts(T::ProbeScenario& s, double hz, const std::vector<double>& times, double len, double amp) {
    std::vector<InputFn> fns;
    double end = 0.0;
    for (const double t : times) {
        fns.push_back(S::toneBurst(hz, t, len, amp));
        s.onsetAt(t);
        end = std::max(end, t + len);
    }
    s.input(sumOf(std::move(fns)), end);
}

/// The delay (ms) a factory preset sounds its first echo at, 0 when it has none a single burst can show: MultiTap,
/// Freeze and Granular repeat as patterns, grains and captures, not as single echoes. Read from the preset's component
/// state through the controller, with the laws of parameters/*_params.h (a Synced time is its note value at 120 BPM).
double presetDelayMs(const std::filesystem::path& file) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    const std::string chunk = T::ProcessAllocationDetail::componentChunkOf(file);
    if (chunk.empty()) return 0.0;
    HostApplication host;
    auto controller = Steinberg::owned(new I::Controller());
    REQUIRE(controller->initialize(&host) == kResultOk);
    MemoryStream stream;
    int32 written = 0;
    stream.write(const_cast<char*>(chunk.data()), static_cast<int32>(chunk.size()), &written);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(controller->setComponentState(&stream) == kResultOk);
    const auto get = [&](ParamID id) { return controller->getParamNormalized(id); };
    const auto lin = [&](ParamID id, double lo, double hi) { return lo + get(id) * (hi - lo); };
    const auto synced = [&](ParamID noteId) {
        const int index = static_cast<int>(get(noteId) * (Krate::DSP::kNoteValueDropdownCount - 1) + 0.5);
        return static_cast<double>(Krate::DSP::dropdownToDelayMs(index, 120.0));
    };
    const auto time = [&](ParamID modeId, ParamID noteId, ParamID timeId, double lo, double hi) {
        return get(modeId) >= 0.5 ? synced(noteId) : lin(timeId, lo, hi);
    };
    const auto mode = static_cast<I::DelayMode>(static_cast<int>(get(I::kModeId) * 9.0 + 0.5));
    double ms = 0.0;
    switch (mode) {
        case I::DelayMode::Spectral:
            ms = time(I::kSpectralTimeModeId, I::kSpectralNoteValueId, I::kSpectralBaseDelayId, 0.0, 2000.0);
            break;
        case I::DelayMode::Shimmer:
            ms = time(I::kShimmerTimeModeId, I::kShimmerNoteValueId, I::kShimmerDelayTimeId, 10.0, 5000.0);
            break;
        case I::DelayMode::Tape:
            ms = time(I::kTapeTimeModeId, I::kTapeNoteValueId, I::kTapeMotorSpeedId, 20.0, 2000.0);
            break;
        case I::DelayMode::BBD:
            ms = time(I::kBBDTimeModeId, I::kBBDNoteValueId, I::kBBDDelayTimeId, 20.0, 1000.0);
            break;
        case I::DelayMode::Digital:
            ms = time(I::kDigitalTimeModeId, I::kDigitalNoteValueId, I::kDigitalDelayTimeId, 1.0, 10000.0);
            break;
        case I::DelayMode::PingPong:
            ms = time(I::kPingPongTimeModeId, I::kPingPongNoteValueId, I::kPingPongDelayTimeId, 1.0, 10000.0);
            break;
        case I::DelayMode::Reverse:
            ms = time(I::kReverseTimeModeId, I::kReverseNoteValueId, I::kReverseChunkSizeId, 10.0, 2000.0);
            break;
        default:
            break;  // Granular, MultiTap, Freeze
    }
    controller->terminate();
    return ms;
}

/// The playing each factory preset gets: a short phrase of tone bursts and a little filtered noise; Freeze presets
/// get sustained music over two bars (120 BPM) so a capture exists. Granular and Freeze presets (seeded grain /
/// drift / noise processes) are compared on statistics across rates. The echo measurement runs only on a preset whose
/// delay is at least three burst lengths (60 ms), so its repeats are separate from the 20 ms burst (BR-170).
T::ProbeScenario presetPhrase(const std::filesystem::path& file) {
    const std::string category = file.parent_path().filename().string();
    T::ProbeScenario s;
    if (category == "Freeze") {
        s.lasting(5.0)
            .input(sumOf({S::sine(330.0, 0.25), S::toneBurst(660.0, 0.6, 0.15, 0.3), S::toneBurst(880.0, 1.7, 0.15, 0.3),
                          S::bandNoise(11u, 0.08, 0.05, 3.5)}),
                   3.5)
            .onsetAt(0.0)
            .isStochastic();  // stochastic: PatternFreezeMode, dsp/include/krate/dsp/effects/pattern_freeze_mode.h
        return s;
    }
    s.lasting(3.0)
        .input(sumOf({S::toneBurst(1000.0, 0.05, 0.02, 0.5), S::toneBurst(660.0, 0.45, 0.12, 0.35),
                      S::toneBurst(330.0, 0.85, 0.2, 0.4), S::bandNoise(7u, 0.15, 1.2, 1.5)}),
               1.5)
        .onsetAt(0.05)
        .onsetAt(0.45)
        .onsetAt(0.85);
    const double delayMs = presetDelayMs(file);
    if (delayMs >= 60.0) s.withEchoes(delayMs / 1000.0);
    if (category == "Granular" || file.stem().string() == "Random_Chaos") s.isStochastic();  // stochastic: GranularDelay, dsp/include/krate/dsp/effects/granular_delay.h
    return s;
}

#ifndef ITERUM_BLOCK_RATE_BASELINE
#define ITERUM_BLOCK_RATE_BASELINE "block_rate_baseline.txt"  // tools/check-portability.js syntax check only
#endif

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "iterum";
    hooks.presetDir = ITERUM_RESOURCES_DIR "/presets";
    hooks.hasFlushParam = true;
    hooks.flushParam = I::kGainId;  // output gain to 0 (linear 0..2 = normalized x 2): audible from the flush on
    hooks.flushValue = 0.0;
    hooks.presetScenario = presetPhrase;
    hooks.baselineFile = ITERUM_BLOCK_RATE_BASELINE;
    return hooks;
}

// ---- per-mode settings (each mode-specific parameter off its default) ----
Settings granularSettings() {
    using M = I::DelayMode;
    return {{I::kModeId, modeNorm(M::Granular)},
            {I::kGranularTimeModeId, 0.0},
            {I::kGranularDelayTimeId, linNorm(300.0, 0.0, 2000.0)},
            {I::kGranularGrainSizeId, linNorm(80.0, 10.0, 500.0)},
            {I::kGranularDensityId, linNorm(25.0, 1.0, 100.0)},
            {I::kGranularPitchId, linNorm(7.0, -24.0, 24.0)},
            {I::kGranularPitchSprayId, 0.1},
            {I::kGranularPositionSprayId, 0.3},
            {I::kGranularPanSprayId, 0.5},
            {I::kGranularReverseProbId, 0.2},
            {I::kGranularFeedbackId, 0.3 / 1.2},
            {I::kGranularMixId, 0.6},
            {I::kGranularEnvelopeTypeId, listNorm(1, 4)},
            {I::kGranularJitterId, 0.3},
            {I::kGranularTextureId, 0.4},
            {I::kGranularStereoWidthId, 0.7}};
}
Settings spectralSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::Spectral)},
            {I::kSpectralTimeModeId, 0.0},
            {I::kSpectralFFTSizeId, listNorm(2, 4)},  // 2048
            {I::kSpectralBaseDelayId, linNorm(200.0, 0.0, 2000.0)},
            {I::kSpectralSpreadId, linNorm(300.0, 0.0, 2000.0)},
            {I::kSpectralSpreadDirectionId, listNorm(2, 5)},
            {I::kSpectralFeedbackId, 0.4 / 1.2},
            {I::kSpectralFeedbackTiltId, linNorm(0.3, -1.0, 1.0)},
            {I::kSpectralDiffusionId, 0.3},
            {I::kSpectralMixId, 0.6},
            {I::kSpectralSpreadCurveId, listNorm(1, 6)},
            {I::kSpectralStereoWidthId, 0.5}};
}
Settings shimmerSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::Shimmer)},
            {I::kShimmerTimeModeId, 0.0},
            {I::kShimmerDelayTimeId, linNorm(300.0, 10.0, 5000.0)},
            {I::kShimmerPitchSemitonesId, linNorm(12.0, -24.0, 24.0)},
            {I::kShimmerPitchCentsId, linNorm(7.0, -100.0, 100.0)},
            {I::kShimmerPitchBlendId, 0.8},
            {I::kShimmerFeedbackId, 0.5 / 1.2},
            {I::kShimmerDiffusionSizeId, 0.6},
            {I::kShimmerFilterEnabledId, 1.0},
            {I::kShimmerFilterCutoffId, linNorm(8000.0, 20.0, 20000.0)},
            {I::kShimmerMixId, 0.5}};
}
Settings tapeSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::Tape)},
            {I::kTapeTimeModeId, 0.0},
            {I::kTapeMotorSpeedId, linNorm(380.0, 20.0, 2000.0)},
            {I::kTapeMotorInertiaId, linNorm(200.0, 100.0, 1000.0)},
            {I::kTapeWearId, 0.5},
            {I::kTapeSaturationId, 0.6},
            {I::kTapeAgeId, 0.4},
            {I::kTapeFeedbackId, 0.5 / 1.2},
            {I::kTapeMixId, 0.55},
            {I::kTapeHead2EnabledId, 1.0},
            {I::kTapeHead2LevelId, tapeLevelNorm(-6.0)},
            {I::kTapeHead1PanId, panNorm(0.3)},
            {I::kTapeHead2PanId, panNorm(-0.4)}};
}
Settings bbdSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::BBD)},
            {I::kBBDTimeModeId, 0.0},
            {I::kBBDDelayTimeId, linNorm(320.0, 20.0, 1000.0)},
            {I::kBBDFeedbackId, 0.5 / 1.2},
            {I::kBBDModDepthId, 0.4},
            {I::kBBDModRateId, linNorm(1.7, 0.1, 10.0)},
            {I::kBBDAgeId, 0.5},
            {I::kBBDEraId, listNorm(1, 4)},  // MN3007
            {I::kBBDMixId, 0.55}};
}
Settings digitalSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::Digital)},
            {I::kDigitalTimeModeId, 0.0},
            {I::kDigitalDelayTimeId, linNorm(237.0, 1.0, 10000.0)},
            {I::kDigitalFeedbackId, 0.55 / 1.2},
            {I::kDigitalLimiterCharacterId, listNorm(1, 3)},
            {I::kDigitalEraId, listNorm(1, 3)},  // 80s
            {I::kDigitalAgeId, 0.3},
            {I::kDigitalModDepthId, 0.3},
            {I::kDigitalModRateId, linNorm(2.3, 0.1, 10.0)},
            {I::kDigitalModWaveformId, listNorm(1, 6)},
            {I::kDigitalMixId, 0.6},
            {I::kDigitalWidthId, 150.0 / 200.0},
            {I::kDigitalWavefoldAmountId, 0.15},
            {I::kDigitalWavefoldTypeId, listNorm(1, 4)},
            {I::kDigitalWavefoldSymmetryId, 0.6}};
}
Settings pingPongSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::PingPong)},
            {I::kPingPongTimeModeId, 0.0},
            {I::kPingPongDelayTimeId, linNorm(260.0, 1.0, 10000.0)},
            {I::kPingPongLRRatioId, listNorm(2, 7)},  // 3:2
            {I::kPingPongFeedbackId, 0.5 / 1.2},
            {I::kPingPongCrossFeedbackId, 0.7},
            {I::kPingPongWidthId, 160.0 / 200.0},
            {I::kPingPongModDepthId, 0.2},
            {I::kPingPongModRateId, linNorm(1.3, 0.1, 10.0)},
            {I::kPingPongMixId, 0.6}};
}
Settings reverseSettings() {
    return {{I::kModeId, modeNorm(I::DelayMode::Reverse)},
            {I::kReverseTimeModeId, 0.0},
            {I::kReverseChunkSizeId, linNorm(300.0, 10.0, 2000.0)},
            {I::kReverseCrossfadeId, 0.3},
            {I::kReversePlaybackModeId, listNorm(1, 3)},  // Alternating
            {I::kReverseFeedbackId, 0.3 / 1.2},
            {I::kReverseFilterEnabledId, 1.0},
            {I::kReverseFilterCutoffId, logHzNorm(3000.0)},
            {I::kReverseFilterTypeId, 0.0},
            {I::kReverseMixId, 0.6}};
}
Settings multiTapCustomSettings() {
    // Custom pattern (index 19), 4 taps at 0.1 / 0.25 / 0.4 / 0.7 of a 1/2-note span (1000 ms at 120 BPM)
    Settings s{{I::kModeId, modeNorm(I::DelayMode::MultiTap)},
               {I::kMultiTapTapCountId, linNorm(4.0, 2.0, 16.0)},
               {I::kMultiTapCustomLengthId, listNorm(3, 6)},  // 1/2
               {I::kMultiTapCustomTime0Id, 0.1},
               {I::kMultiTapCustomTime1Id, 0.25},
               {I::kMultiTapCustomTime2Id, 0.4},
               {I::kMultiTapCustomTime3Id, 0.7},
               {I::kMultiTapCustomLevel0Id, 1.0},
               {I::kMultiTapCustomLevel1Id, 0.7},
               {I::kMultiTapCustomLevel2Id, 0.5},
               {I::kMultiTapCustomLevel3Id, 0.35},
               {I::kMultiTapTimingPatternId, listNorm(19, 20)},
               {I::kMultiTapSpatialPatternId, listNorm(1, 7)},
               {I::kMultiTapFeedbackId, 0.3 / 1.1},
               {I::kMultiTapFeedbackLPCutoffId, logHzNorm(6000.0)},
               {I::kMultiTapFeedbackHPCutoffId, logHzNorm(120.0)},
               {I::kMultiTapMorphTimeId, linNorm(300.0, 50.0, 2000.0)},
               {I::kMultiTapMixId, 0.6}};
    return s;
}
Settings freezeEuclideanSettings() {
    // Euclidean 5 of 16 at 1/16, slice 120 ms, capture 1/2, attack 2 ms, mix 0.8, Dry = Insert (default: the dry
    // stays in, so the first second sounds for the contract reference)
    return {{I::kModeId, modeNorm(I::DelayMode::Freeze)},
            {I::kFreezePatternTypeId, 0.0},
            {I::kFreezeEuclideanStepsId, linNorm(16.0, 2.0, 32.0)},
            {I::kFreezeEuclideanHitsId, linNorm(5.0, 1.0, 16.0)},
            {I::kFreezeEuclideanRotationId, linNorm(1.0, 0.0, 15.0)},
            {I::kFreezePatternRateId, noteNorm(kNote16th)},
            {I::kFreezeSliceLengthId, linNorm(120.0, 10.0, 2000.0)},
            {I::kFreezeCaptureLengthId, listNorm(1, 4)},
            {I::kFreezeEnvelopeAttackId, linNorm(2.0, 0.0, 500.0)},
            {I::kFreezeMixId, 0.8}};
}

/// Sustained music for Freeze: a 330 Hz tone over [0.05, end) plus bursts.
InputFn freezeMusic(double end) {
    return sumOf({S::toneBurst(330.0, 0.05, end - 0.05, 0.35), S::toneBurst(660.0, 0.4, 0.15, 0.3),
                  S::toneBurst(990.0, 1.1, 0.15, 0.25), S::bandNoise(5u, 0.05, 0.05, end)});
}

T::ProbeScenario scenario(const std::string& key) {
    using M = I::DelayMode;
    T::ProbeScenario s;
    s.named(key);
    if (key == "default") {
        // Default state (Digital, Synced 1/8 = 250 ms at 120 BPM, feedback 40 %, mix 50 %): echo times.
        s.lasting(2.5).withEchoes(0.25);
        addBursts(s, 1000.0, {0.1, 1.3}, 0.02, 0.5);
    } else if (key == "automation") {
        // Default state under filtered noise. Output gain step (unsmoothed), Mix ramp (smoothed), Feedback step, the
        // tempo-sync toggle to Free (with a Free time set at the start), the Era selector, a Mode switch to PingPong.
        s.lasting(3.2)
            .input(S::bandNoise(3u, 0.3, 0.05, 3.0), 3.0)
            .onsetAt(0.05)
            .param(0.0, I::kDigitalDelayTimeId, linNorm(300.0, 1.0, 10000.0))
            .ramp(0.3, 1.3, I::kDigitalMixId, 0.5, 0.9)
            .param(0.7731, I::kGainId, 0.35)
            .param(1.0123, I::kDigitalFeedbackId, 0.6 / 1.2)
            .param(1.5007, I::kDigitalTimeModeId, 0.0)
            .param(1.8113, I::kDigitalEraId, listNorm(2, 3))
            .ramp(2.0, 2.15, I::kGainId, 0.35, 0.5)
            .param(2.2007, I::kModeId, modeNorm(M::PingPong));
    } else if (key == "sweep-noise") {
        // Default state: a log sweep 40 Hz -> 15 kHz, then filtered noise (level, bands, centroid, tail).
        s.lasting(3.0)
            .input(sumOf({S::sweep(40.0, 15000.0, 0.1, 1.1, 0.4), S::bandNoise(9u, 0.25, 1.4, 1.9)}), 1.9)
            .onsetAt(0.1)
            .onsetAt(1.4);
    } else if (key == "transport") {
        // Digital Synced 1/4: 500 ms at 120 BPM, 666.7 ms at 90 BPM after 1.2003 s; stop at 2.0001, play at 2.5007.
        s.state(stateWith({{I::kDigitalNoteValueId, noteNorm(kNoteQuarter)}, {I::kDigitalFeedbackId, 0.45 / 1.2}}))
            .lasting(3.6)
            .startTempo(120.0)
            .tempo(1.2003, 90.0)
            .stop(2.0001)
            .play(2.5007)
            .withEchoes(0.5);
        addBursts(s, 1000.0, {0.1, 1.3, 2.6}, 0.02, 0.5);
    } else if (key == "transport-freeze") {
        // Freeze Euclidean (bar-aligned capture and hits): tempo 120 -> 100 at 2.0003, stop at 3.0001, play at 3.5007.
        s.state(stateWith(freezeEuclideanSettings()))
            .lasting(4.5)
            .input(freezeMusic(4.2), 4.2)
            .onsetAt(0.05)
            .startTempo(120.0)
            .tempo(2.0003, 100.0)
            .stop(3.0001)
            .play(3.5007);
    } else if (key == "mode-granular") {
        s.state(stateWith(granularSettings()))
            .lasting(2.5)
            .input(sumOf({S::toneBurst(300.0, 0.05, 1.2, 0.35), S::bandNoise(13u, 0.1, 0.05, 1.25)}), 1.25)
            .onsetAt(0.05)
            .isStochastic();  // stochastic: GranularDelay, dsp/include/krate/dsp/effects/granular_delay.h
    } else if (key == "mode-spectral") {
        // FFT Size 2048 -> 4096 at 1.5007 s (the engine crossfade).
        s.state(stateWith(spectralSettings()))
            .lasting(3.0)
            .input(sumOf({S::bandNoise(17u, 0.25, 0.1, 0.4), S::toneBurst(1000.0, 1.0, 0.03, 0.5),
                          S::toneBurst(500.0, 1.6, 0.03, 0.5)}),
                   1.63)
            .onsetAt(0.1)
            .onsetAt(1.0)
            .onsetAt(1.6)
            .param(1.5007, I::kSpectralFFTSizeId, 1.0);
    } else if (key == "mode-shimmer") {
        // +12 st 7 ct, blend 80 %: a 220 Hz tone, then the shifted echoes (window around 440 Hz).
        s.state(stateWith(shimmerSettings()))
            .lasting(2.5)
            .input(S::toneBurst(220.0, 0.05, 0.55, 0.4), 0.6)
            .onsetAt(0.05)
            .pitchWindow(0.75, 1.25, 440.0 * std::pow(2.0, 7.0 / 1200.0));
    } else if (key == "mode-shimmer-pitch") {
        // BR-171: the once-shifted tone alone. Feedback 0 and a 1.55 s tone: the 0.6-1.4 s window holds the +12 st 7 ct
        // echo only (the 220 Hz bypass lies outside the +-6 st search band), a clean definition check at 44.1 kHz.
        Settings settings = shimmerSettings();
        for (auto& [id, value] : settings)
            if (id == I::kShimmerFeedbackId) value = 0.0;
        s.state(stateWith(settings))
            .lasting(2.0)
            .input(S::toneBurst(220.0, 0.05, 1.55, 0.4), 1.6)
            .onsetAt(0.05)
            .pitchWindow(0.6, 1.4, 440.0 * std::pow(2.0, 7.0 / 1200.0));
    } else if (key == "mode-tape") {
        s.state(stateWith(tapeSettings())).lasting(2.5).withEchoes(0.38);
        addBursts(s, 1000.0, {0.1, 1.4}, 0.02, 0.5);
    } else if (key == "mode-bbd") {
        s.state(stateWith(bbdSettings())).lasting(2.5).withEchoes(0.32);
        addBursts(s, 800.0, {0.1, 1.4}, 0.02, 0.5);
    } else if (key == "mode-digital") {
        s.state(stateWith(digitalSettings())).lasting(2.5).withEchoes(0.237);
        addBursts(s, 1000.0, {0.1, 1.4}, 0.02, 0.5);
    } else if (key == "mode-pingpong") {
        s.state(stateWith(pingPongSettings())).lasting(2.5).withEchoes(0.26);
        addBursts(s, 1000.0, {0.1, 1.4}, 0.02, 0.5);
    } else if (key == "mode-reverse") {
        s.state(stateWith(reverseSettings()))
            .lasting(2.5)
            .input(sumOf({S::toneBurst(440.0, 0.1, 0.25, 0.4), S::toneBurst(880.0, 0.8, 0.15, 0.35)}), 0.95)
            .onsetAt(0.1)
            .onsetAt(0.8);
    } else if (key == "mode-multitap") {
        // Custom pattern: taps at 100 / 250 / 400 / 700 ms after the burst (120 BPM, Length 1/2).
        s.state(stateWith(multiTapCustomSettings())).lasting(2.5).withEchoes(0.1);
        addBursts(s, 1000.0, {0.1}, 0.02, 0.5);
    } else if (key == "mode-freeze") {
        s.state(stateWith(freezeEuclideanSettings())).lasting(4.5).input(freezeMusic(3.0), 3.0).onsetAt(0.05);
    } else if (key == "tempo-multitap") {
        // Rhythmic pattern 1/8 (index 3), 4 taps: 250 ms steps at 120 BPM, 214 ms at 140 BPM after 1.2003 s.
        s.state(stateWith({{I::kModeId, modeNorm(M::MultiTap)},
                           {I::kMultiTapTimingPatternId, listNorm(3, 20)},
                           {I::kMultiTapTapCountId, linNorm(4.0, 2.0, 16.0)},
                           {I::kMultiTapFeedbackId, 0.25 / 1.1}}))
            .lasting(3.0)
            .startTempo(120.0)
            .tempo(1.2003, 140.0)
            .withEchoes(0.25);
        addBursts(s, 1000.0, {0.1, 1.5}, 0.02, 0.5);
    } else if (key == "tempo-sync-dotted") {
        // Digital Synced 1/8 dotted, tempo 120 -> 100 at 1.5003 s (375 ms -> 450 ms).
        s.state(stateWith({{I::kDigitalNoteValueId, noteNorm(kNote8thDotted)}}))
            .lasting(3.0)
            .startTempo(120.0)
            .tempo(1.5003, 100.0)
            .withEchoes(0.375)
            .broad();
        addBursts(s, 1000.0, {0.1, 1.6}, 0.02, 0.5);
    } else if (key == "feedback-max") {
        // Digital Free 180 ms, feedback 120 %, Hard limiter: the limited feedback loop.
        s.state(stateWith({{I::kDigitalTimeModeId, 0.0},
                           {I::kDigitalDelayTimeId, linNorm(180.0, 1.0, 10000.0)},
                           {I::kDigitalFeedbackId, 1.0},
                           {I::kDigitalLimiterCharacterId, 1.0}}))
            .lasting(3.0)
            .withEchoes(0.18);
        addBursts(s, 1000.0, {0.1}, 0.03, 0.5);
    } else if (key == "feedback-max-tape") {
        // Tape Free 300 ms, feedback 120 %, saturation 80 %: the saturating tape loop.
        s.state(stateWith({{I::kModeId, modeNorm(M::Tape)},
                           {I::kTapeTimeModeId, 0.0},
                           {I::kTapeMotorSpeedId, linNorm(300.0, 20.0, 2000.0)},
                           {I::kTapeFeedbackId, 1.0},
                           {I::kTapeSaturationId, 0.8}}))
            .lasting(3.0)
            .withEchoes(0.3);
        addBursts(s, 700.0, {0.1}, 0.03, 0.5);
    } else if (key == "delay-ramp") {
        // Digital Free: delay time ramped 200 -> 450 ms under a sustained 440 Hz tone (a staircase shows as steps).
        s.state(stateWith({{I::kDigitalTimeModeId, 0.0},
                           {I::kDigitalDelayTimeId, linNorm(200.0, 1.0, 10000.0)},
                           {I::kDigitalFeedbackId, 0.3 / 1.2}}))
            .lasting(2.5)
            .input(S::toneBurst(440.0, 0.05, 2.0, 0.4), 2.05)
            .onsetAt(0.05)
            .ramp(0.5, 1.5, I::kDigitalDelayTimeId, linNorm(200.0, 1.0, 10000.0), linNorm(450.0, 1.0, 10000.0));
    } else if (key == "mix") {
        // Dry / wet: Digital Mix ramped 0 -> 1, then steps at odd offsets, under filtered noise.
        s.lasting(3.0)
            .input(S::bandNoise(21u, 0.3, 0.05, 2.7), 2.7)
            .onsetAt(0.05)
            .param(0.0, I::kDigitalMixId, 0.0)
            .ramp(0.2, 1.6, I::kDigitalMixId, 0.0, 1.0)
            .param(1.9013, I::kDigitalMixId, 0.3)
            .param(2.2219, I::kDigitalMixId, 0.75);
    } else if (key == "freeze-drones") {
        // Harmonic Drones, 3 voices a fifth apart, drift 25 %, Hold On, capture 1/2.
        s.state(stateWith({{I::kModeId, modeNorm(M::Freeze)},
                           {I::kFreezePatternTypeId, listNorm(2, 4)},
                           {I::kFreezeDroneVoiceCountId, linNorm(3.0, 1.0, 4.0)},
                           {I::kFreezeDroneIntervalId, listNorm(4, 6)},
                           {I::kFreezeDroneDriftId, 0.25},
                           {I::kFreezeCaptureLengthId, listNorm(1, 4)},
                           {I::kFreezeHoldId, 1.0}}))
            .lasting(4.0)
            .input(freezeMusic(2.5), 2.5)
            .onsetAt(0.05)
            .isStochastic();  // stochastic: PatternFreezeMode, dsp/include/krate/dsp/effects/pattern_freeze_mode.h
    } else if (key == "freeze-noise") {
        // Noise Bursts: pink, 1/8, band-pass 2 kHz with sweep.
        s.state(stateWith({{I::kModeId, modeNorm(M::Freeze)},
                           {I::kFreezePatternTypeId, 1.0},
                           {I::kFreezeNoiseColorId, listNorm(1, 8)},
                           {I::kFreezeNoiseBurstRateId, noteNorm(kNote8th)},
                           {I::kFreezeNoiseFilterTypeId, 1.0},
                           {I::kFreezeNoiseFilterCutoffId, logHzNorm(2000.0)},
                           {I::kFreezeNoiseFilterSweepId, 0.5}}))
            .lasting(4.0)
            .input(freezeMusic(2.5), 2.5)
            .onsetAt(0.05)
            .isStochastic()  // stochastic: PatternFreezeMode, dsp/include/krate/dsp/effects/pattern_freeze_mode.h
            .broad();
    } else if (key == "freeze-scatter") {
        // Granular Scatter: density, position and size jitter, grain size off their defaults.
        s.state(stateWith({{I::kModeId, modeNorm(M::Freeze)},
                           {I::kFreezePatternTypeId, listNorm(1, 4)},
                           {I::kFreezeGranularDensityId, 0.4},
                           {I::kFreezeGranularPositionJitterId, 0.5},
                           {I::kFreezeGranularSizeJitterId, 0.3},
                           {I::kFreezeGranularGrainSizeId, 0.3}}))
            .lasting(4.0)
            .input(freezeMusic(2.5), 2.5)
            .onsetAt(0.05)
            .isStochastic()  // stochastic: PatternFreezeMode, dsp/include/krate/dsp/effects/pattern_freeze_mode.h
            .broad();
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}

void nullCase(const std::string& key, std::size_t part, std::size_t parts) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::BlockNull,
                                        .scenarios = {scenario(key)},
                                        .name = "null-" + key + "-" + std::to_string(part),
                                        .slice = {part, parts}});
}
/// One rate of the rate check: the slice index is the rate's place in the scenario's list (FULL: 48, 88.2, 96, 176.4,
/// 192 kHz; BROAD: 48, 96, 192 kHz).
void rateCase(const std::string& key, const std::string& label, std::size_t index) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::Rate,
                                        .scenarios = {scenario(key)},
                                        .name = "rate" + label + "-" + key,
                                        .slice = {index, 5}});
}
void contractCase(const std::string& key, std::size_t part, std::size_t parts) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::Contract,
                                        .scenarios = {scenario(key)},
                                        .name = "contract-" + key + "-" + std::to_string(part),
                                        .slice = {part, parts}});
}
void reconfigureCase(const std::string& key) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::ReconfigureState,
                                        .scenarios = {scenario(key)},
                                        .name = "reconfigure-" + key});
}
void broadStateCase() {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::ReconfigureState,
                                        .scenarios = {scenario("tempo-sync-dotted"), scenario("freeze-noise"),
                                                      scenario("freeze-scatter")},
                                        .name = "state-broad"});
}
void presetNullCase(std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::BlockNull,
                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                        .name = "presets-null-" + std::to_string(batch)});
}
void presetRateCase(std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::Rate,
                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                        .name = "presets-rate-" + std::to_string(batch)});
}
void presetStateCase() {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, {.check = T::BlockRateCheck::ReconfigureState,
                                        .scenarios = T::factoryPresetScenarios(hooks, 0, 1),
                                        .name = "presets-state"});
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line).
#define BR_CASE(name, call) TEST_CASE("Iterum_BlockRate_" name, "[block-rate][iterum]") { call; }
#define BR_LONG(name, call) TEST_CASE("Iterum_BlockRate_" name, "[block-rate][iterum][long]") { call; }

BR_CASE("Null_default_0", nullCase("default", 0, 3))
BR_CASE("Null_default_1", nullCase("default", 1, 3))
BR_CASE("Null_default_2", nullCase("default", 2, 3))
BR_CASE("Null_automation_0", nullCase("automation", 0, 3))
BR_CASE("Null_automation_1", nullCase("automation", 1, 3))
BR_CASE("Null_automation_2", nullCase("automation", 2, 3))
BR_CASE("Null_sweep-noise_0", nullCase("sweep-noise", 0, 3))
BR_CASE("Null_sweep-noise_1", nullCase("sweep-noise", 1, 3))
BR_CASE("Null_sweep-noise_2", nullCase("sweep-noise", 2, 3))
BR_CASE("Null_transport_0", nullCase("transport", 0, 3))
BR_CASE("Null_transport_1", nullCase("transport", 1, 3))
BR_CASE("Null_transport_2", nullCase("transport", 2, 3))
BR_CASE("Null_transport-freeze_0", nullCase("transport-freeze", 0, 3))
BR_CASE("Null_transport-freeze_1", nullCase("transport-freeze", 1, 3))
BR_CASE("Null_transport-freeze_2", nullCase("transport-freeze", 2, 3))
BR_CASE("Null_mode-granular_0", nullCase("mode-granular", 0, 3))
BR_CASE("Null_mode-granular_1", nullCase("mode-granular", 1, 3))
BR_CASE("Null_mode-granular_2", nullCase("mode-granular", 2, 3))
BR_CASE("Null_mode-spectral_0", nullCase("mode-spectral", 0, 3))
BR_CASE("Null_mode-spectral_1", nullCase("mode-spectral", 1, 3))
BR_CASE("Null_mode-spectral_2", nullCase("mode-spectral", 2, 3))
BR_CASE("Null_mode-shimmer_0", nullCase("mode-shimmer", 0, 3))
BR_CASE("Null_mode-shimmer_1", nullCase("mode-shimmer", 1, 3))
BR_CASE("Null_mode-shimmer_2", nullCase("mode-shimmer", 2, 3))
BR_CASE("Null_mode-shimmer-pitch_0", nullCase("mode-shimmer-pitch", 0, 3))
BR_CASE("Null_mode-shimmer-pitch_1", nullCase("mode-shimmer-pitch", 1, 3))
BR_CASE("Null_mode-shimmer-pitch_2", nullCase("mode-shimmer-pitch", 2, 3))
BR_CASE("Null_mode-tape_0", nullCase("mode-tape", 0, 3))
BR_CASE("Null_mode-tape_1", nullCase("mode-tape", 1, 3))
BR_CASE("Null_mode-tape_2", nullCase("mode-tape", 2, 3))
BR_CASE("Null_mode-bbd_0", nullCase("mode-bbd", 0, 3))
BR_CASE("Null_mode-bbd_1", nullCase("mode-bbd", 1, 3))
BR_CASE("Null_mode-bbd_2", nullCase("mode-bbd", 2, 3))
BR_CASE("Null_mode-digital_0", nullCase("mode-digital", 0, 3))
BR_CASE("Null_mode-digital_1", nullCase("mode-digital", 1, 3))
BR_CASE("Null_mode-digital_2", nullCase("mode-digital", 2, 3))
BR_CASE("Null_mode-pingpong_0", nullCase("mode-pingpong", 0, 3))
BR_CASE("Null_mode-pingpong_1", nullCase("mode-pingpong", 1, 3))
BR_CASE("Null_mode-pingpong_2", nullCase("mode-pingpong", 2, 3))
BR_CASE("Null_mode-reverse_0", nullCase("mode-reverse", 0, 3))
BR_CASE("Null_mode-reverse_1", nullCase("mode-reverse", 1, 3))
BR_CASE("Null_mode-reverse_2", nullCase("mode-reverse", 2, 3))
BR_CASE("Null_mode-multitap_0", nullCase("mode-multitap", 0, 3))
BR_CASE("Null_mode-multitap_1", nullCase("mode-multitap", 1, 3))
BR_CASE("Null_mode-multitap_2", nullCase("mode-multitap", 2, 3))
BR_CASE("Null_mode-freeze_0", nullCase("mode-freeze", 0, 3))
BR_CASE("Null_mode-freeze_1", nullCase("mode-freeze", 1, 3))
BR_CASE("Null_mode-freeze_2", nullCase("mode-freeze", 2, 3))
BR_CASE("Null_tempo-multitap_0", nullCase("tempo-multitap", 0, 3))
BR_CASE("Null_tempo-multitap_1", nullCase("tempo-multitap", 1, 3))
BR_CASE("Null_tempo-multitap_2", nullCase("tempo-multitap", 2, 3))
BR_CASE("Null_tempo-sync-dotted_0", nullCase("tempo-sync-dotted", 0, 1))
BR_CASE("Null_feedback-max_0", nullCase("feedback-max", 0, 3))
BR_CASE("Null_feedback-max_1", nullCase("feedback-max", 1, 3))
BR_CASE("Null_feedback-max_2", nullCase("feedback-max", 2, 3))
BR_CASE("Null_feedback-max-tape_0", nullCase("feedback-max-tape", 0, 3))
BR_CASE("Null_feedback-max-tape_1", nullCase("feedback-max-tape", 1, 3))
BR_CASE("Null_feedback-max-tape_2", nullCase("feedback-max-tape", 2, 3))
BR_CASE("Null_delay-ramp_0", nullCase("delay-ramp", 0, 3))
BR_CASE("Null_delay-ramp_1", nullCase("delay-ramp", 1, 3))
BR_CASE("Null_delay-ramp_2", nullCase("delay-ramp", 2, 3))
BR_CASE("Null_mix_0", nullCase("mix", 0, 3))
BR_CASE("Null_mix_1", nullCase("mix", 1, 3))
BR_CASE("Null_mix_2", nullCase("mix", 2, 3))
BR_CASE("Null_freeze-drones_0", nullCase("freeze-drones", 0, 3))
BR_CASE("Null_freeze-drones_1", nullCase("freeze-drones", 1, 3))
BR_CASE("Null_freeze-drones_2", nullCase("freeze-drones", 2, 3))
BR_CASE("Null_freeze-noise_0", nullCase("freeze-noise", 0, 1))
BR_CASE("Null_freeze-scatter_0", nullCase("freeze-scatter", 0, 1))

BR_CASE("Rate48_default", rateCase("default", "48", 0))
BR_LONG("Rate88_default", rateCase("default", "88", 1))
BR_LONG("Rate96_default", rateCase("default", "96", 2))
BR_LONG("Rate176_default", rateCase("default", "176", 3))
BR_CASE("Rate192_default", rateCase("default", "192", 4))
BR_CASE("Rate48_automation", rateCase("automation", "48", 0))
BR_LONG("Rate88_automation", rateCase("automation", "88", 1))
BR_LONG("Rate96_automation", rateCase("automation", "96", 2))
BR_LONG("Rate176_automation", rateCase("automation", "176", 3))
BR_CASE("Rate192_automation", rateCase("automation", "192", 4))
BR_CASE("Rate48_sweep-noise", rateCase("sweep-noise", "48", 0))
BR_LONG("Rate88_sweep-noise", rateCase("sweep-noise", "88", 1))
BR_LONG("Rate96_sweep-noise", rateCase("sweep-noise", "96", 2))
BR_LONG("Rate176_sweep-noise", rateCase("sweep-noise", "176", 3))
BR_CASE("Rate192_sweep-noise", rateCase("sweep-noise", "192", 4))
BR_CASE("Rate48_transport", rateCase("transport", "48", 0))
BR_LONG("Rate88_transport", rateCase("transport", "88", 1))
BR_LONG("Rate96_transport", rateCase("transport", "96", 2))
BR_LONG("Rate176_transport", rateCase("transport", "176", 3))
BR_CASE("Rate192_transport", rateCase("transport", "192", 4))
BR_CASE("Rate48_transport-freeze", rateCase("transport-freeze", "48", 0))
BR_LONG("Rate88_transport-freeze", rateCase("transport-freeze", "88", 1))
BR_LONG("Rate96_transport-freeze", rateCase("transport-freeze", "96", 2))
BR_LONG("Rate176_transport-freeze", rateCase("transport-freeze", "176", 3))
BR_CASE("Rate192_transport-freeze", rateCase("transport-freeze", "192", 4))
BR_CASE("Rate48_mode-granular", rateCase("mode-granular", "48", 0))
BR_LONG("Rate88_mode-granular", rateCase("mode-granular", "88", 1))
BR_LONG("Rate96_mode-granular", rateCase("mode-granular", "96", 2))
BR_LONG("Rate176_mode-granular", rateCase("mode-granular", "176", 3))
BR_CASE("Rate192_mode-granular", rateCase("mode-granular", "192", 4))
BR_CASE("Rate48_mode-spectral", rateCase("mode-spectral", "48", 0))
BR_LONG("Rate88_mode-spectral", rateCase("mode-spectral", "88", 1))
BR_LONG("Rate96_mode-spectral", rateCase("mode-spectral", "96", 2))
BR_LONG("Rate176_mode-spectral", rateCase("mode-spectral", "176", 3))
BR_CASE("Rate192_mode-spectral", rateCase("mode-spectral", "192", 4))
BR_CASE("Rate48_mode-shimmer", rateCase("mode-shimmer", "48", 0))
BR_LONG("Rate88_mode-shimmer", rateCase("mode-shimmer", "88", 1))
BR_LONG("Rate96_mode-shimmer", rateCase("mode-shimmer", "96", 2))
BR_LONG("Rate176_mode-shimmer", rateCase("mode-shimmer", "176", 3))
BR_CASE("Rate192_mode-shimmer", rateCase("mode-shimmer", "192", 4))
BR_CASE("Rate48_mode-shimmer-pitch", rateCase("mode-shimmer-pitch", "48", 0))
BR_LONG("Rate88_mode-shimmer-pitch", rateCase("mode-shimmer-pitch", "88", 1))
BR_LONG("Rate96_mode-shimmer-pitch", rateCase("mode-shimmer-pitch", "96", 2))
BR_LONG("Rate176_mode-shimmer-pitch", rateCase("mode-shimmer-pitch", "176", 3))
BR_CASE("Rate192_mode-shimmer-pitch", rateCase("mode-shimmer-pitch", "192", 4))
BR_CASE("Rate48_mode-tape", rateCase("mode-tape", "48", 0))
BR_LONG("Rate88_mode-tape", rateCase("mode-tape", "88", 1))
BR_LONG("Rate96_mode-tape", rateCase("mode-tape", "96", 2))
BR_LONG("Rate176_mode-tape", rateCase("mode-tape", "176", 3))
BR_CASE("Rate192_mode-tape", rateCase("mode-tape", "192", 4))
BR_CASE("Rate48_mode-bbd", rateCase("mode-bbd", "48", 0))
BR_LONG("Rate88_mode-bbd", rateCase("mode-bbd", "88", 1))
BR_LONG("Rate96_mode-bbd", rateCase("mode-bbd", "96", 2))
BR_LONG("Rate176_mode-bbd", rateCase("mode-bbd", "176", 3))
BR_CASE("Rate192_mode-bbd", rateCase("mode-bbd", "192", 4))
BR_CASE("Rate48_mode-digital", rateCase("mode-digital", "48", 0))
BR_LONG("Rate88_mode-digital", rateCase("mode-digital", "88", 1))
BR_LONG("Rate96_mode-digital", rateCase("mode-digital", "96", 2))
BR_LONG("Rate176_mode-digital", rateCase("mode-digital", "176", 3))
BR_CASE("Rate192_mode-digital", rateCase("mode-digital", "192", 4))
BR_CASE("Rate48_mode-pingpong", rateCase("mode-pingpong", "48", 0))
BR_LONG("Rate88_mode-pingpong", rateCase("mode-pingpong", "88", 1))
BR_LONG("Rate96_mode-pingpong", rateCase("mode-pingpong", "96", 2))
BR_LONG("Rate176_mode-pingpong", rateCase("mode-pingpong", "176", 3))
BR_CASE("Rate192_mode-pingpong", rateCase("mode-pingpong", "192", 4))
BR_CASE("Rate48_mode-reverse", rateCase("mode-reverse", "48", 0))
BR_LONG("Rate88_mode-reverse", rateCase("mode-reverse", "88", 1))
BR_LONG("Rate96_mode-reverse", rateCase("mode-reverse", "96", 2))
BR_LONG("Rate176_mode-reverse", rateCase("mode-reverse", "176", 3))
BR_CASE("Rate192_mode-reverse", rateCase("mode-reverse", "192", 4))
BR_CASE("Rate48_mode-multitap", rateCase("mode-multitap", "48", 0))
BR_LONG("Rate88_mode-multitap", rateCase("mode-multitap", "88", 1))
BR_LONG("Rate96_mode-multitap", rateCase("mode-multitap", "96", 2))
BR_LONG("Rate176_mode-multitap", rateCase("mode-multitap", "176", 3))
BR_CASE("Rate192_mode-multitap", rateCase("mode-multitap", "192", 4))
BR_CASE("Rate48_mode-freeze", rateCase("mode-freeze", "48", 0))
BR_LONG("Rate88_mode-freeze", rateCase("mode-freeze", "88", 1))
BR_LONG("Rate96_mode-freeze", rateCase("mode-freeze", "96", 2))
BR_LONG("Rate176_mode-freeze", rateCase("mode-freeze", "176", 3))
BR_CASE("Rate192_mode-freeze", rateCase("mode-freeze", "192", 4))
BR_CASE("Rate48_tempo-multitap", rateCase("tempo-multitap", "48", 0))
BR_LONG("Rate88_tempo-multitap", rateCase("tempo-multitap", "88", 1))
BR_LONG("Rate96_tempo-multitap", rateCase("tempo-multitap", "96", 2))
BR_LONG("Rate176_tempo-multitap", rateCase("tempo-multitap", "176", 3))
BR_CASE("Rate192_tempo-multitap", rateCase("tempo-multitap", "192", 4))
BR_CASE("Rate48_tempo-sync-dotted", rateCase("tempo-sync-dotted", "48", 0))
BR_LONG("Rate96_tempo-sync-dotted", rateCase("tempo-sync-dotted", "96", 1))
BR_CASE("Rate192_tempo-sync-dotted", rateCase("tempo-sync-dotted", "192", 2))
BR_CASE("Rate48_feedback-max", rateCase("feedback-max", "48", 0))
BR_LONG("Rate88_feedback-max", rateCase("feedback-max", "88", 1))
BR_LONG("Rate96_feedback-max", rateCase("feedback-max", "96", 2))
BR_LONG("Rate176_feedback-max", rateCase("feedback-max", "176", 3))
BR_CASE("Rate192_feedback-max", rateCase("feedback-max", "192", 4))
BR_CASE("Rate48_feedback-max-tape", rateCase("feedback-max-tape", "48", 0))
BR_LONG("Rate88_feedback-max-tape", rateCase("feedback-max-tape", "88", 1))
BR_LONG("Rate96_feedback-max-tape", rateCase("feedback-max-tape", "96", 2))
BR_LONG("Rate176_feedback-max-tape", rateCase("feedback-max-tape", "176", 3))
BR_CASE("Rate192_feedback-max-tape", rateCase("feedback-max-tape", "192", 4))
BR_CASE("Rate48_delay-ramp", rateCase("delay-ramp", "48", 0))
BR_LONG("Rate88_delay-ramp", rateCase("delay-ramp", "88", 1))
BR_LONG("Rate96_delay-ramp", rateCase("delay-ramp", "96", 2))
BR_LONG("Rate176_delay-ramp", rateCase("delay-ramp", "176", 3))
BR_CASE("Rate192_delay-ramp", rateCase("delay-ramp", "192", 4))
BR_CASE("Rate48_mix", rateCase("mix", "48", 0))
BR_LONG("Rate88_mix", rateCase("mix", "88", 1))
BR_LONG("Rate96_mix", rateCase("mix", "96", 2))
BR_LONG("Rate176_mix", rateCase("mix", "176", 3))
BR_CASE("Rate192_mix", rateCase("mix", "192", 4))
BR_CASE("Rate48_freeze-drones", rateCase("freeze-drones", "48", 0))
BR_LONG("Rate88_freeze-drones", rateCase("freeze-drones", "88", 1))
BR_LONG("Rate96_freeze-drones", rateCase("freeze-drones", "96", 2))
BR_LONG("Rate176_freeze-drones", rateCase("freeze-drones", "176", 3))
BR_CASE("Rate192_freeze-drones", rateCase("freeze-drones", "192", 4))
BR_CASE("Rate48_freeze-noise", rateCase("freeze-noise", "48", 0))
BR_LONG("Rate96_freeze-noise", rateCase("freeze-noise", "96", 1))
BR_CASE("Rate192_freeze-noise", rateCase("freeze-noise", "192", 2))
BR_CASE("Rate48_freeze-scatter", rateCase("freeze-scatter", "48", 0))
BR_LONG("Rate96_freeze-scatter", rateCase("freeze-scatter", "96", 1))
BR_CASE("Rate192_freeze-scatter", rateCase("freeze-scatter", "192", 2))

BR_CASE("Contract_default_0", contractCase("default", 0, 3))
BR_CASE("Contract_default_1", contractCase("default", 1, 3))
BR_CASE("Contract_default_2", contractCase("default", 2, 3))
BR_CASE("Contract_automation_0", contractCase("automation", 0, 3))
BR_CASE("Contract_automation_1", contractCase("automation", 1, 3))
BR_CASE("Contract_automation_2", contractCase("automation", 2, 3))
BR_CASE("Contract_sweep-noise_0", contractCase("sweep-noise", 0, 2))
BR_CASE("Contract_sweep-noise_1", contractCase("sweep-noise", 1, 2))
BR_CASE("Contract_transport_0", contractCase("transport", 0, 3))
BR_CASE("Contract_transport_1", contractCase("transport", 1, 3))
BR_CASE("Contract_transport_2", contractCase("transport", 2, 3))
BR_CASE("Contract_transport-freeze_0", contractCase("transport-freeze", 0, 2))
BR_CASE("Contract_transport-freeze_1", contractCase("transport-freeze", 1, 2))
BR_CASE("Contract_mode-granular_0", contractCase("mode-granular", 0, 3))
BR_CASE("Contract_mode-granular_1", contractCase("mode-granular", 1, 3))
BR_CASE("Contract_mode-granular_2", contractCase("mode-granular", 2, 3))
BR_CASE("Contract_mode-spectral_0", contractCase("mode-spectral", 0, 3))
BR_CASE("Contract_mode-spectral_1", contractCase("mode-spectral", 1, 3))
BR_CASE("Contract_mode-spectral_2", contractCase("mode-spectral", 2, 3))
BR_CASE("Contract_mode-shimmer_0", contractCase("mode-shimmer", 0, 3))
BR_CASE("Contract_mode-shimmer_1", contractCase("mode-shimmer", 1, 3))
BR_CASE("Contract_mode-shimmer_2", contractCase("mode-shimmer", 2, 3))
BR_CASE("Contract_mode-tape_0", contractCase("mode-tape", 0, 2))
BR_CASE("Contract_mode-tape_1", contractCase("mode-tape", 1, 2))
BR_CASE("Contract_mode-bbd_0", contractCase("mode-bbd", 0, 2))
BR_CASE("Contract_mode-bbd_1", contractCase("mode-bbd", 1, 2))
BR_CASE("Contract_mode-digital_0", contractCase("mode-digital", 0, 2))
BR_CASE("Contract_mode-digital_1", contractCase("mode-digital", 1, 2))
BR_CASE("Contract_mode-pingpong_0", contractCase("mode-pingpong", 0, 2))
BR_CASE("Contract_mode-pingpong_1", contractCase("mode-pingpong", 1, 2))
BR_CASE("Contract_mode-reverse_0", contractCase("mode-reverse", 0, 2))
BR_CASE("Contract_mode-reverse_1", contractCase("mode-reverse", 1, 2))
BR_CASE("Contract_mode-multitap_0", contractCase("mode-multitap", 0, 2))
BR_CASE("Contract_mode-multitap_1", contractCase("mode-multitap", 1, 2))
BR_CASE("Contract_mode-freeze_0", contractCase("mode-freeze", 0, 3))
BR_CASE("Contract_mode-freeze_1", contractCase("mode-freeze", 1, 3))
BR_CASE("Contract_mode-freeze_2", contractCase("mode-freeze", 2, 3))
BR_CASE("Contract_tempo-multitap_0", contractCase("tempo-multitap", 0, 2))
BR_CASE("Contract_tempo-multitap_1", contractCase("tempo-multitap", 1, 2))
BR_CASE("Contract_feedback-max_0", contractCase("feedback-max", 0, 1))
BR_CASE("Contract_feedback-max-tape_0", contractCase("feedback-max-tape", 0, 1))
BR_CASE("Contract_delay-ramp_0", contractCase("delay-ramp", 0, 2))
BR_CASE("Contract_delay-ramp_1", contractCase("delay-ramp", 1, 2))
BR_CASE("Contract_mix_0", contractCase("mix", 0, 2))
BR_CASE("Contract_mix_1", contractCase("mix", 1, 2))
BR_CASE("Contract_freeze-drones_0", contractCase("freeze-drones", 0, 2))
BR_CASE("Contract_freeze-drones_1", contractCase("freeze-drones", 1, 2))

BR_CASE("Reconfigure_default", reconfigureCase("default"))
BR_CASE("Reconfigure_automation", reconfigureCase("automation"))
BR_CASE("Reconfigure_sweep-noise", reconfigureCase("sweep-noise"))
BR_CASE("Reconfigure_transport", reconfigureCase("transport"))
BR_CASE("Reconfigure_transport-freeze", reconfigureCase("transport-freeze"))
BR_CASE("Reconfigure_mode-granular", reconfigureCase("mode-granular"))
BR_CASE("Reconfigure_mode-spectral", reconfigureCase("mode-spectral"))
BR_CASE("Reconfigure_mode-shimmer", reconfigureCase("mode-shimmer"))
BR_CASE("Reconfigure_mode-shimmer-pitch", reconfigureCase("mode-shimmer-pitch"))
BR_CASE("Reconfigure_mode-tape", reconfigureCase("mode-tape"))
BR_CASE("Reconfigure_mode-bbd", reconfigureCase("mode-bbd"))
BR_CASE("Reconfigure_mode-digital", reconfigureCase("mode-digital"))
BR_CASE("Reconfigure_mode-pingpong", reconfigureCase("mode-pingpong"))
BR_CASE("Reconfigure_mode-reverse", reconfigureCase("mode-reverse"))
BR_CASE("Reconfigure_mode-multitap", reconfigureCase("mode-multitap"))
BR_CASE("Reconfigure_mode-freeze", reconfigureCase("mode-freeze"))
BR_CASE("Reconfigure_tempo-multitap", reconfigureCase("tempo-multitap"))
BR_CASE("Reconfigure_feedback-max", reconfigureCase("feedback-max"))
BR_CASE("Reconfigure_feedback-max-tape", reconfigureCase("feedback-max-tape"))
BR_CASE("Reconfigure_delay-ramp", reconfigureCase("delay-ramp"))
BR_CASE("Reconfigure_mix", reconfigureCase("mix"))
BR_CASE("Reconfigure_freeze-drones", reconfigureCase("freeze-drones"))
BR_CASE("State_broad", broadStateCase())

BR_LONG("Presets_Null_0", presetNullCase(0, 8))
BR_LONG("Presets_Null_1", presetNullCase(1, 8))
BR_LONG("Presets_Null_2", presetNullCase(2, 8))
BR_LONG("Presets_Null_3", presetNullCase(3, 8))
BR_LONG("Presets_Null_4", presetNullCase(4, 8))
BR_LONG("Presets_Null_5", presetNullCase(5, 8))
BR_LONG("Presets_Null_6", presetNullCase(6, 8))
BR_LONG("Presets_Null_7", presetNullCase(7, 8))
BR_LONG("Presets_Rate_0", presetRateCase(0, 8))
BR_LONG("Presets_Rate_1", presetRateCase(1, 8))
BR_LONG("Presets_Rate_2", presetRateCase(2, 8))
BR_LONG("Presets_Rate_3", presetRateCase(3, 8))
BR_LONG("Presets_Rate_4", presetRateCase(4, 8))
BR_LONG("Presets_Rate_5", presetRateCase(5, 8))
BR_LONG("Presets_Rate_6", presetRateCase(6, 8))
BR_LONG("Presets_Rate_7", presetRateCase(7, 8))
BR_CASE("Presets_State", presetStateCase())

// Hidden: renders every scenario of this file and every factory preset at 44.1 kHz / 512 and writes
// iterum-fingerprint.csv into $BLOCK_RATE_FINGERPRINT_DIR (a REFERENCE-SOUND task runs it before and after its fix).
TEST_CASE("Iterum_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint][iterum]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all;
    for (const std::string key : {"default", "automation", "sweep-noise", "transport", "transport-freeze", "mode-granular", "mode-spectral", "mode-shimmer", "mode-shimmer-pitch", "mode-tape", "mode-bbd", "mode-digital", "mode-pingpong", "mode-reverse", "mode-multitap", "mode-freeze", "tempo-multitap", "tempo-sync-dotted", "feedback-max", "feedback-max-tape", "delay-ramp", "mix", "freeze-drones", "freeze-noise", "freeze-scatter"}) all.push_back(scenario(key));
    for (auto& s : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(s));
    T::writeReferenceFingerprint(hooks, all);
}

}} // namespace KRATE_UNITY_ID
#undef ITERUM_BLOCK_RATE_BASELINE
#undef BR_CASE
#undef BR_LONG
