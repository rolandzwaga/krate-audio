// ==============================================================================
// Copy and Paste on the Delay lane (Gradus audit GRA-026)
// ==============================================================================
// A step of the Delay lane has seven values. Copy and Paste carried one of them, the feedback, and the length; the other
// six rows silently kept what the user had changed since. The test uses the header's own callbacks in a real editor.
// ==============================================================================

#include <editor_lifecycle_harness.h>
#include <preset_browser_probe.h>

#include "controller/controller.h"
#include "plugin_ids.h"
#include "ui/arp_lane.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_lane_header.h"
#include "ui/midi_delay_lane_editor.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

/// What the host sees of the edits, in order.
class EditLog final : public Steinberg::Vst::IComponentHandler {
public:
    struct Entry {
        char action;  // 'b'egin, 'p'erform, 'e'nd
        ParamID id;
    };
    std::vector<Entry> entries;

    Steinberg::tresult PLUGIN_API beginEdit(ParamID id) override { return log('b', id); }
    Steinberg::tresult PLUGIN_API performEdit(ParamID id, ParamValue) override { return log('p', id); }
    Steinberg::tresult PLUGIN_API endEdit(ParamID id) override { return log('e', id); }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

private:
    Steinberg::tresult log(char action, ParamID id) {
        entries.push_back({.action = action, .id = id});
        return Steinberg::kResultOk;
    }
};

struct DelayRow {
    const char* name;
    ParamID baseId;
    std::array<double, 3> copied;  ///< normalized, steps 1 to 3
    double changed;
};

constexpr std::array<DelayRow, 7> kDelayRows = {{
    {.name = "Active", .baseId = ::Gradus::kArpMidiDelayActiveStep0Id, .copied = {1.0, 0.0, 1.0}, .changed = 0.0},
    {.name = "Sync", .baseId = ::Gradus::kArpMidiDelayTimeModeStep0Id, .copied = {0.0, 1.0, 0.0}, .changed = 1.0},
    {.name = "Time", .baseId = ::Gradus::kArpMidiDelayTimeStep0Id, .copied = {0.25, 0.5, 0.75}, .changed = 0.125},
    {.name = "Feedback", .baseId = ::Gradus::kArpMidiDelayFeedbackStep0Id, .copied = {0.25, 0.5, 1.0}, .changed = 0.125},
    {.name = "Decay", .baseId = ::Gradus::kArpMidiDelayVelDecayStep0Id, .copied = {0.25, 0.5, 1.0}, .changed = 0.125},
    {.name = "Pitch", .baseId = ::Gradus::kArpMidiDelayPitchShiftStep0Id, .copied = {0.75, 0.25, 1.0}, .changed = 0.5},
    {.name = "Gate", .baseId = ::Gradus::kArpMidiDelayGateScaleStep0Id, .copied = {0.25, 0.5, 1.0}, .changed = 0.125},
}};

constexpr std::array<double, 2> kVelocities = {0.375, 0.625};

double lengthValue(int steps) { return (steps - 1) / 31.0; }

/// One window on a controller whose Delay lane holds the "copied" values in 3 steps and whose Velocity lane has 2 steps.
class LaneClipboardSetup {
public:
    LaneClipboardSetup() : window_(initialized(), "editor", uidesc()) {
        controller_.setComponentHandler(&host);
        for (const auto& row : kDelayRows) {
            for (std::size_t step = 0; step < row.copied.size(); ++step) set(row.baseId, step, row.copied.at(step));
        }
        set(::Gradus::kArpMidiDelayLaneLengthId, 0, lengthValue(3));
        for (std::size_t step = 0; step < kVelocities.size(); ++step)
            set(::Gradus::kArpVelocityLaneStep0Id, step, kVelocities.at(step));
        set(::Gradus::kArpVelocityLaneLengthId, 0, lengthValue(2));
        controller_.syncViewsForTest();

        std::vector<::Gradus::MidiDelayLaneEditor*> delays;
        window_.frame().getChildViewsOfType<::Gradus::MidiDelayLaneEditor>(delays, true);
        REQUIRE(delays.size() == 1);
        delay_ = delays.front();
        std::vector<Krate::Plugins::ArpLaneEditor*> bars;
        window_.frame().getChildViewsOfType<Krate::Plugins::ArpLaneEditor>(bars, true);
        std::erase_if(bars, [](const auto* lane) {
            return lane->getLaneTypeId() != static_cast<int32_t>(Krate::Plugins::ClipboardLaneType::kVelocity);
        });
        REQUIRE(bars.size() == 1);
        velocity_ = bars.front();
    }
    ~LaneClipboardSetup() {
        window_.close();
        controller_.setComponentHandler(nullptr);
        controller_.terminate();
    }
    LaneClipboardSetup(const LaneClipboardSetup&) = delete;
    LaneClipboardSetup& operator=(const LaneClipboardSetup&) = delete;
    LaneClipboardSetup(LaneClipboardSetup&&) = delete;
    LaneClipboardSetup& operator=(LaneClipboardSetup&&) = delete;

    EditLog host;

    [[nodiscard]] const ::Gradus::MidiDelayLaneEditor& delay() const { return *delay_; }
    [[nodiscard]] const Krate::Plugins::ArpLaneEditor& velocity() const { return *velocity_; }

    void set(ParamID baseId, std::size_t step, double value) {
        REQUIRE(controller_.setParamNormalized(baseId + static_cast<ParamID>(step), value) == Steinberg::kResultOk);
    }
    [[nodiscard]] double value(ParamID baseId, std::size_t step) {
        return controller_.getParamNormalized(baseId + static_cast<ParamID>(step));
    }

    /// Other values in every row of the Delay lane, and four steps.
    void changeDelayLane() {
        for (const auto& row : kDelayRows) {
            for (std::size_t step = 0; step < 4; ++step) set(row.baseId, step, row.changed);
        }
        set(::Gradus::kArpMidiDelayLaneLengthId, 0, lengthValue(4));
        controller_.syncViewsForTest();
    }

    static void copy(const Krate::Plugins::ArpLaneHeader& header) {
        REQUIRE(static_cast<bool>(header.copyCallbackForTest()));
        header.copyCallbackForTest()();
    }
    void paste(const Krate::Plugins::ArpLaneHeader& header) {
        REQUIRE(header.isPasteEnabled());
        host.entries.clear();
        header.pasteCallbackForTest()();
        controller_.syncViewsForTest();
    }

private:
    ::Gradus::Controller& initialized() {
        Krate::TestSupport::ensureVstguiInitialized();
        REQUIRE(controller_.initialize(nullptr) == Steinberg::kResultOk);
        return controller_;
    }
    static std::string uidesc() { return std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc"; }

    ::Gradus::Controller controller_;
    Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor window_;
    ::Gradus::MidiDelayLaneEditor* delay_ = nullptr;
    Krate::Plugins::ArpLaneEditor* velocity_ = nullptr;
};

TEST_CASE("Gradus: Delay lane paste restores every row", "[gradus][controller][ui][clipboard][GRA-026]") {
    LaneClipboardSetup setup;
    LaneClipboardSetup::copy(setup.delay().headerForTest());

    SECTION("Delay to Delay: every row of every copied step, and the length") {
        setup.changeDelayLane();
        setup.paste(setup.delay().headerForTest());
        for (const auto& row : kDelayRows) {
            for (std::size_t step = 0; step < 4; ++step) {
                INFO(row.name << " of step " << step + 1);
                CHECK(setup.value(row.baseId, step) ==
                      Catch::Approx(step < 3 ? row.copied.at(step) : row.changed).margin(1e-6));
            }
        }
        CHECK(setup.value(::Gradus::kArpMidiDelayLaneLengthId, 0) == Catch::Approx(lengthValue(3)).margin(1e-6));

        // The window shows what was pasted, without waiting for another change.
        CHECK(setup.delay().getActiveLength() == 3);
        for (std::size_t r = 0; r < kDelayRows.size(); ++r) {
            INFO(kDelayRows.at(r).name << " as shown");
            CHECK(setup.delay().getStepValue(0, static_cast<::Gradus::MidiDelayLaneEditor::KnobRow>(r)) ==
                  Catch::Approx(kDelayRows.at(r).copied.front()).margin(1e-6));
        }

        // Each parameter has a gesture of its own, and the length comes last.
        const auto& edits = setup.host.entries;
        REQUIRE(edits.size() % 3 == 0);
        for (std::size_t i = 0; i < edits.size(); i += 3) {
            CAPTURE(edits[i].id);
            CHECK(std::string{edits[i].action, edits[i + 1].action, edits[i + 2].action} == "bpe");
            CHECK(edits[i + 1].id == edits[i].id);
            CHECK(edits[i + 2].id == edits[i].id);
        }
        REQUIRE_FALSE(edits.empty());
        CHECK(edits.back().id == ::Gradus::kArpMidiDelayLaneLengthId);
    }

    SECTION("Velocity to Delay: the feedback row and the length, as before") {
        LaneClipboardSetup::copy(setup.velocity().headerForTest());  // replaces the clipboard of the Delay lane
        setup.changeDelayLane();
        setup.paste(setup.delay().headerForTest());
        for (const auto& row : kDelayRows) {
            const bool feedback = row.baseId == ::Gradus::kArpMidiDelayFeedbackStep0Id;
            for (std::size_t step = 0; step < 4; ++step) {
                INFO(row.name << " of step " << step + 1);
                CHECK(setup.value(row.baseId, step) ==
                      Catch::Approx(feedback && step < 2 ? kVelocities.at(step) : row.changed).margin(1e-6));
            }
        }
        CHECK(setup.value(::Gradus::kArpMidiDelayLaneLengthId, 0) == Catch::Approx(lengthValue(2)).margin(1e-6));
    }

    SECTION("Delay to Velocity: the feedback row and the length, as before") {
        setup.paste(setup.velocity().headerForTest());
        const auto& feedback = kDelayRows.at(3);
        for (std::size_t step = 0; step < 3; ++step) {
            INFO("Velocity of step " << step + 1);
            CHECK(setup.value(::Gradus::kArpVelocityLaneStep0Id, step) ==
                  Catch::Approx(feedback.copied.at(step)).margin(1e-6));
        }
        CHECK(setup.value(::Gradus::kArpVelocityLaneLengthId, 0) == Catch::Approx(lengthValue(3)).margin(1e-6));
    }
}

}} // namespace KRATE_UNITY_ID
