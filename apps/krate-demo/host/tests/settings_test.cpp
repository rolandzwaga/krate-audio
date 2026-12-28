// Krate Demo host tests: the in-process editor's settings redirect (specs/krate-demo-phase5 tasks.md T024; plan §6
// rule 3, §7.1 row "SC-049 gate clause, FR-127"; spec FR-127, SC-049 gate clause). The one gate case that opens an
// editor: the fixture's, headless through PluginUiCalls (createEditorView, attached(nullptr, ...)), the Phase 3 fixture
// tests' method (fixture-plugin/tests/fixture_test_support.cpp:526-531), with no top-level window and no desktop.
// Red until G6: the scaffold fixture answers no request.

#include "host_test_support.h"

#include "editor_lifecycle_harness.h"
#include "plugin_ui_calls.h"
#include "scoped_settings_dir.h"
#include "scoped_user_profile.h"

#include "pluginterfaces/gui/iplugview.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace {

using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostSessionFixture;

// Every file under `root` (recursive): path -> {size, last write time}. A missing root gives an empty listing.
using Listing = std::map<std::filesystem::path, std::pair<std::uintmax_t, std::int64_t>>;

Listing listTree(const std::filesystem::path& root)
{
    Listing out;
    std::error_code ec;
    if (!std::filesystem::exists(root, ec))
        return out;
    for (std::filesystem::recursive_directory_iterator it(
             root, std::filesystem::directory_options::skip_permission_denied, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code entryEc;
        const auto size = it->is_regular_file(entryEc) ? it->file_size(entryEc) : std::uintmax_t{0};
        const auto written = it->last_write_time(entryEc).time_since_epoch().count();
        out.emplace(it->path(), std::make_pair(size, static_cast<std::int64_t>(written)));
    }
    return out;
}

// The places outside the temp directory that Krate code writes settings and presets to: getAppSettingsDirectory =
// %APPDATA%\Krate Audio\<plugin> (plugins/shared/src/platform/preset_paths.cpp:53-60) and the user preset root
// %USERPROFILE%\Documents\Krate Audio. Only listed (read), never written.
struct OutsideListings {
    Listing appData;
    Listing userDocuments;

    bool operator==(const OutsideListings&) const = default;
};

OutsideListings listOutside(const std::optional<std::string>& appData, const std::optional<std::string>& userProfile)
{
    OutsideListings out;
    if (appData)
        out.appData = listTree(std::filesystem::path(*appData) / "Krate Audio");
    if (userProfile)
        out.userDocuments = listTree(std::filesystem::path(*userProfile) / "Documents" / "Krate Audio");
    return out;
}

// Runs `fn` on the session's UI thread and waits for it (every IPlugView call is a UI-thread call, FR-004; one off
// the UI thread fails the fixture teardown's offUiCalls CHECK).
void runOnUi(HostSessionFixture& fx, std::function<void()> fn)
{
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    HostTestAccess::postToUi(fx.app(), [fn = std::move(fn), done] {
        fn();
        done->set_value();
    });
    REQUIRE(finished.wait_for(std::chrono::seconds{30}) == std::future_status::ready);
}

} // namespace

TEST_CASE("KrateDemoHost_InProcessEditorRedirectsProfile", "[krate-demo][host][settings]")
{
    using Krate::TestSupport::readEnv;

    // The previous values are a profile of this case's own. The one the process started with is shared by every shard
    // of a gate: another case can write there during this one, and a folder another case left there can show a new time
    // on the second listing without any write (NTFS refreshes the times in a directory's index lazily).
    const Krate::DemoHost::Test::RedirectedSettings outer;

    const std::optional<std::string> previousAppData = readEnv("APPDATA");
    const std::optional<std::string> previousUserProfile = readEnv("USERPROFILE");
    const OutsideListings outsideBefore = listOutside(previousAppData, previousUserProfile);

    {
        // The pair on one temp directory, declared before every object that can start a settings thread
        // (scoped_settings_dir.h:80-81), so the session's threads have joined before the restore.
        Krate::TestSupport::ScopedSettingsDirRedirect redirect;
        Krate::DemoHost::Test::ScopedUserProfile profile(redirect.root());
        const std::optional<std::string> tempDir = redirect.root().string();

        HostSessionFixture fx("InProcessEditorRedirectsProfile");
        fx.loadFixture();
        Krate::DemoHost::PluginUiCalls* ui = HostTestAccess::uiCalls(fx.app());
        REQUIRE(ui != nullptr);

        Steinberg::IPlugView* view = nullptr;
        Steinberg::tresult attached = Steinberg::kResultFalse;
        runOnUi(fx, [&] {
            view = ui->createEditorView();
            if (view != nullptr)
                attached = ui->attached(view, nullptr, Krate::TestSupport::nativePlatformType());
        });
        REQUIRE(view != nullptr);
        CHECK(attached == Steinberg::kResultTrue);

        // While the view is attached, both variables name the case's temp directory.
        CHECK(readEnv("APPDATA") == tempDir);
        CHECK(readEnv("USERPROFILE") == tempDir);

        runOnUi(fx, [&] {
            if (attached == Steinberg::kResultTrue)
                ui->removed(view);
            view->release(); // the one reference createEditorView handed over
            view = nullptr;
        });
    }

    // After removed() and the scopes' end, both read their previous values again.
    CHECK(readEnv("APPDATA") == previousAppData);
    CHECK(readEnv("USERPROFILE") == previousUserProfile);

    // Nothing outside the temp directory was written.
    CHECK(listOutside(previousAppData, previousUserProfile) == outsideBefore);
}
