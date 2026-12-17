// ==============================================================================
// Factory kit sameness (fix plan T5.7-T5.13)
// ==============================================================================
// Pads a kit presents as different sounds must not render as near-duplicates
// under the audit's rule (bandDist < 3 dB, centroid ratio <= 1.10, decay ratio
// <= 1.20), and where the generator's comment states how two pads differ, the
// render shows it.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "kit_sameness_helpers.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum::KitTest;

// MB-192: crash 2 (note 57) is the "darker/larger sister" of crash 1 (note 49).
TEST_CASE("Factory kit sameness: Acoustic Studio Kit crash 2 is a darker, longer crash than crash 1",
          "[preset][kit_sameness]")
{
    const Feat crash1 = renderFactoryPad("Acoustic", "Acoustic Studio Kit", 49, 4.0);
    const Feat crash2 = renderFactoryPad("Acoustic", "Acoustic Studio Kit", 57, 4.0);
    REQUIRE_FALSE(crash1.silent());
    REQUIRE_FALSE(crash2.silent());

    const double bd = Membrum::TestRig::bandDistanceDb(crash1, crash2);
    INFO("bandDist " << bd << " dB; centroid 49 " << crash1.centroidHz << " Hz, 57 " << crash2.centroidHz
                     << " Hz (ratio " << crash2.centroidHz / crash1.centroidHz << "); decay 49 " << crash1.decayS
                     << " s, 57 " << crash2.decayS << " s (ratio " << crash2.decayS / crash1.decayS << "); peak 49 "
                     << crash1.peakDb << ", 57 " << crash2.peakDb << " dBFS");
    CHECK(bd >= 3.0);
    CHECK(crash2.centroidHz <= 0.90 * crash1.centroidHz);
    CHECK(crash2.decayS >= 1.2 * crash1.decayS);
    CHECK_FALSE(isNearDuplicate(crash1, crash2));
}

// MB-186: the closed (42), pedal (44) and open (46) metal hats are three
// different hats, and the open hat rings at least three times as long as the
// closed one. NoiseBurst hats vary from hit to hit (single hits span up to 9 dB
// of band distance; the 42/44 centroid ratio of an 8-hit mean spans 4 % over
// disjoint hit sets, as wide as its margin), so each hat is read as the mean of
// 32 hits, all three from one load of the kit (fix plan T8.6 follow-up).
TEST_CASE("Factory kit sameness: Experimental FX Kit metal hats 42/44/46 are distinct",
          "[preset][kit_sameness]")
{
    constexpr int kHits = 32;
    const auto hats = renderFactoryPadMeans("Unnatural", "Experimental FX Kit", {42, 44, 46}, 2.0, kHits);
    const Feat& closed = hats[0];
    const Feat& pedal = hats[1];
    const Feat& open = hats[2];
    REQUIRE_FALSE(closed.silent());
    REQUIRE_FALSE(pedal.silent());
    REQUIRE_FALSE(open.silent());

    const auto pairInfo = [](const Feat& a, const Feat& b) {
        std::ostringstream s;
        s << "bandDist " << bandDist(a, b) << " dB, centroid ratio " << ratioHiLo(a.centroidHz, b.centroidHz)
          << ", decay ratio " << ratioHiLo(a.decayS, b.decayS);
        return s.str();
    };
    INFO("42: peak " << closed.peakDb << " dBFS, rms500 " << closed.rms500Db << " dBFS, decay " << closed.decayS
                     << " s, centroid " << closed.centroidHz << " Hz");
    INFO("44: peak " << pedal.peakDb << " dBFS, rms500 " << pedal.rms500Db << " dBFS, decay " << pedal.decayS
                     << " s, centroid " << pedal.centroidHz << " Hz");
    INFO("46: peak " << open.peakDb << " dBFS, rms500 " << open.rms500Db << " dBFS, decay " << open.decayS
                     << " s, centroid " << open.centroidHz << " Hz");
    INFO("42/44: " << pairInfo(closed, pedal));
    INFO("42/46: " << pairInfo(closed, open));
    INFO("44/46: " << pairInfo(pedal, open));
    CHECK_FALSE(isNearDuplicate(closed, pedal));
    CHECK_FALSE(isNearDuplicate(closed, open));
    CHECK_FALSE(isNearDuplicate(pedal, open));
    CHECK(open.decayS >= 3.0 * closed.decayS);
}

namespace {

// MB-187 to MB-191: the pedal hat (44) is its own foot-closed "chick", not a
// copy of the closed hat (42): at least 3 dB of band distance from it, no
// longer and no louder, and not a near-duplicate of the open hat (46). The
// NoiseBurst hats vary from hit to hit (the peak of an 8-hit mean still spans
// up to 4 dB), so each hat is read as the mean of 32 hits.
void checkPedalHatDiffers(const std::string& category, const std::string& kitName)
{
    constexpr int kHits = 32;
    const Feat closed = renderFactoryPadMean(category, kitName, 42, 2.0, kHits);
    const Feat pedal = renderFactoryPadMean(category, kitName, 44, 2.0, kHits);
    const Feat open = renderFactoryPadMean(category, kitName, 46, 2.0, kHits);
    REQUIRE_FALSE(closed.silent());
    REQUIRE_FALSE(pedal.silent());
    REQUIRE_FALSE(open.silent());

    INFO(kitName);
    INFO("42: peak " << closed.peakDb << " dBFS, rms500 " << closed.rms500Db << " dBFS, decay " << closed.decayS
                     << " s, centroid " << closed.centroidHz << " Hz");
    INFO("44: peak " << pedal.peakDb << " dBFS, rms500 " << pedal.rms500Db << " dBFS, decay " << pedal.decayS
                     << " s, centroid " << pedal.centroidHz << " Hz");
    INFO("46: peak " << open.peakDb << " dBFS, rms500 " << open.rms500Db << " dBFS, decay " << open.decayS
                     << " s, centroid " << open.centroidHz << " Hz");
    INFO("42/44 bandDist " << bandDist(closed, pedal) << " dB; 44/46 bandDist " << bandDist(pedal, open)
                           << " dB, centroid ratio " << ratioHiLo(pedal.centroidHz, open.centroidHz)
                           << ", decay ratio " << ratioHiLo(pedal.decayS, open.decayS));
    CHECK(bandDist(closed, pedal) >= 3.0);
    CHECK(pedal.decayS <= 1.05 * closed.decayS);
    CHECK(pedal.peakDb <= closed.peakDb + 0.5);
    CHECK_FALSE(isNearDuplicate(pedal, open));
}

} // namespace

TEST_CASE("Factory kit sameness: 808 Electronic Kit pedal hat 44 differs from closed hat 42", "[preset][kit_sameness]")
{
    checkPedalHatDiffers("Electronic", "808 Electronic Kit");
}

// MB-188 (VERIFY-FIRST): a real TR-909 has no pedal voice; pad 44 still gets
// its own chick (user ruling, pre-authorized 2026-11-28).
TEST_CASE("Factory kit sameness: 909 Drum Machine pedal hat 44 differs from closed hat 42", "[preset][kit_sameness]")
{
    checkPedalHatDiffers("Electronic", "909 Drum Machine");
}

TEST_CASE("Factory kit sameness: Jazz Brushes pedal hat 44 differs from closed hat 42", "[preset][kit_sameness]")
{
    checkPedalHatDiffers("Acoustic", "Jazz Brushes");
}

TEST_CASE("Factory kit sameness: Vintage Wood pedal hat 44 differs from closed hat 42", "[preset][kit_sameness]")
{
    checkPedalHatDiffers("Acoustic", "Vintage Wood");
}

TEST_CASE("Factory kit sameness: LinnDrum CR-78 pedal hat 44 differs from closed hat 42", "[preset][kit_sameness]")
{
    checkPedalHatDiffers("Electronic", "LinnDrum CR-78");
}

namespace {

bool padEnabled(const Membrum::State::PadSnapshot& pad)
{
    return pad.sound[Membrum::kSlotEnabled] >= 0.5;
}

int factoryKitIndex(const std::string& category, const std::string& kitName)
{
    for (std::size_t i = 0; i < Membrum::TestRig::kFactoryKits.size(); ++i)
    {
        const auto& ref = Membrum::TestRig::kFactoryKits[i];
        if (category == ref.category && kitName == ref.name)
            return static_cast<int>(i);
    }
    return -1;
}

// The enabled pads among `notes` of a loaded factory kit: each note and the
// mean of `hits` hits (hit numbers 0 .. hits - 1 of the per-hit seeding), each
// from silence on a freshly reset processor and analysed over `seconds`.
// reloadEachHit false resets (reloads the kit) only before a pad's first hit and
// after a hit that still sounds at the end of its window: a hit that decayed
// inside the window leaves the next one starting from silence anyway, and the
// reset (setActive) costs more than the render.
struct PadReading
{
    int note = 0;
    Feat feat;
};

std::vector<PadReading> readEnabledPads(const Membrum::TestRig::FactoryKit& kit, const std::vector<int>& notes,
                                        double seconds, int hits, bool reloadEachHit = true)
{
    namespace R = Membrum::TestRig;
    std::vector<PadReading> out;
    R::ProcessorRig rig(kSampleRate);
    for (const int note : notes)
    {
        const int p = note - 36;
        if (p < 0 || p >= Membrum::kNumPads || !padEnabled(kit.snap.pads[static_cast<std::size_t>(p)]))
            continue;
        std::vector<Feat> feats;
        for (int h = 0; h < hits; ++h)
        {
            if (reloadEachHit || feats.empty() || feats.back().decayOver)
                R::loadKitInto(rig, kit);
            rig.proc->voicePoolForTest().setPadHitCountForTest(p, static_cast<std::uint32_t>(h));
            const auto r = R::render(rig, {R::onAt(0, note, kVelocity100)}, static_cast<int>(kSampleRate * seconds));
            feats.push_back(R::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite));
        }
        out.push_back({.note = note, .feat = meanOf(feats)});
    }
    return out;
}

} // namespace

// MB-185: the Tabla kit's 32 pads are 32 voices; no two enabled pads render as
// near-duplicates under the audit's rule, whatever their pad category. A single
// hit of these pads spans up to 2 dB of band distance and 0.4 of centroid ratio
// against another pad (per-hit seeding), so each pad is read as the mean of 6
// hits. Rendering all 32 pads 6 times takes about 35 s, so the case reads the
// pads of every pair the audit or the fix found near-duplicate (36/42, 38/53,
// 38/59, 38/66, 43/64, 44/48, 53/59, 53/66, 59/66) plus each one's nearest
// neighbour by band distance (39, 45, 52, 63).
TEST_CASE("Factory kit sameness: Tabla has no near-duplicate pads", "[preset][kit_sameness]")
{
    constexpr int kHits = 6;
    const std::vector<int> notes{36, 38, 39, 42, 43, 44, 45, 48, 52, 53, 59, 63, 64, 66};
    const int idx = factoryKitIndex("Percussive", "Tabla");
    REQUIRE(idx >= 0);
    const auto kit = Membrum::TestRig::loadFactoryKit(idx);
    REQUIRE(kit.ok);
    const auto pads = readEnabledPads(kit, notes, 4.0, kHits);
    REQUIRE(pads.size() == notes.size());

    int nearDuplicates = 0;
    std::ostringstream flagged;
    for (std::size_t a = 0; a < pads.size(); ++a)
    {
        REQUIRE_FALSE(pads[a].feat.silent());
        for (std::size_t b = a + 1; b < pads.size(); ++b)
        {
            if (!isNearDuplicate(pads[a].feat, pads[b].feat))
                continue;
            ++nearDuplicates;
            flagged << " " << pads[a].note << "/" << pads[b].note << " (bandDist "
                    << bandDist(pads[a].feat, pads[b].feat) << " dB, centroid ratio "
                    << ratioHiLo(pads[a].feat.centroidHz, pads[b].feat.centroidHz) << ", decay ratio "
                    << ratioHiLo(pads[a].feat.decayS, pads[b].feat.decayS) << ")";
        }
    }
    INFO(pads.size() << " enabled pads; near-duplicate pairs:" << flagged.str());
    CHECK(nearDuplicates == 0);
}

// MB-193: Latin Perc's 28 pads are 28 voices; no two enabled pads render as
// near-duplicates under the audit's rule (the claves, the castanets, the cabasa
// and the shaker were the near-duplicate pairs). A single hit of these pads
// spans up to 12 dB of band distance against the next hit of the same pad
// (per-hit seeding), which hides a near-duplicate pair behind the noise, so
// each pad is read as the mean of 8 hits. Every pad that decays inside 2 s is
// read in full; the five longer ones (39, 54, 59, 60, 62) all read 2 s, which
// can only make a pair look closer.
TEST_CASE("Factory kit sameness: Latin Perc has no near-duplicate pads", "[preset][kit_sameness]")
{
    constexpr int kHits = 8;
    std::vector<int> notes;
    for (int n = 36; n < 64; ++n)
        notes.push_back(n);
    const int idx = factoryKitIndex("Percussive", "Latin Perc");
    REQUIRE(idx >= 0);
    const auto kit = Membrum::TestRig::loadFactoryKit(idx);
    REQUIRE(kit.ok);
    const auto pads = readEnabledPads(kit, notes, 2.0, kHits, false);
    REQUIRE(pads.size() == notes.size());

    int nearDuplicates = 0;
    std::ostringstream flagged;
    for (std::size_t a = 0; a < pads.size(); ++a)
    {
        REQUIRE_FALSE(pads[a].feat.silent());
        for (std::size_t b = a + 1; b < pads.size(); ++b)
        {
            if (!isNearDuplicate(pads[a].feat, pads[b].feat))
                continue;
            ++nearDuplicates;
            flagged << " " << pads[a].note << "/" << pads[b].note << " (bandDist "
                    << bandDist(pads[a].feat, pads[b].feat) << " dB, centroid ratio "
                    << ratioHiLo(pads[a].feat.centroidHz, pads[b].feat.centroidHz) << ", decay ratio "
                    << ratioHiLo(pads[a].feat.decayS, pads[b].feat.decayS) << ")";
        }
    }
    INFO(pads.size() << " enabled pads; near-duplicate pairs:" << flagged.str());
    CHECK(nearDuplicates == 0);
}

// MB-194: the Latin congas and bongos are not the Hand Drums ones. Every Latin
// Perc pad is at least 3 dB of band distance from every Hand Drums pad with the
// same exciter and body, whatever the two notes. Each pad is the mean of 8 hits
// (a single hit spans up to 7 dB of band distance against the next one), and
// the 24 bands read the first second, so each hit renders 1 s.
TEST_CASE("Factory kit sameness: no Latin Perc pad duplicates a Hand Drums pad", "[preset][kit_sameness]")
{
    constexpr int kHits = 8;
    const int latinIdx = factoryKitIndex("Percussive", "Latin Perc");
    const int handIdx = factoryKitIndex("Percussive", "Hand Drums");
    REQUIRE(latinIdx >= 0);
    REQUIRE(handIdx >= 0);
    const auto latin = Membrum::TestRig::loadFactoryKit(latinIdx);
    const auto hand = Membrum::TestRig::loadFactoryKit(handIdx);
    REQUIRE(latin.ok);
    REQUIRE(hand.ok);

    const auto sameKind = [](const Membrum::State::PadSnapshot& a, const Membrum::State::PadSnapshot& b) {
        return a.exciterType == b.exciterType && a.bodyModel == b.bodyModel;
    };
    std::vector<int> latinNotes;
    std::vector<int> handNotes;
    for (int a = 0; a < Membrum::kNumPads; ++a)
    {
        const auto& pa = latin.snap.pads[static_cast<std::size_t>(a)];
        if (!padEnabled(pa))
            continue;
        bool matched = false;
        for (int b = 0; b < Membrum::kNumPads; ++b)
        {
            const auto& pb = hand.snap.pads[static_cast<std::size_t>(b)];
            if (padEnabled(pb) && sameKind(pa, pb))
            {
                matched = true;
                if (std::find(handNotes.begin(), handNotes.end(), 36 + b) == handNotes.end())
                    handNotes.push_back(36 + b);
            }
        }
        if (matched)
            latinNotes.push_back(36 + a);
    }
    REQUIRE_FALSE(latinNotes.empty());
    std::sort(handNotes.begin(), handNotes.end());

    const auto latinPads = readEnabledPads(latin, latinNotes, 1.0, kHits, false);
    const auto handPads = readEnabledPads(hand, handNotes, 1.0, kHits, false);
    REQUIRE(latinPads.size() == latinNotes.size());
    REQUIRE(handPads.size() == handNotes.size());

    int pairs = 0;
    int close = 0;
    double minDist = 1e9;
    std::ostringstream flagged;
    for (const auto& l : latinPads)
    {
        REQUIRE_FALSE(l.feat.silent());
        for (const auto& h : handPads)
        {
            if (!sameKind(latin.snap.pads[static_cast<std::size_t>(l.note - 36)],
                          hand.snap.pads[static_cast<std::size_t>(h.note - 36)]))
                continue;
            ++pairs;
            const double d = bandDist(l.feat, h.feat);
            minDist = std::min(minDist, d);
            if (d < 3.0)
            {
                ++close;
                flagged << " Latin " << l.note << " / Hand Drums " << h.note << " (" << d << " dB)";
            }
        }
    }
    INFO(pairs << " exciter/body-matched pairs, smallest bandDist " << minDist << " dB; under 3 dB:"
               << flagged.str());
    CHECK(close == 0);
}

// MB-086 / MB-185: no two enabled pads of any factory kit hold one voice (every
// field equal but the choke group, output bus and pan).
TEST_CASE("Factory kits: no two enabled pads of a kit share one voice", "[preset][kit_sameness]")
{
    for (std::size_t i = 0; i < Membrum::TestRig::kFactoryKits.size(); ++i)
    {
        const auto kit = Membrum::TestRig::loadFactoryKit(static_cast<int>(i));
        INFO(kit.category << "/" << kit.name);
        REQUIRE(kit.ok);
        std::ostringstream shared;
        int sharedPairs = 0;
        for (int a = 0; a < Membrum::kNumPads; ++a)
        {
            const auto& pa = kit.snap.pads[static_cast<std::size_t>(a)];
            if (!padEnabled(pa))
                continue;
            for (int b = a + 1; b < Membrum::kNumPads; ++b)
            {
                const auto& pb = kit.snap.pads[static_cast<std::size_t>(b)];
                if (padEnabled(pb) && sameVoice(pa, pb))
                {
                    ++sharedPairs;
                    shared << " " << 36 + a << "/" << 36 + b;
                }
            }
        }
        INFO("notes sharing one voice:" << shared.str());
        CHECK(sharedPairs == 0);
    }
}

}} // namespace KRATE_UNITY_ID
