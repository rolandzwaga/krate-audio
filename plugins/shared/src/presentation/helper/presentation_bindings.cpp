// ==============================================================================
// Presentation helper - which live view each row is, and what of it shows (Krate Demo Phase 17, plan section 3.7)
// ==============================================================================

#include "presentation/helper/presentation_bindings.h"

#include "ui/icon_segment_button.h"  // plugins/shared/src/ui

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

// Where VSTGUI's view creator keeps `custom-view-name` (viewcreator.cpp:156-160). It has no public name.
constexpr VSTGUI::CViewAttributeID kCustomViewNameAttributeId = 'uicv';

using ContainerChain = std::vector<const VSTGUI::CViewContainer*>;  // from the frame's child down

/// What a key can ask about one live view.
struct WalkedView {
    VSTGUI::CView* view = nullptr;
    ContainerChain containers;
    std::optional<std::int32_t> tag;  // controls only
    std::string customViewName;
    std::string label;           // its own uidesc-label
    std::string enclosingLabel;  // uidesc-label of the nearest labelled ancestor
};

[[nodiscard]] std::string readStringAttribute(const VSTGUI::CView& view, VSTGUI::CViewAttributeID id) {
    std::uint32_t size = 0;
    if (!view.getAttributeSize(id, size) || size == 0) {
        return {};
    }
    std::string text(size, '\0');
    std::uint32_t read = 0;
    if (!view.getAttribute(id, size, text.data(), read)) {
        return {};
    }
    text.resize(text.find_last_not_of('\0') + 1);  // the stored text ends with a zero
    return text;
}

/// The chain and the nearest label are carried along, because a view of a frame without a window has no parent to ask.
/// `chain` holds the containers from the frame's child down to `container`; it is empty for the frame itself.
void walkViews(const VSTGUI::CViewContainer& container, const std::string& enclosingLabel,
               const VSTGUI::CView* skipBelow, ContainerChain& chain, std::vector<WalkedView>& out) {
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const view = container.getView(i);
        if (view == nullptr) {
            continue;
        }
        WalkedView walked{.view = view,
                          .containers = chain,
                          .tag = std::nullopt,
                          .customViewName = readStringAttribute(*view, kCustomViewNameAttributeId),
                          .label = readStringAttribute(*view, VSTGUI::UIViewCreator::ViewCreator::labelAttrID),
                          .enclosingLabel = enclosingLabel};
        if (const auto* const control = dynamic_cast<const VSTGUI::CControl*>(view); control != nullptr) {
            walked.tag = control->getTag();
        }
        const std::string labelBelow = walked.label.empty() ? enclosingLabel : walked.label;
        out.push_back(std::move(walked));
        const VSTGUI::CViewContainer* const child = view->asViewContainer();
        if (child != nullptr && view != skipBelow) {
            chain.push_back(child);
            walkViews(*child, labelBelow, skipBelow, chain, out);
            chain.pop_back();
        }
    }
}

/// Which of the child containers of `container` this one is, counted from 0. Other child views do not count.
[[nodiscard]] int childContainerNumber(const VSTGUI::CViewContainer& container, const VSTGUI::CViewContainer& child) {
    int number = 0;
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        const VSTGUI::CView* const view = container.getView(i);
        if (view == &child) {
            break;
        }
        if (view != nullptr && view->asViewContainer() != nullptr) {
            ++number;
        }
    }
    return number;
}

[[nodiscard]] bool liesInside(const WalkedView& walked, const EnclosingPlace& place) {
    if (!place.label.empty() && walked.enclosingLabel != place.label) {
        return false;
    }
    if (place.container == nullptr) {
        return place.childOfContainer < 0 && !place.outsideContainer;  // both mean nothing without a container
    }
    const ContainerChain& chain = walked.containers;
    const auto container = std::ranges::find_if(
        chain, [&place](const VSTGUI::CViewContainer* candidate) { return place.container(*candidate); });
    if (container == chain.end() || place.outsideContainer) {
        return container == chain.end() && place.outsideContainer;
    }
    if (place.childOfContainer < 0) {
        return true;
    }
    const auto child = container + 1;
    return child != chain.end() && childContainerNumber(**container, **child) == place.childOfContainer;
}

[[nodiscard]] bool isEmptyKey(const ViewKey& key) {
    return key.controlTag == kNoTag && key.customViewName.empty() && key.label.empty() && key.inside.label.empty() &&
           key.inside.container == nullptr && key.viewClass == nullptr;
}

/// Every part of the key that is set must hold.
[[nodiscard]] bool fitsKey(const WalkedView& walked, const ViewKey& key) {
    return (key.controlTag == kNoTag || walked.tag == key.controlTag) &&
           (key.customViewName.empty() || walked.customViewName == key.customViewName) &&
           (key.label.empty() || walked.label == key.label) && liesInside(walked, key.inside) &&
           (key.viewClass == nullptr || key.viewClass(*walked.view));
}

/// The one view of a key; nullptr when no view or more than one fits.
[[nodiscard]] const WalkedView* theOnlyMatch(const std::vector<WalkedView>& views, const ViewKey& key) {
    if (isEmptyKey(key)) {
        return nullptr;
    }
    const WalkedView* match = nullptr;
    for (const WalkedView& walked : views) {
        if (fitsKey(walked, key)) {
            if (match != nullptr) {
                return nullptr;
            }
            match = &walked;
        }
    }
    return match;
}

/// 0 for a view that is no strip.
[[nodiscard]] int segmentCount(const VSTGUI::CView& view) {
    if (const auto* const button = dynamic_cast<const VSTGUI::CSegmentButton*>(&view); button != nullptr) {
        return static_cast<int>(button->getSegments().size());
    }
    const auto* const strip = dynamic_cast<const IconSegmentButton*>(&view);
    if (strip == nullptr) {
        return 0;
    }
    // This one gives its segments out only as a list of names with commas between them.
    const std::string names = strip->getSegmentNames();
    return names.empty() ? 0 : static_cast<int>(std::ranges::count(names, ',')) + 1;
}

/// Zoom and content scale are in the frame's transform, so the coordinates of its children are design coordinates.
[[nodiscard]] VSTGUI::CRect designRect(const VSTGUI::CView& view, const ContainerChain& containers) {
    VSTGUI::CRect rect = view.getViewSize();
    for (const VSTGUI::CViewContainer* const container : containers) {
        const VSTGUI::CRect& outer = container->getViewSize();
        rect.offset(outer.left, outer.top);
    }
    return rect;
}

/// By division: a CSegmentButton's own rectangles are empty until it is attached, and an IconSegmentButton does not
/// give its rectangles out. Empty when the strip has no such segment (any more).
[[nodiscard]] VSTGUI::CRect segmentRect(const VSTGUI::CRect& strip, int segment, int segments) {
    if (segment >= segments) {
        return {};
    }
    VSTGUI::CRect rect = strip;
    rect.left = strip.left + (strip.getWidth() * segment / segments);
    rect.right = strip.left + (strip.getWidth() * (segment + 1) / segments);  // so the last one ends with the strip
    return rect;
}

/// True for `outer` itself too.
[[nodiscard]] bool isRowInside(const ElementModel& model, std::size_t row, std::size_t outer) {
    for (std::optional<std::size_t> at = row; at.has_value(); at = model.parentRow(*at)) {
        if (*at == outer) {
            return true;
        }
    }
    return false;
}

}  // namespace

struct PresentationBindings::Internals {
    /// nullptr = not bound.
    [[nodiscard]] static const BoundView* boundView(const PresentationBindings& bindings, std::size_t row) noexcept {
        if (row >= bindings.bound_.size()) {
            return nullptr;
        }
        const std::optional<BoundView>& bound = bindings.bound_[row];
        return bound.has_value() ? &*bound : nullptr;
    }

    /// Adds a bound row to the composite it is a child of, and to a composite around that one.
    static void addToComposites(PresentationBindings& bindings, std::size_t row) {
        for (std::optional<std::size_t> parent = bindings.model_->parentRow(row);
             parent.has_value() && bindings.rows_[*parent].rect == RectSource::UnionOfChildren;
             parent = bindings.model_->parentRow(*parent)) {
            std::optional<BoundView>& composite = bindings.bound_[*parent];
            if (!composite.has_value()) {
                composite.emplace();
            }
            composite->children.push_back(row);
        }
    }

    /// True when the row's view lies inside the panel's view, or the table puts the row below the panel; for the panel
    /// itself too. A plugin's table can leave out the parent of an element that its editor keeps inside a panel.
    [[nodiscard]] static bool liesInPanel(const PresentationBindings& bindings, std::size_t row, std::size_t panel) {
        if (isRowInside(*bindings.model_, row, panel)) {
            return true;
        }
        const BoundView* const bound = boundView(bindings, row);
        const VSTGUI::CView* const panelView = bindings.viewOfRow(panel);
        if (bound == nullptr || panelView == nullptr) {
            return false;
        }
        if (bound->view == nullptr) {  // a composite, so it has children
            return std::ranges::all_of(bound->children, [&bindings, panel](std::size_t child) {
                return liesInPanel(bindings, child, panel);
            });
        }
        return std::ranges::any_of(bound->containers, [panelView](const VSTGUI::CViewContainer* container) {
            return container == panelView;
        });
    }

    /// The panel an element moves with: the innermost it lies in. Of two such panels the inner one lies in the outer.
    [[nodiscard]] static std::optional<std::size_t> panelHolding(const PresentationBindings& bindings,
                                                                 std::size_t row) {
        std::optional<std::size_t> innermost = bindings.model_->panelAround(row);
        for (const std::size_t panel : bindings.model_->panels()) {
            if (liesInPanel(bindings, row, panel) &&
                (!innermost.has_value() || liesInPanel(bindings, panel, *innermost))) {
                innermost = panel;
            }
        }
        return innermost;
    }
};

PresentationBindings PresentationBindings::bindRows(VSTGUI::CFrame& frame, const ElementModel& model,
                                                    std::span<const ElementRow> rows, const VSTGUI::CView* skipBelow) {
    std::vector<WalkedView> views;
    ContainerChain chain;
    walkViews(frame, "", skipBelow, chain, views);

    PresentationBindings bindings;
    bindings.model_ = &model;
    bindings.rows_ = rows;
    bindings.bound_.resize(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const ElementRow& row = rows[i];
        if (row.rect == RectSource::UnionOfChildren) {
            continue;  // its children bind it
        }
        const WalkedView* const match = theOnlyMatch(views, row.key);
        if (match == nullptr) {
            continue;
        }
        const bool isSegment = row.rect == RectSource::StripSegment;
        if (isSegment && (row.segment < 0 || row.segment >= segmentCount(*match->view))) {
            continue;
        }
        bindings.bound_[i] = BoundView{.view = match->view,
                                       .containers = match->containers,
                                       .segment = isSegment ? row.segment : -1,
                                       .children = {}};
        Internals::addToComposites(bindings, i);
    }
    return bindings;
}

bool PresentationBindings::isBound(std::size_t row) const noexcept {
    return Internals::boundView(*this, row) != nullptr;
}

VSTGUI::CView* PresentationBindings::viewOfRow(std::size_t row) const noexcept {
    const BoundView* const bound = Internals::boundView(*this, row);
    return bound == nullptr ? nullptr : bound->view;
}

VSTGUI::CRect PresentationBindings::liveRect(std::size_t row) const {
    const BoundView* const bound = Internals::boundView(*this, row);
    if (bound == nullptr) {
        return {};
    }
    if (bound->view != nullptr) {
        const VSTGUI::CRect rect = designRect(*bound->view, bound->containers);
        return bound->segment < 0 ? rect : segmentRect(rect, bound->segment, segmentCount(*bound->view));
    }
    VSTGUI::CRect all;
    for (const std::size_t child : bound->children) {
        const VSTGUI::CRect rect = liveRect(child);
        if (rect.isEmpty()) {
            continue;  // it would only pull the union to its place
        }
        if (all.isEmpty()) {
            all = rect;
        } else {
            all.unite(rect);
        }
    }
    return all;
}

ShownPart PresentationBindings::shownPart(std::size_t row, const EditorAdapter& adapter,
                                          const std::vector<bool>& expanded) const {
    if (!isBound(row)) {
        return {};
    }
    const std::span<const std::size_t> panels = model_->panels();  // rows, in drawing order
    const auto areaOf = [&](std::size_t panel) {
        return adapter.panelArea(model_->rows()[panels[panel]].id, expanded[panel]);
    };

    VSTGUI::CRect rect = liveRect(row);
    std::size_t above = 0;  // the panels from here on are drawn above the element
    const bool isPanel = rows_[row].type == ElementType::Panel;
    if (const std::optional<std::size_t> own = isPanel ? row : Internals::panelHolding(*this, row);
        own.has_value()) {
        const auto panel = static_cast<std::size_t>(std::ranges::find(panels, *own) - panels.begin());
        const VSTGUI::CRect area = areaOf(panel);
        if (isPanel) {
            rect = area;  // its size can change too, not only its place
        } else {
            const std::string_view id = model_->rows()[*own].id;
            const VSTGUI::CRect now =
                isBound(*own) ? liveRect(*own) : adapter.panelArea(id, adapter.panelIsExpanded(id));
            rect.offset(area.left - now.left, area.top - now.top);
            rect.bound(area);
        }
        above = panel + 1;
    }

    bool served = true;
    for (std::size_t panel = above; panel < panels.size() && !rect.isEmpty(); ++panel) {
        if (Internals::liesInPanel(*this, row, panels[panel])) {
            continue;
        }
        if (const std::optional<VSTGUI::CRect> rest = cutAway(rect, areaOf(panel)); rest.has_value()) {
            rect = *rest;
        } else {
            served = false;  // unless a panel further up covers the whole element
        }
    }
    if (rect.isEmpty()) {
        return {};
    }
    return served ? ShownPart{.rect = rect, .served = true} : ShownPart{.rect = {}, .served = false};
}

std::vector<std::size_t> PresentationBindings::unboundRows() const {
    std::vector<std::size_t> rows;
    for (std::size_t row = 0; row < bound_.size(); ++row) {
        if (!bound_[row].has_value()) {
            rows.push_back(row);
        }
    }
    return rows;
}

std::optional<VSTGUI::CRect> cutAway(const VSTGUI::CRect& element, const VSTGUI::CRect& panel) noexcept {
    const VSTGUI::CRect overlap(std::max(element.left, panel.left), std::max(element.top, panel.top),
                                std::min(element.right, panel.right), std::min(element.bottom, panel.bottom));
    if (overlap.isEmpty()) {
        return element;
    }
    const bool atLeft = overlap.left <= element.left;
    const bool atTop = overlap.top <= element.top;
    const bool atRight = overlap.right >= element.right;
    const bool atBottom = overlap.bottom >= element.bottom;
    VSTGUI::CRect rest = element;
    if (atLeft && atRight && atTop && atBottom) {
        return VSTGUI::CRect();
    }
    if (atLeft && atRight && atTop) {
        rest.top = overlap.bottom;
    } else if (atLeft && atRight && atBottom) {
        rest.bottom = overlap.top;
    } else if (atTop && atBottom && atLeft) {
        rest.left = overlap.right;
    } else if (atTop && atBottom && atRight) {
        rest.right = overlap.left;
    } else {
        return std::nullopt;  // a corner, a strip through the middle, a notch or a hole
    }
    return rest;
}

}  // namespace Krate::Plugins::Presentation
