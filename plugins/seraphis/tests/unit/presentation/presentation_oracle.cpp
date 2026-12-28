// What the live editor shows, and what a user does to it (presentation_oracle.h).
//
// Every call reads the live view tree again. A view is matched to an element of the hand-written list by where it lies
// (the surface, the drawer, one of the drawer's pages) and by its tag or its class.

#include "presentation_oracle.h"

#include "presentation/helper/presentation_highlight_styles.h"
#include "ui/cloud_view.h"
#include "ui/drawer_container.h"
#include "ui/icon_segment_button.h"
#include "ui/preset_browser_view.h"
#include "ui/update_banner_view.h"
#include "ui/zoom_control_view.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/vstguibase.h"

#include <catch2/catch_test_macros.hpp>

#include <cctype>
#include <cmath>
#include <deque>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

namespace SeraphisTest {

namespace {

using Presentation::ElementType;

constexpr int kPageCount = 7;            // the drawer's pages and the segments of its strip
constexpr double kRectTolerance = 0.01;  // design units
constexpr double kTooltipGap = 2.0;      // design units between an element and its tooltip
constexpr double kTooltipSlack = 1.0;    // design units a tooltip may lie off its expected place

// ==============================================================================
// The live view tree
// ==============================================================================

struct LiveView {
    VSTGUI::CView* view = nullptr;
    VSTGUI::CRect rect;  // design coordinates
    bool insideDrawer = false;  // the drawer itself, or below it
    int page = -1;              // of the drawer
    std::int32_t tag = -1;      // of a control
    bool visible = false;       // itself and every ancestor
};

struct LiveTree {
    std::vector<LiveView> views;
    VSTGUI::CRect area;  // of the whole editor
    const ::Seraphis::UI::DrawerContainer* drawer = nullptr;
    VSTGUI::CRect drawerRect;                          // design coordinates
    std::vector<const VSTGUI::CViewContainer*> pages;  // in tab order
};

/// Lists every view below `container`, whose own entry is `self`. The drawer's own child containers are its pages, in
/// document order.
void walk(const VSTGUI::CViewContainer& container, const LiveView& self, LiveTree& tree) {
    const bool holdsPages = &container == tree.drawer;
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const view = container.getView(i);
        if (view == nullptr) {
            continue;
        }
        const VSTGUI::CViewContainer* const children = view->asViewContainer();
        LiveView live;
        live.view = view;
        live.rect = view->getViewSize();
        live.rect.offset(self.rect.left, self.rect.top);
        live.insideDrawer = self.insideDrawer;
        live.page = self.page;
        live.visible = self.visible && view->isVisible();
        if (const auto* const control = dynamic_cast<const VSTGUI::CControl*>(view)) {
            live.tag = control->getTag();
        }
        if (const auto* const drawer = dynamic_cast<const ::Seraphis::UI::DrawerContainer*>(view)) {
            REQUIRE(tree.drawer == nullptr);  // one drawer per editor
            tree.drawer = drawer;
            tree.drawerRect = live.rect;
            live.insideDrawer = true;
        } else if (holdsPages && children != nullptr) {
            const std::size_t page = tree.pages.size();
            REQUIRE(page < static_cast<std::size_t>(kPageCount));
            live.page = static_cast<int>(page);
            tree.pages.push_back(children);
        }
        tree.views.push_back(live);
        if (children != nullptr) {
            walk(*children, live, tree);
        }
    }
}

/// The root of the `editor` template: the frame's first child, below every overlay.
[[nodiscard]] VSTGUI::CViewContainer& templateRoot(VSTGUI::CFrame* frame) {
    REQUIRE(frame != nullptr);
    REQUIRE(frame->getNbViews() > 0);
    VSTGUI::CViewContainer* const root = frame->getView(0)->asViewContainer();
    REQUIRE(root != nullptr);
    return *root;
}

[[nodiscard]] LiveTree readTree(VSTGUI::CFrame* frame) {
    const VSTGUI::CViewContainer& root = templateRoot(frame);
    LiveTree tree;
    tree.area = root.getViewSize();
    LiveView surface;
    surface.rect = tree.area;
    surface.visible = root.isVisible();
    walk(root, surface, tree);
    REQUIRE(tree.drawer != nullptr);
    REQUIRE(tree.pages.size() == static_cast<std::size_t>(kPageCount));
    return tree;
}

// ==============================================================================
// Which view is which element
// ==============================================================================

[[nodiscard]] bool matches(const LiveView& live, const OracleElement& element) {
    if (live.insideDrawer == isOutsideDrawer(element) || live.page != drawerPageOf(element)) {
        return false;
    }
    const Presentation::ViewKey& key = element.key;
    return key.viewClass != nullptr ? key.viewClass(*live.view) : live.tag == key.controlTag;
}

/// The segment of the strip that a tab is.
[[nodiscard]] VSTGUI::CRect segmentRect(const LiveView& strip, int segment) {
    const auto* const bar = dynamic_cast<const Krate::Plugins::IconSegmentButton*>(strip.view);
    REQUIRE(bar != nullptr);
    const std::string names = bar->getSegmentNames();  // separated by commas
    REQUIRE(std::ranges::count(names, ',') == kPageCount - 1);
    const double width = strip.rect.getWidth() / kPageCount;
    VSTGUI::CRect rect = strip.rect;
    rect.left += width * segment;
    rect.right = rect.left + width;
    return rect;
}

/// DS9 in the test's own words: inside the drawer the part within it, outside it the part above its top edge. Empty
/// when nothing is left.
[[nodiscard]] VSTGUI::CRect cutByDrawer(const VSTGUI::CRect& rect, bool insideDrawer, const VSTGUI::CRect& drawer) {
    VSTGUI::CRect part = rect;
    if (insideDrawer) {
        part.left = std::max(part.left, drawer.left);
        part.top = std::max(part.top, drawer.top);
        part.right = std::min(part.right, drawer.right);
        part.bottom = std::min(part.bottom, drawer.bottom);
    } else {
        part.bottom = std::min(part.bottom, drawer.top);
    }
    return part.right > part.left && part.bottom > part.top ? part : VSTGUI::CRect();
}

struct LiveElement {
    const OracleElement* element = nullptr;
    VSTGUI::CView* view = nullptr;  // a tab: its strip
    VSTGUI::CRect rect;             // design coordinates
    VSTGUI::CRect shownPart;        // what the drawer leaves of it
    bool visible = false;           // by its page, wherever the drawer is
};

[[nodiscard]] LiveElement locate(const LiveTree& tree, const OracleElement& element) {
    INFO("the live view of " << element.id);
    const auto isIt = [&element](const LiveView& live) { return matches(live, element); };
    REQUIRE(std::ranges::count_if(tree.views, isIt) == 1);
    const LiveView& live = *std::ranges::find_if(tree.views, isIt);

    LiveElement located;
    located.element = &element;
    located.view = live.view;
    located.rect = element.type == ElementType::Tab ? segmentRect(live, element.segment) : live.rect;
    located.shownPart = cutByDrawer(located.rect, !isOutsideDrawer(element), tree.drawerRect);
    located.visible = live.visible;
    return located;
}

[[nodiscard]] LiveElement theElement(PresentationSession& session, std::string_view elementId, WhichEditor which) {
    INFO("the element " << elementId);
    const auto found = std::ranges::find(kOracleElements, elementId, &OracleElement::id);
    REQUIRE(found != kOracleElements.end());
    return locate(readTree(session.frame(which)), *found);
}

// ==============================================================================
// Overlays
// ==============================================================================

/// The frame's own children of one class, in child order.
template <class T>
[[nodiscard]] std::vector<T*> childrenOfFrame(const VSTGUI::CFrame* frame) {
    REQUIRE(frame != nullptr);
    std::vector<T*> found;
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        if (auto* const view = dynamic_cast<T*>(frame->getView(i))) {
            found.push_back(view);
        }
    }
    return found;
}

[[nodiscard]] bool sameRect(const VSTGUI::CRect& a, const VSTGUI::CRect& b) {
    return std::abs(a.left - b.left) <= kRectTolerance && std::abs(a.top - b.top) <= kRectTolerance &&
           std::abs(a.right - b.right) <= kRectTolerance && std::abs(a.bottom - b.bottom) <= kRectTolerance;
}

/// The style's name for what a highlight view draws. The one thing here that the plugin's own table answers.
[[nodiscard]] std::string styleOf(const Presentation::PresentationHighlightView& highlight) {
    const auto styles = Presentation::highlightStyles();
    const auto style = std::ranges::find(styles, highlight.look(), &Presentation::HighlightStyle::look);
    REQUIRE(style != styles.end());
    return std::string(style->name);
}

/// Which elements carry a drawn highlight, and its style: the one whose shown part it covers. Controls of different
/// pages can lie at the same place, so one on the selected page goes first.
[[nodiscard]] std::map<const LiveElement*, std::string> highlightedElements(const VSTGUI::CFrame* frame,
                                                                            const std::vector<LiveElement>& elements) {
    std::map<const LiveElement*, std::string> owners;
    for (const auto* highlight : childrenOfFrame<Presentation::PresentationHighlightView>(frame)) {
        if (!highlight->isVisible()) {
            continue;
        }
        const VSTGUI::CRect& rect = highlight->elementRect();
        const LiveElement* owner = nullptr;
        for (const LiveElement& element : elements) {
            if (sameRect(element.shownPart, rect) && !owners.contains(&element) &&
                (owner == nullptr || (element.visible && !owner->visible))) {
                owner = &element;
            }
        }
        INFO("a highlight at " << rect.left << ", " << rect.top << ", " << rect.right << ", " << rect.bottom
                               << " covers the shown part of no element");
        CHECK(owner != nullptr);
        if (owner != nullptr) {
            owners.emplace(owner, styleOf(*highlight));
        }
    }
    return owners;
}

[[nodiscard]] std::string tooltipTextOf(const VSTGUI::CView* view) {
    std::uint32_t size = 0;
    if (!view->getAttributeSize(VSTGUI::kCViewTooltipAttribute, size) || size == 0) {
        return {};
    }
    std::vector<char> text(static_cast<std::size_t>(size) + 1, '\0');
    std::uint32_t read = 0;
    if (!view->getAttribute(VSTGUI::kCViewTooltipAttribute, size, text.data(), read)) {
        return {};
    }
    return {text.data()};
}

void appendWithoutSpaces(std::string& out, const std::string& text) {
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c)) == 0) {
            out += c;
        }
    }
}

/// How far a tooltip box lies from its place at `part`: below or above it, left edges aligned, moved left only as far
/// as the right edge of the editor requires.
[[nodiscard]] double tooltipDistance(const VSTGUI::CRect& box, const VSTGUI::CRect& part, const VSTGUI::CRect& area) {
    const double left = std::min(part.left, area.right - box.getWidth());
    const double below = std::abs(box.top - (part.bottom + kTooltipGap));
    const double above = std::abs(box.bottom - (part.top - kTooltipGap));
    return std::abs(box.left - left) + std::min(below, above);
}

/// The element whose tooltip shows: its view has the same text (wrapping changes white space only). Of several with
/// that text, one on the selected page goes first, then the nearest. A segment bar replaces and removes its text while
/// the mouse passes over it (icon_segment_button.h, updateHoverTooltip), so a bar also owns a box that lies at its
/// place.
[[nodiscard]] const LiveElement* tooltipOwner(VSTGUI::CFrame* frame, const std::vector<LiveElement>& elements,
                                              const VSTGUI::CRect& area) {
    const Presentation::PresentationTooltipView* const tooltip = tooltipView(frame);
    if (tooltip == nullptr) {
        return nullptr;
    }
    std::string shownText;
    for (const std::string& line : tooltip->lines()) {
        appendWithoutSpaces(shownText, line);
    }
    const VSTGUI::CRect& box = tooltip->getViewSize();

    const LiveElement* owner = nullptr;
    double ownerDistance = 0.0;
    for (const LiveElement& element : elements) {
        if (!element.element->hasTooltip) {
            continue;
        }
        const double distance = tooltipDistance(box, element.shownPart, area);
        std::string text;
        appendWithoutSpaces(text, tooltipTextOf(element.view));
        const bool sameText = !text.empty() && text == shownText;
        const bool atItsBar = distance <= kTooltipSlack && element.visible &&
                              dynamic_cast<const Krate::Plugins::IconSegmentButton*>(element.view) != nullptr;
        if (!sameText && !atItsBar) {
            continue;
        }
        const bool better = owner == nullptr || (element.visible && !owner->visible) ||
                            (element.visible == owner->visible && distance < ownerDistance);
        if (better) {
            owner = &element;
            ownerDistance = distance;
        }
    }
    INFO("the tooltip shows the text of no element: " << shownText);
    CHECK(owner != nullptr);
    return owner;
}

// ==============================================================================
// Popups
// ==============================================================================

/// COptionMenu's own flag: true from the click until the pick or the dismissal is over. It is protected and has no
/// getter. Never instantiated.
struct MenuFlag : VSTGUI::COptionMenu {
    [[nodiscard]] static bool isOpen(const VSTGUI::COptionMenu& menu) { return menu.*(&MenuFlag::inPopup); }
};

[[nodiscard]] bool isPopupOpen(const VSTGUI::CFrame* frame, const LiveElement& popup) {
    if (!hasParameterTag(*popup.element)) {  // the Presets button, the only popup that is no menu
        return std::ranges::any_of(childrenOfFrame<Krate::Plugins::PresetBrowserView>(frame),
                                   [](const auto* browser) { return browser->isOpen(); });
    }
    const auto* const menu = dynamic_cast<const VSTGUI::COptionMenu*>(popup.view);
    REQUIRE(menu != nullptr);
    return frame->getModalView() != nullptr && MenuFlag::isOpen(*menu);
}

void collectLists(const VSTGUI::CViewContainer& container, std::vector<VSTGUI::CDataBrowser*>& lists) {
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const view = container.getView(i);
        if (view == nullptr) {
            continue;
        }
        if (auto* const list = dynamic_cast<VSTGUI::CDataBrowser*>(view)) {
            lists.push_back(list);
        } else if (const VSTGUI::CViewContainer* const children = view->asViewContainer()) {
            collectLists(*children, lists);
        }
    }
}

/// The list of the open menu. Held by the caller, because a key can remove it from the frame.
[[nodiscard]] VSTGUI::SharedPointer<VSTGUI::CDataBrowser> openMenuList(PresentationSession& session,
                                                                       WhichEditor which) {
    const VSTGUI::CFrame* const frame = session.frame(which);
    REQUIRE(frame != nullptr);
    const VSTGUI::CView* const modal = frame->getModalView();
    REQUIRE(modal != nullptr);
    const VSTGUI::CViewContainer* const container = modal->asViewContainer();
    REQUIRE(container != nullptr);
    std::vector<VSTGUI::CDataBrowser*> lists;
    collectLists(*container, lists);
    REQUIRE(lists.size() == 1);
    return VSTGUI::shared(lists.front());
}

void pressKey(VSTGUI::CDataBrowser& list, VSTGUI::VirtualKey key) {
    VSTGUI::KeyboardEvent event(VSTGUI::EventType::KeyDown);
    event.virt = key;
    list.dispatchEvent(event);
    const bool consumed = event.consumed;
    REQUIRE(consumed);
}

// ==============================================================================
// Pressing a control
// ==============================================================================

[[nodiscard]] VSTGUI::CControl& controlOf(PresentationSession& session, std::string_view elementId,
                                          WhichEditor which) {
    auto* const control = dynamic_cast<VSTGUI::CControl*>(viewOf(session, elementId, which));
    REQUIRE(control != nullptr);
    return *control;
}

/// What the mouse-down handlers of the handle, the strip and the Presets button do with their new value. Their listener
/// is the edit sub-controller, which sends no edit to the host for a session tag.
void press(VSTGUI::CControl& control, float value) {
    control.beginEdit();
    control.setValueNormalized(value);
    control.valueChanged();
    control.endEdit();
    control.invalid();
}

// ==============================================================================
// The walker's list
// ==============================================================================

using Krate::TestSupport::FrameListEntry;
using Krate::TestSupport::FrameWalk;
using Krate::TestSupport::ShownAs;

/// The views of the template that are no element (spec FR-015). Each is there exactly once in every editor.
void appendReasons(std::vector<FrameListEntry>& list) {
    list.push_back({.reason = "the version label: nothing to operate",
                    .isItsView = [](const VSTGUI::CView& view) {
                        return dynamic_cast<const Krate::Plugins::VersionLabel*>(&view) != nullptr;
                    }});
    list.push_back({.reason = "the update banner: it shows only when there is a newer version",
                    .isItsView = [](const VSTGUI::CView& view) {
                        return dynamic_cast<const Krate::Plugins::UpdateBannerView*>(&view) != nullptr;
                    }});
}

/// The frame's children above the template come and go, so each one that is there gets an entry of its own. A child of
/// another kind gets none, and the walker reports it.
void appendOverlayEntries(const VSTGUI::CFrame& frame, std::vector<FrameListEntry>& list) {
    const std::uint32_t count = frame.getNbViews();
    for (std::uint32_t i = 1; i < count; ++i) {  // 0 is the root of the template
        const VSTGUI::CView* const child = frame.getView(i);
        std::string_view reason;
        if (child != nullptr && isHighlightOverlay(*child)) {
            reason = "a highlight of the Presentation API, or its darkness";
        } else if (dynamic_cast<const Presentation::PresentationTooltipView*>(child) != nullptr) {
            reason = "a tooltip of the Presentation API";
        } else if (dynamic_cast<const Krate::Plugins::PresetBrowserView*>(child) != nullptr) {
            reason = "the preset browser: its button is the element";
        } else if (child != nullptr && child == frame.getModalView()) {
            reason = "the list of an open menu: the menu is the element";
        } else {
            continue;
        }
        list.push_back({.reason = reason,
                        .isItsView = [child](const VSTGUI::CView& view) { return &view == child; },
                        .skipBelow = true});
    }
}

}  // namespace

// ==============================================================================
// Class tests
// ==============================================================================

bool hasCloudViewClass(const VSTGUI::CView& view) {
    return dynamic_cast<const ::Seraphis::UI::CloudView*>(&view) != nullptr;
}
bool hasDrawerClass(const VSTGUI::CView& view) {
    return dynamic_cast<const ::Seraphis::UI::DrawerContainer*>(&view) != nullptr;
}
bool hasZoomMenuClass(const VSTGUI::CView& view) {
    return dynamic_cast<const Krate::Plugins::ZoomOptionMenu*>(&view) != nullptr;
}
bool hasUpdateButtonClass(const VSTGUI::CView& view) {
    return dynamic_cast<const Krate::Plugins::CheckForUpdatesButton*>(&view) != nullptr;
}

// ==============================================================================
// Reading the live editor
// ==============================================================================

VSTGUI::CView* viewOf(PresentationSession& session, std::string_view elementId, WhichEditor which) {
    return theElement(session, elementId, which).view;
}

VSTGUI::CRect expectedRect(PresentationSession& session, std::string_view elementId, WhichEditor which) {
    return theElement(session, elementId, which).rect;
}

VSTGUI::CRect expectedShownPart(PresentationSession& session, std::string_view elementId, WhichEditor which) {
    return theElement(session, elementId, which).shownPart;
}

std::optional<VSTGUI::CRect> expectedPartIfShown(PresentationSession& session, std::string_view elementId) {
    const LiveElement element = theElement(session, elementId, WhichEditor::First);
    return element.visible && !element.shownPart.isEmpty() ? std::optional(element.shownPart) : std::nullopt;
}

std::vector<VSTGUI::CRect> overlayRects(VSTGUI::CFrame* frame) {
    std::vector<VSTGUI::CRect> rects;
    for (const auto* highlight : childrenOfFrame<Presentation::PresentationHighlightView>(frame)) {
        if (highlight->isVisible()) {
            rects.push_back(highlight->elementRect());
        }
    }
    return rects;
}

bool isHighlightOverlay(const VSTGUI::CView& view) {
    return dynamic_cast<const Presentation::PresentationHighlightView*>(&view) != nullptr ||
           dynamic_cast<const Presentation::PresentationShadeView*>(&view) != nullptr;
}

std::size_t highlightOverlayCount(VSTGUI::CFrame* frame) {
    const std::vector<VSTGUI::CView*> children = childrenOfFrame<VSTGUI::CView>(frame);
    return static_cast<std::size_t>(
        std::ranges::count_if(children, [](const VSTGUI::CView* child) { return isHighlightOverlay(*child); }));
}

std::size_t overlayCount(VSTGUI::CFrame* frame) {
    return highlightOverlayCount(frame) + childrenOfFrame<Presentation::PresentationTooltipView>(frame).size();
}

Presentation::PresentationTooltipView* tooltipView(VSTGUI::CFrame* frame) {
    const auto tooltips = childrenOfFrame<Presentation::PresentationTooltipView>(frame);
    REQUIRE(tooltips.size() <= 1);
    return tooltips.empty() || !tooltips.front()->isVisible() ? nullptr : tooltips.front();
}

std::size_t browserCount(VSTGUI::CFrame* frame) {
    return childrenOfFrame<Krate::Plugins::PresetBrowserView>(frame).size();
}

Presentation::PresentationState readViews(PresentationSession& session, WhichEditor which) {
    VSTGUI::CFrame* const frame = session.frame(which);
    const LiveTree tree = readTree(frame);
    std::vector<LiveElement> elements;
    elements.reserve(kOracleElements.size());
    for (const OracleElement& element : kOracleElements) {
        elements.push_back(locate(tree, element));
    }
    const std::map<const LiveElement*, std::string> highlighted = highlightedElements(frame, elements);
    const LiveElement* const withTooltip = tooltipOwner(frame, elements, tree.area);

    Presentation::PresentationState state;  // without a selectedTab: every tab has a parent (DS2)
    std::vector<Presentation::ElementStateEntry> tooltips;
    for (const LiveElement& live : elements) {
        const OracleElement& element = *live.element;
        Presentation::ElementStateEntry entry;
        entry.elementId = std::string(element.id);
        entry.state.visible = live.visible;
        entry.state.available = live.visible;
        if (element.type == ElementType::Panel) {
            entry.state.expanded = tree.drawer->getViewSize() == ::Seraphis::UI::DrawerContainer::kOpenRect;
        } else if (element.type == ElementType::Tab) {
            entry.state.selected = tree.pages.at(static_cast<std::size_t>(element.segment))->isVisible();
        } else if (element.type == ElementType::Popup) {
            entry.state.open = isPopupOpen(frame, live);
        }
        if (const auto highlight = highlighted.find(&live); highlight != highlighted.end()) {
            entry.state.highlighted = Presentation::HighlightState{.style = highlight->second, .persistent = true};
        }
        if (element.hasTooltip) {
            Presentation::ElementStateEntry tooltip;
            tooltip.elementId = entry.elementId + ".tooltip";
            tooltip.state.visible = live.visible;
            tooltip.state.available = live.visible;
            tooltip.state.tooltipVisible = &live == withTooltip;
            tooltips.push_back(std::move(tooltip));
        }
        state.elements.push_back(std::move(entry));
    }
    std::ranges::move(tooltips, std::back_inserter(state.elements));
    return state;
}

FrameWalk walkLiveEditor(VSTGUI::CFrame& frame) {
    const LiveTree tree = readTree(&frame);
    std::map<const VSTGUI::CView*, const LiveView*> liveOf;
    for (const LiveView& live : tree.views) {
        liveOf.emplace(live.view, &live);
    }

    std::vector<FrameListEntry> list;
    std::deque<std::string> tooltipIds;  // the entries point into it
    for (const OracleElement& element : kOracleElements) {
        list.push_back({.elementId = element.id,
                        .parent = element.parent,
                        .isItsView =
                            [&liveOf, &element](const VSTGUI::CView& view) {
                                const auto live = liveOf.find(&view);
                                return live != liveOf.end() && matches(*live->second, element);
                            },
                        .shownAs = element.type == ElementType::Tab ? ShownAs::StripSegment : ShownAs::OwnView,
                        .segment = element.segment});
        if (element.hasTooltip) {
            const std::string& tooltipId = tooltipIds.emplace_back(std::string(element.id) + ".tooltip");
            list.push_back({.elementId = tooltipId, .parent = element.id, .shownAs = ShownAs::ParentTooltip});
        }
    }
    appendReasons(list);
    appendOverlayEntries(frame, list);

    FrameWalk walk = Krate::TestSupport::walkFrame(frame, list);
    for (Krate::TestSupport::WalkedView& walked : walk.views) {
        // A session tag is no parameter's.
        std::erase_if(walked.parameters, [](std::int32_t tag) { return tag >= ::Seraphis::UI::kSessionTagBase; });
    }
    return walk;
}

// ==============================================================================
// User-side changes
// ==============================================================================

void userPressHandle(PresentationSession& session, WhichEditor which) {
    VSTGUI::CControl& handle = controlOf(session, "drawer.handle", which);
    press(handle, handle.getValueNormalized() < 0.5F ? 1.0F : 0.0F);
}

void userPressTab(PresentationSession& session, int tab, WhichEditor which) {
    REQUIRE((tab >= 0 && tab < kPageCount));
    press(controlOf(session, "drawer.tab_switch", which), static_cast<float>(tab) / static_cast<float>(kPageCount - 1));
}

void userOpenMenu(PresentationSession& session, std::string_view elementId, WhichEditor which) {
    INFO("the user opens " << elementId);
    const LiveElement element = theElement(session, elementId, which);
    auto* const menu = dynamic_cast<VSTGUI::COptionMenu*>(element.view);
    REQUIRE(menu != nullptr);
    REQUIRE(element.element->type == ElementType::Popup);  // the zoom menu is none of the 14
    REQUIRE(element.visible);                              // a user cannot click what does not show
    REQUIRE_FALSE(element.shownPart.isEmpty());
    const VSTGUI::CFrame* const frame = session.frame(which);
    REQUIRE(frame->getPlatformFrame() != nullptr);                 // COptionMenu::popup asks it for the menu
    const bool opened = menu->popup([](VSTGUI::COptionMenu*) {});  // the pick reaches the listener without a callback
    REQUIRE(opened);
    REQUIRE(isPopupOpen(frame, element));
}

void userPickRow(PresentationSession& session, std::int32_t row, WhichEditor which) {
    INFO("the user picks row " << row);
    const VSTGUI::SharedPointer<VSTGUI::CDataBrowser> list = openMenuList(session, which);
    list->setSelectedRow(row);
    REQUIRE(list->getSelectedRow() == row);
    pressKey(*list, VSTGUI::VirtualKey::Return);
}

void userDismissMenu(PresentationSession& session, WhichEditor which) {
    const VSTGUI::SharedPointer<VSTGUI::CDataBrowser> list = openMenuList(session, which);
    pressKey(*list, VSTGUI::VirtualKey::Escape);
}

void userPressPresets(PresentationSession& session, WhichEditor which) {
    VSTGUI::CControl& button = controlOf(session, "header.preset_browser", which);
    press(button, 1.0F);
    button.setValueNormalized(0.0F);  // it springs back
}

// ==============================================================================
// Offscreen rendering
// ==============================================================================

namespace {

/// The frame's children, not the frame: they are in design coordinates, the frame's own transform is the zoom.
void drawChildren(VSTGUI::CFrame* frame, VSTGUI::CDrawContext& context, const std::optional<VSTGUI::CRect>& part) {
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const child = frame->getView(i);
        if (child == nullptr || !child->isVisible()) {
            continue;
        }
        VSTGUI::CRect rect = child->getViewSize();
        if (part.has_value()) {
            rect.bound(*part);
            if (rect.isEmpty()) {
                continue;
            }
        }
        const float alpha = context.getGlobalAlpha();
        context.setClipRect(rect);
        context.setGlobalAlpha(alpha * child->getAlphaValue());
        child->drawRect(&context, rect);
        context.setGlobalAlpha(alpha);
        context.resetClipRect();
    }
}

[[nodiscard]] VSTGUI::CRect onWholePixels(const VSTGUI::CRect& rect, double scale) {
    const auto snapped = [scale](double edge) { return std::round(edge * scale) / scale; };
    return {snapped(rect.left), snapped(rect.top), snapped(rect.right), snapped(rect.bottom)};
}

[[nodiscard]] RenderedFrame renderOnce(VSTGUI::CFrame* frame, double scale,
                                       const std::optional<VSTGUI::CRect>& partAgain) {
    const VSTGUI::CPoint size = templateRoot(frame).getViewSize().getSize();
    const auto bitmap = VSTGUI::renderBitmapOffscreen(size, scale, [&](VSTGUI::CDrawContext& context) {
        drawChildren(frame, context, std::nullopt);
        if (partAgain.has_value()) {
            drawChildren(frame, context, onWholePixels(*partAgain, scale));
        }
    });
    REQUIRE(bitmap.get() != nullptr);
    const auto access = VSTGUI::owned(VSTGUI::CBitmapPixelAccess::create(bitmap, false));
    REQUIRE(access.get() != nullptr);

    const std::uint32_t width = access->getBitmapWidth();
    const std::uint32_t height = access->getBitmapHeight();
    RenderedFrame rendered;
    rendered.width = static_cast<int>(width);
    rendered.height = static_cast<int>(height);
    rendered.scale = scale;
    rendered.pixels.reserve(static_cast<std::size_t>(width) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            access->setPosition(x, y);
            VSTGUI::CColor color;
            access->getColor(color);
            rendered.pixels.push_back(color);
        }
    }
    return rendered;
}

}  // namespace

// The GPU rasteriser is not exactly repeatable: of 12 renders of an editor that nothing touched, one had two
// antialiased edge pixels 3 levels off, and the next was as before (zoom 200 %). So a picture counts only when two
// renders in a row are equal in every pixel. What the editor really shows is in every render and is never dropped.
RenderedFrame renderFrame(VSTGUI::CFrame* frame, double scale, const std::optional<VSTGUI::CRect>& partAgain) {
    constexpr int kAttempts = 6;
    RenderedFrame previous = renderOnce(frame, scale, partAgain);
    for (int attempt = 1;; ++attempt) {
        INFO("no two equal renders in a row yet");
        REQUIRE(attempt < kAttempts);
        RenderedFrame next = renderOnce(frame, scale, partAgain);
        if (next.pixels == previous.pixels) {
            return next;
        }
        previous = std::move(next);
    }
}

VSTGUI::CColor pixelAt(const RenderedFrame& rendered, int x, int y) {
    INFO("pixel " << x << ", " << y << " of " << rendered.width << " x " << rendered.height);
    REQUIRE((x >= 0 && x < rendered.width && y >= 0 && y < rendered.height));
    const std::size_t index =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(rendered.width) + static_cast<std::size_t>(x);
    REQUIRE(index < rendered.pixels.size());
    return rendered.pixels[index];
}

}  // namespace SeraphisTest

#endif  // KRATE_PRESENTATION_API
