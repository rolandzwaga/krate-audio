#pragma once

// ==============================================================================
// PerEditorViews - one set of cached view pointers per open editor window
// ==============================================================================
// A host may show two editor windows of one plugin instance, and both share the controller. A controller that caches
// "the" drawer or "the" display drives the window that opened last, whichever window was clicked, and loses the
// pointers of both when either closes. With this, `Views` (a plugin's struct of raw, non-owning pointers) exists once
// per window: createCustomView and didOpen fill of(editor), a refresh runs over forEach, willClose calls forget(editor).
//
// A null editor is a key like any other: a headless test may call the delegate methods without an editor.
// UI thread only.
// ==============================================================================

#include <algorithm>
#include <list>

namespace VSTGUI {
class VST3Editor;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Krate::Plugins {

template <typename Views>
class PerEditorViews {
public:
    /// The views of `editor`; an empty set the first time, built in place, because a slot (view_slot.h) cannot be
    /// moved. The reference stays valid until forget(editor).
    [[nodiscard]] Views& of(VSTGUI::VST3Editor* editor) {
        if (Views* known = find(editor))
            return *known;
        return entries_.emplace_back(editor).views;
    }

    /// The views of `editor`, nullptr when it has none (never opened, or forgotten).
    [[nodiscard]] Views* find(const VSTGUI::VST3Editor* editor) noexcept {
        const auto it = entryOf(editor);
        return it == entries_.end() ? nullptr : &it->views;
    }

    /// The views of the window that opened last among those still open; nullptr when none is.
    [[nodiscard]] const Views* newest() const noexcept { return entries_.empty() ? nullptr : &entries_.back().views; }
    [[nodiscard]] VSTGUI::VST3Editor* newestEditor() const noexcept {
        return entries_.empty() ? nullptr : entries_.back().editor;
    }

    void forget(const VSTGUI::VST3Editor* editor) {
        entries_.remove_if([editor](const Entry& entry) { return entry.editor == editor; });
    }

    /// Forgets the editor, but hands out its set untouched: references to it stay valid as long as the answer lives.
    [[nodiscard]] PerEditorViews take(const VSTGUI::VST3Editor* editor) {
        PerEditorViews taken;
        if (const auto it = entryOf(editor); it != entries_.end())
            taken.entries_.splice(taken.entries_.end(), entries_, it);
        return taken;
    }

    [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }

    template <typename Function>
    void forEach(Function function) {
        for (Entry& entry : entries_)
            function(entry.views);
    }
    template <typename Function>
    void forEach(Function function) const {
        for (const Entry& entry : entries_)
            function(entry.views);
    }

private:
    struct Entry {
        explicit Entry(VSTGUI::VST3Editor* key) : editor(key) {}
        VSTGUI::VST3Editor* editor;  // compared, handed back by newestEditor(), never dereferenced here
        Views views{};
    };

    [[nodiscard]] typename std::list<Entry>::iterator entryOf(const VSTGUI::VST3Editor* editor) noexcept {
        return std::find_if(entries_.begin(), entries_.end(),
                            [editor](const Entry& entry) { return entry.editor == editor; });
    }

    std::list<Entry> entries_;  // a list: of() hands out references
};

} // namespace Krate::Plugins
