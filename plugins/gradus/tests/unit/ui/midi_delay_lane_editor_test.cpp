// ==============================================================================
// MidiDelayLaneEditor: the columns of a scrolled Delay lane (Gradus audit GRA-025)
// ==============================================================================
// The lane shows ten steps and scrolls. A column that is scrolled out lies partly or wholly over the row labels at the
// left, so its knobs must be hidden, or they take the clicks there and edit a step that is not on the screen. Scrolling
// hid them; the next parameter sync showed them again.
// ==============================================================================

#include <editor_lifecycle_harness.h>

#include "plugin_ids.h"
#include "ui/midi_delay_lane_editor.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/events.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Lane = ::Gradus::MidiDelayLaneEditor;

/// The knob of the TIME row, or the toggle of the ACTIVE row, of a step.
VSTGUI::CControl& controlOf(const Lane& lane, Steinberg::Vst::ParamID baseId, int step) {
    const auto tag = static_cast<int32_t>(baseId) + step;
    VSTGUI::CControl* found = nullptr;
    lane.forEachChild([&found, tag](VSTGUI::CView* child) {
        if (auto* control = dynamic_cast<VSTGUI::CControl*>(child); control != nullptr && control->getTag() == tag)
            found = control;
    });
    INFO("the control with tag " << tag);
    REQUIRE(found != nullptr);
    return *found;
}

VSTGUI::CControl& timeKnob(const Lane& lane, int step) {
    return controlOf(lane, ::Gradus::kArpMidiDelayTimeStep0Id, step);
}

/// Every control: its place and whether it shows.
std::vector<std::string> controlsOf(const Lane& lane) {
    std::vector<std::string> controls;
    lane.forEachChild([&controls](VSTGUI::CView* child) {
        if (const auto* control = dynamic_cast<VSTGUI::CControl*>(child)) {
            controls.push_back("tag " + std::to_string(control->getTag()) + " at x " +
                               std::to_string(control->getViewSize().left) + (control->isVisible() ? " shown" : " hidden"));
        }
    });
    return controls;
}

/// The controls that differ between two looks.
std::vector<std::string> changedControls(const std::vector<std::string>& before, const std::vector<std::string>& after) {
    REQUIRE(before.size() == after.size());
    std::vector<std::string> changed;
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (before[i] != after[i]) changed.push_back(before[i] + " -> " + after[i]);
    }
    return changed;
}

/// What the controller does after any change of a Delay lane parameter: the length, then every row of every step.
void syncFromParameters(Lane& lane) {
    lane.setLength(lane.getActiveLength());
    for (int row = 0; row < Lane::kRowCount; ++row) {
        for (int step = 0; step < Lane::kMaxSteps; ++step) {
            const auto knobRow = static_cast<Lane::KnobRow>(row);
            lane.setStepValue(step, knobRow, lane.getStepValue(step, knobRow));
        }
    }
}

/// Positive: towards the last step.
void wheel(Lane& lane, double columns) {
    VSTGUI::MouseWheelEvent event;
    event.deltaY = -columns;
    lane.onMouseWheelEvent(event);
    REQUIRE(static_cast<bool>(event.consumed));
}

TEST_CASE("MidiDelayLaneEditor: sync does not show scrolled-out columns", "[gradus][ui][midi-delay][GRA-025]") {
    Krate::TestSupport::ensureVstguiInitialized();
    constexpr int kSteps = 16;
    constexpr int kLastStep = kSteps - 1;
    // 40 px of row labels and ten columns of 37.6 px, as in the editor
    const auto lane = VSTGUI::makeOwned<Lane>(VSTGUI::CRect(0, 0, 416, 316));
    lane->setNumSteps(kSteps);
    for (int step = 0; step < kSteps; ++step) lane->setStepValue(step, Lane::KnobRow::kActive, 1.0F);
    REQUIRE(timeKnob(*lane, 0).isVisible());

    SECTION("scrolled to the end: six columns are out") {
        wheel(*lane, 100.0);
        REQUIRE_FALSE(timeKnob(*lane, 0).isVisible());
        REQUIRE_FALSE(timeKnob(*lane, 5).isVisible());
        REQUIRE(timeKnob(*lane, 6).isVisible());
        REQUIRE(timeKnob(*lane, kLastStep).isVisible());

        lane->setStepValue(0, Lane::KnobRow::kActive, 1.0F);
        CHECK_FALSE(timeKnob(*lane, 0).isVisible());
    }

    SECTION("a sync changes nothing, wherever the lane stands") {
        for (const double columns : {1.0, 2.5, 100.0}) {
            wheel(*lane, -100.0);
            wheel(*lane, columns);
            const auto before = controlsOf(*lane);
            REQUIRE_FALSE(timeKnob(*lane, 0).isVisible());
            syncFromParameters(*lane);
            const auto changed = changedControls(before, controlsOf(*lane));
            INFO("scrolled by " << columns << " columns");
            CAPTURE(changed);
            CHECK(changed.empty());
        }
    }

    SECTION("a step that is switched off out of view and on again shows when it scrolls back") {
        wheel(*lane, 100.0);
        lane->setStepValue(0, Lane::KnobRow::kActive, 0.0F);
        CHECK_FALSE(timeKnob(*lane, 0).isVisible());
        lane->setStepValue(0, Lane::KnobRow::kActive, 1.0F);
        CHECK_FALSE(timeKnob(*lane, 0).isVisible());
        wheel(*lane, -100.0);
        CHECK(timeKnob(*lane, 0).isVisible());
    }

    SECTION("switching a visible step acts at once") {
        wheel(*lane, 100.0);
        lane->setStepValue(kLastStep, Lane::KnobRow::kActive, 0.0F);
        CHECK_FALSE(timeKnob(*lane, kLastStep).isVisible());
        CHECK(controlOf(*lane, ::Gradus::kArpMidiDelayActiveStep0Id, kLastStep).isVisible());
        lane->setStepValue(kLastStep, Lane::KnobRow::kActive, 1.0F);
        CHECK(timeKnob(*lane, kLastStep).isVisible());
    }
}

}} // namespace KRATE_UNITY_ID
