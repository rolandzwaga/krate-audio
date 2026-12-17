// ==============================================================================
// Coupling Fuzz Test -- SC-009 zero audio-thread allocations
// ==============================================================================
// T059b, rewritten by fix plan T7.2 (MB-150): drives Membrum::Processor::process
// itself (16 output buses, aux buses active, maximum coupling, pads 16-31 routed
// to the aux buses) with a deterministic pseudo-random schedule of MIDI
// noteOn/noteOff events at random sample offsets covering all 32 pads, for a
// 10-second equivalent at 44.1 kHz with 512-sample blocks. Every allocation
// during the run is tracked via ::TestHelpers::AllocationDetector and asserted
// to be zero (SC-009): voice allocation and stealing, the per-pad coupling
// sources, the receivers, the coupling delay and energy limiter, the bus
// limiter, the master gain and the aux buses all run as a host runs them.
//
// The operator new/delete overrides that back AllocationDetector live in
// test_allocation_matrix.cpp -- ODR-safe since they are the only overrides in
// the membrum_tests binary.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "dsp/pad_config.h"
#include "membrum_processor_rig.h"
#include "plugin_ids.h"
#include "vst_event_list.h"

#include <allocation_detector.h>

#include <algorithm>
#include <cstdint>
#include <vector>
#include <krate/dsp/core/db_utils.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int    kBlockSize  = 512;
constexpr int    kNumPads    = Membrum::kNumPads; // 32

// 10 seconds worth of blocks -- SC-009 acceptance criterion.
constexpr int    kNumBlocks  = static_cast<int>(kSampleRate * 10.0) / kBlockSize;

// MIDI notes 36-67 map to pads 0-31.
constexpr std::uint8_t kFirstNote = 36;

} // namespace

TEST_CASE("Coupling fuzz: SC-009 Processor::process allocates nothing under random MIDI load",
          "[coupling][rt-safety][fuzz]")
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // ---- Setup OUTSIDE the tracking scope: 16 stereo output buses, the 15
    // aux buses active (ProcessorRig activates them before setupProcessing).
    Membrum::TestRig::ProcessorRig rig(kSampleRate, kBlockSize, Membrum::kMaxOutputBuses,
                                       /*activateAux=*/true);

    // Maximum coupling, every pad's Coupling Amount 1.0, and pads 16-31
    // routed to aux buses 1-15 (Output Bus is stepped over 15 steps: bus k is
    // k / 15; pad 31 shares bus 15).
    rig.params.clear();
    rig.params.addChange(Membrum::kGlobalCouplingId, 1.0);
    rig.params.addChange(Membrum::kSnareBuzzId, 1.0);
    rig.params.addChange(Membrum::kTomResonanceId, 1.0);
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        rig.params.addChange(
            static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadCouplingAmount)), 1.0);
        if (pad >= 16)
        {
            const int bus = std::min(pad - 15, Membrum::kMaxOutputBuses - 1);
            rig.params.addChange(
                static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadOutputBus)),
                static_cast<double>(bus) / 15.0);
        }
    }

    const auto runBlock = [&rig]() {
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(kBlockSize);
        rig.data.numSamples = kBlockSize;
        rig.proc->process(rig.data);
    };

    // ---- WARM-UP (outside the tracking scope): three rounds of every pad on,
    // 16 blocks, every pad off, 16 blocks. The first block carries the
    // parameter changes above.
    for (int round = 0; round < 3; ++round)
    {
        rig.events.clear();
        for (int p = 0; p < kNumPads; ++p)
            rig.events.addNoteOn(static_cast<int16>(kFirstNote + p), 0.8f);
        for (int b = 0; b < 16; ++b)
        {
            runBlock();
            rig.events.clear();
            rig.params.clear();
        }
        for (int p = 0; p < kNumPads; ++p)
            rig.events.addNoteOff(static_cast<int16>(kFirstNote + p));
        for (int b = 0; b < 16; ++b)
        {
            runBlock();
            rig.events.clear();
        }
    }

    // ---- The schedule, precomputed (an EventList grows a vector, which must
    // not happen inside the tracking scope): 0-4 events per block, one in three
    // a note-off, velocity 0.1-1.0, a random sample offset in [0, 511].
    auto xorshift = [](std::uint32_t& s) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return s;
    };
    std::uint32_t rng = 0xC0FFEEu;
    std::vector<Krate::Test::EventListNoteIdEqPitch> schedule(static_cast<std::size_t>(kNumBlocks));
    int noteOnCount = 0;
    int noteOffCount = 0;
    for (auto& list : schedule)
    {
        const int numEvents = static_cast<int>(xorshift(rng) % 5u);
        for (int e = 0; e < numEvents; ++e)
        {
            const auto padIdx = static_cast<int>(xorshift(rng) % kNumPads);
            const auto note = static_cast<int16>(kFirstNote + padIdx);
            const std::uint32_t kind = xorshift(rng) % 3u;
            const auto offset = static_cast<int32>(xorshift(rng) % static_cast<std::uint32_t>(kBlockSize));
            if (kind == 2u)
            {
                list.addNoteOff(note, offset);
                ++noteOffCount;
            }
            else
            {
                const float vel = 0.1f +
                    0.9f * static_cast<float>(xorshift(rng) & 0xFFu) / 255.0f;
                list.addNoteOn(note, vel, offset);
                ++noteOnCount;
            }
        }
    }
    rig.data.inputParameterChanges = nullptr;

    // ---- TRACKING SCOPE: only Processor::process and the finiteness scan.
    auto& detector = ::TestHelpers::AllocationDetector::instance();
    bool anyNonFinite = false;
    detector.startTracking();
    for (int b = 0; b < kNumBlocks; ++b)
    {
        rig.data.inputEvents = &schedule[static_cast<std::size_t>(b)];
        runBlock();
        for (int bus = 0; bus < Membrum::kMaxOutputBuses; ++bus)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* x = (bus == 0) ? (ch == 0 ? rig.mainL() : rig.mainR())
                                            : rig.buses.auxChannel(bus, ch);
                for (int s = 0; s < kBlockSize; ++s)
                {
                    if (!::Krate::DSP::detail::isFinite(x[s]))
                        anyNonFinite = true;
                }
            }
        }
    }
    const size_t allocCount = detector.stopTracking();
    rig.data.inputEvents = &rig.events;

    // Non-vacuity of the detector: it counts in this binary.
    detector.startTracking();
    ::TestHelpers::allocateObservably();
    const size_t probeCount = detector.stopTracking();

    CAPTURE(allocCount, probeCount, kNumBlocks, noteOnCount, noteOffCount);
    REQUIRE(probeCount >= 1u);
    // SC-009: zero heap allocations in Processor::process.
    REQUIRE(allocCount == 0u);
    REQUIRE(noteOnCount > 100);
    REQUIRE_FALSE(anyNonFinite);
}

}} // namespace KRATE_UNITY_ID
