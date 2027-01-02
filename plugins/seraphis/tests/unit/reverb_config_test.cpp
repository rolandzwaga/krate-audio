// ==============================================================================
// Seraphis - the reverb as the plugin configures it (Seraphis audit T1.11)
// ==============================================================================
// makeSeraphisReverbConfig() decides which of AetherReverb's prepare-time options Seraphis runs with. These cases
// prepare the reverb with exactly that configuration and measure what it does to a pure tone: an option that is fixed
// in the DSP header but not switched on here is still audible in the plugin.
// ==============================================================================

#include "engine/seraphis_engine_config.h"

#include <krate/dsp/effects/aether_reverb.h>
#include <krate/dsp/primitives/fft.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

constexpr double kTwoPiD = 6.283185307179586;
constexpr double kRate = 48000.0;
constexpr double kToneHz = 440.0;
constexpr std::size_t kBlock = 512;
constexpr std::size_t kFftSize = 65536;
constexpr double kBinHz = kRate / static_cast<double>(kFftSize);

[[nodiscard]] std::unique_ptr<Krate::DSP::AetherReverb> makeWetReverb() {
    auto reverb = std::make_unique<Krate::DSP::AetherReverb>();
    reverb->prepare(kRate, Seraphis::makeSeraphisReverbConfig(Seraphis::kMaxBlockSamples));
    reverb->setMix(1.0f);
    return reverb;
}

/// 440 Hz over [from, to) seconds, silence elsewhere; returns the left output over `seconds`.
[[nodiscard]] std::vector<float> renderTone(Krate::DSP::AetherReverb& reverb, double from, double to,
                                            double seconds) {
    const auto total = static_cast<std::size_t>(seconds * kRate);
    const auto first = static_cast<std::size_t>(from * kRate);
    const auto last = static_cast<std::size_t>(to * kRate);
    std::vector<float> in(total, 0.0f);
    for (std::size_t i = first; i < std::min(last, total); ++i) {
        in[i] = static_cast<float>(
            0.5 * std::sin(kTwoPiD * kToneHz * static_cast<double>(i - first) / kRate));
    }
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    for (std::size_t at = 0; at < total; at += kBlock) {
        reverb.processStereoBlock(in.data() + at, in.data() + at, left.data() + at, right.data() + at,
                                  std::min(kBlock, total - at));
    }
    return left;
}

/// The power spectrum of `count` Hann-windowed samples, zero-padded to kFftSize.
[[nodiscard]] std::vector<double> powerSpectrum(const float* x, std::size_t count) {
    std::vector<float> frame(kFftSize, 0.0f);
    for (std::size_t i = 0; i < count; ++i) {
        const double w =
            0.5 - 0.5 * std::cos(kTwoPiD * static_cast<double>(i) / static_cast<double>(count));
        frame[i] = static_cast<float>(w * static_cast<double>(x[i]));
    }
    Krate::DSP::FFT fft;
    fft.prepare(kFftSize);
    std::vector<Krate::DSP::Complex> bins(fft.numBins());
    fft.forward(frame.data(), bins.data());
    std::vector<double> power(bins.size(), 0.0);
    for (std::size_t b = 0; b < bins.size(); ++b) {
        const double m = bins[b].magnitude();
        power[b] = m * m;
    }
    return power;
}

// SER-005: without the per-sample glide every moving delay line jumps once per 64 samples, a 750 Hz staircase that
// puts inharmonic buzz around each partial. Everything but the mix is at its default.
TEST_CASE("Seraphis_ReverbTail_HasNoControlRateStaircase", "[seraphis][aether][.][parked]") {
    constexpr double kSeconds = 30.0;
    constexpr double kAwayHz = 250.0;
    constexpr double kLimitDb = -50.0;
    auto reverb = makeWetReverb();
    const std::vector<float> wet = renderTone(*reverb, 0.0, kSeconds, kSeconds);

    double sumDb = 0.0;
    double worstDb = -300.0;
    int windows = 0;
    const auto end = static_cast<std::size_t>(28.0 * kRate);
    for (auto at = static_cast<std::size_t>(4.0 * kRate); at + kFftSize <= end; at += kFftSize) {
        const std::vector<double> power = powerSpectrum(wet.data() + at, kFftSize);
        double total = 0.0;
        double away = 0.0;
        for (std::size_t b = 0; b < power.size(); ++b) {
            total += power[b];
            if (std::abs(static_cast<double>(b) * kBinHz - kToneHz) > kAwayHz) {
                away += power[b];
            }
        }
        REQUIRE(total > 0.0);
        const double db = 10.0 * std::log10(away / total + 1.0e-30);
        sumDb += db;
        worstDb = std::max(worstDb, db);
        ++windows;
    }
    REQUIRE(windows >= 16);
    const double meanDb = sumDb / windows;
    INFO("energy more than 250 Hz away from the 440 Hz tone: mean " << meanDb << " dB, worst " << worstDb
                                                                     << " dB over " << windows << " windows");
    CHECK(meanDb < kLimitDb);
}

// SER-001 in the plugin's own configuration, at the shipped Size Breath: a burst still rings at its own pitch one
// second later, wherever in the 20 s breath it falls. (The DSP case AetherReverb_SizeBreath_KeepsTailInTune switches
// the option on by hand; this one fails when Seraphis does not.)
TEST_CASE("Seraphis_ReverbTail_StaysInTuneWhileItBreathes", "[seraphis][aether][.][parked]") {
    constexpr int kBursts = 10;
    constexpr double kLimitCents = 30.0;
    constexpr double kReadSeconds = 0.2;
    double worst = 0.0;
    double worstStart = 0.0;
    for (int b = 0; b < kBursts; ++b) {
        const double start = 2.0 * b;
        auto reverb = makeWetReverb();
        reverb->setModDepth(0.0f);
        reverb->setDimensionalityTideDepth(0.0f);
        const double readFrom = start + 1.5;
        const std::vector<float> wet = renderTone(*reverb, start, start + 0.5, readFrom + kReadSeconds + 0.01);
        const std::vector<double> power =
            powerSpectrum(wet.data() + static_cast<std::size_t>(readFrom * kRate),
                          static_cast<std::size_t>(kReadSeconds * kRate));
        const auto lo = static_cast<std::ptrdiff_t>(80.0 / kBinHz);
        const auto hi = static_cast<std::ptrdiff_t>(3000.0 / kBinHz);
        const auto best = std::max_element(power.begin() + lo, power.begin() + hi);
        const double heardHz = static_cast<double>(best - power.begin()) * kBinHz;  // a bin is 2.9 cents
        const double cents = 1200.0 * std::log2(heardHz / kToneHz);
        if (std::abs(cents) > std::abs(worst)) {
            worst = cents;
            worstStart = start;
        }
    }
    INFO("the tail of the burst at " << worstStart << " s is " << worst << " cents from 440 Hz one second later");
    CHECK(std::abs(worst) <= kLimitCents);
}

}} // namespace KRATE_UNITY_ID
