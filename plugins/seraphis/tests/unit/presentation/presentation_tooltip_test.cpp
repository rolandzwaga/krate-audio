// Tooltip and look cases, SC-019, SC-024 and SC-043 (2) (specs/krate-demo-phase13/plan.md section 7.2; FR-016, FR-028,
// FR-036, FR-042, FR-064).
//
// The expected texts are read from the file resources/editor.uidesc, not from the live views: the tab strip and the
// slot selector replace and clear their own tooltip under the mouse. Every tooltip is shown through the transport in
// a drawer position in which its element shows. A sweep keeps it shown while the zoom or the content scale changes, so
// "follows without a new request" is what is measured. One sweep waits for about 600 ticks of the 10 ms timer, so the
// zoom sweep is one case per content scale.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_window.h"

#include "presentation/presentation_contract.h"
#include "ui/edit_sub_controller.h"
#include "ui/editor_zoom.h"
#include "ui/presentation_menus.h"
#include "ui/presentation_overlays.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cstring.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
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
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <set>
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

namespace {

using Presentation::ActionType;
using ::Seraphis::ViewKeyKind;
using ::Seraphis::ViewPlace;
using ::Seraphis::ViewType;
using ::Seraphis::UI::PresentationHighlightView;
using ::Seraphis::UI::PresentationTooltipView;

constexpr std::size_t kNumTooltips = 117;
constexpr int kNumPages = 7;
constexpr double kTolerance = 0.01;  // SC-019, design units
constexpr double kRounding = 1e-6;   // what the frame's inverse transform may leave
constexpr double kMaxWidth = 320.0;  // FR-036, design units
constexpr double kGap = 2.0;         // plan section 3.9
constexpr int kColorTolerance = 8;   // SC-024, of 255

// All three show in both drawer positions.
constexpr std::string_view kControl = "macros.macro_dream";
constexpr std::string_view kMenu = "header.global_polyphony";
constexpr std::string_view kBrowser = "header.preset_browser";

[[nodiscard]] std::string tooltipOf(std::string_view elementId) { return std::string(elementId) + ".tooltip"; }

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
    const bool opened = pumpUntil([&session, &response] { return completed(session, response.operationId); });
    REQUIRE(opened);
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

// ==============================================================================
// The editor description
// ==============================================================================

struct UidescNode {
    std::string element;
    std::map<std::string, std::string> attributes;
};

[[nodiscard]] std::string attributeOf(const UidescNode& node, const std::string& name) {
    const auto found = node.attributes.find(name);
    return found == node.attributes.end() ? std::string() : found->second;
}

/// Every element of the file in document order, without comments and end tags. The file quotes with '"' only and has no
/// entity in a value.
[[nodiscard]] std::vector<UidescNode> parseUidesc(const std::string& xml) {
    std::vector<UidescNode> nodes;
    std::size_t at = 0;
    while ((at = xml.find('<', at)) != std::string::npos) {
        if (xml.compare(at, 4, "<!--") == 0) {
            at = xml.find("-->", at);
            REQUIRE(at != std::string::npos);
            continue;
        }
        const std::size_t nameEnd = xml.find_first_of(" \t\r\n/>", at + 1);
        REQUIRE(nameEnd != std::string::npos);
        UidescNode node;
        node.element = xml.substr(at + 1, nameEnd - at - 1);
        at = nameEnd;
        for (;;) {
            const std::size_t close = xml.find('>', at);
            const std::size_t equals = xml.find('=', at);
            REQUIRE(close != std::string::npos);
            if (close < equals) {
                at = close;
                break;
            }
            const std::size_t name = xml.find_first_not_of(" \t\r\n", at);
            const std::size_t open = equals + 1;
            REQUIRE(open < xml.size());
            REQUIRE(xml[open] == '"');
            const std::size_t end = xml.find('"', open + 1);
            REQUIRE(end != std::string::npos);
            node.attributes.emplace(xml.substr(name, equals - name), xml.substr(open + 1, end - open - 1));
            at = end + 1;
        }
        if (!node.element.empty()) {  // empty: an end tag
            nodes.push_back(std::move(node));
        }
    }
    return nodes;
}

/// The value of the attribute `session-tag` for a session tag (edit_sub_controller.cpp turns one into the other).
[[nodiscard]] std::string sessionTagName(std::int32_t tag) {
    static const std::map<std::int32_t, std::string> names{
        {::Seraphis::UI::kModeToggleTag, "mode"},   {::Seraphis::UI::kDrawerHandleTag, "drawerHandle"},
        {::Seraphis::UI::kBlendTag, "blend"},       {::Seraphis::UI::kTiltTag, "tilt"},
        {::Seraphis::UI::kTabBarTag, "tabs"},       {::Seraphis::UI::kSlotBarTag, "slots"},
    };
    INFO("session tag " << tag);
    const auto found = names.find(tag);
    REQUIRE(found != names.end());
    return found->second;
}

/// The tooltip text of each of the 117 elements, as the file resources/editor.uidesc has it. REQUIREs that each element
/// has exactly one view in the file and that no view with a tooltip is left over.
[[nodiscard]] std::map<std::string_view, std::string> uidescTooltips() {
    std::ifstream file(std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc", std::ios::binary);
    REQUIRE(file.is_open());
    const std::vector<UidescNode> nodes =
        parseUidesc({std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()});

    std::map<std::string, std::int32_t> controlTags;
    for (const UidescNode& node : nodes) {
        if (node.element == "control-tag") {
            controlTags.emplace(attributeOf(node, "name"), std::stoi(attributeOf(node, "tag")));
        }
    }
    const auto isDrawer = [](const UidescNode& node) {
        return attributeOf(node, "custom-view-name") == "DrawerContainer";
    };
    REQUIRE(std::ranges::count_if(nodes, isDrawer) == 1);
    const auto drawer = std::ranges::find_if(nodes, isDrawer);

    std::map<std::string_view, std::string> texts;
    for (const OracleElement& element : kOracleElements) {
        if (!element.hasTooltip) {
            continue;
        }
        const auto isIt = [&element, &controlTags](const UidescNode& node) {
            switch (element.kind) {
                case ViewKeyKind::ControlTag: {
                    const auto tag = controlTags.find(attributeOf(node, "control-tag"));
                    return tag != controlTags.end() && tag->second == element.tag;
                }
                case ViewKeyKind::SessionTag:
                    return attributeOf(node, "session-tag") == sessionTagName(element.tag);
                case ViewKeyKind::ViewType:
                    return element.viewType == ViewType::ZoomOptionMenu &&
                           attributeOf(node, "custom-view-name") == "ZoomMenu";
            }
            return false;
        };
        // The three freezes have a view in the header and one on a page. The file has the drawer after the surface.
        const bool onSurface = element.place == ViewPlace::Surface;
        const auto first = onSurface ? nodes.begin() : drawer;
        const auto last = onSurface ? drawer : nodes.end();
        CAPTURE(element.id);
        REQUIRE(std::count_if(first, last, isIt) == 1);
        const std::string text = attributeOf(*std::find_if(first, last, isIt), "tooltip");
        REQUIRE_FALSE(text.empty());
        REQUIRE(text.find('&') == std::string::npos);
        texts.emplace(element.id, text);
    }
    REQUIRE(texts.size() == kNumTooltips);
    const auto withTooltip =
        std::ranges::count_if(nodes, [](const UidescNode& node) { return !attributeOf(node, "tooltip").empty(); });
    CAPTURE(withTooltip);
    REQUIRE(std::cmp_equal(withTooltip, kNumTooltips));
    return texts;
}

// ==============================================================================
// Views
// ==============================================================================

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

/// The API tooltip that shows. REQUIREs that there is one.
[[nodiscard]] const PresentationTooltipView& shownTooltip(PresentationSession& session) {
    const PresentationTooltipView* view = tooltipView(session.frame());
    REQUIRE(view != nullptr);
    return *view;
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

/// The direct children of the frame of one class, in drawing order.
template <class T>
[[nodiscard]] std::vector<const T*> childrenOfType(const VSTGUI::CFrame* frame) {
    std::vector<const T*> found;
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        if (const auto* view = dynamic_cast<const T*>(frame->getView(i))) {
            found.push_back(view);
        }
    }
    return found;
}

/// The mouse enters a segment button and leaves the editor again, through the frame and between two ticks. REQUIREs
/// that this cost the button its tooltip: otherwise the text shown later proves nothing.
void passMouseOver(PresentationSession& session, std::string_view elementId) {
    CAPTURE(elementId);
    VSTGUI::CFrame* const frame = session.frame();
    const VSTGUI::CView* const view = viewOf(session, elementId);
    REQUIRE(view != nullptr);
    const std::string before = tooltipAttribute(view);
    REQUIRE_FALSE(before.empty());

    const VSTGUI::CRect shown = expectedShownPart(session, elementId);
    REQUIRE_FALSE(shown.isEmpty());
    VSTGUI::CPoint where = shown.getCenter();
    frame->getTransform().transform(where);
    VSTGUI::MouseMoveEvent enter(where);
    frame->dispatchEvent(enter);
    REQUIRE(tooltipAttribute(view) != before);
    VSTGUI::MouseExitEvent leave;
    leave.mousePosition = where;
    frame->dispatchEvent(leave);
    REQUIRE(tooltipAttribute(view).empty());
}

// ==============================================================================
// Placement (SC-019)
// ==============================================================================

/// How often each placement occurred: a sweep that never saw one has not tested it.
struct Placements {
    int below = 0;
    int above = 0;
    int clamped = 0;
};

/// The tooltip that shows now against the shown part of its element and the frame's design area.
void checkPlacement(PresentationSession& session, std::string_view elementId, Placements& seen) {
    CAPTURE(elementId);
    const VSTGUI::CRect box = shownTooltip(session).getViewSize();
    const VSTGUI::CRect element = expectedShownPart(session, elementId);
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

/// Shows the 117 tooltips one after the other and calls `onShown(element)`: with the drawer collapsed those of the
/// surface and of the drawer's strip, then with the drawer open those of each page. The drawer has to be collapsed at
/// the start; it is open at the end.
template <typename OnShown>
void forEachTooltip(PresentationSession& session, const OnShown& onShown) {
    std::size_t shown = 0;
    const auto showAll = [&](const auto& isWanted) {
        for (const OracleElement& element : kOracleElements) {
            if (element.hasTooltip && isWanted(element.place)) {
                CAPTURE(element.id);
                act(session, tooltipOf(element.id), ActionType::ShowTooltip);
                onShown(element);
                ++shown;
            }
        }
    };
    showAll([](ViewPlace place) { return place == ViewPlace::Surface || place == ViewPlace::Drawer; });
    act(session, "drawer", ActionType::Expand);
    for (int page = 0; page < kNumPages; ++page) {
        const auto tab = std::ranges::find(kOracleElements, page, &OracleElement::segment);
        REQUIRE(tab != kOracleElements.end());
        act(session, tab->id, ActionType::Select);
        const int wanted = static_cast<int>(ViewPlace::Page0) + page;
        showAll([wanted](ViewPlace place) { return static_cast<int>(place) == wanted; });
    }
    REQUIRE(shown == kNumTooltips);
}

/// Keeps every tooltip shown through all `steps` settings that `apply(step)` makes. The next tooltip walks them
/// backwards, so no tick is spent on going back.
template <typename Apply>
void sweepPlacement(PresentationSession& session, std::size_t steps, const Apply& apply) {
    const std::map<std::string_view, std::string> texts = uidescTooltips();
    Placements seen;
    std::size_t step = 0;
    apply(step);
    forEachTooltip(session, [&](const OracleElement& element) {
        CHECK(joined(shownTooltip(session).lines()) == collapsed(texts.at(element.id)));
        checkPlacement(session, element.id, seen);
        const bool forward = step == 0;
        for (std::size_t i = 1; i < steps; ++i) {
            step = forward ? step + 1 : step - 1;
            CAPTURE(step);
            apply(step);
            session.drain();
            checkPlacement(session, element.id, seen);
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

/// The 117 tooltips at the five zoom steps, at one content scale.
void sweepZoom(float contentScale) {
    constexpr std::array<int, 5> kZoomPercents{100, 125, 150, 175, 200};
    CAPTURE(contentScale);
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    session.setContentScale(contentScale);
    sweepPlacement(session, kZoomPercents.size(), [&](std::size_t step) {
        session.setZoom(kZoomPercents[step]);
        checkFrameScale(session, kZoomPercents[step] / 100.0 * static_cast<double>(contentScale));
    });
}

// ==============================================================================
// Colours (SC-024, SC-043 (2))
// ==============================================================================

/// Pixels per design unit of the renders: at 4 the strokes of the 11 point font have pixels of the pure text colour.
constexpr double kRenderScale = 4.0;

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

[[nodiscard]] bool isNear(const VSTGUI::CColor& a, const VSTGUI::CColor& b) {
    return channelDistance(a, b) <= kColorTolerance;
}

/// True when every channel lies between those of `dark` and `light`. Anti-aliased text and lines do; white does not.
[[nodiscard]] bool isBetween(const VSTGUI::CColor& color, const VSTGUI::CColor& dark, const VSTGUI::CColor& light) {
    const auto inside = [](std::uint8_t value, std::uint8_t low, std::uint8_t high) {
        return static_cast<int>(value) >= static_cast<int>(low) - kColorTolerance &&
               static_cast<int>(value) <= static_cast<int>(high) + kColorTolerance;
    };
    return inside(color.red, dark.red, light.red) && inside(color.green, dark.green, light.green) &&
           inside(color.blue, dark.blue, light.blue);
}

/// The pixel at a design position.
[[nodiscard]] VSTGUI::CColor colorAt(const RenderedFrame& rendered, double x, double y) {
    return pixelAt(rendered, static_cast<int>(std::floor(x * rendered.scale)),
                   static_cast<int>(std::floor(y * rendered.scale)));
}

/// How many pixels of a rectangle in design coordinates the predicate holds for.
template <typename Predicate>
[[nodiscard]] int countPixels(const RenderedFrame& rendered, const VSTGUI::CRect& area, const Predicate& predicate) {
    const auto left = static_cast<int>(std::floor(area.left * rendered.scale));
    const auto top = static_cast<int>(std::floor(area.top * rendered.scale));
    const auto right = static_cast<int>(std::floor(area.right * rendered.scale));
    const auto bottom = static_cast<int>(std::floor(area.bottom * rendered.scale));
    CAPTURE(left, top, right, bottom);
    REQUIRE(0 <= left);
    REQUIRE(left < right);
    REQUIRE(right <= rendered.width);
    REQUIRE(0 <= top);
    REQUIRE(top < bottom);
    REQUIRE(bottom <= rendered.height);
    const auto width = static_cast<std::size_t>(rendered.width);
    REQUIRE(rendered.pixels.size() == width * static_cast<std::size_t>(rendered.height));
    int count = 0;
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const std::size_t pixel = (static_cast<std::size_t>(y) * width) + static_cast<std::size_t>(x);
            count += predicate(rendered.pixels[pixel]) ? 1 : 0;
        }
    }
    return count;
}

/// Lays a white area over the whole editor and below every overlay: what a menu or a tooltip lets through is white,
/// which is neither `panel`, `text` nor `accent`. Behind a menu of the real editor lies little but colours close to
/// `panel`.
void coverEditorWithWhite(const VSTGUI::CFrame* frame) {
    REQUIRE(frame->getNbViews() > 0);
    VSTGUI::CViewContainer* root = frame->getView(0)->asViewContainer();
    REQUIRE(root != nullptr);
    VSTGUI::CRect area = root->getViewSize();
    area.originize();
    auto* white = new VSTGUI::CViewContainer(area);  // the root takes the reference
    white->setBackgroundColor(VSTGUI::kWhiteCColor);
    white->setMouseEnabled(false);
    root->addView(white);
}

/// The list of the open menu: the modal view holds a frame, and the frame holds the list (genericoptionmenu.cpp).
[[nodiscard]] VSTGUI::CDataBrowser& openMenuList(const VSTGUI::CFrame* frame) {
    VSTGUI::CView* modal = frame->getModalView();
    REQUIRE(modal != nullptr);
    const VSTGUI::CViewContainer* outer = modal->asViewContainer();
    REQUIRE(outer != nullptr);
    REQUIRE(outer->getNbViews() == 1);
    const VSTGUI::CViewContainer* inner = outer->getView(0)->asViewContainer();
    REQUIRE(inner != nullptr);
    REQUIRE(inner->getNbViews() == 1);
    auto* list = dynamic_cast<VSTGUI::CDataBrowser*>(inner->getView(0));
    REQUIRE(list != nullptr);
    return *list;
}

/// A row of the open menu's list, in design coordinates.
[[nodiscard]] VSTGUI::CRect rowRect(VSTGUI::CDataBrowser& list, const VSTGUI::CFrame* frame, std::int32_t row) {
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
// SC-019
// ==============================================================================

TEST_CASE("Seraphis_PresentationTooltips", "[seraphis][presentation]") {
    const std::map<std::string_view, std::string> texts = uidescTooltips();
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    CHECK(tooltipView(session.frame()) == nullptr);

    // First the mouse passes over the two views that lose their tooltip by it (FR-016).
    passMouseOver(session, "drawer.tab_switch");
    act(session, "drawer", ActionType::Expand);
    act(session, "page.morph", ActionType::Select);
    passMouseOver(session, "morph.edit_slot");
    act(session, "page.cloud", ActionType::Select);
    act(session, "drawer", ActionType::Collapse);

    std::set<const VSTGUI::CView*> elements;
    std::string last;
    int wrapped = 0;
    forEachTooltip(session, [&](const OracleElement& element) {
        elements.insert(viewOf(session, element.id));
        last = tooltipOf(element.id);

        // One tooltip shows, and the state names this one: the one before it is gone.
        const PresentationTooltipView& view = shownTooltip(session);
        CHECK(overlayCount(session.frame()) == 1);
        CHECK(reportedTooltips(session) == std::vector<std::string>{last});

        // The text of the editor description, whole.
        const std::string text = collapsed(texts.at(element.id));
        CHECK(joined(view.lines()) == text);

        const VSTGUI::CFontDesc* font = view.look().font;
        const double width = view.getViewSize().getWidth();
        CHECK(width <= kMaxWidth + kRounding);
        for (const std::string& line : view.lines()) {
            CHECK(textWidth(font, line) <= width);
        }
        if (textWidth(font, text) > kMaxWidth) {
            ++wrapped;
            CHECK(view.lines().size() > 1);
        }
    });
    CHECK(elements.size() == kNumTooltips);
    CHECK(wrapped > 0);

    act(session, last, ActionType::HideTooltip);
    CHECK(tooltipView(session.frame()) == nullptr);
    CHECK(overlayCount(session.frame()) == 0);
    CHECK(reportedTooltips(session).empty());
}

TEST_CASE("Seraphis_PresentationTooltips_Scale100", "[seraphis][presentation]") { sweepZoom(1.0F); }
TEST_CASE("Seraphis_PresentationTooltips_Scale125", "[seraphis][presentation]") { sweepZoom(1.25F); }
TEST_CASE("Seraphis_PresentationTooltips_Scale200", "[seraphis][presentation]") { sweepZoom(2.0F); }

TEST_CASE("Seraphis_PresentationTooltips_ScaleChange", "[seraphis][presentation]") {
    constexpr std::array<float, 3> kContentScales{1.0F, 1.25F, 2.0F};
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    sweepPlacement(session, kContentScales.size(), [&](std::size_t step) {
        session.setContentScale(kContentScales[step]);
        checkFrameScale(session, static_cast<double>(kContentScales[step]));
    });
}

// A tooltip whose element shows in both drawer positions is at the element's new place after the next drain, whoever
// moved the drawer (FR-028).
TEST_CASE("Seraphis_PresentationTooltips_FollowsDrawer", "[seraphis][presentation]") {
    struct Followed {
        std::string_view id;
        bool movesWithDrawer;
    };
    constexpr std::array<Followed, 3> kFollowed{{
        {.id = "drawer.handle", .movesWithDrawer = true},
        {.id = "drawer.tab_switch", .movesWithDrawer = true},
        {.id = kControl, .movesWithDrawer = false},
    }};
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    Placements seen;

    for (const Followed& followed : kFollowed) {
        CAPTURE(followed.id);
        act(session, tooltipOf(followed.id), ActionType::ShowTooltip);
        checkPlacement(session, followed.id, seen);
        VSTGUI::CRect drawer = expectedRect(session, "drawer");
        VSTGUI::CRect box = shownTooltip(session).getViewSize();

        const auto checkMoved = [&] {
            const VSTGUI::CRect newDrawer = expectedRect(session, "drawer");
            REQUIRE(newDrawer != drawer);  // the drawer did move
            const VSTGUI::CRect newBox = shownTooltip(session).getViewSize();
            CHECK((newBox != box) == followed.movesWithDrawer);
            CHECK(reportedTooltips(session) == std::vector<std::string>{tooltipOf(followed.id)});
            checkPlacement(session, followed.id, seen);
            drawer = newDrawer;
            box = newBox;
        };
        act(session, "drawer", ActionType::Expand);
        checkMoved();
        userPressHandle(session);
        session.drain();
        checkMoved();
        userPressHandle(session);
        session.drain();
        checkMoved();
        act(session, "drawer", ActionType::Collapse);
        checkMoved();
    }
    CHECK(seen.above > 0);  // the strip at the bottom of the window
    CHECK(seen.below > 0);  // the strip of the open drawer
}

TEST_CASE("Seraphis_PresentationTooltips_DrawingOrder", "[seraphis][presentation]") {
    PresentationSession session;
    const VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);

    // The place of the tooltip among the frame's children. It is above the editor's content, its first child.
    const auto tooltipIndex = [&session, frame] {
        const int index = childIndex(frame, &shownTooltip(session));
        CHECK(index > 0);
        return index;
    };
    const auto openBrowser = [frame] {
        const std::vector<const Krate::Plugins::PresetBrowserView*> browsers =
            childrenOfType<Krate::Plugins::PresetBrowserView>(frame);
        REQUIRE(browsers.size() == 1);
        REQUIRE(browsers.front()->isOpen());
        return browsers.front();
    };

    SECTION("a highlight, then the tooltip, then another highlight") {
        act(session, kControl, ActionType::Highlight);
        act(session, tooltipOf(kControl), ActionType::ShowTooltip);
        const std::vector<const PresentationHighlightView*> first = childrenOfType<PresentationHighlightView>(frame);
        REQUIRE(first.size() == 1);
        CHECK(childIndex(frame, first.front()) < tooltipIndex());

        act(session, kMenu, ActionType::Highlight);
        const std::vector<const PresentationHighlightView*> both = childrenOfType<PresentationHighlightView>(frame);
        REQUIRE(both.size() == 2);
        for (const PresentationHighlightView* highlight : both) {
            CHECK(childIndex(frame, highlight) < tooltipIndex());
        }
    }

    SECTION("the tooltip, then a menu") {
        act(session, tooltipOf(kControl), ActionType::ShowTooltip);
        openMenu(session, kMenu);
        CHECK(tooltipIndex() < childIndex(frame, frame->getModalView()));
    }

    SECTION("a menu, then the tooltip") {
        openMenu(session, kMenu);
        const VSTGUI::CView* menu = frame->getModalView();
        act(session, tooltipOf(kControl), ActionType::ShowTooltip);
        REQUIRE(frame->getModalView() == menu);  // still open
        CHECK(tooltipIndex() < childIndex(frame, menu));
    }

    SECTION("the tooltip, then the preset browser") {
        act(session, tooltipOf(kControl), ActionType::ShowTooltip);
        act(session, kBrowser, ActionType::Open);
        CHECK(tooltipIndex() < childIndex(frame, openBrowser()));
    }

    SECTION("the preset browser, then the tooltip") {
        act(session, kBrowser, ActionType::Open);
        act(session, tooltipOf(kControl), ActionType::ShowTooltip);
        CHECK(tooltipIndex() < childIndex(frame, openBrowser()));
    }
}

// ==============================================================================
// SC-024, SC-043 (2)
// ==============================================================================

TEST_CASE("Seraphis_PresentationLook", "[seraphis][presentation]") {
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
    // Far enough apart that no colour passes for another below, and white for none of them.
    REQUIRE(channelDistance(panel, accent) > 3 * kColorTolerance);
    REQUIRE(channelDistance(panel, text) > 3 * kColorTolerance);
    REQUIRE(channelDistance(text, accent) > 3 * kColorTolerance);
    REQUIRE_FALSE(isBetween(VSTGUI::kWhiteCColor, panel, text));

    // Every colour field of the theme, and its font. The background's alpha is a matter of the installed theme, below.
    const VSTGUI::GenericOptionMenuTheme theme = ::Seraphis::UI::makeMenuTheme(*description);
    CHECK(channelDistance(theme.backgroundColor, panel) == 0);
    CHECK(theme.textColor == text);
    CHECK(theme.selectedBackgroundColor == accent);
    CHECK(theme.selectedTextColor == panel);
    CHECK(theme.disabledTextColor == accent);
    CHECK(theme.titleTextColor == accent);
    CHECK(theme.separatorColor == accent);
    CHECK(sameFont(theme.font, font));

    coverEditorWithWhite(frame);
    const RenderedFrame white = renderFrame(frame, kRenderScale);
    const auto isNotWhite = [](const VSTGUI::CColor& pixel) {
        return channelDistance(pixel, VSTGUI::kWhiteCColor) != 0;
    };
    const auto isForeign = [&](const VSTGUI::CColor& pixel) { return !isBetween(pixel, panel, text); };
    const auto isText = [&](const VSTGUI::CColor& pixel) { return isNear(pixel, text); };
    const auto isPanel = [&](const VSTGUI::CColor& pixel) { return isNear(pixel, panel); };

    // The open menu, over the white area.
    openMenu(session, kMenu);
    {
        VSTGUI::CDataBrowser& list = openMenuList(frame);
        const VSTGUI::CColor installed = list.getBackgroundColor();
        CHECK(channelDistance(installed, panel) == 0);
        CHECK(static_cast<int>(installed.alpha) == 254);  // VSTGUI leaves out an opaque one (plan section 0, fault 2)

        const auto* menu = dynamic_cast<const VSTGUI::COptionMenu*>(viewOf(session, kMenu));
        REQUIRE(menu != nullptr);
        const std::int32_t rows = menu->getNbEntries();
        REQUIRE(rows > 2);
        const std::int32_t selected = (static_cast<std::int32_t>(menu->getValue()) + 1) % rows;
        list.setSelectedRow(selected);
        REQUIRE(list.getSelectedRow() == selected);

        const RenderedFrame rendered = renderFrame(frame, kRenderScale);
        constexpr double kInset = 2.0;  // left of the check mark and the text, where a row shows only its background
        for (std::int32_t row = 0; row < rows; ++row) {
            VSTGUI::CRect cell = rowRect(list, frame, row);
            const VSTGUI::CColor background = colorAt(rendered, cell.left + kInset, cell.getCenter().y);
            CAPTURE(row, selected);
            CAPTURE(static_cast<int>(background.red), static_cast<int>(background.green),
                    static_cast<int>(background.blue));
            CHECK(isNear(background, row == selected ? accent : panel));

            cell.inset(1.0, 1.0);
            REQUIRE(countPixels(white, cell, isNotWhite) == 0);
            CHECK(countPixels(rendered, cell, isForeign) == 0);  // nothing shows through, on the whole row
            if (row == selected) {
                CHECK(countPixels(rendered, cell, isPanel) > 0);
            } else {
                CHECK(countPixels(rendered, cell, isText) > 0);
            }
        }
    }
    act(session, kMenu, ActionType::Close);
    REQUIRE(frame->getModalView() == nullptr);

    // The tooltip, over the white area.
    act(session, tooltipOf(kControl), ActionType::ShowTooltip);
    const PresentationTooltipView& tooltip = shownTooltip(session);
    CHECK(tooltip.look().panel == panel);
    CHECK(tooltip.look().text == text);
    CHECK(tooltip.look().accent == accent);
    CHECK(sameFont(tooltip.look().font, font));

    const VSTGUI::CRect box = tooltip.getViewSize();
    REQUIRE_FALSE(box.isEmpty());
    REQUIRE(countPixels(white, box, isNotWhite) == 0);
    const RenderedFrame rendered = renderFrame(frame, kRenderScale);
    constexpr double kFrameDepth = 2.0;       // the frame is one unit wide and lies within the outer two units
    constexpr double kBackgroundInset = 3.5;  // between the frame (1) and the text (1 + padding 6)
    for (const EdgePoint& edge : edgePoints(box)) {
        CAPTURE(edge.x, edge.y, edge.inX, edge.inY);
        int nearest = 255;
        for (int i = 0; i < static_cast<int>(kFrameDepth * kRenderScale); ++i) {
            const double depth = (i + 0.5) / kRenderScale;
            const VSTGUI::CColor pixel = colorAt(rendered, edge.x + (edge.inX * depth), edge.y + (edge.inY * depth));
            nearest = std::min(nearest, channelDistance(pixel, accent));
        }
        CHECK(nearest <= kColorTolerance);
        CHECK(channelDistance(colorAt(rendered, edge.x + (edge.inX * kBackgroundInset),
                                      edge.y + (edge.inY * kBackgroundInset)),
                              panel) <= kColorTolerance);
    }

    VSTGUI::CRect inside = box;
    inside.inset(kFrameDepth, kFrameDepth);
    CHECK(countPixels(rendered, inside, isForeign) == 0);  // nothing shows through
    CHECK(countPixels(rendered, inside, isText) > 0);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
