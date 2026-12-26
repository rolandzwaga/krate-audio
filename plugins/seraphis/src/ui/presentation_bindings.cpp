// ==============================================================================
// Seraphis - which live view each element of the Presentation API is (Krate Demo Phase 13, plan sections 2.5, 3.8)
// ==============================================================================

#include "ui/presentation_bindings.h"

#if KRATE_PRESENTATION_API

#include "ui/cloud_view.h"
#include "ui/drawer_container.h"

// plugins/shared/src/ui
#include "ui/icon_segment_button.h"
#include "ui/preset_browser_view.h"
#include "ui/update_banner_view.h"
#include "ui/zoom_control_view.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace Seraphis::UI {

namespace {

using ContainerChain = std::vector<const VSTGUI::CViewContainer*>;  // from the frame's child down

/// What a key can ask about one live view.
struct WalkedView {
    VSTGUI::CView* view = nullptr;
    ContainerChain containers;
    ViewPlace place = ViewPlace::Surface;
    std::optional<std::int32_t> tag;  // controls only
};

template <class T>
[[nodiscard]] bool isA(const VSTGUI::CView& view) {
    return dynamic_cast<const T*>(&view) != nullptr;
}

/// The place and the chain are carried along, because a view of a frame without a window has no parent to ask.
/// `chain` holds the containers from the frame's child down to `container`; it is empty for the frame itself.
void walk(const VSTGUI::CViewContainer& container, ViewPlace place, ContainerChain& chain,
          std::vector<WalkedView>& out) {
    const bool isDrawer = isA<DrawerContainer>(container);
    std::uint8_t page = 0;  // the drawer's child containers are its pages, counted as DrawerContainer::tabPage does
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const view = container.getView(i);
        if (view == nullptr || isA<Krate::Plugins::PresetBrowserView>(*view)) {
            continue;  // nothing inside the preset browser is an element
        }
        const VSTGUI::CViewContainer* const child = view->asViewContainer();
        ViewPlace viewPlace = place;
        if (isA<DrawerContainer>(*view)) {
            viewPlace = ViewPlace::Drawer;
        } else if (isDrawer && child != nullptr) {
            viewPlace = static_cast<ViewPlace>(static_cast<std::uint8_t>(ViewPlace::Page0) + page);
            ++page;
        }
        WalkedView walked{.view = view, .containers = chain, .place = viewPlace, .tag = std::nullopt};
        if (const auto* const control = dynamic_cast<const VSTGUI::CControl*>(view); control != nullptr) {
            walked.tag = control->getTag();
        }
        out.push_back(std::move(walked));
        if (child != nullptr) {
            chain.push_back(child);
            walk(*child, viewPlace, chain, out);
            chain.pop_back();
        }
    }
}

[[nodiscard]] bool hasViewType(const VSTGUI::CView& view, ViewType type) {
    switch (type) {
        case ViewType::CloudView: return isA<CloudView>(view);
        case ViewType::DrawerContainer: return isA<DrawerContainer>(view);
        case ViewType::ZoomOptionMenu: return isA<Krate::Plugins::ZoomOptionMenu>(view);
        case ViewType::UpdateCheckButton: return isA<Krate::Plugins::CheckForUpdatesButton>(view);
        case ViewType::None: break;
    }
    return false;
}

[[nodiscard]] bool matches(const WalkedView& walked, const ViewKey& key) {
    if (walked.place != key.place) {
        return false;
    }
    switch (key.kind) {
        case ViewKeyKind::ControlTag:
        case ViewKeyKind::SessionTag: return walked.tag == key.tag;
        case ViewKeyKind::ViewType: return hasViewType(*walked.view, key.type);
    }
    return false;
}

/// The one view of a key; nullptr when no view or more than one matches.
[[nodiscard]] const WalkedView* theOnlyMatch(const std::vector<WalkedView>& views, const ViewKey& key) {
    const WalkedView* match = nullptr;
    for (const WalkedView& walked : views) {
        if (matches(walked, key)) {
            if (match != nullptr) {
                return nullptr;
            }
            match = &walked;
        }
    }
    return match;
}

/// 0 for a view that is no strip. The strip gives its segments out only as a list of names with commas between them.
[[nodiscard]] int segmentCount(const VSTGUI::CView& view) {
    const auto* const strip = dynamic_cast<const Krate::Plugins::IconSegmentButton*>(&view);
    if (strip == nullptr) {
        return 0;
    }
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

}  // namespace

PresentationBindings PresentationBindings::bind(VSTGUI::CFrame& frame, std::span<const PresentationRow> rows) {
    std::vector<WalkedView> views;
    ContainerChain chain;
    walk(frame, ViewPlace::Surface, chain, views);

    PresentationBindings bindings;
    for (const WalkedView& walked : views) {
        if (auto* const drawer = dynamic_cast<DrawerContainer*>(walked.view); drawer != nullptr) {
            bindings.drawer_ = drawer;
            bindings.drawerContainers_ = walked.containers;
            break;
        }
    }

    bindings.bound_.resize(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const PresentationRow& row = rows[i];
        const WalkedView* const match = theOnlyMatch(views, row.key);
        if (match == nullptr || (row.segment >= 0 && row.segment >= segmentCount(*match->view))) {
            continue;
        }
        bindings.bound_[i] = BoundView{.view = match->view,
                                       .containers = match->containers,
                                       .segment = row.segment,
                                       .insideDrawer = match->place != ViewPlace::Surface};
    }
    return bindings;
}

const BoundView* PresentationBindings::find(std::size_t row) const noexcept {
    if (row >= bound_.size()) {
        return nullptr;
    }
    const std::optional<BoundView>& bound = bound_[row];
    return bound.has_value() ? &*bound : nullptr;
}

DrawerContainer* PresentationBindings::drawer() const noexcept { return drawer_; }

VSTGUI::CRect PresentationBindings::liveRect(std::size_t row) const {
    const BoundView* const bound = find(row);
    if (bound == nullptr) {
        return {};
    }
    VSTGUI::CRect rect = designRect(*bound->view, bound->containers);
    if (bound->segment < 0) {
        return rect;
    }
    // By division, as IconSegmentButton::computeSegmentRects does; the strip does not give its rectangles out.
    const int segments = segmentCount(*bound->view);
    if (bound->segment >= segments) {
        return {};
    }
    const double width = rect.getWidth() / segments;
    rect.left += width * bound->segment;
    rect.right = rect.left + width;
    return rect;
}

VSTGUI::CRect PresentationBindings::shownPart(std::size_t row) const {
    if (drawer_ == nullptr) {
        return liveRect(row);  // nothing covers it
    }
    return shownPart(row, designRect(*drawer_, drawerContainers_));
}

VSTGUI::CRect PresentationBindings::shownPart(std::size_t row, const VSTGUI::CRect& drawerRect) const {
    const BoundView* const bound = find(row);
    if (bound == nullptr) {
        return {};
    }
    if (bound->view == drawer_) {
        return cutToShown(drawerRect, true, drawerRect);  // its size changes too, not only its place
    }
    VSTGUI::CRect rect = liveRect(row);
    if (bound->insideDrawer) {  // so there is a drawer
        const VSTGUI::CRect now = designRect(*drawer_, drawerContainers_);
        rect.offset(drawerRect.left - now.left, drawerRect.top - now.top);
    }
    return cutToShown(rect, bound->insideDrawer, drawerRect);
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

VSTGUI::CRect cutToShown(const VSTGUI::CRect& element, bool insideDrawer, const VSTGUI::CRect& drawer) noexcept {
    VSTGUI::CRect shown = element;
    if (insideDrawer) {
        shown.bound(drawer);
    } else {
        shown.bottom = std::min(shown.bottom, drawer.top);
    }
    return shown.isEmpty() ? VSTGUI::CRect() : shown;
}

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
