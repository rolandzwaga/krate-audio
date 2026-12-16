// ==============================================================================
// Layer 1: BiquadSectionD tests (block-rate audit T5.24, shared-design 2.13)
// ==============================================================================
// The double-precision second-order section promoted out of crossover_filter.h: the RBJ high-pass keeps
// its analog response at very low corners up to 768 kHz, lowpassSectionD is what LowpassBiquadD
// computed before the move, the section renders the same for every way of cutting its input and
// allocates nothing.
// ==============================================================================

#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/biquad_section_d.h>
#include <krate/dsp/primitives/lowpass_biquad_d.h>

#include <allocation_detector.h>
#include <dsp_partition_check.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kBsdRates{44100.0, 96000.0, 176400.0, 192000.0, 352800.0, 768000.0};

/// One analog second-order high-pass section at f / fc, in dB.
double bsdAnalogHpDb(double ratio, double q) {
    const double w2 = ratio * ratio;
    const double den = (1.0 - w2) * (1.0 - w2) + w2 / (q * q);
    return 10.0 * std::log10(w2 * w2 / den);
}

/// Largest pole radius of 1 + a1 z^-1 + a2 z^-2.
double bsdPoleRadius(const BiquadSectionD& s) {
    const double disc = s.a1 * s.a1 - 4.0 * s.a2;
    if (disc < 0.0)
        return std::sqrt(s.a2);
    const double r = std::sqrt(disc);
    return std::max(std::abs(0.5 * (-s.a1 + r)), std::abs(0.5 * (-s.a1 - r)));
}

/// Steady-state response (dB) of the section to a unit sine at hz: 2 s from reset, a lock-in over the
/// whole cycles of the final second.
double bsdSineResponseDb(BiquadSectionD s, double hz, double fs) {
    s.reset();
    const auto n = static_cast<std::size_t>(std::llround(2.0 * fs));
    const auto window = static_cast<std::size_t>(std::llround(std::floor(hz) * fs / hz));
    const double w = 2.0 * std::numbers::pi * hz / fs;
    double si = 0.0;
    double co = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double phase = w * static_cast<double>(i);
        const double y = s.process(std::sin(phase));
        if (i >= n - window) {
            si += y * std::sin(phase);
            co += y * std::cos(phase);
        }
    }
    return 20.0 * std::log10(2.0 * std::sqrt(si * si + co * co) / static_cast<double>(window));
}

/// A deterministic noise burst: 2048 samples of xorshift noise in [-0.5, 0.5), then 8192 zeros.
std::vector<float> bsdNoiseBurst() {
    std::vector<float> x(2048 + 8192, 0.0f);
    std::uint32_t state = 0x9E3779B9u;
    for (std::size_t i = 0; i < 2048; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        x[i] = static_cast<float>(static_cast<double>(state) / 4294967296.0 - 0.5);
    }
    return x;
}

}  // namespace

TEST_CASE("BiquadSectionD_HighpassMatchesAnalogAtLowCorners", "[primitives][biquad_section_d][sample_rate]") {
    constexpr double kBarDb = 0.3;
    const auto q = static_cast<double>(kButterworthQ);
    for (const double fs : kBsdRates) {
        for (const double fc : {20.0, 41.2, 110.0}) {
            const BiquadSectionD s = highpassSectionD(fc, q, fs);
            INFO("fs " << fs << " corner " << fc << " Hz: pole radius " << bsdPoleRadius(s));
            CHECK(bsdPoleRadius(s) < 1.0);
            for (const double ratio : {0.5, 1.0, 2.0}) {
                const double db = bsdSineResponseDb(s, ratio * fc, fs);
                const double analog = bsdAnalogHpDb(ratio, q);
                INFO("at " << ratio << " fc: " << db << " dB (analog " << analog << ")");
                CHECK(std::abs(db - analog) <= kBarDb);
            }
        }
    }
}

TEST_CASE("BiquadSectionD_LowpassEqualsLowpassBiquadD", "[primitives][biquad_section_d][sample_rate]") {
    const std::vector<float> x = bsdNoiseBurst();
    for (const double fs : {48000.0, 192000.0}) {
        LowpassBiquadD ref;
        ref.configure(500.0f, kButterworthQ, fs);
        BiquadSectionD s = lowpassSectionD(500.0, static_cast<double>(kButterworthQ), fs);
        double peak = 0.0;
        double worst = 0.0;
        for (const float v : x) {
            const auto a = static_cast<double>(ref.process(v));
            const double b = static_cast<double>(static_cast<float>(s.process(static_cast<double>(v))));
            peak = std::max(peak, std::abs(a));
            worst = std::max(worst, std::abs(a - b));
        }
        INFO("fs " << fs << ": peak " << peak << ", worst difference " << worst);
        REQUIRE(peak > 0.01);
        CHECK(worst <= 1e-6 * peak);
    }
    SECTION("a non-positive rate gives the identity section") {
        BiquadSectionD s = lowpassSectionD(500.0, 0.7071, 0.0);
        CHECK(s.process(0.25) == 0.25);
        BiquadSectionD h = highpassSectionD(500.0, 0.7071, -1.0);
        CHECK(h.process(-0.5) == -0.5);
    }
}

TEST_CASE("BiquadSectionD_PartitionInvariantAndAllocationFree", "[primitives][biquad_section_d][sample_rate]") {
    const std::vector<float> input = bsdNoiseBurst();
    for (const double fs : kBsdRates) {
        INFO("fs " << fs);
        auto factory = [fs] {
            return std::make_unique<BiquadSectionD>(highpassSectionD(41.2, static_cast<double>(kButterworthQ), fs));
        };
        auto render = [](std::unique_ptr<BiquadSectionD>& s, std::span<const float> in, std::span<float> out,
                         std::size_t offset, std::size_t n) {
            for (std::size_t i = offset; i < offset + n; ++i)
                out[i] = static_cast<float>(s->process(static_cast<double>(in[i])));
        };
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(input));

        auto s = factory();
        std::size_t allocations = 0;
        {
            const TestHelpers::AllocationScope scope;
            s->setCoefficients(highpassSectionD(20.0, 0.7071, fs));
            (*s).reset();
            for (const float v : input)
                (void)s->process(static_cast<double>(v));
            allocations = TestHelpers::AllocationDetector::instance().getAllocationCount();
        }
        CHECK(allocations == 0);
    }
}

}} // namespace KRATE_UNITY_ID
