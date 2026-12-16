// ==============================================================================
// Oversampling Global Limit Tests (User Story 3)
// ==============================================================================
// Tests for the global oversampling limit parameter that caps all bands to a
// maximum factor regardless of their computed recommendation.
//
// Reference: specs/009-intelligent-oversampling/spec.md
// Tasks: T11.045, T11.046, T11.047, T11.048, T11.049, T11.049b
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/band_processor.h"
#include "dsp/distortion_types.h"
#include "dsp/morph_node.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/primitives/oversampler.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Disrumpo;

// =============================================================================
// T11.045/T11.046: Global limit 1x forces all bands to 1x
// =============================================================================

TEST_CASE("BandProcessor: global limit 1x forces all types to 1x",
          "[oversampling][limit][FR-005][FR-006][FR-007][FR-008]") {

    BandProcessor bp;
    bp.prepare(44100.0, 512);
    bp.setMaxOversampleFactor(1);

    SECTION("4x and 8x types clamped to 1x") {
        bp.setDistortionType(DistortionType::HardClip);
        CHECK(bp.getOversampleFactor() == 1);

        bp.setDistortionType(DistortionType::Fuzz);
        CHECK(bp.getOversampleFactor() == 1);

        bp.setDistortionType(DistortionType::SineFold);
        CHECK(bp.getOversampleFactor() == 1);
    }

    SECTION("2x types clamped to 1x") {
        bp.setDistortionType(DistortionType::Fractal);
        CHECK(bp.getOversampleFactor() == 1);

        bp.setDistortionType(DistortionType::Tube);
        CHECK(bp.getOversampleFactor() == 1);

        bp.setDistortionType(DistortionType::Chaos);
        CHECK(bp.getOversampleFactor() == 1);
    }

    SECTION("1x types unaffected") {
        bp.setDistortionType(DistortionType::Bitcrush);
        CHECK(bp.getOversampleFactor() == 1);

        bp.setDistortionType(DistortionType::Aliasing);
        CHECK(bp.getOversampleFactor() == 1);
    }
}

// =============================================================================
// T11.047: Global limit 2x clamps 4x types to 2x
// =============================================================================

TEST_CASE("BandProcessor: global limit 2x clamps 4x types to 2x",
          "[oversampling][limit][FR-007]") {

    BandProcessor bp;
    bp.prepare(44100.0, 512);
    bp.setMaxOversampleFactor(2);

    SECTION("4x and 8x types clamped to 2x") {
        bp.setDistortionType(DistortionType::HardClip);
        CHECK(bp.getOversampleFactor() == 2);

        bp.setDistortionType(DistortionType::Fuzz);
        CHECK(bp.getOversampleFactor() == 2);

        bp.setDistortionType(DistortionType::SergeFold);
        CHECK(bp.getOversampleFactor() == 2);
    }

    SECTION("2x types unaffected") {
        bp.setDistortionType(DistortionType::Fractal);
        CHECK(bp.getOversampleFactor() == 2);

        bp.setDistortionType(DistortionType::Tube);
        CHECK(bp.getOversampleFactor() == 2);
    }

    SECTION("1x types unaffected") {
        bp.setDistortionType(DistortionType::Bitcrush);
        CHECK(bp.getOversampleFactor() == 1);
    }
}

// =============================================================================
// T11.048: Global limit 8x (default, user ruling 2026-11-10) does not affect any type
// =============================================================================

TEST_CASE("BandProcessor: global limit 8x (default) allows full range",
          "[oversampling][limit][FR-008]") {

    BandProcessor bp;
    bp.prepare(44100.0, 512);
    // Default limit is 8x, equal to the processor's Oversample Max default (D-134; 4x until
    // the drive re-stage ruling 2026-11-10)
    CHECK(bp.getMaxOversampleFactor() == 8);

    bp.setDistortionType(DistortionType::Tape);
    CHECK(bp.getOversampleFactor() == 8);

    bp.setDistortionType(DistortionType::HardClip);
    CHECK(bp.getOversampleFactor() == 4);

    bp.setDistortionType(DistortionType::Tube);
    CHECK(bp.getOversampleFactor() == 2);

    bp.setDistortionType(DistortionType::Bitcrush);
    CHECK(bp.getOversampleFactor() == 1);
}

// =============================================================================
// T11.049: Limit changes during processing re-clamp all bands
// =============================================================================

TEST_CASE("BandProcessor: changing limit during processing re-clamps factor",
          "[oversampling][limit][FR-015][FR-016]") {

    BandProcessor bp;
    bp.prepare(44100.0, 512);

    SECTION("lowering limit re-clamps active factor") {
        bp.setDistortionType(DistortionType::HardClip);
        CHECK(bp.getOversampleFactor() == 4);

        // Lower limit to 2x
        bp.setMaxOversampleFactor(2);
        CHECK(bp.getOversampleFactor() == 2);

        // Lower limit to 1x
        bp.setMaxOversampleFactor(1);
        CHECK(bp.getOversampleFactor() == 1);
    }

    SECTION("raising limit restores recommended factor") {
        bp.setMaxOversampleFactor(1);
        bp.setDistortionType(DistortionType::HardClip);
        CHECK(bp.getOversampleFactor() == 1);

        // Raise limit to 4x
        bp.setMaxOversampleFactor(4);
        CHECK(bp.getOversampleFactor() == 4);
    }

    SECTION("limit change respects current type") {
        bp.setDistortionType(DistortionType::Tube);
        CHECK(bp.getOversampleFactor() == 2);

        // Setting limit to 4x should not increase Tube beyond 2x
        bp.setMaxOversampleFactor(4);
        CHECK(bp.getOversampleFactor() == 2);

        // Setting limit to 1x should clamp
        bp.setMaxOversampleFactor(1);
        CHECK(bp.getOversampleFactor() == 1);
    }

    SECTION("limit change with morph active") {
        // Setup morph between 2x and 4x types
        std::array<MorphNode, kMaxMorphNodes> nodes = {{
            MorphNode(0, 0.0f, 0.0f, DistortionType::Tube),    // 2x
            MorphNode(1, 1.0f, 0.0f, DistortionType::HardClip),    // 4x
            MorphNode(2, 0.0f, 1.0f, DistortionType::Tube),
            MorphNode(3, 1.0f, 1.0f, DistortionType::HardClip)
        }};
        bp.setMorphNodes(nodes, 2);
        bp.setMorphMode(MorphMode::Linear1D);

        // Position toward HardClip (4x)
        bp.setMorphPosition(1.0f, 0.0f);
        CHECK(bp.getOversampleFactor() == 4);

        // Clamp to 2x
        bp.setMaxOversampleFactor(2);
        CHECK(bp.getOversampleFactor() == 2);

        // Restore
        bp.setMaxOversampleFactor(8);
        CHECK(bp.getOversampleFactor() == 4);
    }
}

// =============================================================================
// T11.049b: Rapid limit automation test
// =============================================================================

TEST_CASE("BandProcessor: rapid limit parameter changes",
          "[oversampling][limit][FR-015]") {

    BandProcessor bp;
    bp.prepare(44100.0, 512);
    bp.setDistortionType(DistortionType::HardClip);

    SECTION("rapid toggling between limits does not crash") {
        std::array<float, 64> left{};
        std::array<float, 64> right{};
        for (size_t i = 0; i < 64; ++i) {
            left[i] = 0.5f;
            right[i] = 0.5f;
        }

        // Simulate rapid automation: 4x -> 2x -> 4x -> 1x -> 4x
        for (int cycle = 0; cycle < 10; ++cycle) {
            bp.setMaxOversampleFactor(4);
            bp.processBlock(left.data(), right.data(), 64);

            bp.setMaxOversampleFactor(2);
            bp.processBlock(left.data(), right.data(), 64);

            bp.setMaxOversampleFactor(1);
            bp.processBlock(left.data(), right.data(), 64);
        }

        // Should not crash; verify factor is correct after settling
        bp.setMaxOversampleFactor(4);
        // Process enough blocks for any crossfade to complete
        for (int i = 0; i < 20; ++i) {
            bp.processBlock(left.data(), right.data(), 64);
        }
        CHECK(bp.getOversampleFactor() == 4);
    }
}

// =============================================================================
// Block-rate audit T9.43 (RULE-1210-OPEN-DISRUMPO-OS-CLOCK-HOST-RELATIVE): a capped or 1x band
// folds back the same at every host rate
// =============================================================================
// The block-rate probe's os-1x / os-2x / os-4x stimulus (plugins/disrumpo/tests/unit/block_rate_test.cpp,
// oversampleScenario: a 100 Hz - 12 kHz sweep, then a 1 kHz tone burst) through one band, drive 5, at the
// probe's B2 bars against 44.1 kHz (band distance <= 1.5 dB, centroid <= 5 %, RMS within 0.5 dB), read with
// the probe's own spectrum (BlockRateProbeDetail::energySpectrum / bandEnergiesDb / centroidHz).

namespace {

namespace BRD = Krate::TestSupport::BlockRateProbeDetail;

constexpr double kT943Seconds = 1.7;
constexpr size_t kT943Block = 512;

/// The os-1x stimulus at @p sr (the probe's sweep, and the 1 kHz burst written out here: the probe's
/// toneBurst() registers its frequency for the probe's own pitch reads).
std::vector<float> t943Input(double sr) {
    const auto sweep = Krate::TestSupport::ProbeSignals::sweep(100.0, 12000.0, 0.05, 1.25, 0.4);
    const auto n = static_cast<size_t>(std::llround(kT943Seconds * sr));
    std::vector<float> x(n);
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sr;
        double burst = 0.0;
        if (t >= 1.4 && t < 1.7) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * (t - 1.4) / 0.3);
            burst = 0.5 * w * std::sin(2.0 * std::numbers::pi * 1000.0 * (t - 1.4));
        }
        x[i] = sweep(0, 0, t) + static_cast<float>(burst);
    }
    return x;
}

/// A band prepared at @p sr, capped at @p cap, running @p type at drive 5, mix 1.
void t943Configure(BandProcessor& bp, double sr, int cap, DistortionType type) {
    bp.prepare(sr, kT943Block);
    bp.setMaxOversampleFactor(cap);
    bp.setDistortionType(type);
    DistortionCommonParams common;
    common.drive = 5.0f;
    common.mix = 1.0f;
    bp.setDistortionCommonParams(common);
}

struct T943Features {
    std::vector<double> bandsDb;
    double centroidHz = 0.0;
    double rmsDb = 0.0;
};

T943Features t943Features(const std::vector<float>& l, const std::vector<float>& r, double sr) {
    const std::vector<std::vector<float>> chans{l, r};
    const auto sp = BRD::energySpectrum(chans, 2, sr, 0, l.size());
    double s2 = 0.0;
    for (size_t i = 0; i < l.size(); ++i) {
        s2 += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
    }
    return {.bandsDb = BRD::bandEnergiesDb(sp),
            .centroidHz = BRD::centroidHz(sp),
            .rmsDb = BRD::toDb(std::sqrt(s2 / (2.0 * static_cast<double>(l.size()))))};
}

/// The band at @p sr as the plugin runs it.
T943Features t943Render(double sr, int cap, DistortionType type) {
    BandProcessor bp;
    t943Configure(bp, sr, cap, type);
    std::vector<float> l = t943Input(sr);
    std::vector<float> r = l;
    for (size_t at = 0; at < l.size(); at += kT943Block) {
        bp.processBlock(l.data() + at, r.data() + at, std::min(kT943Block, l.size() - at));
    }
    return t943Features(l, r, sr);
}

/// VERIFY-FIRST prototype (test-only): the band at 44.1 kHz inside a 2x divisor at @p sr = 88.2 kHz, the
/// host-rate input decimated to 44.1 kHz by an Oversampler<2, 2>'s downsample stage and the band output
/// interpolated back by its upsample stage.
T943Features t943DivisorPrototype(double sr, int cap, DistortionType type) {
    const double base = sr / 2.0;
    BandProcessor bp;
    t943Configure(bp, base, cap, type);
    Krate::DSP::Oversampler<2, 2> divisor;
    divisor.prepare(base, kT943Block / 2, Krate::DSP::OversamplingQuality::Economy,
                    Krate::DSP::OversamplingMode::ZeroLatency);
    std::vector<float> l = t943Input(sr);
    l.resize(l.size() - l.size() % kT943Block);
    std::vector<float> r = l;
    std::array<float, kT943Block / 2> lowL{};
    std::array<float, kT943Block / 2> lowR{};
    for (size_t at = 0; at < l.size(); at += kT943Block) {
        divisor.downsample(l.data() + at, lowL.data(), kT943Block / 2, 0);
        divisor.downsample(r.data() + at, lowR.data(), kT943Block / 2, 1);
        bp.processBlock(lowL.data(), lowR.data(), kT943Block / 2);
        divisor.upsample(lowL.data(), l.data() + at, kT943Block / 2, 0);
        divisor.upsample(lowR.data(), r.data() + at, kT943Block / 2, 1);
    }
    return t943Features(l, r, sr);
}

struct T943Rows {
    double bandDistanceDb = 0.0;
    double centroidPct = 0.0;
    double rmsDb = 0.0;
};

T943Rows t943Compare(const T943Features& here, const T943Features& ref) {
    double s2 = 0.0;
    for (size_t b = 0; b < here.bandsDb.size(); ++b) {
        const double d = here.bandsDb[b] - ref.bandsDb[b];
        s2 += d * d;
    }
    return {.bandDistanceDb = std::sqrt(s2 / static_cast<double>(here.bandsDb.size())),
            .centroidPct = ref.centroidHz > 0.0 ? 100.0 * (here.centroidHz - ref.centroidHz) / ref.centroidHz : 0.0,
            .rmsDb = here.rmsDb - ref.rmsDb};
}

}  // namespace

TEST_CASE("BandProcessor T9.43: a 2x divisor around a 44.1 kHz band at 88.2 kHz folds back like 44.1 kHz "
          "(VERIFY-FIRST prototype)",
          "[disrumpo][oversampling][limit][block-rate-T9.43]") {
    const auto ref = t943Render(44100.0, 1, DistortionType::SineFold);
    const auto proto = t943Compare(t943DivisorPrototype(88200.0, 1, DistortionType::SineFold), ref);
    const auto band = t943Compare(t943Render(88200.0, 1, DistortionType::SineFold), ref);
    std::printf("T9.43 SineFold cap 1x at 88.2k vs 44.1k: prototype band %.2f dB centroid %.1f %% rms %.2f dB; "
                "the band %.2f dB centroid %.1f %% rms %.2f dB\n",
                proto.bandDistanceDb, proto.centroidPct, proto.rmsDb, band.bandDistanceDb, band.centroidPct,
                band.rmsDb);
    CHECK(proto.bandDistanceDb <= 1.5);
    CHECK(std::fabs(proto.centroidPct) <= 5.0);
    CHECK(std::fabs(proto.rmsDb) <= 0.5);
}

TEST_CASE("BandProcessor T9.43: a capped or 1x band folds back at 88.2 - 192 kHz as at 44.1 kHz",
          "[disrumpo][oversampling][limit][block-rate-T9.43]") {
    struct Setting {
        int cap;
        DistortionType type;
    };
    for (const Setting s : {Setting{1, DistortionType::SineFold}, Setting{2, DistortionType::SineFold},
                            Setting{4, DistortionType::SineFold}, Setting{8, DistortionType::Bitcrush}}) {
        const auto ref = t943Render(44100.0, s.cap, s.type);
        for (const double sr : {88200.0, 96000.0, 176400.0, 192000.0}) {
            const auto rows = t943Compare(t943Render(sr, s.cap, s.type), ref);
            INFO(getTypeName(s.type) << " cap " << s.cap << "x at " << sr << " Hz vs 44.1 kHz: band "
                                     << rows.bandDistanceDb << " dB, centroid " << rows.centroidPct << " %, rms "
                                     << rows.rmsDb << " dB");
            CHECK(rows.bandDistanceDb <= 1.5);
            CHECK(std::fabs(rows.centroidPct) <= 5.0);
            CHECK(std::fabs(rows.rmsDb) <= 0.5);
        }
    }
}

}} // namespace KRATE_UNITY_ID
