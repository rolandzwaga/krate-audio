// ==============================================================================
// Layer 2: Processor Tests - WaveguideString high-frequency decay in seconds
//                                        (Membrum audit T4.4, MB-209)
// ==============================================================================
// Constitution Principle XII: Test-First Development.
//
// The default loss filter is the one-zero rho * ((1 - S) + S z^-1) with a fixed
// S, applied once per period: the decay in seconds of a partial at a fixed
// frequency then scales with f0 and with the sample rate (MB-209 measured the
// 4 kHz partial of a 200 Hz string at 0.445 / 0.491 / 1.443 s at 44.1 / 48 /
// 96 kHz). setHighFrequencyDecay() opts into a one-pole loss filter
// g (1 + a) / (1 + a z^-1) designed per note from the T60 at DC and at a
// reference frequency, so the decay in seconds is the same at every rate.
//
// The default (brightness) path is pinned by the existing waveguide_string_*
// tests and WaveguideString_RetuneIsInert, which stay unedited.
//
// This TU does NOT inject non-finite values.
// ==============================================================================

#include <krate/dsp/processors/waveguide_string.h>

#include "reverb_metrics.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

/// Render `numSamples` of a free-running (already excited) string.
[[nodiscard]] std::vector<float> renderFreeHf(WaveguideString& string, std::size_t numSamples)
{
    std::vector<float> out(numSamples, 0.0f);
    for (auto& s : out)
        s = string.process(0.0f);
    return out;
}

/// Schroeder T60 of one octave band of `x`, from energies per 10 ms hop.
[[nodiscard]] double octaveBandT60Hf(const std::vector<float>& x, double sampleRate, double centreHz)
{
    auto band = TestUtils::makeOctaveBand(sampleRate, centreHz);
    const auto hop = static_cast<std::size_t>(std::lround(sampleRate * 0.01));
    std::vector<double> energy;
    energy.reserve(x.size() / hop + 1);
    double acc = 0.0;
    std::size_t inHop = 0;
    for (const float s : x) {
        const double y = static_cast<double>(band.process(s));
        acc += y * y;
        if (++inHop == hop) {
            energy.push_back(acc);
            acc = 0.0;
            inHop = 0;
        }
    }
    return TestUtils::schroederT60(energy, static_cast<double>(hop) / sampleRate);
}

} // namespace

TEST_CASE("WaveguideString_HfDecay_OnePoleCoefficientMatchesTheLaw",
          "[waveguide_string][hf_decay]")
{
    // Expected values typed from the law (rho = 10^(-3/(f0 T60)),
    // r = 10^(-3/(f0 T60ref)) / rho, A = 1 - r^2, B = 1 - r^2 cos(2 pi fRef/fs),
    // a = (-B + sqrt(B^2 - A^2)) / A), f0 200 Hz, T60 4 s, 1 s at 4 kHz.
    CHECK(WaveguideString::designOnePoleLossCoeff(200.0f, 44100.0f, 4.0f, 1.0f, 4000.0f)
          == Catch::Approx(-0.127933).margin(1e-4));
    CHECK(WaveguideString::designOnePoleLossCoeff(200.0f, 48000.0f, 4.0f, 1.0f, 4000.0f)
          == Catch::Approx(-0.145052).margin(1e-4));
    CHECK(WaveguideString::designOnePoleLossCoeff(200.0f, 96000.0f, 4.0f, 1.0f, 4000.0f)
          == Catch::Approx(-0.339942).margin(1e-4));

    // A target at or above the DC T60 asks for no extra loss: exactly 0.
    CHECK(WaveguideString::designOnePoleLossCoeff(200.0f, 48000.0f, 4.0f, 4.0f, 4000.0f) == 0.0f);
    CHECK(WaveguideString::designOnePoleLossCoeff(200.0f, 48000.0f, 4.0f, 9.0f, 4000.0f) == 0.0f);
}

TEST_CASE("WaveguideString_HfDecay_SameSecondsAtEveryRate",
          "[waveguide_string][hf_decay]")
{
    // f0 200 Hz, T60 4 s, 1 s at 4 kHz. The brightness is set to 1 (S = 0.5,
    // the most rate-dependent one-zero) to show that the HF target replaces it.
    const std::array<double, 3> rates{44100.0, 48000.0, 96000.0};
    std::array<double, 3> t60High{};
    std::array<double, 3> t60Fund{};
    for (std::size_t i = 0; i < rates.size(); ++i) {
        const double fs = rates[i];
        WaveguideString string;
        string.prepare(fs);
        string.prepareVoice(7u);
        string.setLoopInterpolation(WaveguideString::LoopInterpolation::Allpass);
        string.setStiffness(0.0f);
        string.setPickPosition(0.3f);
        string.setDecay(4.0f);
        string.setBrightness(1.0f);
        string.setHighFrequencyDecay(1.0f, 4000.0f);
        string.noteOn(200.0f, 0.25f);
        const auto render = renderFreeHf(string, static_cast<std::size_t>(fs * 6.0));
        t60High[i] = octaveBandT60Hf(render, fs, 4000.0);
        t60Fund[i] = octaveBandT60Hf(render, fs, 200.0);
        INFO("fs " << fs << ": 4 kHz band T60 " << t60High[i]
             << " s, f0 band T60 " << t60Fund[i] << " s (set 4 s, 1 s at 4 kHz)");
        CHECK(t60Fund[i] >= 4.0 * 0.90);
        CHECK(t60Fund[i] <= 4.0 * 1.10);
        // The HF target is applied at all: the 4 kHz band decays well inside
        // the DC T60.
        CHECK(t60High[i] > 0.0);
        CHECK(t60High[i] < 2.0);
    }
    const double lo = *std::min_element(t60High.begin(), t60High.end());
    const double hi = *std::max_element(t60High.begin(), t60High.end());
    INFO("4 kHz band T60 at 44.1 / 48 / 96 kHz: " << t60High[0] << " / " << t60High[1]
         << " / " << t60High[2] << " s");
    REQUIRE(lo > 0.0);
    CHECK(hi / lo <= 1.15);
}

}} // namespace KRATE_UNITY_ID
