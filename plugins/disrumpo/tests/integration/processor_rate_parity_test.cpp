// =============================================================================
// Processor vs DistortionAdapter parity for every type (fix plan T6.02)
// =============================================================================
// Promoted from the audit probe "adapter-vs-processor" (specs/disrumpo-audit/probes/
// audit_probes.cpp.txt, probeType). The same node (type, shape-slot params, drive 7.5,
// mix 1, default tone) rendered through the Processor (one band, left channel) and
// through a lone DistortionAdapter must read the same level (|RMS diff| <= 1 dB) and the
// same brightness (spectral centroid ratio 0.85-1.15).
//
// The band runs its node at the type's oversampling factor (1x, 2x or 4x), so the
// reference adapter is prepared at that clocked rate and fed the tone generated at it,
// and both are read below 18 kHz (the downsampler removes the rest). An adapter at the
// host rate would differ by its own aliasing: at the default Oversample Max the centroid
// ratio reads 0.71 (RingSaturation) to 0.87, which is the oversampling working, not a
// rate error.
//
// Audit baseline (2026-11-05, reference at 48 kHz): 19 bad, 6 suspicious, 1 ok -
// SergeFold -11.9 dB / 0.077, FeedbackDist +9.9 dB / 0.282, RingSaturation +5.9 dB /
// 0.359, Bitcrush -3.01 dB / 1.000 (the adapters ran at 8x their prepared rate, L and R
// through one engine, and the centre-pan law cost 3 dB: D-009, D-016, D-021).
// =============================================================================

#include "../test_support/disrumpo_rig.h"

#include "dsp/distortion_adapter.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/core/window_functions.h>
#include <krate/dsp/primitives/fft.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Disrumpo;
using namespace Disrumpo::TestSupport;

namespace {

constexpr double kSr = 48000.0;
constexpr double kToneHz = 1031.25;
constexpr size_t kWarm = 24000;
constexpr size_t kMeasure = 8192;
constexpr size_t kLen = kWarm + kMeasure;
constexpr double kMaxHz = 18000.0;
constexpr double kOutputGainDb = -12.0;  ///< the processor's Output Gain (measureParity)

std::vector<float> toneAtMinus6(size_t n, double sr) {
    const double a = std::pow(10.0, -6.0 / 20.0);
    std::vector<float> x(n);
    for (size_t i = 0; i < n; ++i) {
        x[i] = static_cast<float>(a * std::sin(2.0 * std::numbers::pi * kToneHz * static_cast<double>(i) / sr));
    }
    return x;
}

double typeNorm(DistortionType t) { return static_cast<double>(static_cast<int>(t)) / 25.0; }

struct Spectrum {
    double meanSquare = 0.0;  ///< mean-square level of the content below kMaxHz
    double centroidHz = 0.0;  ///< magnitude-weighted centroid below kMaxHz
};

/// Level and centroid of `x` (rate `sr`) below kMaxHz: Hann frames of 2048 samples per
/// 48 kHz (every rate gets the same 23.4 Hz bins), averaged over the whole signal.
Spectrum bandLimited(const std::vector<float>& x, double sr) {
    const auto n = static_cast<size_t>(2048.0 * sr / kSr);
    Krate::DSP::FFT fft;
    fft.prepare(n);
    std::vector<float> window(n);
    Krate::DSP::Window::generateHann(window.data(), n);
    double windowPower = 0.0;
    for (const float w : window) windowPower += static_cast<double>(w) * static_cast<double>(w);
    std::vector<float> frame(n);
    std::vector<Krate::DSP::Complex> spectrum(fft.numBins());
    double power = 0.0;
    double weighted = 0.0;
    double magnitude = 0.0;
    size_t frames = 0;
    for (size_t start = 0; start + n <= x.size(); start += n, ++frames) {
        for (size_t i = 0; i < n; ++i) frame[i] = x[start + i] * window[i];
        fft.forward(frame.data(), spectrum.data());
        for (size_t k = 1; k < spectrum.size(); ++k) {
            const double hz = static_cast<double>(k) * sr / static_cast<double>(n);
            if (hz > kMaxHz) break;
            const double m = spectrum[k].magnitude();
            power += 2.0 * m * m;
            weighted += m * hz;
            magnitude += m;
        }
    }
    return {.meanSquare = power / (static_cast<double>(frames) * static_cast<double>(n) * windowPower),
            .centroidHz = magnitude > 0.0 ? weighted / magnitude : 0.0};
}

struct Parity {
    int factor = 1;              ///< the band's oversampling factor
    double rmsDiffDb = 0.0;      ///< processor - adapter, below kMaxHz
    double centroidRatio = 0.0;  ///< processor / adapter, below kMaxHz
    double adapterCentroidHz = 0.0;
    double processorCentroidHz = 0.0;
};

Parity measureParity(DistortionType type) {
    Rig r(kSr);
    // Output Gain -12 dB, added back below: the node's output (up to +6 dBFS, T6.01) then stays
    // below the output safety clipper's -6 dBFS knee (user ruling 2026-11-10), where it is an
    // exact passthrough; at 0 dB Half Rectify and Bitcrush read the clipper (-2.4 / -1.1 dB)
    PList params{{kBandCountId, 0.0},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeType), typeNorm(type)},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeDrive), 0.75},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeMix), 1.0},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeBias), 0.5},
                 {kOutputGainId, (kOutputGainDb + 24.0) / 48.0}};
    // RingSaturation's default carrier (Track) locks to the input with a phase set by when
    // its tracker first locks, so its level depends on that phase (2.3 dB here at 4x), not
    // on the rate. The Fixed carrier (frequency mode slot 0) has no such dependence.
    if (type == DistortionType::RingSaturation) {
        params.emplace_back(makeNodeParamId(0, 0, NodeParamType::kNodeShape5), 0.0);
    }
    r.apply(params);
    r.reactivate();
    const auto in = toneAtMinus6(kLen, kSr);
    std::vector<float> outL;
    std::vector<float> outR;
    r.render(in, in, outL, outR);
    const std::vector<float> proc(outL.begin() + static_cast<std::ptrdiff_t>(kWarm), outL.end());
    const int factor = r.p->getBandProcessor(0).getOversampleFactor();

    // The same node, as the band runs it: an adapter prepared at the clocked rate. The type
    // parameters are set before the common ones, as MorphEngine::setNodes does.
    const MorphEngine* engine = r.p->getBandProcessor(0).getMorphEngine();
    REQUIRE(engine != nullptr);
    const double rate = kSr * static_cast<double>(factor);
    auto adapter = std::make_unique<DistortionAdapter>();
    // Prepared at the host rate and clocked at the band's factor, as BandProcessor does: what an adapter derives
    // against the host rate (AllpassResonant's damping and Granular's history references, BR-023 / BR-024) is the band's
    adapter->prepare(kSr, 512 * factor, factor);
    adapter->setProcessingRate(rate);
    adapter->setType(type);
    adapter->setParams(engine->getNodeParams(0));
    adapter->setCommonParams(engine->getNodeCommonParams(0));
    const auto warm = kWarm * static_cast<size_t>(factor);
    const auto at = toneAtMinus6(kLen * static_cast<size_t>(factor), rate);
    std::vector<float> ref(at.size() - warm);
    for (size_t i = 0; i < at.size(); ++i) {
        const float y = adapter->process(at[i]);
        if (i >= warm) ref[i - warm] = y;
    }

    const auto sp = bandLimited(proc, kSr);
    const auto sa = bandLimited(ref, rate);
    return {.factor = factor,
            .rmsDiffDb = 10.0 * std::log10((sp.meanSquare + 1e-30) / (sa.meanSquare + 1e-30)) - kOutputGainDb,
            .centroidRatio = sa.centroidHz > 0.0 ? sp.centroidHz / sa.centroidHz : 0.0,
            .adapterCentroidHz = sa.centroidHz,
            .processorCentroidHz = sp.centroidHz};
}

}  // namespace

TEST_CASE("Processor renders every type like a DistortionAdapter at the band's clocked rate",
          "[disrumpo][audit][rate-parity][D-009][D-016]") {
    for (int t = 0; t < kDistortionTypeCount; ++t) {
        const auto type = static_cast<DistortionType>(t);
        const auto p = measureParity(type);
        std::printf("T6.02 %s at %dx: RMS processor - adapter %.2f dB, centroid ratio %.3f (adapter %.0f Hz, "
                    "processor %.0f Hz)\n", getTypeName(type), p.factor, p.rmsDiffDb, p.centroidRatio,
                    p.adapterCentroidHz, p.processorCentroidHz);
        INFO(getTypeName(type) << " at " << p.factor << "x: RMS diff " << p.rmsDiffDb << " dB, centroid ratio "
             << p.centroidRatio);
        CHECK(std::fabs(p.rmsDiffDb) <= 1.0);
        CHECK(p.centroidRatio >= 0.85);
        CHECK(p.centroidRatio <= 1.15);
    }
}

// Block-rate audit T9.43: at 88.2 - 192 kHz an Oversample Max switch keeps the reported latency, so nothing dips and
// the band crossfades its lanes in the open. A cleared Silicon Fuzz lane set its transistor at its first sample and
// crossfaded from Germanium, unbounded at drive: a burst of up to 0 dBFS from a -16 dBFS band (the os-switch scenario's
// peak_db +6.2 dB at 88.2 - 192 kHz). The crossfade stays within the band's own steady peaks.
TEST_CASE("Processor T9.43: an Oversample Max switch of a Silicon Fuzz band crossfades without a burst",
          "[disrumpo][oversampling][block-rate-T9.43]") {
    for (const double sr : {44100.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        Rig r(sr);
        r.apply({{kBandCountId, 0.0},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeType), typeNorm(DistortionType::Fuzz)},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeDrive), 0.6},
                 {makeNodeParamId(0, 0, NodeParamType::kNodeShape1), 1.0},  // Silicon
                 {kOversampleMaxId, 1.0}});
        r.reactivate();
        const auto n = static_cast<size_t>(0.8 * sr);
        std::vector<float> in(n);
        for (size_t i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / sr;
            const double fade = std::min(1.0, t / 0.005);
            in[i] = static_cast<float>(fade * (0.3 * std::sin(2.0 * std::numbers::pi * 150.0 * t) +
                                               0.1 * std::sin(2.0 * std::numbers::pi * 2100.0 * t) +
                                               0.05 * std::sin(2.0 * std::numbers::pi * 7300.0 * t)));
        }
        std::vector<float> outL;
        std::vector<float> outR;
        const auto switchAt = static_cast<size_t>(0.3037 * sr);
        r.render(in, in, outL, outR, 512, [&](size_t, size_t start, PChanges& pc) {
            if (switchAt >= start && switchAt < start + 512) pc.addChange(kOversampleMaxId, 0.0);  // 8x -> 1x
        });
        const auto peakOf = [&](double t0, double t1) {
            float peak = 0.0f;
            for (auto i = static_cast<size_t>(t0 * sr); i < static_cast<size_t>(t1 * sr); ++i) {
                peak = std::max(peak, std::fabs(outL[i]));
            }
            return peak;
        };
        const float steady = std::max(peakOf(0.2, 0.3), peakOf(0.45, 0.75));
        const float crossfade = peakOf(0.3, 0.34);
        INFO(sr << " Hz: steady peak " << steady << ", switch peak " << crossfade);
        CHECK(crossfade <= 1.12f * steady);  // +1 dB
    }
}

// Block-rate audit T9.43 (RULE-1210-OPEN-DISRUMPO-OS-CLOCK-HOST-RELATIVE; in-run ruling 1, 2026-12-11): a band's
// shapers run at base x factor (base 44.1 / 48 kHz), so at 88.2 - 192 kHz a factor below the base divisor runs on a
// divisor lane, which delays the band. The default patch's reported latency at every rate and Oversample Max stays
// within referenceScaledSamples(its latency at 44.1 kHz and 8x, fs) (0.25 ms), and at 44.1 and 48 kHz, where
// nothing is resampled differently, it is the base's: the 1x / 2x / 4x / 8x oversamplers' impulse-peak delays.
TEST_CASE("Processor T9.43: the reported latency at every rate and Oversample Max stays within the 44.1 kHz 8x "
          "latency",
          "[disrumpo][latency][block-rate-T9.43]") {
    constexpr std::array<int, 4> kCaps{1, 2, 4, 8};
    constexpr std::array<Steinberg::uint32, 4> kBaseLatency{0u, 4u, 7u, 11u};  // at 44.1 and 48 kHz
    const auto latencyAt = [](double sr, size_t capIndex) {
        Rig r(sr);
        r.applyNow({{kOversampleMaxId, static_cast<double>(capIndex) / 3.0}});
        r.reactivate();
        return r.p->getLatencySamples();
    };
    const Steinberg::uint32 at44k8x = latencyAt(44100.0, 3);
    for (const double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const std::int64_t bar = Krate::DSP::referenceScaledSamples(static_cast<double>(at44k8x), sr);
        for (size_t i = 0; i < kCaps.size(); ++i) {
            const Steinberg::uint32 latency = latencyAt(sr, i);
            std::printf("T9.43 %.1f kHz Oversample Max %dx: reported latency %u samples (%.4f ms), bar %lld\n",
                        sr / 1000.0, kCaps[i], static_cast<unsigned>(latency),
                        1000.0 * static_cast<double>(latency) / sr, static_cast<long long>(bar));
            INFO(sr << " Hz, Oversample Max " << kCaps[i] << "x: latency " << latency << ", bar " << bar);
            CHECK(static_cast<std::int64_t>(latency) <= bar);
            if (sr == 44100.0 || sr == 48000.0) {
                CHECK(latency == kBaseLatency[i]);
            }
        }
    }
}

// Block-rate audit T9.43 (in-run ruling 2 (B), 2026-12-11): a latent 1x type (Spectral at every FFT size, Granular)
// runs on the divisor lane at 88.2 - 192 kHz. Its reported latency is its 44.1 kHz latency in the same ms plus the
// divisor lane's delay (8 host samples at 88.2 / 96 kHz, 0.09 ms; 32 at 176.4 / 192 kHz, 0.18 / 0.17 ms), at most. That
// delay is within the 0.25 ms of ruling 1 (the 44.1 kHz 8x latency, 11 samples, in the same ms). Spectral reports more
// than its scaled latency on a lane: FFT 4096 at 192 kHz is aligned, not clamped to the largest reportable latency.
// Granular has no latency of its own: its 44.1 kHz latency is the 8x oversampler's, so it only gets the upper bar.
TEST_CASE("Processor T9.43: a latent 1x type reports its 44.1 kHz latency plus at most the divisor lane's delay",
          "[disrumpo][latency][block-rate-T9.43]") {
    struct Patch {
        const char* name;
        DistortionType type;
        double fftNorm;  ///< Spectral FFT size (shape slot 1): 0 = 512 ... 1 = 4096
    };
    constexpr std::array<Patch, 5> kPatches{{{"Spectral 512", DistortionType::Spectral, 0.0},
                                             {"Spectral 1024", DistortionType::Spectral, 1.0 / 3.0},
                                             {"Spectral 2048", DistortionType::Spectral, 2.0 / 3.0},
                                             {"Spectral 4096", DistortionType::Spectral, 1.0},
                                             {"Granular", DistortionType::Granular, 0.0}}};
    const auto latencyAt = [](double sr, const Patch& patch) {
        Rig r(sr);
        r.applyNow({{kBandCountId, 0.0},
                    {makeNodeParamId(0, 0, NodeParamType::kNodeType), typeNorm(patch.type)},
                    {makeNodeParamId(0, 0, NodeParamType::kNodeShape1), patch.fftNorm}});
        r.reactivate();
        return r.p->getLatencySamples();
    };
    for (const Patch& patch : kPatches) {
        const Steinberg::uint32 at44k = latencyAt(44100.0, patch);
        for (const double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const std::int64_t laneDelay = sr > 150000.0 ? 32 : (sr > 60000.0 ? 8 : 0);
            const std::int64_t scaled = Krate::DSP::referenceScaledSamples(static_cast<double>(at44k), sr);
            const Steinberg::uint32 latency = latencyAt(sr, patch);
            std::printf("T9.43 %s at %.1f kHz: reported latency %u samples (%.4f ms), 44.1 kHz-scaled %lld + lane %lld\n",
                        patch.name, sr / 1000.0, static_cast<unsigned>(latency),
                        1000.0 * static_cast<double>(latency) / sr, static_cast<long long>(scaled),
                        static_cast<long long>(laneDelay));
            INFO(patch.name << " at " << sr << " Hz: latency " << latency << ", 44.1 kHz-scaled " << scaled
                            << ", lane " << laneDelay);
            CHECK(laneDelay <= Krate::DSP::referenceScaledSamples(11.0, sr));
            CHECK(static_cast<std::int64_t>(latency) <= scaled + laneDelay);
            if (patch.type == DistortionType::Spectral) {
                CHECK(static_cast<std::int64_t>(latency) >= scaled);
            }
            if (patch.type == DistortionType::Spectral && laneDelay > 0) {
                CHECK(static_cast<std::int64_t>(latency) > scaled);  // the lane's delay is reported, never clamped away
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
