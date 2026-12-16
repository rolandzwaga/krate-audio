// ==============================================================================
// Tests: PolyBlepOscillator::setReferenceRate (BR-181, block-rate audit T5.37)
// ==============================================================================
// The 4-sample PolyBLEP kernel smooths every edge by about sinc^4(f / fs): at
// 44.1 kHz the 12.47-16 kHz band sits 4-5 dB lower than at 96 / 192 kHz. With a
// reference rate set, the kernel spans the same SECONDS as at that rate, so every
// rate above it renders the 44.1 kHz response below 16 kHz (bar B3: 44.1 kHz is
// the voicing reference). At or below the reference, and with it off, the output
// is today's, sample for sample.
//
// The 24 bands are those of the block-rate probe (tests/test_helpers/block_rate_probe.h:
// 40 Hz to 16 kHz, log-spaced, level per Hz in continuous time, a band more than
// 60 dB under the strongest reads -60 dB), test-local because that header includes
// the VST3 SDK, which the dsp test targets do not link. A Hann window keeps the
// leakage of the fundamental out of the bands below it.
// ==============================================================================

#include <krate/dsp/primitives/polyblep_oscillator.h>
#include <krate/dsp/core/rate_reference.h>

#include <catch2/catch_test_macros.hpp>

#include <dsp_partition_check.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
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

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr int kBands = 24;
constexpr double kBandLo = 40.0;
constexpr double kBandHi = 16000.0;
constexpr std::size_t kTopBand = kBands - 1;  // from 12.47 kHz

std::vector<float> render(OscWaveform wave, float hz, double fs, double refFs, double seconds,
                          bool referenceBeforePrepare = true) {
    PolyBlepOscillator osc;
    if (referenceBeforePrepare && refFs >= 0.0) osc.setReferenceRate(refFs);
    osc.prepare(fs);
    if (!referenceBeforePrepare && refFs >= 0.0) osc.setReferenceRate(refFs);
    osc.setWaveform(wave);
    osc.setFrequency(hz);
    std::vector<float> out(static_cast<std::size_t>(std::llround(seconds * fs)));
    osc.processBlock(out.data(), out.size());
    return out;
}

void radix2(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> u = a[i + k];
                const std::complex<double> v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// Mean-square level per band (Parseval, window power removed), dB.
std::array<double, kBands> bandLevelsDb(const std::vector<float>& x, double fs) {
    const std::size_t len = x.size();
    std::size_t n = 1;
    while (n < len) n <<= 1;
    std::vector<std::complex<double>> a(n);
    double windowPower = 0.0;
    for (std::size_t i = 0; i < len; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(len));
        windowPower += w * w;
        a[i] = static_cast<double>(x[i]) * w;
    }
    radix2(a);
    const double scale = 2.0 / (windowPower * static_cast<double>(n));
    const double df = fs / static_cast<double>(n);
    const double logRatio = std::log(kBandHi / kBandLo) / kBands;
    std::array<double, kBands> e{};
    for (std::size_t k = 1; k < n / 2; ++k) {
        const double f = static_cast<double>(k) * df;
        if (f >= kBandHi) break;
        if (f < kBandLo) continue;
        const int b = std::min(kBands - 1, static_cast<int>(std::floor(std::log(f / kBandLo) / logRatio)));
        e[static_cast<std::size_t>(b)] += std::norm(a[k]) * scale;
    }
    double mx = 0.0;
    for (const double v : e) mx = std::max(mx, v);
    std::array<double, kBands> db{};
    for (std::size_t b = 0; b < db.size(); ++b) db[b] = 10.0 * std::log10(std::max(e[b], mx * 1e-6 + 1e-300));
    return db;
}

struct BandCompare {
    double distanceDb = 0.0;  // RMS over the 24 band differences
    double topBandDb = 0.0;   // 12.47-16 kHz band, here minus reference
};

BandCompare compareBands(const std::array<double, kBands>& here, const std::array<double, kBands>& ref) {
    BandCompare c;
    double s2 = 0.0;
    for (std::size_t b = 0; b < here.size(); ++b) {
        const double d = here[b] - ref[b];
        s2 += d * d;
    }
    c.distanceDb = std::sqrt(s2 / kBands);
    c.topBandDb = here[kTopBand] - ref[kTopBand];
    return c;
}

bool bitIdentical(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](float x, float y) {
               return std::bit_cast<std::uint32_t>(x) == std::bit_cast<std::uint32_t>(y);
           });
}

}  // namespace

TEST_CASE("PolyBlep_ReferenceRateMatches44k1Below16k", "[primitives][polyblep][sample_rate]") {
    struct Voice {
        OscWaveform wave;
        const char* name;
        float hz;
    };
    const std::array<Voice, 4> voices{{{OscWaveform::Sawtooth, "saw", 220.0f},
                                       {OscWaveform::Sawtooth, "saw", 880.0f},
                                       {OscWaveform::Square, "square", 220.0f},
                                       {OscWaveform::Square, "square", 880.0f}}};
    for (const auto& v : voices) {
        const auto ref = bandLevelsDb(render(v.wave, v.hz, 44100.0, kVoicingReferenceRateHz, 1.0), 44100.0);
        for (std::size_t r = 1; r < kRates.size(); ++r) {  // kRates[0] is the 44.1 kHz reference
            const double fs = kRates[r];
            const auto c = compareBands(bandLevelsDb(render(v.wave, v.hz, fs, kVoicingReferenceRateHz, 1.0), fs), ref);
            INFO(v.name << " " << v.hz << " Hz at " << fs << " Hz: band distance " << c.distanceDb
                        << " dB, 12.47 kHz band " << c.topBandDb << " dB vs 44.1k");
            CHECK(c.distanceDb <= 0.5);
            CHECK(std::fabs(c.topBandDb) <= 1.0);
        }
    }
}

TEST_CASE("PolyBlep_ReferenceRateIsIdentityAt44k1", "[primitives][polyblep][sample_rate]") {
    const std::array<OscWaveform, 5> waves{OscWaveform::Sine, OscWaveform::Sawtooth, OscWaveform::Square,
                                           OscWaveform::Pulse, OscWaveform::Triangle};

    SECTION("at and below the reference the output is today's, sample for sample") {
        for (const auto w : waves) {
            for (const double fs : {44100.0, 22050.0}) {
                INFO("waveform " << static_cast<int>(w) << " at " << fs << " Hz");
                const auto off = render(w, 1234.5f, fs, -1.0, 0.5);
                CHECK(bitIdentical(off, render(w, 1234.5f, fs, kVoicingReferenceRateHz, 0.5)));
                CHECK(bitIdentical(off, render(w, 1234.5f, fs, kVoicingReferenceRateHz, 0.5, false)));
            }
        }
    }

    SECTION("reference off at 96 kHz is the default render, and keeps today's brighter top band") {
        for (const auto w : waves) {
            INFO("waveform " << static_cast<int>(w));
            const auto def = render(w, 880.0f, 96000.0, -1.0, 0.5);
            CHECK(bitIdentical(def, render(w, 880.0f, 96000.0, 0.0, 0.5)));
            CHECK(bitIdentical(def, render(w, 880.0f, 96000.0, 96000.0, 0.5)));   // at the reference: no stretch
            CHECK(bitIdentical(def, render(w, 880.0f, 96000.0, 192000.0, 0.5)));  // above fs: no stretch
        }
        const auto ref44 = bandLevelsDb(render(OscWaveform::Sawtooth, 220.0f, 44100.0, -1.0, 1.0), 44100.0);
        const auto c =
            compareBands(bandLevelsDb(render(OscWaveform::Sawtooth, 220.0f, 96000.0, -1.0, 1.0), 96000.0), ref44);
        INFO("reference off, saw 220 Hz at 96 kHz: 12.47 kHz band " << c.topBandDb << " dB vs 44.1k");
        CHECK(c.topBandDb > 3.0);
    }

    SECTION("the reference may be set before or after prepare()") {
        for (const auto w : waves) {
            INFO("waveform " << static_cast<int>(w));
            CHECK(bitIdentical(render(w, 880.0f, 192000.0, kVoicingReferenceRateHz, 0.5, true),
                               render(w, 880.0f, 192000.0, kVoicingReferenceRateHz, 0.5, false)));
        }
    }
}

TEST_CASE("PolyBlep_ReferenceRatePartitionInvariant", "[primitives][polyblep][sample_rate][block-rate]") {
    const std::vector<float> silence(static_cast<std::size_t>(96000 / 2), 0.0f);
    for (const auto w : {OscWaveform::Sawtooth, OscWaveform::Square, OscWaveform::Pulse, OscWaveform::Triangle}) {
        INFO("waveform " << static_cast<int>(w));
        Krate::TestSupport::checkPartitionInvariant(
            [w] {
                PolyBlepOscillator osc;
                osc.setReferenceRate(kVoicingReferenceRateHz);
                osc.prepare(96000.0);
                osc.setWaveform(w);
                osc.setFrequency(440.0f);
                return osc;
            },
            [](PolyBlepOscillator& osc, std::span<const float>, std::span<float> out, std::size_t offset, std::size_t n) {
                osc.processBlock(out.data() + offset, n);
            },
            std::span<const float>(silence));
    }
}

}} // namespace KRATE_UNITY_ID
