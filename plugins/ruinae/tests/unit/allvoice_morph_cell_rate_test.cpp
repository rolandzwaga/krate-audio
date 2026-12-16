// ==============================================================================
// BR-049: AllVoice Morph Position across the 64-sample engine mod cell, at six rates
// ==============================================================================
// The global ModulationEngine is evaluated once per 64-sample cell and its
// AllVoiceMorphPosition offset is held for the whole cell, so an LFO routed to
// All Voice Morph crossfades Osc A / Osc B in a staircase whose step rate is
// fs / 64 (689 Hz at 44.1 kHz, 3 kHz at 192 kHz). This case measures whether
// that moves the probe's 24 band levels by more than the B2 bar (1.5 dB) against
// the 44.1 kHz render (specs/block-rate-audit/tasks/T5.46.md).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "engine/ruinae_engine.h"
#include "test_helpers/block_rate_probe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kAvmRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr size_t kAvmBlock = 512;
constexpr double kAvmRenderSeconds = 2.0;
constexpr double kAvmFromSeconds = 0.5;
constexpr double kAvmBandBarDb = 1.5;  // B2: band_distance_db

struct AvmRender {
    std::vector<float> left;
    std::vector<float> right;
};

/// One sustained A3, Osc A saw, Osc B sine, CrossfadeMix at 0.5, LFO1 sine at
/// @p lfoHz routed to AllVoiceMorphPosition at @p amount; filter opened and the
/// effects off so nothing masks the 689 Hz / 3 kHz sidebands.
AvmRender renderAllVoiceMorph(double fs, float lfoHz, float amount) {
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(fs, kAvmBlock);
    engine->setOscAType(OscType::PolyBLEP);
    engine->setOscBType(OscType::PolyBLEP);
    engine->setOscAParam(OscParam::Waveform, static_cast<float>(OscWaveform::Sawtooth));
    engine->setOscBParam(OscParam::Waveform, static_cast<float>(OscWaveform::Sine));
    engine->setMixMode(MixMode::CrossfadeMix);
    engine->setMixPosition(0.5f);
    engine->setFilterCutoff(20000.0f);
    engine->setGlobalFilterEnabled(false);
    engine->setDelayEnabled(false);
    engine->setReverbEnabled(false);
    engine->setPhaserEnabled(false);
    engine->setHarmonizerEnabled(false);
    engine->setGlobalLFO1Waveform(Waveform::Sine);
    engine->setGlobalLFO1Rate(lfoHz);
    engine->setGlobalModRoute(0, ModSource::LFO1, RuinaeModDest::AllVoiceMorphPosition, amount);
    engine->noteOn(57, 100);  // A3, 220 Hz

    const auto total = static_cast<size_t>(std::llround(kAvmRenderSeconds * fs));
    AvmRender r;
    r.left.assign(total, 0.0f);
    r.right.assign(total, 0.0f);
    for (size_t pos = 0; pos < total;) {
        const size_t n = std::min(kAvmBlock, total - pos);
        engine->processBlock(r.left.data() + pos, r.right.data() + pos, n);
        pos += n;
    }
    return r;
}

/// The block-rate probe's 24 band levels (40 Hz to 16 kHz) over [0.5 s, 2.0 s).
std::vector<double> avmBandsDb(const AvmRender& r, double fs) {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const std::vector<std::vector<float>> chans{r.left, r.right};
    const auto from = static_cast<size_t>(std::llround(kAvmFromSeconds * fs));
    return D::bandEnergiesDb(D::energySpectrum(chans, 2, fs, from, r.left.size()));
}

/// RMS distance between two band vectors, the probe's band_distance_db.
double avmBandDistanceDb(const std::vector<double>& a, const std::vector<double>& b) {
    double s2 = 0.0;
    for (size_t i = 0; i < a.size(); ++i) s2 += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt(s2 / static_cast<double>(a.size()));
}

/// The probe's band index holding @p hz.
size_t avmBandOf(double hz) {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const double ratio = std::pow(D::kBandHiHz / D::kBandLoHz, 1.0 / D::kNumBands);
    const int b = static_cast<int>(std::floor(std::log(hz / D::kBandLoHz) / std::log(ratio)));
    return static_cast<size_t>(std::clamp(b, 0, D::kNumBands - 1));
}

/// Renders the scenario at the six rates and returns the band distance per rate
/// to the 44.1 kHz render, printing the table.
std::array<double, kAvmRates.size()> measureAllVoiceMorph(float lfoHz, float amount) {
    std::array<double, kAvmRates.size()> dist{};
    std::vector<double> ref;
    const size_t b689 = avmBandOf(689.0);
    const size_t b3k = avmBandOf(3000.0);
    std::printf("\n[BR-049] LFO1 %.0f Hz -> AllVoice Morph, amount %.1f\n", static_cast<double>(lfoHz),
                static_cast<double>(amount));
    for (size_t k = 0; k < kAvmRates.size(); ++k) {
        const double fs = kAvmRates[k];
        const AvmRender r = renderAllVoiceMorph(fs, lfoHz, amount);
        if (k == 0) {
            // Sanity: a non-silent render; the per-0.1 s RMS shows the crossfade moving.
            const auto win = static_cast<size_t>(std::llround(0.1 * fs));
            std::printf("  44.1k per-0.1 s RMS (dBFS):");
            double loudest = 0.0;
            for (size_t w = 0; w + win <= r.left.size(); w += win) {
                double s2 = 0.0;
                for (size_t i = w; i < w + win; ++i)
                    s2 += static_cast<double>(r.left[i]) * r.left[i] + static_cast<double>(r.right[i]) * r.right[i];
                const double rms = std::sqrt(s2 / static_cast<double>(2 * win));
                loudest = std::max(loudest, rms);
                std::printf(" %.2f", 20.0 * std::log10(std::max(rms, 1e-12)));
            }
            std::printf("\n");
            REQUIRE(loudest > 1e-3);
        }
        const std::vector<double> bands = avmBandsDb(r, fs);
        if (k == 0) ref = bands;
        dist[k] = avmBandDistanceDb(bands, ref);
        std::printf("  %6.1f kHz  band_distance %.3f dB  band@689Hz %+.3f dB  band@3kHz %+.3f dB  bands:",
                    fs / 1000.0, dist[k], bands[b689] - ref[b689], bands[b3k] - ref[b3k]);
        for (double v : bands) std::printf(" %.2f", v);
        std::printf("\n");
    }
    return dist;
}

}  // namespace

// BR-049 is an accepted exception under ruling R2 (a), 2026-12-06: Ruinae's 64-sample cell stays fixed in samples. Run by name to re-measure.
TEST_CASE("Ruinae_AllVoiceMorphStaircaseIsRateInvariant", "[.][ruinae][block-rate][rate][BR-049]") {
    for (const float lfoHz : {5.0f, 50.0f}) {
        // Control first: with the route at amount 0 every rate must already pass,
        // or a failure below is not BR-049's.
        const auto control = measureAllVoiceMorph(lfoHz, 0.0f);
        const auto routed = measureAllVoiceMorph(lfoHz, 1.0f);
        for (size_t k = 0; k < kAvmRates.size(); ++k) {
            INFO("LFO " << lfoHz << " Hz at " << kAvmRates[k] << " Hz");
            CHECK(control[k] <= kAvmBandBarDb);
            CHECK(routed[k] <= kAvmBandBarDb);
        }
    }
}

}} // namespace KRATE_UNITY_ID
