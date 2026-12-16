// ==============================================================================
// Sample-rate test: PitchSyncGranularShifter pitch
// ==============================================================================
// Layer 2: DSP Processor Tests
// Block-rate audit T5.36 (BR-167; specs/block-rate-audit/tasks/T5.36.md).
// The shifted pitch of PitchSync mode is a function of the input and the shift,
// never of the sample rate (bars B2 / B3: within 3 cents of the 44.1 kHz render
// and of the definition at every rate).
//
// The pitch is read off a Hann-windowed DTFT evaluated on the grid of an 8x
// zero-padded FFT (bin spacing 1 / (8 T)), with parabolic interpolation on the
// dB magnitude. Krate::DSP::FFT stops at 8192 points, too short for an 8x
// padded 1 s window at 192 kHz, so the bins are summed directly.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/processors/pitch_shift_processor.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <numbers>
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

/// |DTFT| in dB of the windowed signal @p xw at @p hz.
double dtftDb(const std::vector<double>& xw, double fs, double hz) {
    const double w = 2.0 * std::numbers::pi * hz / fs;
    const std::complex<double> rot(std::cos(w), -std::sin(w));
    std::complex<double> ph(1.0, 0.0);
    std::complex<double> acc(0.0, 0.0);
    for (double v : xw) {
        acc += v * ph;
        ph *= rot;
    }
    return 20.0 * std::log10(std::abs(acc) + 1e-30);
}

/// Strongest frequency of @p x[start, start + len) in [loHz, hiHz]: Hann window,
/// an 8x zero-padded bin grid, parabolic interpolation on the dB magnitude.
double peakHz(const std::vector<float>& x, std::size_t start, std::size_t len, double fs, double loHz,
              double hiHz) {
    std::vector<double> xw(len);
    for (std::size_t n = 0; n < len; ++n) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(n) /
                                                static_cast<double>(len - 1));
        xw[n] = static_cast<double>(x[start + n]) * win;
    }
    const double df = fs / (8.0 * static_cast<double>(len));
    const auto kLo = static_cast<long>(std::floor(loHz / df));
    const auto kHi = static_cast<long>(std::ceil(hiHz / df));
    long best = kLo;
    double bestDb = -1e300;
    std::vector<double> db(static_cast<std::size_t>(kHi - kLo + 1));
    for (long k = kLo; k <= kHi; ++k) {
        const double v = dtftDb(xw, fs, static_cast<double>(k) * df);
        db[static_cast<std::size_t>(k - kLo)] = v;
        if (v > bestDb) {
            bestDb = v;
            best = k;
        }
    }
    double delta = 0.0;
    if (best > kLo && best < kHi) {
        const double a = db[static_cast<std::size_t>(best - kLo - 1)];
        const double b = db[static_cast<std::size_t>(best - kLo)];
        const double c = db[static_cast<std::size_t>(best - kLo) + 1];
        const double den = a - 2.0 * b + c;
        if (den != 0.0)
            delta = std::clamp(0.5 * (a - c) / den, -0.5, 0.5);
    }
    return (static_cast<double>(best) + delta) * df;
}

double centsBetween(double hz, double refHz) {
    return 1200.0 * std::log2(hz / refHz);
}

/// +12 st +7 ct on a sustained 220 Hz sine, 2 s in blocks of 512; the output
/// pitch over 0.5 - 1.5 s.
double shiftedPitchHz(double fs) {
    PitchShiftProcessor shifter;
    shifter.prepare(fs, kBlock);
    shifter.setMode(PitchMode::PitchSync);
    shifter.setSemitones(12.0f);
    shifter.setCents(7.0f);
    const auto total = static_cast<std::size_t>(std::llround(2.0 * fs));
    std::vector<float> in(total);
    std::vector<float> out(total, 0.0f);
    for (std::size_t n = 0; n < total; ++n)
        in[n] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(n) / fs));
    for (std::size_t pos = 0; pos < total; pos += kBlock) {
        const std::size_t len = std::min(kBlock, total - pos);
        shifter.process(in.data() + pos, out.data() + pos, len);
    }
    const auto start = static_cast<std::size_t>(std::llround(0.5 * fs));
    const auto len = static_cast<std::size_t>(std::llround(1.0 * fs));
    return peakHz(out, start, len, fs, 420.0, 465.0);
}

} // namespace

TEST_CASE("PitchSync_ShiftedPitchIsRateIndependent", "[processors][pitch_shift][pitch_sync][sample_rate]") {
    const double definitionHz = 440.0 * std::pow(2.0, 7.0 / 1200.0);
    std::array<double, kRates.size()> hz{};
    for (std::size_t r = 0; r < kRates.size(); ++r)
        hz[r] = shiftedPitchHz(kRates[r]);

    for (std::size_t r = 0; r < kRates.size(); ++r) {
        const double vsRef = centsBetween(hz[r], hz[0]);
        const double vsDef = centsBetween(hz[r], definitionHz);
        std::printf("PitchSync +12 st 7 ct @ %.1f kHz: %.4f Hz, %+.3f ct vs 44.1k, %+.3f ct vs %.3f Hz\n",
                    kRates[r] / 1000.0, hz[r], vsRef, vsDef, definitionHz);
        INFO("rate " << kRates[r] << " Hz: " << hz[r] << " Hz");
        CHECK(std::abs(vsRef) <= 3.0);
        CHECK(std::abs(vsDef) <= 3.0);
    }
}

}} // namespace KRATE_UNITY_ID
