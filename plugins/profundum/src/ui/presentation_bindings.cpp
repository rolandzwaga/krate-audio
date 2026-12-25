// ==============================================================================
// Profundum - which live view each element of the Presentation API is (Krate Demo Phase 11, plan section 3.8)
// ==============================================================================

#include "ui/presentation_bindings.h"

#if KRATE_PRESENTATION_API

#include "ui/morph_indicator_slider.h"
#include "ui/offset_ring_knob.h"

// plugins/shared/src/ui
#include "ui/adsr_display.h"
#include "ui/arc_knob.h"
#include "ui/bipolar_slider.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cparamdisplay.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <cstdint>
#include <string>
#include <utility>

namespace Profundum::UI {

namespace {

// Where VSTGUI's view creator keeps `custom-view-name` (viewcreator.cpp:156-160). It has no public name.
constexpr VSTGUI::CViewAttributeID kCustomViewNameAttributeId = 'uicv';

/// What a key can ask about one live view.
struct WalkedView {
    VSTGUI::CView* view = nullptr;
    VSTGUI::CRect designRect;
    ViewClass viewClass = ViewClass::CustomView;
    std::optional<std::int32_t> tag;  // controls only
    std::string anchor;               // uidesc-label of the nearest labelled ancestor
    std::string label;                // its own uidesc-label
    std::string customViewName;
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

template <class T>
[[nodiscard]] bool isA(const VSTGUI::CView& view) {
    return dynamic_cast<const T*>(&view) != nullptr;
}

/// The most derived class first: an OffsetRingKnob is an ArcKnob, a CTextEdit is a CTextLabel, and a COptionMenu and a
/// CTextLabel are CParamDisplays. The zoom control counts as the CSegmentButton it derives from.
[[nodiscard]] ViewClass classOf(const VSTGUI::CView& view) {
    if (isA<OffsetRingKnob>(view)) {
        return ViewClass::OffsetRingKnob;
    }
    if (isA<Krate::Plugins::ArcKnob>(view)) {
        return ViewClass::ArcKnob;
    }
    if (isA<Krate::Plugins::BipolarSlider>(view)) {
        return ViewClass::BipolarSlider;
    }
    if (isA<MorphIndicatorSlider>(view)) {
        return ViewClass::MorphIndicatorSlider;
    }
    if (isA<Krate::Plugins::ADSRDisplay>(view)) {
        return ViewClass::AdsrDisplay;
    }
    if (isA<VSTGUI::COptionMenu>(view)) {
        return ViewClass::OptionMenu;
    }
    if (isA<VSTGUI::CTextEdit>(view)) {
        return ViewClass::TextEdit;
    }
    if (isA<VSTGUI::CTextLabel>(view)) {
        return ViewClass::TextLabel;
    }
    if (isA<VSTGUI::CParamDisplay>(view)) {
        return ViewClass::ParamDisplay;
    }
    if (isA<VSTGUI::CSegmentButton>(view)) {
        return ViewClass::SegmentButton;
    }
    if (isA<VSTGUI::CTextButton>(view)) {
        return ViewClass::TextButton;
    }
    return view.asViewContainer() != nullptr ? ViewClass::Container : ViewClass::CustomView;
}

/// The offset and the nearest label are carried along, because a view of a headless tree has no parent to ask.
void walk(const VSTGUI::CViewContainer& container, const VSTGUI::CPoint& origin, const std::string& anchor,
          std::vector<WalkedView>& out) {
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* view = container.getView(i);
        if (view == nullptr || isA<Krate::Plugins::PresetBrowserView>(*view)) {
            continue;  // nothing inside the preset browser is an element
        }
        WalkedView walked;
        walked.view = view;
        walked.designRect = view->getViewSize();
        walked.designRect.offset(origin.x, origin.y);
        walked.viewClass = classOf(*view);
        if (const auto* control = dynamic_cast<const VSTGUI::CControl*>(view); control != nullptr) {
            walked.tag = control->getTag();
        }
        walked.anchor = anchor;
        walked.label = readStringAttribute(*view, VSTGUI::UIViewCreator::ViewCreator::labelAttrID);
        walked.customViewName = readStringAttribute(*view, kCustomViewNameAttributeId);

        const VSTGUI::CPoint childOrigin = walked.designRect.getTopLeft();
        const std::string childAnchor = walked.label.empty() ? anchor : walked.label;
        out.push_back(std::move(walked));
        if (const VSTGUI::CViewContainer* child = view->asViewContainer(); child != nullptr) {
            walk(*child, childOrigin, childAnchor, out);
        }
    }
}

[[nodiscard]] bool matches(const WalkedView& walked, const ViewKey& key) {
    // ViewClass::CustomView asks for no class: the name or tag of such a view identifies it.
    if (walked.anchor != key.anchor || (key.viewClass != ViewClass::CustomView && walked.viewClass != key.viewClass)) {
        return false;
    }
    switch (key.kind) {
        case ViewKeyKind::ControlTag:
        case ViewKeyKind::SessionTag: return walked.tag == key.tag;
        case ViewKeyKind::CustomView: return walked.customViewName == key.name;
        case ViewKeyKind::Label: return walked.label == key.name;
    }
    return false;
}

/// The one view of a key; nullptr when no view or more than one matches (FR-018).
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

/// One segment of a horizontal strip, by division: CSegmentButton's own rectangles are empty until attached (DS2).
[[nodiscard]] std::optional<BoundView> bindSegment(const WalkedView& strip, std::uint8_t segment) {
    const auto* button = dynamic_cast<const VSTGUI::CSegmentButton*>(strip.view);
    if (button == nullptr || segment >= button->getSegments().size()) {
        return std::nullopt;
    }
    const double width = strip.designRect.getWidth() / static_cast<double>(button->getSegments().size());
    VSTGUI::CRect rect = strip.designRect;
    rect.left += width * segment;
    rect.right = rect.left + width;
    return BoundView{.view = strip.view, .designRect = rect};
}

}  // namespace

PresentationBindings PresentationBindings::bind(VSTGUI::CFrame& frame, std::span<const PresentationRow> rows) {
    // The coordinates of the frame's children are the design coordinates: zoom and content scale are in its transform.
    std::vector<WalkedView> views;
    walk(frame, VSTGUI::CPoint(0.0, 0.0), "", views);

    PresentationBindings bindings;
    bindings.bound_.resize(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const PresentationRow& row = rows[i];
        if (row.rectSource == RectSource::UnionOfChildren) {
            continue;
        }
        const WalkedView* match = theOnlyMatch(views, row.key);
        if (match == nullptr) {
            continue;
        }
        if (row.rectSource == RectSource::StripSegment) {
            bindings.bound_[i] = bindSegment(*match, row.segment);
        } else {
            bindings.bound_[i] = BoundView{.view = match->view, .designRect = match->designRect};
        }
    }

    // After the walk, because a union needs the rectangles of its children (DS9).
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].rectSource != RectSource::UnionOfChildren) {
            continue;
        }
        std::optional<BoundView> all;
        for (std::size_t child = 0; child < rows.size(); ++child) {
            const std::optional<BoundView>& bound = bindings.bound_[child];
            if (rows[child].parent != rows[i].id || !bound.has_value()) {
                continue;
            }
            if (all.has_value()) {
                all->designRect.unite(bound->designRect);
            } else {
                all = BoundView{.view = nullptr, .designRect = bound->designRect};
            }
        }
        bindings.bound_[i] = all;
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

std::vector<std::size_t> PresentationBindings::unboundRows() const {
    std::vector<std::size_t> rows;
    for (std::size_t row = 0; row < bound_.size(); ++row) {
        if (!bound_[row].has_value()) {
            rows.push_back(row);
        }
    }
    return rows;
}

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
