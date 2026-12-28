#pragma once

// ==============================================================================
// Preset overlays - the preset browser and save dialog of one editor window
// ==============================================================================
// PresetBrowserView and SavePresetDialogView are direct children of an editor's frame, added in didOpen and hidden
// until a button opens them. A host may show two windows of one plugin instance, so a controller never remembers "the"
// browser: a button hands over the editor it was created for (createCustomView's `editor`), and these functions find
// that window's overlay in its frame. Nothing is cached, so nothing has to be forgotten when a window closes.
//
// `index` counts the overlays of one kind in the order they were added (Ruinae: synth 0, arp 1; Membrum: kit 0, pad 1).
// Every function accepts a window without a frame or without that overlay and then does nothing.
// UI thread only.
// ==============================================================================

#include "editor_zoom.h"
#include "preset_browser_view.h"
#include "save_preset_dialog_view.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace Krate::Plugins {

[[nodiscard]] inline VSTGUI::CFrame* frameOf(const VSTGUI::VST3Editor* editor) {
    return editor == nullptr ? nullptr : editor->getFrame();
}

/// The `index`-th direct child of type `View`, nullptr when there are fewer.
template <typename View>
[[nodiscard]] View* overlayIn(const VSTGUI::CFrame* frame, std::size_t index = 0) {
    std::vector<View*> found;
    if (frame != nullptr)
        frame->getChildViewsOfType<View>(found);
    return index < found.size() ? found[index] : nullptr;
}

[[nodiscard]] inline PresetBrowserView* presetBrowserIn(const VSTGUI::CFrame* frame, std::size_t index = 0) {
    return overlayIn<PresetBrowserView>(frame, index);
}

/// True while a preset browser or save dialog of the window is open: it owns the keyboard.
[[nodiscard]] inline bool presetOverlayIsOpenIn(const VSTGUI::CFrame* frame) {
    std::vector<PresetBrowserView*> browsers;
    std::vector<SavePresetDialogView*> dialogs;
    if (frame != nullptr) {
        frame->getChildViewsOfType<PresetBrowserView>(browsers);
        frame->getChildViewsOfType<SavePresetDialogView>(dialogs);
    }
    const auto isOpen = [](const auto* overlay) { return overlay->isOpen(); };
    return std::any_of(browsers.begin(), browsers.end(), isOpen) || std::any_of(dialogs.begin(), dialogs.end(), isOpen);
}

/// Adds a closed browser over the whole editor area, in unzoomed coordinates. The frame owns it.
inline PresetBrowserView* addPresetBrowser(VSTGUI::CFrame& frame, PresetManager& manager,
                                           std::vector<std::string> tabLabels) {
    auto* browser = new PresetBrowserView(frameDesignRect(frame), &manager, std::move(tabLabels));
    frame.addView(browser);
    return browser;
}

/// Adds a closed save dialog over the whole editor area. The frame owns it.
inline void addSavePresetDialog(VSTGUI::CFrame& frame, PresetManager& manager,
                                std::vector<std::string> categories = {}) {
    frame.addView(new SavePresetDialogView(frameDesignRect(frame), &manager, std::move(categories)));
}

/// Opens the browser on the tab it showed last. An open one stays as it is.
inline void openPresetBrowserIn(const VSTGUI::CFrame* frame, std::size_t index = 0) {
    if (auto* browser = presetBrowserIn(frame, index); browser != nullptr && !browser->isOpen())
        browser->open();
}

/// Opens the browser on the tab of `subcategory`. An open one stays as it is.
inline void openPresetBrowserAt(const VSTGUI::CFrame* frame, const std::string& subcategory) {
    if (auto* browser = presetBrowserIn(frame); browser != nullptr && !browser->isOpen())
        browser->open(subcategory);
}

inline void closePresetBrowserIn(const VSTGUI::CFrame* frame, std::size_t index = 0) {
    if (auto* browser = presetBrowserIn(frame, index); browser != nullptr && browser->isOpen())
        browser->close();
}

/// Opens the save dialog on `subcategory`. An open one stays as it is.
inline void openSavePresetDialogIn(const VSTGUI::CFrame* frame, const std::string& subcategory) {
    if (auto* dialog = overlayIn<SavePresetDialogView>(frame); dialog != nullptr && !dialog->isOpen())
        dialog->open(subcategory);
}

} // namespace Krate::Plugins
