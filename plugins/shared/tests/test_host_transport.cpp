// ==============================================================================
// Krate::Plugins::HostTransport - unit tests (block-rate audit T2.4, design 2.5)
// ==============================================================================
// Tests for: plugins/shared/src/processor/host_transport.h, the one validity rule
// for the host's tempo, time signature and position (BR-142), and the R15 (a)
// rule: one tempo per host block, applied from its first sample, never
// interpolated (BR-110).
//
// Non-finite tempos are made from bit patterns through a volatile sink, never
// from numeric_limits (macOS builds with -ffast-math).
//
// ALLOCATION READING FORM: the count is read from the LIVE detector singleton
// INSIDE the scope and REQUIREd after it closes. This TU must NOT include
// <allocation_operator_overrides.h>; test_allocation_detector.cpp owns them.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "processor/host_transport.h"

#include <allocation_detector.h>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/transport_sync.h>

#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::DSP::BlockContext;
using Krate::Plugins::HostTransport;
using Steinberg::Vst::ProcessContext;

namespace {

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

double doubleFromBits(std::uint64_t bits) noexcept
{
    volatile std::uint64_t sink = bits;
    const std::uint64_t read = sink;  // the volatile load defeats constant folding
    double d = 0.0;
    std::memcpy(&d, &read, sizeof(d));
    return d;
}

const double kNaN = doubleFromBits(0x7FF8000000000000ULL);
const double kPosInf = doubleFromBits(0x7FF0000000000000ULL);
const double kNegInf = doubleFromBits(0xFFF0000000000000ULL);

constexpr Steinberg::uint32 kPlayingAll = ProcessContext::kPlaying | ProcessContext::kTempoValid
                                        | ProcessContext::kTimeSigValid | ProcessContext::kProjectTimeMusicValid;

ProcessContext makeContext(Steinberg::uint32 state, double tempo, double ppq, double sampleRate) noexcept
{
    ProcessContext pc{};
    pc.state = state;
    pc.tempo = tempo;
    pc.projectTimeMusic = ppq;
    pc.sampleRate = sampleRate;
    pc.timeSigNumerator = 4;
    pc.timeSigDenominator = 4;
    return pc;
}

double tempoAfter(HostTransport& t, Steinberg::uint32 state, double tempo)
{
    const ProcessContext pc = makeContext(state, tempo, 0.0, 44100.0);
    t.begin(&pc, 44100.0, 512);
    return t.at(0, 512).tempoBPM;
}

// Ruinae's segment rule (plugins/ruinae/src/processor/processor_midi.cpp, Processor::renderEngineSegments):
// the segment at `pos` gets the musical time of its first sample.
BlockContext ruinaeSegment(const BlockContext& blockCtx, std::size_t pos, std::size_t end)
{
    BlockContext segment = blockCtx;
    segment.blockSize = end - pos;
    if (pos > 0) {
        segment.transportPositionSamples += static_cast<int64_t>(pos);
        if (segment.projectTimeMusicValid) {
            segment.projectTimeMusic += static_cast<double>(pos) / blockCtx.sampleRate
                                      * (blockCtx.tempoBPM / 60.0);
        }
    }
    return segment;
}

} // namespace

TEST_CASE("HostTransport_TempoValidity", "[shared][host-transport]")
{
    HostTransport t;
    constexpr auto kValid = ProcessContext::kTempoValid | ProcessContext::kPlaying;

    // Before any valid tempo: 120.
    CHECK(tempoAfter(t, ProcessContext::kPlaying, 140.0) == 120.0);   // kTempoValid missing
    CHECK(tempoAfter(t, kValid, 0.0) == 120.0);
    CHECK(tempoAfter(t, kValid, -5.0) == 120.0);
    CHECK(tempoAfter(t, kValid, kNaN) == 120.0);
    CHECK(tempoAfter(t, kValid, kPosInf) == 120.0);

    // A valid tempo is taken as it is (no clamp).
    CHECK(tempoAfter(t, kValid, 133.0) == 133.0);

    // Every invalid one keeps the last valid tempo.
    CHECK(tempoAfter(t, ProcessContext::kPlaying, 150.0) == 133.0);
    CHECK(tempoAfter(t, kValid, 0.0) == 133.0);
    CHECK(tempoAfter(t, kValid, -5.0) == 133.0);
    CHECK(tempoAfter(t, kValid, kNaN) == 133.0);
    CHECK(tempoAfter(t, kValid, kPosInf) == 133.0);
    CHECK(tempoAfter(t, kValid, kNegInf) == 133.0);

    // reset(): back to 120, for the next call and for the current context.
    t.reset();
    CHECK(t.at(0, 512).tempoBPM == 120.0);
    CHECK(tempoAfter(t, ProcessContext::kPlaying, 150.0) == 120.0);
    CHECK(tempoAfter(t, kValid, 97.5) == 97.5);
}

// Block-rate T3.41 (RULE-1203-TEMPO-VALID): whether THIS call's context carries a valid tempo, for a plugin with a
// specified fallback when the host gives none (Seraphis FR-056). The kept tempo is unaffected.
TEST_CASE("HostTransport_TempoValidThisCall", "[shared][host-transport]")
{
    HostTransport t;
    constexpr auto kValid = ProcessContext::kTempoValid | ProcessContext::kPlaying;

    // A fresh transport has had no call.
    CHECK_FALSE(t.tempoValidThisCall());

    auto validAfter = [&](Steinberg::uint32 state, double tempo) {
        const ProcessContext pc = makeContext(state, tempo, 0.0, 44100.0);
        t.begin(&pc, 44100.0, 512);
        return t.tempoValidThisCall();
    };

    // Null context.
    t.begin(nullptr, 44100.0, 512);
    CHECK_FALSE(t.tempoValidThisCall());

    // kTempoValid clear.
    CHECK_FALSE(validAfter(ProcessContext::kPlaying, 140.0));
    // NaN, infinite, 0 or negative tempo.
    CHECK_FALSE(validAfter(kValid, kNaN));
    CHECK_FALSE(validAfter(kValid, kPosInf));
    CHECK_FALSE(validAfter(kValid, kNegInf));
    CHECK_FALSE(validAfter(kValid, 0.0));
    CHECK_FALSE(validAfter(kValid, -5.0));

    // A valid tempo, playing or stopped.
    CHECK(validAfter(kValid, 133.0));
    CHECK(t.at(0, 512).tempoBPM == 133.0);
    CHECK(validAfter(ProcessContext::kTempoValid, 90.0));

    // An invalid call after a valid one: false, while the kept tempo stays the last valid one.
    CHECK_FALSE(validAfter(kValid, 0.0));
    CHECK(t.at(0, 512).tempoBPM == 90.0);
    CHECK_FALSE(validAfter(ProcessContext::kPlaying, 150.0));
    CHECK(t.at(0, 512).tempoBPM == 90.0);
    t.begin(nullptr, 44100.0, 512);
    CHECK_FALSE(t.tempoValidThisCall());
    CHECK(t.at(0, 512).tempoBPM == 90.0);

    // valid again, then reset(): false.
    CHECK(validAfter(kValid, 97.5));
    t.reset();
    CHECK_FALSE(t.tempoValidThisCall());
    CHECK(t.at(0, 512).tempoBPM == 120.0);
}

TEST_CASE("HostTransport_TimeSignatureValidity", "[shared][host-transport]")
{
    struct Sig {
        bool flag;
        Steinberg::int32 num;
        Steinberg::int32 den;
        unsigned expectNum;
        unsigned expectDen;
    };
    const std::array<Sig, 7> cases{{
        {.flag = false, .num = 7, .den = 8, .expectNum = 4, .expectDen = 4},     // flag missing
        {.flag = true, .num = 0, .den = 4, .expectNum = 4, .expectDen = 4},
        {.flag = true, .num = 3, .den = 0, .expectNum = 4, .expectDen = 4},
        {.flag = true, .num = 300, .den = 4, .expectNum = 4, .expectDen = 4},    // does not fit the uint8_t field
        {.flag = true, .num = 4, .den = 256, .expectNum = 4, .expectDen = 4},
        {.flag = true, .num = -3, .den = 4, .expectNum = 4, .expectDen = 4},
        {.flag = true, .num = 7, .den = 8, .expectNum = 7, .expectDen = 8},      // taken
    }};

    HostTransport t;
    for (const auto& c : cases) {
        ProcessContext pc = makeContext(ProcessContext::kPlaying | ProcessContext::kTempoValid
                                            | (c.flag ? static_cast<Steinberg::uint32>(ProcessContext::kTimeSigValid)
                                                      : Steinberg::uint32{0}),
                                        120.0, 0.0, 44100.0);
        pc.timeSigNumerator = c.num;
        pc.timeSigDenominator = c.den;
        t.begin(&pc, 44100.0, 256);
        const BlockContext ctx = t.at(0, 256);
        INFO("flag " << c.flag << " sig " << c.num << "/" << c.den);
        CHECK(static_cast<unsigned>(ctx.timeSignatureNumerator) == c.expectNum);
        CHECK(static_cast<unsigned>(ctx.timeSignatureDenominator) == c.expectDen);
    }

    // The edges of the stored range are taken.
    ProcessContext pc = makeContext(ProcessContext::kTimeSigValid, 120.0, 0.0, 44100.0);
    pc.timeSigNumerator = 255;
    pc.timeSigDenominator = 1;
    t.begin(&pc, 44100.0, 256);
    CHECK(static_cast<unsigned>(t.at(0, 256).timeSignatureNumerator) == 255u);
    CHECK(static_cast<unsigned>(t.at(0, 256).timeSignatureDenominator) == 1u);
}

TEST_CASE("HostTransport_PositionOnlyWhilePlaying", "[shared][host-transport]")
{
    HostTransport t;

    // The BR-139 host shape: stopped, kProjectTimeMusicValid set, a stationary ppq of 0. No bar line.
    const ProcessContext stopped =
        makeContext(kPlayingAll & ~static_cast<Steinberg::uint32>(ProcessContext::kPlaying), 120.0, 0.0, 48000.0);
    for (int call = 0; call < 3; ++call) {
        t.begin(&stopped, 48000.0, 512);
        const BlockContext ctx = t.at(0, 512);
        CHECK_FALSE(ctx.isPlaying);
        CHECK_FALSE(ctx.projectTimeMusicValid);
        CHECK(ctx.transportPositionSamples == -1);
        CHECK(t.at(100, 1).transportPositionSamples == -1);   // at() never invents a position
        CHECK_FALSE(t.at(100, 1).projectTimeMusicValid);
    }

    // Playing without kProjectTimeMusicValid: no position either.
    const ProcessContext noPpq =
        makeContext(kPlayingAll & ~static_cast<Steinberg::uint32>(ProcessContext::kProjectTimeMusicValid), 120.0,
                    5.0, 48000.0);
    t.begin(&noPpq, 48000.0, 512);
    CHECK(t.at(0, 512).isPlaying);
    CHECK_FALSE(t.at(0, 512).projectTimeMusicValid);
    CHECK(t.at(0, 512).transportPositionSamples == -1);

    // Playing: the position is ppqToSamples of the ppq, at the call's tempo and rate.
    for (const double fs : kRates) {
        const ProcessContext playing = makeContext(kPlayingAll, 128.0, 13.25, fs);
        t.begin(&playing, fs, 512);
        const BlockContext ctx = t.at(0, 512);
        INFO("fs " << fs);
        CHECK(ctx.isPlaying);
        CHECK(ctx.projectTimeMusicValid);
        CHECK(ctx.projectTimeMusic == 13.25);
        CHECK(ctx.transportPositionSamples == Krate::DSP::ppqToSamples(13.25, 128.0, fs));
        CHECK(ctx.sampleRate == fs);
    }
}

TEST_CASE("HostTransport_AtMatchesRuinaeSegmentRule", "[shared][host-transport]")
{
    constexpr std::size_t kN = 512;
    constexpr double kTempo = 128.0;
    constexpr double kPpq = 37.6171875;
    constexpr std::array<std::size_t, 4> kOffsets{0, 1, 37, 511};

    for (const double fs : kRates) {
        HostTransport t;
        const ProcessContext pc = makeContext(kPlayingAll, kTempo, kPpq, fs);
        t.begin(&pc, fs, kN);
        const BlockContext call = t.at(0, kN);
        CHECK(call.blockSize == kN);
        for (const std::size_t offset : kOffsets) {
            const std::size_t length = kN - offset;
            const BlockContext expected = ruinaeSegment(call, offset, kN);
            const BlockContext got = t.at(offset, length);
            INFO("fs " << fs << " offset " << offset);
            CHECK(got.blockSize == length);
            CHECK(got.transportPositionSamples == expected.transportPositionSamples);
            CHECK(got.projectTimeMusic == Catch::Approx(expected.projectTimeMusic).margin(1e-12));
            CHECK(got.projectTimeMusicValid == expected.projectTimeMusicValid);
            CHECK(got.tempoBPM == expected.tempoBPM);
            CHECK(got.sampleRate == expected.sampleRate);
            CHECK(got.isPlaying == expected.isPlaying);
            CHECK(got.timeSignatureNumerator == expected.timeSignatureNumerator);
            CHECK(got.timeSignatureDenominator == expected.timeSignatureDenominator);
        }
    }
}

namespace {

// A host that plays from ppq 0, at tempo kTempoA for kSegA samples and then at kTempoB, cut into calls by
// `plan` (restarted at the tempo change: the host cuts a block there, a boundary every plan shares). The ppq of
// a call is the host's sample-accurate position of its first sample. For every absolute sample s the
// context at(s - callStart, 1) is checked against the analytic position.
constexpr double kTempoA = 120.0;
constexpr double kTempoB = 150.0;
constexpr std::size_t kSegA = 20480;   // kSegA x kTempoA / kTempoB is an integer: the bar line stays on a sample
constexpr std::size_t kSegB = 20480;

struct CutResult {
    std::size_t positionMismatches = 0;
    double worstPpqError = 0.0;
    std::size_t loops = 0;
    std::size_t samples = 0;
};

void playSegment(HostTransport& t, double fs, const std::vector<std::size_t>& plan, double tempo, double startPpq,
                 std::size_t length, double expectPositionBase, CutResult& r)
{
    std::size_t pos = 0;
    std::size_t k = 0;
    while (pos < length) {
        const std::size_t n = std::min(plan[k % plan.size()], length - pos);
        ++k;
        const double ppq = startPpq + static_cast<double>(pos) / fs * (tempo / 60.0);
        const ProcessContext pc = makeContext(kPlayingAll, tempo, ppq, fs);
        t.begin(&pc, fs, n);
        if (t.looped()) ++r.loops;
        for (std::size_t o = 0; o < n; ++o) {
            const BlockContext ctx = t.at(o, 1);
            const std::size_t s = pos + o;
            const auto expectPos = static_cast<int64_t>(expectPositionBase) + static_cast<int64_t>(s);
            const double expectPpq = startPpq + static_cast<double>(s) / fs * (tempo / 60.0);
            if (ctx.transportPositionSamples != expectPos || !ctx.projectTimeMusicValid) ++r.positionMismatches;
            r.worstPpqError = std::max(r.worstPpqError, std::abs(ctx.projectTimeMusic - expectPpq));
            ++r.samples;
        }
        pos += n;
    }
}

CutResult playPlan(double fs, const std::vector<std::size_t>& plan)
{
    HostTransport t;
    CutResult r;
    playSegment(t, fs, plan, kTempoA, 0.0, kSegA, 0.0, r);
    const double ppqAtChange = static_cast<double>(kSegA) / fs * (kTempoA / 60.0);
    // At kTempoB the ppq of the change converts to kSegA x kTempoA / kTempoB samples.
    const double baseB = static_cast<double>(kSegA) * kTempoA / kTempoB;
    playSegment(t, fs, plan, kTempoB, ppqAtChange, kSegB, baseB, r);
    return r;
}

} // namespace

TEST_CASE("HostTransport_IsCutInvariantAtConstantTempo", "[shared][host-transport]")
{
    const std::vector<std::vector<std::size_t>> plans{
        {1}, {7}, {64}, {512}, {2048}, {8192},
        {1, 13, 512, 3, 64, 255, 8192, 2, 997, 128},   // varying
    };

    for (const double fs : {44100.0, 96000.0}) {
        for (const auto& plan : plans) {
            const CutResult r = playPlan(fs, plan);
            INFO("fs " << fs << " plan[0] " << plan[0] << " plan size " << plan.size());
            CHECK(r.samples == kSegA + kSegB);
            CHECK(r.positionMismatches == 0);
            CHECK(r.worstPpqError <= 1e-9);
            CHECK(r.loops == 0);   // continuous playback never reads as a loop, whatever the cut
        }
    }

    // No allocation in begin / at / looped / reset.
    std::size_t allocations = 0;
    {
        HostTransport t;
        const std::vector<std::size_t> plan{1, 13, 512, 3};   // built before the scope opens
        TestHelpers::AllocationScope scope;
        CutResult r;
        playSegment(t, 48000.0, plan, kTempoA, 0.0, 4096, 0.0, r);
        t.begin(nullptr, 48000.0, 64);
        t.reset();
        allocations = scope.getAllocationCount();
    }
    CHECK(allocations == 0);

    // Non-vacuity: the detector counts in this binary.
    std::size_t probe = 0;
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();
        probe = scope.getAllocationCount();
    }
    CHECK(probe > 0);
}

TEST_CASE("HostTransport_LoopDetection", "[shared][host-transport]")
{
    constexpr double kFs = 44100.0;
    constexpr double kTempo = 120.0;
    constexpr std::size_t kN = 441;   // 0.01 s, ppq + 0.02 per call
    HostTransport t;

    auto playCall = [&](double ppq, Steinberg::uint32 state = kPlayingAll) {
        const ProcessContext pc = makeContext(state, kTempo, ppq, kFs);
        t.begin(&pc, kFs, kN);
        return t.looped();
    };
    auto endOf = [&](double ppq) { return ppq + static_cast<double>(kN) / kFs * (kTempo / 60.0); };

    // The first call has no previous call.
    CHECK_FALSE(playCall(8.0));
    // Continuous.
    CHECK_FALSE(playCall(endOf(8.0)));
    const double here = endOf(8.0);

    // A jump back by one bar (4/4) while playing.
    CHECK(playCall(endOf(here) - 4.0));
    const double afterLoop = endOf(here) - 4.0;

    // One ulp below the predicted end: not a loop. Exactly on it: not a loop.
    CHECK_FALSE(playCall(std::nextafter(endOf(afterLoop), 0.0)));
    const double ulpCall = std::nextafter(endOf(afterLoop), 0.0);
    CHECK_FALSE(playCall(endOf(ulpCall)));
    const double onEnd = endOf(ulpCall);

    // A forward jump is not a loop.
    CHECK_FALSE(playCall(endOf(onEnd) + 16.0));

    // Stop, then play from the start: not a loop (the stopped call has no position).
    CHECK_FALSE(playCall(0.0, kPlayingAll & ~static_cast<Steinberg::uint32>(ProcessContext::kPlaying)));
    CHECK_FALSE(playCall(0.0));

    // No context in between: not a loop either.
    CHECK_FALSE(playCall(endOf(0.0)));
    t.begin(nullptr, kFs, kN);
    CHECK_FALSE(t.looped());
    CHECK_FALSE(playCall(0.0));

    // reset() forgets the previous call.
    CHECK_FALSE(playCall(endOf(0.0)));
    t.reset();
    CHECK_FALSE(playCall(0.0));
}

TEST_CASE("HostTransport_NoContext", "[shared][host-transport]")
{
    HostTransport t;
    t.begin(nullptr, 96000.0, 300);
    BlockContext ctx = t.at(0, 300);
    CHECK(ctx.tempoBPM == 120.0);
    CHECK(ctx.sampleRate == 96000.0);
    CHECK(ctx.blockSize == 300u);
    CHECK(static_cast<unsigned>(ctx.timeSignatureNumerator) == 4u);
    CHECK(static_cast<unsigned>(ctx.timeSignatureDenominator) == 4u);
    CHECK_FALSE(ctx.isPlaying);
    CHECK_FALSE(ctx.projectTimeMusicValid);
    CHECK(ctx.transportPositionSamples == -1);
    CHECK(t.at(17, 5).transportPositionSamples == -1);
    CHECK_FALSE(t.looped());

    // The last valid tempo survives a call without context; the time signature does not.
    ProcessContext pc = makeContext(kPlayingAll, 133.0, 2.0, 96000.0);
    pc.timeSigNumerator = 7;
    pc.timeSigDenominator = 8;
    t.begin(&pc, 96000.0, 300);
    CHECK(t.at(0, 300).tempoBPM == 133.0);
    t.begin(nullptr, 96000.0, 300);
    ctx = t.at(0, 300);
    CHECK(ctx.tempoBPM == 133.0);
    CHECK(static_cast<unsigned>(ctx.timeSignatureNumerator) == 4u);
    CHECK(static_cast<unsigned>(ctx.timeSignatureDenominator) == 4u);
    CHECK_FALSE(ctx.isPlaying);
    CHECK(ctx.transportPositionSamples == -1);
}

// RUI-008: VST3 gives one tempo per block, the one at its start. When the tempo falls inside the block, the next
// call starts earlier than that tempo predicts, although the transport ran on.
TEST_CASE("HostTransport_TempoDropInsideABlockIsNotALoop", "[shared][host-transport]")
{
    constexpr double kFs = 44100.0;
    HostTransport t;
    auto loopedAt = [&](double tempo, double ppq, std::size_t samples, double cycleEnd = 0.0) {
        ProcessContext pc = makeContext(kPlayingAll, tempo, ppq, kFs);
        if (cycleEnd > 0.0) {
            pc.state |= ProcessContext::kCycleValid | ProcessContext::kCycleActive;
            pc.cycleStartMusic = 0.0;
            pc.cycleEndMusic = cycleEnd;
        }
        t.begin(&pc, kFs, samples);
        return t.looped();
    };
    // The quarters `samples` samples last at `tempo`.
    auto quarters = [](double samples, double tempo) { return samples / kFs * tempo / 60.0; };

    SECTION("a step from 120 to 90 BPM in mid-block")
    {
        CHECK_FALSE(loopedAt(120.0, 8.0, 512));
        const double next = 8.0 + quarters(256.0, 120.0) + quarters(256.0, 90.0);
        CHECK_FALSE(loopedAt(90.0, next, 512));
        CHECK_FALSE(loopedAt(90.0, next + quarters(512.0, 90.0), 512));
    }

    SECTION("a step from 90 to 120 BPM in mid-block")
    {
        CHECK_FALSE(loopedAt(90.0, 8.0, 512));
        CHECK_FALSE(loopedAt(120.0, 8.0 + quarters(256.0, 90.0) + quarters(256.0, 120.0), 512));
    }

    SECTION("a ramp from 120 to 60 BPM, and a jump back inside it")
    {
        constexpr double kRampSeconds = 2.667;
        constexpr double kFallPerSecond = 60.0 / kRampSeconds;
        constexpr std::size_t kN = 1024;
        auto tempoAt = [&](double seconds) { return 120.0 - kFallPerSecond * seconds; };
        auto ppqAt = [&](double seconds) {
            return 8.0 + (120.0 * seconds - 0.5 * kFallPerSecond * seconds * seconds) / 60.0;
        };
        const auto calls = static_cast<std::size_t>(kRampSeconds * kFs) / kN;
        std::size_t falseLoops = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            const double seconds = static_cast<double>(call * kN) / kFs;
            if (loopedAt(tempoAt(seconds), ppqAt(seconds), kN)) ++falseLoops;
        }
        INFO(calls << " calls");
        CHECK(falseLoops == 0);

        // The host loops inside the ramp: 4 quarters back from where it would have been.
        const double seconds = static_cast<double>(calls * kN) / kFs;
        CHECK(loopedAt(tempoAt(seconds), ppqAt(seconds) - 4.0, kN));
    }

    SECTION("real loops are still found")
    {
        // A loop of a sixteenth, at a constant tempo.
        CHECK_FALSE(loopedAt(120.0, 8.0, 512));
        CHECK(loopedAt(120.0, 8.0 + quarters(512.0, 120.0) - 0.25, 512));
        // The same loop, with the tempo falling to 90 BPM at the jump, and rising to 120 BPM at the next one.
        CHECK(loopedAt(90.0, 8.0 + 2.0 * quarters(512.0, 120.0) - 0.5, 512));
        CHECK(loopedAt(120.0, 8.0 + 2.0 * quarters(512.0, 120.0) + quarters(512.0, 90.0) - 0.75, 512));
    }

    SECTION("with the fold at the cycle end")
    {
        t.setFoldsAtCycleEnd(true);
        // The cycle 0 to 4 wraps 441 samples into a call of 1024, the tempo falls 71 samples later. The call reports
        // the wrap itself, and the next one runs on behind the cycle start: no second loop.
        constexpr double kStart = 4.0 - 0.02;
        CHECK_FALSE(loopedAt(120.0, kStart, 1024, 4.0));
        REQUIRE(t.wrapOffset() == 441);
        const double next = kStart + quarters(512.0, 120.0) + quarters(512.0, 90.0) - 4.0;
        CHECK_FALSE(loopedAt(90.0, next, 1024, 4.0));
        // A jump back to the cycle start from the middle of the cycle is a loop.
        CHECK_FALSE(loopedAt(90.0, 2.0, 1024, 4.0));
        CHECK(loopedAt(90.0, 0.0, 1024, 4.0));
    }
}

}} // namespace KRATE_UNITY_ID
