// ==============================================================================
// Sample-rate test: ShimmerDelay loop gain, decay and stereo correlation
// ==============================================================================
// Layer 4: DSP Effect Tests
// Block-rate audit T5.36 (BR-167; specs/block-rate-audit/tasks/T5.36.md).
// Iterum's Shimmer mode (ShimmerDelay, default PitchMode::PitchSync) must do the
// same thing in physical units at every rate (bars B2 / B3): the per-echo loop
// gain and the -40 dB time within 2 % of 44.1 kHz, the L/R correlation within
// 0.05. The SECTIONs (a) to (d) change one setting each; they are the
// attribution record of the audit task and print their numbers without gating.
// The gated loop gain and -40 dB time are the median over kPlacements burst
// starts spread over 1 ms, at every rate (T5.51 run-5 ruling, user 2026-12-07):
// moving the burst a few samples moves a single reading by several percent. The
// ungated SECTIONs print the reading of the burst at 0.05 s.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/effects/shimmer_delay.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr std::size_t kBlock = 512;
constexpr int kEchoes = 6;
constexpr int kPlacements = 32;  // burst starts 0.05 s + j / 32 ms, j = 0..31

struct ShimmerRateSettings {
    bool simpleMode = false;
    float diffusionSizePercent = 60.0f;
    bool filterOn = true;
    float semitones = 12.0f;
    float cents = 7.0f;
};

struct ShimmerRateReading {
    std::array<double, kEchoes> echoDb{};
    double loopGainDb = 0.0;  // mean of echoDb[k + 1] - echoDb[k]
    double minus40Ms = -1.0;  // loudest echo to the last crossing of its level - 40 dB, interpolated between echoes
    double correlation = 0.0; // L/R over 0.3 - 2.0 s
};

/// Probe settings (delay 300 ms, shimmer mix 80 %, feedback 0.5, filter at 8 kHz,
/// 100 % wet), a 20 ms 1 kHz Hann burst at burstSec, 3 s in blocks of 512. The
/// echo windows follow the burst; the correlation window stays at 0.3 - 2.0 s.
ShimmerRateReading renderShimmer(double fs, const ShimmerRateSettings& s, double burstSec) {
    ShimmerDelay shimmer;
    shimmer.prepare(fs, kBlock, 5000.0f);
    shimmer.setDelayTimeMs(300.0f);
    if (s.simpleMode)
        shimmer.setPitchMode(PitchMode::Simple);
    shimmer.setPitchSemitones(s.semitones);
    shimmer.setPitchCents(s.cents);
    shimmer.setShimmerMix(80.0f);
    shimmer.setFeedbackAmount(0.5f);
    shimmer.setDiffusionSize(s.diffusionSizePercent);
    shimmer.setFilterEnabled(s.filterOn);
    shimmer.setFilterCutoff(8000.0f);
    shimmer.setDryWetMix(100.0f);
    shimmer.snapParameters();

    const auto total = static_cast<std::size_t>(std::llround(3.0 * fs));
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    const auto burstStart = static_cast<std::size_t>(std::llround(burstSec * fs));
    const auto burstLen = static_cast<std::size_t>(std::llround(0.02 * fs));
    for (std::size_t n = 0; n < burstLen; ++n) {
        const double t = static_cast<double>(n) / fs;
        const double win = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(n) /
                                                static_cast<double>(burstLen - 1));
        const auto v = static_cast<float>(0.5 * win * std::sin(2.0 * std::numbers::pi * 1000.0 * t));
        left[burstStart + n] = v;
        right[burstStart + n] = v;
    }

    BlockContext ctx;
    ctx.sampleRate = fs;
    ctx.blockSize = kBlock;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    for (std::size_t pos = 0; pos < total; pos += kBlock) {
        const std::size_t len = std::min(kBlock, total - pos);
        shimmer.process(left.data() + pos, right.data() + pos, len, ctx);
    }

    // Prefix sums of the stereo power (L^2 + R^2) / 2.
    std::vector<double> cum(total + 1, 0.0);
    for (std::size_t n = 0; n < total; ++n) {
        const double l = left[n];
        const double r = right[n];
        cum[n + 1] = cum[n] + 0.5 * (l * l + r * r);
    }
    const auto toSample = [&](double sec) {
        return static_cast<std::size_t>(std::clamp<long long>(std::llround(sec * fs), 0,
                                                              static_cast<long long>(total)));
    };
    const auto rmsDb = [&](double fromSec, double toSec) {
        const std::size_t a = toSample(fromSec);
        const std::size_t b = toSample(toSec);
        const double ms = b > a ? (cum[b] - cum[a]) / static_cast<double>(b - a) : 0.0;
        return 10.0 * std::log10(ms + 1e-30);
    };

    ShimmerRateReading out;
    for (int k = 1; k <= kEchoes; ++k) {
        const double centre = burstSec + 0.3 * static_cast<double>(k);
        out.echoDb[static_cast<std::size_t>(k - 1)] = rmsDb(centre - 0.05, centre + 0.05);
    }
    double sum = 0.0;
    for (int k = 0; k + 1 < kEchoes; ++k)
        sum += out.echoDb[static_cast<std::size_t>(k) + 1] - out.echoDb[static_cast<std::size_t>(k)];
    out.loopGainDb = sum / static_cast<double>(kEchoes - 1);

    // -40 dB time (T5.51 ruling: the crossing is interpolated between echo
    // levels, so it is not quantised by the 300 ms echo period). Echo k's level
    // is the peak of the 20 ms RMS envelope (one value per millisecond) within
    // 150 ms of its nominal time burstSec + 0.3 k s; the time runs from the loudest
    // echo to the last point where the line through the echo levels crosses
    // that level - 40 dB.
    constexpr int kEnvelopeEchoes = 9;
    std::array<double, kEnvelopeEchoes> echoPeakDb{};
    for (int k = 1; k <= kEnvelopeEchoes; ++k) {
        const double centre = burstSec + 0.3 * static_cast<double>(k);
        double peak = -1e300;
        for (int ms = -150; ms < 150; ++ms) {
            const double c = centre + static_cast<double>(ms) * 0.001;
            peak = std::max(peak, rmsDb(c - 0.01, c + 0.01));
        }
        echoPeakDb[static_cast<std::size_t>(k - 1)] = peak;
    }
    const auto loudest = static_cast<std::size_t>(std::max_element(echoPeakDb.begin(), echoPeakDb.end()) -
                                                  echoPeakDb.begin());
    const double threshold = echoPeakDb[loudest] - 40.0;
    std::size_t last = loudest;
    for (std::size_t k = loudest; k < echoPeakDb.size(); ++k)
        if (echoPeakDb[k] >= threshold)
            last = k;
    if (last + 1 < echoPeakDb.size()) {
        const double above = echoPeakDb[last];
        const double below = echoPeakDb[last + 1];
        const double fraction = (above - threshold) / (above - below);
        out.minus40Ms = 300.0 * (static_cast<double>(last - loudest) + fraction);
    }

    double lr = 0.0;
    double ll = 0.0;
    double rr = 0.0;
    for (std::size_t n = toSample(0.3); n < toSample(2.0); ++n) {
        lr += static_cast<double>(left[n]) * right[n];
        ll += static_cast<double>(left[n]) * left[n];
        rr += static_cast<double>(right[n]) * right[n];
    }
    out.correlation = (ll > 0.0 && rr > 0.0) ? lr / std::sqrt(ll * rr) : 0.0;
    return out;
}

/// Median of the kPlacements values (the mean of the two middle ones)
double median(std::array<double, kPlacements> v) {
    std::sort(v.begin(), v.end());
    return 0.5 * (v[kPlacements / 2 - 1] + v[kPlacements / 2]);
}

/// The reading at 0.05 s, with its loop gain and -40 dB time replaced by the
/// medians over the kPlacements burst starts
ShimmerRateReading renderShimmerMedian(double fs, const ShimmerRateSettings& s) {
    std::array<double, kPlacements> gain{};
    std::array<double, kPlacements> minus40{};
    ShimmerRateReading first;
    for (int j = 0; j < kPlacements; ++j) {
        const ShimmerRateReading m = renderShimmer(fs, s, 0.05 + 0.001 * static_cast<double>(j) / kPlacements);
        if (j == 0)
            first = m;
        gain[static_cast<std::size_t>(j)] = m.loopGainDb;
        minus40[static_cast<std::size_t>(j)] = m.minus40Ms;
    }
    first.loopGainDb = median(gain);
    first.minus40Ms = median(minus40);
    return first;
}

} // namespace

TEST_CASE("ShimmerDelay_LoopGainAndCorrelationAreRateIndependent", "[effects][shimmer][sample_rate]") {
    ShimmerRateSettings settings;
    std::string label = "full setting";
    bool gate = false;
    SECTION("full setting") {
        gate = true;
    }
    SECTION("(a) PitchMode::Simple") {
        settings.simpleMode = true;
        label = "(a) PitchMode::Simple";
    }
    SECTION("(b) diffusion size 0") {
        settings.diffusionSizePercent = 0.0f;
        label = "(b) diffusion size 0";
    }
    SECTION("(c) filter off") {
        settings.filterOn = false;
        label = "(c) filter off";
    }
    SECTION("(d) pitch 0 st 0 ct") {
        settings.semitones = 0.0f;
        settings.cents = 0.0f;
        label = "(d) pitch 0 st 0 ct";
    }

    std::array<ShimmerRateReading, kRates.size()> reading{};
    for (std::size_t r = 0; r < kRates.size(); ++r)
        reading[r] = gate ? renderShimmerMedian(kRates[r], settings) : renderShimmer(kRates[r], settings, 0.05);

    const ShimmerRateReading& ref = reading[0];
    for (std::size_t r = 0; r < kRates.size(); ++r) {
        const ShimmerRateReading& m = reading[r];
        const bool gainOk = std::abs(m.loopGainDb - ref.loopGainDb) <= 0.02 * std::abs(ref.loopGainDb);
        const bool timeOk = m.minus40Ms > 0.0 && std::abs(m.minus40Ms - ref.minus40Ms) <= 0.02 * ref.minus40Ms;
        const bool corrOk = std::abs(m.correlation - ref.correlation) <= 0.05;
        std::printf("Shimmer %s @ %.1f kHz: echoes dB [%.2f %.2f %.2f %.2f %.2f %.2f], loop gain %.3f dB/echo "
                    "(%+.2f %%), -40 dB time %.0f ms (%+.2f %%), correlation %.4f (%+.4f)%s\n",
                    label.c_str(), kRates[r] / 1000.0, m.echoDb[0], m.echoDb[1], m.echoDb[2], m.echoDb[3],
                    m.echoDb[4], m.echoDb[5], m.loopGainDb,
                    100.0 * (m.loopGainDb - ref.loopGainDb) / std::abs(ref.loopGainDb), m.minus40Ms,
                    100.0 * (m.minus40Ms - ref.minus40Ms) / ref.minus40Ms, m.correlation,
                    m.correlation - ref.correlation, (gainOk && timeOk && corrOk) ? "" : "  OUTSIDE BARS");
        if (!gate)
            continue;
        INFO("rate " << kRates[r] << " Hz: loop gain " << m.loopGainDb << " dB vs " << ref.loopGainDb
                     << ", -40 dB time " << m.minus40Ms << " ms vs " << ref.minus40Ms << ", correlation "
                     << m.correlation << " vs " << ref.correlation);
        CHECK(ref.minus40Ms > 0.0);
        CHECK(gainOk);
        CHECK(timeOk);
        CHECK(corrOk);
    }
}

}} // namespace KRATE_UNITY_ID
