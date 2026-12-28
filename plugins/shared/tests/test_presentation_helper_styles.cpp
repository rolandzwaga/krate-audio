// ==============================================================================
// Shared presentation helper - the looks of a highlight (Krate Demo Phase 23)
// ==============================================================================
// Spec: specs/krate-demo-phase23/spec.md (FR-001, FR-003, FR-005, FR-007, FR-008)
// Plan: specs/krate-demo-phase23/plan.md (sections 3.1, 3.2, 7.3)
//
// The arithmetic of the looks, their views on their own, and what the provider makes of a request with a style. How a
// look appears in a real editor is judged by the plugins' own cases, over the bodies of
// tests/test_helpers/presentation_highlight_look_probe.h. Every expected number is written down by hand, from FR-001.
// ==============================================================================

#include "presentation_helper_editor.h"

#include "presentation/helper/presentation_highlight_styles.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"

#include "pluginterfaces/base/fplatform.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/coffscreencontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <editor_lifecycle_harness.h>  // ensureVstguiInitialized

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if SMTG_OS_WINDOWS
#include <objbase.h>  // CoInitializeEx: Direct2D offscreen bitmaps are WIC bitmaps, which need COM (a host has it)
#endif

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::Plugins::Presentation;
using namespace SharedPresentationTest;
using namespace std::chrono_literals;
using std::chrono::milliseconds;
using VSTGUI::CRect;

// ==============================================================================
// The table of FR-001
// ==============================================================================

/// The moments at which the values below are written down: before the start, during a movement, and long after it.
constexpr std::array<milliseconds, 6> kTimes{-100ms, 0ms, 150ms, 300ms, 600ms, 5000ms};
using AtTimes = std::array<double, kTimes.size()>;

struct ExpectedLook {
    std::string_view name;
    HighlightLook look;
    double reach = 0.0;  // how far the look ever draws outside the element
    double frameWidth = 0.0;
    milliseconds end{0};  // of its movement; 0 = it never moves
    AtTimes frameOutset{};
    AtTimes haloWidth{};
    AtTimes tint{};
    AtTimes shade{};
};

/// In the order in which the styles are declared.
constexpr std::array<ExpectedLook, 7> kLooks{{
    {.name = "demo_focus", .look = HighlightLook::Frame, .frameWidth = 2.0},  // today's frame, until the user chooses
    {.name = "spotlight",
     .look = HighlightLook::Spotlight,
     .frameWidth = 3.0,
     .end = 300ms,
     .shade = {0.0, 0.0, 0.275, 0.55, 0.55, 0.55}},
    {.name = "glow",
     .look = HighlightLook::Glow,
     .reach = 12.0,
     .frameWidth = 4.0,
     .end = 300ms,
     .haloWidth = {0.0, 0.0, 6.0, 12.0, 12.0, 12.0}},
    {.name = "snap",
     .look = HighlightLook::Snap,
     .reach = 44.0,
     .frameWidth = 4.0,
     .end = 400ms,
     .frameOutset = {40.0, 40.0, 25.0, 10.0, 0.0, 0.0}},
    {.name = "tint",
     .look = HighlightLook::Tint,
     .frameWidth = 4.0,
     .end = 500ms,
     .tint = {0.45, 0.45, 0.375, 0.30, 0.20, 0.20}},
    {.name = "measure_dark", .look = HighlightLook::MeasureDark},  // only the fill, which is no part of a drawing
    {.name = "measure_light", .look = HighlightLook::MeasureLight},
}};

[[nodiscard]] std::vector<std::string> expectedNames() {
    std::vector<std::string> names;
    names.reserve(kLooks.size());
    for (const ExpectedLook& look : kLooks) {
        names.emplace_back(look.name);
    }
    return names;
}

void checkValue(std::string_view name, double actual, double expected) {
    INFO(name);
    CHECK_THAT(actual, Catch::Matchers::WithinAbs(expected, 1e-9));
}

// ==============================================================================
// Elements
// ==============================================================================

constexpr std::string_view kLeft = "left";
constexpr std::string_view kRight = "right";
constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kInDrawer = "drawer.dial";

constexpr std::int32_t kLeftTag = 31;
constexpr std::int32_t kRightTag = 32;
constexpr std::int32_t kInDrawerTag = 33;

[[nodiscard]] constexpr ElementRow controlRow(std::string_view id, std::string_view parent, std::int32_t tag) {
    ElementRow row{};
    row.id = id;
    row.type = ElementType::Control;
    row.parent = parent;
    row.label = "A control";
    row.description = "A control of the made-up editor.";
    row.hasTooltip = true;
    row.key.controlTag = tag;
    return row;
}

[[nodiscard]] constexpr ElementRow drawerRow() {
    ElementRow row{};
    row.id = kDrawer;
    row.type = ElementType::Panel;
    row.label = "A drawer";
    row.description = "A drawer of the made-up editor.";
    row.key.label = "drawer";
    return row;
}

constexpr std::array<ElementRow, 4> kRows{controlRow(kLeft, "", kLeftTag), controlRow(kRight, "", kRightTag),
                                          drawerRow(), controlRow(kInDrawer, kDrawer, kInDrawerTag)};

[[nodiscard]] ElementTable lookTable() {
    ElementTable table;
    table.pluginId = "made_up";
    for (const Capability capability :
         {Capability::PanelExpansion, Capability::Highlighting, Capability::TooltipControl, Capability::StateInspection,
          Capability::StateRestoration, Capability::AsyncCompletion, Capability::EventNotifications}) {
        table.capabilities.addCapability(capability);
    }
    table.maxHighlights = 8;
    table.rows = kRows;
    return table;
}

TEST_CASE("Shared_PresentationHighlightStyles", "[presentation][helper]") {
    SECTION("the seven styles, in their order") {
        std::vector<std::string> names;
        for (const HighlightStyle& style : highlightStyles()) {
            names.emplace_back(style.name);
        }
        CHECK(names == expectedNames());

        const ElementModel model(lookTable());
        CHECK(model.schemaDocument(1).highlightStyles == expectedNames());
        CHECK(model.capabilityDocument().highlightStyles == expectedNames());
    }

    SECTION("a style by its name") {
        for (std::size_t i = 0; i < kLooks.size(); ++i) {
            const ExpectedLook& expected = kLooks.at(i);
            INFO(expected.name);
            const std::optional<std::uint8_t> index = highlightStyleNamed(expected.name);
            CHECK(index == std::optional<std::uint8_t>(static_cast<std::uint8_t>(i)));
            if (index.has_value() && *index < highlightStyles().size()) {
                CHECK(highlightStyles()[*index].look == expected.look);
            }
        }
        for (const std::string_view unknown : {"", "demo", "demo_focus_", "Spotlight", "measure_", "frame"}) {
            INFO("unknown: \"" << unknown << "\"");
            CHECK_FALSE(highlightStyleNamed(unknown).has_value());
        }
    }

    SECTION("what a look draws at each moment") {
        for (const ExpectedLook& expected : kLooks) {
            for (std::size_t i = 0; i < kTimes.size(); ++i) {
                const milliseconds time = kTimes.at(i);
                INFO(expected.name << " at " << time.count() << " ms");
                const HighlightDrawing drawing = highlightDrawingAt(expected.look, time);
                checkValue("the width of the frame", drawing.frameWidth, expected.frameWidth);
                checkValue("the outset of the frame", drawing.frameOutset, expected.frameOutset.at(i));
                checkValue("the width of the halo", drawing.haloWidth, expected.haloWidth.at(i));
                checkValue("the tint", drawing.tint, expected.tint.at(i));
                checkValue("the shade", drawing.shade, expected.shade.at(i));
                CHECK(drawing.moving == (expected.end > 0ms && time < expected.end));
            }
        }
    }

    SECTION("a look stands still from its end on") {
        for (const ExpectedLook& expected : kLooks) {
            INFO(expected.name);
            const HighlightDrawing atEnd = highlightDrawingAt(expected.look, expected.end);
            CHECK_FALSE(atEnd.moving);
            checkValue("the outset of the frame", atEnd.frameOutset, expected.frameOutset.back());
            checkValue("the width of the halo", atEnd.haloWidth, expected.haloWidth.back());
            checkValue("the tint", atEnd.tint, expected.tint.back());
            checkValue("the shade", atEnd.shade, expected.shade.back());
            if (expected.end > 0ms) {
                CHECK(highlightDrawingAt(expected.look, expected.end - 1ns).moving);
            }
        }
    }

    SECTION("how far a look ever draws outside its element") {
        for (const ExpectedLook& expected : kLooks) {
            checkValue(expected.name, highlightReach(expected.look), expected.reach);
        }
    }
}

// ==============================================================================
// The views, each on its own
// ==============================================================================

[[nodiscard]] std::string textOf(const CRect& rect) {
    return "x " + std::to_string(rect.left) + " to " + std::to_string(rect.right) + ", y " + std::to_string(rect.top) +
           " to " + std::to_string(rect.bottom);
}

[[nodiscard]] CRect grownBy(CRect rect, double distance) {
    rect.left -= distance;
    rect.top -= distance;
    rect.right += distance;
    rect.bottom += distance;
    return rect;
}

/// The view has just been made. It asks for a redraw while it moves, once more after `end`, and then no more.
template <typename View>
void checkMovement(View& view, FakeClock& clock, milliseconds end) {
    CHECK(view.refreshMovement());
    CHECK(view.refreshMovement());  // the clock stands still, and the movement has not ended
    clock.advance(end / 2);
    CHECK(view.refreshMovement());
    clock.advance(end - (end / 2) - 1ms);
    CHECK(view.refreshMovement());
    clock.advance(1ms);
    CHECK(view.refreshMovement());  // the picture of the end
    CHECK_FALSE(view.refreshMovement());
    clock.advance(5000ms);
    CHECK_FALSE(view.refreshMovement());
}

/// As above, but the first tick comes long after the end.
template <typename View>
void checkLateTick(View& view, FakeClock& clock) {
    clock.advance(5000ms);
    CHECK(view.refreshMovement());
    CHECK_FALSE(view.refreshMovement());
}

constexpr CRect kShadeFrame{0, 0, 200, 120};
constexpr int kWhite = 255;

struct ShadePicture {
    int width = 0;  // pixels
    int height = 0;
    std::vector<VSTGUI::CColor> pixels;  // row by row from the top left
};

#if SMTG_OS_WINDOWS
/// COM on the main thread, as in a real host. VSTGUI creates its WIC factory once, when it is initialised, and an
/// earlier case of the same process can initialise it, so this runs before main(). Never uninitialised: VSTGUI keeps
/// the factory until the process ends.
const HRESULT kComReady = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
#endif

/// The shade over a white ground.
[[nodiscard]] ShadePicture drawShade(PresentationShadeView& shade, double scale) {
#if SMTG_OS_WINDOWS
    REQUIRE(SUCCEEDED(kComReady));
#endif
    Krate::TestSupport::ensureVstguiInitialized();
    const auto bitmap =
        VSTGUI::renderBitmapOffscreen(kShadeFrame.getSize(), scale, [&shade](VSTGUI::CDrawContext& context) {
            context.setFillColor(VSTGUI::kWhiteCColor);
            context.drawRect(grownBy(kShadeFrame, 10.0), VSTGUI::kDrawFilled);
            context.setClipRect(kShadeFrame);
            shade.drawRect(&context, kShadeFrame);
            context.resetClipRect();
        });
    REQUIRE(bitmap.get() != nullptr);
    const auto access = VSTGUI::owned(VSTGUI::CBitmapPixelAccess::create(bitmap, false));
    REQUIRE(access.get() != nullptr);

    const std::uint32_t width = access->getBitmapWidth();
    const std::uint32_t height = access->getBitmapHeight();
    ShadePicture picture;
    picture.width = static_cast<int>(width);
    picture.height = static_cast<int>(height);
    picture.pixels.reserve(static_cast<std::size_t>(width) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            access->setPosition(x, y);
            VSTGUI::CColor color;
            access->getColor(color);
            picture.pixels.push_back(color);
        }
    }
    return picture;
}

[[nodiscard]] bool isGray(const VSTGUI::CColor& color, double gray) {
    constexpr double kTolerance = 2.0;  // of 255 code values
    return std::abs(color.red - gray) <= kTolerance && std::abs(color.green - gray) <= kTolerance &&
           std::abs(color.blue - gray) <= kTolerance;
}

/// Half-open, as the pixels are.
[[nodiscard]] bool anyHolds(const std::vector<CRect>& rects, double grownDistance, double x, double y) {
    return std::ranges::any_of(rects, [grownDistance, x, y](const CRect& rect) {
        const CRect grown = grownBy(rect, grownDistance);
        return x >= grown.left && x < grown.right && y >= grown.top && y < grown.bottom;
    });
}

/// Every pixel in one of the clear rectangles is white, and every other one is `shaded`. A pixel that two pieces of the
/// shade cover is darker than that, and one in a gap between two pieces is lighter. A pixel closer than `edge` design
/// units to a clear rectangle's edge may be either of the two, and still nothing else.
void checkShade(PresentationShadeView& shade, const std::vector<CRect>& clear, double shaded, double scale = 1.0,
                double edge = 0.0) {
    const ShadePicture picture = drawShade(shade, scale);
    REQUIRE(picture.width == static_cast<int>(kShadeFrame.getWidth() * scale));
    REQUIRE(picture.height == static_cast<int>(kShadeFrame.getHeight() * scale));
    std::size_t wrong = 0;
    std::string firstWrong = "none";
    for (int row = 0; row < picture.height; ++row) {
        for (int column = 0; column < picture.width; ++column) {
            const double x = (column + 0.5) / scale;
            const double y = (row + 0.5) / scale;
            const bool mayBeWhite = anyHolds(clear, edge, x, y);
            const bool mayBeShaded = !anyHolds(clear, -edge, x, y);
            const VSTGUI::CColor& color =
                picture.pixels[(static_cast<std::size_t>(row) * static_cast<std::size_t>(picture.width)) +
                               static_cast<std::size_t>(column)];
            if ((mayBeWhite && isGray(color, kWhite)) || (mayBeShaded && isGray(color, shaded))) {
                continue;
            }
            if (wrong == 0) {
                firstWrong = std::to_string(column) + ", " + std::to_string(row) + " is " + std::to_string(color.red) +
                             " in the red channel";
            }
            ++wrong;
        }
    }
    INFO("the first wrong pixel: " << firstWrong);
    CHECK(wrong == 0);
}

constexpr double kFullShade = kWhite * 0.45;  // darkened by 55 %

struct ClearCase {
    std::string_view name;
    std::vector<CRect> clear;
};

[[nodiscard]] std::vector<ClearCase> clearCases() {
    return {
        {.name = "none", .clear = {}},
        {.name = "one", .clear = {{50, 30, 90, 70}}},
        {.name = "two apart", .clear = {{20, 20, 60, 50}, {120, 60, 170, 100}}},
        {.name = "two in the same rows", .clear = {{20, 40, 60, 80}, {120, 40, 170, 80}}},
        {.name = "two in the same columns", .clear = {{60, 10, 120, 40}, {60, 70, 120, 110}}},
        {.name = "two with a common edge", .clear = {{40, 40, 80, 80}, {80, 40, 120, 80}}},
        {.name = "two with a common corner", .clear = {{40, 20, 80, 60}, {80, 60, 120, 100}}},
        {.name = "two that overlap", .clear = {{40, 30, 100, 70}, {80, 50, 150, 100}}},
        {.name = "two that cross", .clear = {{90, 10, 110, 110}, {20, 50, 180, 70}}},
        {.name = "one inside the other", .clear = {{30, 20, 170, 100}, {80, 50, 110, 70}}},
        {.name = "the inner one first", .clear = {{80, 50, 110, 70}, {30, 20, 170, 100}}},
        {.name = "the same twice", .clear = {{50, 30, 90, 70}, {50, 30, 90, 70}}},
        {.name = "three that overlap in a chain", .clear = {{10, 10, 70, 50}, {50, 30, 120, 80}, {100, 60, 190, 110}}},
        {.name = "in two corners of the frame", .clear = {{0, 0, 50, 40}, {150, 80, 200, 120}}},
        {.name = "at each edge of the frame",
         .clear = {{0, 50, 20, 70}, {180, 50, 200, 70}, {90, 0, 110, 20}, {90, 100, 110, 120}}},
        {.name = "across the frame", .clear = {{0, 50, 200, 70}}},
        {.name = "beyond the frame's edges", .clear = {{-20, 90, 60, 150}, {180, -30, 240, 30}}},
        {.name = "outside the frame", .clear = {{220, 10, 260, 40}, {50, 30, 90, 70}}},
        {.name = "an empty one", .clear = {{60, 60, 60, 60}, {120, 60, 170, 100}}},
        {.name = "the whole frame", .clear = {{0, 0, 200, 120}}},
    };
}

TEST_CASE("Shared_PresentationHighlightViews", "[presentation][helper]") {
    Krate::TestSupport::ensureVstguiInitialized();
    FakeClock clock;
    constexpr CRect kElement{100, 60, 180, 90};
    constexpr CRect kMoved{300, 200, 340, 260};

    SECTION("a highlight covers its element and the look's reach") {
        for (const ExpectedLook& expected : kLooks) {
            INFO(expected.name);
            const auto view = VSTGUI::makeOwned<PresentationHighlightView>(kElement, expected.look, clock.source());
            CHECK(view->look() == expected.look);
            CHECK(textOf(view->elementRect()) == textOf(kElement));
            CHECK(textOf(view->getViewSize()) == textOf(grownBy(kElement, expected.reach)));

            view->setElementRect(kMoved);
            CHECK(textOf(view->elementRect()) == textOf(kMoved));
            CHECK(textOf(view->getViewSize()) == textOf(grownBy(kMoved, expected.reach)));
        }
    }

    SECTION("a measuring view is exactly the element") {
        for (const HighlightLook look : {HighlightLook::MeasureDark, HighlightLook::MeasureLight}) {
            const auto view = VSTGUI::makeOwned<PresentationHighlightView>(kElement, look, clock.source());
            CHECK(textOf(view->getViewSize()) == textOf(kElement));
        }
    }

    SECTION("a highlight asks for redraws while its look moves, and once more") {
        for (const ExpectedLook& expected : kLooks) {
            INFO(expected.name);
            const auto view = VSTGUI::makeOwned<PresentationHighlightView>(kElement, expected.look, clock.source());
            if (expected.end == 0ms) {
                CHECK_FALSE(view->refreshMovement());
                clock.advance(5000ms);
                CHECK_FALSE(view->refreshMovement());
                continue;
            }
            checkMovement(*view, clock, expected.end);
            const auto late = VSTGUI::makeOwned<PresentationHighlightView>(kElement, expected.look, clock.source());
            checkLateTick(*late, clock);
        }
    }

    SECTION("the shade asks for redraws while it comes in, and once more") {
        const auto shade = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
        checkMovement(*shade, clock, 300ms);
        const auto late = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
        checkLateTick(*late, clock);
    }

    SECTION("neither class takes the mouse") {
        for (const ExpectedLook& expected : kLooks) {
            INFO(expected.name);
            const auto view = VSTGUI::makeOwned<PresentationHighlightView>(kElement, expected.look, clock.source());
            CHECK_FALSE(view->getMouseEnabled());
        }
        const auto shade = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
        CHECK_FALSE(shade->getMouseEnabled());
    }

    SECTION("the shade covers all but the clear rectangles, each place once") {
        for (const ClearCase& each : clearCases()) {
            INFO(each.name);
            const auto shade = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
            shade->setClearRects(kShadeFrame, each.clear);
            CHECK(textOf(shade->getViewSize()) == textOf(kShadeFrame));
            clock.advance(300ms);
            checkShade(*shade, each.clear, kFullShade);
        }
    }

    SECTION("the shade has no seam where an edge lies inside a pixel") {
        const std::vector<CRect> clear{{20.3, 10.2, 61.7, 47.9}, {61.7, 30.6, 120.1, 80.4}, {100.5, 70.3, 160.9, 99.7}};
        const auto shade = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
        shade->setClearRects(kShadeFrame, clear);
        clock.advance(300ms);
        for (const double scale : {1.0, 1.25, 2.0}) {
            INFO("scale " << scale);
            checkShade(*shade, clear, kFullShade, scale, 1.0 / scale);
        }
    }

    SECTION("the shade comes in over 300 ms and takes new clear rectangles without a new start") {
        const std::vector<CRect> first{{50, 30, 90, 70}};
        const std::vector<CRect> second{{80, 50, 150, 100}};
        const auto shade = VSTGUI::makeOwned<PresentationShadeView>(kShadeFrame, clock.source());
        shade->setClearRects(kShadeFrame, first);
        checkShade(*shade, first, kWhite);
        clock.advance(150ms);
        checkShade(*shade, first, kWhite * 0.725);  // half of the way
        shade->setClearRects(kShadeFrame, second);
        checkShade(*shade, second, kWhite * 0.725);
        clock.advance(150ms);
        checkShade(*shade, second, kFullShade);
        clock.advance(5000ms);
        checkShade(*shade, second, kFullShade);
    }
}

// ==============================================================================
// A served editor and its provider
// ==============================================================================

constexpr CRect kFrameArea{0, 0, 1000, 700};
constexpr CRect kDrawerCollapsed{980, 0, 1000, 700};
constexpr CRect kDrawerExpanded{700, 0, 1000, 700};

/// MadeUpAdapter with a preset browser, which the case adds to the frame when it wants one.
class AdapterWithBrowser final : public EditorAdapter {
public:
    [[nodiscard]] MadeUpAdapter& madeUp() noexcept { return madeUp_; }
    void setBrowser(VSTGUI::CView& browser) noexcept { browser_ = &browser; }

    // EditorAdapter:
    [[nodiscard]] int selectedSegment(std::string_view group) const override { return madeUp_.selectedSegment(group); }
    void selectSegment(std::string_view group, int segment) override { madeUp_.selectSegment(group, segment); }
    [[nodiscard]] bool panelIsExpanded(std::string_view panel) const override { return madeUp_.panelIsExpanded(panel); }
    void movePanel(std::string_view panel, bool expanded) override { madeUp_.movePanel(panel, expanded); }
    [[nodiscard]] CRect panelArea(std::string_view panel, bool expanded) const override {
        return madeUp_.panelArea(panel, expanded);
    }
    [[nodiscard]] VSTGUI::CView* presetBrowserView() const override { return browser_; }

private:
    MadeUpAdapter madeUp_;
    VSTGUI::CView* browser_ = nullptr;
};

class LookEventLog final : public IPresentationEventSink {
public:
    void onPresentationEvent(const PresentationEvent& event) noexcept override { events.push_back(event); }

    std::vector<PresentationEvent> events;
};

/// Two controls and a drawer with a third one, served from the start.
class StyleSession {
public:
    StyleSession() : model_(lookTable()), provider_(model_, std::this_thread::get_id(), 1, seams_) {
        PresentationUiThreadCheck::setUiThread(std::this_thread::get_id());
        seams_.clock = clock_.source();
        VSTGUI::CViewContainer& root = editor_.addContainer(kFrameArea);
        editor_.addControl({100, 100, 200, 150}, tagged(kLeftTag), &root).setTooltipText("What the left one does.");
        editor_.addControl({300, 100, 400, 150}, tagged(kRightTag), &root).setTooltipText("What the right one does.");
        VSTGUI::CViewContainer& drawer = editor_.addContainer(kDrawerCollapsed, {.label = "drawer"});
        editor_.addControl({100, 300, 200, 350}, tagged(kInDrawerTag), &drawer).setTooltipText("What the third does.");
        adapter_.madeUp().addPanel(std::string(kDrawer), drawer, kDrawerCollapsed, kDrawerExpanded);
        served_ = &facade_.emplace(model_, editor_.frame(), madeUpLook(), adapter_, seams_);
        provider_.setPresentationEventSink(&log_);
        provider_.onEditorOpened(*served_);
    }
    ~StyleSession() {
        if (menuSession_.has_value()) {
            (void)editor_.frame().endModalViewSession(*menuSession_);
        }
        provider_.shutdownProvider();
    }
    StyleSession(const StyleSession&) = delete;
    StyleSession& operator=(const StyleSession&) = delete;
    StyleSession(StyleSession&&) = delete;
    StyleSession& operator=(StyleSession&&) = delete;

    // Each request: sent, one tick, completed. The clock does not move.
    void perform(std::string_view element, ActionType action) { requestAction(element, action, std::nullopt); }
    void highlight(std::string_view element, std::string_view style, std::optional<std::int64_t> durationMs = {}) {
        INFO("style " << style);
        requestAction(element, ActionType::Highlight,
                      HighlightArguments{.style = std::string(style), .durationMs = durationMs});
    }
    void clearAll() {
        log_.events.clear();
        settle(provider_.clearAllHighlights(OperationOptions{}).operationId);
    }
    void resetState() {
        log_.events.clear();
        settle(provider_.resetPresentationState(OperationOptions{}).operationId);
    }

    void advance(milliseconds time) { clock_.advance(time); }
    void tick() { PresentationTestAccess::tickProvider(provider_); }
    /// Whether the next tick asks for a redraw of an overlay.
    [[nodiscard]] bool tickRedraws() {
        const std::uint64_t before = served_->overlayRedraws();
        tick();
        return served_->overlayRedraws() > before;
    }

    /// The elements whose state the last request changed, in the order of its events.
    [[nodiscard]] std::vector<std::string> changedElements() const {
        std::vector<std::string> ids;
        for (const PresentationEvent& event : log_.events) {
            if (event.type == EventType::PresentationStateChanged) {
                ids.push_back(event.elementId.value_or("(no element)"));
            }
        }
        return ids;
    }

    /// "<style>, persistent" or "<style>, timed"; "none" without a highlight.
    [[nodiscard]] std::string reportedHighlight(std::string_view element) {
        StateQuery query;
        query.elementIds = std::vector<std::string>{std::string(element)};
        const StateReport report = provider_.getPresentationState(query).result.value_or(StateReport{});
        REQUIRE(report.state.elements.size() == 1);
        const std::optional<HighlightState>& state = report.state.elements.front().state.highlighted;
        if (!state.has_value()) {
            return "none";
        }
        return state->style + (state->persistent ? ", persistent" : ", timed");
    }

    /// The overlays of one class in the frame, also the hidden ones.
    template <typename Overlay>
    [[nodiscard]] std::vector<Overlay*> overlays() const {
        std::vector<Overlay*> found;
        editor_.frame().forEachChild([&found](VSTGUI::CView* child) {
            if (auto* const overlay = dynamic_cast<Overlay*>(child); overlay != nullptr) {
                found.push_back(overlay);
            }
        });
        return found;
    }
    /// Held, so that the address of a removed one is not used again.
    template <typename Overlay>
    [[nodiscard]] VSTGUI::SharedPointer<Overlay> onlyOverlay() const {
        const std::vector<Overlay*> found = overlays<Overlay>();
        REQUIRE(found.size() == 1);
        return VSTGUI::shared(found.front());
    }
    [[nodiscard]] std::ptrdiff_t drawnShades() const {
        return std::ranges::count_if(overlays<PresentationShadeView>(),
                                     [](const PresentationShadeView* shade) { return shade->isVisible(); });
    }

    /// As the preset browser's first opening does; it stays in the frame, hidden.
    void addBrowser() {
        VSTGUI::CViewContainer& browser = editor_.addContainer({200, 100, 800, 600});
        browser.setVisible(false);
        adapter_.setBrowser(browser);
    }
    /// Stands for a menu's modal view.
    void showMenu() {
        auto* const menu = new VSTGUI::CView(CRect(400, 300, 500, 400));  // the frame takes the reference
        const auto session = editor_.frame().beginModalViewSession(menu);
        if (session) {
            menuSession_ = *session;
            return;
        }
        menu->forget();
        FAIL("the frame refuses a modal session");
    }

    /// What each child of the frame is, from the lowest to the topmost.
    [[nodiscard]] std::vector<std::string> childrenInOrder() const {
        std::vector<std::string> names;
        const VSTGUI::CView* const browser = adapter_.presetBrowserView();
        const VSTGUI::CView* const menu = editor_.frame().getModalView();
        editor_.frame().forEachChild([&names, browser, menu](VSTGUI::CView* child) {
            if (dynamic_cast<PresentationShadeView*>(child) != nullptr) {
                names.emplace_back("shade");
            } else if (dynamic_cast<PresentationHighlightView*>(child) != nullptr) {
                names.emplace_back("highlight");
            } else if (dynamic_cast<PresentationTooltipView*>(child) != nullptr) {
                names.emplace_back("tooltip");
            } else if (child == browser) {
                names.emplace_back("preset browser");
            } else if (child == menu) {
                names.emplace_back("menu");
            } else {
                names.emplace_back("editor");
            }
        });
        return names;
    }

private:
    [[nodiscard]] static ViewMarks tagged(std::int32_t tag) {
        ViewMarks marks;
        marks.tag = tag;
        return marks;
    }

    void requestAction(std::string_view element, ActionType action, std::optional<HighlightArguments> arguments) {
        INFO("element " << element);
        ActionRequest request;
        request.elementId = element;
        request.action = action;
        request.arguments = std::move(arguments);
        log_.events.clear();
        settle(provider_.performPresentationAction(request).operationId);
    }
    void settle(OperationId id) {
        tick();
        const std::optional<OperationRecord> record = provider_.getOperationStatus(id).result;
        REQUIRE(record.has_value());
        const OperationRecord settled = record.value_or(OperationRecord{});
        INFO("reason: " << settled.error.value_or(PresentationError{}).reason.value_or("(none)"));
        REQUIRE(settled.status == OperationStatus::Completed);
        REQUIRE_FALSE(log_.events.empty());
        CHECK(log_.events.back().type == EventType::ActionCompleted);
    }

    FakeClock clock_;
    PresentationTestSeams seams_;
    MadeUpEditor editor_;
    AdapterWithBrowser adapter_;
    ElementModel model_;
    LookEventLog log_;
    std::optional<PresentationEditor> facade_;
    PresentationEditor* served_ = nullptr;  // the one in facade_
    std::optional<VSTGUI::ModalViewSessionID> menuSession_;
    PresentationProvider provider_;
};

using Names = std::vector<std::string>;

TEST_CASE("Shared_PresentationHighlightState", "[presentation][helper]") {
    StyleSession session;

    SECTION("the same style again keeps the movement and changes the mark") {
        session.highlight(kLeft, "spotlight", 60000);
        CHECK(session.reportedHighlight(kLeft) == "spotlight, timed");
        const auto view = session.onlyOverlay<PresentationHighlightView>();
        CHECK(view->look() == HighlightLook::Spotlight);

        session.advance(200ms);
        session.highlight(kLeft, "spotlight");
        CHECK(session.changedElements() == Names{std::string(kLeft)});
        CHECK(session.reportedHighlight(kLeft) == "spotlight, persistent");
        CHECK(session.onlyOverlay<PresentationHighlightView>().get() == view.get());

        session.advance(50ms);  // 250 ms after the first request
        CHECK(session.tickRedraws());
        session.advance(60ms);  // 310 ms: the end is drawn, once
        CHECK(session.tickRedraws());
        CHECK_FALSE(session.tickRedraws());
        session.advance(90ms);  // 400 ms, but only 200 ms after the second request
        CHECK_FALSE(session.tickRedraws());

        session.advance(61000ms);  // the time of the first request is over
        session.tick();
        CHECK(session.reportedHighlight(kLeft) == "spotlight, persistent");

        session.highlight(kLeft, "spotlight", 1000);
        CHECK(session.reportedHighlight(kLeft) == "spotlight, timed");
        CHECK(session.onlyOverlay<PresentationHighlightView>().get() == view.get());
        CHECK_FALSE(session.tickRedraws());
        session.advance(1001ms);
        session.tick();
        CHECK(session.reportedHighlight(kLeft) == "none");
        CHECK(session.overlays<PresentationHighlightView>().empty());
    }

    SECTION("another style replaces the view and starts anew") {
        session.highlight(kLeft, "glow");
        const auto first = session.onlyOverlay<PresentationHighlightView>();
        CHECK(first->look() == HighlightLook::Glow);

        session.advance(200ms);
        session.highlight(kLeft, "tint");
        CHECK(session.changedElements() == Names{std::string(kLeft)});
        CHECK(session.reportedHighlight(kLeft) == "tint, persistent");
        const auto second = session.onlyOverlay<PresentationHighlightView>();
        CHECK(second.get() != first.get());
        CHECK(second->look() == HighlightLook::Tint);
        CHECK(textOf(second->elementRect()) == textOf({100, 100, 200, 150}));

        // `tint` moves for 500 ms. Counted from the first request it would have ended before the first of these.
        session.advance(400ms);
        CHECK(session.tickRedraws());
        session.advance(50ms);
        CHECK(session.tickRedraws());
        session.advance(60ms);  // the end is drawn, once
        CHECK(session.tickRedraws());
        CHECK_FALSE(session.tickRedraws());
    }

    SECTION("the same style and mark is a no-op, and another style is not") {
        for (const ExpectedLook& look : kLooks) {
            INFO(look.name);
            session.highlight(kLeft, look.name);
            CHECK(session.changedElements() == Names{std::string(kLeft)});
            CHECK(session.reportedHighlight(kLeft) == std::string(look.name) + ", persistent");
            session.advance(5000ms);
            session.tick();
            CHECK_FALSE(session.tickRedraws());

            const auto view = session.onlyOverlay<PresentationHighlightView>();
            session.highlight(kLeft, look.name);
            CHECK(session.changedElements().empty());
            CHECK(session.reportedHighlight(kLeft) == std::string(look.name) + ", persistent");
            CHECK(session.onlyOverlay<PresentationHighlightView>().get() == view.get());
            CHECK_FALSE(session.tickRedraws());
        }

        session.perform(kLeft, ActionType::Highlight);  // without a style: demo_focus
        CHECK(session.changedElements() == Names{std::string(kLeft)});
        CHECK(session.reportedHighlight(kLeft) == "demo_focus, persistent");
        session.highlight(kLeft, "demo_focus");
        CHECK(session.changedElements().empty());
    }

    SECTION("each element has a style of its own") {
        session.highlight(kLeft, "snap");
        session.highlight(kRight, "glow", 60000);
        CHECK(session.reportedHighlight(kLeft) == "snap, persistent");
        CHECK(session.reportedHighlight(kRight) == "glow, timed");
        CHECK(session.overlays<PresentationHighlightView>().size() == 2);
        CHECK(session.overlays<PresentationShadeView>().empty());  // only `spotlight` has one
    }

    SECTION("two elements in the look Spotlight have one shade, which goes with the last") {
        session.highlight(kLeft, "spotlight");
        const auto shade = session.onlyOverlay<PresentationShadeView>();
        CHECK(shade->isVisible());
        CHECK(textOf(shade->getViewSize()) == textOf(kFrameArea));

        session.advance(1000ms);
        session.tick();
        session.highlight(kRight, "spotlight");
        CHECK(session.overlays<PresentationHighlightView>().size() == 2);
        CHECK(session.onlyOverlay<PresentationShadeView>().get() == shade.get());  // the second joins the full darkness

        session.perform(kLeft, ActionType::ClearHighlight);
        CHECK(session.onlyOverlay<PresentationShadeView>().get() == shade.get());
        session.perform(kRight, ActionType::ClearHighlight);
        CHECK(session.overlays<PresentationShadeView>().empty());
        CHECK(session.overlays<PresentationHighlightView>().empty());
    }

    SECTION("the shade goes with another style, a clearing and a reset") {
        const auto highlightBoth = [&session] {
            session.highlight(kLeft, "spotlight");
            session.highlight(kRight, "spotlight");
            CHECK(session.drawnShades() == 1);
        };
        highlightBoth();
        session.highlight(kLeft, "glow");
        CHECK(session.drawnShades() == 1);
        session.highlight(kRight, "tint");
        CHECK(session.overlays<PresentationShadeView>().empty());
        CHECK(session.overlays<PresentationHighlightView>().size() == 2);

        highlightBoth();
        session.clearAll();
        CHECK(session.overlays<PresentationShadeView>().empty());
        CHECK(session.overlays<PresentationHighlightView>().empty());

        highlightBoth();
        session.resetState();
        CHECK(session.overlays<PresentationShadeView>().empty());
        CHECK(session.overlays<PresentationHighlightView>().empty());

        session.highlight(kLeft, "spotlight", 1000);
        CHECK(session.drawnShades() == 1);
        session.advance(1001ms);
        session.tick();
        CHECK(session.overlays<PresentationShadeView>().empty());
    }

    SECTION("the shade is there only while one of its elements shows") {
        session.perform(kDrawer, ActionType::Expand);
        session.highlight(kInDrawer, "spotlight");
        CHECK(session.drawnShades() == 1);
        session.perform(kDrawer, ActionType::Collapse);
        CHECK(session.reportedHighlight(kInDrawer) == "spotlight, persistent");  // set, and not drawn
        CHECK(session.drawnShades() == 0);

        session.highlight(kLeft, "spotlight");
        CHECK(session.drawnShades() == 1);
        session.perform(kLeft, ActionType::ClearHighlight);
        CHECK(session.drawnShades() == 0);
        session.perform(kDrawer, ActionType::Expand);
        CHECK(session.drawnShades() == 1);
    }

    SECTION("the order of the frame's children") {
        // The editor's own two children are its surface and its drawer.
        const Names all{"editor", "editor", "shade", "highlight", "highlight", "tooltip", "preset browser", "menu"};
        const auto showTooltip = [&session] {
            session.perform(std::string(kLeft) + ".tooltip", ActionType::ShowTooltip);
        };

        SECTION("the popups first, and the shade last") {
            session.addBrowser();
            session.showMenu();
            showTooltip();
            session.highlight(kRight, "glow");
            session.highlight(kLeft, "spotlight");
            CHECK(session.childrenInOrder() == all);
        }
        SECTION("the popups last, and the shade first") {
            session.highlight(kLeft, "spotlight");
            session.highlight(kRight, "glow");
            showTooltip();
            session.addBrowser();
            session.showMenu();
            CHECK(session.childrenInOrder() == all);

            session.highlight(kLeft, "tint");  // a replaced view goes to the same place
            CHECK(session.childrenInOrder() ==
                  Names{"editor", "editor", "highlight", "highlight", "tooltip", "preset browser", "menu"});
            session.highlight(kRight, "spotlight");
            CHECK(session.childrenInOrder() == all);
        }
        SECTION("a menu without a tooltip and a preset browser") {
            session.showMenu();
            session.highlight(kRight, "glow");
            session.highlight(kLeft, "spotlight");
            CHECK(session.childrenInOrder() == Names{"editor", "editor", "shade", "highlight", "highlight", "menu"});
        }
    }
}

}} // namespace KRATE_UNITY_ID
