// ==============================================================================
// A failed preset save leaves no file, a failed overwrite keeps the old bytes, and the UI shows the error
// (specs/state-path-audit fix plan T0, finding F9)
// ==============================================================================

#include "preset/preset_manager.h"
#include "preset/preset_manager_config.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"

#include "public.sdk/source/common/memorystream.h"
#include "test_helpers/editor_lifecycle_harness.h"   // ensureVstguiInitialized (the views build VSTGUI controls)

#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/controls/cbuttons.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace fs = std::filesystem;

Krate::Plugins::PresetManagerConfig saveFailConfig() {
    return Krate::Plugins::PresetManagerConfig{
        .processorUID = Steinberg::FUID(0x5A7EFA11, 0x5A7EFA12, 0x5A7EFA13, 0x5A7EFA14),
        .pluginName = "SaveFailTest",
        .pluginCategoryDesc = "Synth",
        .subcategoryNames = {"Alpha", "Beta"}};
}

/// A unique user / factory directory pair, removed on destruction.
class SaveFailDirs {
public:
    SaveFailDirs() {
        std::random_device rd;
        std::ostringstream name;
        name << "krate_preset_savefail_" << std::uniform_int_distribution<>(100000, 999999)(rd);
        root_ = fs::temp_directory_path() / name.str();
        fs::create_directories(root_ / "user");
        fs::create_directories(root_ / "factory");
    }
    ~SaveFailDirs() {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }
    SaveFailDirs(const SaveFailDirs&) = delete;
    SaveFailDirs& operator=(const SaveFailDirs&) = delete;
    SaveFailDirs(SaveFailDirs&&) = delete;
    SaveFailDirs& operator=(SaveFailDirs&&) = delete;

    [[nodiscard]] fs::path user() const { return root_ / "user"; }
    [[nodiscard]] fs::path factory() const { return root_ / "factory"; }

private:
    fs::path root_;
};

/// A manager whose state provider returns @p payload while @p failing is false, and null (as a host whose
/// component handler does not answer IComponent does) while it is true.
void installProvider(Krate::Plugins::PresetManager& manager, const bool& failing, std::string payload) {
    manager.setStateProvider([&failing, payload = std::move(payload)]() mutable -> Steinberg::IBStream* {
        if (failing) {
            return nullptr;
        }
        auto* stream = new Steinberg::MemoryStream();
        Steinberg::int32 written = 0;
        stream->write(payload.data(), static_cast<Steinberg::int32>(payload.size()), &written);
        stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        return stream;
    });
}

std::vector<char> readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Every file name under @p dir (recursive), so a stray temporary file is seen too.
std::vector<std::string> filesUnder(const fs::path& dir) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file()) {
            names.push_back(entry.path().filename().string());
        }
    }
    return names;
}

/// The container that directly holds a text label (not a text field) whose text contains @p needle, searched
/// anywhere under @p container; null when there is none. (A view's parent is only set once it is attached to a
/// frame, so the holder is found by the walk instead.)
VSTGUI::CViewContainer* holderOfLabelContaining(VSTGUI::CViewContainer& container, const std::string& needle) {
    VSTGUI::CViewContainer* found = nullptr;
    container.forEachChild([&](VSTGUI::CView* child) {
        if (found != nullptr) {
            return;
        }
        if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(child);
            label != nullptr && dynamic_cast<VSTGUI::CTextEdit*>(child) == nullptr &&
            label->getText().getString().find(needle) != std::string::npos) {
            found = &container;
        } else if (auto* inner = dynamic_cast<VSTGUI::CViewContainer*>(child)) {
            found = holderOfLabelContaining(*inner, needle);
        }
    });
    return found;
}

/// Presses the control with @p tag on @p listener, as a click on that button does.
void press(VSTGUI::IControlListener& listener, int32_t tag) {
    auto button = VSTGUI::makeOwned<VSTGUI::CTextButton>(VSTGUI::CRect(0, 0, 10, 10), nullptr, tag, "press");
    listener.valueChanged(button);
}

}  // namespace

TEST_CASE("Krate_PresetSaveFailureLeavesNoFile", "[preset][shared][state-paths]") {
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = true;
    installProvider(manager, failing, "first-state");

    SECTION("a new preset whose state cannot be obtained leaves nothing behind") {
        CHECK_FALSE(manager.savePreset("Empty", "Alpha"));
        CHECK_FALSE(manager.getLastError().empty());
        CHECK(filesUnder(dirs.user()).empty());
        CHECK(manager.scanPresets().empty());
    }

    SECTION("a failed save over an existing preset of the same name keeps the old bytes") {
        failing = false;
        REQUIRE(manager.savePreset("Kept", "Alpha"));
        const fs::path path = dirs.user() / "Alpha" / "Kept.vstpreset";
        const std::vector<char> before = readAll(path);
        REQUIRE_FALSE(before.empty());

        failing = true;
        CHECK_FALSE(manager.savePreset("Kept", "Alpha"));
        CHECK(readAll(path) == before);
        CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"Kept.vstpreset"});
    }
}

TEST_CASE("Krate_PresetOverwriteFailureKeepsOldBytes", "[preset][shared][state-paths]") {
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = false;
    installProvider(manager, failing, "first-state");
    REQUIRE(manager.savePreset("Mine", "Alpha"));
    const fs::path path = dirs.user() / "Alpha" / "Mine.vstpreset";
    const std::vector<char> before = readAll(path);
    REQUIRE_FALSE(before.empty());

    const auto list = manager.scanPresets();
    REQUIRE(list.size() == 1U);

    failing = true;
    CHECK_FALSE(manager.overwritePreset(list.front()));
    CHECK_FALSE(manager.getLastError().empty());
    CHECK(readAll(path) == before);
    CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"Mine.vstpreset"});
}

TEST_CASE("Krate_PresetOverwriteSucceedsWithNewBytes", "[preset][shared][state-paths]") {
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = false;
    installProvider(manager, failing, "first-state");
    REQUIRE(manager.savePreset("Mine", "Alpha"));
    const fs::path path = dirs.user() / "Alpha" / "Mine.vstpreset";
    const std::vector<char> before = readAll(path);

    Krate::Plugins::PresetManager second(saveFailConfig(), dirs.user(), dirs.factory());
    installProvider(second, failing, "second-state-longer");
    const auto list = second.scanPresets();
    REQUIRE(list.size() == 1U);
    REQUIRE(second.overwritePreset(list.front()));
    const std::vector<char> after = readAll(path);
    CHECK(after != before);
    const std::string afterText(after.begin(), after.end());
    CHECK(afterText.find("second-state-longer") != std::string::npos);
    CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"Mine.vstpreset"});
}

TEST_CASE("Krate_PresetBrowserShowsSaveError", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = true;
    installProvider(manager, failing, "first-state");

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &manager, {"All", "Alpha", "Beta"});
    view.openWithSaveDialog("Alpha");
    press(view, Krate::Plugins::kSaveDialogSaveTag);

    const std::string error = manager.getLastError();
    REQUIRE_FALSE(error.empty());
    auto* dialog = holderOfLabelContaining(view, error);
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());  // the save dialog stays open with the error in it
    CHECK(filesUnder(dirs.user()).empty());

    SECTION("a retry that succeeds closes the dialog") {
        failing = false;
        press(view, Krate::Plugins::kSaveDialogSaveTag);
        CHECK_FALSE(dialog->isVisible());
        CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"New Preset.vstpreset"});
    }
    view.close();
}

TEST_CASE("Krate_PresetBrowserShowsOverwriteError", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = false;
    installProvider(manager, failing, "first-state");
    REQUIRE(manager.savePreset("Mine", "Alpha"));
    const fs::path path = dirs.user() / "Alpha" / "Mine.vstpreset";
    const std::vector<char> before = readAll(path);

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &manager, {"All", "Alpha", "Beta"});
    view.open("Alpha");
    view.onPresetSelected(0);  // the only Alpha row
    view.onSaveClicked();      // a selected user preset asks to overwrite it

    failing = true;
    press(view, Krate::Plugins::kOverwriteDialogConfirmTag);

    const std::string error = manager.getLastError();
    REQUIRE_FALSE(error.empty());
    auto* dialog = holderOfLabelContaining(view, error);
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());  // the overwrite dialog stays open with the error in it
    CHECK(readAll(path) == before);
    view.close();
}

TEST_CASE("Krate_SavePresetDialogShowsSaveError", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const SaveFailDirs dirs;
    Krate::Plugins::PresetManager manager(saveFailConfig(), dirs.user(), dirs.factory());
    bool failing = true;
    installProvider(manager, failing, "first-state");

    auto dialog = VSTGUI::makeOwned<Krate::Plugins::SavePresetDialogView>(
        VSTGUI::CRect(0, 0, 960, 600), &manager, std::vector<std::string>{"Alpha", "Beta"});
    dialog->open("Alpha");
    press(*dialog, Krate::Plugins::kSavePresetDialogSaveTag);

    const std::string error = manager.getLastError();
    REQUIRE_FALSE(error.empty());
    CHECK(dialog->isOpen());  // stays open
    CHECK(holderOfLabelContaining(*dialog, error) != nullptr);
    CHECK(filesUnder(dirs.user()).empty());

    SECTION("a retry that succeeds closes it") {
        failing = false;
        press(*dialog, Krate::Plugins::kSavePresetDialogSaveTag);
        CHECK_FALSE(dialog->isOpen());
        CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"New Preset.vstpreset"});
    }
    dialog->close();
}

}} // namespace KRATE_UNITY_ID
