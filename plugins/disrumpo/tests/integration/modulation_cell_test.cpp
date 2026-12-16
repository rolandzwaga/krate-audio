// ==============================================================================
// Modulation on the reference cell (block-rate audit T3.28: BR-014, BR-017, BR-019)
// ==============================================================================
// The modulation engine, the sweep and the oversampling lane requests run once per
// absolute modulation cell (ModulationEngine::processCells, 64 samples at 44.1 kHz,
// 1.45 ms at every rate; ruling R4 (b)), never once per host block. Every case renders the same 3 s through a real
// Disrumpo::Processor (all parameters set before the first audio block) with host
// blocks of 1, 37, 64, 512, 2048, 4097, 8192 and a varying sequence, at 44.1 and
// 48 kHz, setupProcessing's maximum 8192, and requires each render to equal the
// 512-sample one within 1e-4 of its peak.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "../test_support/disrumpo_rig.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include <krate/dsp/systems/modulation_engine.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace ts = Disrumpo::TestSupport;
using Steinberg::int32;
using Steinberg::Vst::ParamID;
using DT = Disrumpo::DistortionType;
using NPT = Disrumpo::NodeParamType;
using BPT = Disrumpo::BandParamType;
using SPT = Disrumpo::SweepParamType;
using MPT = Disrumpo::ModParamType;
namespace MD = Disrumpo::ModDest;
using Krate::DSP::ModSource;

constexpr int32 kMaxBlock = 8192;
constexpr double kSeconds = 3.0;

double listNorm(int index, int count) { return Disrumpo::listIndexToNorm(index, count); }
double typeNorm(DT t) { return listNorm(static_cast<int>(t), Disrumpo::kDistortionTypeCount); }
double lfoRateNorm(double hz) { return static_cast<double>(Disrumpo::lfoRateHzToNorm(static_cast<float>(hz))); }
double modSourceNorm(ModSource s) { return listNorm(static_cast<int>(s), Disrumpo::kUIModSourceCount); }
double modDestNorm(std::uint32_t dest) {
    return static_cast<double>(dest) / static_cast<double>(MD::kTotalDestinations - 1);
}
double modAmountNorm(double amount) { return (amount + 1.0) * 0.5; }  // v * 2 - 1

ParamID nodeId(int band, int node, NPT p) {
    return Disrumpo::makeNodeParamId(static_cast<std::uint8_t>(band), static_cast<std::uint8_t>(node), p);
}
ParamID bandId(int band, BPT p) { return Disrumpo::makeBandParamId(static_cast<std::uint8_t>(band), p); }

/// One routing: source, destination, bipolar amount, linear curve.
void route(ts::PList& p, int slot, ModSource src, std::uint32_t dest, double amount) {
    const auto r = static_cast<std::uint8_t>(slot);
    p.emplace_back(Disrumpo::makeRoutingParamId(r, 0), modSourceNorm(src));
    p.emplace_back(Disrumpo::makeRoutingParamId(r, 1), modDestNorm(dest));
    p.emplace_back(Disrumpo::makeRoutingParamId(r, 2), modAmountNorm(amount));
    p.emplace_back(Disrumpo::makeRoutingParamId(r, 3), 0.0);
}

/// A sum of sines, the same on both channels.
std::vector<float> sines(double sr, std::initializer_list<std::pair<double, double>> parts) {
    const auto n = static_cast<size_t>(sr * kSeconds);
    std::vector<float> v(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        double s = 0.0;
        for (const auto& [hz, amp] : parts)
            s += amp * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / sr);
        v[i] = static_cast<float>(s);
    }
    return v;
}

/// A named way of cutting the render into host blocks.
struct Partition {
    std::string name;
    std::vector<int32> sizes;  // cycled
};

std::vector<Partition> partitions() {
    return {{"1", {1}},       {"37", {37}},     {"64", {64}},     {"2048", {2048}},
            {"4097", {4097}}, {"8192", {8192}}, {"varying", {1, 17, 512, 3, 1000, 64, 4097, 255, 8192, 33, 700}}};
}

/// Called after every host block with the sample index the block ended at (exclusive).
using AfterBlock = std::function<void(ts::Rig&, size_t end)>;

/// Render `in` (both channels) through a fresh processor configured with `params`, cut by `sizes`
/// (cycled); left output.
std::vector<float> renderCut(double sr, const ts::PList& params, const std::vector<float>& in,
                             const std::vector<int32>& sizes, const AfterBlock& after = {}) {
    ts::Rig rig(sr, kMaxBlock);
    rig.apply(params);
    std::vector<float> outL(in.size(), 0.0f);
    std::vector<float> bufL(static_cast<size_t>(kMaxBlock));
    std::vector<float> bufR(static_cast<size_t>(kMaxBlock));
    std::vector<float> oL(static_cast<size_t>(kMaxBlock));
    std::vector<float> oR(static_cast<size_t>(kMaxBlock));
    ts::PChanges none;
    size_t pos = 0;
    size_t k = 0;
    while (pos < in.size()) {
        const auto len = std::min(static_cast<size_t>(sizes[k % sizes.size()]), in.size() - pos);
        ++k;
        std::copy_n(in.begin() + static_cast<std::ptrdiff_t>(pos), len, bufL.begin());
        std::copy_n(in.begin() + static_cast<std::ptrdiff_t>(pos), len, bufR.begin());
        none.clear();
        rig.processBlock(bufL.data(), bufR.data(), oL.data(), oR.data(), static_cast<int32>(len), &none);
        std::copy_n(oL.begin(), len, outL.begin() + static_cast<std::ptrdiff_t>(pos));
        pos += len;
        if (after) after(rig, pos);
    }
    return outL;
}

/// Every partition's render against the 512-sample one: max |a - b| <= 1e-4 x peak(512).
void requireBlockInvariant(const char* label, double sr, const ts::PList& params, const std::vector<float>& in) {
    const std::vector<float> ref = renderCut(sr, params, in, {512});
    const double peak = ts::peakOf(ref.data(), ref.size());
    INFO(label << " at " << sr << " Hz: peak of the 512 render " << peak);
    REQUIRE(peak > 1e-3);
    for (const auto& part : partitions()) {
        const std::vector<float> got = renderCut(sr, params, in, part.sizes);
        double maxDiff = 0.0;
        size_t at = 0;
        for (size_t i = 0; i < ref.size(); ++i) {
            const double d = std::fabs(static_cast<double>(got[i]) - static_cast<double>(ref[i]));
            if (!(d <= maxDiff)) {
                maxDiff = d;
                at = i;
            }
        }
        const double residualDb = ts::toDb(maxDiff / peak);
        WARN(label << " " << sr << " Hz, blocks " << part.name << " vs 512: residual " << residualDb
                   << " dB re peak (max |a - b| " << maxDiff << " at sample " << at << ")");
        CHECK(maxDiff <= 1e-4 * peak);
    }
}

}  // namespace

// BR-014: LFO 1 (free 2 Hz) to band 0 Drive and LFO 2 (free 3 Hz) to band 0 Tone, Hard Clip, a 220 Hz sine.
TEST_CASE("Disrumpo_ModLfoToDriveAndToneIsBlockInvariant", "[disrumpo][block-rate][modulation]") {
    ts::PList p;
    p.emplace_back(Disrumpo::kBandCountId, listNorm(0, 4));
    p.emplace_back(nodeId(0, 0, NPT::kNodeType), typeNorm(DT::HardClip));
    p.emplace_back(nodeId(0, 0, NPT::kNodeDrive), 0.4);
    p.emplace_back(Disrumpo::makeModParamId(MPT::kLFO1Rate), lfoRateNorm(2.0));
    p.emplace_back(Disrumpo::makeModParamId(MPT::kLFO2Rate), lfoRateNorm(3.0));
    route(p, 0, ModSource::LFO1, MD::bandParam(0, MD::kBandDrive), 0.5);
    route(p, 1, ModSource::LFO2, MD::bandParam(0, MD::kBandTone), 0.5);
    for (const double sr : {44100.0, 48000.0}) {
        requireBlockInvariant("LFO to drive and tone", sr, p, sines(sr, {{220.0, 0.5}}));
    }
}

// BR-017: the sweep LFO (5 Hz, depth 1) at intensity 150 %, the global morph link (Sweep Freq) moving band 1's
// two nodes, beside bands whose drive only the sweep intensity scales.
TEST_CASE("Disrumpo_SweepLfoIntensityAndLinkAreBlockInvariant", "[disrumpo][block-rate][modulation]") {
    ts::PList p;
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepEnable), 1.0);
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepFrequency),
                   static_cast<double>(Disrumpo::sweepFreqHzToNorm(1000.0f)));
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepIntensity), 0.75);
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepLFOEnable), 1.0);
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepLFORate), lfoRateNorm(5.0));
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepLFODepth), 1.0);
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepLFOWaveform), 0.0);
    p.emplace_back(Disrumpo::makeSweepParamId(SPT::kSweepMorphLink),
                   listNorm(static_cast<int>(Disrumpo::MorphLinkMode::SweepFreq), Disrumpo::kMorphLinkModeCount));
    p.emplace_back(bandId(1, BPT::kBandActiveNodes), listNorm(1, 4));
    p.emplace_back(nodeId(1, 1, NPT::kNodeType), typeNorm(DT::HardClip));
    p.emplace_back(nodeId(1, 1, NPT::kNodeDrive), 0.8);
    p.emplace_back(nodeId(0, 0, NPT::kNodeDrive), 0.5);
    p.emplace_back(nodeId(2, 0, NPT::kNodeDrive), 0.5);
    for (const double sr : {44100.0, 48000.0}) {
        requireBlockInvariant("sweep LFO intensity and link", sr, p,
                              sines(sr, {{110.0, 0.25}, {700.0, 0.25}, {2500.0, 0.2}}));
    }
}

// BR-019: one band morphing between Tube (2x) and Hard Clip (4x) under LFO 1 (free 1.5 Hz) at amount 1,
// Oversample Max 8x: the lane request toggles, and each crossfade starts at the same sample in every partition.
TEST_CASE("Disrumpo_ModulatedMorphLaneSwitchIsBlockInvariant", "[disrumpo][block-rate][modulation]") {
    ts::PList p;
    p.emplace_back(Disrumpo::kBandCountId, listNorm(0, 4));
    p.emplace_back(Disrumpo::kOversampleMaxId, listNorm(3, 4));
    p.emplace_back(bandId(0, BPT::kBandActiveNodes), listNorm(1, 4));
    p.emplace_back(nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Tube));
    p.emplace_back(nodeId(0, 1, NPT::kNodeType), typeNorm(DT::HardClip));
    p.emplace_back(nodeId(0, 0, NPT::kNodeDrive), 0.5);
    p.emplace_back(nodeId(0, 1, NPT::kNodeDrive), 0.5);
    p.emplace_back(bandId(0, BPT::kBandMorphX), 0.0);
    p.emplace_back(Disrumpo::makeModParamId(MPT::kLFO1Rate), lfoRateNorm(1.5));
    route(p, 0, ModSource::LFO1, MD::bandParam(0, MD::kBandMorphX), 1.0);
    for (const double sr : {44100.0, 48000.0}) {
        const std::vector<float> in = sines(sr, {{330.0, 0.5}});
        // Non-vacuity: the selected factor changes at least twice over the render
        int changes = 0;
        int last = -1;
        (void)renderCut(sr, p, in, {64}, [&](ts::Rig& rig, size_t) {
            const int f = rig.p->getBandProcessor(0).getOversampleFactor();
            if (last >= 0 && f != last) ++changes;
            last = f;
        });
        INFO("factor changes at " << sr << " Hz: " << changes);
        REQUIRE(changes >= 2);
        requireBlockInvariant("modulated morph lane switch", sr, p, in);
    }
}

}} // namespace KRATE_UNITY_ID
