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
