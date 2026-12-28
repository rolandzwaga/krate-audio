#pragma once

// ==============================================================================
// Presentation frame walker (Krate Demo Phase 17, FR-059, plan section 3.13)
// ==============================================================================
// Walks the views of a live editor and says which element each one belongs to. The caller gives a short list, written by
// hand: one entry per element (identifier, parent, how to find its view), and one entry with a reason for each view that
// is deliberately no element. The walker reads that list and the live frame and nothing else, so what it finds is
// independent of the plugin's element table and of the code that binds the table to the views.
//
// Findings, as values: `walk.view_without_entry`, `walk.entry_without_view`, `walk.entry_with_two_views`.
//
// UI thread only. The signatures are frozen by T090; helpers go into namespace detail::Walker.
// ==============================================================================

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cscrollbar.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/cslider.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cscrollview.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

/// What a check found wrong. The text never holds a coordinate, an address, a tag number or a class name.
struct ConformanceFinding {
    std::string check, elementId, text;
};

/// The way an element shows in the editor.
enum class ShownAs : std::uint8_t {
    OwnView,       // by one view of its own
    StripSegment,  // by one segment of a strip that it shares with its sister tabs
    Composite,     // by the views of its children
    ParentTooltip  // by its parent's view, which has a tooltip text
};

/// What a view is, by its VSTGUI class (FR-032). `Other` is a class of the plugin's own that VSTGUI says nothing about.
enum class WalkedKind : std::uint8_t {
    Menu,       // an option menu
    Slider,     // a knob or a slider
    Strip,      // a row of segments
    Control,    // any other control: a button, a switch, a text field, one of the plugin's own
    Text,       // a plain text, which nobody can operate
    ScrollArea,
    Container,  // a plain container
    Other
};

/// One line of a short list, written by hand (FR-059). A set elementId, or a reason; never both.
struct FrameListEntry {
    std::string_view elementId, parent;
    std::string_view reason;                              // why a view has no element
    std::function<bool(const VSTGUI::CView&)> isItsView;  // empty: a composite, or a tooltip on the parent's view
    ShownAs shownAs = ShownAs::OwnView;
    int segment = -1;
    std::vector<std::int32_t> parameters;  // empty = the control's tag
    bool skipBelow = false;                // the walk does not go into this view
};

struct WalkedView {
    const VSTGUI::CView* view = nullptr;
    std::vector<std::string> elementIds;
    std::string reason;
    std::vector<std::int32_t> parameters;
    std::optional<float> normalizedValue;
    WalkedKind kind = WalkedKind::Other;
    std::optional<std::int32_t> tag;  // of the control, whatever the list says of its parameters
};

struct WalkedElement {
    std::string elementId, parent;
    ShownAs shownAs = ShownAs::OwnView;
    std::size_t views = 0;
    bool viewHasTooltip = false;
};

struct FrameWalk {
    std::vector<WalkedView> views;
    std::vector<WalkedElement> elements;
    std::vector<ConformanceFinding> findings;
};

namespace detail::Walker {

// Where VSTGUI's view creator keeps `custom-view-name` (viewcreator.cpp:156-160). It has no public name.
inline constexpr VSTGUI::CViewAttributeID kCustomViewName = 'uicv';

/// Empty for a view without this attribute.
[[nodiscard]] inline std::string textAttribute(const VSTGUI::CView& view, VSTGUI::CViewAttributeID id) {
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

[[nodiscard]] inline bool hasTooltip(const VSTGUI::CView& view) {
    return !textAttribute(view, VSTGUI::kCViewTooltipAttribute).empty();
}

/// Nothing for a view that is no control, for a control without a tag, and for a scrollbar: its tag is the number that
/// CScrollView knows it by (0 and 1, cscrollview.h:148-149), never a parameter.
[[nodiscard]] inline std::optional<std::int32_t> tagOf(const VSTGUI::CView& view) {
    const auto* const control = dynamic_cast<const VSTGUI::CControl*>(&view);
    if (control == nullptr || control->getTag() < 0 || dynamic_cast<const VSTGUI::CScrollbar*>(control) != nullptr) {
        return std::nullopt;
    }
    return control->getTag();
}

[[nodiscard]] inline WalkedKind kindOf(const VSTGUI::CView& view) {
    if (dynamic_cast<const VSTGUI::COptionMenu*>(&view) != nullptr) {
        return WalkedKind::Menu;
    }
    if (dynamic_cast<const VSTGUI::CKnobBase*>(&view) != nullptr ||
        dynamic_cast<const VSTGUI::CSliderBase*>(&view) != nullptr) {
        return WalkedKind::Slider;
    }
    if (dynamic_cast<const VSTGUI::CSegmentButton*>(&view) != nullptr) {
        return WalkedKind::Strip;
    }
    // The exact class: a text field and a plugin's own control can be derived from these two.
    if (typeid(view) == typeid(VSTGUI::CTextLabel) || typeid(view) == typeid(VSTGUI::CMultiLineTextLabel)) {
        return WalkedKind::Text;
    }
    if (dynamic_cast<const VSTGUI::CControl*>(&view) != nullptr) {
        return WalkedKind::Control;
    }
    if (dynamic_cast<const VSTGUI::CScrollView*>(&view) != nullptr) {
        return WalkedKind::ScrollArea;
    }
    return typeid(view) == typeid(VSTGUI::CViewContainer) ? WalkedKind::Container : WalkedKind::Other;
}

}  // namespace detail::Walker

/// Every view counts but a plain CTextLabel and a plain CViewContainer (exact class) without a tag, a tooltip and a
/// custom-view name. A view that counts needs an entry in the list.
[[nodiscard]] inline bool countsAsOperable(const VSTGUI::CView& view) {
    const bool isPlain = typeid(view) == typeid(VSTGUI::CTextLabel) || typeid(view) == typeid(VSTGUI::CViewContainer);
    return !isPlain || detail::Walker::tagOf(view).has_value() || detail::Walker::hasTooltip(view) ||
           !detail::Walker::textAttribute(view, detail::Walker::kCustomViewName).empty();
}

namespace detail::Walker {

/// What the walk found for one entry of the list.
struct Found {
    std::size_t views = 0;
    bool tooltip = false;
};

/// One walk over one frame.
class Walk {
public:
    explicit Walk(std::span<const FrameListEntry> list) : list_(list), found_(list.size()) {}

    [[nodiscard]] FrameWalk run(const VSTGUI::CFrame& frame) {
        visitChildren(frame, "the frame");
        for (std::size_t i = 0; i < list_.size(); ++i) {
            finishEntry(list_[i], found_[i]);
        }
        return std::move(walk_);
    }

private:
    /// Every real child, hidden ones too: CScrollView's own getNbViews and getView leave out its scrollbars. `where`
    /// describes the container, for the text of a finding.
    void visitChildren(const VSTGUI::CViewContainer& container, const std::string& where) {
        std::size_t number = 0;
        container.forEachChild([this, &where, &number](const VSTGUI::CView* child) {
            ++number;
            if (child != nullptr) {
                visit(*child, "child " + std::to_string(number) + " of " + where);
            }
        });
    }

    void visit(const VSTGUI::CView& view, const std::string& place) {
        const std::vector<std::size_t> claims = entriesOf(view);
        const std::string where = describe(view, claims, place);
        if (!claims.empty() || countsAsOperable(view)) {
            addView(view, claims, where);
        }
        const bool stop =
            std::any_of(claims.begin(), claims.end(), [this](std::size_t i) { return list_[i].skipBelow; });
        const VSTGUI::CViewContainer* const container = view.asViewContainer();
        if (container != nullptr && !stop) {
            visitChildren(*container, where);
        }
    }

    /// The entries that find this view. Each entry is asked about each view, a container before its children, because a
    /// list may find a view by its place and learns it when it is asked about the container.
    [[nodiscard]] std::vector<std::size_t> entriesOf(const VSTGUI::CView& view) const {
        std::vector<std::size_t> claims;
        for (std::size_t i = 0; i < list_.size(); ++i) {
            if (looksForAView(list_[i]) && list_[i].isItsView && list_[i].isItsView(view)) {
                claims.push_back(i);
            }
        }
        return claims;
    }

    /// By a name that a reader can look up, or else by the place among its sisters.
    [[nodiscard]] std::string describe(const VSTGUI::CView& view, const std::vector<std::size_t>& claims,
                                       const std::string& place) const {
        for (const std::size_t i : claims) {
            if (!list_[i].elementId.empty()) {
                return quoted(list_[i].elementId);
            }
        }
        for (const VSTGUI::CViewAttributeID id :
             {kCustomViewName, VSTGUI::UIViewCreator::ViewCreator::labelAttrID, VSTGUI::kCViewTooltipAttribute}) {
            if (const std::string text = textAttribute(view, id); !text.empty()) {
                return quoted(text);
            }
        }
        return place;
    }

    void addView(const VSTGUI::CView& view, const std::vector<std::size_t>& claims, const std::string& where) {
        WalkedView walked;
        walked.view = &view;
        walked.kind = kindOf(view);
        walked.tag = tagOf(view);
        if (const auto* const control = dynamic_cast<const VSTGUI::CControl*>(&view); control != nullptr) {
            walked.normalizedValue = control->getValueNormalized();
        }
        const auto addParameter = [&walked](std::int32_t parameter) {
            if (std::find(walked.parameters.begin(), walked.parameters.end(), parameter) == walked.parameters.end()) {
                walked.parameters.push_back(parameter);
            }
        };
        bool usesTag = claims.empty();
        for (const std::size_t i : claims) {
            const FrameListEntry& entry = list_[i];
            ++found_[i].views;
            found_[i].tooltip = found_[i].tooltip || hasTooltip(view);
            if (!entry.elementId.empty()) {
                walked.elementIds.emplace_back(entry.elementId);
            } else if (walked.reason.empty()) {
                walked.reason = std::string(entry.reason);
            }
            usesTag = usesTag || entry.parameters.empty();
            std::for_each(entry.parameters.begin(), entry.parameters.end(), addParameter);
        }
        if (const std::optional<std::int32_t> tag = tagOf(view); usesTag && tag.has_value()) {
            addParameter(*tag);
        }
        if (claims.empty()) {
            addFinding("walk.view_without_entry", {}, "no entry of the list covers the view " + where);
        }
        walk_.views.push_back(std::move(walked));
    }

    void finishEntry(const FrameListEntry& entry, const Found& own) {
        const bool onParent = entry.shownAs == ShownAs::ParentTooltip;
        const Found found = onParent ? foundOfElement(entry.parent) : own;
        if (!entry.elementId.empty()) {
            walk_.elements.push_back({.elementId = std::string(entry.elementId),
                                      .parent = std::string(entry.parent),
                                      .shownAs = entry.shownAs,
                                      .views = found.views,
                                      .viewHasTooltip = found.tooltip});
        }
        if (entry.shownAs == ShownAs::Composite) {
            return;  // no view of its own; whether its children show is for the comparison with the schema
        }
        const std::string name = entry.elementId.empty() ? "the entry with the reason " + quoted(entry.reason)
                                                         : "the entry of " + quoted(entry.elementId);
        if (found.views == 0) {
            addFinding("walk.entry_without_view", entry.elementId,
                       name + (onParent ? " is a tooltip whose parent has no view" : " finds no view"));
        } else if (found.views > 1 && !onParent) {  // the parent's own entry reports a parent with two views
            addFinding("walk.entry_with_two_views", entry.elementId,
                       name + " finds " + std::to_string(found.views) + " views");
        }
    }

    [[nodiscard]] Found foundOfElement(std::string_view elementId) const {
        for (std::size_t i = 0; i < list_.size(); ++i) {
            if (!elementId.empty() && list_[i].elementId == elementId) {
                return found_[i];
            }
        }
        return {};
    }

    void addFinding(std::string_view check, std::string_view elementId, std::string text) {
        walk_.findings.push_back(
            {.check = std::string(check), .elementId = std::string(elementId), .text = std::move(text)});
    }

    /// The two other ways to show have no view of their own.
    [[nodiscard]] static bool looksForAView(const FrameListEntry& entry) {
        return entry.shownAs == ShownAs::OwnView || entry.shownAs == ShownAs::StripSegment;
    }

    [[nodiscard]] static std::string quoted(std::string_view text) { return "\"" + std::string(text) + "\""; }

    std::span<const FrameListEntry> list_;
    std::vector<Found> found_;  // one per entry, in the order of the list
    FrameWalk walk_;
};

}  // namespace detail::Walker

/// Each view of the frame that counts, with its element or its reason, and each element of the list with the way it
/// shows. A view that an entry finds is there also when it would not count. A view that no entry covers is there with
/// neither an element nor a reason.
[[nodiscard]] inline FrameWalk walkFrame(VSTGUI::CFrame& frame, std::span<const FrameListEntry> list) {
    return detail::Walker::Walk(list).run(frame);
}

}  // namespace Krate::TestSupport
