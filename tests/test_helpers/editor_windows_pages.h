// ==============================================================================
// Editor windows probe, part: the pages of the UIViewSwitchContainers
// ==============================================================================
// editor_windows_probe.h includes this file; a caller includes that one.
//
// A headless frame attaches no view, so a UIViewSwitchContainer stays empty and does not follow its control. The probe
// builds the pages with setCurrentViewIndex: a page event sets the parameters of the controls, and followControls() then
// shows in each window the page that they ask for. A tree that attachTree() has prepared follows by itself.
// ==============================================================================

// It includes this file again, after its types: so no #pragma once here.
#include "editor_windows_probe.h"  // NOLINT(misc-header-include-cycle) on purpose, see above

#ifndef KRATE_EDITOR_WINDOWS_PAGES_H
#define KRATE_EDITOR_WINDOWS_PAGES_H

#include "base/source/updatehandler.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/iviewlistener.h"
#include "vstgui/uidescription/uiviewswitchcontainer.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace Krate::TestSupport::EditorWindowsProbeDetail {

struct PageContainer {
    VSTGUI::UIViewSwitchContainer* container = nullptr;
    std::string path{};            ///< viewPath() of the container
    std::int32_t controlTag = -1;  ///< of the control that rules it, which is the ID of its parameter
    std::int32_t pages = 0;
};

/// A parameter and the normalized value that shows a page.
struct PageParameter {
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
};

/// One page of one container.
struct PageStep {
    std::string event{};                      ///< "page <path of the container> <index>"
    std::vector<PageParameter> parameters{};  ///< what shows it: of the outermost container first, its own last
};

// ------------------------------------------------------------------------------
// The containers and the controls that rule them
// ------------------------------------------------------------------------------

/// The views around a container, the frame first. A view that is not attached does not know its parent.
using ContainerChain = std::vector<VSTGUI::CViewContainer*>;

/// Calls `visit` for each container below `above.back()`, outer ones first, with the views around it in `above`. What
/// is inside a container comes after its visit, so also a page that the visit has built. It is left out when `visit`
/// returns false.
template <typename Visit>
void forEachPageContainer(ContainerChain& above, const Visit& visit) {
    for (VSTGUI::ViewIterator it(above.back()); *it != nullptr; ++it) {
        VSTGUI::CViewContainer* below = (*it)->asViewContainer();
        if (below == nullptr)
            continue;
        auto* container = viewAs<VSTGUI::UIViewSwitchContainer>(*below);
        if (container != nullptr && !visit(*container))
            continue;
        above.push_back(below);
        forEachPageContainer(above, visit);
        above.pop_back();
    }
}

/// The first control with `tag` in `parent`; with `deep` also below it.
[[nodiscard]] inline VSTGUI::CControl* findPageControl(const VSTGUI::CViewContainer& parent, std::int32_t tag,
                                                       bool deep) {
    for (VSTGUI::ViewIterator it(&parent); *it != nullptr; ++it) {
        if (auto* control = viewAs<VSTGUI::CControl>(**it)) {
            if (control->getTag() == tag)
                return control;
        } else if (const VSTGUI::CViewContainer* below = (*it)->asViewContainer(); deep && below != nullptr) {
            if (VSTGUI::CControl* found = findPageControl(*below, tag, deep))
                return found;
        }
    }
    return nullptr;
}

/// What a container follows. Without a control it follows nothing, in a host too.
struct PageSwitch {
    const VSTGUI::CControl* control = nullptr;
    std::int32_t tag = -1;
    std::int32_t pages = 0;
};

/// Finds the control as UIDescriptionViewSwitchController::switchContainerAttached() does: beside the container, then
/// beside each view around it, then anywhere in the window.
[[nodiscard]] inline PageSwitch pageSwitchOf(const ContainerChain& above,
                                             const VSTGUI::UIViewSwitchContainer& container) {
    PageSwitch result;
    auto* controller = dynamic_cast<VSTGUI::UIDescriptionViewSwitchController*>(container.getController());
    if (controller == nullptr)
        return result;
    std::string names;
    controller->getTemplateNames(names);
    if (!names.empty())
        result.pages = 1 + static_cast<std::int32_t>(std::count(names.begin(), names.end(), ','));
    result.tag = controller->getSwitchControlTag();
    if (result.tag == -1 || result.pages == 0)
        return result;
    for (auto parent = above.rbegin(); parent != above.rend() && result.control == nullptr; ++parent)
        result.control = findPageControl(**parent, result.tag, false);
    if (result.control == nullptr)
        result.control = findPageControl(*above.front(), result.tag, true);
    return result;
}

/// The page that the value of the control gives, by the rule of UIDescriptionViewSwitchController::valueChanged()
/// (vstgui/uidescription/uiviewswitchcontainer.cpp):
///   auto index = std::min (static_cast<int32_t> (norm * static_cast<float> (templateNames.size ())),
///                          static_cast<int32_t> (templateNames.size () - 1));
[[nodiscard]] inline std::int32_t pageOfControl(const PageSwitch& pageSwitch) {
    const float norm = pageSwitch.control->getValueNormalized();
    return std::min(static_cast<std::int32_t>(norm * static_cast<float>(pageSwitch.pages)), pageSwitch.pages - 1);
}

// ------------------------------------------------------------------------------
// Showing a page
// ------------------------------------------------------------------------------

/// Tells the editor that a page is gone, children first, as CViewContainer::removed() does for an attached one. Without
/// it the editor would keep the bound controls of the page and go on sending them values, although the sub-controllers
/// that listen to them died with the page.
inline void releasePage(VSTGUI::CFrame& frame, VSTGUI::CView& view) {
    if (const VSTGUI::CViewContainer* container = view.asViewContainer()) {
        for (VSTGUI::ViewIterator it(container); *it != nullptr; ++it)
            releasePage(frame, **it);
    }
    if (VSTGUI::IViewAddedRemovedObserver* editor = frame.getViewAddedRemovedObserver())
        editor->onViewRemoved(&frame, &view);
}

/// Shows page `index`. False when its template cannot be built; the container then keeps the page that it has.
[[nodiscard]] inline bool showPage(VSTGUI::CFrame& frame, VSTGUI::UIViewSwitchContainer& container,
                                   std::int32_t index) {
    const auto before = VSTGUI::shared(container.getView(0));
    container.setCurrentViewIndex(index);
    if (before.get() != nullptr && container.getView(0) != before.get())
        releasePage(frame, *before.get());
    return container.getCurrentViewIndex() == index;
}

inline void emptyContainer(VSTGUI::CFrame& frame, VSTGUI::UIViewSwitchContainer& container) {
    const auto before = VSTGUI::shared(container.getView(0));
    container.removeAll();
    if (before.get() != nullptr)
        releasePage(frame, *before.get());
}

// ------------------------------------------------------------------------------
// The pages of a window
// ------------------------------------------------------------------------------

/// The containers that the window has now, outer ones first, also those inside a page that is built.
[[nodiscard]] inline std::vector<PageContainer> findPages(VSTGUI::CFrame& frame) {
    std::vector<PageContainer> found;
    ContainerChain above{&frame};
    forEachPageContainer(above, [&](VSTGUI::UIViewSwitchContainer& container) {
        const PageSwitch pageSwitch = pageSwitchOf(above, container);
        found.push_back({.container = &container,
                         .path = viewPath(frame, container),
                         .controlTag = pageSwitch.tag,
                         .pages = pageSwitch.pages});
        return true;
    });
    return found;
}

/// Shows in each container the page that the value of its control gives, also in those that this builds. A container
/// whose page cannot be built is left empty, so that findEmptyPages() reports it.
inline void followControls(VSTGUI::CFrame& frame) {
    bool changed = true;
    while (changed) {
        changed = false;
        ContainerChain above{&frame};
        forEachPageContainer(above, [&](VSTGUI::UIViewSwitchContainer& container) {
            const PageSwitch pageSwitch = pageSwitchOf(above, container);
            if (pageSwitch.control == nullptr)
                return true;
            const std::int32_t page = pageOfControl(pageSwitch);
            if (container.getCurrentViewIndex() == page)
                return true;
            if (showPage(frame, container, page))
                changed = true;
            else
                emptyContainer(frame, container);
            return true;
        });
        // The controls of a new page get their values through the queue, and one of them may rule a container.
        if (changed)
            Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    }
}

/// buildAllPages() for the containers below `above.back()`, which `parameters` show.
inline void buildPagesBelow(VSTGUI::CFrame& frame, ContainerChain& above, const std::vector<PageParameter>& parameters,
                            std::vector<PageStep>& steps) {
    forEachPageContainer(above, [&](VSTGUI::UIViewSwitchContainer& container) {
        const PageSwitch pageSwitch = pageSwitchOf(above, container);
        if (pageSwitch.control == nullptr)
            return true;  // no parameter shows its pages, so it stays as it is
        const std::string path = viewPath(frame, container);
        for (std::int32_t page = 0; page < pageSwitch.pages; ++page) {
            // The value of entry `page` in a list with one entry per page.
            const double value = pageSwitch.pages > 1 ? static_cast<double>(page) / (pageSwitch.pages - 1) : 0.0;
            PageStep step{.event = "page " + path + ' ' + std::to_string(page), .parameters = parameters};
            step.parameters.push_back({.id = static_cast<Steinberg::Vst::ParamID>(pageSwitch.tag), .value = value});
            steps.push_back(step);
            if (!showPage(frame, container, page))
                continue;  // at this step followControls() leaves the container empty
            above.push_back(&container);
            buildPagesBelow(frame, above, step.parameters, steps);
            above.pop_back();
        }
        return false;
    });
}

/// Builds every page of every container once, also of a container inside a page, and returns them. Leaves each
/// container on the page of its control.
[[nodiscard]] inline std::vector<PageStep> buildAllPages(VSTGUI::CFrame& frame) {
    std::vector<PageStep> steps;
    ContainerChain above{&frame};
    buildPagesBelow(frame, above, {}, steps);
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    followControls(frame);
    return steps;
}

/// One page_not_built for each container without a view, with kind and path. A page whose template has no views is
/// built: the template is itself the view of the container.
[[nodiscard]] inline std::vector<EditorWindowsFinding> findEmptyPages(VSTGUI::CFrame& frame) {
    std::vector<EditorWindowsFinding> findings;
    ContainerChain above{&frame};
    forEachPageContainer(above, [&](VSTGUI::UIViewSwitchContainer& container) {
        if (container.getNbViews() == 0)
            findings.push_back({.kind = "page_not_built", .path = viewPath(frame, container)});
        return true;
    });
    return findings;
}

// ------------------------------------------------------------------------------
// A tree that follows by itself
// ------------------------------------------------------------------------------

/// Switches the page animation off, also in the containers that a later page brings: no timer runs in a test, so an
/// animated change would never end.
class InstantPages final : public VSTGUI::ViewContainerListenerAdapter, public VSTGUI::ViewListenerAdapter {
public:
    /// The containers in `view`, and `view` itself.
    void add(VSTGUI::CView& view) {
        if (auto* container = dynamic_cast<VSTGUI::UIViewSwitchContainer*>(&view)) {
            container->setAnimationTime(0);
            container->registerViewContainerListener(this);
            container->registerViewListener(this);
        }
        if (const VSTGUI::CViewContainer* below = view.asViewContainer()) {
            for (VSTGUI::ViewIterator it(below); *it != nullptr; ++it)
                add(**it);
        }
    }

    /// Comes before the new page is attached, so before its own containers show a page.
    void viewContainerViewAdded(VSTGUI::CViewContainer* /*container*/, VSTGUI::CView* view) override { add(*view); }

    void viewWillDelete(VSTGUI::CView* view) override {
        view->unregisterViewListener(this);
        if (VSTGUI::CViewContainer* container = view->asViewContainer())
            container->unregisterViewContainerListener(this);
    }
};

/// Attaches the template by hand, so that its containers follow their controls as in a host. Only for a tree whose
/// containers were never stepped: a stepped one would stay empty. For the named cases and the popups; case 1 never uses
/// it, it steps the containers with followControls().
inline void attachTree(VSTGUI::CFrame& frame) {
    static InstantPages instantPages;  // holds nothing; the containers of every window refer to it
    VSTGUI::CView* root = frame.getView(0);
    instantPages.add(*root);
    root->attached(&frame);
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
}

} // namespace Krate::TestSupport::EditorWindowsProbeDetail

#endif
