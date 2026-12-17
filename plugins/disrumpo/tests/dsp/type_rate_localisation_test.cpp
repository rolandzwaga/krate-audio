// =============================================================================
// Disrumpo type rate rows: localisation of the residuals (block-rate audit T5.44)
// =============================================================================
// BR-236: Bass/Tape_Warmth sustained a residual past the render at 44.1 / 192 kHz and let it die in
//         about 107 ms at 48 / 96 kHz. Each band is soloed in turn to name the band that carries it,
//         and the residual after the input is read as DC, a low-frequency limit cycle or noise.
// BR-237 (VERIFY-FIRST): type-17 Ring Saturation read off at 48 / 192 kHz (pitch, centroid, decay, RMS)
//         and type-18 Feedback released 10.5 ms longer at 96 / 192 kHz.
// Every render goes through the block-rate probe's own path (tests/test_helpers/block_rate_probe.h:
// buildTimeline, freshRender with 512-sample blocks, extractFeatures), with the stimulus of the
// scenario in plugins/disrumpo/tests/unit/block_rate_test.cpp, so the numbers are the probe's.
// =============================================================================

#include "../test_support/disrumpo_rig.h"

#include "controller/controller.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state_codec.h"
#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace Dis = Disrumpo;
namespace T = Krate::TestSupport;
namespace BRD = Krate::TestSupport::BlockRateProbeDetail;
namespace Sig = Krate::TestSupport::ProbeSignals;
using Hooks = T::BlockRateHooks<Dis::Controller, Dis::Processor>;
using InputFn = T::ProbeScenario::InputFn;
using DT = Dis::DistortionType;
using NPT = Dis::NodeParamType;
using BPT = Dis::BandParamType;

constexpr std::array<double, 4> kRates{44100.0, 48000.0, 96000.0, 192000.0};

Hooks probeHooks() {
    Hooks h;
    h.plugin = "disrumpo";
    return h;
}

InputFn mix(std::vector<InputFn> parts) {
    return [all = std::move(parts)](int bus, int channel, double t) {
        float v = 0.0f;
        for (const auto& f : all) v += f(bus, channel, t);
        return v;
    };
}

/// block_rate_test.cpp: singleBand + typeScenario (one band, node 0, drive 6, mix 1).
T::ProbeScenario typeScenario(DT type) {
    T::ProbeScenario s;
    s.named("type-" + std::to_string(static_cast<int>(type))).lasting(2.2);
    s.param(0.0, Dis::kBandCountId, Dis::listIndexToNorm(0, 4))
        .param(0.0, Dis::makeNodeParamId(0, 0, NPT::kNodeType),
               Dis::listIndexToNorm(static_cast<int>(type), Dis::kDistortionTypeCount))
        .param(0.0, Dis::makeNodeParamId(0, 0, NPT::kNodeDrive), 6.0 / 10.0)
        .param(0.0, Dis::makeNodeParamId(0, 0, NPT::kNodeMix), 1.0)
        .input(mix({Sig::sweep(60.0, 12000.0, 0.05, 0.85, 0.4), Sig::toneBurst(440.0, 1.0, 0.3, 0.5),
                    Sig::bandNoise(11, 0.25, 1.4, 1.8, 64, 40.0, 15000.0)}),
               1.8)
        .onsetAt(1.0)
        .onsetAt(1.4)
        .pitchWindow(1.08, 1.22, 440.0);
    return s;
}

/// block_rate_test.cpp: presetScenario (noise, then a tone burst) with the preset's component state.
T::ProbeScenario tapeWarmthScenario(int soloBand) {
    const std::string path = DISRUMPO_RESOURCES_DIR "/presets/Bass/Tape_Warmth.vstpreset";
    std::string chunk = T::ProcessAllocationDetail::componentChunkOf(path);
    REQUIRE_FALSE(chunk.empty());
    T::ProbeScenario s;
    s.named("preset:Bass/Tape_Warmth").lasting(2.0).onsetAt(0.05).onsetAt(0.9);
    s.input(mix({Sig::bandNoise(7, 0.25, 0.05, 0.75, 64, 40.0, 15000.0), Sig::toneBurst(330.0, 0.9, 0.4, 0.5)}), 1.3);
    s.state(std::move(chunk));
    if (soloBand >= 0) s.param(0.0, Dis::makeBandParamId(static_cast<std::uint8_t>(soloBand), BPT::kBandSolo), 1.0);
    return s;
}

BRD::Render renderAt(const T::ProbeScenario& sc, double sr) {
    const Hooks hooks = probeHooks();
    const BRD::ParamInfo info = BRD::resolveParamInfo<Dis::Controller>(sc.stateChunk);
    const BRD::Timeline tl = BRD::buildTimeline(sc, sr, BRD::MidiMap{}, info);
    BRD::Render r = BRD::freshRender(hooks, sc, tl, sr, BRD::cutPlan(512));
    REQUIRE_FALSE(r.setupRefused);
    REQUIRE_FALSE(r.stateRefused);
    REQUIRE(r.nonFinite == 0u);
    REQUIRE(r.processErrors == 0);
    return r;
}

/// The left output from t0 to t1 (s), latency removed.
std::vector<double> slice(const BRD::Render& r, double t0, double t1) {
    const auto a = static_cast<std::size_t>(std::llround(t0 * r.sampleRate)) + r.latency;
    const auto b = std::min(static_cast<std::size_t>(std::llround(t1 * r.sampleRate)) + r.latency, r.length());
    std::vector<double> x;
    for (std::size_t i = a; i < b; ++i) x.push_back(static_cast<double>(r.channels[0][i]));
    return x;
}

double rmsOf(const std::vector<double>& x) {
    double s = 0.0;
    for (double v : x) s += v * v;
    return x.empty() ? 0.0 : std::sqrt(s / static_cast<double>(x.size()));
}

double meanOf(const std::vector<double>& x) {
    double s = 0.0;
    for (double v : x) s += v;
    return x.empty() ? 0.0 : s / static_cast<double>(x.size());
}

/// The amplitude of the hz line in x (Hann window, amplitude-normalised DFT at hz), dBFS.
double lineDb(const std::vector<double>& x, double fs, double hz) {
    std::complex<double> acc{0.0, 0.0};
    double wsum = 0.0;
    const auto n = x.size();
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n - 1));
        const double ph = -2.0 * std::numbers::pi * hz * static_cast<double>(i) / fs;
        acc += x[i] * w * std::complex<double>(std::cos(ph), std::sin(ph));
        wsum += w;
    }
    return BRD::toDb(2.0 * std::abs(acc) / wsum);
}

struct Residual {
    double dcDb = -600.0;    // |mean| of the residual window
    double acDb = -600.0;    // RMS of the residual window without its mean
    double endDb = -600.0;   // 2 ms RMS at the render end
    double peakHz = 0.0;     // strongest component 2..2000 Hz of the AC part
    double strength = 0.0;   // its main-lobe energy share (about 1: one sinusoid, small: noise)
};

Residual residualOf(const BRD::Render& r, double t0, double t1) {
    Residual out;
    std::vector<double> x = slice(r, t0, t1);
    const double m = meanOf(x);
    for (double& v : x) v -= m;
    out.dcDb = BRD::toDb(std::fabs(m));
    out.acDb = BRD::toDb(rmsOf(x));
    out.endDb = BRD::toDb(rmsOf(slice(r, t1 - 0.002, t1)));
    bool edge = false;
    out.peakHz = BRD::peakFrequency(x, r.sampleRate, 2.0, 2000.0, edge, &out.strength);
    return out;
}

}  // namespace

// BR-236: which band of Bass/Tape_Warmth carries the 44.1 / 192 kHz sustain against the 48 / 96 kHz decay.
// Bar (B2): the tail to -60 dB re the end-of-playing level agrees with 44.1 kHz within 10 %, and a tail that
// outlasts the render at 44.1 kHz outlasts it at every rate (and the other way round).
TEST_CASE("Disrumpo_TapeWarmthBandResidualByRate", "[disrumpo][block-rate][rate][localise]") {
    std::printf("\nBR-236 Bass/Tape_Warmth: band x rate (residual window 1.5-2.0 s, input ends 1.3 s)\n");
    std::printf("%-6s %-7s %10s %6s %10s %10s %9s %9s %9s %9s %7s\n", "band", "rate", "tail_ms", "beyond", "attack_ms",
                "release", "dc_dB", "ac_dB", "end_dB", "peak_Hz", "str");
    for (const int band : {-1, 0, 1, 2}) {
        const T::ProbeScenario sc = tapeWarmthScenario(band);
        BRD::Features ref;
        for (const double sr : kRates) {
            const BRD::Render r = renderAt(sc, sr);
            const BRD::Features f = BRD::extractFeatures(r, sc);
            const Residual res = residualOf(r, 1.5, 2.0);
            std::printf("%-6s %-7s %10.2f %6s %10.3f %10.2f %9.2f %9.2f %9.2f %9.2f %7.3f\n",
                        band < 0 ? "all" : std::to_string(band).c_str(), BRD::rateLabel(sr).c_str(), f.tailMs,
                        f.tailBeyond ? "yes" : "no", f.attackMs, f.releaseMs, res.dcDb, res.acDb, res.endDb, res.peakHz,
                        res.strength);
            if (sr == kRates[0]) {
                ref = f;
                continue;
            }
            INFO("band " << band << " at " << BRD::rateLabel(sr) << ": tail " << f.tailMs << " ms (beyond "
                         << f.tailBeyond << ") against " << ref.tailMs << " ms (beyond " << ref.tailBeyond
                         << ") at 44.1k");
            CHECK(f.tailBeyond == ref.tailBeyond);
            if (!f.tailBeyond && !ref.tailBeyond && ref.tailMs >= 0.0 && f.tailMs >= 0.0)
                CHECK(std::fabs(f.tailMs - ref.tailMs) <= 0.10 * ref.tailMs);
        }
    }
}

// BR-237 (VERIFY-FIRST): type-17 Ring Saturation. The band runs at 4x at every rate, and the spectral lines of the
// burst window (the 440 Hz input, the 316.2 Hz carrier and their products) and the burst RMS agree with 44.1 kHz
// within 0.5 dB. Lines more than 60 dB under the strongest line of the 44.1 kHz render are printed, not judged
// (they are leakage and noise, where 0.5 dB means nothing).
// Run 6 of T5.57 left the 316.2 Hz line 0.9-1.2 dB off: aliasing of the naive Square carrier at the 176.4 kHz
// internal rate. T5.66 band-limits the Square and Saw carriers and un-hides the case.
TEST_CASE("Disrumpo_RingSaturationLinesByRate", "[disrumpo][block-rate][rate][localise]") {
    const T::ProbeScenario sc = typeScenario(DT::RingSaturation);
    constexpr std::array<double, 5> kLines{124.0, 316.2, 440.0, 564.0, 756.0};
    std::array<double, kLines.size()> refLines{};
    double refRms = 0.0;
    double refStrongest = -600.0;
    std::printf("\nBR-237 type-17 Ring Saturation: lines over the burst 1.05-1.28 s (dBFS)\n");
    for (const double sr : kRates) {
        // The factor and the lane transitions per block, through the same parameter steps at sample 0.
        {
            Dis::TestSupport::Rig rig(sr, 512);
            const auto n = static_cast<std::size_t>(std::llround(sc.duration * sr));
            std::vector<float> inL(n), inR(n), outL, outR;
            for (std::size_t i = 0; i < n; ++i) {
                inL[i] = sc.inputSignal(0, 0, static_cast<double>(i) / sr);
                inR[i] = sc.inputSignal(0, 1, static_cast<double>(i) / sr);
            }
            std::vector<int> factor;
            std::vector<int> transitioning;
            rig.render(
                inL, inR, outL, outR, 512,
                [&](std::size_t blk, std::size_t, Dis::TestSupport::PChanges& pc) {
                    if (blk == 0)
                        for (const auto& st : sc.steps) pc.addChange(st.id, st.value);
                },
                [&](std::size_t, Dis::TestSupport::CaptureChanges&) {
                    factor.push_back(rig.p->getBandProcessor(0).getActiveOversampleFactor());
                    transitioning.push_back(rig.p->getBandProcessor(0).isOversampleTransitioning() ? 1 : 0);
                });
            const Dis::DistortionParams& dp = rig.p->getBandProcessor(0).getDistortionParams();
            std::printf("%-7s ring params: freq mode %d, carrier param %.3f, depth %.3f, stages %d, bias %.3f, "
                        "carrier wave %d, curve %.3f\n",
                        BRD::rateLabel(sr).c_str(), dp.rsFreqSelect, static_cast<double>(dp.rsCarrierFreq),
                        static_cast<double>(dp.modDepth), dp.stages, static_cast<double>(dp.bias), dp.carrierType,
                        static_cast<double>(dp.rsCurve));
            std::printf("%-7s factor/transition changes:", BRD::rateLabel(sr).c_str());
            for (std::size_t b = 0; b < factor.size(); ++b) {
                if (b == 0 || factor[b] != factor[b - 1] || transitioning[b] != transitioning[b - 1])
                    std::printf(" [%.4f s: %dx%s]", static_cast<double>(b * 512) / sr, factor[b],
                                transitioning[b] != 0 ? " xfade" : "");
            }
            std::printf("\n");
            const auto burstBlock = static_cast<std::size_t>(1.0 * sr / 512.0);
            for (std::size_t b = burstBlock; b < factor.size(); ++b) {
                INFO(BRD::rateLabel(sr) << " block " << b);
                CHECK(factor[b] == 4);
                CHECK(transitioning[b] == 0);
            }
        }
        const BRD::Render r = renderAt(sc, sr);
        const std::vector<double> burst = slice(r, 1.05, 1.28);
        const double rmsDb = BRD::toDb(rmsOf(burst));
        std::array<double, kLines.size()> lines{};
        for (std::size_t k = 0; k < kLines.size(); ++k) lines[k] = lineDb(burst, sr, kLines[k]);
        std::printf("%-7s rms %7.3f |", BRD::rateLabel(sr).c_str(), rmsDb);
        for (std::size_t k = 0; k < kLines.size(); ++k) std::printf(" %.1f Hz %8.3f", kLines[k], lines[k]);
        std::printf("\n        peaks 50-1500 Hz (1 Hz grid, above -60 dBFS):");
        {
            std::vector<double> grid;
            for (double hz = 50.0; hz <= 1500.0; hz += 1.0) grid.push_back(lineDb(burst, sr, hz));
            for (std::size_t g = 1; g + 1 < grid.size(); ++g)
                if (grid[g] > -60.0 && grid[g] >= grid[g - 1] && grid[g] > grid[g + 1])
                    std::printf(" %.0f Hz %.1f", 50.0 + static_cast<double>(g), grid[g]);
        }
        std::printf("\n");
        if (sr == kRates[0]) {
            refLines = lines;
            refRms = rmsDb;
            for (double l : lines) refStrongest = std::max(refStrongest, l);
            continue;
        }
        INFO(BRD::rateLabel(sr) << ": burst RMS " << rmsDb << " dBFS against " << refRms << " at 44.1k");
        CHECK(std::fabs(rmsDb - refRms) <= 0.5);
        for (std::size_t k = 0; k < kLines.size(); ++k) {
            if (refLines[k] < refStrongest - 60.0) continue;
            INFO(kLines[k] << " Hz line: " << lines[k] << " dBFS against " << refLines[k] << " at 44.1k");
            CHECK(std::fabs(lines[k] - refLines[k]) <= 0.5);
        }
    }
}

// BR-237 (VERIFY-FIRST): type-18 Feedback (default 10 ms delay, loop frequency 100 Hz). The per-pass gain of the
// loop is read from the release (the 2 ms RMS trace 50 and 150 ms after the input ends, per 10 ms); the release to
// -20 dB agrees with 44.1 kHz within max(2 %, 1 ms).
TEST_CASE("Disrumpo_FeedbackReleaseByRate", "[disrumpo][block-rate][rate][localise]") {
    const T::ProbeScenario sc = typeScenario(DT::FeedbackDist);
    double refRelease = -1.0;
    std::printf("\nBR-237 type-18 Feedback: release after the input end (1.8 s)\n");
    for (const double sr : kRates) {
        const BRD::Render r = renderAt(sc, sr);
        const BRD::Features f = BRD::extractFeatures(r, sc);
        const std::vector<double> tr = BRD::envelopeTrace(r, r.latency);
        const auto at = [&](double t) {
            const auto k = static_cast<std::size_t>(t * BRD::kTraceRate);
            return k < tr.size() ? tr[k] : 0.0;
        };
        const double e0 = at(1.85);
        const double e1 = at(1.95);
        const double perPass = e0 > 0.0 && e1 > 0.0 ? std::pow(e1 / e0, 0.01 / 0.10) : 0.0;
        std::printf("%-7s release %9.3f ms, per-pass gain %.5f, tail %9.2f ms\n", BRD::rateLabel(sr).c_str(),
                    f.releaseMs, perPass, f.tailMs);
        REQUIRE(f.releaseMs >= 0.0);
        if (sr == kRates[0]) {
            refRelease = f.releaseMs;
            continue;
        }
        INFO(BRD::rateLabel(sr) << ": release " << f.releaseMs << " ms against " << refRelease << " ms at 44.1k");
        CHECK(std::fabs(f.releaseMs - refRelease) <= std::max(0.02 * refRelease, 1.0));
    }
}

}} // namespace KRATE_UNITY_ID
