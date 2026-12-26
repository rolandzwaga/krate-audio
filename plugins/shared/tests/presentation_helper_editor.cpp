// The made-up editor of the presentation helper's cases (presentation_helper_editor.h).

#include "presentation_helper_editor.h"

#include <editor_lifecycle_harness.h>  // ensureVstguiInitialized

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <catch2/catch_test_macros.hpp>

#include <utility>

namespace Krate::Plugins::Presentation {

void PresentationTestAccess::tickProvider(PresentationProvider& provider) { provider.onUiTick(); }

void PresentationTestAccess::rebindRows(PresentationEditor& editor, std::span<const ElementRow> rows) {
    editor.rebindRows(rows);
}

const PresentationBindings& PresentationTestAccess::bindingsOf(const PresentationEditor& editor) {
    return editor.bindings_;
}

}  // namespace Krate::Plugins::Presentation

namespace SharedPresentationTest {

using Krate::TestSupport::ensureVstguiInitialized;

namespace {

constexpr VSTGUI::CViewAttributeID kCustomViewName = 'uicv';  // the view creator's attribute; it has no public name

[[nodiscard]] VSTGUI::SharedPointer<VSTGUI::CFrame> makeFrame() {
    ensureVstguiInitialized();
    return VSTGUI::owned(new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 1000, 700), nullptr));
}

/// As the view creator stores it: with the terminator.
void setText(VSTGUI::CView& view, VSTGUI::CViewAttributeID attribute, const std::string& text) {
    if (!text.empty()) {
        view.setAttribute(attribute, static_cast<std::uint32_t>(text.size() + 1), text.c_str());
    }
}

}  // namespace

// ==============================================================================
// MadeUpEditor
// ==============================================================================

MadeUpControl::MadeUpControl(const VSTGUI::CRect& rect) : CControl(rect) {}

void MadeUpControl::draw(VSTGUI::CDrawContext* /*context*/) {}

MadeUpEditor::MadeUpEditor() : frame_(makeFrame()) {}

VSTGUI::CFrame& MadeUpEditor::frame() const noexcept { return *frame_; }

VSTGUI::CTextButton& MadeUpEditor::addButton(const VSTGUI::CRect& rect, const ViewMarks& marks,
                                             VSTGUI::CViewContainer* inside) {
    ensureVstguiInitialized();
    auto* const button = new VSTGUI::CTextButton(rect);
    placeView(button, marks, inside);
    return *button;
}

VSTGUI::CSegmentButton& MadeUpEditor::addStrip(const VSTGUI::CRect& rect, int segments, const ViewMarks& marks,
                                               VSTGUI::CViewContainer* inside) {
    REQUIRE(segments >= 2);
    ensureVstguiInitialized();
    auto* const strip = new VSTGUI::CSegmentButton(rect);
    for (int i = 0; i < segments; ++i) {
        VSTGUI::CSegmentButton::Segment segment;
        segment.name = "Segment " + std::to_string(i);
        strip->addSegment(std::move(segment));
    }
    placeView(strip, marks, inside);
    return *strip;
}

VSTGUI::COptionMenu& MadeUpEditor::addOptionMenu(const VSTGUI::CRect& rect, int entries, const ViewMarks& marks,
                                                 VSTGUI::CViewContainer* inside) {
    ensureVstguiInitialized();
    auto* const menu = new VSTGUI::COptionMenu(rect, nullptr, Krate::Plugins::Presentation::kNoTag);
    for (int i = 0; i < entries; ++i) {
        menu->addEntry(VSTGUI::UTF8String("Entry " + std::to_string(i)));
    }
    placeView(menu, marks, inside);
    return *menu;
}

VSTGUI::CTextLabel& MadeUpEditor::addLabel(const VSTGUI::CRect& rect, const std::string& text, const ViewMarks& marks,
                                           VSTGUI::CViewContainer* inside) {
    ensureVstguiInitialized();
    auto* const label = new VSTGUI::CTextLabel(rect, text.c_str());
    placeView(label, marks, inside);
    return *label;
}

VSTGUI::CViewContainer& MadeUpEditor::addContainer(const VSTGUI::CRect& rect, const ViewMarks& marks,
                                                   VSTGUI::CViewContainer* inside) {
    ensureVstguiInitialized();
    auto* const container = new VSTGUI::CViewContainer(rect);
    placeView(container, marks, inside);
    return *container;
}

MadeUpControl& MadeUpEditor::addControl(const VSTGUI::CRect& rect, const ViewMarks& marks,
                                        VSTGUI::CViewContainer* inside) {
    ensureVstguiInitialized();
    auto* const control = new MadeUpControl(rect);
    placeView(control, marks, inside);
    return *control;
}

void MadeUpEditor::placeView(VSTGUI::CView* view, const ViewMarks& marks, VSTGUI::CViewContainer* inside) {
    VSTGUI::CViewContainer& container = inside == nullptr ? *frame_ : *inside;
    REQUIRE(container.addView(view));  // the container has the reference from here on
    if (auto* const control = dynamic_cast<VSTGUI::CControl*>(view); control != nullptr) {
        control->setTag(marks.tag);  // always: VSTGUI's own default is 0, which can be a parameter
    } else {
        REQUIRE(marks.tag == Krate::Plugins::Presentation::kNoTag);  // only a control has a tag
    }
    setText(*view, kCustomViewName, marks.customViewName);
    setText(*view, VSTGUI::UIViewCreator::ViewCreator::labelAttrID, marks.label);
}

// ==============================================================================
// MadeUpAdapter
// ==============================================================================

void MadeUpAdapter::addTabGroup(std::string group, VSTGUI::CSegmentButton& strip) {
    REQUIRE(strips_.emplace(std::move(group), &strip).second);
}

void MadeUpAdapter::addPanel(std::string panel, VSTGUI::CViewContainer& view, const VSTGUI::CRect& collapsed,
                             const VSTGUI::CRect& expanded, bool startsExpanded) {
    REQUIRE(collapsed != expanded);  // the live view must tell them apart
    const Panel added{.view = &view, .collapsed = collapsed, .expanded = expanded, .stays = false};
    REQUIRE(panels_.emplace(std::move(panel), added).second);
    view.setViewSize(startsExpanded ? expanded : collapsed);
}

void MadeUpAdapter::setPanelStays(std::string_view panel, bool stays) {
    const auto found = panels_.find(panel);
    REQUIRE(found != panels_.end());
    found->second.stays = stays;
}

int MadeUpAdapter::selectedSegment(std::string_view group) const {
    const VSTGUI::CSegmentButton* const strip = stripOf(group);
    return strip == nullptr ? 0 : static_cast<int>(strip->getSelectedSegment());
}

void MadeUpAdapter::selectSegment(std::string_view group, int segment) {
    if (VSTGUI::CSegmentButton* const strip = stripOf(group); strip != nullptr) {
        strip->setSelectedSegment(static_cast<std::uint32_t>(segment));
    }
}

bool MadeUpAdapter::panelIsExpanded(std::string_view panel) const {
    const Panel* const found = panelNamed(panel);
    return found != nullptr && found->view->getViewSize() == found->expanded;
}

void MadeUpAdapter::movePanel(std::string_view panel, bool expanded) {
    if (const Panel* const found = panelNamed(panel); found != nullptr && !found->stays) {
        found->view->setViewSize(expanded ? found->expanded : found->collapsed);
    }
}

VSTGUI::CRect MadeUpAdapter::panelArea(std::string_view panel, bool expanded) const {
    const Panel* const found = panelNamed(panel);
    if (found == nullptr) {
        return {};
    }
    return expanded ? found->expanded : found->collapsed;
}

// No REQUIRE in these two: the helper calls the adapter from functions that are noexcept.

VSTGUI::CSegmentButton* MadeUpAdapter::stripOf(std::string_view group) const {
    const auto found = strips_.find(group);
    if (found == strips_.end()) {
        FAIL_CHECK("the made-up editor has no tab group below \"" << group << "\"");
        return nullptr;
    }
    return found->second;
}

const MadeUpAdapter::Panel* MadeUpAdapter::panelNamed(std::string_view panel) const {
    const auto found = panels_.find(panel);
    if (found == panels_.end()) {
        FAIL_CHECK("the made-up editor has no panel \"" << panel << "\"");
        return nullptr;
    }
    return &found->second;
}

// ==============================================================================
// Clock and look
// ==============================================================================

void FakeClock::advance(std::chrono::milliseconds time) { now_ += time; }

std::function<std::chrono::steady_clock::time_point()> FakeClock::source() const {
    return [this] { return now_; };
}

Krate::Plugins::Presentation::EditorLook madeUpLook() {
    ensureVstguiInitialized();  // before the theme, whose default font is VSTGUI's system font
    return {.menu = {},
            .tooltip = {.panel = VSTGUI::CColor(20, 24, 32),
                        .text = VSTGUI::CColor(230, 230, 230),
                        .accent = VSTGUI::CColor(90, 170, 255),
                        .font = VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 11)}};
}

}  // namespace SharedPresentationTest
