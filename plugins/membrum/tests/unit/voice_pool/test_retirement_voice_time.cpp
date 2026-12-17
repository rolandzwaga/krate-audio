// ==============================================================================
// Voice retirement is decided in voice time and handed to the allocator at
// that sample (block-rate audit T4.7: BR-206, BR-083)
// ==============================================================================
// A DrumVoice used to decide retirement once, at the end of each processBlock
// call, and VoicePool told the allocator a voice had finished only at its NEXT
// processBlock call. Whether a later note-on found a free slot or issued a
// Steal therefore depended on where the host cut its blocks. A voice now
// retires at a point of its voice-time control grid, decided at the start of
// the chunk that starts there, and the pool frees the slot at the end of the
// very call in which the voice retired.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_config_apply.h"
#include "voice_pool/voice_pool.h"
#include "voice_pool/voice_stealing_policy.h"

#include <algorithm>
#include <array>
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

constexpr double kSr = 44100.0;
constexpr int kMaxBlock = 8192;

/// The varying partition (block 0 below), repeated.
const std::vector<int> kVarying = {1, 7, 513, 64, 2048, 3, 900};

/// The length of call number `call` of a partition (`block` 0 = varying).
int callLength(int block, std::size_t call)
{
    return block > 0 ? block : kVarying[call % kVarying.size()];
}

struct Render
{
    std::vector<float> out;
    std::vector<long> callEnds;  // the sample count after each call
    long retiredAt = -1;         // end of the first call after which nothing was active
};

/// The end of the call of `r` that renders sample `s`.
long endOfCallContaining(const Render& r, long s)
{
    for (const long e : r.callEnds)
    {
        if (e > s)
            return e;
    }
    return -1;
}

float peakOf(const std::vector<float>& x)
{
    float p = 0.0f;
    for (const float v : x)
        p = std::max(p, std::fabs(v));
    return p;
}

/// max |a - b| and the first sample where |a - b| exceeds `bar` (-1: none).
float maxDiff(const std::vector<float>& a, const std::vector<float>& b, float bar,
              long& firstOver)
{
    float d = 0.0f;
    firstOver = -1;
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const float e = std::fabs(a[i] - b[i]);
        if (e > bar && firstOver < 0)
            firstOver = static_cast<long>(i);
        d = std::max(d, e);
    }
    return d;
}

// ------------------------------------------------------------------------------
// Case 1: one low tom through a bare VoicePool, no note-off
// ------------------------------------------------------------------------------

Render renderPoolTom(int block)
{
    const long total = static_cast<long>(3.0 * kSr);
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->prepare(kSr, kMaxBlock);
    Membrum::DefaultKit::apply(pool->padConfigsArray());
    pool->noteOn(45, 0.8f);

    Render r;
    r.out.assign(static_cast<std::size_t>(total), 0.0f);
    std::vector<float> l(static_cast<std::size_t>(kMaxBlock), 0.0f);
    std::vector<float> rr(static_cast<std::size_t>(kMaxBlock), 0.0f);
    long rendered = 0;
    std::size_t call = 0;
    while (rendered < total)
    {
        const int n = static_cast<int>(std::min<long>(callLength(block, call++), total - rendered));
        pool->processBlock(l.data(), rr.data(), n);
        std::copy(l.begin(), l.begin() + n, r.out.begin() + rendered);
        rendered += n;
        r.callEnds.push_back(rendered);
        if (r.retiredAt < 0 && !pool->isAnyVoiceActive())
            r.retiredAt = rendered;
    }
    return r;
}

// ------------------------------------------------------------------------------
// Case 2: the steal-oldest hit pattern of the block-rate probe
// ------------------------------------------------------------------------------

struct Event
{
    long sample;
    std::uint8_t note;
    float velocity;  // 0 = note-off
};

std::vector<Event> stealPattern()
{
    // Crash, ride, floor tom, low tom, china, crash 2, cowbell, agogo, kick,
    // snare; 0.1 s apart from 0.1 s, each held 0.6 s.
    const std::uint8_t pads[] = {49, 51, 41, 45, 52, 57, 56, 67, 36, 38};
    std::vector<Event> ev;
    for (int i = 0; i < 10; ++i)
    {
        const double on = 0.1 + 0.1 * i;
        const float vel = 0.6f + 0.04f * static_cast<float>(i);
        ev.push_back({static_cast<long>(std::llround(on * kSr)), pads[i], vel});
        ev.push_back({static_cast<long>(std::llround((on + 0.6) * kSr)), pads[i], 0.0f});
    }
    std::stable_sort(ev.begin(), ev.end(),
                     [](const Event& a, const Event& b) { return a.sample < b.sample; });
    return ev;
}

Render renderPoolSteal(int block)
{
    const long total = static_cast<long>(2.5 * kSr);
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->prepare(kSr, kMaxBlock);
    Membrum::DefaultKit::apply(pool->padConfigsArray());
    pool->setMaxPolyphony(4);
    pool->setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Oldest);
    const std::vector<Event> events = stealPattern();

    Render r;
    r.out.assign(static_cast<std::size_t>(total), 0.0f);
    std::vector<float> l(static_cast<std::size_t>(kMaxBlock), 0.0f);
    std::vector<float> rr(static_cast<std::size_t>(kMaxBlock), 0.0f);
    std::size_t next = 0;
    long pos = 0;
    std::size_t call = 0;
    while (pos < total)
    {
        const long blockEnd = std::min<long>(pos + callLength(block, call++), total);
        // Split the host block at the event offsets, as the processor does.
        long s = pos;
        while (s < blockEnd)
        {
            while (next < events.size() && events[next].sample == s)
            {
                const Event& e = events[next++];
                if (e.velocity > 0.0f)
                    pool->noteOn(e.note, e.velocity);
                else
                    pool->noteOff(e.note);
            }
            long segEnd = blockEnd;
            if (next < events.size() && events[next].sample < segEnd)
                segEnd = events[next].sample;
            const int n = static_cast<int>(segEnd - s);
            pool->processBlock(l.data(), rr.data(), n, static_cast<int>(s - pos));
            std::copy(l.begin(), l.begin() + n, r.out.begin() + s);
            s = segEnd;
            r.callEnds.push_back(s);
        }
        pos = blockEnd;
    }
    return r;
}

// ------------------------------------------------------------------------------
// Case 3: one DrumVoice whose only end is the safety net
// ------------------------------------------------------------------------------

Render renderVoiceNet(int block)
{
    const long total = static_cast<long>(8.0 * kSr);
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    auto v = std::make_unique<Membrum::DrumVoice>();
    v->prepare(kSr, 0u);
    Membrum::applyPadConfigToVoice(*v, Membrum::applyMacroOffsets(pads[45 - 36]));
    v->setAutoReleaseBypassForTest(true);
    v->noteOn(0.8f);

    Render r;
    r.out.assign(static_cast<std::size_t>(total), 0.0f);
    long rendered = 0;
    std::size_t call = 0;
    while (rendered < total)
    {
        const int n = static_cast<int>(std::min<long>(callLength(block, call++), total - rendered));
        v->processBlock(r.out.data() + rendered, n);
        rendered += n;
        r.callEnds.push_back(rendered);
        if (r.retiredAt < 0 && !v->isActive())
            r.retiredAt = rendered;
    }
    return r;
}

/// Every partition nulls against the 512 render and, with `checkRetirement`,
/// retires in the call that holds the block-1 render's last active sample.
template <typename RenderFn>
void requireSameRetirementAndNull(RenderFn render, bool checkRetirement)
{
    const Render one = render(1);
    const Render ref = render(512);
    const float peak = peakOf(ref.out);
    const float bar = 1.0e-4f * peak;
    REQUIRE(peak > 0.0f);
    if (checkRetirement)
        REQUIRE(one.retiredAt > 0);
    INFO("block-1 retirement after sample " << one.retiredAt);
    for (const int block : {1, 2, 7, 32, 64, 441, 512, 2048, 8192, 0})
    {
        const Render got = block == 1 ? one : render(block);
        INFO("block " << (block > 0 ? block : -1) << " (-1 = varying)");
        if (checkRetirement)
        {
            const long expected = endOfCallContaining(got, one.retiredAt - 1);
            INFO("retired after " << got.retiredAt << ", expected " << expected);
            CHECK(got.retiredAt == expected);
        }
        long firstOver = -1;
        const float d = maxDiff(got.out, ref.out, bar, firstOver);
        INFO("max |a - b| = " << d << ", bar " << bar << " (peak " << peak
                              << "), first over the bar at sample " << firstOver);
        CHECK(d <= bar);
    }
}

} // namespace

TEST_CASE("A voice retires at the same voice sample at every block size",
          "[voice_pool][release][block-size][membrum]")
{
    requireSameRetirementAndNull(renderPoolTom, true);
}

TEST_CASE("A note after a retirement takes the same slot at every block size",
          "[voice_pool][steal][block-size][membrum]")
{
    requireSameRetirementAndNull(renderPoolSteal, false);
}

TEST_CASE("The safety net retires at the same voice sample at every block size",
          "[voice_pool][release][block-size][membrum]")
{
    requireSameRetirementAndNull(renderVoiceNet, true);
}

}} // namespace KRATE_UNITY_ID
