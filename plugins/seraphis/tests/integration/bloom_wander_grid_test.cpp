// ==============================================================================
// Seraphis - the bloom hand-off and the wander walks on absolute time
// ==============================================================================
// Block-rate audit, task T3.10 (specs/block-rate-audit/tasks/T3.10.md): BR-091,
// BR-216, BR-094.
//
//   Seraphis_BloomHandOffIsPartitionInvariant (BR-091, BR-216): the engine raises
//     bloom note-ons at its 64-sample grid points and bloom note-offs at a
//     retirement or a steal. They reached AetherReverb at the END of each render
//     slice, i.e. wherever the host block (or the 2048 cap) ended. The renders of
//     one absolute note script cut into 1, 100, 2048, 8192 and a varying sequence
//     of host blocks must agree with the 512-sample render to
//     max |a - b| <= 1e-4 x peak(512), at 44.1 and 192 kHz.
//   Seraphis_WanderWalkIsIndependentOfEngageHistory (BR-094): at 48 kHz (the
//     reference cell is 557 samples, not a multiple of 64) the width and azimuth
//     walks of an instance whose wander was disengaged and re-engaged must equal,
//     at every engine tick read, those of an instance whose wander ran
//     throughout: the walks advance by 64 at every engine tick in every state
//     (FR-011), so their value at tick k is a function of k alone.
//
// The walks and the effective wander predicate are private members; they are
// read through the explicit-instantiation access idiom of unit/lifecycle_test.cpp
// ([temp.spec]: access checking does not apply to the names in an explicit
// instantiation). Read-only.
//
// NO std::isnan / std::isinf ANYWHERE (the macOS leg builds with -ffast-math).
// ==============================================================================

#include "processor/processor.h"
#include "seraphis_test_fixture.h"

#include "plugin_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Fixture = SeraphisTest::ProcessorFixture;

// -----------------------------------------------------------------------------
// The access shim (read-only).
// -----------------------------------------------------------------------------
struct WidthDriftAccess {
    using MemberPtr = Krate::DSP::BrownianDrift Seraphis::Processor::*;
    friend MemberPtr bloomWanderPrivateMember(WidthDriftAccess);
};

struct AzimuthDriftAccess {
    using MemberPtr = Krate::DSP::BrownianDrift Seraphis::Processor::*;
    friend MemberPtr bloomWanderPrivateMember(AzimuthDriftAccess);
};

struct WanderRunsEffectiveAccess {
    using MemberPtr = bool Seraphis::Processor::*;
    friend MemberPtr bloomWanderPrivateMember(WanderRunsEffectiveAccess);
};

template <typename Access, typename Access::MemberPtr Member>
struct PrivateMemberBinder {
    friend typename Access::MemberPtr bloomWanderPrivateMember(Access) { return Member; }
};

template struct PrivateMemberBinder<WidthDriftAccess, &Seraphis::Processor::widthDrift_>;
template struct PrivateMemberBinder<AzimuthDriftAccess, &Seraphis::Processor::azimuthDrift_>;
template struct PrivateMemberBinder<WanderRunsEffectiveAccess, &Seraphis::Processor::fxWanderRunsEffective_>;

[[nodiscard]] float widthWalkOf(const Seraphis::Processor& processor) noexcept {
    return (processor.*bloomWanderPrivateMember(WidthDriftAccess{})).getCurrentValue();
}

[[nodiscard]] float azimuthWalkOf(const Seraphis::Processor& processor) noexcept {
    return (processor.*bloomWanderPrivateMember(AzimuthDriftAccess{})).getCurrentValue();
}

[[nodiscard]] bool wanderRunsEffectiveOf(const Seraphis::Processor& processor) noexcept {
    return processor.*bloomWanderPrivateMember(WanderRunsEffectiveAccess{});
}

[[nodiscard]] float peakOf(const std::vector<float>& v) {
    float peak = 0.0f;
    for (const float x : v) {
        peak = std::max(peak, std::fabs(x));
    }
    return peak;
}

[[nodiscard]] float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    const std::size_t n = std::min(a.size(), b.size());
    float worst = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        worst = std::max(worst, std::fabs(a[i] - b[i]));
    }
    return worst;
}

// -----------------------------------------------------------------------------
// Case 1: one absolute note script, cut into host blocks.
// -----------------------------------------------------------------------------
constexpr Steinberg::int32 kMaxBlock = 8192;
constexpr double kBloomSendNormalized = 0.6;
constexpr double kRenderSeconds = 3.0;

struct NoteEvent {
    std::size_t position;  // absolute sample at 44.1 kHz, scaled with the rate
    Steinberg::uint16 type;
    Steinberg::int16 pitch;
};

constexpr Steinberg::uint16 kOn = Steinberg::Vst::Event::kNoteOnEvent;
constexpr Steinberg::uint16 kOff = Steinberg::Vst::Event::kNoteOffEvent;
constexpr NoteEvent kScript[] = {
    {.position = 1000, .type = kOn, .pitch = 60},   {.position = 4133, .type = kOn, .pitch = 64},
    {.position = 9001, .type = kOff, .pitch = 60},  {.position = 12345, .type = kOn, .pitch = 67},
    {.position = 30000, .type = kOff, .pitch = 64}, {.position = 30000, .type = kOff, .pitch = 67},
};

struct StereoRender {
    std::vector<float> left, right;
};

[[nodiscard]] std::size_t scaled(std::size_t at441, double sampleRate) {
    return static_cast<std::size_t>(std::llround(static_cast<double>(at441) * sampleRate / 44100.0));
}

[[nodiscard]] StereoRender renderScript(double sampleRate, const std::vector<std::size_t>& blocks,
                                        double bloomSend) {
    Fixture fx;
    REQUIRE(fx.prepare(sampleRate, kMaxBlock) == Steinberg::kResultOk);

    StereoRender r;
    std::size_t total = 0;
    for (const std::size_t n : blocks) {
        total += n;
    }
    r.left.reserve(total);
    r.right.reserve(total);

    bool ok = true;
    std::size_t pos = 0;
    for (const std::size_t n : blocks) {
        if (pos == 0) {
            // The first block: the fresh instance's snap takes it.
            fx.setParam(Seraphis::kAetherBloomSendId, bloomSend);
        }
        for (const NoteEvent& e : kScript) {
            const std::size_t at = scaled(e.position, sampleRate);
            if (at >= pos && at < pos + n) {
                fx.pushEvent(e.type, e.pitch, 0.8f, static_cast<Steinberg::int32>(at - pos));
            }
        }
        ok = ok && (fx.processBlock(static_cast<Steinberg::int32>(n)) == Steinberg::kResultOk);
        r.left.insert(r.left.end(), fx.audioL(), fx.audioL() + n);
        r.right.insert(r.right.end(), fx.audioR(), fx.audioR() + n);
        pos += n;
    }
    REQUIRE(ok);
    REQUIRE(fx.checkCanaries());
    return r;
}

[[nodiscard]] std::vector<std::size_t> constantPlan(std::size_t size, std::size_t total) {
    std::vector<std::size_t> blocks;
    for (std::size_t pos = 0; pos < total; pos += size) {
        blocks.push_back(std::min(size, total - pos));
    }
    return blocks;
}

[[nodiscard]] std::vector<std::size_t> varyingPlan(std::size_t total) {
    static constexpr std::size_t kSeq[] = {1, 7, 513, 64, 2048};
    std::vector<std::size_t> blocks;
    std::size_t pos = 0;
    std::size_t i = 0;
    while (pos < total) {
        const std::size_t n = std::min(kSeq[i % std::size(kSeq)], total - pos);
        blocks.push_back(n);
        pos += n;
        ++i;
    }
    return blocks;
}

// -----------------------------------------------------------------------------
// Case 2: the walks with and without an engage history.
// -----------------------------------------------------------------------------
constexpr double kWanderSampleRate = 48000.0;
constexpr std::size_t kWanderBlock = 512;
// Block-start positions (every ID is still BlockStart): sample 48128 (block 94),
// the first block start at or after 48000, and 192000 (block 375).
constexpr std::size_t kDisengageBlock = 94;
constexpr std::size_t kReengageBlock = 375;
// Read from sample 240128 (block 469) on, for two seconds.
constexpr std::size_t kFirstReadBlock = 469;
constexpr std::size_t kTotalBlocks = kFirstReadBlock + 188;

struct WalkTrace {
    std::vector<float> width, azimuth;
    bool disengaged = false;  // the stage really skipped between the two writes
    bool reengaged = false;   // and really ran again after the second one
};

[[nodiscard]] WalkTrace traceWalks(bool withEngageHistory) {
    Fixture fx;
    REQUIRE(fx.prepare(kWanderSampleRate, static_cast<Steinberg::int32>(kWanderBlock)) == Steinberg::kResultOk);

    WalkTrace t;
    bool ok = true;
    for (std::size_t b = 0; b < kTotalBlocks; ++b) {
        if (b == 0) {
            fx.setParam(Seraphis::kFxWanderDepthId, 1.0);
            fx.setParam(Seraphis::kFxAzimuthDepthId, 1.0);
            fx.pushEvent(Steinberg::Vst::Event::kNoteOnEvent, 60, 0.8f, 0);
        } else if (withEngageHistory && b == kDisengageBlock) {
            fx.setParam(Seraphis::kFxWanderDepthId, 0.0);
            fx.setParam(Seraphis::kFxAzimuthDepthId, 0.0);
        } else if (withEngageHistory && b == kReengageBlock) {
            fx.setParam(Seraphis::kFxWanderDepthId, 1.0);
            fx.setParam(Seraphis::kFxAzimuthDepthId, 1.0);
        }
        ok = ok && (fx.processBlock(static_cast<Steinberg::int32>(kWanderBlock)) == Steinberg::kResultOk);
        if (b > kDisengageBlock && b < kReengageBlock && !wanderRunsEffectiveOf(*fx.proc)) {
            t.disengaged = true;
        }
        if (b >= kFirstReadBlock) {
            t.reengaged = t.reengaged || wanderRunsEffectiveOf(*fx.proc);
            // A block end at 48 kHz / 512 is a multiple of 64: an engine tick.
            t.width.push_back(widthWalkOf(*fx.proc));
            t.azimuth.push_back(azimuthWalkOf(*fx.proc));
        }
    }
    REQUIRE(ok);
    REQUIRE(fx.checkCanaries());
    return t;
}

}  // namespace

TEST_CASE("Seraphis_BloomHandOffIsPartitionInvariant", "[seraphis][block-rate][bloom]") {
    for (const double sampleRate : {44100.0, 192000.0}) {
        CAPTURE(sampleRate);
        const auto total = static_cast<std::size_t>(std::llround(kRenderSeconds * sampleRate));

        const StereoRender reference = renderScript(sampleRate, constantPlan(512, total), kBloomSendNormalized);
        REQUIRE(reference.left.size() == total);
        const float peak = std::max(peakOf(reference.left), peakOf(reference.right));
        INFO("reference peak = " << peak);
        REQUIRE(peak > 1.0e-3f);

        // Non-vacuity: the bloom stage really contributes to the reference.
        {
            const StereoRender dry = renderScript(sampleRate, constantPlan(512, total), 0.0);
            const float bloomPart = std::max(maxAbsDiff(dry.left, reference.left),
                                             maxAbsDiff(dry.right, reference.right));
            INFO("bloom contribution = " << bloomPart);
            REQUIRE(bloomPart > 1.0e-3f * peak);
        }

        const float bar = 1.0e-4f * peak;
        struct Plan {
            const char* name;
            std::vector<std::size_t> blocks;
        };
        const Plan plans[] = {
            {.name = "1", .blocks = constantPlan(1, total)},
            {.name = "100", .blocks = constantPlan(100, total)},
            {.name = "2048", .blocks = constantPlan(2048, total)},
            {.name = "8192", .blocks = constantPlan(8192, total)},
            {.name = "varying", .blocks = varyingPlan(total)},
        };
        for (const Plan& plan : plans) {
            CAPTURE(plan.name);
            const StereoRender got = renderScript(sampleRate, plan.blocks, kBloomSendNormalized);
            REQUIRE(got.left.size() == total);
            const float dl = maxAbsDiff(got.left, reference.left);
            const float dr = maxAbsDiff(got.right, reference.right);
            INFO("worst |diff| L=" << dl << " R=" << dr << " bar=" << bar);
            CHECK(dl <= bar);
            CHECK(dr <= bar);
        }
    }
}

TEST_CASE("Seraphis_WanderWalkIsIndependentOfEngageHistory", "[seraphis][block-rate][wander]") {
    const WalkTrace held = traceWalks(false);
    const WalkTrace cycled = traceWalks(true);

    // Non-vacuity: B's stage really skipped, and really ran again.
    REQUIRE(cycled.disengaged);
    REQUIRE(cycled.reengaged);
    REQUIRE(held.width.size() == cycled.width.size());
    REQUIRE_FALSE(held.width.empty());

    // The walks moved over the read window, so equality is not two constants.
    const auto [wMin, wMax] = std::minmax_element(held.width.begin(), held.width.end());
    REQUIRE(*wMax - *wMin > 1.0e-3f);

    std::size_t widthMismatches = 0;
    std::size_t azimuthMismatches = 0;
    for (std::size_t i = 0; i < held.width.size(); ++i) {
        widthMismatches += (held.width[i] != cycled.width[i]) ? 1u : 0u;
        azimuthMismatches += (held.azimuth[i] != cycled.azimuth[i]) ? 1u : 0u;
    }
    INFO("ticks read = " << held.width.size() << ", width mismatches = " << widthMismatches
                         << ", azimuth mismatches = " << azimuthMismatches);
    CHECK(widthMismatches == 0u);
    CHECK(azimuthMismatches == 0u);
}

}} // namespace KRATE_UNITY_ID
