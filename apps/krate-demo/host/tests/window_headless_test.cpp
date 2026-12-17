// Krate Demo host tests: window operations need an open editor (specs/krate-demo-phase5 tasks.md T030; plan §7.1 row
// "SC-021 headless", §3.19; spec FR-076, SC-021 gate clause). Red until G6 (T058 test support, the host core).
//
// The fixture is loaded and no editor is ever opened, so no window is created: every window method, and editor.close,
// is answered with the named error editor_unavailable (-32018), and none of them opens an editor implicitly.

#include "host_test_support.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

namespace Krate::DemoHost::Test {

using Krate::DemoFixture::Test::requireValue;

namespace {

using json = nlohmann::json;

constexpr int kEditorUnavailableCode = -32018; // plan §3.3's table

struct WindowCall {
    std::string method;
    json params;
};

// tasks.md T030's list, each with params its request schema accepts (contracts/host-protocol/window-*.schema.json).
std::vector<WindowCall> windowCalls()
{
    return {
        {.method = "window.focus", .params = json::object()},
        {.method = "window.setContentScale", .params = {{"factor", 2.0}}},
        {.method = "window.setSize", .params = {{"width", 800}, {"height", 600}}},
        {.method = "window.info", .params = json::object()},
        {.method = "window.setTheme", .params = json::object()},
        {.method = "editor.close", .params = json::object()},
    };
}

void checkEditorUnavailable(HostSessionFixture& fx, const WindowCall& call)
{
    INFO("method " << call.method);
    const HostReply reply = fx.request(call.method, call.params);
    const auto& replyError = requireValue(reply.error);
    CHECK_FALSE(reply.result.has_value());
    CHECK(replyError.at("code") == kEditorUnavailableCode);
    CHECK(replyError.at("data").at("name") == "editor_unavailable");
}

} // namespace

TEST_CASE("KrateDemoHost_WindowOpsNeedEditor", "[krate-demo][host][window]")
{
    HostSessionFixture fx("KrateDemoHost_WindowOpsNeedEditor");
    fx.loadFixture();

    for (const WindowCall& call : windowCalls())
        checkEditorUnavailable(fx, call);

    // None created an editor: no window exists, none was closed, and every method still answers editor_unavailable.
    CHECK(HostTestAccess::editorHwnd(fx.app()) == nullptr);
    CHECK(fx.notifications("editor.closed").empty());
    for (const WindowCall& call : windowCalls())
        checkEditorUnavailable(fx, call);
}

} // namespace Krate::DemoHost::Test
