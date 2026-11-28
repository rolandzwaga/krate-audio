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

#include <sstream>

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
// of band distance), so each hat is read as the mean of 8 hits.
TEST_CASE("Factory kit sameness: Experimental FX Kit metal hats 42/44/46 are distinct",
          "[preset][kit_sameness]")
{
    constexpr int kHits = 8;
    const Feat closed = renderFactoryPadMean("Unnatural", "Experimental FX Kit", 42, 2.0, kHits);
    const Feat pedal = renderFactoryPadMean("Unnatural", "Experimental FX Kit", 44, 2.0, kHits);
    const Feat open = renderFactoryPadMean("Unnatural", "Experimental FX Kit", 46, 2.0, kHits);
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
