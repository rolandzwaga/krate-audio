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
