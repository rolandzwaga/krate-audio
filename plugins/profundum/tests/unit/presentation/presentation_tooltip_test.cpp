// Krate Demo Phase 11: tooltips and the look of menus and tooltips of the Presentation API
// (SC-011, SC-041).
//
// Every tooltip is shown through the real transport and compared with the live views. A sweep keeps each tooltip shown
// while the zoom or the content scale changes, so "follows without a new request" is what is measured. A sweep waits
// for several hundred ticks of the 10 ms timer, so it is split by content scale and into two halves of the elements.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_window.h"

#include "ui_tree_helpers.h"

#include "controller/presentation_schema.h"
#include "presentation/helper/presentation_menus.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"
#include "ui/editor_zoom.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cstring.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/platform/common/genericoptionmenu.h"
#include "vstgui/lib/platform/iplatformfont.h"
#include "vstgui/uidescription/uidescription.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace ProfundumPluginTest;

namespace {

using Presentation::ActionType;
using Presentation::PresentationHighlightView;
using Presentation::PresentationTooltipView;

constexpr std::size_t kNumTooltips = 128;
constexpr double kTolerance = 0.01;   // SC-011, design units
constexpr double kRounding = 1e-6;    // what the frame's inverse transform may leave
constexpr double kMaxWidth = 320.0;   // FR-030, design units
constexpr double kGap = 2.0;          // plan section 3.10
constexpr int kColorTolerance = 8;    // SC-041, of 255

constexpr std::string_view kControl = "the_mass.core_depth";
constexpr std::string_view kControlTooltip = "the_mass.core_depth.tooltip";
constexpr std::string_view kMenu = "the_anchor.anchor_waveform";
constexpr std::string_view kBrowser = "header.preset_browser";

/// Every page, in an order in which each `select` is allowed (FR-020).
constexpr std::array<std::string_view, 5> kPages{"page.main", "page.advanced", "page.sections", "page.modulation",
                                                 "page.settings"};

// ==============================================================================
// Requests
// ==============================================================================

[[nodiscard]] bool completed(PresentationSession& session, Presentation::OperationId id) {
    return session.operation(id).result.value_or(Presentation::OperationRecord{}).status ==
           Presentation::OperationStatus::Completed;
}

/// One request that ends in the next tick: accepted, one drain, completed.
void act(PresentationSession& session, std::string_view elementId, ActionType action) {
    CAPTURE(elementId, Presentation::toWireName(action));
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    session.drain();
    REQUIRE(completed(session, response.operationId));
}

/// Opens an option menu and waits until it is fully drawn.
void openMenu(PresentationSession& session, std::string_view elementId) {
    CAPTURE(elementId);
    const Presentation::ActionResponse response = session.perform(elementId, ActionType::Open);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(pumpUntil([&session, &response] { return completed(session, response.operationId); }));
    REQUIRE(session.frame()->getModalView() != nullptr);
}

/// The elements whose reported state says `tooltipVisible`.
[[nodiscard]] std::vector<std::string> reportedTooltips(PresentationSession& session) {
    const Presentation::StateResponse response = session.state();
    REQUIRE(response.result.has_value());
    const Presentation::StateReport report = response.result.value_or(Presentation::StateReport{});
    std::vector<std::string> shown;
    for (const auto& entry : report.state.elements) {
        if (entry.state.tooltipVisible.value_or(false)) {
            shown.push_back(entry.elementId);
        }
    }
    return shown;
}

struct TooltipElement {
    std::string id;
    std::string parent;
};

/// The tooltips of the schema, in schema order. REQUIREs all 128.
[[nodiscard]] std::vector<TooltipElement> tooltipElements(PresentationSession& session) {
    const Presentation::SchemaResponse response = session.schema();
    REQUIRE(response.result.has_value());
    const Presentation::PresentationSchema schema = response.result.value_or(Presentation::PresentationSchema{});
    std::vector<TooltipElement> tooltips;
    for (const auto& element : schema.elements) {
        if (element.type == Presentation::ElementType::Tooltip) {
            tooltips.push_back({.id = element.elementId, .parent = element.parent.value_or("")});
        }
    }
    REQUIRE(tooltips.size() == kNumTooltips);
    return tooltips;
}

// ==============================================================================
// Views
// ==============================================================================

[[nodiscard]] bool visibleWithAncestors(const VSTGUI::CView* view) {
    for (; view != nullptr; view = view->getParentView()) {
        if (!view->isVisible()) {
            return false;
        }
    }
    return true;
}

/// The view's VSTGUI tooltip attribute, "" when it has none.
[[nodiscard]] std::string tooltipAttribute(const VSTGUI::CView* view) {
    std::uint32_t size = 0;
    if (!view->getAttributeSize(VSTGUI::kCViewTooltipAttribute, size) || size == 0) {
        return {};
    }
    std::vector<char> buffer(static_cast<std::size_t>(size) + 1, '\0');
    std::uint32_t written = 0;
    if (!view->getAttribute(VSTGUI::kCViewTooltipAttribute, size, buffer.data(), written)) {
        return {};
    }
    return {buffer.data()};
}

/// `text` with every run of white space as one space: wrapping may break a line there and nowhere else.
[[nodiscard]] std::string collapsed(std::string_view text) {
    std::string result;
    bool gap = false;
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            gap = !result.empty();
            continue;
        }
        if (gap) {
            result += ' ';
            gap = false;
        }
        result += c;
    }
    return result;
}

[[nodiscard]] std::string joined(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line;
        text += ' ';
    }
    return collapsed(text);
}

/// The drawn width of one line.
[[nodiscard]] double textWidth(const VSTGUI::CFontDesc* font, const std::string& text) {
    REQUIRE(font != nullptr);
    const VSTGUI::IFontPainter* painter = font->getFontPainter();
    REQUIRE(painter != nullptr);
    return painter->getStringWidth(nullptr, VSTGUI::UTF8String(text).getPlatformString(), true);
}

/// The place of a direct child of the frame in the drawing order; a higher one is drawn later, so above.
[[nodiscard]] int childIndex(const VSTGUI::CFrame* frame, const VSTGUI::CView* view) {
    int found = -1;
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        if (frame->getView(i) == view) {
            found = static_cast<int>(i);
        }
    }
    REQUIRE(found >= 0);
    return found;
}

[[nodiscard]] std::vector<const VSTGUI::CView*> highlightViews(const VSTGUI::CFrame* frame) {
    std::vector<const VSTGUI::CView*> found;
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        const VSTGUI::CView* view = frame->getView(i);
        if (dynamic_cast<const PresentationHighlightView*>(view) != nullptr) {
            found.push_back(view);
        }
    }
    return found;
}

// ==============================================================================
// Placement (SC-011)
// ==============================================================================

/// How often each placement occurred: a sweep that never saw one has not tested it.
struct Placements {
    int below = 0;
    int above = 0;
    int clamped = 0;
};

/// The tooltip that shows now against its element's expected rectangle and the frame's design area.
void checkPlacement(PresentationSession& session, const TooltipElement& tooltip, Placements& seen) {
    const PresentationTooltipView* view = tooltipView(session.frame());
    REQUIRE(view != nullptr);
    const VSTGUI::CRect box = view->getViewSize();
    const VSTGUI::CRect element = expectedRect(session, tooltip.parent);
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*session.frame());
    REQUIRE_FALSE(box.isEmpty());
    REQUIRE_FALSE(element.isEmpty());
    CAPTURE(box.left, box.top, box.right, box.bottom);
    CAPTURE(element.left, element.top, element.right, element.bottom);
    CAPTURE(area.right, area.bottom);

    CHECK(box.left >= area.left - kRounding);
    CHECK(box.top >= area.top - kRounding);
    CHECK(box.right <= area.right + kRounding);
    CHECK(box.bottom <= area.bottom + kRounding);
    CHECK(box.getWidth() <= kMaxWidth + kRounding);

    const double overlapX = std::min(box.right, element.right) - std::max(box.left, element.left);
    const double overlapY = std::min(box.bottom, element.bottom) - std::max(box.top, element.top);
    CHECK_FALSE((overlapX > kRounding && overlapY > kRounding));

    if (element.bottom + kGap + box.getHeight() <= area.bottom + kRounding) {
        ++seen.below;
        CHECK(std::abs(box.top - (element.bottom + kGap)) <= kTolerance);
    } else {
        ++seen.above;
        CHECK(box.bottom <= element.top + kRounding);
        CHECK(box.bottom >= element.top - kGap - kTolerance);
    }

    if (element.left + box.getWidth() > area.right) {
        ++seen.clamped;
        CHECK(std::abs(box.right - area.right) <= kTolerance);
    } else {
        CHECK(std::abs(box.left - element.left) <= kTolerance);
    }
}

/// Shows the tooltips one after the other, each on a page where its element is visible, and calls
/// `onShown(tooltip, view of its element)`. Every `stride`-th one, from `first` on; REQUIREs that it reached them all.
template <typename OnShown>
void forEachTooltip(PresentationSession& session, std::size_t first, std::size_t stride, const OnShown& onShown) {
    const std::vector<TooltipElement> tooltips = tooltipElements(session);
    std::set<std::string> done;
    std::size_t wanted = 0;
    for (std::size_t i = first; i < tooltips.size(); i += stride) {
        ++wanted;
    }
    for (const std::string_view page : kPages) {
        act(session, page, ActionType::Select);
        for (std::size_t i = first; i < tooltips.size(); i += stride) {
            const TooltipElement& tooltip = tooltips[i];
            CAPTURE(tooltip.id);
            const VSTGUI::CView* view = viewOf(session, tooltip.parent);
            REQUIRE(view != nullptr);
            if (done.contains(tooltip.id) || !visibleWithAncestors(view)) {
                continue;
            }
            act(session, tooltip.id, ActionType::ShowTooltip);
            onShown(tooltip, view);
            done.insert(tooltip.id);
        }
    }
    REQUIRE(done.size() == wanted);
}

/// Keeps every tooltip shown through all `steps` settings that `apply(step)` makes. The next tooltip walks them
/// backwards, so no tick is spent on going back.
template <typename Apply>
void sweepPlacement(PresentationSession& session, std::size_t first, std::size_t stride, std::size_t steps,
                    const Apply& apply) {
    Placements seen;
    std::size_t step = 0;
    apply(step);
    forEachTooltip(session, first, stride, [&](const TooltipElement& tooltip, const VSTGUI::CView* /*view*/) {
        checkPlacement(session, tooltip, seen);
        const bool forward = step == 0;
        for (std::size_t i = 1; i < steps; ++i) {
            step = forward ? step + 1 : step - 1;
            CAPTURE(step);
            apply(step);
            session.drain();
            checkPlacement(session, tooltip, seen);
        }
    });
    CHECK(seen.below > 0);
    CHECK(seen.above > 0);
    CHECK(seen.clamped > 0);
}

/// The frame really has the zoom and content scale that were set.
void checkFrameScale(PresentationSession& session, double expected) {
    REQUIRE(session.frame()->getTransform().m11 == Catch::Approx(expected).margin(1e-6));
}

/// Half of the 128 tooltips (`half` 0 or 1) at the five zoom steps, at one content scale.
void sweepZoom(float contentScale, std::size_t half) {
    constexpr std::array<int, 5> kZoomPercents{100, 125, 150, 175, 200};
    CAPTURE(contentScale);
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    session.setContentScale(contentScale);
    sweepPlacement(session, half, 2, kZoomPercents.size(), [&](std::size_t step) {
        session.setZoom(kZoomPercents[step]);
        checkFrameScale(session, kZoomPercents[step] / 100.0 * static_cast<double>(contentScale));
    });
}

// ==============================================================================
// Colours (SC-041)
// ==============================================================================

[[nodiscard]] VSTGUI::CColor editorColor(const VSTGUI::IUIDescription& description, const char* name) {
    CAPTURE(name);
    VSTGUI::CColor color;
    REQUIRE(description.getColor(name, color));
    return color;
}

[[nodiscard]] bool sameFont(const VSTGUI::CFontDesc* a, const VSTGUI::CFontDesc* b) {
    return a != nullptr && b != nullptr && *a == *b;
}

/// The largest difference of a colour channel, of 255.
[[nodiscard]] int channelDistance(const VSTGUI::CColor& a, const VSTGUI::CColor& b) {
    return std::max({std::abs(static_cast<int>(a.red) - static_cast<int>(b.red)),
                     std::abs(static_cast<int>(a.green) - static_cast<int>(b.green)),
                     std::abs(static_cast<int>(a.blue) - static_cast<int>(b.blue))});
}

/// The pixel at a design position.
[[nodiscard]] VSTGUI::CColor colorAt(const RenderedFrame& rendered, double x, double y) {
    return pixelAt(rendered, static_cast<int>(std::floor(x * rendered.scale)),
                   static_cast<int>(std::floor(y * rendered.scale)));
}

/// A cell of the open menu's list, in design coordinates.
[[nodiscard]] VSTGUI::CRect cellRect(VSTGUI::CDataBrowser& list, const VSTGUI::CFrame* frame, std::int32_t row) {
    VSTGUI::CRect cell = list.getCellBounds({row, 0});
    for (const VSTGUI::CView* view = &list; view != nullptr && view != frame; view = view->getParentView()) {
        cell.offset(view->getViewSize().getTopLeft());
    }
    return cell;
}

/// A position on the edge of a rectangle and the direction into it.
struct EdgePoint {
    double x;
    double y;
    double inX;
    double inY;
};

/// Three positions on each of the four edges.
[[nodiscard]] std::vector<EdgePoint> edgePoints(const VSTGUI::CRect& rect) {
    std::vector<EdgePoint> points;
    for (const double fraction : {0.25, 0.5, 0.75}) {
        const double x = rect.left + (rect.getWidth() * fraction);
        const double y = rect.top + (rect.getHeight() * fraction);
        points.push_back({.x = x, .y = rect.top, .inX = 0.0, .inY = 1.0});
        points.push_back({.x = x, .y = rect.bottom, .inX = 0.0, .inY = -1.0});
        points.push_back({.x = rect.left, .y = y, .inX = 1.0, .inY = 0.0});
        points.push_back({.x = rect.right, .y = y, .inX = -1.0, .inY = 0.0});
    }
    return points;
}

}  // namespace

// ==============================================================================
// SC-011
// ==============================================================================

TEST_CASE("Profundum_PresentationTooltips", "[profundum][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    CHECK(tooltipView(session.frame()) == nullptr);

    std::set<const VSTGUI::CView*> elements;
    std::string last;
    int wrapped = 0;
    forEachTooltip(session, 0, 1, [&](const TooltipElement& tooltip, const VSTGUI::CView* element) {
        CHECK(tooltip.id == tooltip.parent + ".tooltip");
        elements.insert(element);

        // One tooltip shows, and the state names this one: the one before it is gone.
        const PresentationTooltipView* view = tooltipView(session.frame());
        REQUIRE(view != nullptr);
        CHECK(overlayCount(session.frame()) == 1);
        CHECK(reportedTooltips(session) == std::vector<std::string>{tooltip.id});

        // The view's own text, whole.
        const std::string text = collapsed(tooltipAttribute(element));
        CHECK_FALSE(text.empty());
        CHECK(joined(view->lines()) == text);

        const VSTGUI::CFontDesc* font = view->look().font;
        const double width = view->getViewSize().getWidth();
        CHECK(width <= kMaxWidth + kRounding);
        for (const std::string& line : view->lines()) {
            CHECK(textWidth(font, line) <= width);
        }
        if (textWidth(font, text) > kMaxWidth) {
            ++wrapped;
            CHECK(view->lines().size() > 1);
        }
        last = tooltip.id;
    });
    CHECK(elements.size() == kNumTooltips);
    CHECK(wrapped > 0);

    act(session, last, ActionType::HideTooltip);
    CHECK(tooltipView(session.frame()) == nullptr);
    CHECK(overlayCount(session.frame()) == 0);
    CHECK(reportedTooltips(session).empty());
}

TEST_CASE("Profundum_PresentationTooltips_Scale100_A", "[profundum][presentation]") { sweepZoom(1.0F, 0); }
TEST_CASE("Profundum_PresentationTooltips_Scale100_B", "[profundum][presentation]") { sweepZoom(1.0F, 1); }
TEST_CASE("Profundum_PresentationTooltips_Scale125_A", "[profundum][presentation]") { sweepZoom(1.25F, 0); }
TEST_CASE("Profundum_PresentationTooltips_Scale125_B", "[profundum][presentation]") { sweepZoom(1.25F, 1); }
TEST_CASE("Profundum_PresentationTooltips_Scale200_A", "[profundum][presentation]") { sweepZoom(2.0F, 0); }
TEST_CASE("Profundum_PresentationTooltips_Scale200_B", "[profundum][presentation]") { sweepZoom(2.0F, 1); }

TEST_CASE("Profundum_PresentationTooltips_ScaleChange", "[profundum][presentation]") {
    constexpr std::array<float, 3> kContentScales{1.0F, 1.25F, 2.0F};
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    sweepPlacement(session, 0, 1, kContentScales.size(), [&](std::size_t step) {
        session.setContentScale(kContentScales[step]);
        checkFrameScale(session, static_cast<double>(kContentScales[step]));
    });
}

TEST_CASE("Profundum_PresentationTooltips_DrawingOrder", "[profundum][presentation]") {
    PresentationSession session;
    const VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);
    const VSTGUI::CView* browser = session.controller().presetBrowserViewForTest();
    REQUIRE(browser != nullptr);

    // The place of the tooltip among the frame's children. It is above the editor's content, its first child.
    const auto tooltipIndex = [&session, frame] {
        const VSTGUI::CView* tooltip = tooltipView(session.frame());
        REQUIRE(tooltip != nullptr);
        const int index = childIndex(frame, tooltip);
        CHECK(index > 0);
        return index;
    };

    SECTION("a highlight, then the tooltip, then another highlight") {
        act(session, kControl, ActionType::Highlight);
        act(session, kControlTooltip, ActionType::ShowTooltip);
        REQUIRE(highlightViews(frame).size() == 1);
        CHECK(childIndex(frame, highlightViews(frame).front()) < tooltipIndex());

        act(session, kMenu, ActionType::Highlight);
        REQUIRE(highlightViews(frame).size() == 2);
        for (const VSTGUI::CView* highlight : highlightViews(frame)) {
            CHECK(childIndex(frame, highlight) < tooltipIndex());
        }
    }

    SECTION("the tooltip, then a menu") {
        act(session, kControlTooltip, ActionType::ShowTooltip);
        openMenu(session, kMenu);
        CHECK(tooltipIndex() < childIndex(frame, frame->getModalView()));
    }

    SECTION("a menu, then the tooltip") {
        openMenu(session, kMenu);
        const VSTGUI::CView* menu = frame->getModalView();
        act(session, kControlTooltip, ActionType::ShowTooltip);
        REQUIRE(frame->getModalView() == menu);  // still open
        CHECK(tooltipIndex() < childIndex(frame, menu));
    }

    SECTION("the tooltip, then the preset browser") {
        act(session, kControlTooltip, ActionType::ShowTooltip);
        act(session, kBrowser, ActionType::Open);
        REQUIRE(browser->isVisible());
        CHECK(tooltipIndex() < childIndex(frame, browser));
    }

    SECTION("the preset browser, then the tooltip") {
        act(session, kBrowser, ActionType::Open);
        act(session, kControlTooltip, ActionType::ShowTooltip);
        REQUIRE(browser->isVisible());
        CHECK(tooltipIndex() < childIndex(frame, browser));
    }
}

// ==============================================================================
// SC-041
// ==============================================================================

TEST_CASE("Profundum_PresentationLook", "[profundum][presentation]") {
    PresentationSession session;
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);
    const VSTGUI::IUIDescription* description = session.editor()->getUIDescription();
    REQUIRE(description != nullptr);
    const VSTGUI::CColor panel = editorColor(*description, "panel");
    const VSTGUI::CColor text = editorColor(*description, "text");
    const VSTGUI::CColor accent = editorColor(*description, "accent");
    const VSTGUI::CFontDesc* font = description->getFont("label-font");
    REQUIRE(font != nullptr);
    // Far enough apart that no colour passes for another below.
    REQUIRE(channelDistance(panel, accent) > 3 * kColorTolerance);
    REQUIRE(channelDistance(panel, text) > 3 * kColorTolerance);
    REQUIRE(channelDistance(text, accent) > 3 * kColorTolerance);

    // Every colour field of the theme, and its font.
    const VSTGUI::GenericOptionMenuTheme theme =
        Presentation::makeEditorLook(*description, ::Profundum::presentationTable().look).menu;
    CHECK(theme.backgroundColor == panel);
    CHECK(theme.textColor == text);
    CHECK(theme.selectedBackgroundColor == accent);
    CHECK(theme.selectedTextColor == panel);
    CHECK(theme.disabledTextColor == accent);
    CHECK(theme.titleTextColor == accent);
    CHECK(theme.separatorColor == accent);
    CHECK(sameFont(theme.font, font));

    // Two pixels per design unit: a line one unit wide covers a whole pixel wherever it lies.
    constexpr double kScale = 2.0;
    const RenderedFrame withoutMenu = renderFrame(frame, kScale);

    // The open menu. The section behind it is `panel` too, so the selected row is what shows that the menu was drawn
    // and that this theme is the installed one.
    openMenu(session, kMenu);
    {
        const std::vector<VSTGUI::CDataBrowser*> lists =
            collectViewsOfType<VSTGUI::CDataBrowser>(frame->getModalView()->asViewContainer());
        REQUIRE(lists.size() == 1);
        const auto* menu = dynamic_cast<const VSTGUI::COptionMenu*>(viewOf(session, kMenu));
        REQUIRE(menu != nullptr);
        const std::int32_t rows = menu->getNbEntries();
        REQUIRE(rows > 2);
        const auto current = static_cast<std::int32_t>(menu->getValue());
        const std::int32_t selected = (current + 1) % rows;
        const std::int32_t plain = (current + 2) % rows;
        lists.front()->setSelectedRow(selected);
        REQUIRE(lists.front()->getSelectedRow() == selected);

        // Left of the check mark and the text, where a row shows only its background.
        constexpr double kInset = 2.0;
        const VSTGUI::CRect selectedCell = cellRect(*lists.front(), frame, selected);
        const VSTGUI::CRect plainCell = cellRect(*lists.front(), frame, plain);
        const RenderedFrame rendered = renderFrame(frame, kScale);
        CHECK(channelDistance(colorAt(rendered, plainCell.left + kInset, plainCell.getCenter().y), panel) <=
              kColorTolerance);
        CHECK(channelDistance(colorAt(rendered, selectedCell.left + kInset, selectedCell.getCenter().y), accent) <=
              kColorTolerance);

        // Nothing behind the menu shows through it: beside the text, every row but the selected one is `panel`, also
        // where a control of another colour lies behind it.
        constexpr double kMargin = 12.0;  // narrower than the check mark's column
        int covered = 0;                  // pixels that had another colour before the menu opened
        int shining = 0;                  // those of them that still have
        for (std::int32_t row = 0; row < rows; ++row) {
            if (row == selected) {
                continue;
            }
            const VSTGUI::CRect cell = cellRect(*lists.front(), frame, row);
            const auto firstX = static_cast<int>((cell.left + 1.0) * kScale);
            const auto lastX = static_cast<int>((cell.left + kMargin) * kScale);
            const auto firstY = static_cast<int>((cell.top + 1.0) * kScale);
            const auto lastY = static_cast<int>((cell.bottom - 1.0) * kScale);
            for (int y = firstY; y < lastY; ++y) {
                for (int x = firstX; x < lastX; ++x) {
                    if (channelDistance(pixelAt(withoutMenu, x, y), panel) > 3 * kColorTolerance) {
                        ++covered;
                        shining += channelDistance(pixelAt(rendered, x, y), panel) > kColorTolerance ? 1 : 0;
                    }
                }
            }
        }
        CHECK(covered > 0);
        CHECK(shining == 0);
    }
    act(session, kMenu, ActionType::Close);
    REQUIRE(frame->getModalView() == nullptr);

    // The tooltip: its text colour and font from the view, its background and frame from the render.
    act(session, kControlTooltip, ActionType::ShowTooltip);
    const PresentationTooltipView* tooltip = tooltipView(frame);
    REQUIRE(tooltip != nullptr);
    CHECK(tooltip->look().panel == panel);
    CHECK(tooltip->look().text == text);
    CHECK(tooltip->look().accent == accent);
    CHECK(sameFont(tooltip->look().font, font));

    const VSTGUI::CRect box = tooltip->getViewSize();
    REQUIRE_FALSE(box.isEmpty());
    const RenderedFrame rendered = renderFrame(frame, kScale);
    constexpr int kFramePixels = 4;           // the frame is one unit wide and lies within the outer two units
    constexpr double kBackgroundInset = 3.5;  // between the frame (1) and the text (1 + padding 6)
    for (const EdgePoint& edge : edgePoints(box)) {
        CAPTURE(edge.x, edge.y, edge.inX, edge.inY);
        int nearest = 255;
        for (int i = 0; i < kFramePixels; ++i) {
            const double depth = (i + 0.5) / kScale;
            const VSTGUI::CColor pixel = colorAt(rendered, edge.x + (edge.inX * depth), edge.y + (edge.inY * depth));
            nearest = std::min(nearest, channelDistance(pixel, accent));
        }
        CHECK(nearest <= kColorTolerance);
        CHECK(channelDistance(colorAt(rendered, edge.x + (edge.inX * kBackgroundInset),
                                      edge.y + (edge.inY * kBackgroundInset)),
                              panel) <= kColorTolerance);
    }

    // Something is written inside the padding.
    VSTGUI::CRect inner = box;
    inner.inset(7.0, 7.0);
    REQUIRE_FALSE(inner.isEmpty());
    int written = 0;
    for (int y = static_cast<int>(inner.top * kScale); y < static_cast<int>(inner.bottom * kScale); ++y) {
        for (int x = static_cast<int>(inner.left * kScale); x < static_cast<int>(inner.right * kScale); ++x) {
            written += channelDistance(pixelAt(rendered, x, y), panel) > 48 ? 1 : 0;
        }
    }
    CHECK(written > 0);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
