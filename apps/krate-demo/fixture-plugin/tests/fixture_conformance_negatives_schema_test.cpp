// Krate Demo fixture tests: the seeded negatives of the schema table (specs/krate-demo-phase17 tasks.md T103; plan §7.2;
// FR-032, FR-059, FR-039). The four schema.* rows change what the walker found; the three walk.* rows change the list
// that the walker is given. EXPECTED RED until T110 and T115.

#include "fixture_conformance_support.h"
#include "fixture_ids.h"

#include "editor_lifecycle_harness.h"

#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cparamdisplay.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/cslider.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cscrollview.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using TestSupport::FrameListEntry;
using TestSupport::FrameWalk;
using TestSupport::WalkedElement;
using TestSupport::WalkedKind;
using TestSupport::WalkedView;

// The section and the tab show on every page. The section has no children and the popup names no parameter.
constexpr std::string_view kHeaderSection = "main.header_section";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kScrollArea = "about.scroll_area";

// The probe gets each walk with this change.
void changeWalk(BrokenFixture& broken, std::function<void(FrameWalk&)> change) {
    std::function<FrameWalk()>& hook = broken.hooks().walkEditor;
    hook = [walk = std::move(hook), change = std::move(change)] {
        FrameWalk found = walk();
        change(found);
        return found;
    };
}

[[nodiscard]] bool belongsTo(const WalkedView& walked, std::string_view elementId) {
    return std::find(walked.elementIds.begin(), walked.elementIds.end(), elementId) != walked.elementIds.end();
}

void removeViewsOf(FrameWalk& walk, std::string_view elementId) {
    std::erase_if(walk.views, [elementId](const WalkedView& walked) { return belongsTo(walked, elementId); });
}

// The live view of the element is of this kind.
[[nodiscard]] std::function<void(BrokenFixture&)> withViewOfKind(std::string_view elementId, WalkedKind kind) {
    return [elementId, kind](BrokenFixture& broken) {
        changeWalk(broken, [elementId, kind](FrameWalk& walk) {
            for (WalkedView& walked : walk.views) {
                if (belongsTo(walked, elementId))
                    walked.kind = kind;
            }
        });
    };
}

// The live view stays the slider that it is.
void declareTheSliderAsASection(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::SchemaResponse>(
        Presentation::PresentationOperation::GetPresentationSchema, [](Presentation::SchemaResponse& response) {
            if (!response.result.has_value())
                return;
            for (Presentation::ElementDefinition& element : response.result->elements) {
                if (element.elementId == kGainControl)
                    element.type = Presentation::ElementType::Section;
            }
        });
}

} // namespace

std::vector<Negative> schemaNegatives() {
    return {
        // FR-032, "of the matching kind": four elements whose view is of another kind than their type says.
        {.name = "a slider is declared as a section",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.element_shown",
         .expectedElement = kGainControl,
         .breakIt = declareTheSliderAsASection},
        {.name = "an option menu is declared as a control",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.element_shown",
         .expectedElement = kGainControl,
         .breakIt = withViewOfKind(kGainControl, WalkedKind::Menu)},
        {.name = "a plain text is declared as a control",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.element_shown",
         .expectedElement = kGainControl,
         .breakIt = withViewOfKind(kGainControl, WalkedKind::Text)},
        {.name = "a view that does not scroll is declared as a scroll container",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.element_shown",
         .expectedElement = kScrollArea,
         .breakIt = withViewOfKind(kScrollArea, WalkedKind::Container)},
        // SC-013: an element without a view.
        {.name = "the editor does not show an element of the schema",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.element_shown",
         .expectedElement = kHeaderSection,
         .breakIt =
             [](BrokenFixture& broken) {
                 changeWalk(broken, [](FrameWalk& walk) {
                     removeViewsOf(walk, kHeaderSection);
                     std::erase_if(walk.elements, [](const WalkedElement& walked) {
                         return walked.elementId == kHeaderSection;
                     });
                 });
             }},
        // SC-013: a composite without children.
        {.name = "an element without children is shown as a composite",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.composite",
         .expectedElement = kHeaderSection,
         .breakIt =
             [](BrokenFixture& broken) {
                 changeWalk(broken, [](FrameWalk& walk) {
                     removeViewsOf(walk, kHeaderSection);   // a composite has no view of its own
                     for (WalkedElement& walked : walk.elements) {
                         if (walked.elementId == kHeaderSection) {
                             walked.shownAs = TestSupport::ShownAs::Composite;
                             walked.views = 0;
                         }
                     }
                 });
             }},
        // SC-013: a view without an element.
        {.name = "a view has neither an element nor a reason",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.view_without_element",
         .expectedElement = {},
         .breakIt =
             [](BrokenFixture& broken) {
                 changeWalk(broken, [](FrameWalk& walk) {
                     for (WalkedView& walked : walk.views) {
                         if (belongsTo(walked, kHeaderSection))
                             walked.elementIds.clear();   // it never had a reason
                     }
                 });
             }},
        // Plan 7.2: the walk gives a view a parameter that its element does not name.
        {.name = "a view is bound to a parameter that its element does not name",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "schema.related_parameter",
         .expectedElement = kModePopup,
         .breakIt =
             [](BrokenFixture& broken) {
                 changeWalk(broken, [](FrameWalk& walk) {
                     for (WalkedView& walked : walk.views) {
                         if (belongsTo(walked, kModePopup))
                             walked.parameters.push_back(static_cast<std::int32_t>(kGainId));
                     }
                 });
             }},
        // SC-036: a view that no entry covers.
        {.name = "the list has no entry for a view",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "walk.view_without_entry",
         .expectedElement = {},
         .breakIt =
             [](BrokenFixture& broken) {
                 broken.changeFrameList([](std::vector<FrameListEntry>& list) {
                     std::erase_if(list,
                                   [](const FrameListEntry& entry) { return entry.elementId == kHeaderSection; });
                 });
             }},
        // SC-036: an entry that finds no view.
        {.name = "an entry of the list finds no view",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "walk.entry_without_view",
         .expectedElement = kHeaderSection,
         .breakIt =
             [](BrokenFixture& broken) {
                 broken.changeFrameList([](std::vector<FrameListEntry>& list) {
                     for (FrameListEntry& entry : list) {
                         if (entry.elementId == kHeaderSection)
                             entry.isItsView = [](const VSTGUI::CView& /*view*/) { return false; };
                     }
                 });
             }},
        // SC-036: an entry that finds two. The section's entry takes the tab's view too; the tab's own entry goes, so
        // that no other entry claims that view.
        {.name = "an entry of the list finds two views",
         .group = TestSupport::kSchemaGroup,
         .expectedCheck = "walk.entry_with_two_views",
         .expectedElement = kHeaderSection,
         .breakIt =
             [](BrokenFixture& broken) {
                 broken.changeFrameList([](std::vector<FrameListEntry>& list) {
                     std::function<bool(const VSTGUI::CView&)> isTab;
                     for (const FrameListEntry& entry : list) {
                         if (entry.elementId == kAboutTab)
                             isTab = entry.isItsView;
                     }
                     std::erase_if(list, [](const FrameListEntry& entry) { return entry.elementId == kAboutTab; });
                     for (FrameListEntry& entry : list) {
                         if (entry.elementId == kHeaderSection)
                             entry.isItsView = [isSection = entry.isItsView, isTab](const VSTGUI::CView& view) {
                                 return isSection(view) || isTab(view);
                             };
                     }
                 });
             }},
    };
}

// What the comparison of the kinds rests on: a real view of each kind.
TEST_CASE("KrateDemoFixture_FrameWalkerKinds", "[krate-demo][fixture][conformance]") {
    using TestSupport::detail::Walker::kindOf;
    Krate::TestSupport::ensureVstguiInitialized();   // the texts need a font
    const VSTGUI::CRect size(0.0, 0.0, 10.0, 10.0);
    const auto kindOfNew = [](VSTGUI::CView* view) { return kindOf(*VSTGUI::owned(view)); };

    CHECK(kindOfNew(new VSTGUI::COptionMenu(size, nullptr, 0)) == WalkedKind::Menu);
    CHECK(kindOfNew(new VSTGUI::CSlider(size, nullptr, 0, 0, 10, nullptr, nullptr)) == WalkedKind::Slider);
    CHECK(kindOfNew(new VSTGUI::CKnob(size, nullptr, 0, nullptr, nullptr)) == WalkedKind::Slider);
    CHECK(kindOfNew(new VSTGUI::CSegmentButton(size)) == WalkedKind::Strip);
    CHECK(kindOfNew(new VSTGUI::CTextButton(size)) == WalkedKind::Control);
    CHECK(kindOfNew(new VSTGUI::CTextEdit(size, nullptr, 0)) == WalkedKind::Control);
    CHECK(kindOfNew(new VSTGUI::CParamDisplay(size)) == WalkedKind::Control);
    CHECK(kindOfNew(new VSTGUI::CTextLabel(size)) == WalkedKind::Text);
    CHECK(kindOfNew(new VSTGUI::CMultiLineTextLabel(size)) == WalkedKind::Text);
    CHECK(kindOfNew(new VSTGUI::CScrollView(size, size, 0)) == WalkedKind::ScrollArea);
    CHECK(kindOfNew(new VSTGUI::CViewContainer(size)) == WalkedKind::Container);
    CHECK(kindOfNew(new VSTGUI::CView(size)) == WalkedKind::Other);
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Schema", "[krate-demo][fixture][conformance]") {
    const std::vector<Negative> negatives = schemaNegatives();
    runNegatives(negatives);
}

} // namespace Krate::DemoFixture::Test
