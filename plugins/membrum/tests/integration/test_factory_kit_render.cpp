// ==============================================================================
// Factory kit render test (fix plan T8.2, MB-145)
// ==============================================================================
// The audit's kit-quality probe (specs/membrum-audit/probes/audit_quality_probes.cpp.txt,
// report section 4) as assertions. Harness exactly as the probe: a real Processor
// behind 16 output buses (Membrum::TestRig, T8.1), 48 kHz, block 256, velocity
// 100/127, every enabled pad hit from silence (loading the kit before each hit
// resets the bus limiter), 4 s with the early stop.
//
//   * per enabled pad: finite, not silent (peak >= -60 dBFS), one hit stays more
//     than 0.5 dB under the -1 dBTP bus ceiling (master - 1 dB), |dc| <= 1e-3;
//   * per kit: no pair of sounding pads is a near-duplicate (bandDist < 3 dB AND
//     centroid ratio <= 1.10 AND decay ratio <= 1.20), outside kAllowedNearDuplicates;
//   * across kits: notes 36/38/42/45/49 differ between kits (mean pairwise bandDist
//     >= 3 dB per note, nearest other kit >= 3 dB).
//
// Thresholds are the audit's and the plan's; none is moved to get green. Each case
// prints one "RENDER" summary line (pads, closest approach to the ceiling, worst
// dc, nearest pair) so a run's numbers are in its shard log.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"
#include "unit/preset/kit_sameness_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Membrum::KitTest::isNearDuplicate;
using Membrum::TestRig::bandDistanceDb;
using Membrum::TestRig::FactoryKit;
using Membrum::TestRig::HitFeatures;
using Membrum::TestRig::ProcessorRig;

constexpr double kSampleRate = 48000.0;
constexpr float kVelocity100 = 100.0f / 127.0f;
constexpr double kSilentPeakDb = -60.0;
constexpr double kCeilingMarginDb = -0.5;
constexpr double kMaxDc = 1.0e-3;
constexpr double kDistinctKitDb = 3.0;

// A pair a user ruling kept alike on purpose (fix plan T5.7-T5.14). A pair lists the
// kit's name, the two notes and, in a comment, the ruling's commit. No ruling kept a
// pair alike: T5.7-T5.13 separated every near-duplicate, and T5.14's accepted pads are
// quiet Feedback pads (level), not alike pairs. No other entry is allowed.
struct AllowedPair
{
    const char* kit;
    int noteA;
    int noteB;
};
constexpr std::array<AllowedPair, 0> kAllowedNearDuplicates{};

bool isAllowedNearDuplicate(const std::string& kit, int noteA, int noteB)
{
    for (const auto& a : kAllowedNearDuplicates)
        if (kit == a.kit && ((a.noteA == noteA && a.noteB == noteB) || (a.noteA == noteB && a.noteB == noteA)))
            return true;
    return false;
}

struct PadRender
{
    int note = 0;
    HitFeatures f;
};

// Hit every enabled pad of the rig's loaded kit from silence and assert the per-pad
// level, silence, finiteness and dc bars. `hit(note, samples)` renders one pad from a
// reset rig. Returns the sounding pads.
template <typename HitFn>
std::vector<PadRender> checkEveryPad(ProcessorRig& rig, const std::string& kitName, double masterGainNorm,
                                     HitFn&& hit)
{
    const double masterDb = -24.0 + 36.0 * masterGainNorm;
    const double ceilingDb = masterDb - 1.0;
    const int samples = static_cast<int>(kSampleRate * 4.0);

    std::vector<PadRender> sounding;
    int enabled = 0;
    double closest = -1000.0;
    int closestNote = 0;
    double worstDc = 0.0;
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        const auto& cfg = rig.proc->voicePoolForTest().padConfig(p);
        if (cfg.enabled < 0.5f)
            continue;
        ++enabled;
        const int note = 36 + p;
        const auto r = hit(note, samples);
        const HitFeatures f = Membrum::TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite);
        const double margin = f.peakDb - ceilingDb;

        INFO("kit " << kitName << " note " << note << " exciter " << static_cast<int>(cfg.exciterType) << " body "
                    << static_cast<int>(cfg.bodyModel) << " peakDb " << f.peakDb << " ceilingDb " << ceilingDb
                    << " margin " << margin << " dc " << f.dc << " nonFinite " << f.nonFinite);
        CHECK(f.nonFinite == 0);
        CHECK(f.peakDb >= kSilentPeakDb);
        CHECK(margin < kCeilingMarginDb);
        CHECK(std::abs(f.dc) <= kMaxDc);

        if (margin > closest)
        {
            closest = margin;
            closestNote = note;
        }
        worstDc = std::max(worstDc, std::abs(f.dc));
        if (!f.silent())
            sounding.push_back({note, f});
    }
    std::printf("RENDER %s | enabled %d | closest to ceiling %.2f dB (note %d) | worst |dc| %.6f\n", kitName.c_str(),
                enabled, closest, closestNote, worstDc);
    return sounding;
}

void checkNoNearDuplicates(const std::string& kitName, const std::vector<PadRender>& pads)
{
    double nearest = 1.0e9;
    int nearestA = 0;
    int nearestB = 0;
    for (std::size_t i = 0; i < pads.size(); ++i)
        for (std::size_t j = i + 1; j < pads.size(); ++j)
        {
            const auto& a = pads[i];
            const auto& b = pads[j];
            const double bd = bandDistanceDb(a.f, b.f);
            if (bd < nearest)
            {
                nearest = bd;
                nearestA = a.note;
                nearestB = b.note;
            }
            if (isAllowedNearDuplicate(kitName, a.note, b.note))
                continue;
            INFO("kit " << kitName << " notes " << a.note << " / " << b.note << " bandDist " << bd
                        << " dB, centroid " << a.f.centroidHz << " / " << b.f.centroidHz << " Hz, decay "
                        << a.f.decayS << " / " << b.f.decayS << " s");
            CHECK_FALSE(isNearDuplicate(a.f, b.f));
        }
    std::printf("RENDER %s | pairs %zu | nearest pair notes %d / %d at bandDist %.2f dB\n", kitName.c_str(),
                pads.size() * (pads.size() - 1) / 2, nearestA, nearestB, nearest);
}

void runFactoryKit(int index)
{
    const FactoryKit kit = Membrum::TestRig::loadFactoryKit(index);
    INFO("kit " << kit.category << "/" << kit.name);
    REQUIRE(kit.ok);

    ProcessorRig rig(kSampleRate);
    Membrum::TestRig::loadKitInto(rig, kit);
    const auto pads = checkEveryPad(rig, kit.name, kit.snap.masterGainNorm, [&](int note, int samples) {
        return Membrum::TestRig::hitPad(rig, kit, note, kVelocity100, samples, -1);
    });
    checkNoNearDuplicates(kit.name, pads);
}

#define MEMBRUM_FACTORY_KIT_RENDER(N)                                                                          \
    TEST_CASE("Factory kit renders clean: kit " #N, "[membrum][processor][factory][render][long]")           \
    {                                                                                                          \
        runFactoryKit(N);                                                                                      \
    }

} // namespace

MEMBRUM_FACTORY_KIT_RENDER(0)
MEMBRUM_FACTORY_KIT_RENDER(1)
MEMBRUM_FACTORY_KIT_RENDER(2)
MEMBRUM_FACTORY_KIT_RENDER(3)
MEMBRUM_FACTORY_KIT_RENDER(4)
MEMBRUM_FACTORY_KIT_RENDER(5)
MEMBRUM_FACTORY_KIT_RENDER(6)
MEMBRUM_FACTORY_KIT_RENDER(7)
MEMBRUM_FACTORY_KIT_RENDER(8)
MEMBRUM_FACTORY_KIT_RENDER(9)
MEMBRUM_FACTORY_KIT_RENDER(10)
MEMBRUM_FACTORY_KIT_RENDER(11)
MEMBRUM_FACTORY_KIT_RENDER(12)
MEMBRUM_FACTORY_KIT_RENDER(13)
MEMBRUM_FACTORY_KIT_RENDER(14)
MEMBRUM_FACTORY_KIT_RENDER(15)
MEMBRUM_FACTORY_KIT_RENDER(16)
MEMBRUM_FACTORY_KIT_RENDER(17)
MEMBRUM_FACTORY_KIT_RENDER(18)
MEMBRUM_FACTORY_KIT_RENDER(19)

// The default kit (DefaultKit::apply in initialize, no setState): the per-pad bars. Its
// same-category sameness is T5.8's case; the pair rule is a factory-kit rule.
TEST_CASE("Default kit renders clean", "[membrum][processor][factory][render][long]")
{
    ProcessorRig rig(kSampleRate);
    constexpr double kDefaultMasterGainNorm = 0.5; // Processor::masterGainNorm_ default
    checkEveryPad(rig, "Default kit", kDefaultMasterGainNorm, [&](int note, int samples) {
        // Reset the voices and the bus limiter without touching the kit.
        rig.proc->setActive(false);
        rig.proc->setActive(true);
        return Membrum::TestRig::render(rig, {Membrum::TestRig::onAt(0, note, kVelocity100)}, samples);
    });
}

// Per-push sentinel (a finiteness guard never gets [long]): every enabled pad of a kit
// renders 0.5 s without one non-finite sample. One case per kit, so the gate's shards
// spread the 20 kits (all kits in one case took 30.5 s, the slowest render case).
static void runFiniteKit(int k)
{
    ProcessorRig rig(kSampleRate);
    const int samples = static_cast<int>(kSampleRate * 0.5);
    int padsRendered = 0;
    const FactoryKit kit = Membrum::TestRig::loadFactoryKit(k);
    INFO("kit " << kit.category << "/" << kit.name);
    REQUIRE(kit.ok);
    Membrum::TestRig::loadKitInto(rig, kit);
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        if (rig.proc->voicePoolForTest().padConfig(p).enabled < 0.5f)
            continue;
        const auto r = Membrum::TestRig::hitPad(rig, kit, 36 + p, kVelocity100, samples, -1);
        INFO("note " << 36 + p << " nonFinite " << r.nonFinite);
        CHECK(r.nonFinite == 0);
        ++padsRendered;
    }
    CHECK(padsRendered > 0);
}

#define MEMBRUM_FACTORY_KIT_FINITE(N)                                                                          \
    TEST_CASE("Factory kits: every enabled pad renders finite: kit " #N, "[membrum][processor][factory][render]") \
    {                                                                                                          \
        runFiniteKit(N);                                                                                       \
    }

MEMBRUM_FACTORY_KIT_FINITE(0)
MEMBRUM_FACTORY_KIT_FINITE(1)
MEMBRUM_FACTORY_KIT_FINITE(2)
MEMBRUM_FACTORY_KIT_FINITE(3)
MEMBRUM_FACTORY_KIT_FINITE(4)
MEMBRUM_FACTORY_KIT_FINITE(5)
MEMBRUM_FACTORY_KIT_FINITE(6)
MEMBRUM_FACTORY_KIT_FINITE(7)
MEMBRUM_FACTORY_KIT_FINITE(8)
MEMBRUM_FACTORY_KIT_FINITE(9)
MEMBRUM_FACTORY_KIT_FINITE(10)
MEMBRUM_FACTORY_KIT_FINITE(11)
MEMBRUM_FACTORY_KIT_FINITE(12)
MEMBRUM_FACTORY_KIT_FINITE(13)
MEMBRUM_FACTORY_KIT_FINITE(14)
MEMBRUM_FACTORY_KIT_FINITE(15)
MEMBRUM_FACTORY_KIT_FINITE(16)
MEMBRUM_FACTORY_KIT_FINITE(17)
MEMBRUM_FACTORY_KIT_FINITE(18)
MEMBRUM_FACTORY_KIT_FINITE(19)
static_assert(Membrum::TestRig::kFactoryKits.size() == 20, "one finite-sentinel case per factory kit");

// Notes 36/38/42/45/49 of every kit: the same note must not sound alike across kits
// (mean pairwise bandDist per note) and no kit may have a twin (nearest other kit,
// mean over the notes both have). Port of the probe's runCrossKit.
TEST_CASE("Factory kits are distinct from each other", "[membrum][processor][factory][render][long]")
{
    constexpr std::array<int, 5> notes{36, 38, 42, 45, 49};
    constexpr std::size_t kKits = Membrum::TestRig::kFactoryKits.size();
    const int samples = static_cast<int>(kSampleRate * 4.0);

    std::array<std::array<HitFeatures, notes.size()>, kKits> feats{};
    std::array<std::array<bool, notes.size()>, kKits> present{};
    std::array<std::string, kKits> names;
    ProcessorRig rig(kSampleRate);
    for (std::size_t k = 0; k < kKits; ++k)
    {
        const FactoryKit kit = Membrum::TestRig::loadFactoryKit(static_cast<int>(k));
        INFO("kit " << kit.category << "/" << kit.name);
        REQUIRE(kit.ok);
        names[k] = kit.name;
        Membrum::TestRig::loadKitInto(rig, kit);
        for (std::size_t n = 0; n < notes.size(); ++n)
        {
            if (rig.proc->voicePoolForTest().padConfig(notes[n] - 36).enabled < 0.5f)
                continue;
            const auto r = Membrum::TestRig::hitPad(rig, kit, notes[n], kVelocity100, samples, -1);
            const HitFeatures f = Membrum::TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite);
            if (f.silent())
                continue;
            feats[k][n] = f;
            present[k][n] = true;
        }
    }

    for (std::size_t n = 0; n < notes.size(); ++n)
    {
        double sum = 0.0;
        int count = 0;
        for (std::size_t a = 0; a < kKits; ++a)
            for (std::size_t b = a + 1; b < kKits; ++b)
                if (present[a][n] && present[b][n])
                {
                    sum += bandDistanceDb(feats[a][n], feats[b][n]);
                    ++count;
                }
        REQUIRE(count > 0);
        const double mean = sum / count;
        INFO("note " << notes[n] << " mean pairwise bandDist " << mean << " dB over " << count << " kit pairs");
        CHECK(mean >= kDistinctKitDb);
        std::printf("RENDER cross-kit note %d | mean pairwise bandDist %.2f dB over %d pairs\n", notes[n], mean, count);
    }

    double nearestOverall = 1.0e9;
    for (std::size_t a = 0; a < kKits; ++a)
    {
        double best = 1.0e9;
        std::size_t bestKit = a;
        for (std::size_t b = 0; b < kKits; ++b)
        {
            if (a == b)
                continue;
            double s = 0.0;
            int c = 0;
            for (std::size_t n = 0; n < notes.size(); ++n)
                if (present[a][n] && present[b][n])
                {
                    s += bandDistanceDb(feats[a][n], feats[b][n]);
                    ++c;
                }
            if (c == 0)
                continue;
            if (s / c < best)
            {
                best = s / c;
                bestKit = b;
            }
        }
        INFO("kit " << names[a] << " nearest other kit " << names[bestKit] << " at " << best << " dB");
        CHECK(best >= kDistinctKitDb);
        nearestOverall = std::min(nearestOverall, best);
    }
    std::printf("RENDER cross-kit | nearest kit pair %.2f dB\n", nearestOverall);
}

}} // namespace KRATE_UNITY_ID
#undef MEMBRUM_FACTORY_KIT_RENDER
#undef MEMBRUM_FACTORY_KIT_FINITE
