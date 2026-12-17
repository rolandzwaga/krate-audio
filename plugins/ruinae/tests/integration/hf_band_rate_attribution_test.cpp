// ==============================================================================
// Ruinae: which stage carries the 12.47-16 kHz band difference across rates (BR-181)
// ==============================================================================
// Block-rate audit task T5.37, part A. The real Processor renders each state below
// at 44.1, 96 and 192 kHz (512-sample blocks), and the block-rate probe's 24 bands
// (40 Hz-16 kHz, tests/test_helpers/block_rate_probe.h) give, per state and rate,
// the top band (from 12.47 kHz) difference vs 44.1 kHz and the band distance:
//   1  default patch (OSC A PolyBLEP saw)
//   2  as 1, OSC A Sine (no edges: isolates the oscillator)
//   3  as 1, voice filter cutoff at its maximum (Ruinae has no filter bypass)
//   4  the probe's fx-delay-digital and fx-delay-pingpong states, saw and Sine
//   5  the probe's fx-reverb-plate state, saw and Sine
// The table is the attribution record (printed with -s); the case asserts bar B4
// only: every state renders, finite and not silent. Read state 2 against state 1:
// a Sine row near 0 dB with a saw row of several dB puts the difference in the
// oscillator; a delay / reverb Sine row is that stage's own share.
//
// The patches of states 4 and 5 are those of plugins/ruinae/tests/unit/block_rate_test.cpp
// (basePatch, delayPatch, the fx-reverb-plate patch and the staccato notes), repeated
// here because that file keeps them in an anonymous namespace.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/dropdown_mappings.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace R = Ruinae;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<R::Controller, R::Processor>;
using Steinberg::Vst::ParamID;
using Patch = std::vector<std::pair<ParamID, double>>;

constexpr int kA3 = 57;  // 220 Hz

double idx(int index, int count) { return count > 1 ? static_cast<double>(index) / static_cast<double>(count - 1) : 0.0; }
double envNorm(double ms) { return std::cbrt(std::clamp(ms, 0.0, 10000.0) / 10000.0); }
double polyNorm(int voices) { return static_cast<double>(voices - 1) / 15.0; }
double delayTimeNorm(double ms) { return (ms - 1.0) / 4999.0; }
double feedbackNorm(double fb) { return fb / 1.2; }

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "ruinae";
    return hooks;
}

/// block_rate_test.cpp's basePatch: OSC A saw only, filter open-ish, Clean distortion, every effect off, 8 voices.
Patch basePatch() {
    return {
        {R::kMasterGainId, 0.5},
        {R::kVoiceModeId, 0.0},
        {R::kPolyphonyId, polyNorm(8)},
        {R::kSoftLimitId, 1.0},
        {R::kWidthId, 0.5},
        {R::kSpreadId, 0.0},
        {R::kOscATypeId, 0.0},
        {R::kOscAWaveformId, idx(1, R::kOscWaveformCount)},  // Saw
        {R::kOscALevelId, 1.0},
        {R::kOscATuneId, 0.5},
        {R::kOscAFineId, 0.5},
        {R::kOscBLevelId, 0.0},
        {R::kMixerModeId, 0.0},
        {R::kMixerPositionId, 0.0},
        {R::kFilterTypeId, 0.0},
        {R::kFilterCutoffId, 0.6},
        {R::kFilterResonanceId, 0.3},
        {R::kFilterEnvAmountId, 0.7},
        {R::kFilterEnvAttackId, envNorm(30)},
        {R::kFilterEnvDecayId, envNorm(300)},
        {R::kFilterEnvSustainId, 0.3},
        {R::kFilterKeyTrackId, 0.0},
        {R::kDistortionTypeId, 0.0},
        {R::kDistortionMixId, 1.0},
        {R::kTranceGateEnabledId, 0.0},
        {R::kAmpEnvAttackId, envNorm(5)},
        {R::kAmpEnvDecayId, envNorm(200)},
        {R::kAmpEnvSustainId, 1.0},
        {R::kAmpEnvReleaseId, envNorm(100)},
        {R::kDelayEnabledId, 0.0},
        {R::kReverbEnabledId, 0.0},
        {R::kModulationTypeId, 0.0},
        {R::kHarmonizerEnabledId, 0.0},
        {R::kGlobalFilterEnabledId, 0.0},
        {R::kSettingsTuningReferenceId, 0.5},
        {R::kSettingsPitchBendRangeId, 2.0 / 24.0},
        {R::kSettingsVelocityCurveId, 0.0},
        {R::kArpOperatingModeId, 0.0},
    };
}

Patch with(Patch p, const Patch& extra) {
    p.insert(p.end(), extra.begin(), extra.end());
    return p;
}

Patch delayPatch(int type) {
    return {{R::kDelayEnabledId, 1.0},
            {R::kDelayTypeId, idx(type, R::kDelayTypeCount)},
            {R::kDelayMixId, 0.4},
            {R::kDelaySyncId, 0.0},
            {R::kDelayTimeId, delayTimeNorm(300.0)},
            {R::kDelayFeedbackId, feedbackNorm(0.45)}};
}

const Patch kPlate{{R::kReverbEnabledId, 1.0}, {R::kReverbTypeId, 0.0}, {R::kReverbMixId, 0.4}};
const Patch kSine{{R::kOscAWaveformId, idx(0, R::kOscWaveformCount)}};

/// The processor state with `patch` applied at offset 0 of one 64-sample block at 44.1 kHz (later points of one ID win).
std::string stateFor(const Patch& patch) {
    const Hooks hooks = makeHooks();
    D::Instance<R::Controller, R::Processor> donor(hooks);
    REQUIRE(donor.configure(44100.0, 512));
    T::ProbeScenario s;
    s.lasting(64.0 / 44100.0);
    for (const auto& [id, v] : patch) s.param(0.0, id, v);
    const D::Timeline tl = D::buildTimeline(s, 44100.0, {}, {});
    (void)donor.play(tl, s, D::fixedPlan(64));
    std::string chunk = donor.saveState();
    REQUIRE_FALSE(chunk.empty());
    return chunk;
}

struct State {
    std::string name;
    std::string chunk;  // empty: the plugin's defaults
    bool staccato;      // the probe's fx scenarios: two 40 ms notes over 2.5 / 3 s; else A3 held 1.2 s over 2.5 s
    double seconds;
};

}  // namespace

TEST_CASE("Ruinae_HfBandRateAttribution", "[ruinae][sample_rate][attribution]") {
    const std::vector<State> states{
        {.name = "1 default (PolyBLEP saw)", .chunk = "", .staccato = false, .seconds = 2.5},
        {.name = "2 default, OSC A Sine", .chunk = stateFor(kSine), .staccato = false, .seconds = 2.5},
        {.name = "3 default, filter cutoff max", .chunk = stateFor({{R::kFilterCutoffId, 1.0}}), .staccato = false, .seconds = 2.5},
        {.name = "4 fx-delay-digital saw", .chunk = stateFor(with(basePatch(), delayPatch(0))), .staccato = true, .seconds = 2.5},
        {.name = "4 fx-delay-digital Sine", .chunk = stateFor(with(with(basePatch(), delayPatch(0)), kSine)), .staccato = true, .seconds = 2.5},
        {.name = "4 fx-delay-pingpong saw", .chunk = stateFor(with(basePatch(), delayPatch(2))), .staccato = true, .seconds = 2.5},
        {.name = "4 fx-delay-pingpong Sine", .chunk = stateFor(with(with(basePatch(), delayPatch(2)), kSine)), .staccato = true, .seconds = 2.5},
        {.name = "5 fx-reverb-plate saw", .chunk = stateFor(with(basePatch(), kPlate)), .staccato = true, .seconds = 3.0},
        {.name = "5 fx-reverb-plate Sine", .chunk = stateFor(with(with(basePatch(), kPlate), kSine)), .staccato = true, .seconds = 3.0},
    };
    constexpr std::array<double, 3> kRates{44100.0, 96000.0, 192000.0};
    const Hooks hooks = makeHooks();

    std::string table = "state | rate | top band (12.47 kHz) vs 44.1k dB | band distance dB\n";
    std::size_t rendered = 0;
    for (const auto& st : states) {
        T::ProbeScenario s;
        s.named(st.name).lasting(st.seconds).state(st.chunk);
        if (st.staccato) {
            s.note(0.1, kA3, 0.9f, 0.04).note(0.9, 64, 0.8f, 0.04);
        } else {
            s.note(0.1, kA3, 0.8f, 1.2);
        }
        std::vector<double> ref;
        for (const double sr : kRates) {
            const D::Timeline tl = D::buildTimeline(s, sr, {}, {});
            const D::Render r = D::freshRender(hooks, s, tl, sr, D::fixedPlan(512));
            INFO(st.name << " at " << sr << " Hz");
            REQUIRE_FALSE(r.stateRefused);
            REQUIRE_FALSE(r.setupRefused);
            CHECK(r.processErrors == 0);
            CHECK(r.nonFinite == 0u);
            CHECK(r.peak() > 1e-4);
            const D::Features f = D::extractFeatures(r, s, false);
            REQUIRE(f.bandsDb.size() == static_cast<std::size_t>(D::kNumBands));
            ++rendered;
            if (ref.empty()) {
                ref = f.bandsDb;
                continue;
            }
            double s2 = 0.0;
            for (std::size_t b = 0; b < ref.size(); ++b) {
                const double d = f.bandsDb[b] - ref[b];
                s2 += d * d;
            }
            const double top = f.bandsDb.back() - ref.back();
            table += st.name + " | " + D::fmt(sr / 1000.0, 4) + "k | " + D::fmt(top, 3) + " | " +
                     D::fmt(std::sqrt(s2 / D::kNumBands), 3) + "\n";
        }
    }
    WARN(table);
    CHECK(rendered == states.size() * kRates.size());
}

}} // namespace KRATE_UNITY_ID
