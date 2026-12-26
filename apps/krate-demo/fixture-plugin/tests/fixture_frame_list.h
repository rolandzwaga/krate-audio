#pragma once
// Krate Demo fixture tests: the short list for the frame walker, written by hand (specs/krate-demo-phase17 plan §3.15,
// §7.7 rule 2; tasks.md T100; FR-059). One entry per element (identifier, parent, how to find its view) and one entry
// with a reason per view that is no element. It includes the walker, VSTGUI and the standard library, and nothing of the
// fixture, so that what the walk finds is independent of the fixture's own element table.
//
// What the list expects of a walk:
//   - It covers every real child of every container (CViewContainer::forEachChild), hidden ones too. CScrollView's own
//     getNbViews / getView would leave out its scrollbars, which a user can operate.
//   - It asks each entry about each view, a container before its children. A headless frame gives its views no parent to
//     ask, so childOf() learns its view when the container is asked about.
//   - Nothing is open, highlighted or shown as a tooltip meanwhile: the overlays have no entry.

#include "presentation_frame_walker.h"

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace FrameList {

using ViewTest = std::function<bool(const VSTGUI::CView&)>;

// Where VSTGUI's view creator keeps `custom-view-name` (viewcreator.cpp:156-160). It has no public name.
inline constexpr VSTGUI::CViewAttributeID kCustomViewName = 'uicv';

// The view with this custom-view-name in the uidesc.
[[nodiscard]] inline ViewTest named(std::string_view name) {
    return [name](const VSTGUI::CView& view) {
        std::uint32_t size = 0;
        if (!view.getAttributeSize(kCustomViewName, size) || size != name.size() + 1)   // it ends with a 0
            return false;
        std::string text(size, '\0');
        std::uint32_t read = 0;
        return view.getAttribute(kCustomViewName, size, text.data(), read) && text.c_str() == name;
    };
}

[[nodiscard]] inline const VSTGUI::CView* childAt(const VSTGUI::CView& parent, std::size_t place) {
    const VSTGUI::CView* found = nullptr;
    if (const VSTGUI::CViewContainer* const container = parent.asViewContainer(); container != nullptr) {
        std::size_t next = 0;
        container->forEachChild([&found, &next, place](VSTGUI::CView* child) {
            if (next++ == place)
                found = child;
        });
    }
    return found;
}

// The child at this place, counted from 0, of the view that `isParent` finds.
[[nodiscard]] inline ViewTest childOf(ViewTest isParent, std::size_t place) {
    return [isParent = std::move(isParent), place,
            child = static_cast<const VSTGUI::CView*>(nullptr)](const VSTGUI::CView& view) mutable {
        if (isParent(view))
            child = childAt(view, place);
        return &view == child;
    };
}

} // namespace FrameList

// A new list for each walk: a test of childOf() remembers a view of the frame that it was asked about.
[[nodiscard]] inline std::vector<Krate::TestSupport::FrameListEntry> fixtureFrameList() {
    using FrameList::childOf;
    using FrameList::named;
    using FrameList::ViewTest;

    // What the uidesc does not name is found by its place in the container that builds it.
    const ViewTest pages = named("fixture.pages");
    const ViewTest controlsPage = childOf(pages, 0);
    const ViewTest aboutPage = childOf(pages, 1);
    const ViewTest tonePanel = childOf(controlsPage, 0);
    const ViewTest scrollArea = childOf(aboutPage, 0);
    const ViewTest scrolledContent = childOf(scrollArea, 0);

    return {
        // The nine elements.
        {.elementId = "main.controls_tab", .parent = "", .isItsView = named("main.controls_tab")},
        {.elementId = "main.about_tab", .parent = "", .isItsView = named("main.about_tab")},
        {.elementId = "main.header_section", .parent = "", .isItsView = named("main.header_section")},
        {.elementId = "controls.mode_popup", .parent = "main.controls_tab", .isItsView = named("controls.mode_popup")},
        {.elementId = "controls.gain_control",
         .parent = "main.controls_tab",
         .isItsView = named("controls.gain_control")},
        {.elementId = "controls.gain_control.tooltip",
         .parent = "controls.gain_control",
         .shownAs = Krate::TestSupport::ShownAs::ParentTooltip},
        {.elementId = "controls.tone_panel", .parent = "main.controls_tab", .isItsView = tonePanel},
        {.elementId = "about.scroll_area", .parent = "main.about_tab", .isItsView = scrollArea},
        {.elementId = "about.notes_region", .parent = "about.scroll_area", .isItsView = childOf(scrolledContent, 1)},

        // The views that are no element.
        {.reason = "the holder of the two pages", .isItsView = pages},
        {.reason = "the controls page: its tab is the element", .isItsView = controlsPage},
        {.reason = "the about page: its tab is the element", .isItsView = aboutPage},
        {.reason = "the panel's header: a click on it expands or collapses the panel, which is the element",
         .isItsView = childOf(tonePanel, 0)},
        {.reason = "what the panel shows while it is expanded: the panel is the element",
         .isItsView = childOf(tonePanel, 1)},
        {.reason = "the holder of the scrolled content", .isItsView = scrolledContent},
        {.reason = "a line of text in the scroll area: nothing to operate", .isItsView = childOf(scrolledContent, 0)},
        {.reason = "the empty place for a view above the scrolled content", .isItsView = childOf(scrollArea, 1)},
        {.reason = "the empty place for a view beside the scrolled content", .isItsView = childOf(scrollArea, 2)},
        {.reason = "the vertical scrollbar: scroll_to of the region moves the content",
         .isItsView = childOf(scrollArea, 3)},
        {.reason = "the horizontal scrollbar: never shown, the content is not wider than the area",
         .isItsView = childOf(scrollArea, 4)},
    };
}

} // namespace Krate::DemoFixture::Test
