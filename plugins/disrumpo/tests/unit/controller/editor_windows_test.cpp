// ==============================================================================
// Disrumpo - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// The reports go to std::cout and not into INFO: red-run.mjs reads them line by line, and Catch2 wraps the lines of an
// INFO.
// ==============================================================================

#include "editor_windows_hooks.h"

#include "../../test_support/headless_editor.h"

#include "controller/controller.h"
#include "controller/views/level_meter_view.h"
#include "controller/views/morph_pad.h"
#include "controller/views/spectrum_display.h"
#include "controller/visibility_controllers.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "ui/editor_zoom.h"
#include "ui/toggle_button.h"

#include "base/source/updatehandler.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/uidescription/uiviewswitchcontainer.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace Hooks = DisrumpoTest::EditorWindowsHooksDetail;

using Disrumpo::BandParamType;
using Disrumpo::GlobalParamType;
using Disrumpo::makeBandParamId;
using Disrumpo::makeGlobalParamId;
using Disrumpo::makeNodeParamId;
using Disrumpo::NodeParamType;
using Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeInstance;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeSession;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeTree;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeWindow;
using Steinberg::Vst::ParamID;

constexpr std::uint8_t kBands = 4;
constexpr std::int32_t kModPanelMarkerTag = 9300;       // ModPanelContainer in editor.uidesc
constexpr std::int32_t kBand1ExpandedMarkerTag = 9100;  // Band1ExpandedContainer

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// The normalized value of an entry of the list of distortion types.
[[nodiscard]] double typeValue(Disrumpo::DistortionType type) {
    return static_cast<double>(type) / (Disrumpo::kDistortionTypeCount - 1);
}

/// The values of every control with this tag in the window; there is at least one.
[[nodiscard]] std::vector<float> valuesOf(const VSTGUI::CFrame& window, ParamID id) {
    const auto controls = Hooks::viewsWithTag<VSTGUI::CControl>(window, static_cast<std::int32_t>(id));
    INFO("the controls of parameter " << id);
    REQUIRE_FALSE(controls.empty());
    std::vector<float> values;
    values.reserve(controls.size());
    for (const VSTGUI::CControl* control : controls)
        values.push_back(control->getValueNormalized());
    return values;
}

[[nodiscard]] bool allShow(const VSTGUI::CFrame& window, ParamID id, double normalized) {
    const std::vector<float> values = valuesOf(window, id);
    return std::all_of(values.begin(), values.end(), [normalized](float value) {
        return static_cast<double>(value) == Catch::Approx(normalized).margin(1e-4);
    });
}

/// The page of every container that this parameter rules.
[[nodiscard]] std::vector<std::int32_t> pagesOf(VSTGUI::CFrame& window, ParamID id) {
    std::vector<std::int32_t> pages;
    for (const auto& found : Krate::TestSupport::EditorWindowsProbeDetail::findPages(window)) {
        if (std::cmp_equal(found.controlTag, id))
            pages.push_back(found.container->getCurrentViewIndex());
    }
    return pages;
}

[[nodiscard]] bool modPanelIsVisible(VSTGUI::CFrame& window) {
    const auto* const panel = Disrumpo::TestSupport::findContainerHoldingTag(&window, kModPanelMarkerTag);
    REQUIRE(panel != nullptr);
    return panel->isVisible();
}

// The three orders take far more than 5 s together, so each has a case (SC-016). This one, in which no window closes,
// has the actions.
TEST_CASE("Disrumpo_EditorWindows", "[disrumpo][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::None));
}

TEST_CASE("Disrumpo_EditorWindows_FirstCloses", "[disrumpo][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::FirstCloses));
}

TEST_CASE("Disrumpo_EditorWindows_SecondCloses", "[disrumpo][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::SecondCloses));
}

TEST_CASE("Disrumpo_EditorWindowsShort", "[disrumpo][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Disrumpo_TwoInstances", "[disrumpo][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// ------------------------------------------------------------------------------
// Watchers
// ------------------------------------------------------------------------------

/// How many dependents each registered parameter has, in the order of registration.
[[nodiscard]] std::vector<std::size_t> dependentsOf(Steinberg::Vst::EditController& controller) {
    std::vector<std::size_t> counts;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        Steinberg::Vst::Parameter* const parameter = controller.getParameterObject(info.id);
        REQUIRE(parameter != nullptr);
        counts.push_back(Steinberg::UpdateHandler::instance()->countDependencies(parameter));
    }
    return counts;
}

// The second window replaced the watchers of the first one, and nothing took them off their parameters.
TEST_CASE("Disrumpo_ClosedWindowsLeaveNoWatcher", "[disrumpo][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    flushUpdates();
    const std::vector<std::size_t> before = dependentsOf(instance.controller());

    for (int round = 0; round < 10; ++round) {
        instance.open();
        instance.open();
        instance.settle();
        if (round == 0)
            REQUIRE(dependentsOf(instance.controller()) != before);  // open windows do watch
        // The first window closes first in one round, the second one in the next.
        instance.close(round % 2 == 0 ? *instance.windows().front() : *instance.windows().back());
        instance.close(*instance.windows().front());
    }

    const std::vector<std::size_t> after = dependentsOf(instance.controller());
    REQUIRE(after.size() == before.size());
    std::string left;
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (after[i] == before[i])
            continue;
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(instance.controller().getParameterInfo(static_cast<Steinberg::int32>(i), info) ==
                Steinberg::kResultOk);
        left += " " + std::to_string(info.id) + ":" + std::to_string(before[i]) + "->" + std::to_string(after[i]);
    }
    INFO("parameter:dependents before->after" << left);
    CHECK(left.empty());
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

[[nodiscard]] const Disrumpo::LevelMeterView& inputMeter(VSTGUI::CFrame& window) {
    std::vector<Disrumpo::LevelMeterView*> meters;
    window.getChildViewsOfType<Disrumpo::LevelMeterView>(meters, true);
    std::erase_if(meters, [](const Disrumpo::LevelMeterView* meter) {
        return meter->source() != Disrumpo::LevelMeterView::Source::Input;
    });
    REQUIRE(meters.size() == 1);
    return *meters.front();
}

[[nodiscard]] const Disrumpo::SpectrumDisplay& spectrumOf(VSTGUI::CFrame& window) {
    const auto* const spectrum = Krate::TestSupport::findFirstView<Disrumpo::SpectrumDisplay>(&window);
    REQUIRE(spectrum != nullptr);
    return *spectrum;
}

// Opening a window threw away the levels that no tick had shown yet.
TEST_CASE("Disrumpo_SecondWindowKeepsTheData", "[disrumpo][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    VSTGUI::CFrame& first = instance.open().frame();
    const Disrumpo::LevelMeterView& meter = inputMeter(first);
    const Disrumpo::SpectrumDisplay& spectrum = spectrumOf(first);

    Hooks::deliverBlock(instance.controller(), {.peak = 0.1F, .meanSquare = 0.01F});
    instance.settle();
    REQUIRE(meter.windowsReceivedForTest() == 1);
    REQUIRE(meter.channel(0).rmsDb() == Catch::Approx(-20.0).margin(0.01));
    REQUIRE_FALSE(meter.clipLatched());
    REQUIRE(spectrum.isAnalysisActive());

    Hooks::deliverBlock(instance.controller(),
                        {.peak = 1.2F, .meanSquare = 0.1F, .clipFlags = Disrumpo::kMeterClipInL});
    REQUIRE(meter.windowsReceivedForTest() == 1);  // no tick yet
    instance.open();
    CHECK(spectrum.isAnalysisActive());
    instance.settle();

    CHECK(meter.windowsReceivedForTest() == 2);
    CHECK(meter.channel(0).rmsDb() == Catch::Approx(-10.0).margin(0.01));
    CHECK(meter.clipLatched());
    CHECK(spectrum.isAnalysisActive());
    CHECK(spectrum.outputFIFOForTest() != nullptr);
}

// ------------------------------------------------------------------------------
// The selected node
// ------------------------------------------------------------------------------

struct WriteRecorder final : Krate::TestSupport::CountingComponentHandler {
    std::vector<ParamID> writes;
    Steinberg::tresult PLUGIN_API performEdit(ParamID id, Steinberg::Vst::ParamValue value) override {
        writes.push_back(id);
        return CountingComponentHandler::performEdit(id, value);
    }
    /// The writes since the last call, by parameter.
    [[nodiscard]] std::vector<ParamID> take() {
        std::vector<ParamID> taken;
        taken.swap(writes);
        std::sort(taken.begin(), taken.end());
        return taken;
    }
};

struct NodeWrites {
    std::vector<ParamID> ofSelection;  ///< when Selected Node goes from A to B
    std::vector<ParamID> ofType;       ///< when the type of node B then changes
};

/// Changes the node of band 1 with this many windows open.
[[nodiscard]] NodeWrites changeNode(const ProbeSession& session, int windows) {
    using Disrumpo::DistortionType;
    constexpr ParamID kSelectedNode = makeBandParamId(0, BandParamType::kBandSelectedNode);
    constexpr ParamID kDisplayedType = makeBandParamId(0, BandParamType::kBandDisplayedType);

    WriteRecorder host;  // outlives the instance
    ProbeInstance instance(session);
    instance.controller().setComponentHandler(&host);
    // Node B differs from node A in everything that the band shows of its node.
    instance.setParameter(makeBandParamId(0, BandParamType::kBandActiveNodes), 1.0);
    instance.setParameter(makeNodeParamId(0, 0, NodeParamType::kNodeType), typeValue(DistortionType::SoftClip));
    instance.setParameter(makeNodeParamId(0, 1, NodeParamType::kNodeType), typeValue(DistortionType::Bitcrush));
    for (const NodeParamType parameter : Disrumpo::kProxyIndexToNodeParam) {
        instance.setParameter(makeNodeParamId(0, 0, parameter), 0.2);
        instance.setParameter(makeNodeParamId(0, 1, parameter), 0.7);
    }
    for (int i = 0; i < windows; ++i)
        instance.open();
    instance.settle();
    for (const auto& window : instance.windows()) {
        REQUIRE(allShow(window->frame(), kSelectedNode, 0.0));
        REQUIRE(allShow(window->frame(), kDisplayedType, typeValue(DistortionType::SoftClip)));
    }

    NodeWrites result;
    static_cast<void>(host.take());
    instance.setParameter(kSelectedNode, 1.0 / 3.0);
    instance.settle();
    result.ofSelection = host.take();
    for (const auto& window : instance.windows())
        CHECK(allShow(window->frame(), kDisplayedType, typeValue(DistortionType::Bitcrush)));

    instance.setParameter(kDisplayedType, typeValue(DistortionType::Tube));
    instance.settle();
    result.ofType = host.take();
    CHECK(instance.controller().getParamNormalized(makeNodeParamId(0, 1, NodeParamType::kNodeType)) ==
          Catch::Approx(typeValue(DistortionType::Tube)).margin(1e-6));
    return result;
}

/// Each parameter is written once, and the same ones as with one window. Both lists are sorted.
void checkWrites(const std::vector<ParamID>& withTwo, const std::vector<ParamID>& withOne) {
    REQUIRE_FALSE(withOne.empty());
    CHECK(std::adjacent_find(withOne.begin(), withOne.end()) == withOne.end());
    CHECK(std::adjacent_find(withTwo.begin(), withTwo.end()) == withTwo.end());
    CHECK(withTwo == withOne);
}

// The logic of the selected node writes parameters, so it must run once for all windows.
TEST_CASE("Disrumpo_NodeChangeWritesOnce", "[disrumpo][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    const NodeWrites withOne = changeNode(session, 1);
    const NodeWrites withTwo = changeNode(session, 2);
    {
        INFO("Selected Node changes");
        checkWrites(withTwo.ofSelection, withOne.ofSelection);
    }
    {
        INFO("the type of the selected node changes");
        checkWrites(withTwo.ofType, withOne.ofType);
    }
}

// ------------------------------------------------------------------------------
// The modulation panel
// ------------------------------------------------------------------------------

/// Notes the height of every request. VSTGUI adds one of its own: without a native window the frame tells no size, so
/// setEditorSizeConstrains() finds it too small and asks for the smallest size (vst3editor.cpp:552-566).
struct HostWindow final : Krate::TestSupport::StubPlugFrame {
    std::vector<double> heights;
    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) override {
        if (newSize != nullptr)
            heights.push_back(newSize->getHeight());
        return StubPlugFrame::resizeView(view, newSize);
    }
};

// One change of the parameter shows the panel in both windows, and each editor asks its own host window for the size.
TEST_CASE("Disrumpo_ModPanelInEveryWindow", "[disrumpo][controller][ui][editor-windows]") {
    using Krate::TestSupport::detail::ZoomProbeEditor;
    constexpr ParamID kPanel = makeGlobalParamId(GlobalParamType::kGlobalModPanelVisible);
    constexpr double kClosedHeight = Disrumpo::ModPanelToggleController::kBaseHeight;
    constexpr double kOpenHeight = kClosedHeight + Disrumpo::ModPanelToggleController::kModPanelHeight;

    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);  // the windows are made here, because their host windows are looked at
    const Krate::TestSupport::EditorZoomExpectation expected{.pluginName = hooks.pluginName.c_str(),
                                                             .templateName = hooks.templateName};
    std::array<HostWindow, 2> hosts;
    const ZoomProbeEditor first(instance.controller(), hooks.uidescPath, expected, hosts[0]);
    const ZoomProbeEditor second(instance.controller(), hooks.uidescPath, expected, hosts[1]);
    REQUIRE(first.attached);
    REQUIRE(second.attached);
    flushUpdates();
    const std::array<VSTGUI::CFrame*, 2> windows = {first.frame(), second.frame()};
    for (VSTGUI::CFrame* window : windows) {
        REQUIRE_FALSE(modPanelIsVisible(*window));
        REQUIRE(Krate::Plugins::frameDesignRect(*window).getHeight() == Catch::Approx(kClosedHeight));
    }

    for (const bool open : {true, false}) {
        INFO("the panel is to be " << (open ? "open" : "closed"));
        const double height = open ? kOpenHeight : kClosedHeight;
        for (HostWindow& host : hosts)
            host.heights.clear();
        instance.setParameter(kPanel, open ? 1.0 : 0.0);
        flushUpdates();
        for (std::size_t i = 0; i < windows.size(); ++i) {
            INFO("window " << i + 1);
            CHECK(modPanelIsVisible(*windows[i]) == open);
            CHECK(std::count(hosts[i].heights.begin(), hosts[i].heights.end(), height) == 1);
            CHECK(Krate::Plugins::frameDesignRect(*windows[i]).getHeight() ==
                  Catch::Approx(height));
        }
    }
}

// ------------------------------------------------------------------------------
// Controls that rule a page
// ------------------------------------------------------------------------------

/// A click on a segment of the Main / Shape strip of a band.
void pressTab(const VSTGUI::CFrame& window, ParamID tabView, std::size_t segment) {
    const auto strips = Hooks::viewsWithTag<VSTGUI::CSegmentButton>(window, static_cast<std::int32_t>(tabView));
    REQUIRE(strips.size() == 1);
    REQUIRE(segment < strips.front()->getSegments().size());
    VSTGUI::CPoint where = strips.front()->getSegments()[segment].rect.getCenter();
    static_cast<void>(strips.front()->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)));
}

/// A pick in the first menu with this tag, by the calls that VSTGUI makes when its popup closes.
void pickEntry(const VSTGUI::CFrame& window, ParamID id, double normalized) {
    const auto menus = Hooks::viewsWithTag<VSTGUI::COptionMenu>(window, static_cast<std::int32_t>(id));
    REQUIRE_FALSE(menus.empty());
    VSTGUI::COptionMenu& menu = *menus.front();
    menu.beginEdit();
    menu.setValueNormalized(static_cast<float>(normalized));
    menu.valueChanged();
    menu.endEdit();
}

/// A pick in the type menu of a band.
void pickType(const VSTGUI::CFrame& window, ParamID displayedType, Disrumpo::DistortionType type) {
    pickEntry(window, displayedType, typeValue(type));
}

void pressModPanelButton(const VSTGUI::CFrame& window, ParamID panel) {
    const auto toggles = Hooks::viewsWithTag<Krate::Plugins::ToggleButton>(window, static_cast<std::int32_t>(panel));
    REQUIRE(toggles.size() == 1);
    Krate::TestSupport::PresetBrowserProbeDetail::press(*toggles.front());
}

/// Two windows of one instance whose pages follow their controls as in a host.
struct TwoAttachedWindows {
    explicit TwoAttachedWindows(const ProbeSession& session)
        : instance(session, ProbeTree::Attached), windows{&instance.open().frame(), &instance.open().frame()} {
        flushUpdates();
    }
    ProbeInstance instance;
    std::array<VSTGUI::CFrame*, 2> windows;
};

// A parameter that shows a page shows it in both windows, wherever its control was pressed. For every control: from
// window 1 and back from window 2, and before each press both windows show the old page.
TEST_CASE("Disrumpo_ParameterTabsInBothWindows", "[disrumpo][controller][ui][editor-windows]") {
    using Disrumpo::DistortionType;
    using Pages = std::vector<std::int32_t>;
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);

    SECTION("the Main and Shape tabs") {
        TwoAttachedWindows both(session);
        both.instance.setParameter(Disrumpo::kBandCountId, 1.0);
        flushUpdates();
        for (std::uint8_t band = 0; band < kBands; ++band) {
            const ParamID tabView = makeBandParamId(band, BandParamType::kBandTabView);
            for (std::size_t from = 0; from < both.windows.size(); ++from) {
                const std::int32_t before = from == 0 ? 0 : 1;  // Main, then Shape
                const std::int32_t after = 1 - before;
                INFO("band " << band + 1 << ", pressed in window " << from + 1);
                for (VSTGUI::CFrame* window : both.windows) {
                    REQUIRE(allShow(*window, tabView, before));
                    REQUIRE(pagesOf(*window, tabView) == Pages{before});
                }
                pressTab(*both.windows[from], tabView, static_cast<std::size_t>(after));
                flushUpdates();
                for (VSTGUI::CFrame* window : both.windows) {
                    CHECK(allShow(*window, tabView, after));
                    CHECK(pagesOf(*window, tabView) == Pages{after});
                }
            }
        }
    }

    SECTION("the controls of the type") {
        TwoAttachedWindows both(session);
        both.instance.setParameter(Disrumpo::kBandCountId, 1.0);
        for (std::uint8_t band = 0; band < kBands; ++band)
            both.instance.setParameter(makeBandParamId(band, BandParamType::kBandTabView), 1.0);
        flushUpdates();
        constexpr std::array<DistortionType, 3> kTypes = {DistortionType::SoftClip, DistortionType::Bitcrush,
                                                          DistortionType::Temporal};
        for (std::uint8_t band = 0; band < kBands; ++band) {
            const ParamID displayedType = makeBandParamId(band, BandParamType::kBandDisplayedType);
            for (std::size_t from = 0; from < both.windows.size(); ++from) {
                const DistortionType before = kTypes[from];
                const DistortionType after = kTypes[from + 1];
                INFO("band " << band + 1 << ", picked in window " << from + 1);
                // One container on the Shape page and one in the expanded strip.
                for (VSTGUI::CFrame* window : both.windows) {
                    REQUIRE(allShow(*window, displayedType, typeValue(before)));
                    REQUIRE(pagesOf(*window, displayedType) == Pages(2, static_cast<std::int32_t>(before)));
                }
                pickType(*both.windows[from], displayedType, after);
                flushUpdates();
                for (VSTGUI::CFrame* window : both.windows) {
                    CHECK(allShow(*window, displayedType, typeValue(after)));
                    CHECK(pagesOf(*window, displayedType) == Pages(2, static_cast<std::int32_t>(after)));
                }
            }
        }
    }

    // A section of its own: the red of the panel does not hide the tabs.
    SECTION("the modulation panel") {
        constexpr ParamID kPanel = makeGlobalParamId(GlobalParamType::kGlobalModPanelVisible);
        TwoAttachedWindows both(session);
        for (std::size_t from = 0; from < both.windows.size(); ++from) {
            const bool before = from != 0;
            INFO("pressed in window " << from + 1);
            for (VSTGUI::CFrame* window : both.windows) {
                REQUIRE(allShow(*window, kPanel, before ? 1.0 : 0.0));
                REQUIRE(modPanelIsVisible(*window) == before);
            }
            pressModPanelButton(*both.windows[from], kPanel);
            flushUpdates();
            for (VSTGUI::CFrame* window : both.windows) {
                CHECK(allShow(*window, kPanel, before ? 0.0 : 1.0));
                CHECK(modPanelIsVisible(*window) != before);
            }
        }
    }
}

// ------------------------------------------------------------------------------
// Editor bugs of another class (plan 4.11). One window: two would show what a second one does to the first.
// ------------------------------------------------------------------------------

// X-DI-1. ProbeInstance::open() delivers the queued updates, as a host does after it has opened the editor.
TEST_CASE("Disrumpo_SpectrumModeAtOpen", "[disrumpo][controller][ui][editor-windows]") {
    using Disrumpo::SpectrumViewMode;
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const auto modeOfNewWindow = [&instance](double parameter) {
        instance.setParameter(makeGlobalParamId(GlobalParamType::kGlobalSpectrumMode), parameter);
        flushUpdates();
        const ProbeWindow& window = instance.open();
        const SpectrumViewMode mode = spectrumOf(window.frame()).viewModeForTest();
        instance.close(window);
        return mode;
    };
    REQUIRE(modeOfNewWindow(0.0) == SpectrumViewMode::kWet);
    CHECK(modeOfNewWindow(0.5) == SpectrumViewMode::kDry);
    CHECK(modeOfNewWindow(1.0) == SpectrumViewMode::kBoth);
}

/// The morph pad in the expanded strip of band 1.
[[nodiscard]] Disrumpo::MorphPad& morphPadOfBand1(VSTGUI::CFrame& window) {
    auto* const strip = Disrumpo::TestSupport::findContainerHoldingTag(&window, kBand1ExpandedMarkerTag);
    REQUIRE(strip != nullptr);
    auto* const pad = Krate::TestSupport::findFirstView<Disrumpo::MorphPad>(strip);
    REQUIRE(pad != nullptr);
    return *pad;
}

// X-DI-2, which the base check could not confirm. The pad reads the types of its nodes when it is made only.
TEST_CASE("Disrumpo_MorphPadFollowsNodeType", "[disrumpo][controller][ui][editor-windows]") {
    using Disrumpo::DistortionType;
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const Disrumpo::MorphPad& pad = morphPadOfBand1(instance.open().frame());
    REQUIRE(pad.getNodeType(1) != DistortionType::Bitcrush);

    instance.setParameter(makeNodeParamId(0, 1, NodeParamType::kNodeType), typeValue(DistortionType::Bitcrush));
    instance.settle();
    CHECK(pad.getNodeType(1) == DistortionType::Bitcrush);
}

// X-DI-3, not confirmed by the base check either: only a click in the pad itself marks a node in it.
TEST_CASE("Disrumpo_MorphPadFollowsSelectedNode", "[disrumpo][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    instance.setParameter(makeBandParamId(0, BandParamType::kBandActiveNodes), 1.0);
    const Disrumpo::MorphPad& pad = morphPadOfBand1(instance.open().frame());
    REQUIRE(pad.getSelectedNode() != 1);

    instance.setParameter(makeBandParamId(0, BandParamType::kBandSelectedNode), 1.0 / 3.0);
    instance.settle();
    CHECK(pad.getSelectedNode() == 1);
}

/// The gestures that reach the host. Not the writes: VSTGUI sends two of them for one pick in any menu, because the new
/// value comes back to the control while it is being edited (updateControlValue() in vst3editor.cpp).
struct GestureRecorder final : Krate::TestSupport::CountingComponentHandler {
    std::vector<ParamID> begun;
    Steinberg::tresult PLUGIN_API beginEdit(ParamID id) override {
        begun.push_back(id);
        return CountingComponentHandler::beginEdit(id);
    }
};

// X-DI-4. The sub-controllers of four type pages listen to a menu beside the editor and hand every call on to it, so one
// pick is two gestures. The same as X-IN-3 in Innexus.
TEST_CASE("Disrumpo_ShapeMenuPickIsOneEdit", "[disrumpo][controller][ui][editor-windows]") {
    using Disrumpo::DistortionType;
    struct Menu {
        const char* page;
        DistortionType type;
        BandParamType shape;
    };
    constexpr std::array<Menu, 5> kMenus = {
        {{.page = "Chaos, which has no sub-controller",
          .type = DistortionType::Chaos,
          .shape = BandParamType::kBandDisplayedShape0},
         {.page = "Bitwise", .type = DistortionType::BitwiseMangler, .shape = BandParamType::kBandDisplayedShape0},
         {.page = "Temporal", .type = DistortionType::Temporal, .shape = BandParamType::kBandDisplayedShape0},
         {.page = "Ring Saturation",
          .type = DistortionType::RingSaturation,
          .shape = BandParamType::kBandDisplayedShape5},
         {.page = "Fractal", .type = DistortionType::Fractal, .shape = BandParamType::kBandDisplayedShape0}}};
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    GestureRecorder host;  // outlives the instance
    ProbeInstance instance(session);
    instance.controller().setComponentHandler(&host);
    const VSTGUI::CFrame& window = instance.open().frame();
    for (const Menu& menu : kMenus) {
        INFO("the menu of the page " << menu.page);
        const ParamID id = makeBandParamId(0, menu.shape);
        instance.setParameter(makeBandParamId(0, BandParamType::kBandDisplayedType), typeValue(menu.type));
        instance.settle();
        REQUIRE(instance.controller().getParamNormalized(id) != 1.0);

        host.begun.clear();
        pickEntry(window, id, 1.0);
        instance.settle();
        REQUIRE(instance.controller().getParamNormalized(id) == 1.0);
        CHECK(std::count(host.begun.begin(), host.begun.end(), id) == 1);
    }
}

/// The edits that began at the host and have not ended there.
struct OpenEdits final : Krate::TestSupport::CountingComponentHandler {
    std::multiset<ParamID> open;
    int strayEnds = 0;
    Steinberg::tresult PLUGIN_API beginEdit(ParamID id) override {
        open.insert(id);
        return CountingComponentHandler::beginEdit(id);
    }
    Steinberg::tresult PLUGIN_API endEdit(ParamID id) override {
        if (const auto edit = open.find(id); edit != open.end())
            open.erase(edit);
        else
            ++strayEnds;
        return CountingComponentHandler::endEdit(id);
    }
};

// X-ALL-1. The pad sends its vertical axis and the place of a node by itself, so no control ends those edits.
TEST_CASE("Disrumpo_WindowClosesDuringAPadDrag", "[disrumpo][controller][ui][editor-windows]") {
    struct Drag {
        const char* name;
        float x;
        float y;
        std::multiset<ParamID> edits;
    };
    const ParamID morphX = makeBandParamId(0, BandParamType::kBandMorphX);
    const ParamID morphY = makeBandParamId(0, BandParamType::kBandMorphY);
    const ParamID nodeX = makeNodeParamId(0, 1, NodeParamType::kNodePosX);
    const ParamID nodeY = makeNodeParamId(0, 1, NodeParamType::kNodePosY);
    const std::array<Drag, 2> kDrags = {
        {{.name = "the cursor", .x = 0.3F, .y = 0.6F, .edits = {morphX, morphY}},
         {.name = "node B, in its corner", .x = 1.0F, .y = 0.0F, .edits = {nodeX, nodeY}}}};
    const VSTGUI::MouseEventButtonState left(VSTGUI::MouseButton::Left);
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    for (const Drag& drag : kDrags) {
        INFO("a drag of " << drag.name);
        OpenEdits host;  // outlives the instance
        ProbeInstance instance(session, ProbeTree::Attached);
        instance.controller().setComponentHandler(&host);
        instance.setParameter(makeBandParamId(0, BandParamType::kBandActiveNodes), 1.0);
        instance.setParameter(makeBandParamId(0, BandParamType::kBandMorphMode), 0.5);  // 2D Planar: both axes
        const ProbeWindow& first = instance.open();
        const ProbeWindow& second = instance.open();
        instance.settle();
        for (const ProbeWindow* const window : {&first, &second})  // as in a host, so that the close detaches the views
            REQUIRE(window->frame().attached(&window->frame()));

        Disrumpo::MorphPad& pad = morphPadOfBand1(first.frame());
        float x = 0.0F;
        float y = 0.0F;
        pad.positionToPixel(drag.x, drag.y, x, y);
        VSTGUI::MouseDownEvent down(VSTGUI::CPoint(x, y), left);
        down.clickCount = 1;
        pad.dispatchEvent(down);
        pad.positionToPixel(0.5F, 0.5F, x, y);
        VSTGUI::MouseMoveEvent move(VSTGUI::CPoint(x, y), left);
        pad.dispatchEvent(move);
        REQUIRE(host.open == drag.edits);
        const ParamID vertical = drag.edits.contains(morphY) ? morphY : nodeY;
        const double dragged = instance.controller().getParamNormalized(vertical);

        instance.close(first);
        CAPTURE(host.open);
        CHECK(host.open.empty());
        CHECK(host.strayEnds == 0);
        CHECK(instance.controller().getParamNormalized(vertical) == dragged);
    }
}

}} // namespace KRATE_UNITY_ID
