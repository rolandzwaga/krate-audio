// ==============================================================================
// Disrumpo on the shared host-block slicer (block-rate fix plan T3.27, step 1)
// ==============================================================================
// BR-141: the modulation LFOs take the host tempo through the shared
// HostTransport rule (plugins/shared/src/processor/host_transport.h): the tempo
// counts only with kTempoValid and a finite value above 0, otherwise the last
// valid tempo, 120 before any. Before, a ProcessContext without kTempoValid and
// tempo 0 ran a synced 1/4 LFO at 1 BPM (the LFO's clamp floor, a 60 s period)
// while the sweep LFO of the same patch ran at 120 BPM.
//
// THREADING: setState hands its state to the audio thread through the pending
// state slot (consumePendingState, before the slicer reads the parameter queues),
// so a host point in the call that takes the state wins over it, and a point in an
// earlier call loses to it.
// ==============================================================================

#include "../test_support/disrumpo_rig.h"

#include "controller/controller.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include <krate/dsp/core/modulation_types.h>
#include <krate/dsp/core/note_value.h>

#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace Dis = Disrumpo;
namespace TS = Disrumpo::TestSupport;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ProcessContext;
using MPT = Dis::ModParamType;

constexpr double kSampleRate = 44100.0;
constexpr Steinberg::int32 kBlock = 512;

double listNorm(int index, int count) { return Dis::listIndexToNorm(index, count); }
ParamID modId(MPT p) { return Dis::makeModParamId(p); }

/// One band, LFO 1 synced at 1/4 (sine), routed to band 0 gain at amount 1.0.
TS::PList syncedLfoToBandGain() {
    const double quarter =
        listNorm(Dis::noteToStreamIndex(Krate::DSP::NoteValue::Quarter, Krate::DSP::NoteModifier::None),
                 Dis::kNoteValueCount);
    const double lfo1 = listNorm(static_cast<int>(Krate::DSP::ModSource::LFO1), Dis::kUIModSourceCount);
    const double dest = static_cast<double>(Dis::ModDest::bandParam(0, Dis::ModDest::kBandGain)) /
                        static_cast<double>(Dis::ModDest::kTotalDestinations - 1);
    return {
        {Dis::kBandCountId, listNorm(0, 4)},  // 1 band
        {modId(MPT::kLFO1Sync), 1.0},
        {modId(MPT::kLFO1NoteValue), quarter},
        {Dis::makeRoutingParamId(0, 0), lfo1},
        {Dis::makeRoutingParamId(0, 1), dest},
        {Dis::makeRoutingParamId(0, 2), 1.0},  // amount +1 (v * 2 - 1)
        {Dis::makeRoutingParamId(0, 3), 0.0},  // linear
    };
}

std::vector<float> sine(double hz, double seconds, float amplitude) {
    const auto n = static_cast<std::size_t>(seconds * kSampleRate);
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        x[i] = amplitude * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * hz * static_cast<double>(i) /
                                                       kSampleRate));
    }
    return x;
}

/// A NaN through a volatile bit pattern (never a NaN constant: fast-math folds it).
double nanTempo() {
    volatile std::uint64_t bits = 0x7FF8000000000000ull;
    const std::uint64_t b = bits;
    return std::bit_cast<double>(b);
}

struct Period {
    double seconds = 0.0;
    int crossings = 0;
    double swingDb = 0.0;  ///< largest minus smallest window level
};

/// The band-gain modulation period of `y` from `fromSeconds` on: the level of 10 ms windows in dB, de-meaned; the
/// zero crossings, interpolated between window centres; two crossings per period. The swing tells a modulated
/// level from a frozen one, whose small ripple crosses its own mean too.
Period modulationPeriod(const std::vector<float>& y, double fromSeconds) {
    const auto window = static_cast<std::size_t>(0.010 * kSampleRate);
    const auto from = static_cast<std::size_t>(fromSeconds * kSampleRate);
    std::vector<double> env;
    for (std::size_t s = from; s + window <= y.size(); s += window) {
        env.push_back(TS::toDb(TS::rmsOf(y.data() + s, window)));
    }
    Period p;
    if (env.size() < 3) return p;
    double mean = 0.0;
    double lo = env[0];
    double hi = env[0];
    for (double v : env) {
        mean += v;
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    p.swingDb = hi - lo;
    mean /= static_cast<double>(env.size());
    double first = -1.0;
    double last = -1.0;
    for (std::size_t k = 1; k < env.size(); ++k) {
        const double a = env[k - 1] - mean;
        const double b = env[k] - mean;
        if ((a < 0.0) != (b < 0.0)) {
            const double t = (static_cast<double>(k - 1) + a / (a - b)) * 0.010;
            if (first < 0.0) first = t;
            last = t;
            ++p.crossings;
        }
    }
    if (p.crossings >= 3) {
        p.seconds = 2.0 * (last - first) / static_cast<double>(p.crossings - 1);
    }
    return p;
}

std::size_t nonFiniteCount(const std::vector<float>& y) {
    std::size_t n = 0;
    for (float v : y) {
        if (!TS::fin(v)) ++n;
    }
    return n;
}

/// Renders `seconds` of a steady 1 kHz sine through the synced-LFO patch; `hook` may change the context per block.
std::vector<float> renderSyncedLfo(ProcessContext& pc, double seconds, const TS::BlockHook& hook = {}) {
    TS::Rig rig(kSampleRate, kBlock);
    rig.apply(syncedLfoToBandGain());
    rig.ctx = &pc;
    const std::vector<float> in = sine(1000.0, seconds, 0.1f);
    std::vector<float> outL;
    std::vector<float> outR;
    rig.render(in, in, outL, outR, kBlock, hook);
    return outL;
}

ProcessContext contextWith(Steinberg::uint32 state, double tempo) {
    ProcessContext pc{};
    pc.sampleRate = kSampleRate;
    pc.state = state;
    pc.tempo = tempo;
    pc.timeSigNumerator = 4;
    pc.timeSigDenominator = 4;
    return pc;
}

}  // namespace

TEST_CASE("Disrumpo_SyncedModLfoWithoutValidTempoKeeps120", "[disrumpo][block-rate][transport]") {
    SECTION("tempo 0 without kTempoValid: the HostTransport default, 120 BPM") {
        ProcessContext pc = contextWith(ProcessContext::kPlaying, 0.0);
        const std::vector<float> y = renderSyncedLfo(pc, 4.0);
        const Period p = modulationPeriod(y, 0.25);
        INFO("crossings " << p.crossings << ", period " << p.seconds << " s, swing " << p.swingDb << " dB");
        REQUIRE(p.swingDb > 12.0);
        REQUIRE(p.crossings >= 6);
        CHECK(p.seconds == Catch::Approx(0.5).epsilon(0.02));
    }

    SECTION("a NaN tempo: the output stays finite and the period is 120 BPM") {
        for (const Steinberg::uint32 state :
             {static_cast<Steinberg::uint32>(ProcessContext::kPlaying),
              static_cast<Steinberg::uint32>(ProcessContext::kPlaying | ProcessContext::kTempoValid)}) {
            ProcessContext pc = contextWith(state, nanTempo());
            const std::vector<float> y = renderSyncedLfo(pc, 4.0);
            const Period p = modulationPeriod(y, 0.25);
            INFO("state " << state << ": crossings " << p.crossings << ", period " << p.seconds << " s, swing "
                          << p.swingDb << " dB");
            CHECK(nonFiniteCount(y) == 0u);
            REQUIRE(p.swingDb > 12.0);
            REQUIRE(p.crossings >= 6);
            CHECK(p.seconds == Catch::Approx(0.5).epsilon(0.02));
        }
    }

    SECTION("a valid 140 BPM, then invalid: the last valid tempo stays") {
        ProcessContext pc = contextWith(ProcessContext::kPlaying | ProcessContext::kTempoValid, 140.0);
        const std::size_t invalidFromBlock = static_cast<std::size_t>(kSampleRate) / kBlock;  // about 1 s
        const std::vector<float> y =
            renderSyncedLfo(pc, 5.0, [&pc, invalidFromBlock](std::size_t blk, std::size_t, TS::PChanges&) {
                if (blk == invalidFromBlock) {
                    pc.state = ProcessContext::kPlaying;
                    pc.tempo = 0.0;
                }
            });
        const Period p = modulationPeriod(y, 1.25);
        INFO("crossings " << p.crossings << ", period " << p.seconds << " s, swing " << p.swingDb << " dB");
        REQUIRE(p.swingDb > 12.0);
        REQUIRE(p.crossings >= 6);
        CHECK(p.seconds == Catch::Approx(60.0 / 140.0).epsilon(0.02));
    }
}

TEST_CASE("Disrumpo_StateLoadThenPointInOneCall", "[disrumpo][block-rate][threading]") {
    // Dry only (Mix 0), so the output level is the input level times Output Gain
    constexpr double kLoadedDb = -12.0;
    constexpr double kPointDb = 6.0;
    const auto gainNorm = [](double db) {
        return static_cast<double>(Dis::kGainDbRange.toNorm(static_cast<float>(db)));
    };

    // The state setState loads: Output Gain at kLoadedDb, Mix 0
    std::vector<uint8_t> loaded;
    {
        TS::Rig donor(kSampleRate, kBlock);
        donor.apply({{Dis::kOutputGainId, gainNorm(kLoadedDb)}, {Dis::kGlobalMixId, 0.0}});
        loaded = TS::getStateBytes(*donor.p);
    }
    REQUIRE_FALSE(loaded.empty());

    const std::vector<float> in = sine(1000.0, 1.0, 0.1f);
    const auto settledGainDb = [&in](const std::vector<float>& out) {
        const std::size_t n = 8192;
        const std::size_t at = out.size() - n;
        return TS::toDb(TS::rmsOf(out.data() + at, n) / TS::rmsOf(in.data() + at, n));
    };

    SECTION("setState, then a point in the call that takes the state: the point wins") {
        TS::Rig rig(kSampleRate, kBlock);
        REQUIRE(TS::setStateBytes(*rig.p, loaded));  // active: handed over to the next process()
        std::vector<float> outL;
        std::vector<float> outR;
        rig.render(in, in, outL, outR, kBlock, [&](std::size_t blk, std::size_t, TS::PChanges& pc) {
            if (blk == 0) pc.addChange(Dis::kOutputGainId, gainNorm(kPointDb));
        });
        CHECK(settledGainDb(outL) == Catch::Approx(kPointDb).margin(0.1));
    }

    SECTION("a point in an earlier call, then setState: the loaded value wins") {
        TS::Rig rig(kSampleRate, kBlock);
        rig.apply({{Dis::kGlobalMixId, 0.0}});
        std::vector<float> outL;
        std::vector<float> outR;
        rig.render(in, in, outL, outR, kBlock, [&](std::size_t blk, std::size_t, TS::PChanges& pc) {
            if (blk == 0) pc.addChange(Dis::kOutputGainId, gainNorm(kPointDb));
            if (blk == 1) REQUIRE(TS::setStateBytes(*rig.p, loaded));  // taken by this block's process()
        });
        CHECK(settledGainDb(outL) == Catch::Approx(kLoadedDb).margin(0.1));
    }
}

TEST_CASE("Disrumpo_SlicerHoldsEveryParameterQueue", "[disrumpo][block-rate]") {
    // Every parameter the controller registers fits the slicer's queue table, so a call that moves them all
    // delivers each one (Discrete at its offset, Continuous at the cell tick, T3.29), as the old reader did
    auto controller = std::make_unique<Dis::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    const Steinberg::int32 count = controller->getParameterCount();
    INFO("registered parameters: " << count);
    CHECK(count > 0);
    CHECK(static_cast<std::size_t>(count) <= Dis::Processor::kMaxParamQueues);
    controller->terminate();
}

}} // namespace KRATE_UNITY_ID
