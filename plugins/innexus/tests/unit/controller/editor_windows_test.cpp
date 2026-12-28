// ==============================================================================
// Innexus - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// A host may show two editor windows of one plugin instance. The controller kept one pointer per view for both, so only
// the newest window's displays followed the processor, closing either window froze the other one, and the Expand button
// of every window opened the envelope overlay of the one that opened first.
// ==============================================================================

#include "editor_windows_hooks.h"

#include "display/shared_display_bridge.h"
#include "plugin_ids.h"
#include "ui/adsr_display.h"
#include "ui/arc_knob.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace Hooks = ::InnexusTest::EditorWindowsHooksDetail;

using ::Innexus::DragState;
using ::Innexus::SampleDropOverlayView;
using ::Krate::Plugins::ADSRDisplay;
using ::Krate::TestSupport::EditorWindowsReport;
using ::Krate::TestSupport::EditorWindowsProbeDetail::ProbeInstance;
using ::Krate::TestSupport::EditorWindowsProbeDetail::ProbeSession;
using ::Krate::TestSupport::EditorWindowsProbeDetail::ProbeTree;
using ::Krate::TestSupport::EditorWindowsProbeDetail::ProbeWindow;

/// Prints the whole report to stdout, where red-run.mjs reads it, and wants no finding.
void requireNoFindings(const EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// The envelope display of the template, not the one of the overlay.
[[nodiscard]] ADSRDisplay& smallEnvelopeOf(const ProbeWindow& window) {
    const VSTGUI::CViewContainer* const root = window.frame().getView(0)->asViewContainer();
    REQUIRE(root != nullptr);
    std::vector<ADSRDisplay*> found;
    root->getChildViewsOfType<ADSRDisplay>(found, true);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// A modulator with the two parameters that its Rate knob shows, one at a time.
struct RateKnobParameters {
    std::int32_t rate;
    std::int32_t noteValue;
    std::int32_t sync;
};

/// The Rate knob, whichever of its two parameters it has now.
[[nodiscard]] Krate::Plugins::ArcKnob& rateKnobOf(const ProbeWindow& window, const RateKnobParameters& modulator) {
    std::vector<Krate::Plugins::ArcKnob*> found;
    window.frame().getChildViewsOfType<Krate::Plugins::ArcKnob>(found, true);
    std::erase_if(found, [&modulator](const Krate::Plugins::ArcKnob* knob) {
        return knob->getTag() != modulator.rate && knob->getTag() != modulator.noteValue;
    });
    REQUIRE(found.size() == 1);
    return *found.front();
}

// ==============================================================================
// The shared probe
// ==============================================================================

TEST_CASE("Innexus_EditorWindows", "[innexus][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Innexus_EditorWindowsShort", "[innexus][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

// The third tick without a frame clears the displays, and the harmonic display then drops its "No analysis data". The
// probe wants a second instance that stands still while the first one gets the events, so these have had those ticks.
// The two cases above keep the controllers as they are made, and so check that change too.
TEST_CASE("Innexus_TwoInstances", "[innexus][controller][ui][editor-windows]") {
    constexpr int kTicksUntilStill = 3;  // Controller::kStaleTickThreshold
    auto hooks = editorWindowsHooks();
    hooks.make = [make = hooks.make, tick = hooks.tick](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = make(presets);
        for (int i = 0; i < kTicksUntilStill; ++i)
            tick(*controller);
        return controller;
    };
    requireNoFindings(Krate::TestSupport::checkTwoInstances(hooks));
}

// ==============================================================================
// Named cases
// ==============================================================================

// IN-4: willClose removed the newest window's overlay, whichever window closed. It asked the overlay for its frame, and
// a headless view has none, so the unfixed code passes here too: this case proves the fixed form (spec.md, FR-023).
TEST_CASE("Innexus_DropTargetPerWindow", "[innexus][controller][ui][editor-windows]") {
    const auto hooks = editorWindowsHooks();
    for (const bool firstCloses : {true, false}) {
        INFO((firstCloses ? "the first window closes" : "the second window closes"));
        const ProbeSession session(hooks);
        ProbeInstance instance(session);
        const ProbeWindow& first = instance.open();
        const ProbeWindow& second = instance.open();
        instance.settle();

        const ProbeWindow& closing = firstCloses ? first : second;
        const ProbeWindow& staying = firstCloses ? second : first;
        SampleDropOverlayView* const kept = Hooks::dropOverlayIn(staying.frame());
        REQUIRE(kept != nullptr);
        const auto target = kept->getDropTarget();
        REQUIRE(target.get() != nullptr);
        {
            SampleDropOverlayView* const other = Hooks::dropOverlayIn(closing.frame());
            REQUIRE(other != nullptr);
            CHECK(other != kept);
            const auto otherTarget = other->getDropTarget();
            REQUIRE(otherTarget.get() != nullptr);
            CHECK(otherTarget.get() != target.get());

            // No window shows a drag yet; then only the one with the file over it does.
            REQUIRE(kept->getDragState() == DragState::None);
            REQUIRE(other->getDragState() == DragState::None);
            Hooks::dragFileOver(closing.frame());
            CHECK(other->getDragState() == DragState::Valid);
            CHECK(kept->getDragState() == DragState::None);
        }

        instance.close(closing);
        instance.settle();
        CHECK(Hooks::dropOverlayIn(staying.frame()) == kept);
        CHECK(kept->getDropTarget().get() == target.get());
        Hooks::dragFileOver(staying.frame());
        CHECK(kept->getDragState() == DragState::Valid);
    }
}

// X-IN-1: the playback position of the envelope reaches the small display, but not the one of the overlay.
TEST_CASE("Innexus_OverlayShowsPlayback", "[innexus][controller][ui][editor-windows]") {
    const auto hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    Hooks::pressExpand(window.frame());
    instance.settle();
    auto* const overlay = Hooks::envelopeOverlayIn(window.frame());
    REQUIRE(overlay != nullptr);
    REQUIRE(overlay->isOpen());
    const ADSRDisplay& compact = smallEnvelopeOf(window);
    const ADSRDisplay* const expanded = overlay->getDisplay();
    REQUIRE(expanded != nullptr);
    REQUIRE(expanded != &compact);
    REQUIRE_FALSE(compact.isPlaybackDotVisible());
    REQUIRE_FALSE(expanded->isPlaybackDotVisible());

    Hooks::deliver(instance.controller(), Hooks::soundingFrame());
    instance.settle();
    REQUIRE(compact.isPlaybackDotVisible());
    CHECK(expanded->isPlaybackDotVisible());

    // The voice has ended.
    Hooks::deliver(instance.controller(), Hooks::polyphonicFrame());
    instance.settle();
    REQUIRE_FALSE(compact.isPlaybackDotVisible());
    CHECK_FALSE(expanded->isPlaybackDotVisible());
}

// X-IN-2: the Rate knob changes from the rate to the note value while the views are built. It has no frame then, so the
// sub-controller cannot give it the value of its new parameter. The editor does, when it hears of the new tag.
TEST_CASE("Innexus_ModRateKnobValue", "[innexus][controller][ui][editor-windows]") {
    constexpr double kRate = 0.7;
    constexpr double kNoteValue = 7.0 / 29.0;  // the eighth of 30 entries: the knob stands on an entry, never between two
    constexpr std::array<RateKnobParameters, 2> kModulators{
        {{.rate = ::Innexus::kMod1RateId, .noteValue = ::Innexus::kMod1NoteValueId, .sync = ::Innexus::kMod1RateSyncId},
         {.rate = ::Innexus::kMod2RateId,
          .noteValue = ::Innexus::kMod2NoteValueId,
          .sync = ::Innexus::kMod2RateSyncId}}};

    const auto hooks = editorWindowsHooks();
    for (const bool synced : {true, false}) {
        const ProbeSession session(hooks);
        ProbeInstance instance(session, ProbeTree::Attached);
        const auto setAll = [&](bool sync) {
            for (const RateKnobParameters& modulator : kModulators) {
                instance.setParameter(static_cast<Steinberg::Vst::ParamID>(modulator.rate), kRate);
                instance.setParameter(static_cast<Steinberg::Vst::ParamID>(modulator.noteValue), kNoteValue);
                instance.setParameter(static_cast<Steinberg::Vst::ParamID>(modulator.sync), sync ? 1.0 : 0.0);
            }
        };
        const auto checkKnobs = [&](const ProbeWindow& window, bool sync) {
            for (const RateKnobParameters& modulator : kModulators) {
                INFO("modulator with rate " << modulator.rate << (sync ? ", synced" : ", free"));
                const Krate::Plugins::ArcKnob& knob = rateKnobOf(window, modulator);
                CHECK(knob.getTag() == (sync ? modulator.noteValue : modulator.rate));
                CHECK(knob.getValueNormalized() == Catch::Approx(sync ? kNoteValue : kRate).margin(1e-5));
            }
        };

        INFO("the window opens " << (synced ? "synced" : "free"));
        setAll(synced);
        const ProbeWindow& window = instance.open();
        instance.settle();
        checkKnobs(window, synced);

        // The other parameter, while the window is open.
        setAll(!synced);
        instance.settle();
        checkKnobs(window, !synced);
    }
}

// X-IN-3: the sub-controller of a modulator panel listens to the Sync button beside the editor, and hands every call on
// to the editor, which then hears of one press twice.
TEST_CASE("Innexus_SyncPressIsOneEdit", "[innexus][controller][ui][editor-windows]") {
    const auto hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    Krate::TestSupport::EditorWindowsProbeDetail::GestureCountingHandler host;  // outlives the instance
    ProbeInstance instance(session);
    instance.controller().setComponentHandler(&host);
    const ProbeWindow& window = instance.open();
    instance.settle();
    for (const std::int32_t sync : {::Innexus::kMod1RateSyncId, ::Innexus::kMod2RateSyncId}) {
        const auto id = static_cast<Steinberg::Vst::ParamID>(sync);
        for (const double expected : {0.0, 1.0}) {
            INFO("Sync " << sync << " goes to " << expected);
            REQUIRE(instance.controller().getParamNormalized(id) != expected);
            host.gestures = 0;
            host.edits = 0;
            Krate::TestSupport::PresetBrowserProbeDetail::press(
                Hooks::controlIn<VSTGUI::CControl>(window.frame(), sync));
            instance.settle();
            REQUIRE(instance.controller().getParamNormalized(id) == expected);
            CHECK(host.gestures == 1);
            CHECK(host.edits == 3);  // beginEdit, performEdit, endEdit
        }
    }
}

/// The harmonic display of the window.
[[nodiscard]] const ::Innexus::HarmonicDisplayView& harmonicsOf(const ProbeWindow& window) {
    std::vector<::Innexus::HarmonicDisplayView*> found;
    window.frame().getChildViewsOfType<::Innexus::HarmonicDisplayView>(found, true);
    REQUIRE(found.size() == 1);
    return *found.front();
}

// A window that opens beside another one gets what that one shows at its first tick, also when no new frame comes. A
// window that opens alone waits for the next frame, and with a stopped host it keeps "No analysis data".
TEST_CASE("Innexus_LaterWindowShowsThePresentFrame", "[innexus][controller][ui][editor-windows]") {
    const auto hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& first = instance.open();
    Hooks::deliver(instance.controller(), Hooks::soundingFrame());
    instance.settle();
    REQUIRE(harmonicsOf(first).getAmplitude(0) == 1.0F);

    const ProbeWindow& second = instance.open();
    REQUIRE_FALSE(harmonicsOf(second).hasData());
    instance.settle();
    REQUIRE(harmonicsOf(first).getAmplitude(0) == 1.0F);
    CHECK(harmonicsOf(second).getAmplitude(0) == 1.0F);
    CHECK(harmonicsOf(second).activeCountForTest() == harmonicsOf(first).activeCountForTest());

    // The host stops: the third tick without a frame clears the displays, and a window that opens then is empty too.
    instance.settle();
    instance.settle();
    REQUIRE(harmonicsOf(first).hasData());
    REQUIRE(harmonicsOf(first).getAmplitude(0) == 0.0F);
    CHECK(harmonicsOf(second).getAmplitude(0) == 0.0F);
    const ProbeWindow& third = instance.open();
    instance.settle();
    CHECK(harmonicsOf(third).hasData());
    CHECK(harmonicsOf(third).getAmplitude(0) == 0.0F);

    instance.close(first);
    instance.close(second);
    instance.close(third);
    const ProbeWindow& alone = instance.open();
    for (int i = 0; i < 5; ++i)
        instance.settle();
    CHECK_FALSE(harmonicsOf(alone).hasData());
}

/// What a processor shares with its controller when the host has no data exchange, as both of them declare it.
struct SharedDisplay {
    ::Innexus::DisplayData buffer{};
    std::atomic<std::uint32_t> frameCounter{0};
};

// X-IN-4: without a data exchange the displays read the processor's shared buffer. When the host stops, the last frame
// goes after three ticks and must not come back: it is still in the buffer.
TEST_CASE("Innexus_StoppedHostClearsDisplaysOnce", "[innexus][controller][ui][editor-windows]") {
    constexpr std::uint64_t kInstance = 0x1133557799BBDDFFULL;
    constexpr int kTicks = 60;
    SharedDisplay shared;
    shared.buffer = Hooks::soundingFrame();
    shared.frameCounter = 5;
    auto& bridge = Krate::Plugins::SharedDisplayBridge::instance();
    REQUIRE(bridge.registerInstanceIfFree(kInstance, &shared));
    {
        const auto hooks = editorWindowsHooks();
        const ProbeSession session(hooks);
        ProbeInstance instance(session);
        Steinberg::MemoryStream state;
        REQUIRE(::Innexus::writeComponentState(::Innexus::ComponentState{}, kInstance, &state) ==
                Steinberg::kResultOk);
        REQUIRE(state.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);
        REQUIRE(instance.controller().setComponentState(&state) == Steinberg::kResultOk);
        const ProbeWindow& window = instance.open();
        std::vector<::Innexus::ConfidenceIndicatorView*> found;
        window.frame().getChildViewsOfType<::Innexus::ConfidenceIndicatorView>(found, true);
        REQUIRE(found.size() == 1);
        const auto isShown = [&found] { return found.front()->getF0() > 0.0F; };
        REQUIRE_FALSE(isShown());

        int appearances = 0;
        for (int tick = 0; tick < kTicks; ++tick) {
            const bool before = isShown();
            instance.settle();
            if (isShown() && !before)
                ++appearances;
        }
        REQUIRE(appearances > 0);
        CHECK(appearances == 1);
        CHECK_FALSE(isShown());
    }
    bridge.unregisterInstance(kInstance, &shared);
}

}} // namespace KRATE_UNITY_ID
