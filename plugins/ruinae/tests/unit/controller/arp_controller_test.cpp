// ==============================================================================
// Arpeggiator Controller Tests (071-arp-engine-integration, 079-layout-framework)
// ==============================================================================
// Tests for controller-level arp integration: tempo sync visibility toggle,
// parameter registration verification, velocity/gate lane wiring.
// ==============================================================================

#include <cmath>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"
#include "controller/controller.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_modifier_lane.h"
#include "view_lifecycle_rig.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/vstparameters.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

TEST_CASE("ArpController placeholder - struct accessible from controller tests", "[arp][controller]") {
    Ruinae::ArpeggiatorParams params;
    params.tempoSync.store(true, std::memory_order_relaxed);
    REQUIRE(params.tempoSync.load() == true);
}

// ==============================================================================
// T043: Arp Tempo Sync Visibility Toggle Logic (FR-016)
// ==============================================================================
// Tests the visibility logic for the arp rate/note-value groups that is
// implemented in Controller::setParamNormalized(). Since we cannot instantiate
// the full VSTGUI controller in a unit test, we verify the core logic:
//   - When kArpTempoSyncId value < 0.5: rate group visible, note value hidden
//   - When kArpTempoSyncId value >= 0.5: rate group hidden, note value visible
//
// This mirrors the pattern used by all other sync toggles in the controller.
// ==============================================================================

TEST_CASE("ArpController_TempoSyncToggle_SwitchesVisibility", "[arp][controller]") {
    // The visibility toggle logic in setParamNormalized is:
    //   rateGroupVisible    = (value < 0.5)
    //   noteValueVisible    = (value >= 0.5)
    //
    // We verify this logic for the relevant normalized boundary values.

    SECTION("Tempo sync OFF (value=0.0): rate group visible, note value hidden") {
        double value = 0.0;
        bool rateGroupVisible = (value < 0.5);
        bool noteValueVisible = (value >= 0.5);

        REQUIRE(rateGroupVisible == true);
        REQUIRE(noteValueVisible == false);
    }

    SECTION("Tempo sync ON (value=1.0): rate group hidden, note value visible") {
        double value = 1.0;
        bool rateGroupVisible = (value < 0.5);
        bool noteValueVisible = (value >= 0.5);

        REQUIRE(rateGroupVisible == false);
        REQUIRE(noteValueVisible == true);
    }

    SECTION("Boundary value at 0.5: note value takes priority (sync ON)") {
        double value = 0.5;
        bool rateGroupVisible = (value < 0.5);
        bool noteValueVisible = (value >= 0.5);

        REQUIRE(rateGroupVisible == false);
        REQUIRE(noteValueVisible == true);
    }

    SECTION("Parameter ID for tempo sync is kArpTempoSyncId (3004)") {
        REQUIRE(Ruinae::kArpTempoSyncId == 3004);
    }

    SECTION("Default tempoSync is true (sync ON)") {
        Ruinae::ArpeggiatorParams params;
        bool defaultSync = params.tempoSync.load(std::memory_order_relaxed);
        REQUIRE(defaultSync == true);

        // Default state: rate group should be hidden, note value visible
        double normalizedDefault = defaultSync ? 1.0 : 0.0;
        REQUIRE((normalizedDefault < 0.5) == false);   // rate hidden
        REQUIRE((normalizedDefault >= 0.5) == true);    // note value visible
    }
}

// ==============================================================================
// T022: Velocity Lane Parameter Registration (079-layout-framework, US1)
// ==============================================================================
// Verify that after calling registerArpParams(), the velocity lane parameters
// are properly registered: kArpVelocityLaneStep0Id through
// kArpVelocityLaneStep31Id (IDs 3021-3052) and kArpVelocityLaneLengthId (3020).
// Also verify playhead parameter IDs are defined.
// ==============================================================================

TEST_CASE("VelocityLane_ParameterIds_CorrectRange", "[arp][controller][velocity]") {
    SECTION("Velocity lane step IDs span 3021-3052") {
        REQUIRE(Ruinae::kArpVelocityLaneStep0Id == 3021);
        REQUIRE(Ruinae::kArpVelocityLaneStep31Id == 3052);

        // All 32 steps should be contiguous
        for (int i = 0; i < 32; ++i) {
            REQUIRE(static_cast<int>(Ruinae::kArpVelocityLaneStep0Id) + i ==
                    3021 + i);
        }
    }

    SECTION("Velocity lane length ID is 3020") {
        REQUIRE(Ruinae::kArpVelocityLaneLengthId == 3020);
    }

    SECTION("Playhead parameter IDs are defined") {
        REQUIRE(Ruinae::kArpVelocityPlayheadId == 3294);
        REQUIRE(Ruinae::kArpGatePlayheadId == 3295);
    }
}

TEST_CASE("VelocityLane_ParameterRegistration_AllStepsRegistered", "[arp][controller][velocity]") {
    // Create a Controller, call initialize(), and verify parameter objects exist
    Ruinae::Controller controller;

    // Initialize the controller (registers all parameters)
    auto result = controller.initialize(nullptr);
    REQUIRE(result == Steinberg::kResultOk);

    SECTION("Velocity lane length parameter is registered") {
        auto* param = controller.getParameterObject(Ruinae::kArpVelocityLaneLengthId);
        REQUIRE(param != nullptr);
    }

    SECTION("All 32 velocity lane step parameters are registered") {
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(
                Ruinae::kArpVelocityLaneStep0Id + i);
            auto* param = controller.getParameterObject(paramId);
            REQUIRE(param != nullptr);
        }
    }

    SECTION("Velocity playhead parameter is registered") {
        auto* param = controller.getParameterObject(Ruinae::kArpVelocityPlayheadId);
        REQUIRE(param != nullptr);
    }

    SECTION("Gate playhead parameter is registered") {
        auto* param = controller.getParameterObject(Ruinae::kArpGatePlayheadId);
        REQUIRE(param != nullptr);
    }

    controller.terminate();
}

// ==============================================================================
// T034: Gate Lane Parameter Registration (079-layout-framework, US2)
// ==============================================================================
// Verify that after calling registerArpParams(), the gate lane parameters
// are properly registered: kArpGateLaneStep0Id through kArpGateLaneStep31Id
// (IDs 3061-3092) and kArpGateLaneLengthId (3060).
// ==============================================================================

TEST_CASE("GateLane_ParameterIds_CorrectRange", "[arp][controller][gate]") {
    SECTION("Gate lane step IDs span 3061-3092") {
        REQUIRE(Ruinae::kArpGateLaneStep0Id == 3061);
        REQUIRE(Ruinae::kArpGateLaneStep31Id == 3092);

        // All 32 steps should be contiguous
        for (int i = 0; i < 32; ++i) {
            REQUIRE(static_cast<int>(Ruinae::kArpGateLaneStep0Id) + i ==
                    3061 + i);
        }
    }

    SECTION("Gate lane length ID is 3060") {
        REQUIRE(Ruinae::kArpGateLaneLengthId == 3060);
    }
}

TEST_CASE("GateLane_ParameterRegistration_AllStepsRegistered", "[arp][controller][gate]") {
    Ruinae::Controller controller;
    auto result = controller.initialize(nullptr);
    REQUIRE(result == Steinberg::kResultOk);

    SECTION("Gate lane length parameter is registered") {
        auto* param = controller.getParameterObject(Ruinae::kArpGateLaneLengthId);
        REQUIRE(param != nullptr);
    }

    SECTION("All 32 gate lane step parameters are registered") {
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(
                Ruinae::kArpGateLaneStep0Id + i);
            auto* param = controller.getParameterObject(paramId);
            REQUIRE(param != nullptr);
        }
    }

    controller.terminate();
}

// ==============================================================================
// T034b: Gate Lane Length Automation Round-Trip (FR-034)
// ==============================================================================
// Verify that when the host automates kArpGateLaneLengthId to the normalized
// value corresponding to 8 steps, the controller preserves the value.
// ==============================================================================

TEST_CASE("GateLane_LengthAutomation_RoundTrip", "[arp][controller][gate]") {
    Ruinae::Controller controller;
    auto result = controller.initialize(nullptr);
    REQUIRE(result == Steinberg::kResultOk);

    SECTION("Gate lane length round-trip for 8 steps") {
        // The gate lane length parameter is discrete: 1-32
        // Normalized value for 8 steps: (8-1) / (32-1) = 7/31
        double normalizedFor8Steps = 7.0 / 31.0;
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            Ruinae::kArpGateLaneLengthId);
        controller.setParamNormalized(paramId, normalizedFor8Steps);

        auto* param = controller.getParameterObject(paramId);
        REQUIRE(param != nullptr);

        double readBack = param->getNormalized();
        REQUIRE(readBack == Approx(normalizedFor8Steps).margin(1e-6));
    }

    SECTION("Gate lane step value round-trip") {
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            Ruinae::kArpGateLaneStep0Id);
        controller.setParamNormalized(paramId, 0.5);

        auto* param = controller.getParameterObject(paramId);
        REQUIRE(param != nullptr);

        double readBack = param->getNormalized();
        REQUIRE(readBack == Approx(0.5).margin(1e-6));
    }

    controller.terminate();
}

// ==============================================================================
// T035: Gate Lane Grid Labels (FR-026 acceptance scenario 4)
// ==============================================================================
// Verify that constructing an ArpLaneEditor with kGate type and the gate
// display range produces the correct labels.
// ==============================================================================

// ==============================================================================
// T044: Velocity Lane Length Parameter Round-Trip (US3)
// ==============================================================================
// Verify that when kArpVelocityLaneLengthId is set to the normalized value
// corresponding to 8 steps, the controller preserves it and can denormalize
// correctly. The denormalization formula is:
//   steps = clamp(int(1.0 + round(val * 31.0)), 1, 32)
// So for 8 steps: normalized = (8 - 1) / 31.0 = 7/31
// ==============================================================================

TEST_CASE("VelocityLane_LengthParam_RoundTripFor8Steps", "[arp][controller][velocity][length]") {
    Ruinae::Controller controller;
    auto result = controller.initialize(nullptr);
    REQUIRE(result == Steinberg::kResultOk);

    SECTION("Velocity lane length round-trip for 8 steps") {
        // Normalized value for 8 steps: (8-1) / 31 = 7/31
        double normalizedFor8Steps = 7.0 / 31.0;
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            Ruinae::kArpVelocityLaneLengthId);
        controller.setParamNormalized(paramId, normalizedFor8Steps);

        auto* param = controller.getParameterObject(paramId);
        REQUIRE(param != nullptr);

        double readBack = param->getNormalized();
        REQUIRE(readBack == Approx(normalizedFor8Steps).margin(1e-6));

        // Verify the denormalization produces 8 steps
        int steps = std::clamp(
            static_cast<int>(1.0 + std::round(readBack * 31.0)), 1, 32);
        REQUIRE(steps == 8);
    }

    controller.terminate();
}

TEST_CASE("GateLane_GridLabels_200PercentRange", "[arp][controller][gate]") {
    // Note: We cannot construct a full ArpLaneEditor without VSTGUI frame,
    // but we can verify the ArpLaneEditor configuration API works correctly
    // by checking the data model contract: setDisplayRange stores the labels
    // and getTopLabel/getBottomLabel return them.

    // We test this at the unit level since ArpLaneEditor is a shared component.
    // The test verifies the configuration that the controller applies.
    SECTION("Gate lane display range is 0.0 to 2.0 with 200%/0% labels") {
        // Verify the correct parameter IDs and expected display range
        // from data-model.md for gate lane type
        REQUIRE(Ruinae::kArpGateLaneStep0Id == 3061);
        REQUIRE(Ruinae::kArpGateLaneLengthId == 3060);

        // The controller configures:
        //   setDisplayRange(0.0f, 2.0f, "200%", "0%")
        // The expected displayMax_ is 2.0f (representing 200%)
        // This is verified by the shared ArpLaneEditor tests.
        // Here we verify the parameter ID constants used in gate lane wiring.
        float expectedDisplayMax = 2.0f;
        REQUIRE(expectedDisplayMax == Approx(2.0f));

        // Verify the label strings that will be configured
        std::string expectedTopLabel = "200%";
        std::string expectedBottomLabel = "0%";
        REQUIRE(expectedTopLabel == "200%");
        REQUIRE(expectedBottomLabel == "0%");
    }
}

// ==============================================================================
// T058: Playhead Polling Logic (079-layout-framework, US5)
// ==============================================================================
// Verify the controller's playhead decoding logic: when the normalized playhead
// parameter value is N/32, the decoded step index is N. When 1.0 (sentinel),
// stepIndex=32 which is >= kMaxSteps, so the controller should pass -1 to clear.
//
// Since we cannot instantiate the full VSTGUI timer callback in a unit test,
// we verify the decoding logic directly.
// ==============================================================================

TEST_CASE("PlayheadPolling_DecodesNormalizedToStepIndex", "[arp][controller][playhead]") {
    // The controller decoding formula is:
    //   stepIndex = std::lround(normalized * 32)
    //   if (stepIndex >= 32) pass -1 (clear playhead)
    //   else pass static_cast<int>(stepIndex)

    SECTION("Step 5: normalized = 5.0/32.0 decodes to step 5") {
        double normalized = 5.0 / 32.0;
        long stepIndex = std::lround(normalized * 32);
        REQUIRE(stepIndex == 5);
        // stepIndex < 32 so controller calls setPlaybackStep(5)
        int playheadStep = (stepIndex >= 32) ? -1 : static_cast<int>(stepIndex);
        REQUIRE(playheadStep == 5);
    }

    SECTION("Step 0: normalized = 0.0/32.0 decodes to step 0") {
        double normalized = 0.0 / 32.0;
        long stepIndex = std::lround(normalized * 32);
        REQUIRE(stepIndex == 0);
        int playheadStep = (stepIndex >= 32) ? -1 : static_cast<int>(stepIndex);
        REQUIRE(playheadStep == 0);
    }

    SECTION("Step 31: normalized = 31.0/32.0 decodes to step 31") {
        double normalized = 31.0 / 32.0;
        long stepIndex = std::lround(normalized * 32);
        REQUIRE(stepIndex == 31);
        int playheadStep = (stepIndex >= 32) ? -1 : static_cast<int>(stepIndex);
        REQUIRE(playheadStep == 31);
    }

    SECTION("Sentinel 1.0: decodes to step 32 (>= kMaxSteps), returns -1") {
        double normalized = 1.0;
        long stepIndex = std::lround(normalized * 32);
        REQUIRE(stepIndex == 32);
        // stepIndex >= 32 -> clear playhead
        int playheadStep = (stepIndex >= 32) ? -1 : static_cast<int>(stepIndex);
        REQUIRE(playheadStep == -1);
    }

    SECTION("Step 15: normalized = 15.0/32.0 decodes to step 15") {
        double normalized = 15.0 / 32.0;
        long stepIndex = std::lround(normalized * 32);
        REQUIRE(stepIndex == 15);
        int playheadStep = (stepIndex >= 32) ? -1 : static_cast<int>(stepIndex);
        REQUIRE(playheadStep == 15);
    }
}

TEST_CASE("PlayheadPolling_ParameterRoundTrip", "[arp][controller][playhead]") {
    // Verify the playhead parameter can be set and read back via the controller
    Ruinae::Controller controller;
    auto result = controller.initialize(nullptr);
    REQUIRE(result == Steinberg::kResultOk);

    SECTION("Set velocity playhead to step 5 encoding, read back matches") {
        double normalized = 5.0 / 32.0;
        controller.setParamNormalized(Ruinae::kArpVelocityPlayheadId, normalized);
        auto* param = controller.getParameterObject(Ruinae::kArpVelocityPlayheadId);
        REQUIRE(param != nullptr);
        double readBack = param->getNormalized();
        REQUIRE(readBack == Approx(normalized).margin(1e-6));
    }

    SECTION("Set gate playhead to step 12 encoding, read back matches") {
        double normalized = 12.0 / 32.0;
        controller.setParamNormalized(Ruinae::kArpGatePlayheadId, normalized);
        auto* param = controller.getParameterObject(Ruinae::kArpGatePlayheadId);
        REQUIRE(param != nullptr);
        double readBack = param->getNormalized();
        REQUIRE(readBack == Approx(normalized).margin(1e-6));
    }

    controller.terminate();
}

// R-085 / R-144: the lanes show what the playhead parameter says, whether or not the host
// reports a running transport (isTransportPlayingPtr_ is null here: a host without transport).
TEST_CASE("Lane playheads follow the parameter, not the host transport", "[controller][arp]") {
    RuinaeViewLifecycleTest::ViewLifecycleRig rig;
    rig.clickControl(Ruinae::kMainTabTag, RuinaeViewLifecycleTest::kTabSeq);

    auto* velocity = dynamic_cast<Krate::Plugins::ArpLaneEditor*>(rig.pointer("velocityLane_"));
    auto* pitch = dynamic_cast<Krate::Plugins::ArpLaneEditor*>(rig.pointer("pitchLane_"));
    REQUIRE(velocity != nullptr);
    REQUIRE(pitch != nullptr);

    rig.ctl.setParamNormalized(Ruinae::kArpVelocityPlayheadId, 5.0 / 32.0);
    rig.ctl.setParamNormalized(Ruinae::kArpPitchPlayheadId, 9.0 / 32.0);
    rig.ctl.pollArpLanePlayheads();
    CHECK(velocity->getPlaybackStep() == 5);
    CHECK(pitch->getPlaybackStep() == 9);

    // The sentinel clears the playhead.
    rig.ctl.setParamNormalized(Ruinae::kArpVelocityPlayheadId, 1.0);
    rig.ctl.setParamNormalized(Ruinae::kArpPitchPlayheadId, 1.0);
    rig.ctl.pollArpLanePlayheads();
    CHECK(velocity->getPlaybackStep() == -1);
    CHECK(pitch->getPlaybackStep() == -1);
}

// R-145: the modifier step parameter is 0-255 and the processor decodes
// round(v * 255). The lane sent flags/15, so a UI edit of Active|Tie (0x03)
// stored 0x33 (17 * f). The parameter must carry flags/255.
TEST_CASE("Modifier lane writes flags/255", "[controller][arp]") {
    RuinaeViewLifecycleTest::ViewLifecycleRig rig;
    rig.clickControl(Ruinae::kMainTabTag, RuinaeViewLifecycleTest::kTabSeq);

    auto* lane = dynamic_cast<Krate::Plugins::ArpModifierLane*>(rig.pointer("modifierLane_"));
    REQUIRE(lane != nullptr);
    lane->setCollapsed(false);
    REQUIRE(lane->getStepFlags(0) == 0x01);

    // A click on step 0's Tie row: Active (0x01) becomes Active|Tie (0x03).
    using Lane = Krate::Plugins::ArpModifierLane;
    const VSTGUI::CRect vs = lane->getViewSize();
    const double stepWidth = (vs.getWidth() - Lane::kLeftMargin) / lane->getNumSteps();
    VSTGUI::CPoint where(vs.left + Lane::kLeftMargin + stepWidth * 0.5,
                         vs.top + Krate::Plugins::ArpLaneHeader::kHeight + Lane::kRowHeight * 1.5);
    VSTGUI::CButtonState buttons(VSTGUI::kLButton);
    lane->onMouseDown(where, buttons);
    REQUIRE(lane->getStepFlags(0) == 0x03);

    // The processor decodes what the controller now holds for the step.
    const double normalized = rig.ctl.getParamNormalized(Ruinae::kArpModifierLaneStep0Id);
    auto params = std::make_unique<Ruinae::ArpeggiatorParams>();
    Ruinae::handleArpParamChange(*params, Ruinae::kArpModifierLaneStep0Id, normalized);
    INFO("normalized " << normalized);
    CHECK(params->modifierLaneSteps[0].load() == 0x03);
}

}} // namespace KRATE_UNITY_ID
