#pragma once

// ==============================================================================
// Preset browser probe: every editor window opens its own browser
// ==============================================================================
// A host may show two editor windows of one plugin instance. Each window has its own Presets and Save buttons and its
// own overlays (PresetBrowserView, SavePresetDialogView). A controller that remembers one browser for all windows
// opens it in the wrong window, or in none, and forgets it when either window closes: seven plugins did that until
// 2026-12-27, and Seraphis needed two presses after the browser had closed itself.
//
// checkPresetBrowserPerEditor opens two editors on one controller and presses the real buttons:
//   1. a press opens one overlay, in the window that was pressed, and none in the other;
//   2. after the overlay closes itself (its Close button, a preset load), one press opens it again;
//   3. two preset buttons in one editor (Ruinae, Membrum) open two different browsers;
//   4. a window keeps working after the other one closed, whichever closes first.
//
// Every plugin's editor tests call it (tools/lint-plugin-editor-baseline.js).
// ==============================================================================

#include "editor_lifecycle_harness.h"
#include "temp_preset_dirs.h"

#include "ui/outline_button.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"

#include "base/source/updatehandler.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

struct PresetBrowserExpectation {
    const char* templateName = "editor";
    const char* presetsTitle = "Presets";  ///< the text of the button that opens a preset browser
    std::size_t presetsButtons = 1;        ///< how many of them the editor has
    const char* saveTitle = nullptr;       ///< the text of the button that opens a save dialog; nullptr: none
    std::size_t saveButtons = 0;
    /// Rebuilds the controller's preset manager(s) over these folders, so no test reads the user's presets.
    std::function<void(const std::filesystem::path& user, const std::filesystem::path& factory)> usePresetDirs = nullptr;
    /// Shows the page that holds the buttons, when a new window does not show it: a tab container does not switch in a
    /// frame without a platform window. Empty: nothing to do.
    std::function<void(VSTGUI::CFrame& frame)> showButtons = nullptr;
};

namespace PresetBrowserProbeDetail {

/// A headless editor on `controller`, closed at the latest on destruction.
class ProbeEditor {
public:
    ProbeEditor(Steinberg::Vst::EditController& controller, const char* templateName, const std::string& uidescPath)
        : editor_(new VSTGUI::VST3Editor(&controller, templateName, uidescPath.c_str())) {
        Steinberg::IPlugView* view = editor_;
        REQUIRE(view->attached(nullptr, nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor_->getFrame() != nullptr);
    }
    /// A host's idle timer delivers queued parameter updates while the controller lives; a test has no run loop. Left in
    /// the queue of the process, a later case would deliver them to watchers of a controller that is gone.
    ~ProbeEditor() {
        close();
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    }
    ProbeEditor(const ProbeEditor&) = delete;
    ProbeEditor& operator=(const ProbeEditor&) = delete;
    ProbeEditor(ProbeEditor&&) = delete;
    ProbeEditor& operator=(ProbeEditor&&) = delete;

    void close() {
        if (editor_ == nullptr)
            return;
        Steinberg::IPlugView* view = std::exchange(editor_, nullptr);
        view->removed();  // -> willClose
        view->release();
    }

    [[nodiscard]] VSTGUI::CFrame& frame() const { return *editor_->getFrame(); }

private:
    VSTGUI::VST3Editor* editor_;
};

[[nodiscard]] inline bool isPresetOverlay(VSTGUI::CView* view) {
    return dynamic_cast<Krate::Plugins::PresetBrowserView*>(view) != nullptr ||
           dynamic_cast<Krate::Plugins::SavePresetDialogView*>(view) != nullptr;
}

/// The buttons that show `title`, depth first. The overlays are left out: they have a Save button of their own.
inline void collectButtons(VSTGUI::CViewContainer& container, const std::string& title,
                           std::vector<VSTGUI::CView*>& out) {
    container.forEachChild([&title, &out](VSTGUI::CView* child) {
        if (isPresetOverlay(child))
            return;
        if (const auto* button = dynamic_cast<Krate::Plugins::OutlineButton*>(child);
            button != nullptr && button->title() == title)
            out.push_back(child);
        if (const auto* button = dynamic_cast<Krate::Plugins::OutlineBrowserButton*>(child);
            button != nullptr && button->title() == title)
            out.push_back(child);
        if (auto* sub = child->asViewContainer())
            collectButtons(*sub, title, out);
    });
}

/// Every open overlay of the window.
[[nodiscard]] inline std::set<VSTGUI::CView*> openOverlays(VSTGUI::CFrame& frame) {
    std::set<VSTGUI::CView*> open;
    frame.forEachChild([&open](VSTGUI::CView* child) {
        if (const auto* browser = dynamic_cast<Krate::Plugins::PresetBrowserView*>(child);
            browser != nullptr && browser->isOpen())
            open.insert(child);
        if (const auto* dialog = dynamic_cast<Krate::Plugins::SavePresetDialogView*>(child);
            dialog != nullptr && dialog->isOpen())
            open.insert(child);
    });
    return open;
}

/// Closes an overlay the way it closes itself.
inline void closeOverlay(VSTGUI::CView* overlay) {
    if (auto* browser = dynamic_cast<Krate::Plugins::PresetBrowserView*>(overlay))
        browser->onCloseClicked();
    if (auto* dialog = dynamic_cast<Krate::Plugins::SavePresetDialogView*>(overlay))
        dialog->close();
}

inline void press(VSTGUI::CView& button) {
    VSTGUI::CPoint where = button.getViewSize().getCenter();
    (void)button.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// Steps 1 to 3 for every button of `pressed`; `other` is the second window, nullptr when it is closed.
inline void checkButtons(ProbeEditor& pressed, ProbeEditor* other, const char* title, std::size_t expectedButtons,
                         bool opensBrowser) {
    INFO("button \"" << title << "\"");
    std::vector<VSTGUI::CView*> buttons;
    collectButtons(pressed.frame(), title, buttons);
    REQUIRE(buttons.size() == expectedButtons);

    std::set<VSTGUI::CView*> opened;
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        for (int round = 0; round < 2; ++round) {
            INFO("button " << i << ", press " << round);
            press(*buttons[i]);
            const auto open = openOverlays(pressed.frame());
            CHECK(open.size() == 1);
            if (other != nullptr) {
                const auto elsewhere = openOverlays(other->frame());
                CHECK(elsewhere.empty());
                for (auto* overlay : elsewhere)
                    closeOverlay(overlay);
            }
            for (auto* overlay : open) {
                if (opensBrowser)
                    CHECK(dynamic_cast<Krate::Plugins::PresetBrowserView*>(overlay) != nullptr);
                opened.insert(overlay);
                closeOverlay(overlay);
            }
            CHECK(openOverlays(pressed.frame()).empty());
        }
    }
    CHECK(opened.size() == expectedButtons);
}

inline void checkEditor(ProbeEditor& pressed, ProbeEditor* other, const PresetBrowserExpectation& expected) {
    checkButtons(pressed, other, expected.presetsTitle, expected.presetsButtons, true);
    if (expected.saveTitle != nullptr)
        checkButtons(pressed, other, expected.saveTitle, expected.saveButtons, false);
}

} // namespace PresetBrowserProbeDetail

/// The whole contract at the top of this file. `controller` is initialized and has no editor open.
inline void checkPresetBrowserPerEditor(Steinberg::Vst::EditController& controller,
                                        const std::string& uidescAbsolutePath,
                                        const PresetBrowserExpectation& expected) {
    using namespace PresetBrowserProbeDetail;
    ensureVstguiInitialized();
    const TempPresetDirs dirs;
    REQUIRE(expected.usePresetDirs);
    expected.usePresetDirs(dirs.user(), dirs.factory());

    for (const bool firstClosesFirst : {false, true}) {
        INFO((firstClosesFirst ? "the first window closes first" : "the second window closes first"));
        ProbeEditor first(controller, expected.templateName, uidescAbsolutePath);
        if (expected.showButtons)
            expected.showButtons(first.frame());
        {
            INFO("only the first window");
            checkEditor(first, nullptr, expected);
        }
        ProbeEditor second(controller, expected.templateName, uidescAbsolutePath);
        if (expected.showButtons)
            expected.showButtons(second.frame());
        {
            INFO("two windows, pressing in the first");
            checkEditor(first, &second, expected);
        }
        {
            INFO("two windows, pressing in the second");
            checkEditor(second, &first, expected);
        }
        ProbeEditor& closing = firstClosesFirst ? first : second;
        ProbeEditor& staying = firstClosesFirst ? second : first;
        closing.close();
        {
            INFO("the window that stays");
            checkEditor(staying, nullptr, expected);
        }
        staying.close();
    }
}

} // namespace Krate::TestSupport
