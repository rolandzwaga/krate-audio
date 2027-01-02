// =============================================================================
// PianoRollView Visibility + FR-036 Disabled-Controls Tests
// =============================================================================
// Spec 142 (Gradus Piano-Roll Step Sequencer), Phase 6.
//
// FR-027: piano roll view is visible iff Source = Sequencer.
//   We assert this via the kArpSourceModeId parameter value the
//   UIViewSwitchContainer reads (template index 0 = EmptyContent, 1 =
//   PianoRollContent per quickstart Phase D).
//
// FR-036: when Source = Sequencer, the FR-022 control set is visually
//   disabled. The list of disabled IDs lives in
//   `src/controller/source_mode_disable_list.h` (single source of truth
//   shared by the controller wiring and these tests).
// =============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <editor_lifecycle_harness.h>
#include <preset_browser_probe.h>

#include "controller/controller.h"
#include "controller/source_mode_disable_list.h"
#include "plugin_ids.h"
#include "ui/markov_matrix_editor.h"

#include "base/source/updatehandler.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

// -----------------------------------------------------------------------------
// FR-027 — source mode parameter drives view switch
// -----------------------------------------------------------------------------

TEST_CASE("PianoRoll FR-027: source mode defaults to Live (0) → EmptyContent template",
          "[gradus][piano_roll][visibility][fr027]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Default value should be 0 (Live) per FR-001 / data-model.md Entity 1.
    auto* p = controller.getParameterObject(Gradus::kArpSourceModeId);
    REQUIRE(p != nullptr);
    CHECK(p->getNormalized() == Approx(0.0));

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("PianoRoll FR-027: setting source mode to Sequencer (1.0 normalized) → PianoRollContent",
          "[gradus][piano_roll][visibility][fr027]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Toggle to Sequencer.
    REQUIRE(controller.setParamNormalized(Gradus::kArpSourceModeId, 1.0) == kResultOk);
    auto* p = controller.getParameterObject(Gradus::kArpSourceModeId);
    REQUIRE(p != nullptr);
    CHECK(p->getNormalized() == Approx(1.0));

    // Toggle back to Live.
    REQUIRE(controller.setParamNormalized(Gradus::kArpSourceModeId, 0.0) == kResultOk);
    CHECK(p->getNormalized() == Approx(0.0));

    REQUIRE(controller.terminate() == kResultOk);
}

// -----------------------------------------------------------------------------
// FR-036 — disabled controls coverage list
// -----------------------------------------------------------------------------

TEST_CASE("PianoRoll FR-036: disabled-controls list covers all FR-022 base IDs",
          "[gradus][piano_roll][visibility][fr036]")
{
    using namespace Gradus;

    // Top-level controls from the FR-022 list (excluding cell/flag ranges
    // covered by the contiguous-range branch).
    const std::set<uint32_t> required = {
        kArpModeId,
        kArpOctaveRangeId,
        kArpOctaveModeId,
        kArpScaleQuantizeInputId,
        kArpLatchModeId,
        kArpMarkovPresetId,
        kArpEuclideanEnabledId,
        kArpEuclideanHitsId,
        kArpEuclideanStepsId,
        kArpEuclideanRotationId,
        kArpPinNoteId,
        kArpRangeLowId,
        kArpRangeHighId,
        kArpRangeModeId,
    };

    for (auto id : required) {
        INFO("Param ID " << id << " must be in FR-036 disable list");
        CHECK(isSourceSequencerDisabledParam(id));
    }
}

TEST_CASE("PianoRoll FR-036: disabled-controls list covers full Markov cell range",
          "[gradus][piano_roll][visibility][fr036]")
{
    using namespace Gradus;
    for (uint32_t id = kArpMarkovCell00Id; id <= kArpMarkovCell66Id; ++id) {
        INFO("Markov cell " << id);
        CHECK(isSourceSequencerDisabledParam(id));
    }
}

TEST_CASE("PianoRoll FR-036: disabled-controls list covers all 32 Pin Flag steps",
          "[gradus][piano_roll][visibility][fr036]")
{
    using namespace Gradus;
    for (uint32_t id = kArpPinFlagStep0Id; id <= kArpPinFlagStep31Id; ++id) {
        INFO("Pin flag " << id);
        CHECK(isSourceSequencerDisabledParam(id));
    }
}

// -----------------------------------------------------------------------------
// FR-021a / FR-022a / FR-022b — preserved controls must NOT be in the list
// -----------------------------------------------------------------------------
TEST_CASE("PianoRoll FR-021a/022a/022b: preserved controls are NOT disabled in Sequencer mode",
          "[gradus][piano_roll][visibility][fr036]")
{
    using namespace Gradus;
    // FR-021a — Transpose remains enabled.
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpTransposeId));
    // FR-022a — Retrigger remains enabled.
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpRetriggerId));
    // FR-022b — Spice / Dice / Humanize remain enabled.
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSpiceId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpDiceTriggerId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpHumanizeId));
    // FR-022b — per-lane speed-curve depth / swing / jitter remain enabled.
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpVelocityLaneSpeedCurveDepthId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpVelocityLaneSwingId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpVelocityLaneJitterId));
    // Sequencer Note lane modulators stay enabled (lane-9 detail strip).
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSequencerNoteLaneSpeedId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSequencerNoteLaneSwingId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSequencerNoteLaneJitterId));
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSequencerNoteLaneSpeedCurveDepthId));
    // Sequencer source mode itself remains interactive.
    CHECK_FALSE(isSourceSequencerDisabledParam(kArpSourceModeId));
}

// -----------------------------------------------------------------------------
// The Markov matrix lies over the piano roll's place (Gradus audit GRA-060)
// -----------------------------------------------------------------------------
// It was only dimmed while Source is Sequencer, and covered the header and the first columns of the piano roll.

TEST_CASE("Gradus: the Markov matrix is hidden while Source is Sequencer", "[gradus][piano_roll][visibility]")
{
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    constexpr double kUp = 0.0;
    constexpr double kMarkov = 1.0;  // the last of the 12 arp modes
    constexpr double kLive = 0.0;
    constexpr double kSequencer = 1.0;

    Krate::TestSupport::ensureVstguiInitialized();
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    const std::string uidesc = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";

    const auto matrixOf = [](const ProbeEditor& window) {
        std::vector<Gradus::MarkovMatrixEditor*> found;
        window.frame().getChildViewsOfType<Gradus::MarkovMatrixEditor>(found, true);
        REQUIRE(found.size() == 1);
        return found.front();
    };
    // As the host sends it: the parameter, its delivery to the open windows, and their next tick.
    const auto set = [&controller](uint32_t id, double value) {
        REQUIRE(controller.setParamNormalized(id, value) == kResultOk);
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
        controller.syncViewsForTest();
    };

    {
        ProbeEditor first(controller, "editor", uidesc);
        ProbeEditor second(controller, "editor", uidesc);
        struct Step {
            uint32_t id;
            double value;
            bool shown;
            const char* what;
        };
        for (const Step& step : {Step{Gradus::kArpModeId, kMarkov, true, "Markov in Live"},
                                 Step{Gradus::kArpSourceModeId, kSequencer, false, "Markov, then Sequencer"},
                                 Step{Gradus::kArpMarkovPresetId, 0.2, false, "a Markov preset while in Sequencer"},
                                 Step{Gradus::kArpModeId, kUp, false, "Up while in Sequencer"},
                                 Step{Gradus::kArpModeId, kMarkov, false, "Markov while in Sequencer"},
                                 Step{Gradus::kArpSourceModeId, kLive, true, "back to Live"},
                                 Step{Gradus::kArpModeId, kUp, false, "Up in Live"},
                                 Step{Gradus::kArpSourceModeId, kSequencer, false, "Up, then Sequencer"},
                                 Step{Gradus::kArpSourceModeId, kLive, false, "Up, back to Live"}}) {
            set(step.id, step.value);
            INFO(step.what);
            for (const ProbeEditor* window : {&first, &second}) {
                INFO((window == &first ? "first window" : "second window"));
                const Gradus::MarkovMatrixEditor* matrix = matrixOf(*window);
                CHECK(matrix->isVisible() == step.shown);
                if (step.shown) {  // and then it can be used
                    CHECK(matrix->getMouseEnabled());
                    CHECK(matrix->getAlphaValue() == 1.0f);
                }
            }
        }
    }

    // A window that opens later shows the same.
    set(Gradus::kArpModeId, kMarkov);
    set(Gradus::kArpSourceModeId, kSequencer);
    {
        const ProbeEditor window(controller, "editor", uidesc);
        CHECK_FALSE(matrixOf(window)->isVisible());
        set(Gradus::kArpSourceModeId, kLive);
        CHECK(matrixOf(window)->isVisible());
        CHECK(matrixOf(window)->getMouseEnabled());
    }

    REQUIRE(controller.terminate() == kResultOk);
}

}} // namespace KRATE_UNITY_ID
