// Shard-balance slot 5 of the Vorago lever bounds sentinels (vorago_lever_bounded_arms.h).

#include <catch2/catch_test_macros.hpp>

#include "vorago_lever_bounded_arms.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("VoragoEngine_CapabilityLeverBounded_Gravity1_96k", "[systems][vorago]") {
    VoragoLeverBounded::runCapabilityLeverBounded(1.0f, 96000.0);
}

TEST_CASE("VoragoEngine_EcosystemLeverBounded_NaturalColony_44k1", "[systems][vorago]") {
    VoragoLeverBounded::runEcosystemLeverBounded(VoragoLeverBounded::EcoArm::Natural, 44100.0);
}

}} // namespace KRATE_UNITY_ID
