// The oracle of the presentation cases (presentation_oracle.h).
//
// The elements are read from the live view tree on every call: tabs, sections, then the controls, popups and regions in
// tree order (which is editor.uidesc order), then the tooltips. Control identifiers follow FR-013 from the sidecar
// (demo/metadata.json), so neither the plugin's row table nor its bindings are read.

#include "presentation_oracle.h"

#include "ui_tree_helpers.h"

#include "ui/adsr_display.h"
#include "ui/editor_zoom.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cparamdisplay.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

namespace ProfundumPluginTest {

namespace {

using Presentation::ElementType;
using ::Profundum::ViewClass;
using ::Profundum::ViewKeyKind;

constexpr std::int32_t kSessionTagBase = 9000;      // from here on a tag is a session tag, not a parameter
constexpr double kRectTolerance = 0.01;             // design units
constexpr double kTooltipGap = 2.0;                 // design units between an element and its tooltip
constexpr VSTGUI::CViewAttributeID kCustomViewName = 'uicv';  // UIViewFactory's attribute; it has no public name

constexpr std::string_view kPageStrip = "header.page_switch";
constexpr std::string_view kTabStrip = "advanced.tab_switch";
constexpr std::string_view kModulationContainer = "tab-modulation";
constexpr std::string_view kPresetBrowserPopup = "header.preset_browser";

struct OracleTab {
    std::string_view id;
    std::string_view parent;
    std::string_view strip;      // the region it is a segment of
    std::uint32_t segment;
    std::string_view container;  // the uidesc-label of what it shows
};

constexpr std::array<OracleTab, 5> kTabs{{
    {.id = "page.main", .parent = "", .strip = kPageStrip, .segment = 0, .container = "page-main"},
    {.id = "page.advanced", .parent = "", .strip = kPageStrip, .segment = 1, .container = "page-advanced"},
    {.id = "page.sections", .parent = "page.advanced", .strip = kTabStrip, .segment = 0, .container = "tab-sections"},
    {.id = "page.modulation", .parent = "page.advanced", .strip = kTabStrip, .segment = 1,
     .container = kModulationContainer},
    {.id = "page.settings", .parent = "page.advanced", .strip = kTabStrip, .segment = 2, .container = "tab-settings"},
}};

// ==============================================================================
// The live view tree
// ==============================================================================

struct LiveView {
    VSTGUI::CView* view = nullptr;
    VSTGUI::CRect rect;      // design coordinates
    std::string anchor;      // uidesc-label of the nearest labelled ancestor
    std::string label;       // its own uidesc-label
    std::string customName;  // its custom-view-name
    bool shown = false;      // itself and every ancestor visible
};

[[nodiscard]] std::string stringAttribute(const VSTGUI::CView* view, VSTGUI::CViewAttributeID id) {
    std::uint32_t size = 0;
    if (!view->getAttributeSize(id, size) || size == 0) {
        return {};
    }
    std::vector<char> text(static_cast<std::size_t>(size) + 1, '\0');
    std::uint32_t read = 0;
    if (!view->getAttribute(id, size, text.data(), read)) {
        return {};
    }
    return {text.data()};
}

void walk(const VSTGUI::CViewContainer& container, const VSTGUI::CPoint& origin, const std::string& anchor, bool shown,
          std::vector<LiveView>& out) {
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* view = container.getView(i);
        if (view == nullptr) {
            continue;
        }
        LiveView live;
        live.view = view;
        live.rect = view->getViewSize();
        live.rect.offset(origin.x, origin.y);
        live.anchor = anchor;
        live.label = stringAttribute(view, VSTGUI::UIViewCreator::ViewCreator::labelAttrID);
        live.customName = stringAttribute(view, kCustomViewName);
        live.shown = shown && view->isVisible();

        const VSTGUI::CPoint childOrigin = live.rect.getTopLeft();
        const std::string childAnchor = live.label.empty() ? anchor : live.label;
        const bool childShown = live.shown;
        out.push_back(std::move(live));
        if (const VSTGUI::CViewContainer* child = view->asViewContainer()) {
            walk(*child, childOrigin, childAnchor, childShown, out);
        }
    }
}

/// The root of the `editor` template: the frame's first child, below every overlay.
[[nodiscard]] VSTGUI::CViewContainer& templateRoot(VSTGUI::CFrame* frame) {
    REQUIRE(frame != nullptr);
    REQUIRE(frame->getNbViews() > 0);
    VSTGUI::CViewContainer* root = frame->getView(0)->asViewContainer();
    REQUIRE(root != nullptr);
    return *root;
}

[[nodiscard]] std::vector<LiveView> liveViews(VSTGUI::CFrame* frame) {
    const VSTGUI::CViewContainer& root = templateRoot(frame);
    std::vector<LiveView> views;
    walk(root, root.getViewSize().getTopLeft(), "", root.isVisible(), views);
    return views;
}

// ==============================================================================
// Which view is which element
// ==============================================================================

[[nodiscard]] bool hasClass(const VSTGUI::CView* view, ViewClass viewClass) {
    switch (viewClass) {
        case ViewClass::Container: return view->asViewContainer() != nullptr;
        case ViewClass::SegmentButton: return dynamic_cast<const VSTGUI::CSegmentButton*>(view) != nullptr;
        case ViewClass::OptionMenu: return dynamic_cast<const VSTGUI::COptionMenu*>(view) != nullptr;
        case ViewClass::TextButton: return dynamic_cast<const VSTGUI::CTextButton*>(view) != nullptr;
        case ViewClass::TextEdit: return dynamic_cast<const VSTGUI::CTextEdit*>(view) != nullptr;
        case ViewClass::TextLabel:
            return dynamic_cast<const VSTGUI::CTextLabel*>(view) != nullptr &&
                   dynamic_cast<const VSTGUI::CTextEdit*>(view) == nullptr;
        case ViewClass::CustomView: return true;  // its custom-view-name says which one it is
        default: return false;                    // no list of the oracle uses another class
    }
}

[[nodiscard]] bool matches(const LiveView& live, const OracleElement& element) {
    if (live.anchor != element.anchor || !hasClass(live.view, element.viewClass)) {
        return false;
    }
    switch (element.kind) {
        case ViewKeyKind::ControlTag:
        case ViewKeyKind::SessionTag: {
            const auto* control = dynamic_cast<const VSTGUI::CControl*>(live.view);
            return control != nullptr && control->getTag() == element.tag;
        }
        case ViewKeyKind::CustomView: return live.customName == element.name;
        case ViewKeyKind::Label: return !element.name.empty() && live.label == element.name;
    }
    return false;
}

/// The one live view of a list entry.
[[nodiscard]] const LiveView& theView(const std::vector<LiveView>& views, const OracleElement& element) {
    INFO("the live view of " << element.id);
    const auto isIt = [&element](const LiveView& live) { return matches(live, element); };
    REQUIRE(std::ranges::count_if(views, isIt) == 1);
    return *std::ranges::find_if(views, isIt);
}

/// The one live view with this uidesc-label.
[[nodiscard]] const LiveView& theLabelled(const std::vector<LiveView>& views, std::string_view label) {
    INFO("the live view labelled " << label);
    const auto isIt = [label](const LiveView& live) { return live.label == label; };
    REQUIRE(std::ranges::count_if(views, isIt) == 1);
    return *std::ranges::find_if(views, isIt);
}

[[nodiscard]] const OracleElement& theRegion(std::string_view id) {
    const auto found =
        std::ranges::find_if(kOracleRegions, [id](const OracleElement& region) { return region.id == id; });
    REQUIRE(found != kOracleRegions.end());
    return *found;
}

/// FR-013: the sidecar's semantic identifier of every parameter, by VST identifier, with '_' for '.'.
[[nodiscard]] std::map<std::int32_t, std::string> readParameterNames() {
    std::ifstream file(PROFUNDUM_DEMO_METADATA, std::ios::binary);
    REQUIRE(file.is_open());
    const nlohmann::json sidecar = nlohmann::json::parse(file, nullptr, false);
    REQUIRE(sidecar.is_object());
    REQUIRE(sidecar.at("schemaVersion").get<int>() == 1);
    std::map<std::int32_t, std::string> names;
    for (const nlohmann::json& parameter : sidecar.at("parameters")) {
        std::string name = parameter.at("id").get<std::string>();
        std::ranges::replace(name, '.', '_');
        names.emplace(parameter.at("vstId").get<std::int32_t>(), std::move(name));
    }
    return names;
}

[[nodiscard]] const std::string& parameterName(std::int32_t parameter) {
    static const std::map<std::int32_t, std::string> names = readParameterNames();
    INFO("parameter " << parameter);
    const auto found = names.find(parameter);
    REQUIRE(found != names.end());
    return found->second;
}

/// The section a bound control belongs to. The two sections of the MODULATION tab share one container (DS9).
[[nodiscard]] std::string_view sectionOf(const std::string& anchor, std::int32_t parameter) {
    if (anchor == kModulationContainer) {
        const bool morph = parameter >= static_cast<std::int32_t>(::Profundum::kMorphModSourceId) &&
                           parameter <= static_cast<std::int32_t>(::Profundum::kMorphModCycleSyncRateId);
        return morph ? "section.morph_modulation" : "section.motion";
    }
    INFO("the section of parameter " << parameter << " below " << anchor);
    const auto found = std::ranges::find_if(
        kOracleSections, [&anchor](const OracleElement& section) { return !anchor.empty() && section.name == anchor; });
    REQUIRE(found != kOracleSections.end());
    return found->id;
}

/// FR-013: `<area>.<parameter>`, the area being the section without its prefix.
[[nodiscard]] std::string controlId(const VSTGUI::CView* view, std::string_view section, std::int32_t parameter) {
    constexpr std::string_view kPrefix = "section.";
    std::string id(section.substr(kPrefix.size()));
    id += '.';
    if (dynamic_cast<const Krate::Plugins::ADSRDisplay*>(view) != nullptr) {
        return id + "amp_envelope_display";  // one view for seven parameters
    }
    id += parameterName(parameter);
    if (typeid(*view) == typeid(VSTGUI::CParamDisplay)) {
        id += "_readout";  // the value display beside a control of the same parameter
    }
    return id;
}

struct LiveElement {
    std::string id;
    ElementType type = ElementType::Region;
    std::string_view parent;
    VSTGUI::CView* view = nullptr;  // a tab: its strip; nullptr for the two DS9 sections
    VSTGUI::CRect rect;             // design coordinates
    bool shown = false;
};

[[nodiscard]] LiveElement tabElement(const std::vector<LiveView>& views, const OracleTab& tab) {
    const LiveView& strip = theView(views, theRegion(tab.strip));
    const auto* button = dynamic_cast<const VSTGUI::CSegmentButton*>(strip.view);
    REQUIRE(button != nullptr);
    const auto segments = static_cast<std::size_t>(
        std::ranges::count_if(kTabs, [&tab](const OracleTab& other) { return other.strip == tab.strip; }));
    REQUIRE(button->getSegments().size() == segments);
    const double width = strip.rect.getWidth() / static_cast<double>(segments);
    VSTGUI::CRect rect = strip.rect;
    rect.left += width * tab.segment;
    rect.right = rect.left + width;
    return {.id = std::string(tab.id),
            .type = ElementType::Tab,
            .parent = tab.parent,
            .view = strip.view,
            .rect = rect,
            .shown = strip.shown};
}

/// The element of a control, popup or region, or nullopt for a view that is none of them.
[[nodiscard]] std::optional<LiveElement> leafElement(const LiveView& live) {
    const auto element = [&live](std::string id, ElementType type, std::string_view parent) {
        return LiveElement{.id = std::move(id),
                           .type = type,
                           .parent = parent,
                           .view = live.view,
                           .rect = live.rect,
                           .shown = live.shown};
    };
    const auto isIt = [&live](const OracleElement& candidate) { return matches(live, candidate); };
    if (const auto region = std::ranges::find_if(kOracleRegions, isIt); region != kOracleRegions.end()) {
        return element(std::string(region->id), ElementType::Region, region->parent);
    }
    if (live.customName == "PresetBrowserButton") {
        return element(std::string(kPresetBrowserPopup), ElementType::Popup, "section.header");
    }
    const auto* control = dynamic_cast<const VSTGUI::CControl*>(live.view);
    if (control == nullptr || control->getTag() < 0 || control->getTag() >= kSessionTagBase) {
        return std::nullopt;
    }
    if (const auto menu = std::ranges::find_if(kOracleMenus, isIt); menu != kOracleMenus.end()) {
        return element(std::string(menu->id), ElementType::Popup, menu->parent);
    }
    const std::string_view section = sectionOf(live.anchor, control->getTag());
    return element(controlId(live.view, section, control->getTag()), ElementType::Control, section);
}

/// The union of the controls and popups of a section without a container of its own (DS9).
[[nodiscard]] VSTGUI::CRect unionOfChildren(const std::vector<LiveElement>& leaves, std::string_view section) {
    std::optional<VSTGUI::CRect> all;
    for (const LiveElement& leaf : leaves) {
        if (leaf.parent == section) {
            if (all.has_value()) {
                all->unite(leaf.rect);
            } else {
                all = leaf.rect;
            }
        }
    }
    REQUIRE(all.has_value());
    return all.value_or(VSTGUI::CRect());
}

[[nodiscard]] LiveElement sectionElement(const std::vector<LiveView>& views, const std::vector<LiveElement>& leaves,
                                         const OracleElement& section) {
    LiveElement element;
    element.id = std::string(section.id);
    element.type = ElementType::Section;
    element.parent = section.parent;
    if (section.name.empty()) {
        element.rect = unionOfChildren(leaves, section.id);
        element.shown = theLabelled(views, section.anchor).shown;
    } else {
        const LiveView& container = theView(views, section);
        element.view = container.view;
        element.rect = container.rect;
        element.shown = container.shown;
    }
    return element;
}

/// The 147 elements that are not tooltips, in schema order.
[[nodiscard]] std::vector<LiveElement> liveElements(const std::vector<LiveView>& views) {
    std::vector<LiveElement> leaves;
    for (const LiveView& live : views) {
        if (std::optional<LiveElement> leaf = leafElement(live); leaf.has_value()) {
            leaves.push_back(*std::move(leaf));
        }
    }
    const auto countOf = [&leaves](ElementType type) {
        return std::ranges::count_if(leaves, [type](const LiveElement& leaf) { return leaf.type == type; });
    };
    REQUIRE(countOf(ElementType::Control) == 96);
    REQUIRE(countOf(ElementType::Popup) == 14);
    REQUIRE(countOf(ElementType::Region) == 18);

    std::vector<LiveElement> elements;
    elements.reserve(kTabs.size() + kOracleSections.size() + leaves.size());
    for (const OracleTab& tab : kTabs) {
        elements.push_back(tabElement(views, tab));
    }
    for (const OracleElement& section : kOracleSections) {
        elements.push_back(sectionElement(views, leaves, section));
    }
    std::ranges::move(leaves, std::back_inserter(elements));

    std::set<std::string_view> identifiers;
    for (const LiveElement& element : elements) {
        INFO("two live views have the identifier " << element.id);
        REQUIRE(identifiers.insert(element.id).second);
    }
    return elements;
}

[[nodiscard]] LiveElement theElement(PresentationSession& session, std::string_view elementId) {
    std::vector<LiveElement> elements = liveElements(liveViews(session.frame()));
    const auto found = std::ranges::find_if(
        elements, [elementId](const LiveElement& element) { return element.id == elementId; });
    INFO("the element " << elementId);
    REQUIRE(found != elements.end());
    return std::move(*found);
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
        if (auto* view = dynamic_cast<T*>(frame->getView(i))) {
            found.push_back(view);
        }
    }
    return found;
}

[[nodiscard]] bool sameRect(const VSTGUI::CRect& a, const VSTGUI::CRect& b) {
    return std::abs(a.left - b.left) <= kRectTolerance && std::abs(a.top - b.top) <= kRectTolerance &&
           std::abs(a.right - b.right) <= kRectTolerance && std::abs(a.bottom - b.bottom) <= kRectTolerance;
}

/// Which elements carry a visible highlight view: the one with its rectangle, a shown one before a hidden one.
[[nodiscard]] std::set<const LiveElement*> highlightedElements(const VSTGUI::CFrame* frame,
                                                               const std::vector<LiveElement>& elements) {
    std::set<const LiveElement*> owners;
    for (const auto* highlight : childrenOfFrame<::Profundum::UI::PresentationHighlightView>(frame)) {
        if (!highlight->isVisible()) {
            continue;
        }
        const VSTGUI::CRect& rect = highlight->getViewSize();
        const LiveElement* owner = nullptr;
        for (const LiveElement& element : elements) {
            if (sameRect(element.rect, rect) && !owners.contains(&element) &&
                (owner == nullptr || (element.shown && !owner->shown))) {
                owner = &element;
            }
        }
        INFO("a highlight view at " << rect.left << ", " << rect.top << ", " << rect.right << ", " << rect.bottom
                                    << " is the rectangle of no element");
        CHECK(owner != nullptr);
        if (owner != nullptr) {
            owners.insert(owner);
        }
    }
    return owners;
}

void appendWithoutSpaces(std::string& out, const std::string& text) {
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c)) == 0) {
            out += c;
        }
    }
}

/// The element whose tooltip shows: its view has the same tooltip text (wrapping changes white space only); of several
/// with that text, the one the box lies at, a shown one before a hidden one.
[[nodiscard]] const LiveElement* tooltipOwner(VSTGUI::CFrame* frame, const std::vector<LiveElement>& elements) {
    const ::Profundum::UI::PresentationTooltipView* tooltip = tooltipView(frame);
    if (tooltip == nullptr) {
        return nullptr;
    }
    std::string shownText;
    for (const std::string& line : tooltip->lines()) {
        appendWithoutSpaces(shownText, line);
    }
    const VSTGUI::CRect& box = tooltip->getViewSize();
    const double rightmostLeft = Krate::Plugins::frameDesignRect(*frame).right - box.getWidth();
    const auto distanceTo = [&box, rightmostLeft](const VSTGUI::CRect& rect) {
        const double below = std::abs(box.top - (rect.bottom + kTooltipGap));
        const double above = std::abs(box.bottom - (rect.top - kTooltipGap));
        return std::abs(box.left - std::min(rect.left, rightmostLeft)) + std::min(below, above);
    };

    const LiveElement* owner = nullptr;
    for (const LiveElement& element : elements) {
        if (element.type == ElementType::Tab || element.type == ElementType::Section) {
            continue;  // no tooltip of their own
        }
        std::string text;
        appendWithoutSpaces(text, stringAttribute(element.view, VSTGUI::kCViewTooltipAttribute));
        if (text.empty() || text != shownText) {
            continue;
        }
        const bool better = owner == nullptr || (element.shown && !owner->shown) ||
                            (element.shown == owner->shown && distanceTo(element.rect) < distanceTo(owner->rect));
        if (better) {
            owner = &element;
        }
    }
    INFO("the tooltip shows the text of no element: " << shownText);
    CHECK(owner != nullptr);
    return owner;
}

// ==============================================================================
// Tabs and popups
// ==============================================================================

/// The tab's segment is the selected one, and of its group only the selected tab's container is visible. When strip and
/// containers disagree, no tab of the group counts as selected, so the difference shows.
[[nodiscard]] bool isTabSelected(const std::vector<LiveView>& views, const OracleTab& tab) {
    const auto* button = dynamic_cast<const VSTGUI::CSegmentButton*>(theView(views, theRegion(tab.strip)).view);
    REQUIRE(button != nullptr);
    const std::uint32_t selected = button->getSelectedSegment();
    const bool agree = std::ranges::all_of(kTabs, [&](const OracleTab& other) {
        return other.strip != tab.strip ||
               theLabelled(views, other.container).view->isVisible() == (other.segment == selected);
    });
    return agree && tab.segment == selected;
}

/// COptionMenu's own flag: true from the click until the pick or the dismissal is over. It is protected and has no
/// getter. Never instantiated.
struct MenuFlag : VSTGUI::COptionMenu {
    [[nodiscard]] static bool isOpen(const VSTGUI::COptionMenu& menu) { return menu.*(&MenuFlag::inPopup); }
};

[[nodiscard]] bool isPopupOpen(const VSTGUI::CFrame* frame, const LiveElement& popup) {
    if (popup.id == kPresetBrowserPopup) {
        return std::ranges::any_of(childrenOfFrame<Krate::Plugins::PresetBrowserView>(frame),
                                   [](const auto* browser) { return browser->isOpen(); });
    }
    const auto* menu = dynamic_cast<const VSTGUI::COptionMenu*>(popup.view);
    REQUIRE(menu != nullptr);
    return frame->getModalView() != nullptr && MenuFlag::isOpen(*menu);
}

void selectSegment(PresentationSession& session, std::string_view stripId, int segment) {
    auto* strip = dynamic_cast<VSTGUI::CSegmentButton*>(viewOf(session, stripId));
    REQUIRE(strip != nullptr);
    REQUIRE(segment >= 0);
    const auto index = static_cast<std::uint32_t>(segment);
    REQUIRE(index < strip->getSegments().size());
    strip->setSelectedSegment(index);  // what the strip's own mouse-down handler calls
}

/// The list of the open menu. Held by the caller, because a key can remove it from the frame.
[[nodiscard]] VSTGUI::SharedPointer<VSTGUI::CDataBrowser> openMenuList(PresentationSession& session) {
    REQUIRE(session.frame() != nullptr);
    VSTGUI::CView* modal = session.frame()->getModalView();
    REQUIRE(modal != nullptr);
    const std::vector<VSTGUI::CDataBrowser*> lists =
        collectViewsOfType<VSTGUI::CDataBrowser>(modal->asViewContainer());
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

}  // namespace

// ==============================================================================
// Reading the live editor
// ==============================================================================

VSTGUI::CView* viewOf(PresentationSession& session, std::string_view elementId) {
    return theElement(session, elementId).view;
}

VSTGUI::CRect expectedRect(PresentationSession& session, std::string_view elementId) {
    return theElement(session, elementId).rect;
}

std::vector<VSTGUI::CRect> overlayRects(VSTGUI::CFrame* frame) {
    std::vector<VSTGUI::CRect> rects;
    for (const auto* highlight : childrenOfFrame<::Profundum::UI::PresentationHighlightView>(frame)) {
        rects.push_back(highlight->getViewSize());
    }
    return rects;
}

std::size_t overlayCount(VSTGUI::CFrame* frame) {
    return childrenOfFrame<::Profundum::UI::PresentationHighlightView>(frame).size() +
           childrenOfFrame<::Profundum::UI::PresentationTooltipView>(frame).size();
}

::Profundum::UI::PresentationTooltipView* tooltipView(VSTGUI::CFrame* frame) {
    const auto tooltips = childrenOfFrame<::Profundum::UI::PresentationTooltipView>(frame);
    REQUIRE(tooltips.size() <= 1);
    return tooltips.empty() || !tooltips.front()->isVisible() ? nullptr : tooltips.front();
}

Presentation::PresentationState readViews(PresentationSession& session) {
    VSTGUI::CFrame* frame = session.frame();
    const std::vector<LiveView> views = liveViews(frame);
    const std::vector<LiveElement> elements = liveElements(views);
    const std::set<const LiveElement*> highlighted = highlightedElements(frame, elements);
    const LiveElement* const withTooltip = tooltipOwner(frame, elements);

    Presentation::PresentationState state;
    std::vector<Presentation::ElementStateEntry> tooltips;
    for (const LiveElement& element : elements) {
        Presentation::ElementStateEntry entry;
        entry.elementId = element.id;
        entry.state.visible = element.shown;
        entry.state.available = element.shown;
        if (highlighted.contains(&element)) {
            entry.state.highlighted = Presentation::HighlightState{.style = "demo_focus", .persistent = true};
        }
        if (element.type == ElementType::Tab) {
            const auto tab = std::ranges::find_if(kTabs, [&element](const OracleTab& t) { return t.id == element.id; });
            REQUIRE(tab != kTabs.end());
            const bool selected = isTabSelected(views, *tab);
            entry.state.selected = selected;
            if (selected && tab->parent.empty()) {
                state.selectedTab = element.id;
            }
        } else if (element.type != ElementType::Section) {
            if (element.type == ElementType::Popup) {
                entry.state.open = isPopupOpen(frame, element);
            }
            Presentation::ElementStateEntry tooltip;
            tooltip.elementId = element.id + ".tooltip";
            tooltip.state.visible = element.shown;
            tooltip.state.available = element.shown;
            tooltip.state.tooltipVisible = &element == withTooltip;
            tooltips.push_back(std::move(tooltip));
        }
        state.elements.push_back(std::move(entry));
    }
    std::ranges::move(tooltips, std::back_inserter(state.elements));
    REQUIRE(state.elements.size() == 275);
    return state;
}

// ==============================================================================
// User-side changes
// ==============================================================================

void userSelectPage(PresentationSession& session, int page) { selectSegment(session, kPageStrip, page); }

void userSelectTab(PresentationSession& session, int tab) { selectSegment(session, kTabStrip, tab); }

void userOpenMenu(PresentationSession& session, std::string_view elementId) {
    INFO("the user opens " << elementId);
    const LiveElement element = theElement(session, elementId);
    auto* menu = dynamic_cast<VSTGUI::COptionMenu*>(element.view);
    REQUIRE(menu != nullptr);
    REQUIRE(element.shown);                                      // a user cannot click what does not show
    REQUIRE(session.frame()->getPlatformFrame() != nullptr);     // COptionMenu::popup asks it for the menu
    const bool opened = menu->popup([](VSTGUI::COptionMenu*) {});  // the pick reaches the listener without a callback
    REQUIRE(opened);
    REQUIRE(isPopupOpen(session.frame(), element));
}

void userPickRow(PresentationSession& session, std::int32_t row) {
    INFO("the user picks row " << row);
    const VSTGUI::SharedPointer<VSTGUI::CDataBrowser> list = openMenuList(session);
    list->setSelectedRow(row);
    REQUIRE(list->getSelectedRow() == row);
    pressKey(*list, VSTGUI::VirtualKey::Return);
}

void userDismissMenu(PresentationSession& session) {
    const VSTGUI::SharedPointer<VSTGUI::CDataBrowser> list = openMenuList(session);
    pressKey(*list, VSTGUI::VirtualKey::Escape);
}

// ==============================================================================
// Offscreen rendering
// ==============================================================================

RenderedFrame renderFrame(VSTGUI::CFrame* frame, double scale) {
    const VSTGUI::CPoint size = templateRoot(frame).getViewSize().getSize();
    // The frame's children, not the frame: they are in design coordinates, the frame's own transform is the zoom.
    const auto bitmap = VSTGUI::renderBitmapOffscreen(size, scale, [frame](VSTGUI::CDrawContext& context) {
        const std::uint32_t count = frame->getNbViews();
        for (std::uint32_t i = 0; i < count; ++i) {
            VSTGUI::CView* child = frame->getView(i);
            if (child == nullptr || !child->isVisible()) {
                continue;
            }
            const VSTGUI::CRect rect = child->getViewSize();
            const float alpha = context.getGlobalAlpha();
            context.setClipRect(rect);
            context.setGlobalAlpha(alpha * child->getAlphaValue());
            child->drawRect(&context, rect);
            context.setGlobalAlpha(alpha);
            context.resetClipRect();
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

VSTGUI::CColor pixelAt(const RenderedFrame& rendered, int x, int y) {
    INFO("pixel " << x << ", " << y << " of " << rendered.width << " x " << rendered.height);
    REQUIRE((x >= 0 && x < rendered.width && y >= 0 && y < rendered.height));
    const std::size_t index =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(rendered.width) + static_cast<std::size_t>(x);
    REQUIRE(index < rendered.pixels.size());
    return rendered.pixels[index];
}

}  // namespace ProfundumPluginTest

#endif  // KRATE_PRESENTATION_API
