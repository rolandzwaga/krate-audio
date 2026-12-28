// ==============================================================================
// Editor windows probe, part: the views of one window as records, and their comparison
// ==============================================================================
// editor_windows_probe.h includes this file; a caller includes that one.
//
// The path of a view is, for each level below the frame, "<index in its parent>:<class>", with "#<tag>" behind a control
// that has a tag: "0:CViewContainer/12:ArcKnob#410". For a view inside a UIViewSwitchContainer the segment of the
// container also names the page, "3:UIViewSwitchContainer[1]/0:CViewContainer", because the views of two pages lie at
// the same place; the path of the container itself does not. A class is spelled the same on every compiler and has no
// '/', '#' or '['.
// ==============================================================================

#include "editor_windows_probe.h"  // includes this file again, after its types: so no #pragma once here

#ifndef KRATE_EDITOR_WINDOWS_SNAPSHOT_H
#define KRATE_EDITOR_WINDOWS_SNAPSHOT_H

#include "editor_windows_describe.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cparamdisplay.h"
#include "vstgui/lib/controls/cscrollbar.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/uidescription/uiviewswitchcontainer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef _MSC_VER  // clang-cl has MSVC's type names
#include <cxxabi.h>

#include <cstdlib>
#include <memory>
#endif

namespace Krate::TestSupport::EditorWindowsProbeDetail {

inline constexpr std::size_t kNoRecord = static_cast<std::size_t>(-1);

/// One view, without a pointer to it: a record may outlive its window.
struct ViewRecord {
    std::size_t parent = kNoRecord;  ///< its record; kNoRecord: a child of the frame
    std::size_t subtreeEnd = 0;      ///< the first record behind the views below it
    std::int32_t index = 0;          ///< in its parent
    std::string className;
    std::int32_t tag = -1;
    std::int32_t page = -1;  ///< the page that a UIViewSwitchContainer shows

    VSTGUI::CRect rectangle;
    bool visible = false;
    double alpha = 0.0;
    bool mouseEnabled = false;
    bool isControl = false;  ///< value, minimum and maximum are those of a CControl
    double value = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    std::string text;
    std::string menu;  ///< one line per entry: title, checked, enabled
    std::string tooltip;
    std::string description;

    bool described = true;            ///< false: a class outside VSTGUI that nobody describes
    bool mustMove = false;            ///< a custom view, a control with a tag, or one of hooks.namedViews
    bool showsProcessorData = false;  ///< hooks.showsProcessorData says so
};

/// The views of a window, depth first, overlays included, without the frame itself.
struct WindowSnapshot {
    std::vector<ViewRecord> views;
};

/// `path` without its tags. A view keeps its key when a controller gives it another tag, so this is what tells the
/// views apart in a run, and what a path of hooks.namedViews or hooks.exclusions is compared by.
[[nodiscard]] inline std::string viewKey(std::string_view path) {
    std::string key;
    bool inTag = false;
    for (const char c : path) {
        if (c == '#')
            inTag = true;
        else if (c == '/' || c == '[')
            inTag = false;
        if (!inTag)
            key += c;
    }
    return key;
}

namespace SnapshotDetail {

// ------------------------------------------------------------------------------
// Classes and paths
// ------------------------------------------------------------------------------

struct ViewClass {
    std::string name;  ///< without namespaces and template arguments
    bool fromVstgui = false;
};

/// From a type name as MSVC spells it ("class A::B") or as GCC and Clang do after demangling ("A::B"). The unnamed
/// namespace and a function around a class, which each compiler writes in its own way, go with the namespaces.
[[nodiscard]] inline ViewClass classFromTypeName(std::string_view typeName) {
    for (const std::string_view word : {std::string_view("class "), std::string_view("struct ")}) {
        if (typeName.starts_with(word))
            typeName.remove_prefix(word.size());
    }
    const bool fromVstgui = typeName.starts_with("VSTGUI::");
    if (typeName.ends_with('>')) {
        std::size_t at = typeName.size();
        int depth = 0;
        do {
            --at;
            if (typeName[at] == '>')
                ++depth;
            else if (typeName[at] == '<')
                --depth;
        } while (depth > 0 && at > 0);
        typeName = typeName.substr(0, at);
    }
    if (const std::size_t colons = typeName.rfind("::"); colons != std::string_view::npos)
        typeName.remove_prefix(colons + 2);
    return {.name = std::string(typeName), .fromVstgui = fromVstgui};
}

[[nodiscard]] inline std::string readableTypeName(const std::type_info& type) {
#ifdef _MSC_VER
    return type.name();
#else
    int status = 0;
    const std::unique_ptr<char, void (*)(void*)> name(abi::__cxa_demangle(type.name(), nullptr, nullptr, &status),
                                                      std::free);
    return name ? name.get() : type.name();
#endif
}

[[nodiscard]] inline const ViewClass& classOf(const VSTGUI::CView& view) {
    static std::unordered_map<std::type_index, ViewClass> classes;  // a snapshot asks for a few classes very often
    const std::type_info& type = typeid(view);
    const auto known = classes.find(type);
    if (known != classes.end())
        return known->second;
    return classes.emplace(type, classFromTypeName(readableTypeName(type))).first->second;
}

/// -1 for a view that is no control, and for a scrollbar: its tag is the number that CScrollView knows it by
/// (cscrollview.h:148-149), not a parameter.
[[nodiscard]] inline std::int32_t tagOf(const VSTGUI::CView& view) {
    const auto* const control = dynamic_cast<const VSTGUI::CControl*>(&view);
    if (control == nullptr || dynamic_cast<const VSTGUI::CScrollbar*>(control) != nullptr)
        return -1;
    return control->getTag();
}

[[nodiscard]] inline std::int32_t pageOf(const VSTGUI::CView& view) {
    const auto* const container = dynamic_cast<const VSTGUI::UIViewSwitchContainer*>(&view);
    return container != nullptr ? container->getCurrentViewIndex() : -1;
}

/// One level of a path. `page` is -1 for the last level, and `tag` for a key.
[[nodiscard]] inline std::string pathSegment(std::int32_t index, const std::string& className, std::int32_t page,
                                             std::int32_t tag) {
    std::string segment = std::to_string(index) + ':' + className;
    if (page >= 0)
        segment += '[' + std::to_string(page) + ']';
    if (tag != -1)
        segment += '#' + std::to_string(tag);
    return segment;
}

/// Writes the path of `view` below `container`; false when it is not there. From the top, because a view of a headless
/// frame has no parent: CView::attached() sets it. The iterator also gives the scrollbars that CScrollView::getView()
/// leaves out, as the snapshot does.
[[nodiscard]] inline bool findPath(const VSTGUI::CViewContainer& container, const VSTGUI::CView& view,
                                   std::string& path) {
    std::int32_t index = 0;
    for (VSTGUI::ViewIterator it(&container); *it != nullptr; ++it, ++index) {
        const VSTGUI::CView& child = **it;
        if (&child == &view) {
            path = pathSegment(index, classOf(child).name, -1, tagOf(child));
            return true;
        }
        const VSTGUI::CViewContainer* const inner = child.asViewContainer();
        if (inner != nullptr && findPath(*inner, view, path)) {
            path = pathSegment(index, classOf(child).name, pageOf(child), tagOf(child)) + '/' + path;
            return true;
        }
    }
    return false;
}

/// The record with this key; kNoRecord when the window does not have it now.
[[nodiscard]] inline std::size_t findRecord(const std::vector<ViewRecord>& views, std::string_view key) {
    std::size_t begin = 0;
    std::size_t end = views.size();
    while (true) {
        const std::size_t slash = key.find('/');
        const bool isLast = slash == std::string_view::npos;
        const std::string_view segment = key.substr(0, slash);
        std::size_t at = begin;
        while (at < end &&
               pathSegment(views[at].index, views[at].className, isLast ? -1 : views[at].page, -1) != segment)
            at = views[at].subtreeEnd;
        if (at >= end)
            return kNoRecord;
        if (isLast)
            return at;
        key.remove_prefix(slash + 1);
        begin = at + 1;
        end = views[at].subtreeEnd;
    }
}

// ------------------------------------------------------------------------------
// What a view shows
// ------------------------------------------------------------------------------

/// A plain CParamDisplay makes its text in draw() (cparamdisplay.cpp:174-192), with a protected function.
struct ParamDisplayText : VSTGUI::CParamDisplay {
    [[nodiscard]] static std::string of(VSTGUI::CParamDisplay& display) {
        const auto member = &ParamDisplayText::valueToStringFunction;
        const ValueToStringFunction2& convert = display.*member;
        std::string text;
        if (convert && convert(display.getValue(), text, &display))
            return text;
        std::array<char, 255> digits{};
        std::snprintf(digits.data(), digits.size(), "%.*f", static_cast<int>(display.getPrecision()),
                      static_cast<double>(display.getValue()));
        return digits.data();
    }
};

/// The text that a VSTGUI control draws; empty for any other control.
[[nodiscard]] inline std::string textOf(VSTGUI::CControl& control) {
    if (const auto* const menu = dynamic_cast<const VSTGUI::COptionMenu*>(&control)) {
        const VSTGUI::CMenuItem* const entry = menu->getEntry(menu->getCurrentIndex(true));
        return entry != nullptr ? entry->getTitle().getString() : std::string();
    }
    if (const auto* const label = dynamic_cast<const VSTGUI::CTextLabel*>(&control))
        return label->getText().getString();
    if (auto* const display = dynamic_cast<VSTGUI::CParamDisplay*>(&control))
        return ParamDisplayText::of(*display);
    if (const auto* const button = dynamic_cast<const VSTGUI::CTextButton*>(&control))
        return button->getTitle().getString();
    if (const auto* const box = dynamic_cast<const VSTGUI::CCheckBox*>(&control))
        return box->getTitle().getString();
    std::string names;
    if (const auto* const segments = dynamic_cast<const VSTGUI::CSegmentButton*>(&control)) {
        for (const VSTGUI::CSegmentButton::Segment& segment : segments->getSegments())
            names += (names.empty() ? "" : " | ") + segment.name.getString();
    }
    return names;
}

/// Adds one line per entry to `lines`; those of a submenu follow their entry, indented.
inline void addMenuEntries(const VSTGUI::COptionMenu& menu, const std::string& indent, std::string& lines) {
    for (std::int32_t i = 0; i < menu.getNbEntries(); ++i) {
        const VSTGUI::CMenuItem* const entry = menu.getEntry(i);
        if (entry == nullptr)
            continue;
        lines += indent;
        lines += entry->isSeparator() ? std::string("(separator)") : entry->getTitle().getString();
        lines += entry->isChecked() ? ", checked" : ", not checked";
        lines += entry->isEnabled() ? ", enabled\n" : ", disabled\n";
        if (const VSTGUI::COptionMenu* const submenu = entry->getSubmenu())
            addMenuEntries(*submenu, indent + "  ", lines);
    }
}

[[nodiscard]] inline std::string tooltipOf(const VSTGUI::CView& view) {
    std::uint32_t size = 0;
    if (!view.getAttributeSize(VSTGUI::kCViewTooltipAttribute, size) || size == 0)
        return {};
    std::string text(size, '\0');
    std::uint32_t read = 0;
    if (!view.getAttribute(VSTGUI::kCViewTooltipAttribute, size, text.data(), read))
        return {};
    text.resize(text.find_last_not_of('\0') + 1);  // it is stored with the zero at its end
    return text;
}

// ------------------------------------------------------------------------------
// Taking a snapshot
// ------------------------------------------------------------------------------

class SnapshotWriter {
public:
    SnapshotWriter(const EditorWindowsHooks& hooks, std::vector<ViewRecord>& views) : hooks_(hooks), views_(views) {}

    void write(const VSTGUI::CFrame& frame) {
        addChildren(frame, kNoRecord);
        views_.resize(count_);
        for (const std::string& path : hooks_.namedViews) {
            const std::size_t named = findRecord(views_, viewKey(path));
            if (named != kNoRecord)
                views_[named].mustMove = true;
        }
    }

private:
    void addChildren(const VSTGUI::CViewContainer& container, std::size_t parent) {
        std::int32_t index = 0;
        for (VSTGUI::ViewIterator it(&container); *it != nullptr; ++it, ++index) {
            const std::size_t record = count_++;
            if (record == views_.size())
                views_.emplace_back();
            views_[record].parent = parent;
            views_[record].index = index;
            fill(**it, views_[record]);
            if (const VSTGUI::CViewContainer* const inner = (*it)->asViewContainer())
                addChildren(*inner, record);  // may move the records
            views_[record].subtreeEnd = count_;
        }
    }

    /// Sets every member that belongs to the view alone: the record may hold another view of an earlier snapshot.
    void fill(VSTGUI::CView& view, ViewRecord& record) const {
        const ViewClass& viewClass = classOf(view);
        record.className = viewClass.name;
        record.tag = tagOf(view);
        record.page = pageOf(view);
        record.rectangle = view.getViewSize();
        record.visible = view.isVisible();
        record.alpha = view.getAlphaValue();
        record.mouseEnabled = view.getMouseEnabled();

        auto* const control = dynamic_cast<VSTGUI::CControl*>(&view);
        record.isControl = control != nullptr;
        record.value = control != nullptr ? control->getValue() : 0.0;
        record.minimum = control != nullptr ? control->getMin() : 0.0;
        record.maximum = control != nullptr ? control->getMax() : 0.0;
        record.text = control != nullptr ? textOf(*control) : std::string();
        record.menu.clear();
        if (const auto* const menu = dynamic_cast<const VSTGUI::COptionMenu*>(control))
            addMenuEntries(*menu, {}, record.menu);
        record.tooltip = tooltipOf(view);

        std::optional<std::string> description;
        if (hooks_.describe)
            description = hooks_.describe(view);
        if (!description && !viewClass.fromVstgui)
            description = describeSharedView(view);
        record.described = viewClass.fromVstgui || description.has_value();
        record.description = std::move(description).value_or(std::string());

        record.mustMove = !viewClass.fromVstgui || record.tag != -1;
        record.showsProcessorData = hooks_.showsProcessorData && hooks_.showsProcessorData(view);
    }

    const EditorWindowsHooks& hooks_;
    std::vector<ViewRecord>& views_;
    std::size_t count_ = 0;
};

} // namespace SnapshotDetail

/// Fills `into`, whose memory is reused.
inline void takeSnapshot(VSTGUI::CFrame& frame, const EditorWindowsHooks& hooks, WindowSnapshot& into) {
    SnapshotDetail::SnapshotWriter(hooks, into.views).write(frame);
}
[[nodiscard]] inline WindowSnapshot takeSnapshot(VSTGUI::CFrame& frame, const EditorWindowsHooks& hooks) {
    WindowSnapshot snapshot;
    takeSnapshot(frame, hooks, snapshot);
    return snapshot;
}

/// The path of a record.
[[nodiscard]] inline std::string viewPath(const WindowSnapshot& snapshot, std::size_t record) {
    std::string path;
    for (std::size_t at = record; at != kNoRecord; at = snapshot.views[at].parent) {
        const ViewRecord& view = snapshot.views[at];
        const bool isLast = at == record;
        const std::string segment =
            SnapshotDetail::pathSegment(view.index, view.className, isLast ? -1 : view.page, view.tag);
        path = isLast ? segment : segment + '/' + path;
    }
    return path;
}
/// The path of a living view; empty when it is not in the window.
[[nodiscard]] inline std::string viewPath(VSTGUI::CFrame& frame, const VSTGUI::CView& view) {
    std::string path;
    return SnapshotDetail::findPath(frame, view, path) ? path : std::string();
}

enum class CompareViews : std::uint8_t { All, WithoutProcessorData };

namespace SnapshotDetail {

[[nodiscard]] inline bool sameNumber(double a, double b) { return a == b || std::abs(a - b) <= 1e-9; }
[[nodiscard]] inline bool sameRectangle(const VSTGUI::CRect& a, const VSTGUI::CRect& b) {
    return sameNumber(a.left, b.left) && sameNumber(a.top, b.top) && sameNumber(a.right, b.right) &&
           sameNumber(a.bottom, b.bottom);
}

[[nodiscard]] inline std::string asText(double number) {
    std::array<char, 32> digits{};
    std::snprintf(digits.data(), digits.size(), "%.9g", number);
    return digits.data();
}
[[nodiscard]] inline std::string asText(bool state) { return state ? "yes" : "no"; }
/// Left, top, right, bottom.
[[nodiscard]] inline std::string asText(const VSTGUI::CRect& rectangle) {
    return asText(rectangle.left) + ", " + asText(rectangle.top) + ", " + asText(rectangle.right) + ", " +
           asText(rectangle.bottom);
}

class SnapshotComparison {
public:
    SnapshotComparison(const WindowSnapshot& expected, const WindowSnapshot& found, CompareViews which)
        : expected_(expected), found_(found), which_(which) {}

    [[nodiscard]] std::vector<EditorWindowsFinding> run() {
        compareSiblings({.begin = 0, .end = expected_.views.size()}, {.begin = 0, .end = found_.views.size()});
        return std::move(findings_);
    }

private:
    /// The views of one container: its first record, and the first one behind them.
    struct Siblings {
        std::size_t begin;
        std::size_t end;
    };

    [[nodiscard]] static Siblings below(const WindowSnapshot& snapshot, std::size_t record) {
        return {.begin = record + 1, .end = snapshot.views[record].subtreeEnd};
    }
    [[nodiscard]] static std::vector<std::size_t> recordsOf(const WindowSnapshot& snapshot, Siblings siblings) {
        std::vector<std::size_t> records;
        for (std::size_t at = siblings.begin; at < siblings.end; at = snapshot.views[at].subtreeEnd)
            records.push_back(at);
        return records;
    }

    void compareSiblings(Siblings expected, Siblings found) {
        if (!haveSameClasses(expected, found)) {
            compareByBestMatch(recordsOf(expected_, expected), recordsOf(found_, found));
            return;
        }
        std::size_t f = found.begin;
        for (std::size_t e = expected.begin; e < expected.end; e = expected_.views[e].subtreeEnd) {
            compareViews(e, f);
            f = found_.views[f].subtreeEnd;
        }
    }

    [[nodiscard]] bool haveSameClasses(Siblings expected, Siblings found) const {
        std::size_t e = expected.begin;
        std::size_t f = found.begin;
        while (e < expected.end && f < found.end) {
            if (expected_.views[e].className != found_.views[f].className)
                return false;
            e = expected_.views[e].subtreeEnd;
            f = found_.views[f].subtreeEnd;
        }
        return e >= expected.end && f >= found.end;
    }

    /// How well two views go together. The class counts more than all rectangles and tags of a container, and any pair
    /// more than none, so that a view of another class at the same place is a difference of the class.
    [[nodiscard]] std::int64_t matchOf(std::size_t e, std::size_t f) const {
        const ViewRecord& expected = expected_.views[e];
        const ViewRecord& found = found_.views[f];
        if (expected.className != found.className)
            return 1;
        return (std::int64_t{1} << 32) + (sameRectangle(expected.rectangle, found.rectangle) ? 2 : 0) +
               (expected.tag == found.tag ? 1 : 0);
    }

    /// A view that is missing in the middle moves all behind it, so the index does not tell which views belong together:
    /// the best match in the same order does.
    void compareByBestMatch(const std::vector<std::size_t>& expected, const std::vector<std::size_t>& found) {
        const std::size_t width = found.size() + 1;
        std::vector<std::int64_t> best((expected.size() + 1) * width, 0);  // of what is left from (e, f) on
        for (std::size_t e = expected.size(); e-- > 0;) {
            for (std::size_t f = found.size(); f-- > 0;) {
                best[e * width + f] = std::max({matchOf(expected[e], found[f]) + best[(e + 1) * width + f + 1],
                                                best[(e + 1) * width + f], best[e * width + f + 1]});
            }
        }
        std::size_t e = 0;
        std::size_t f = 0;
        while (e < expected.size() && f < found.size()) {
            const std::int64_t here = best[e * width + f];
            if (here == matchOf(expected[e], found[f]) + best[(e + 1) * width + f + 1])
                compareViews(expected[e++], found[f++]);
            else if (here == best[(e + 1) * width + f])
                addView("view_missing", expected_, expected[e++]);
            else
                addView("view_extra", found_, found[f++]);
        }
        while (e < expected.size())
            addView("view_missing", expected_, expected[e++]);
        while (f < found.size())
            addView("view_extra", found_, found[f++]);
    }

    void compareViews(std::size_t e, std::size_t f) {
        const ViewRecord& expected = expected_.views[e];
        const ViewRecord& found = found_.views[f];
        if (expected.className != found.className) {
            addField(e, "class", expected.className, found.className);
            return;  // two views that have nothing to do with each other
        }
        if (which_ == CompareViews::All || !(expected.showsProcessorData || found.showsProcessorData))
            compareFields(e, expected, found);
        if (expected.page == found.page) {
            compareSiblings(below(expected_, e), below(found_, f));
            return;
        }
        // Two pages have no view in common.
        for (const std::size_t record : recordsOf(expected_, below(expected_, e)))
            addView("view_missing", expected_, record);
        for (const std::size_t record : recordsOf(found_, below(found_, f)))
            addView("view_extra", found_, record);
    }

    void compareFields(std::size_t e, const ViewRecord& expected, const ViewRecord& found) {
        if (!sameRectangle(expected.rectangle, found.rectangle))
            addField(e, "rectangle", asText(expected.rectangle), asText(found.rectangle));
        compareState(e, "visible", expected.visible, found.visible);
        compareNumber(e, "alpha", expected.alpha, found.alpha);
        compareState(e, "mouse-enabled", expected.mouseEnabled, found.mouseEnabled);
        compareNumber(e, "value", expected.value, found.value);
        compareNumber(e, "minimum", expected.minimum, found.minimum);
        compareNumber(e, "maximum", expected.maximum, found.maximum);
        compareText(e, "text", expected.text, found.text);
        compareText(e, "menu", expected.menu, found.menu);
        compareText(e, "tooltip", expected.tooltip, found.tooltip);
        compareText(e, "describe", expected.description, found.description);
    }
    void compareState(std::size_t e, const char* field, bool expected, bool found) {
        if (expected != found)
            addField(e, field, asText(expected), asText(found));
    }
    void compareNumber(std::size_t e, const char* field, double expected, double found) {
        if (!sameNumber(expected, found))
            addField(e, field, asText(expected), asText(found));
    }
    void compareText(std::size_t e, const char* field, const std::string& expected, const std::string& found) {
        if (expected != found)
            addField(e, field, expected, found);
    }

    void addField(std::size_t e, const char* field, const std::string& expected, const std::string& found) {
        findings_.push_back({.kind = "differs",
                             .path = viewPath(expected_, e),
                             .field = field,
                             .expected = expected,
                             .found = found});
    }
    void addView(const char* kind, const WindowSnapshot& snapshot, std::size_t record) {
        findings_.push_back({.kind = kind, .path = viewPath(snapshot, record)});
    }

    const WindowSnapshot& expected_;
    const WindowSnapshot& found_;
    CompareViews which_;
    std::vector<EditorWindowsFinding> findings_;
};

} // namespace SnapshotDetail

/// differs, view_missing and view_extra, with kind, path, field, expected and found; the caller knows the place. What
/// is below a missing or extra view is left out. The path is that of the expected window; for an extra view, that of
/// the found one.
[[nodiscard]] inline std::vector<EditorWindowsFinding> compareSnapshots(const WindowSnapshot& expected,
                                                                        const WindowSnapshot& found,
                                                                        CompareViews which = CompareViews::All) {
    return SnapshotDetail::SnapshotComparison(expected, found, which).run();
}

/// One not_described for each record that nobody describes, with kind and path.
[[nodiscard]] inline std::vector<EditorWindowsFinding> findUndescribedViews(const WindowSnapshot& snapshot) {
    std::vector<EditorWindowsFinding> findings;
    for (std::size_t record = 0; record < snapshot.views.size(); ++record) {
        if (!snapshot.views[record].described)
            findings.push_back({.kind = "not_described", .path = viewPath(snapshot, record)});
    }
    return findings;
}

} // namespace Krate::TestSupport::EditorWindowsProbeDetail

#endif
