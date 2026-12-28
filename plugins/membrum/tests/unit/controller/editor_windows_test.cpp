// ==============================================================================
// Membrum - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// A host may open two editor windows of one instance. The probe cases compare each window with a controller that only
// ever had one (editor_windows_probe.h). The named cases are about what the probe cannot do: a host that sets a
// parameter from a worker thread, a window that opens later, a host that ends the instance before the window closes, and
// pages that follow their control as in a host.
// ==============================================================================

#include "editor_windows_hooks.h"

#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/uidescription/uiattributes.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::TestSupport::EditorWindowsHooks;
using Krate::TestSupport::EditorWindowsReport;
using Krate::TestSupport::EditorWindowsProbeDetail::findPageControl;
using Krate::TestSupport::EditorWindowsProbeDetail::findPages;
using Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeInstance;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeSession;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeTree;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeWindow;

/// To stdout, not through INFO: red-run.mjs reads the lines, and INFO wraps them.
void requireNoFindings(const EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

// ------------------------------------------------------------------------------
// The probe
// ------------------------------------------------------------------------------

TEST_CASE("Membrum_EditorWindows", "[membrum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Membrum_EditorWindowsShort", "[membrum][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Membrum_TwoInstances", "[membrum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// ------------------------------------------------------------------------------
// A parameter set from another thread
// ------------------------------------------------------------------------------

using ThreadIds = std::vector<std::thread::id>;

/// The label "Dur" of the Material Morph section, which the controller dims with the section. It notes the thread of
/// each call that changes it.
class ThreadNotingLabel final : public VSTGUI::CTextLabel {
public:
    explicit ThreadNotingLabel(ThreadIds& calls) : CTextLabel(VSTGUI::CRect(0, 0, 18, 10), "Dur"), calls_(&calls) {}

    void setAlphaValue(float alpha) override {
        calls_->push_back(std::this_thread::get_id());
        CTextLabel::setAlphaValue(alpha);
    }
    void setMouseEnabled(bool enable) override {
        calls_->push_back(std::this_thread::get_id());
        CTextLabel::setMouseEnabled(enable);
    }
    void invalid() override {
        calls_->push_back(std::this_thread::get_id());
        CTextLabel::invalid();
    }

private:
    ThreadIds* calls_;
};

[[nodiscard]] std::ptrdiff_t callsFromOtherThreads(const ThreadIds& calls) {
    return std::count_if(calls.begin(), calls.end(),
                         [](std::thread::id id) { return id != std::this_thread::get_id(); });
}

constexpr int kNewPad = 19;

/// Pad 20 instead of pad 1, with the morph on and its output on Aux 3. The pad comes first: the other two are its own.
void changeFromAnotherThread(Membrum::Controller& controller) {
    std::thread host([&controller] {
        controller.setParamNormalized(Membrum::kSelectedPadId, kNewPad / 31.0);
        controller.setParamNormalized(Membrum::kMorphEnabledId, 1.0);
        controller.setParamNormalized(Membrum::kOutputBusId, 3.0 / 15.0);
    });
    host.join();
}

TEST_CASE("Membrum_RefreshFromAnotherThread", "[membrum][controller][ui][editor-windows]") {
    const EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    const VSTGUI::UIAttributes noAttributes;

    SECTION("one of two windows has closed") {
        for (const std::size_t closing : {std::size_t{0}, std::size_t{1}}) {
            INFO("window " << closing + 1 << " closes");
            ThreadIds calls;
            ProbeInstance instance(session);
            Membrum::Controller& controller = MembrumEditorWindows::asMembrum(instance.controller());
            instance.open();
            instance.open();
            instance.settle();
            instance.close(*instance.windows()[closing]);
            const ProbeWindow& staying = *instance.windows().front();

            // The Advanced page is built after the close, so the controller knows its views again.
            instance.setParameter(Membrum::kMorphEnabledId, 0.0);
            instance.setParameter(Membrum::kUiModeId, 1.0);
            instance.settle();
            const auto label = VSTGUI::owned(new ThreadNotingLabel(calls));
            controller.verifyView(label, noAttributes, nullptr, &staying.editor());

            std::vector<Membrum::UI::PadGridView*> grids;
            staying.frame().getChildViewsOfType<Membrum::UI::PadGridView>(grids, true);
            REQUIRE(grids.size() == 1);
            const Membrum::UI::PadGridView& grid = *grids.front();
            const auto* output = findPageControl(staying.frame(), Membrum::kOutputBusId, true);
            REQUIRE(output != nullptr);
            const auto warning = [output] {
                return Krate::TestSupport::EditorWindowsProbeDetail::SnapshotDetail::tooltipOf(*output);
            };
            REQUIRE(grid.selectedPadIndex() == 0);
            REQUIRE(label->getAlphaValue() < 1.0F);
            REQUIRE_FALSE(label->getMouseEnabled());
            REQUIRE(warning().empty());
            calls.clear();

            changeFromAnotherThread(controller);
            CHECK(callsFromOtherThreads(calls) == 0);
            CHECK(grid.selectedPadIndex() == 0);
            CHECK(warning().empty());

            hooks.tick(controller);
            CHECK(grid.selectedPadIndex() == kNewPad);
            CHECK(label->getAlphaValue() == 1.0F);
            CHECK(label->getMouseEnabled());
            CHECK(warning() == "Host must activate Aux 3 bus");
            CHECK_FALSE(calls.empty());
            CHECK(callsFromOtherThreads(calls) == 0);
        }
    }

    // Between the first custom view of a window and didOpen no window is open yet.
    SECTION("while the first window is being built") {
        ThreadIds calls;
        ProbeInstance instance(session);
        Membrum::Controller& controller = MembrumEditorWindows::asMembrum(instance.controller());
        controller.setParamNormalized(Membrum::kMorphEnabledId, 0.0);

        VSTGUI::UIAttributes attributes;
        attributes.setPointAttribute("size", VSTGUI::CPoint(640, 800));
        const auto view = VSTGUI::owned(controller.createCustomView("PadGridView", attributes, nullptr, nullptr));
        const auto* grid = dynamic_cast<const Membrum::UI::PadGridView*>(view.get());
        REQUIRE(grid != nullptr);
        const auto label = VSTGUI::owned(new ThreadNotingLabel(calls));
        controller.verifyView(label, noAttributes, nullptr, nullptr);
        REQUIRE(grid->selectedPadIndex() == 0);
        REQUIRE(label->getAlphaValue() < 1.0F);
        calls.clear();

        changeFromAnotherThread(controller);
        CHECK(callsFromOtherThreads(calls) == 0);
        // REQUIRE: a controller that fails here also needs an editor in didOpen, and would crash below.
        REQUIRE(grid->selectedPadIndex() == 0);

        controller.didOpen(nullptr);
        hooks.tick(controller);
        CHECK(grid->selectedPadIndex() == kNewPad);
        CHECK(label->getAlphaValue() == 1.0F);
        CHECK(callsFromOtherThreads(calls) == 0);
        controller.willClose(nullptr);
    }
}

// ------------------------------------------------------------------------------
// A window that opens later, and the end of the instance
// ------------------------------------------------------------------------------

/// The texts of the labels that show processor data, in the order of the window.
[[nodiscard]] std::vector<std::string> readoutsOf(const ProbeWindow& window) {
    std::vector<VSTGUI::CTextLabel*> labels;
    window.frame().getChildViewsOfType<VSTGUI::CTextLabel>(labels, true);
    std::vector<std::string> texts;
    for (VSTGUI::CTextLabel* label : labels) {
        if (MembrumEditorWindows::showsProcessorData(*label))
            texts.push_back(label->getText().getString());
    }
    return texts;
}

// The line about a refused preset is written on one tick and stays for 90 of them. A window that opens meanwhile shows
// it too, and two windows do not make the time run faster.
TEST_CASE("Membrum_LaterWindowShowsTheReadouts", "[membrum][controller][ui][editor-windows]") {
    constexpr int kTicksShown = 90;  // the tick that writes the line is the first of them
    const EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const std::vector<std::string> refused{"ActiveVoices: 7", "CPU: 37%", "Kit preset load failed"};
    const std::vector<std::string> cleared{"ActiveVoices: 7", "CPU: 37%", ""};

    const ProbeWindow& first = instance.open();
    MembrumEditorWindows::sendMeters(instance.controller(), MembrumEditorWindows::loudMeters());
    MembrumEditorWindows::refusePreset(instance.controller());
    instance.settle();
    REQUIRE(readoutsOf(first) == refused);

    const ProbeWindow& second = instance.open();
    CHECK(readoutsOf(second) == refused);
    for (int tick = 2; tick < kTicksShown; ++tick)
        instance.settle();
    CHECK(readoutsOf(first) == refused);
    CHECK(readoutsOf(second) == refused);
    instance.settle();
    CHECK(readoutsOf(first) == cleared);
    CHECK(readoutsOf(second) == cleared);
}

// A host may end the instance before it closes the window. The controller does nothing in the window after that.
TEST_CASE("Membrum_TerminateEndsTheWindow", "[membrum][controller][ui][editor-windows][lifecycle]") {
    const EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    MembrumEditorWindows::sendMeters(instance.controller(), MembrumEditorWindows::loudMeters());
    instance.settle();
    std::vector<Membrum::UI::KitMetersView*> meters;
    window.frame().getChildViewsOfType<Membrum::UI::KitMetersView>(meters, true);
    REQUIRE(meters.size() == 1);
    const float shown = meters.front()->peakLForTest();
    REQUIRE(shown > 0.0F);

    instance.terminate();
    hooks.tick(instance.controller());  // it would let the peak fall
    CHECK(meters.front()->peakLForTest() == shown);
}

// ------------------------------------------------------------------------------
// The pages of the selected pad
// ------------------------------------------------------------------------------

/// The page that the UI Mode control of the window gives, then the one that its container shows.
[[nodiscard]] std::vector<int> shownPages(const ProbeWindow& window) {
    const auto* mode = findPageControl(window.frame(), Membrum::kUiModeId, true);
    REQUIRE(mode != nullptr);
    const auto containers = findPages(window.frame());
    REQUIRE(containers.size() == 1);
    return {static_cast<int>(std::lround(mode->getValueNormalized())),
            containers.front().container->getCurrentViewIndex()};
}

/// The tree is attached, so VSTGUI switches the pages; the test moves none.
TEST_CASE("Membrum_ParameterTabsInBothWindows", "[membrum][controller][ui][editor-windows]") {
    const EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session, ProbeTree::Attached);
    const std::array<const ProbeWindow*, 2> windows{&instance.open(), &instance.open()};
    const std::array<const char*, 2> modeButtons{"Advanced", "Simple"};  // the page it leads to, by the page it is on

    for (std::size_t pressed = 0; pressed < windows.size(); ++pressed) {
        INFO("pressed in window " << pressed + 1);
        const int before = static_cast<int>(pressed);  // window 1 goes to Advanced, window 2 back to Simple
        const int after = 1 - before;
        for (const ProbeWindow* window : windows)
            REQUIRE(shownPages(*window) == std::vector<int>{before, before});

        std::vector<VSTGUI::CView*> buttons;
        Krate::TestSupport::PresetBrowserProbeDetail::collectButtons(windows.at(pressed)->frame(),
                                                                     modeButtons.at(pressed), buttons);
        REQUIRE(buttons.size() == 1);
        Krate::TestSupport::PresetBrowserProbeDetail::press(*buttons.front());
        flushUpdates();

        for (const ProbeWindow* window : windows)
            CHECK(shownPages(*window) == std::vector<int>{after, after});
    }
}

}} // namespace KRATE_UNITY_ID
