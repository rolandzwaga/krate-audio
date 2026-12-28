// Krate Demo host tests: the protocol codec and the protocol major (specs/krate-demo-phase5 tasks.md T022, plan §3.4,
// §3.5, §7.1 rows SC-024 and "smoke"; FR-080, FR-082, SC-024, PD3, PD14).
//
// Two cases read the host's output lines through the message log the frozen test support writes
// (host_test_support.h: InMemoryTransport appends every line to <dir>/<case>-<pid>-<n>.jsonl as
// {"dir": "out"|"in", "line": ...} when KRATE_DEMO_HOST_MESSAGE_DIR is set). HostSessionFixture exposes no transport
// accessor, so the log is the route to a raw reply. When the variable is already set (the native lane's SC-026 run),
// the case reads its own files there and leaves them for the lane; otherwise it points the variable at a temp dir of
// its own for the case and restores it (and removes the dir) at the end.

#include "host_test_support.h"
#include "protocol.h"
#include "scoped_settings_dir.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace Krate::DemoHost::Test {
using Krate::DemoFixture::Test::requireValue;

namespace {

using nlohmann::json;

constexpr const char* kMessageDirEnv = "KRATE_DEMO_HOST_MESSAGE_DIR";

// ------------------------------------------------------------------------------
// The message log of one case
// ------------------------------------------------------------------------------

class MessageLogScope {
public:
    explicit MessageLogScope(std::string caseName)
        : caseName_(std::move(caseName)), previous_(Krate::TestSupport::readEnv(kMessageDirEnv))
    {
        if (previous_.has_value() && !previous_->empty()) {
            dir_ = std::filesystem::path(*previous_);
            ownDir_ = false;
            return;
        }
        dir_ = std::filesystem::temp_directory_path() /
               ("krate-demo-host-msglog-" + std::to_string(GetCurrentProcessId()) + "-" + caseName_);
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
        std::filesystem::create_directories(dir_);
        ownDir_ = true;
        Krate::TestSupport::writeEnv(kMessageDirEnv, dir_.string());
    }

    ~MessageLogScope()
    {
        if (!ownDir_)
            return;
        Krate::TestSupport::writeEnv(kMessageDirEnv, previous_);
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    MessageLogScope(const MessageLogScope&) = delete;
    MessageLogScope& operator=(const MessageLogScope&) = delete;

    [[nodiscard]] const std::string& caseName() const noexcept { return caseName_; }

    // Every logged line of this case, in file order then line order: {"dir": ..., "line": <parsed JSON>}. Read after
    // the HostSessionFixture is destroyed, so every file is closed.
    [[nodiscard]] std::vector<std::pair<std::string, json>> read() const
    {
        std::vector<std::filesystem::path> files;
        const std::string prefix = caseName_ + "-" + std::to_string(GetCurrentProcessId()) + "-";
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir_, ec)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".jsonl")
                continue;
            // In the lane's shared directory only this case's files; in the case's own directory every file.
            if (!ownDir_ && !entry.path().filename().string().starts_with(prefix))
                continue;
            files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());

        std::vector<std::pair<std::string, json>> lines;
        for (const auto& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::string text;
            while (std::getline(in, text)) {
                if (text.empty() || text == "\r")
                    continue;
                const json record = json::parse(text, nullptr, false);
                if (record.is_discarded() || !record.contains("dir") || !record.contains("line") ||
                    !record["line"].is_string()) {
                    FAIL_CHECK("message log record is not {dir, line}: " << text);
                    continue;
                }
                const json message = json::parse(record["line"].get<std::string>(), nullptr, false);
                if (message.is_discarded()) {
                    FAIL_CHECK("message log line is not JSON: " << record["line"].get<std::string>());
                    continue;
                }
                lines.emplace_back(record["dir"].get<std::string>(), message);
            }
        }
        return lines;
    }

private:
    std::string caseName_;
    std::optional<std::string> previous_;
    std::filesystem::path dir_;
    bool ownDir_ = false;
};

// ------------------------------------------------------------------------------
// Key-set and JSON-type comparison against the valid contract fixtures (plan §7.1 "smoke")
// ------------------------------------------------------------------------------

[[nodiscard]] std::string typeCategory(const json& value)
{
    if (value.is_number())
        return "number"; // integer, unsigned and float are one JSON type
    return value.type_name();
}

[[nodiscard]] bool sameKeysAndTypes(const json& a, const json& b)
{
    if (!a.is_object() || !b.is_object())
        return false;
    std::map<std::string, std::string> keysA;
    std::map<std::string, std::string> keysB;
    for (const auto& [key, value] : a.items())
        if (key != "$target")
            keysA[key] = typeCategory(value);
    for (const auto& [key, value] : b.items())
        if (key != "$target")
            keysB[key] = typeCategory(value);
    return keysA == keysB;
}

// The envelope's key set and types, and one level into its payload (result / params / error).
[[nodiscard]] bool shapeMatches(const json& message, const json& fixture)
{
    constexpr std::array<const char*, 3> kPayloads{"result", "params", "error"};
    return sameKeysAndTypes(message, fixture) && std::ranges::all_of(kPayloads, [&](const char* payload) {
               return !message.contains(payload) || !message.at(payload).is_object() ||
                      sameKeysAndTypes(message.at(payload), fixture.at(payload));
           });
}

// The valid fixtures of one kind directory (`host-ping`, `error`, ...) whose $target is `target`.
[[nodiscard]] std::vector<json> loadValidFixtures(const std::string& kindDir, const std::string& target)
{
    const std::filesystem::path dir = std::filesystem::path(KRATE_DEMO_REPO_ROOT) / "apps" / "krate-demo" /
                                      "contracts" / "host-protocol" / "fixtures" / "valid" / kindDir;
    std::vector<json> fixtures;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json")
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const json fixture = json::parse(in, nullptr, false);
        if (fixture.is_discarded() || !fixture.is_object())
            continue;
        if (fixture.value("$target", std::string{}) == target)
            fixtures.push_back(fixture);
    }
    return fixtures;
}

[[nodiscard]] std::string kindDirOf(std::string method)
{
    std::replace(method.begin(), method.end(), '.', '-');
    return method;
}

[[nodiscard]] std::size_t countNewlines(std::string_view s)
{
    return static_cast<std::size_t>(std::count(s.begin(), s.end(), '\n'));
}

// The body of an emitted line: everything before its one '\n', parsed.
[[nodiscard]] json parseEmitted(const std::string& line)
{
    REQUIRE(!line.empty());
    return json::parse(line.substr(0, line.size() - 1), nullptr, false);
}

} // namespace

// ------------------------------------------------------------------------------
// KrateDemoHost_ProtocolLineCodec (tasks.md correction 6; green from T051)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_ProtocolLineCodec", "[krate-demo][host][protocol]")
{
    SECTION("a valid request line parses to a Request")
    {
        const auto parsed = parseRequestLine(
            R"({"jsonrpc":"2.0","protocol":1,"id":7,"method":"param.set","params":{"id":0,"value":0.5}})");
        REQUIRE(std::holds_alternative<Request>(parsed));
        const Request& request = std::get<Request>(parsed);
        CHECK(request.id == json(7));
        CHECK(request.method == "param.set");
        CHECK(request.params == json::parse(R"({"id":0,"value":0.5})"));
    }

    SECTION("a client notification (no id) is a Request with a null id")
    {
        const auto parsed = parseRequestLine(R"({"jsonrpc":"2.0","protocol":1,"method":"host.ping","params":{}})");
        REQUIRE(std::holds_alternative<Request>(parsed));
        CHECK(std::get<Request>(parsed).id.is_null());
        CHECK(std::get<Request>(parsed).method == "host.ping");
    }

    SECTION("a trailing carriage return is dropped")
    {
        const auto parsed =
            parseRequestLine("{\"jsonrpc\":\"2.0\",\"protocol\":1,\"id\":3,\"method\":\"host.ping\",\"params\":{}}\r");
        REQUIRE(std::holds_alternative<Request>(parsed));
        CHECK(std::get<Request>(parsed).id == json(3));
        CHECK(std::get<Request>(parsed).method == "host.ping");
    }

    SECTION("envelope errors are -32600")
    {
        const std::array<std::string_view, 3> lines = {
            R"({"protocol":1,"id":1,"method":"host.ping","params":{}})",                    // no jsonrpc
            R"({"jsonrpc":"1.0","protocol":1,"id":1,"method":"host.ping","params":{}})",    // jsonrpc 1.0
            R"({"jsonrpc":"2.0","protocol":1,"id":{"a":1},"method":"host.ping","params":{}})", // id of type object
        };
        for (const auto line : lines) {
            INFO(line);
            const auto parsed = parseRequestLine(line);
            REQUIRE(std::holds_alternative<RpcError>(parsed));
            CHECK(std::get<RpcError>(parsed).code == -32600);
        }
    }

    SECTION("a line that is not JSON is -32700")
    {
        const auto parsed = parseRequestLine("this is not json {");
        REQUIRE(std::holds_alternative<RpcError>(parsed));
        CHECK(std::get<RpcError>(parsed).code == -32700);
    }

    SECTION("another protocol major is -32001 with data.expected and data.got")
    {
        const auto parsed =
            parseRequestLine(R"({"jsonrpc":"2.0","protocol":2,"id":5,"method":"host.ping","params":{}})");
        REQUIRE(std::holds_alternative<RpcError>(parsed));
        const RpcError& error = std::get<RpcError>(parsed);
        CHECK(error.code == -32001);
        REQUIRE(error.data.is_object());
        CHECK(error.data.value("name", std::string{}) == "protocol_version_mismatch");
        CHECK(error.data.value("path", std::string{}) == "/protocol");
        REQUIRE(error.data.contains("expected"));
        REQUIRE(error.data.contains("got"));
        CHECK(error.data["expected"] == json(1));
        CHECK(error.data["got"] == json(2));
    }

    SECTION("responseLine holds jsonrpc 2.0 and protocol 1 and ends in exactly one newline")
    {
        const std::string line = responseLine(json(7), json::parse(R"({"id":0,"value":0.5})"));
        REQUIRE(!line.empty());
        CHECK(line.back() == '\n');
        CHECK(countNewlines(line) == 1);
        const json body = parseEmitted(line);
        REQUIRE(body.is_object());
        CHECK(body.value("jsonrpc", std::string{}) == "2.0");
        CHECK(body.value("protocol", 0) == 1);
        CHECK(body["id"] == json(7));
        CHECK(body["result"] == json::parse(R"({"id":0,"value":0.5})"));
        CHECK_FALSE(body.contains("error"));
    }

    SECTION("errorLine holds jsonrpc 2.0 and protocol 1 and ends in exactly one newline")
    {
        const RpcError error{.code = -32008, .message = "value 1.5 is outside [0, 1]",
                             .data = json::parse(R"({"name":"value_out_of_range","path":"/params/value"})")};
        const std::string line = errorLine(json(8), error);
        REQUIRE(!line.empty());
        CHECK(line.back() == '\n');
        CHECK(countNewlines(line) == 1);
        const json body = parseEmitted(line);
        REQUIRE(body.is_object());
        CHECK(body.value("jsonrpc", std::string{}) == "2.0");
        CHECK(body.value("protocol", 0) == 1);
        CHECK(body["id"] == json(8));
        REQUIRE(body.contains("error"));
        CHECK(body["error"].value("code", 0) == -32008);
        CHECK(body["error"].value("message", std::string{}) == "value 1.5 is outside [0, 1]");
        CHECK(body["error"]["data"] == error.data);
        CHECK_FALSE(body.contains("result"));
    }

    SECTION("notificationLine holds jsonrpc 2.0 and protocol 1, no id, and ends in exactly one newline")
    {
        const std::string line = notificationLine("host.exiting", json::parse(R"({"reason":"shutdown"})"));
        REQUIRE(!line.empty());
        CHECK(line.back() == '\n');
        CHECK(countNewlines(line) == 1);
        const json body = parseEmitted(line);
        REQUIRE(body.is_object());
        CHECK(body.value("jsonrpc", std::string{}) == "2.0");
        CHECK(body.value("protocol", 0) == 1);
        CHECK(body.value("method", std::string{}) == "host.exiting");
        CHECK(body["params"] == json::parse(R"({"reason":"shutdown"})"));
        CHECK_FALSE(body.contains("id"));
    }

    SECTION("the two presentation errors have codes -32021 and -32022 (specs/krate-demo-phase12 FR-010)")
    {
        CHECK(codeOf(HostErrorName::PresentationNotSupported) == -32021);
        CHECK(nameOf(HostErrorName::PresentationNotSupported) == "presentation_not_supported");
        CHECK(codeOf(HostErrorName::PresentationTransportFailed) == -32022);
        CHECK(nameOf(HostErrorName::PresentationTransportFailed) == "presentation_transport_failed");

        const RpcError wire = toRpcError(HostError{.name = HostErrorName::PresentationNotSupported,
                                                   .message = "the plugin has no presentation interface",
                                                   .path = "/method"});
        CHECK(wire.code == -32021);
        CHECK(wire.data == json::parse(R"({"name":"presentation_not_supported","path":"/method"})"));
    }

    SECTION("methodTable holds the 26 methods of PD3 in order, then the 8 presentation methods, with their threads")
    {
        // plan PD3 (the order) and §3.4 (IPC-thread methods: the five, plus the first step of the three
        // continuations, protocol.h MethodSpec::thread; "UI-thread methods: every other").
        // Then the eight of specs/krate-demo-phase12 plan §3.4, in its order (FR-009).
        constexpr std::size_t kFirstPresentationRow = 26;
        const std::array<std::string_view, 34> expected = {
            "host.capabilities", "host.ping",      "plugin.load",     "plugin.unload",
            "plugin.listParameters", "process.configure", "process.start", "process.stop",
            "process.stats",     "param.set",      "param.get",       "schedule.upload",
            "schedule.clear",    "transport.panic", "preset.load",    "state.capture",
            "state.apply",       "state.reset",    "editor.open",     "editor.close",
            "window.focus",      "window.setContentScale", "window.setSize", "window.info",
            "window.setTheme",   "host.shutdown",
            "presentation.getSchema", "presentation.getState", "presentation.getCapabilities",
            "presentation.performAction", "presentation.setState", "presentation.clearAllHighlights",
            "presentation.resetState", "presentation.waitForOperation",
        };
        const std::set<std::string_view> ipcMethods = {
            "host.capabilities", "host.ping",     "process.stats", "schedule.upload",
            "schedule.clear",    "process.start", "process.stop",  "transport.panic",
        };

        const auto table = methodTable();
        REQUIRE(table.size() == expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            INFO("index " << i << ", expected " << expected[i]);
            CHECK(table[i].name == expected[i]);
            const On want = ipcMethods.contains(expected[i]) ? On::Ipc : On::Ui;
            CHECK(table[i].thread == want);
            if (i >= kFirstPresentationRow)
                CHECK(table[i].needsPlugin);
        }
    }
}

// ------------------------------------------------------------------------------
// KrateDemoHost_RefusesOtherProtocolMajor (SC-024; green from G6)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_RefusesOtherProtocolMajor", "[krate-demo][host][protocol]")
{
    MessageLogScope log{"KrateDemoHost_RefusesOtherProtocolMajor"};
    {
        HostSessionFixture fixture{log.caseName()};
        // An integer id (common.schema.json requestId), far above the fixture's own ids, so its echo validates (SC-026).
        fixture.sendRawLine(R"({"jsonrpc":"2.0","protocol":2,"id":9002,"method":"host.ping","params":{}})");

        // The host keeps running (FR-082): the next valid host.ping succeeds.
        const HostReply ping = fixture.request("host.ping");
        const auto& pingResult = requireValue(ping.result);
        CHECK_FALSE(ping.error.has_value());
        CHECK(pingResult.contains("nowNs"));
    }

    // The protocol-2 request's answer, read from the message log once the session has ended.
    std::vector<json> answers;
    for (const auto& [dir, message] : log.read()) {
        if (dir == "out" && message.is_object() && message.contains("id") && message["id"] == json(9002))
            answers.push_back(message);
    }
    REQUIRE(answers.size() == 1);
    const json& answer = answers.front();
    CHECK(answer.value("jsonrpc", std::string{}) == "2.0");
    CHECK(answer.value("protocol", 0) == 1);
    CHECK_FALSE(answer.contains("result"));
    REQUIRE(answer.contains("error"));
    const json& error = answer["error"];
    CHECK(error.value("code", 0) == -32001);
    REQUIRE(error.contains("data"));
    CHECK(error["data"].value("name", std::string{}) == "protocol_version_mismatch");
    CHECK(error["data"].value("expected", 0) == 1);
    CHECK(error["data"].value("got", 0) == 2);
}

// ------------------------------------------------------------------------------
// KrateDemoHost_MessagesMatchContractFixtures (smoke, not SC-026 evidence; green from G6)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_MessagesMatchContractFixtures", "[krate-demo][host][protocol]")
{
    MessageLogScope log{"KrateDemoHost_MessagesMatchContractFixtures"};
    {
        HostSessionFixture fixture{log.caseName()};
        // A gate-like session over the fixture plugin: responses of IPC and UI methods, and errors.
        CHECK(fixture.request("host.capabilities").result.has_value());
        CHECK(fixture.request("host.ping").result.has_value());
        (void)fixture.loadFixture();
        CHECK(fixture.request("plugin.listParameters").result.has_value());
        CHECK(fixture.request("param.get", json{{"id", 0}}).result.has_value());
        CHECK(fixture.request("param.set", json{{"id", 0}, {"value", 0.5}}).result.has_value());
        CHECK(fixture.request("param.get", json{{"id", 99}}).error.has_value()); // unknown_parameter
        CHECK(fixture.request("process.configure").result.has_value());
        CHECK(fixture.request("process.stats").result.has_value());
        CHECK(fixture.request("state.capture").result.has_value());
        CHECK(fixture.request("transport.panic").result.has_value());
        CHECK(fixture.request("schedule.clear").result.has_value());
        CHECK(fixture.request("host.noSuchMethod").error.has_value()); // -32601
    } // the fixture's teardown sends host.shutdown (its response and host.exiting are in the log too)

    const auto lines = log.read();
    REQUIRE(!lines.empty());

    // The method of every request the case sent, by id.
    std::map<std::string, std::string> methodById;
    for (const auto& [dir, message] : lines) {
        if (dir == "in" && message.is_object() && message.contains("id") && message.contains("method") &&
            message["method"].is_string())
            methodById[message["id"].dump()] = message["method"].get<std::string>();
    }

    std::map<std::pair<std::string, std::string>, std::vector<json>> fixturesByKind;
    std::size_t notificationsChecked = 0;
    std::size_t responsesChecked = 0;
    std::size_t errorsChecked = 0;
    for (const auto& [dir, message] : lines) {
        if (dir != "out")
            continue;
        REQUIRE(message.is_object());
        std::string kindDir;
        std::string target;
        if (message.contains("error")) {
            kindDir = "error";
            target = "error";
            ++errorsChecked;
        } else if (message.contains("result")) {
            const auto it = methodById.find(message.value("id", json()).dump());
            if (it == methodById.end()) {
                FAIL_CHECK("a response whose id the case never sent: " << message.dump());
                continue;
            }
            kindDir = kindDirOf(it->second);
            target = "response";
            ++responsesChecked;
        } else if (message.contains("method") && message["method"].is_string() && !message.contains("id")) {
            kindDir = kindDirOf(message["method"].get<std::string>());
            target = "notification";
            ++notificationsChecked;
        } else {
            FAIL_CHECK("an output line that is no response, error or notification: " << message.dump());
            continue;
        }

        auto& fixtures = fixturesByKind[{kindDir, target}];
        if (fixtures.empty())
            fixtures = loadValidFixtures(kindDir, target);
        const json& emitted = message;
        INFO("kind " << kindDir << " (" << target << "): " << emitted.dump());
        REQUIRE(!fixtures.empty());
        const bool matched = std::any_of(fixtures.begin(), fixtures.end(),
                                         [&emitted](const json& f) { return shapeMatches(emitted, f); });
        CHECK(matched);
    }
    CHECK(notificationsChecked > 0);
    CHECK(responsesChecked > 0);
    CHECK(errorsChecked > 0);
}

} // namespace Krate::DemoHost::Test
