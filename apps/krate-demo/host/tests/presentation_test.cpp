// Krate Demo host tests: discovery, the eight operations, events, no API (specs/krate-demo-phase12 tasks.md T012; plan
// §3.1, §3.2, §3.4, §7.2 rows 001, 002, 004, 005; spec SC-001, SC-002, SC-004, SC-005, FR-013). Red until G4 (T030 to
// T033 write the bridge, the methods, the wiring and the fixture's three new elements), by assertion.
//
// Every request goes through the host's protocol, as the orchestrator's does. The test double (T010) shows what the
// host asks the plugin for; each case that uses it REQUIREs its selfCheck, because a wrong double proves nothing. No
// case asserts on time: every guard is a safety limit against a hang.

#include "host_test_support.h"

#include "fixture_controller.h"
#include "fixture_test_optional.h"

#include "presentation/vst3/presentation_host_adapter.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::Test::requireValue;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HeadlessEditor;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::RedirectedSettings;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using Krate::DemoHost::Test::TestDoublePresentation;
using Krate::DemoHost::Test::TestDoublePresentationMode;
using nlohmann::json;

constexpr auto kGuard = std::chrono::seconds{30}; // a safety guard against a hang, never a time bar
constexpr int kWaitTimeoutMs = 20000;             // the wait's own limit, below the guard of its request

constexpr std::string_view kGetSchema = "presentation.getSchema";
constexpr std::string_view kGetState = "presentation.getState";
constexpr std::string_view kGetCapabilities = "presentation.getCapabilities";
constexpr std::string_view kPerformAction = "presentation.performAction";
constexpr std::string_view kSetState = "presentation.setState";
constexpr std::string_view kClearAllHighlights = "presentation.clearAllHighlights";
constexpr std::string_view kResetState = "presentation.resetState";
constexpr std::string_view kWaitForOperation = "presentation.waitForOperation";

// FR-009's table, in the order of plan §3.4.
struct PresentationMethod {
    std::string_view method;
    std::string_view operation; // the contract operation the host invokes for it
    bool needsEditor;
};
constexpr std::array<PresentationMethod, 8> kMethods{{
    {.method = kGetSchema, .operation = "get_presentation_schema", .needsEditor = false},
    {.method = kGetState, .operation = "get_presentation_state", .needsEditor = true},
    {.method = kGetCapabilities, .operation = "get_presentation_capabilities", .needsEditor = false},
    {.method = kPerformAction, .operation = "perform_presentation_action", .needsEditor = true},
    {.method = kSetState, .operation = "set_presentation_state", .needsEditor = true},
    {.method = kClearAllHighlights, .operation = "clear_all_highlights", .needsEditor = true},
    {.method = kResetState, .operation = "reset_presentation_state", .needsEditor = true},
    {.method = kWaitForOperation, .operation = "get_operation_status", .needsEditor = false},
}};

constexpr std::string_view kSchemaOperation = "get_presentation_schema";

// The fixture's elements these cases use (plan §3.15), and an identifier of a valid form that it does not have.
constexpr const char* kControlsTab = "main.controls_tab";
constexpr const char* kAboutTab = "main.about_tab";
constexpr const char* kGainControl = "controls.gain_control";
constexpr const char* kMissingElement = "controls.missing_control";

// ------------------------------------------------------------------------------
// Session helpers
// ------------------------------------------------------------------------------

bool waitUntil(const std::function<bool()>& predicate)
{
    const auto deadline = std::chrono::steady_clock::now() + kGuard;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return predicate();
}

// Runs `fn` on the session's UI thread and waits for it.
void runOnUi(HostSessionFixture& fx, std::function<void()> fn)
{
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    HostTestAccess::postToUi(fx.app(), [fn = std::move(fn), done] {
        fn();
        done->set_value();
    });
    REQUIRE(finished.wait_for(kGuard) == std::future_status::ready);
}

json selectRequest(const char* tab)
{
    return json{{"elementId", tab}, {"action", "select"}};
}

json selectedChange(const char* tab)
{
    json changes = json::array();
    changes.push_back(json{{"elementId", tab}, {"property", "selected"}, {"value", true}});
    return json{{"changes", std::move(changes)}};
}

// Well-formed params of every method. The wait names operation 1, the first one a plugin instance gives out.
json validParams(std::string_view method)
{
    if (method == kWaitForOperation)
        return json{{"operationId", 1}, {"timeoutMs", kWaitTimeoutMs}};
    json request = json::object();
    if (method == kPerformAction)
        request = selectRequest(kAboutTab);
    else if (method == kSetState)
        request = selectedChange(kControlsTab);
    return json{{"request", std::move(request)}};
}

// The contract document of a method that carries one: result.response.
json responseOf(HostSessionFixture& fx, std::string_view method, json request)
{
    const json result = fx.call(method, json{{"request", std::move(request)}});
    INFO(method << " answered " << result.dump());
    REQUIRE(result.contains("response"));
    return result.at("response");
}

// The code of a contract document that is or carries an error, else empty.
std::string contractErrorCode(const json& document)
{
    if (!document.contains("error"))
        return {};
    return document.at("error").value("code", std::string{});
}

// The name of the host error a request was refused with, empty when it was answered with a result.
std::string hostErrorName(HostSessionFixture& fx, std::string_view method, json params)
{
    const HostReply reply = fx.request(method, std::move(params));
    if (!reply.error.has_value())
        return {};
    return reply.error->value("data", json::object()).value("name", std::string{});
}

// The identifier of an operation the plugin took on.
std::int64_t startedOperation(const json& response)
{
    INFO("response " << response.dump());
    CHECK(contractErrorCode(response).empty());
    CHECK(response.value("status", std::string{"failed"}) != "failed");
    const std::int64_t id = response.value("operationId", std::int64_t{0});
    REQUIRE(id >= 1);
    return id;
}

// Waits for the operation through the eighth method and returns its record.
json endedRecord(HostSessionFixture& fx, std::int64_t operationId)
{
    const json result = fx.call(kWaitForOperation, json{{"operationId", operationId}, {"timeoutMs", kWaitTimeoutMs}});
    INFO("wait for " << operationId << " answered " << result.dump());
    CHECK(result.value("outcome", std::string{}) == "ended");
    REQUIRE(result.contains("record"));
    return result.at("record");
}

// The operation ends `completed`, and its record names it.
void checkCompletes(HostSessionFixture& fx, const json& response, std::string_view operation)
{
    const std::int64_t id = startedOperation(response);
    const json record = endedRecord(fx, id);
    INFO("record " << record.dump());
    CHECK(record.value("operationId", std::int64_t{0}) == id);
    CHECK(record.value("operation", std::string{}) == operation);
    CHECK(record.value("status", std::string{}) == "completed");
}

json viewState(HostSessionFixture& fx)
{
    const json response = responseOf(fx, kGetState, json::object());
    INFO("state " << response.dump());
    REQUIRE(response.contains("state"));
    return response.at("state");
}

std::string selectedTab(const json& state)
{
    return state.value("selectedTab", std::string{});
}

bool isHighlighted(const json& state, const char* element)
{
    return state.at("elements").at(element).contains("highlighted");
}

// What the fixture core itself answers to a request, asked past the host.
json pluginAnswer(HostSessionFixture& fx, std::string_view operation, const json& request)
{
    Krate::DemoFixture::FixtureController* controller = fx.newestController();
    REQUIRE(controller != nullptr);
    std::optional<std::string> document;
    runOnUi(fx, [&] {
        Krate::Plugins::Presentation::PresentationHostAdapter adapter(controller);
        document = adapter.invokeRaw(operation, request.dump()).response;
    });
    return json::parse(requireValue(document));
}

// ------------------------------------------------------------------------------
// The double's documents
// ------------------------------------------------------------------------------

json apiVersion()
{
    return json{{"major", 1}, {"minor", 0}};
}

std::string schemaDocument(int revision)
{
    json elements = json::array();
    elements.push_back(json{{"id", "main.first_tab"},
                            {"type", "tab"},
                            {"label", "First"},
                            {"actions", json::array({"select"})},
                            {"default", json{{"selected", true}}}});
    return json{{"apiVersion", apiVersion()},
                {"pluginId", "test_double"},
                {"schemaRevision", revision},
                {"schemaGeneration", 1},
                {"elements", std::move(elements)},
                {"actionTypes", json::array({"select"})},
                {"capabilities", json::array({"tab_selection"})},
                {"highlightStyles", json::array()}}
        .dump();
}

std::string schemaChangedEvent(int revision)
{
    return json{{"type", "schema_changed"}, {"sequence", 1}, {"schemaRevision", revision}, {"schemaGeneration", 1}}
        .dump();
}

TestDoubleHandle& loadScriptedDouble(HostSessionFixture& fx,
                                     TestDoublePresentationMode mode = TestDoublePresentationMode::Scripted)
{
    TestDoubleOptions options;
    options.presentation = mode;
    TestDoubleHandle& handle = fx.loadDouble(options);
    INFO("the double's errors: " << json(handle.presentation().errors()).dump());
    REQUIRE(handle.presentation().selfCheck());
    return handle;
}

// ------------------------------------------------------------------------------
// presentation.events
// ------------------------------------------------------------------------------

struct ReceivedEvents {
    std::vector<std::int64_t> sequences; // in the order of arrival
    std::vector<std::int64_t> dropped;   // the `dropped` member of each notification that has one
    std::size_t largestBatch = 0;

    [[nodiscard]] std::int64_t droppedTotal() const
    {
        std::int64_t total = 0;
        for (const std::int64_t count : dropped)
            total += count;
        return total;
    }
};

ReceivedEvents receivedEvents(const HostSessionFixture& fx)
{
    ReceivedEvents out;
    for (const json& params : fx.notifications("presentation.events")) {
        const json& events = params.at("events");
        out.largestBatch = std::max(out.largestBatch, events.size());
        for (const json& event : events)
            out.sequences.push_back(event.at("sequence").get<std::int64_t>());
        if (params.contains("dropped"))
            out.dropped.push_back(params.at("dropped").get<std::int64_t>());
    }
    return out;
}

// Every sequence number is its predecessor plus one: complete and in order.
bool isConsecutive(const std::vector<std::int64_t>& sequences)
{
    return std::adjacent_find(sequences.begin(), sequences.end(),
                              [](std::int64_t a, std::int64_t b) { return b != a + 1; }) == sequences.end();
}

// ------------------------------------------------------------------------------
// The scanner of SC-002 (FR-013)
// ------------------------------------------------------------------------------

constexpr std::array<std::string_view, 6> kFrameworkNames{"HWND", "VSTGUI", "Steinberg", "CView", "CControl", "CFrame"};
constexpr std::size_t kShortestBareAddress = 8;

bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

bool isHexLetter(char c)
{
    return (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool isWordCharacter(char c)
{
    return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// SC-002: `0x` followed by hexadecimal digits, or a whole word of 8 or more hexadecimal digits, at least one a letter.
void appendAddresses(std::string_view text, std::vector<std::string>& found)
{
    constexpr std::string_view kPrefix = "0x";
    for (std::size_t at = text.find(kPrefix); at != std::string_view::npos; at = text.find(kPrefix, at + 1)) {
        const std::size_t digit = at + kPrefix.size();
        if (digit < text.size() && (isDigit(text[digit]) || isHexLetter(text[digit])))
            found.emplace_back(text.substr(at));
    }
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = at;
        while (end < text.size() && isWordCharacter(text[end]))
            ++end;
        const std::string_view word = text.substr(at, end - at);
        const bool allHex = std::all_of(word.begin(), word.end(), [](char c) { return isDigit(c) || isHexLetter(c); });
        if (word.size() >= kShortestBareAddress && allHex && std::any_of(word.begin(), word.end(), isHexLetter))
            found.emplace_back(word);
        at = end + 1;
    }
}

void appendAddressesOfTexts(const json& value, std::vector<std::string>& found)
{
    if (value.is_string()) {
        appendAddresses(value.get_ref<const std::string&>(), found);
        return;
    }
    if (value.is_object() || value.is_array())
        for (const json& member : value)
            appendAddressesOfTexts(member, found);
}

// Everything in one message that FR-013 forbids: framework names anywhere, addresses in its text members.
std::vector<std::string> findingsIn(const json& message)
{
    std::vector<std::string> found;
    const std::string text = message.dump();
    for (const std::string_view name : kFrameworkNames)
        if (text.find(name) != std::string::npos)
            found.emplace_back(name);
    appendAddressesOfTexts(message, found);
    return found;
}

// Sends requests and keeps what this phase added: request, response and error of the presentation methods, and every
// presentation.events. An older message goes through unrecorded (SC-002: those rightly carry a SHA-256).
class SemanticCapture {
public:
    explicit SemanticCapture(HostSessionFixture& fx) : fx_(&fx) {}

    HostReply send(std::string_view method, const json& params)
    {
        HostReply reply = fx_->request(method, params);
        if (!method.starts_with("presentation."))
            return reply;
        methods_.emplace(method);
        messages_.push_back(json{{"method", std::string(method)}, {"params", params}});
        if (reply.result.has_value()) {
            messages_.push_back(*reply.result);
            ++results_;
        }
        if (reply.error.has_value()) {
            messages_.push_back(*reply.error);
            ++errors_;
        }
        return reply;
    }

    void sendAllEight()
    {
        for (const PresentationMethod& row : kMethods)
            (void)send(row.method, validParams(row.method));
    }

    // Once, at the end: the session keeps every notification.
    void takeEvents()
    {
        for (json& params : fx_->notifications("presentation.events")) {
            messages_.push_back(std::move(params));
            ++eventMessages_;
        }
    }

    [[nodiscard]] const std::vector<json>& messages() const { return messages_; }
    [[nodiscard]] std::size_t methodCount() const { return methods_.size(); }
    [[nodiscard]] std::size_t results() const { return results_; }
    [[nodiscard]] std::size_t errors() const { return errors_; }
    [[nodiscard]] std::size_t eventMessages() const { return eventMessages_; }

private:
    HostSessionFixture* fx_;
    std::vector<json> messages_;
    std::set<std::string> methods_;
    std::size_t results_ = 0;
    std::size_t errors_ = 0;
    std::size_t eventMessages_ = 0;
};

} // namespace

// ==============================================================================
// SC-001: discover and cache (FR-001 to FR-003)
// ==============================================================================

TEST_CASE("KrateDemoHost_PresentationDiscoversSchema", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationDiscoversSchema");
    fx.loadFixture();

    const json schema = responseOf(fx, kGetSchema, json::object());
    REQUIRE(schema.contains("elements"));
    std::vector<std::string> ids;
    for (const json& element : schema.at("elements"))
        ids.push_back(element.value("id", std::string{}));
    std::sort(ids.begin(), ids.end());

    // Phase 3's five, the three of plan §3.15 and the section of specs/krate-demo-phase17 FR-056, sorted.
    const std::vector<std::string> expected{"about.notes_region",    "about.scroll_area",
                                            "controls.gain_control", "controls.gain_control.tooltip",
                                            "controls.mode_popup",   "controls.tone_panel",
                                            "main.about_tab",        "main.controls_tab",
                                            "main.header_section"};
    CHECK(ids == expected);

    // No editor was open: an operation that needs one is refused for exactly that.
    CHECK(contractErrorCode(responseOf(fx, kGetState, json::object())) == "editor_unavailable");
}

TEST_CASE("KrateDemoHost_PresentationSchemaCache", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationSchemaCache");
    TestDoubleHandle& handle = loadScriptedDouble(fx);
    TestDoublePresentation& plugin = handle.presentation();
    plugin.setAnswer(std::string(kSchemaOperation), schemaDocument(1));
    REQUIRE(plugin.selfCheck());

    // The calls into the plugin that one getSchema makes; its answer goes to `answer`.
    json answer;
    const auto callsOfOneGetSchema = [&fx, &answer](const TestDoublePresentation& asked) {
        const std::size_t before = asked.calls().size();
        const std::size_t schemaBefore = asked.callCount(kSchemaOperation);
        answer = responseOf(fx, kGetSchema, json::object());
        const std::size_t schemaCalls = asked.callCount(kSchemaOperation) - schemaBefore;
        CHECK(asked.calls().size() - before == schemaCalls); // and no other operation
        return schemaCalls;
    };

    (void)callsOfOneGetSchema(plugin);
    CHECK(plugin.callCount(kSchemaOperation) == 1U);
    CHECK(answer == json::parse(schemaDocument(1)));

    // The second call: 0 further calls into the plugin, the same document.
    CHECK(callsOfOneGetSchema(plugin) == 0U);
    CHECK(answer == json::parse(schemaDocument(1)));

    // After schema_changed: exactly 1, and the new document; then the cache holds again.
    plugin.setAnswer(std::string(kSchemaOperation), schemaDocument(2));
    runOnUi(fx, [&plugin] { plugin.sendEvent(schemaChangedEvent(2)); });
    CHECK(callsOfOneGetSchema(plugin) == 1U);
    CHECK(answer == json::parse(schemaDocument(2)));
    CHECK(callsOfOneGetSchema(plugin) == 0U);

    // After state.reset: another instance, which records into the same handle.
    fx.call("state.reset");
    CHECK(callsOfOneGetSchema(plugin) == 1U);
    CHECK(callsOfOneGetSchema(plugin) == 0U);

    // After unload and load: the new plugin is asked, the old one is not.
    fx.call("plugin.unload");
    const std::size_t oldCalls = plugin.calls().size();
    TestDoublePresentation& reloaded = loadScriptedDouble(fx).presentation();
    reloaded.setAnswer(std::string(kSchemaOperation), schemaDocument(3));
    CHECK(callsOfOneGetSchema(reloaded) == 1U);
    CHECK(answer == json::parse(schemaDocument(3)));
    CHECK(callsOfOneGetSchema(reloaded) == 0U);
    CHECK(plugin.calls().size() == oldCalls);

    CHECK(plugin.selfCheck());
    CHECK(reloaded.selfCheck());
}

// specs/krate-demo-phase23 FR-008: the double's own answers name the default style and the two measuring styles.
TEST_CASE("KrateDemoHost_PresentationDoubleStyles", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationDoubleStyles");
    (void)loadScriptedDouble(fx);

    const json expected = json::array({"demo_focus", "measure_dark", "measure_light"});
    CHECK(responseOf(fx, kGetSchema, json::object()).at("highlightStyles") == expected);
    const json capabilities = fx.call(kGetCapabilities, validParams(kGetCapabilities));
    REQUIRE(capabilities.contains("response"));
    CHECK(capabilities.at("response").at("highlightStyles") == expected);
}

// ==============================================================================
// SC-002: the eight operations (FR-009, FR-010, FR-013)
// ==============================================================================

TEST_CASE("KrateDemoHost_PresentationEightOperations", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("PresentationEightOperations");
    fx.loadFixture();
    const HeadlessEditor editor(fx, settings);

    // getCapabilities
    const json capabilities = fx.call(kGetCapabilities, validParams(kGetCapabilities));
    CHECK(capabilities.value("supported", false));
    REQUIRE(capabilities.contains("response"));
    CHECK(contractErrorCode(capabilities.at("response")).empty());

    // getSchema: of the same plugin
    const json schema = responseOf(fx, kGetSchema, json::object());
    CHECK(contractErrorCode(schema).empty());
    CHECK_FALSE(schema.value("pluginId", std::string{}).empty());
    CHECK(schema.value("pluginId", std::string{}) == capabilities.at("response").value("pluginId", std::string{}));

    // getState: the default view
    const json state = viewState(fx);
    CHECK(selectedTab(state) == kControlsTab);
    CHECK_FALSE(isHighlighted(state, kGainControl));

    // performAction, with the guards the schema gave; waitForOperation answers with each operation's record
    json select = selectRequest(kAboutTab);
    select["schemaRevision"] = schema.at("schemaRevision");
    select["schemaGeneration"] = schema.at("schemaGeneration");
    checkCompletes(fx, responseOf(fx, kPerformAction, select), "perform_presentation_action");
    CHECK(selectedTab(viewState(fx)) == kAboutTab);

    // setState
    checkCompletes(fx, responseOf(fx, kSetState, selectedChange(kControlsTab)), "set_presentation_state");
    CHECK(selectedTab(viewState(fx)) == kControlsTab);

    // clearAllHighlights, of a highlight that was shown
    checkCompletes(fx, responseOf(fx, kPerformAction, json{{"elementId", kGainControl}, {"action", "highlight"}}),
                   "perform_presentation_action");
    CHECK(isHighlighted(viewState(fx), kGainControl));
    checkCompletes(fx, responseOf(fx, kClearAllHighlights, json::object()), "clear_all_highlights");
    CHECK_FALSE(isHighlighted(viewState(fx), kGainControl));

    // resetState, from a view that is not the default one
    checkCompletes(fx, responseOf(fx, kPerformAction, selectRequest(kAboutTab)), "perform_presentation_action");
    CHECK(selectedTab(viewState(fx)) == kAboutTab);
    checkCompletes(fx, responseOf(fx, kResetState, json::object()), "reset_presentation_state");
    CHECK(selectedTab(viewState(fx)) == kControlsTab);
}

TEST_CASE("KrateDemoHost_PresentationNeedsEditor", "[krate-demo][host][presentation]")
{
    // Without an editor: the five that need one say so in the contract's own document, the other three answer.
    {
        HostSessionFixture fx("PresentationNeedsEditor");
        fx.loadFixture();

        std::int64_t refusedOperation = 0;
        for (const PresentationMethod& row : kMethods) {
            if (!row.needsEditor)
                continue;
            INFO(row.method);
            const json response = responseOf(fx, row.method, validParams(row.method).at("request"));
            CHECK(contractErrorCode(response) == "editor_unavailable");
            if (row.method == kPerformAction)
                refusedOperation = response.value("operationId", std::int64_t{0});
        }

        CHECK(fx.call(kGetCapabilities, validParams(kGetCapabilities)).value("supported", false));
        CHECK(contractErrorCode(responseOf(fx, kGetSchema, json::object())).empty());
        REQUIRE(refusedOperation >= 1);
        CHECK(endedRecord(fx, refusedOperation).value("status", std::string{}) == "failed");
    }

    // An unknown element: the fixture's own document, member for member.
    {
        const RedirectedSettings settings;
        HostSessionFixture fx("PresentationUnknownElement");
        fx.loadFixtureCore();
        const HeadlessEditor editor(fx, settings);

        const json query{{"elementIds", json::array({kMissingElement})}};
        const json queried = responseOf(fx, kGetState, query);
        CHECK(contractErrorCode(queried) == "unknown_element");
        CHECK(queried == pluginAnswer(fx, "get_presentation_state", query));

        // A refused operation has an identifier of its own; every other member is equal.
        const auto checkRefused = [&fx](std::string_view method, std::string_view operation, const json& request) {
            INFO(method);
            json answered = responseOf(fx, method, request);
            json own = pluginAnswer(fx, operation, request);
            CHECK(contractErrorCode(answered) == "unknown_element");
            CHECK(answered.value("operationId", std::int64_t{0}) >= 1);
            CHECK(answered.value("operationId", std::int64_t{0}) != own.value("operationId", std::int64_t{0}));
            answered.erase("operationId");
            own.erase("operationId");
            CHECK(answered == own);
        };
        checkRefused(kPerformAction, "perform_presentation_action", selectRequest(kMissingElement));
        checkRefused(kSetState, "set_presentation_state", selectedChange(kMissingElement));
    }

    // The same with a scripted document, its identifier and optional members included.
    {
        HostSessionFixture fx("PresentationUnchangedDocument");
        TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();
        const json document{{"apiVersion", apiVersion()},
                            {"operationId", 41},
                            {"status", "failed"},
                            {"error", json{{"code", "unknown_element"},
                                           {"message", "The double's own words."},
                                           {"elementId", kMissingElement},
                                           {"action", "select"},
                                           {"operationId", 41},
                                           {"reason", "scripted_reason"}}}};
        plugin.setAnswer("perform_presentation_action", document.dump());
        REQUIRE(plugin.selfCheck());
        CHECK(responseOf(fx, kPerformAction, selectRequest(kMissingElement)) == document);
        CHECK(plugin.selfCheck());
    }
}

TEST_CASE("KrateDemoHost_PresentationTextIsSemantic", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("PresentationTextIsSemantic");
    SemanticCapture capture(fx);

    // The fixture without an editor (contract errors), with malformed params, and with an editor.
    fx.loadFixture();
    capture.sendAllEight();
    for (const PresentationMethod& row : kMethods) {
        INFO(row.method << " without params");
        CHECK(capture.send(row.method, json::object()).error.has_value());
    }
    {
        const HeadlessEditor editor(fx, settings);
        capture.sendAllEight();
        CHECK(capture.send(kPerformAction, json{{"request", selectRequest(kMissingElement)}}).result.has_value());

        // An operation's events are sent before the answer to its wait (PD3), so there are some to scan.
        const HostReply started = capture.send(kPerformAction, json{{"request", selectRequest(kAboutTab)}});
        const json& result = requireValue(started.result);
        REQUIRE(result.contains("response"));
        const std::int64_t id = startedOperation(result.at("response"));
        const HostReply ended =
            capture.send(kWaitForOperation, json{{"operationId", id}, {"timeoutMs", kWaitTimeoutMs}});
        CHECK(requireValue(ended.result).value("outcome", std::string{}) == "ended");
    }

    // An older message, sent through the same capture: its SHA-256 would be a finding, and it is not scanned.
    const std::size_t messagesBefore = capture.messages().size();
    const HostReply older = capture.send("state.capture", json::object());
    const json& blobs = requireValue(older.result);
    const std::string sha256 = blobs.at("component").value("sha256", std::string{});
    CHECK(sha256.size() == 64U);
    CHECK_FALSE(findingsIn(json{{"sha256", sha256}}).empty());
    CHECK(capture.messages().size() == messagesBefore);

    // A plugin without the API, then one whose answer is no contract document and names what must not get out.
    fx.call("plugin.unload");
    fx.loadDouble(TestDoubleOptions{});
    capture.sendAllEight();
    fx.call("plugin.unload");
    TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();
    for (const PresentationMethod& row : kMethods)
        plugin.plantInvalidAnswer(std::string(row.operation),
                                  R"({"text":"CView 0x00007ff6a1b2c3d4 00007FF6A1B2C3D4"})");
    capture.sendAllEight();
    capture.takeEvents();

    // The capture is not empty of anything it must hold.
    CHECK(capture.methodCount() == kMethods.size());
    CHECK(capture.results() >= 2 * kMethods.size()); // the fixture, without and with an editor
    CHECK(capture.errors() >= 2 * kMethods.size());  // malformed params; the two doubles
    CHECK(capture.eventMessages() >= 1U);

    const std::vector<std::string> nothing;
    for (const json& message : capture.messages()) {
        INFO(message.dump());
        CHECK(findingsIn(message) == nothing);
    }

    // The scanner finds what it looks for, in a message of the capture and at any depth.
    REQUIRE_FALSE(capture.messages().empty());
    const auto findingsWith = [&capture](std::string_view text) {
        json message = capture.messages().front();
        message["planted"] = json::array({json{{"message", std::string(text)}}});
        return findingsIn(message).size();
    };
    CHECK(findingsWith("the view at 0x7ff6a1b2c3d4 is gone") == 1U);
    CHECK(findingsWith("the view at 00007FF6A1B2C3D4 is gone") == 1U);
    for (const std::string_view name : kFrameworkNames) {
        INFO(name);
        CHECK(findingsWith("a " + std::string(name) + " is gone") == 1U);
    }
    // Neither digits alone, nor a short word, nor a part of a longer word is an address.
    CHECK(findingsWith("12345678 facade1 operation_deadbeef 0xyz") == 0U);
}

// ==============================================================================
// SC-004: events (FR-007, FR-008)
// ==============================================================================

TEST_CASE("KrateDemoHost_PresentationEventBatches", "[krate-demo][host][presentation]")
{
    constexpr std::size_t kEvents = 5000;
    constexpr std::size_t kLargestBatch = 512;

    HostSessionFixture fx("PresentationEventBatches");
    TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();

    runOnUi(fx, [&plugin] { plugin.sendBurst(kEvents); });
    REQUIRE(waitUntil([&fx] { return receivedEvents(fx).sequences.size() >= kEvents; }));

    const ReceivedEvents received = receivedEvents(fx);
    CHECK(received.sequences.size() == kEvents);
    CHECK(isConsecutive(received.sequences));
    CHECK(received.largestBatch <= kLargestBatch);
    CHECK(received.dropped.empty());
    CHECK(plugin.selfCheck());
}

TEST_CASE("KrateDemoHost_PresentationEventOverflow", "[krate-demo][host][presentation]")
{
    constexpr std::size_t kEvents = 9000;
    constexpr std::size_t kQueued = 8192;
    constexpr std::int64_t kDropped = 808;
    constexpr std::size_t kLargestBatch = 512;

    HostSessionFixture fx("PresentationEventOverflow");
    TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();

    runOnUi(fx, [&plugin] { plugin.sendBurst(kEvents); });
    REQUIRE(waitUntil([&fx] {
        const ReceivedEvents soFar = receivedEvents(fx);
        return static_cast<std::int64_t>(soFar.sequences.size()) + soFar.droppedTotal() >=
               static_cast<std::int64_t>(kEvents);
    }));

    // The first 8192 arrive, in order; the rest are counted, once.
    const ReceivedEvents received = receivedEvents(fx);
    REQUIRE(received.sequences.size() == kQueued);
    CHECK(isConsecutive(received.sequences));
    CHECK(received.largestBatch <= kLargestBatch);
    CHECK(received.dropped == std::vector<std::int64_t>{kDropped});

    // The next event finds an empty queue and a count that starts again.
    runOnUi(fx, [&plugin] { plugin.sendBurst(1); });
    REQUIRE(waitUntil([&fx] { return receivedEvents(fx).sequences.size() > kQueued; }));
    const ReceivedEvents later = receivedEvents(fx);
    CHECK(later.sequences.size() == kQueued + 1);
    CHECK(later.sequences.back() == received.sequences.front() + static_cast<std::int64_t>(kEvents));
    CHECK(later.dropped == received.dropped);
    CHECK(plugin.selfCheck());
}

TEST_CASE("KrateDemoHost_PresentationNoCallFromEvent", "[krate-demo][host][presentation]")
{
    constexpr std::size_t kBurst = 600; // more than one notification

    HostSessionFixture fx("PresentationNoCallFromEvent");
    TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();

    // One operation under way, so its end event, a schema change and a refusal all have something to act on.
    (void)responseOf(fx, kGetSchema, json::object());
    const std::int64_t id =
        startedOperation(responseOf(fx, kPerformAction, json{{"elementId", "main.first_tab"}, {"action", "select"}}));

    const std::vector<std::string> events{
        json{{"type", "presentation_state_changed"},
             {"sequence", 1},
             {"elementId", "main.first_tab"},
             {"state", json{{"selected", true}, {"visible", true}, {"available", true}}},
             {"operationId", id}}
            .dump(),
        json{{"type", "action_completed"}, {"sequence", 1}, {"operationId", id}, {"status", "completed"}}.dump(),
        json{{"type", "action_failed"},
             {"sequence", 1},
             {"operationId", id + 1},
             {"status", "failed"},
             {"error", json{{"code", "operation_timeout"}, {"message", "The operation took too long."}}}}
            .dump(),
        schemaChangedEvent(2),
    };

    std::size_t callsBefore = 0;
    std::size_t callsAfter = 0;
    runOnUi(fx, [&] {
        callsBefore = plugin.calls().size();
        for (const std::string& event : events)
            plugin.sendEvent(event);
        plugin.sendBurst(kBurst);
        callsAfter = plugin.calls().size();
    });
    CHECK(plugin.callsDuringDelivery() == 0U);
    CHECK(callsAfter == callsBefore);

    // Every event was delivered, so the zero counts something; sending them on calls the plugin no more.
    REQUIRE(waitUntil([&] { return receivedEvents(fx).sequences.size() >= events.size() + kBurst; }));
    const ReceivedEvents received = receivedEvents(fx);
    CHECK(received.sequences.size() == events.size() + kBurst);
    CHECK(isConsecutive(received.sequences));
    CHECK(plugin.callsDuringDelivery() == 0U);
    CHECK(plugin.selfCheck());
}

// ==============================================================================
// SC-005: no API (FR-002, FR-010)
// ==============================================================================

TEST_CASE("KrateDemoHost_PresentationNotSupported", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationNotSupported");
    TestDoubleOptions options;
    options.presentation = TestDoublePresentationMode::Absent;
    fx.loadDouble(options); // REQUIREs that the load succeeded

    // The whole answer: no operation, element or style beside the reason.
    CHECK(fx.call(kGetCapabilities, validParams(kGetCapabilities)) ==
          json{{"supported", false}, {"reason", "no_interface"}});
    for (const PresentationMethod& row : kMethods) {
        if (row.method == kGetCapabilities)
            continue;
        INFO(row.method);
        CHECK(hostErrorName(fx, row.method, validParams(row.method)) == "presentation_not_supported");
    }
}

TEST_CASE("KrateDemoHost_PresentationUnsupportedVersion", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationUnsupportedVersion");
    TestDoublePresentation& plugin = loadScriptedDouble(fx, TestDoublePresentationMode::RefusesMajor1).presentation();

    CHECK(fx.call(kGetCapabilities, validParams(kGetCapabilities)) ==
          json{{"supported", false}, {"reason", "unsupported_api_version"}});
    for (const PresentationMethod& row : kMethods) {
        if (row.method == kGetCapabilities)
            continue;
        INFO(row.method);
        CHECK(hostErrorName(fx, row.method, validParams(row.method)) == "presentation_not_supported");
    }

    // A plugin that refused the version is asked nothing else.
    CHECK(plugin.callCount("negotiate_presentation_version") >= 1U);
    CHECK(plugin.calls().size() == plugin.callCount("negotiate_presentation_version"));
    CHECK(plugin.selfCheck());
}

TEST_CASE("KrateDemoHost_PresentationBadDocument", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("PresentationBadDocument");
    TestDoublePresentation& plugin = loadScriptedDouble(fx).presentation();

    // Not JSON, JSON of another shape, and a well-formed document of another major version.
    const std::vector<std::string> documents{
        "no document",
        R"({"answer":"something else"})",
        R"({"apiVersion":{"major":2,"minor":0},"error":{"code":"unknown_element","message":"Another major."}})",
    };
    for (const std::string& document : documents) {
        for (const PresentationMethod& row : kMethods)
            plugin.plantInvalidAnswer(std::string(row.operation), document);
        for (const PresentationMethod& row : kMethods) {
            INFO(row.method << " answered with " << document);
            const std::size_t before = plugin.callCount(row.operation);
            CHECK(hostErrorName(fx, row.method, validParams(row.method)) == "presentation_transport_failed");
            CHECK(plugin.callCount(row.operation) == before + 1); // the plugin was asked, and its answer refused
        }
    }
    CHECK(plugin.selfCheck());
}
