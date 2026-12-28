// Krate Demo Phase 23: the looks of a highlight on the real editor (SC-018, SC-020 to SC-022).
//
// What is judged, and every number, stands in test_helpers/presentation_highlight_look_probe.h. Here are the hooks, the
// elements and the clean end. The presentation clock stands still and moves only when a case moves it; the views are
// drawn off screen.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"
#include "seraphis_test_fixture.h"

#include "test_helpers/presentation_highlight_look_probe.h"

#include "controller/controller.h"
#include "presentation/helper/presentation_editor.h"
#include "presentation/helper/presentation_service.h"
#include "presentation/presentation_contract.h"
#include "ui/editor_zoom.h"  // frameDesignRect

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/vstguibase.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace SeraphisTest;
namespace TestSupport = Krate::TestSupport;

using Presentation::ActionType;
using Presentation::OperationStatus;
using Presentation::PresentationTestAccess;
using TestSupport::JudgedLook;
using TestSupport::LookDrawing;

/// The looks to judge: all four of FR-001 until lane S23 has chosen.
constexpr std::array<JudgedLook, 4> kLooks{{{.style = "spotlight", .drawing = LookDrawing::Shade},
                                            {.style = "glow", .drawing = LookDrawing::Halo},
                                            {.style = "snap", .drawing = LookDrawing::ClosingFrame},
                                            {.style = "tint", .drawing = LookDrawing::Tint}}};

// All show in a new editor, where the drawer is collapsed.
constexpr std::string_view kRing = "macros.macro_dream";
constexpr std::string_view kMenu = "header.global_polyphony";
constexpr std::string_view kConstellation = "cloud_view.constellation";  // the whole surface below the header
constexpr std::string_view kBrowser = "header.preset_browser";

/// A control, a popup and a tab. Each has room for the closing frame on two sides or more.
[[nodiscard]] std::vector<std::string> judgedElements() {
    return {std::string(kRing), std::string(kMenu), "page.morph"};
}

// ==============================================================================
// The count of redraws
// ==============================================================================

using ::Seraphis::Controller;
using Presentation::PresentationEditor;
using Presentation::PresentationService;

/// PresentationEditor::overlayRedraws is for tests, but PresentationTestAccess has no function for the served editor.
/// An explicit instantiation may name private members, so this one hands them to the function that it defines.
template <std::unique_ptr<PresentationService> Controller::*Service,
          std::unique_ptr<PresentationEditor> PresentationService::*Editor>
struct ServedEditorAccess {
    friend const PresentationEditor* servedPresentationEditor(const Controller& controller) {
        return ((*(controller.*Service)).*Editor).get();
    }
};
const PresentationEditor* servedPresentationEditor(const Controller& controller);
template struct ServedEditorAccess<&Controller::presentation_, &PresentationService::editor_>;

/// How often the open editor has asked for a redraw of a highlight.
[[nodiscard]] std::uint64_t overlayRedraws(const PresentationSession& session) {
    const PresentationEditor* const editor = servedPresentationEditor(session.controller());
    REQUIRE(editor != nullptr);
    return editor->overlayRedraws();
}

// ==============================================================================
// Requests
// ==============================================================================

/// The clock stands still from here on.
void holdClock(PresentationSession& session) {
    REQUIRE(session.frame() != nullptr);
    session.setClock(std::chrono::steady_clock::now());
    session.drain();
}

[[nodiscard]] OperationStatus statusOf(PresentationSession& session, Presentation::OperationId id) {
    return session.operation(id).result.value_or(Presentation::OperationRecord{}).status;
}

[[nodiscard]] bool hasEnded(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

void requireAccepted(const Presentation::ActionResponse& response) {
    if (response.error.has_value()) {
        INFO("refused: " << Presentation::toWireName(response.error->code) << ", "
                         << response.error->reason.value_or("no reason"));
        REQUIRE_FALSE(response.error.has_value());
    }
}

/// Ticks until the operation has completed. The clock does not move.
void complete(PresentationSession& session, const Presentation::ActionResponse& response) {
    constexpr int kMostTicks = 10;
    requireAccepted(response);
    for (int tick = 0; tick < kMostTicks && !hasEnded(statusOf(session, response.operationId)); ++tick) {
        session.tickNow();  // the cases need hundreds of ticks
    }
    REQUIRE(statusOf(session, response.operationId) == OperationStatus::Completed);
}

/// The same for a view that fades, which VSTGUI does in real time.
void completeWithFade(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(elementId << ", action " << Presentation::toWireName(action));
    const Presentation::ActionResponse response = session.perform(elementId, action);
    requireAccepted(response);
    REQUIRE(pumpUntil([&session, &response] { return hasEnded(statusOf(session, response.operationId)); }));
    REQUIRE(statusOf(session, response.operationId) == OperationStatus::Completed);
}

void highlightWith(PresentationSession& session, std::string_view elementId, std::string_view style) {
    INFO("highlight " << elementId << " with " << style);
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = ActionType::Highlight;
    request.arguments = Presentation::HighlightArguments{.style = std::string(style), .durationMs = std::nullopt};
    complete(session, session.perform(request));
}

// ==============================================================================
// The hooks of the shared bodies
// ==============================================================================

[[nodiscard]] TestSupport::LookPicture pictureOf(RenderedFrame rendered) {
    return {.width = rendered.width, .height = rendered.height, .pixels = std::move(rendered.pixels)};
}

[[nodiscard]] std::optional<std::string> reportedStyle(PresentationSession& session, const std::string& elementId) {
    const Presentation::StateResponse response = session.state(std::vector<std::string>{elementId});
    REQUIRE(response.result.has_value());
    const Presentation::StateReport report = response.result.value_or(Presentation::StateReport{});
    REQUIRE(report.state.elements.size() == 1);
    const std::optional<Presentation::HighlightState>& highlighted = report.state.elements.front().state.highlighted;
    return highlighted.has_value() ? std::optional(highlighted->style) : std::nullopt;
}

/// The session must outlive the hooks.
[[nodiscard]] TestSupport::HighlightLookHooks hooksFor(PresentationSession& session) {
    TestSupport::HighlightLookHooks hooks;
    hooks.render = [&session](double scale) { return pictureOf(renderFrame(session.frame(), scale)); };
    hooks.renderWithPartAgain = [&session](double scale, const VSTGUI::CRect& part) {
        return pictureOf(renderFrame(session.frame(), scale, part));
    };
    hooks.advanceClock = [&session](std::chrono::milliseconds by) { session.advanceClock(by); };
    hooks.tick = [&session] { session.tickNow(); };
    hooks.highlight = [&session](const std::string& elementId, const std::string& style) {
        highlightWith(session, elementId, style);
    };
    hooks.clear = [&session] { complete(session, session.clearAll()); };
    hooks.reportedStyle = [&session](const std::string& elementId) { return reportedStyle(session, elementId); };
    hooks.elementRect = [&session](const std::string& elementId) { return expectedShownPart(session, elementId); };
    hooks.overlayViews = [&session] { return highlightOverlayCount(session.frame()); };
    hooks.overlayRedraws = [&session] { return overlayRedraws(session); };
    hooks.zoom = TestSupport::ZoomHooks{
        .setZoom = [&session](int percent) { session.setZoom(percent); },
        .setContentScale = [&session](double scale) { session.setContentScale(static_cast<float>(scale)); }};
    return hooks;
}

// ==============================================================================
// SC-018, SC-020 and the redraw of a part
// ==============================================================================

TEST_CASE("Seraphis_HighlightLook", "[seraphis][presentation][highlight-look]") {
    PresentationSession session;
    holdClock(session);
    TestSupport::checkHighlightLooks(hooksFor(session), kLooks, judgedElements());
}

TEST_CASE("Seraphis_HighlightMeasureStyles", "[seraphis][presentation][highlight-look]") {
    PresentationSession session;
    holdClock(session);
    TestSupport::checkMeasuringStyles(hooksFor(session), judgedElements());
}

TEST_CASE("Seraphis_HighlightLookPartialRedraw", "[seraphis][presentation][highlight-look]") {
    PresentationSession session;
    holdClock(session);
    TestSupport::checkPartialRedraw(hooksFor(session), kLooks, judgedElements());
}

// ==============================================================================
// SC-021
// ==============================================================================

/// The list of the open menu without its border, in design coordinates. The modal view covers the whole frame and holds
/// the bordered list (genericoptionmenu.cpp).
[[nodiscard]] VSTGUI::CRect openMenuRect(const VSTGUI::CFrame& frame) {
    constexpr double kBorder = 2.0;
    const VSTGUI::CView* const modal = frame.getModalView();
    REQUIRE(modal != nullptr);
    const VSTGUI::CViewContainer* const outer = modal->asViewContainer();
    REQUIRE(outer != nullptr);
    REQUIRE(outer->getNbViews() == 1);
    const VSTGUI::CView* const list = outer->getView(0);
    REQUIRE(list != nullptr);
    REQUIRE(list->getAlphaValue() == 1.0F);  // it has faded in
    VSTGUI::CRect rect = list->getViewSize();
    rect.offset(modal->getViewSize().getTopLeft());
    rect.inset(kBorder, kBorder);
    return rect;
}

/// The menu and the tooltip lie across the upper edge of the constellation. The preset browser covers the ring but for
/// a strip on its left.
[[nodiscard]] std::vector<TestSupport::CoveringView> coveringViews(PresentationSession& session) {
    const std::string tooltipId = std::string(kMenu) + ".tooltip";

    TestSupport::CoveringView menu;
    menu.name = "an open menu";
    menu.elementBelow = kConstellation;
    menu.show = [&session] { completeWithFade(session, kMenu, ActionType::Open); };
    menu.hide = [&session] {
        completeWithFade(session, kMenu, ActionType::Close);
        REQUIRE(session.frame()->getModalView() == nullptr);
    };
    menu.rect = [&session] { return openMenuRect(*session.frame()); };

    TestSupport::CoveringView tooltip;
    tooltip.name = "a tooltip";
    tooltip.elementBelow = kConstellation;
    tooltip.show = [&session, tooltipId] { completeWithFade(session, tooltipId, ActionType::ShowTooltip); };
    tooltip.hide = [&session, tooltipId] { completeWithFade(session, tooltipId, ActionType::HideTooltip); };
    tooltip.rect = [&session] {
        const Presentation::PresentationTooltipView* const view = tooltipView(session.frame());
        REQUIRE(view != nullptr);
        return view->getViewSize();
    };

    TestSupport::CoveringView browser;
    browser.name = "the preset browser";
    browser.elementBelow = kRing;
    browser.show = [&session] { completeWithFade(session, kBrowser, ActionType::Open); };
    browser.hide = [&session] { completeWithFade(session, kBrowser, ActionType::Close); };
    browser.rect = [&session] {
        constexpr double kMargin = 40.0;  // around it the browser only dims (preset_browser_view.cpp)
        VSTGUI::CRect panel = Krate::Plugins::frameDesignRect(*session.frame());
        panel.inset(kMargin, kMargin);
        return panel;
    };
    return {menu, tooltip, browser};
}

TEST_CASE("Seraphis_HighlightLookSeveral", "[seraphis][presentation][highlight-look]") {
    PresentationSession session;
    holdClock(session);
    const TestSupport::HighlightLookHooks hooks = hooksFor(session);
    // The two sliders lie 8 units apart, so that a halo reaches over the other one's frame.
    TestSupport::checkHighlightPairs(hooks, kLooks,
                                     {.sideBySide = {"cloud_view.blend", "cloud_view.tilt"},
                                      .nested = {std::string(kConstellation), std::string(kRing)}});
    TestSupport::checkChangedStyles(hooks, kLooks, std::string(kRing));
    TestSupport::checkCoveringViews(hooks, kLooks, coveringViews(session));
}

// ==============================================================================
// SC-022
// ==============================================================================

[[nodiscard]] std::vector<double> allParameterValues(const PresentationSession& session) {
    Controller& controller = session.controller();
    std::vector<double> values;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        values.push_back(controller.getParamNormalized(info.id));
    }
    return values;
}

[[nodiscard]] std::vector<char> componentStateBytes(ProcessorFixture& fixture) {
    Steinberg::MemoryStream stream;
    REQUIRE(fixture.proc->getState(&stream) == Steinberg::kResultOk);
    std::vector<char> bytes(stream.getData(), stream.getData() + stream.getSize());
    REQUIRE_FALSE(bytes.empty());
    return bytes;
}

/// Gives the processor and the controller one state away from the defaults, so that a reset of parameters would show.
void moveParametersOffDefaults(PresentationSession& session, ProcessorFixture& fixture) {
    constexpr Steinberg::int32 kBlock = 512;
    const std::vector<double> defaults = allParameterValues(session);
    Controller& controller = session.controller();
    REQUIRE(fixture.prepare(48000.0, kBlock) == Steinberg::kResultOk);
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        fixture.setParam(info.id, info.defaultNormalizedValue < 0.5 ? 0.75 : 0.25);
    }
    REQUIRE(fixture.processBlock(kBlock) == Steinberg::kResultOk);

    std::vector<char> bytes = componentStateBytes(fixture);
    Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    REQUIRE(controller.setComponentState(&stream) == Steinberg::kResultOk);
    REQUIRE((allParameterValues(session) != defaults));
}

/// The views in the frame that draw a highlight or its darkness, kept alive.
[[nodiscard]] std::vector<VSTGUI::SharedPointer<VSTGUI::CView>> highlightOverlays(const VSTGUI::CFrame& frame) {
    std::vector<VSTGUI::SharedPointer<VSTGUI::CView>> overlays;
    frame.forEachChild([&overlays](VSTGUI::CView* child) {
        if (isHighlightOverlay(*child)) {
            overlays.push_back(VSTGUI::shared(child));
        }
    });
    return overlays;
}

/// Highlights the ring and goes to 100 ms, where every look still moves.
void highlightUntilMoving(PresentationSession& session, const JudgedLook& look) {
    constexpr std::chrono::milliseconds kInTheMovement{100};
    highlightWith(session, kRing, look.style);
    const std::uint64_t redraws = overlayRedraws(session);
    session.advanceClock(kInTheMovement);
    session.tickNow();
    REQUIRE(overlayRedraws(session) > redraws);  // it does move
    REQUIRE(highlightOverlayCount(session.frame()) == (look.drawing == LookDrawing::Shade ? 2U : 1U));
}

/// Nothing is left that the movement could go on with: ten ticks through the rest of its time ask for no redraw.
void checkNothingLeft(PresentationSession& session) {
    constexpr int kTicks = 10;
    constexpr std::chrono::milliseconds kStep{20};
    CHECK(highlightOverlayCount(session.frame()) == 0);
    const std::uint64_t redraws = overlayRedraws(session);
    for (int tick = 0; tick < kTicks; ++tick) {
        session.advanceClock(kStep);
        session.tickNow();
    }
    CHECK(overlayRedraws(session) == redraws);
    CHECK(highlightOverlayCount(session.frame()) == 0);
}

TEST_CASE("Seraphis_HighlightLookCleanEnd", "[seraphis][presentation][highlight-look][lifecycle]") {
    constexpr std::chrono::milliseconds kSeveralTicks{200};  // of the real timer
    PresentationSession session;
    ProcessorFixture fixture;
    moveParametersOffDefaults(session, fixture);
    holdClock(session);
    session.clearEdits();
    const std::vector<double> valuesBefore = allParameterValues(session);
    const std::vector<char> stateBefore = componentStateBytes(fixture);

    for (const JudgedLook& look : kLooks) {
        INFO(look.style);
        {
            INFO("cleared in the movement");
            highlightUntilMoving(session, look);
            complete(session, session.clearAll());
            checkNothingLeft(session);
        }
        {
            INFO("reset in the movement");
            highlightUntilMoving(session, look);
            complete(session, session.reset());
            checkNothingLeft(session);
        }
        {
            INFO("closed in the movement");
            highlightUntilMoving(session, look);
            const std::vector<VSTGUI::SharedPointer<VSTGUI::CView>> overlays = highlightOverlays(*session.frame());
            REQUIRE_FALSE(overlays.empty());
            session.closeEditor();
            for (const VSTGUI::SharedPointer<VSTGUI::CView>& overlay : overlays) {
                CHECK_FALSE(overlay->isAttached());
                CHECK(overlay->getNbReference() == 1);  // this case's own
            }
            const std::uint64_t ticks = PresentationTestAccess::tickCount(session.controller());
            CHECK_FALSE(pumpUntil(
                [&session, ticks] { return PresentationTestAccess::tickCount(session.controller()) != ticks; },
                kSeveralTicks));
        }
        const bool reopened = session.openEditor();
        REQUIRE(reopened);
        session.drain();
        checkNothingLeft(session);
    }

    CHECK((allParameterValues(session) == valuesBefore));
    CHECK((componentStateBytes(fixture) == stateBefore));
    CHECK(session.edits().empty());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
