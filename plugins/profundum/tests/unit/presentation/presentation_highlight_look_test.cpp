// Krate Demo Phase 23: the looks of a highlight on the real editor (SC-018, SC-020 to SC-022, plan section 7.2).
//
// The judging and every number are in the shared probe (tests/test_helpers/presentation_highlight_look_probe.h). This
// file says which elements, menus and tooltips of Profundum it judges. It holds what only a plugin can check: the order
// of the frame's children, and that nothing is left after a highlight ends or the editor closes.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "profundum_test_fixture.h"
#include "ui_tree_helpers.h"

#include "test_helpers/presentation_highlight_look_probe.h"

#include "controller/controller.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/iviewlistener.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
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

using namespace ProfundumPluginTest;

using Krate::TestSupport::CoveringView;
using Krate::TestSupport::HighlightLookHooks;
using Krate::TestSupport::JudgedLook;
using Krate::TestSupport::LookDrawing;
using Krate::TestSupport::LookPicture;
using Presentation::ActionType;
using std::chrono::milliseconds;

/// All four looks, until the user has chosen one (lane S23).
constexpr std::array<JudgedLook, 4> kLooks{{
    {.style = "spotlight", .drawing = LookDrawing::Shade},
    {.style = "glow", .drawing = LookDrawing::Halo},
    {.style = "snap", .drawing = LookDrawing::ClosingFrame},
    {.style = "tint", .drawing = LookDrawing::Tint},
}};

// All on the MAIN page, where a new editor opens.
constexpr std::string_view kKnob = "the_mass.core_depth";
constexpr std::string_view kNextKnob = "the_mass.core_body";
constexpr std::string_view kDisplay = "the_mass.harmonic_display";
constexpr std::string_view kMenu = "the_anchor.anchor_waveform";
constexpr std::string_view kMenuSection = "section.the_anchor";  // around kMenu
constexpr std::string_view kBelowMenuList = "the_anchor.morph_anchor_mode";
constexpr std::string_view kSliderTooltip = "bass_morph.macro_morph_position.tooltip";
constexpr std::string_view kBelowTooltip = "bass_morph.compare";

constexpr milliseconds kWhileMoving{100};  // SC-022
constexpr int kFurtherTicks = 10;          // SC-022
constexpr milliseconds kSeveralTicks{50};  // the presentation timer runs every 10 ms

/// A control, a popup and a region.
[[nodiscard]] std::vector<std::string> judgedElements() {
    return {std::string(kKnob), std::string(kMenu), std::string(kDisplay)};
}

// ==============================================================================
// Requests
// ==============================================================================

[[nodiscard]] bool isCompleted(PresentationSession& session, Presentation::OperationId id) {
    return session.operation(id).result.value_or(Presentation::OperationRecord{}).status ==
           Presentation::OperationStatus::Completed;
}

/// For an operation that needs no real time: the presentation clock stands still.
void completeByTicks(PresentationSession& session, const Presentation::ActionResponse& response) {
    INFO("refused with " << (response.error.has_value() ? Presentation::toWireName(response.error->code) : "nothing"));
    REQUIRE_FALSE(response.error.has_value());
    for (int tick = 0; tick < kFurtherTicks && !isCompleted(session, response.operationId); ++tick) {
        session.tickNow();
    }
    REQUIRE(isCompleted(session, response.operationId));
}

/// For one that waits for VSTGUI's own animation, as a menu does.
void completeInTime(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(elementId << ", action " << Presentation::toWireName(action));
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(pumpUntil([&session, &response] { return isCompleted(session, response.operationId); }));
}

[[nodiscard]] Presentation::ActionRequest highlightRequest(const std::string& elementId, const std::string& style) {
    Presentation::ActionRequest request;
    request.elementId = elementId;
    request.action = ActionType::Highlight;
    request.arguments = Presentation::HighlightArguments{.style = style, .durationMs = std::nullopt};
    return request;
}

[[nodiscard]] std::optional<std::string> reportedStyle(PresentationSession& session, const std::string& elementId) {
    const Presentation::StateResponse response = session.state(std::vector<std::string>{elementId});
    REQUIRE(response.result.has_value());
    const Presentation::StateReport report = response.result.value_or(Presentation::StateReport{});
    REQUIRE(report.state.elements.size() == 1);
    const std::optional<Presentation::HighlightState>& highlighted = report.state.elements.front().state.highlighted;
    return highlighted.has_value() ? std::optional<std::string>(highlighted->style) : std::nullopt;
}

// ==============================================================================
// The probe's hooks
// ==============================================================================

[[nodiscard]] LookPicture pictureOf(RenderedFrame rendered) {
    return {.width = rendered.width, .height = rendered.height, .pixels = std::move(rendered.pixels)};
}

/// For the session's open editor. From here on only the hook moves the presentation clock. The session must outlive
/// the hooks.
[[nodiscard]] HighlightLookHooks hooksOf(PresentationSession& session) {
    session.setClock(std::chrono::steady_clock::now());
    session.tickNow();

    HighlightLookHooks hooks;
    hooks.render = [&session](double scale) { return pictureOf(renderFrame(session.frame(), scale)); };
    hooks.renderWithPartAgain = [&session](double scale, const VSTGUI::CRect& part) {
        return pictureOf(renderFrame(session.frame(), scale, part));
    };
    hooks.advanceClock = [&session](milliseconds by) { session.advanceClock(by); };
    hooks.tick = [&session] { session.tickNow(); };
    hooks.highlight = [&session](const std::string& elementId, const std::string& style) {
        INFO("highlight " << elementId << " with the style " << style);
        completeByTicks(session, session.perform(highlightRequest(elementId, style)));
    };
    hooks.clear = [&session] { completeByTicks(session, session.clearAll()); };
    hooks.reportedStyle = [&session](const std::string& elementId) { return reportedStyle(session, elementId); };
    hooks.elementRect = [&session](const std::string& elementId) { return expectedRect(session, elementId); };
    hooks.overlayViews = [&session] { return highlightAndShadeViews(session.frame()).size(); };
    hooks.overlayRedraws = [&session] { return overlayRedraws(session); };
    hooks.zoom = Krate::TestSupport::ZoomHooks{
        .setZoom = [&session](int percent) { session.setZoom(percent); },
        .setContentScale = [&session](double scale) { session.setContentScale(static_cast<float>(scale)); }};
    return hooks;
}

// ==============================================================================
// What stays above every highlight (SC-021)
// ==============================================================================

/// The list of the open menu, without its outermost unit.
[[nodiscard]] VSTGUI::CRect menuListRect(const VSTGUI::CFrame* frame) {
    VSTGUI::CView* const modal = frame->getModalView();
    REQUIRE(modal != nullptr);
    const std::vector<VSTGUI::CDataBrowser*> lists = collectViewsOfType<VSTGUI::CDataBrowser>(modal->asViewContainer());
    REQUIRE(lists.size() == 1);
    VSTGUI::CRect rect = lists.front()->getViewSize();
    for (const VSTGUI::CView* view = lists.front()->getParentView(); view != nullptr && view != frame;
         view = view->getParentView()) {
        rect.offset(view->getViewSize().getTopLeft());
    }
    rect.inset(1.0, 1.0);
    return rect;
}

/// The tooltip's box without its frame.
[[nodiscard]] VSTGUI::CRect tooltipRect(VSTGUI::CFrame* frame) {
    const Presentation::PresentationTooltipView* const tooltip = tooltipView(frame);
    REQUIRE(tooltip != nullptr);
    VSTGUI::CRect rect = tooltip->getViewSize();
    rect.inset(2.0, 2.0);
    return rect;
}

[[nodiscard]] std::vector<CoveringView> coveringViews(PresentationSession& session) {
    return {{.name = "an open menu",
             .elementBelow = std::string(kBelowMenuList),
             .show = [&session] { completeInTime(session, kMenu, ActionType::Open); },
             .hide = [&session] { completeInTime(session, kMenu, ActionType::Close); },
             .rect = [&session] { return menuListRect(session.frame()); }},
            {.name = "a tooltip",
             .elementBelow = std::string(kBelowTooltip),
             .show = [&session] { completeInTime(session, kSliderTooltip, ActionType::ShowTooltip); },
             .hide = [&session] { completeInTime(session, kSliderTooltip, ActionType::HideTooltip); },
             .rect = [&session] { return tooltipRect(session.frame()); }}};
}

/// The places among the frame's children of all views of one class. A higher one is drawn later, so above.
template <class T>
[[nodiscard]] std::vector<std::uint32_t> placesOf(const VSTGUI::CFrame& frame) {
    std::vector<std::uint32_t> places;
    for (std::uint32_t i = 0; i < frame.getNbViews(); ++i) {
        if (dynamic_cast<const T*>(frame.getView(i)) != nullptr) {
            places.push_back(i);
        }
    }
    return places;
}

/// Two highlights of the look `spotlight` share one darkness: the editor, the darkness, the highlights, the tooltip.
void checkOneShade(PresentationSession& session, const HighlightLookHooks& hooks) {
    hooks.highlight(std::string(kKnob), "spotlight");
    completeInTime(session, kSliderTooltip, ActionType::ShowTooltip);
    hooks.highlight(std::string(kNextKnob), "spotlight");

    const VSTGUI::CFrame& frame = *session.frame();
    const std::vector<std::uint32_t> shades = placesOf<Presentation::PresentationShadeView>(frame);
    const std::vector<std::uint32_t> highlights = placesOf<Presentation::PresentationHighlightView>(frame);
    const std::vector<std::uint32_t> tooltips = placesOf<Presentation::PresentationTooltipView>(frame);
    REQUIRE(shades.size() == 1);
    REQUIRE(highlights.size() == 2);
    REQUIRE(tooltips.size() == 1);
    CHECK(shades.front() > 0);  // the editor itself is the first child
    CHECK(shades.front() < highlights.front());
    CHECK(highlights.back() < tooltips.front());

    hooks.clear();
    CHECK(hooks.overlayViews() == 0);
    completeInTime(session, kSliderTooltip, ActionType::HideTooltip);
}

// ==============================================================================
// A clean end (SC-022)
// ==============================================================================

/// A highlight that is 100 ms into its movement.
void startMoving(const HighlightLookHooks& hooks, std::string_view style) {
    hooks.highlight(std::string(kKnob), std::string(style));
    const std::uint64_t redraws = hooks.overlayRedraws();
    hooks.advanceClock(kWhileMoving);
    hooks.tick();
    REQUIRE(hooks.overlayRedraws() > redraws);  // else it does not move, and its end shows nothing
    REQUIRE(hooks.overlayViews() > 0);
}

/// Nothing is left, and nothing asks for a redraw, although the time goes on.
void checkNothingLeft(const HighlightLookHooks& hooks) {
    CHECK(hooks.overlayViews() == 0);
    const std::uint64_t redraws = hooks.overlayRedraws();
    for (int tick = 0; tick < kFurtherTicks; ++tick) {
        hooks.advanceClock(kWhileMoving);
        hooks.tick();
    }
    CHECK(hooks.overlayRedraws() == redraws);
    CHECK(hooks.overlayViews() == 0);
}

/// Knows which of the views that it was given still live.
class LivingViews final : public VSTGUI::ViewListenerAdapter {
public:
    explicit LivingViews(std::vector<VSTGUI::CView*> views) : views_(std::move(views)) {
        for (VSTGUI::CView* const view : views_) {
            view->registerViewListener(this);
        }
    }
    ~LivingViews() noexcept override {
        for (VSTGUI::CView* const view : views_) {
            view->unregisterViewListener(this);
        }
    }
    LivingViews(const LivingViews&) = delete;
    LivingViews& operator=(const LivingViews&) = delete;
    LivingViews(LivingViews&&) = delete;
    LivingViews& operator=(LivingViews&&) = delete;

    [[nodiscard]] std::size_t count() const { return views_.size(); }

private:
    void viewWillDelete(VSTGUI::CView* view) override {
        view->unregisterViewListener(this);
        std::erase(views_, view);
    }

    std::vector<VSTGUI::CView*> views_;
};

/// The editor closes 100 ms into a movement: no view and no tick is left.
void checkCloseWhileMoving(PresentationSession& session, const HighlightLookHooks& hooks, std::string_view style) {
    startMoving(hooks, style);
    LivingViews living(highlightAndShadeViews(session.frame()));
    REQUIRE(living.count() > 0);
    session.closeEditor();
    CHECK(living.count() == 0);

    const std::uint64_t ticks = Presentation::PresentationTestAccess::tickCount(session.controller());
    CHECK_FALSE(pumpUntil([] { return false; }, kSeveralTicks));
    CHECK(Presentation::PresentationTestAccess::tickCount(session.controller()) == ticks);
}

using ParameterValues = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;

[[nodiscard]] ParameterValues parameterValues(::Profundum::Controller& controller) {
    ParameterValues values;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        values.emplace_back(info.id, controller.getParamNormalized(info.id));
    }
    REQUIRE_FALSE(values.empty());
    return values;
}

// ==============================================================================
// The cases
// ==============================================================================

TEST_CASE("Profundum_HighlightLook", "[profundum][presentation][highlight-look]") {
    PresentationSession session;
    Krate::TestSupport::checkHighlightLooks(hooksOf(session), kLooks, judgedElements());
}

TEST_CASE("Profundum_HighlightMeasureStyles", "[profundum][presentation][highlight-look]") {
    PresentationSession session;
    Krate::TestSupport::checkMeasuringStyles(hooksOf(session), judgedElements());
}

TEST_CASE("Profundum_HighlightLookSeveral", "[profundum][presentation][highlight-look]") {
    PresentationSession session;
    const HighlightLookHooks hooks = hooksOf(session);

    SECTION("two highlights at once") {
        Krate::TestSupport::checkHighlightPairs(hooks, kLooks,
                                                {.sideBySide = {std::string(kKnob), std::string(kNextKnob)},
                                                 .nested = {std::string(kMenuSection), std::string(kMenu)}});
    }
    SECTION("one darkness, in its place") { checkOneShade(session, hooks); }
    SECTION("another style on a highlighted element") {
        Krate::TestSupport::checkChangedStyles(hooks, kLooks, std::string(kKnob));
    }
    SECTION("an open menu and a tooltip stay above") {
        Krate::TestSupport::checkCoveringViews(hooks, kLooks, coveringViews(session));
    }
}

TEST_CASE("Profundum_HighlightLookPartialRedraw", "[profundum][presentation][highlight-look]") {
    PresentationSession session;
    Krate::TestSupport::checkPartialRedraw(hooksOf(session), kLooks, judgedElements());
}

TEST_CASE("Profundum_HighlightLookCleanEnd", "[profundum][presentation][highlight-look][lifecycle]") {
    PresentationSession session;
    const HighlightLookHooks hooks = hooksOf(session);
    ProcessorFixture processor;
    REQUIRE(processor.prepare() == Steinberg::kResultOk);
    const StateBytes stateBefore = writeV2Stream(*processor.proc);
    const ParameterValues parametersBefore = parameterValues(session.controller());

    for (const JudgedLook& look : kLooks) {
        INFO(look.style);
        {
            INFO("clear all highlights");
            startMoving(hooks, look.style);
            hooks.clear();
            checkNothingLeft(hooks);
        }
        {
            INFO("reset");
            startMoving(hooks, look.style);
            completeByTicks(session, session.reset());
            checkNothingLeft(hooks);
        }
        {
            INFO("close the editor");
            checkCloseWhileMoving(session, hooks, look.style);
            REQUIRE(session.openEditor());
            session.tickNow();
            CHECK(hooks.overlayViews() == 0);
        }
    }

    // The processor gets what the host got, as from a real host, so an edit by a highlight would change its state.
    for (const HostEdit& edit : session.edits()) {
        if (edit.call == HostEdit::Call::Perform) {
            REQUIRE(processor.setParam(edit.id, edit.value) == Steinberg::kResultOk);
        }
    }
    CHECK(session.edits().empty());
    CHECK((writeV2Stream(*processor.proc) == stateBefore));
    CHECK((parameterValues(session.controller()) == parametersBefore));
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
