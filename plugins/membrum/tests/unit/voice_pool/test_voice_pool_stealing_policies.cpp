// ==============================================================================
// Phase 3.1 -- Voice stealing policies
// ==============================================================================
// T3.1.2 -- satisfies FR-121, FR-122, FR-123, FR-128, FR-180.
//
// Parameterized over {4, 8, 16} max polyphony x {Oldest, Quietest, Priority}.
// Stealing victim determination is verified by checking which `meta_` slot
// transitions from Active to Free after the steal is performed.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int    kBlockSize  = 128;

struct PoolFixture
{
    Membrum::VoicePool pool;
    std::vector<float> outL;
    std::vector<float> outR;

    explicit PoolFixture()
        : outL(static_cast<size_t>(kBlockSize), 0.0f)
        , outR(static_cast<size_t>(kBlockSize), 0.0f)
    {
        pool.prepare(kSampleRate, kBlockSize);
    }

    void block() noexcept
    {
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
    }
};

// Find the index of the slot whose note matches `note` and state==Active.
int findActiveSlotByNote(const Membrum::VoicePool& pool,
                         int maxPoly,
                         std::uint8_t note) noexcept
{
    for (int i = 0; i < maxPoly; ++i)
    {
        const auto& m = pool.voiceMeta(i);
        if (m.state == Membrum::VoiceSlotState::Active &&
            m.originatingNote == note)
            return i;
    }
    return -1;
}

} // namespace

TEST_CASE("VoicePool stealing: Oldest steals the earliest noteOnSampleCount",
          "[membrum][voice_pool][phase3_1][stealing]")
{
    for (int maxPoly : {4, 8, 16})
    {
        PoolFixture fix;
        fix.pool.setMaxPolyphony(maxPoly);
        fix.pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Oldest);

        // Fill the pool. Advance sampleCounter_ between notes by processing
        // a block so each voice has a distinct noteOnSampleCount.
        std::vector<std::uint8_t> notes;
        for (int i = 0; i < maxPoly; ++i)
        {
            const auto note = static_cast<std::uint8_t>(36 + i);
            fix.pool.noteOn(note, 0.7f);
            notes.push_back(note);
            fix.block();
        }
        REQUIRE(fix.pool.getActiveVoiceCount() == maxPoly);

        const auto firstNote = notes.front();

        // Trigger one more note -- the first note (oldest) must be stolen.
        const auto stealerNote = static_cast<std::uint8_t>(36 + maxPoly);
        fix.pool.noteOn(stealerNote, 0.7f);
        fix.block();

        INFO("maxPoly=" << maxPoly << " Oldest should have stolen note "
             << static_cast<int>(firstNote));
        CHECK(findActiveSlotByNote(fix.pool, maxPoly, firstNote) == -1);
        CHECK(findActiveSlotByNote(fix.pool, maxPoly, stealerNote) >= 0);
    }
}

TEST_CASE("VoicePool stealing: Priority steals the highest-pitched note",
          "[membrum][voice_pool][phase3_1][stealing]")
{
    for (int maxPoly : {4, 8, 16})
    {
        PoolFixture fix;
        fix.pool.setMaxPolyphony(maxPoly);
        fix.pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Priority);

        std::vector<std::uint8_t> notes;
        for (int i = 0; i < maxPoly; ++i)
        {
            const auto note = static_cast<std::uint8_t>(36 + i);
            fix.pool.noteOn(note, 0.7f);
            notes.push_back(note);
            fix.block();
        }
        REQUIRE(fix.pool.getActiveVoiceCount() == maxPoly);

        // The highest note in the pool is the last one we inserted.
        const std::uint8_t highestNote = notes.back();

        // Trigger the highest pad so Priority (HighestNote) picks a victim.
        const auto stealerNote = static_cast<std::uint8_t>(67);
        fix.pool.noteOn(stealerNote, 0.7f);
        fix.block();

        if (stealerNote > highestNote)
        {
            INFO("maxPoly=" << maxPoly
                 << " Priority should have stolen highest note "
                 << static_cast<int>(highestNote));
            CHECK(findActiveSlotByNote(fix.pool, maxPoly, highestNote) == -1);
        }
        else
        {
            // Same-note retrigger: one Active copy remains.
            int count = 0;
            for (int i = 0; i < maxPoly; ++i)
                if (fix.pool.voiceMeta(i).originatingNote == highestNote &&
                    fix.pool.voiceMeta(i).state == Membrum::VoiceSlotState::Active)
                    ++count;
            CHECK(count == 1);
        }
        CHECK(findActiveSlotByNote(fix.pool, maxPoly, stealerNote) >= 0);
    }
}

TEST_CASE("VoicePool stealing: Quietest steals the lowest currentLevel slot",
          "[membrum][voice_pool][phase3_1][stealing]")
{
    for (int maxPoly : {4, 8, 16})
    {
        PoolFixture fix;
        fix.pool.setMaxPolyphony(maxPoly);
        fix.pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Quietest);

        std::vector<std::uint8_t> notes;
        for (int i = 0; i < maxPoly; ++i)
        {
            const auto note = static_cast<std::uint8_t>(36 + i);
            fix.pool.noteOn(note, 0.7f);
            notes.push_back(note);
            fix.block();
        }
        REQUIRE(fix.pool.getActiveVoiceCount() == maxPoly);

        // Let the envelopes diverge so each voice has a distinct level.
        for (int b = 0; b < 16; ++b)
            fix.block();

        // Expected victim = slot with the lowest steal level (T4.5: the
        // voice's per-sample follower), tiebreak oldest.
        int expectedVictim = -1;
        float bestLevel = 0.0f;
        std::uint64_t bestAge = 0;
        for (int i = 0; i < maxPoly; ++i)
        {
            const auto& m = fix.pool.voiceMeta(i);
            if (m.state != Membrum::VoiceSlotState::Active) continue;
            const float level = fix.pool.mainVoiceStealLevel(i);
            if (expectedVictim < 0 ||
                level < bestLevel ||
                (level == bestLevel && m.noteOnSampleCount < bestAge))
            {
                expectedVictim = i;
                bestLevel = level;
                bestAge = m.noteOnSampleCount;
            }
        }
        REQUIRE(expectedVictim >= 0);
        const std::uint8_t victimNote =
            fix.pool.voiceMeta(expectedVictim).originatingNote;

        const auto stealerNote = static_cast<std::uint8_t>(67);
        fix.pool.noteOn(stealerNote, 0.7f);
        fix.block();

        INFO("maxPoly=" << maxPoly << " Quietest should have stolen note "
             << static_cast<int>(victimNote) << " at slot " << expectedVictim);
        CHECK(findActiveSlotByNote(fix.pool, maxPoly, victimNote) == -1);
        CHECK(findActiveSlotByNote(fix.pool, maxPoly, stealerNote) >= 0);
    }
}

TEST_CASE("VoicePool stealing: silent pool tiebreaks on slot-index ascending",
          "[membrum][voice_pool][phase3_1][stealing][tiebreak]")
{
    // FR-128 edge case: all slots silent => every currentLevel ties at 0.
    // Before any processBlock, every noteOnSampleCount is also 0 (same
    // block), so the selector's preference for the earliest slot picks
    // slot 0.
    PoolFixture fix;
    fix.pool.setMaxPolyphony(4);
    fix.pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Quietest);

    for (int i = 0; i < 4; ++i)
        fix.pool.noteOn(static_cast<std::uint8_t>(36 + i), 0.7f);

    const std::uint8_t victimNote = fix.pool.voiceMeta(0).originatingNote;

    fix.pool.noteOn(67, 0.7f);
    fix.block();

    CHECK(findActiveSlotByNote(fix.pool, 4, victimNote) == -1);
}

namespace {

// Block-rate T4.5 (BR-081): four hits fill a 4-voice Quietest pool, a fifth
// note-on steals. The calls are cut at the events, as the processor's segment
// loop cuts a host block, so only the call lengths between events differ.
constexpr int          kStealMaxBlock = 4096;
constexpr std::uint8_t kStealHits[4]  = {36, 42, 37, 39};  // kick, closed hat, side stick, clap
constexpr int          kStealHitAt[4] = {0, 200, 400, 600};
constexpr std::uint8_t kStealer       = 38;

void prepareStealPool(Membrum::VoicePool& pool)
{
    Membrum::DefaultKit::apply(pool.padConfigsArray());
    pool.prepare(kSampleRate, kStealMaxBlock);
    pool.setMaxPolyphony(4);
    pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Quietest);
}

struct StealRender
{
    std::vector<float> mix;
    int  victimNote = -1;
    bool fullAtSteal = false;
};

StealRender renderStealPartition(int callLen, int stealAt, int total)
{
    Membrum::VoicePool pool;
    prepareStealPool(pool);
    StealRender r;
    r.mix.assign(static_cast<size_t>(total), 0.0f);
    std::vector<float> l(static_cast<size_t>(kStealMaxBlock));
    std::vector<float> rr(static_cast<size_t>(kStealMaxBlock));
    const int eventAt[5] = {kStealHitAt[0], kStealHitAt[1], kStealHitAt[2], kStealHitAt[3], stealAt};
    int next = 0;
    int pos  = 0;
    while (pos < total)
    {
        while (next < 5 && eventAt[next] == pos)
        {
            if (next < 4)
            {
                pool.noteOn(kStealHits[next], 0.8f);
            }
            else
            {
                r.fullAtSteal = pool.getActiveVoiceCount() == 4;
                pool.noteOn(kStealer, 0.8f);
                for (const auto note : kStealHits)
                    if (findActiveSlotByNote(pool, 4, note) == -1)
                        r.victimNote = note;
            }
            ++next;
        }
        int len = std::min(callLen, total - pos);
        if (next < 5)
            len = std::min(len, eventAt[next] - pos);
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(rr.begin(), rr.end(), 0.0f);
        pool.processBlock(l.data(), rr.data(), len);
        for (int i = 0; i < len; ++i)
            r.mix[static_cast<size_t>(pos + i)] = l[static_cast<size_t>(i)] + rr[static_cast<size_t>(i)];
        pos += len;
    }
    return r;
}

} // namespace

TEST_CASE("VoicePool stealing: Quietest victim does not depend on the render-call partition",
          "[membrum][voice_pool][block-rate]")
{
    // Pick the fifth note-on where a 1-sample call reads the ringing kick as
    // the quietest voice (its |y| near a zero crossing) while all four voices
    // still sound, and where the 512-sample partition's last call before it
    // is long. A level measured over the call alone then picks a different
    // victim at 1 sample than at 512.
    int stealAt = -1;
    {
        Membrum::VoicePool pool;
        prepareStealPool(pool);
        std::vector<float> l(1), rr(1);
        int next = 0;
        for (int pos = 0; pos < 44100 && stealAt < 0; ++pos)
        {
            if (next < 4 && kStealHitAt[next] == pos)
                pool.noteOn(kStealHits[next++], 0.8f);
            l[0] = rr[0] = 0.0f;
            pool.processBlock(l.data(), rr.data(), 1);
            const int done = pos + 1;
            if (done < 2205 + kStealHitAt[3] || done % 512 < 256)
                continue;
            if (pool.getActiveVoiceCount() != 4)
                break;
            const int kick = findActiveSlotByNote(pool, 4, kStealHits[0]);
            REQUIRE(kick >= 0);
            const float kickLevel = pool.voiceMeta(kick).currentLevel;
            bool kickQuietest = true;
            for (int s = 0; s < 4; ++s)
                if (s != kick && pool.voiceMeta(s).currentLevel <= kickLevel)
                    kickQuietest = false;
            if (kickQuietest)
            {
                stealAt = done;
                for (int s = 0; s < 4; ++s)
                    UNSCOPED_INFO("1-sample call level at " << done << ": note "
                                  << static_cast<int>(pool.voiceMeta(s).originatingNote)
                                  << " = " << pool.voiceMeta(s).currentLevel);
            }
        }
    }
    REQUIRE(stealAt > 0);

    const int total = stealAt + 22050;
    const StealRender ref = renderStealPartition(512, stealAt, total);
    REQUIRE(ref.fullAtSteal);
    REQUIRE(ref.victimNote >= 0);
    float peak = 0.0f;
    for (const float v : ref.mix)
        peak = std::max(peak, std::fabs(v));
    REQUIRE(peak > 0.0f);

    for (const int callLen : {1, 32, 4096})
    {
        const StealRender got = renderStealPartition(callLen, stealAt, total);
        float maxDiff = 0.0f;
        for (size_t i = 0; i < got.mix.size(); ++i)
            maxDiff = std::max(maxDiff, std::fabs(got.mix[i] - ref.mix[i]));
        INFO("call length " << callLen << ", steal at " << stealAt << ": victim note "
             << got.victimNote << " (512: " << ref.victimNote << "), max |a - b| "
             << maxDiff << ", peak " << peak);
        CHECK(got.fullAtSteal);
        CHECK(got.victimNote == ref.victimNote);
        CHECK(maxDiff <= 1.0e-4f * peak);
    }
}

}} // namespace KRATE_UNITY_ID
