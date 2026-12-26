// Error and bounds cases, SC-006 and SC-007 (specs/krate-demo-phase13/plan.md section 7.2; FR-010, FR-021, FR-039).
//
// The common half of both cases is in the conformance checks, which name no Seraphis element. This file adds the spec's
// rows with Seraphis' own elements, and the internal names that no document may hold.
//
// Requests are JSON documents: a request that breaks a bound cannot be built, or its answer decoded, with the typed
// helpers (the answer to a malformed mutating request carries no operation identifier).

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_case_info.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/interfaces/catch_interfaces_registry_hub.hpp>
#include <catch2/interfaces/catch_interfaces_testcase.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace SeraphisTest;

namespace {

using nlohmann::json;
using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::PresentationOperation;
using Presentation::StateProperty;

constexpr std::string_view kGetState = Presentation::toWireName(PresentationOperation::GetPresentationState);
constexpr std::string_view kPerform = Presentation::toWireName(PresentationOperation::PerformPresentationAction);
constexpr std::string_view kSetState = Presentation::toWireName(PresentationOperation::SetPresentationState);
constexpr std::string_view kGetOperation = Presentation::toWireName(PresentationOperation::GetOperationStatus);
constexpr std::string_view kCancel = Presentation::toWireName(PresentationOperation::CancelOperation);
constexpr std::string_view kClearAll = Presentation::toWireName(PresentationOperation::ClearAllHighlights);
constexpr std::string_view kReset = Presentation::toWireName(PresentationOperation::ResetPresentationState);

// A new editor shows page.cloud, with the drawer collapsed.
constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kSelectedPage = "page.cloud";
constexpr std::string_view kOtherPage = "page.morph";
// In the header, so it shows whatever the drawer does.
constexpr std::string_view kControl = "header.global_master_gain";
constexpr std::string_view kTooltip = "header.global_master_gain.tooltip";
// On the selected page: available, but it does not show while the drawer is collapsed.
constexpr std::string_view kCollapsedControl = "cloud.cloud_richness";
// On a page that is not selected.
constexpr std::string_view kHiddenControl = "morph.morph_entropy";
constexpr std::string_view kHiddenMenu = "morph.morph_travel_mode";
constexpr std::string_view kHiddenTooltip = "morph.morph_entropy.tooltip";

constexpr std::string_view kUnknownElement = "page.missing";
constexpr std::string_view kMalformedElement = "Page.Cloud";
constexpr std::string_view kParameterId = "cloud.richness";  // a semantic parameter ID, never an element

/// The hooks of a session. Opening an open editor and closing a closed one do nothing.
[[nodiscard]] ConformanceHooks hooksOf(PresentationSession& session) {
    return {.openEditor =
                [&session] {
                    if (session.editor() == nullptr) {
                        REQUIRE(session.openEditor());
                    }
                },
            .closeEditor = [&session] { session.closeEditor(); },
            .drain = [&session] { session.drain(); },
            .transport = [&session] { return session.transport(); },
            .readViews = [&session] { return readViews(session); },
            .takeEvents = [&session] { return decodeEvents(session.takeEvents()); },
            .observeEvents =
                [&session](std::function<void(const Presentation::PresentationEvent&)> observer) {
                    if (!observer) {
                        session.setEventObserver({});
                        return;
                    }
                    session.setEventObserver([observer = std::move(observer)](const std::string& document) {
                        for (const Presentation::PresentationEvent& event : decodeEvents({document})) {
                            observer(event);
                        }
                    });
                },
            .forbiddenText = {}};
}

// ---- Request documents ----

[[nodiscard]] json with(json document, const char* key, json value) {
    document[key] = std::move(value);
    return document;
}

[[nodiscard]] json action(std::string_view elementId, ActionType type) {
    json request = with(json::object(), "elementId", std::string(elementId));
    request["action"] = std::string(Presentation::toWireName(type));
    return request;
}

[[nodiscard]] json undeclaredStyle() { return with(json::object(), "style", "no_such_style"); }

[[nodiscard]] json oneChange(std::string_view elementId, StateProperty property, bool value) {
    json change = with(json::object(), "elementId", std::string(elementId));
    change["property"] = std::string(Presentation::toWireName(property));
    change["value"] = value;
    json changes = json::array();
    changes.push_back(std::move(change));
    return with(json::object(), "changes", std::move(changes));
}

// ---- Answers ----

/// A member of the document's error, or a text that says what is missing.
[[nodiscard]] std::string errorMember(const json& document, const char* key) {
    const auto error = document.find("error");
    if (error == document.end() || !error->is_object()) {
        return "(no error)";
    }
    const auto member = error->find(key);
    return member == error->end() || !member->is_string() ? "(absent)" : member->get<std::string>();
}

[[nodiscard]] json stateDocument(PresentationSession& session) { return session.call(kGetState, json::object()); }

[[nodiscard]] std::size_t highlightCount(const json& stateReport) {
    std::size_t count = 0;
    for (const json& element : stateReport.at("state").at("elements")) {
        count += element.contains("highlighted") ? 1U : 0U;
    }
    return count;
}

/// The record of the operation that `response` names, once it has ended.
[[nodiscard]] json endedRecord(PresentationSession& session, const json& response) {
    INFO("the operation of " << response.dump());
    REQUIRE(response.contains("operationId"));
    const json query = with(json::object(), "operationId", response.at("operationId"));
    json record;
    std::string status;
    for (int tick = 0; tick < 10; ++tick) {
        session.drain();
        record = session.call(kGetOperation, query);
        status = record.value("status", "(absent)");
        if (status != Presentation::toWireName(Presentation::OperationStatus::Accepted) &&
            status != Presentation::toWireName(Presentation::OperationStatus::Pending)) {
            return record;
        }
    }
    FAIL("still " << status << " after 10 ticks");
    return record;
}

/// Performs an action that must succeed.
void complete(PresentationSession& session, std::string_view elementId, ActionType type) {
    const json request = action(elementId, type);
    INFO(kPerform << " " << request.dump());
    const json response = session.call(kPerform, request);
    REQUIRE(errorMember(response, "code") == "(no error)");
    const json record = endedRecord(session, response);
    REQUIRE(record.value("status", "(absent)") ==
            Presentation::toWireName(Presentation::OperationStatus::Completed));
}

/// Sends requests that must fail, compares the state documents around each, and keeps the codes that came back.
class Refusals {
public:
    explicit Refusals(PresentationSession& session) : session_(&session) {}

    [[nodiscard]] PresentationSession& session() const { return *session_; }
    [[nodiscard]] bool produced(ErrorCode code) const { return produced_.contains(code); }

    /// The request is refused in its own response. Without an editor both states are the same `editor_unavailable`; the
    /// caller then compares the state of the next editor.
    void expectRefused(std::string_view operationName, const json& request, ErrorCode code) {
        INFO(operationName << " " << request.dump());
        const bool editorOpen = session_->editor() != nullptr;
        const json before = stateDocument(*session_);
        REQUIRE(before.contains("state") == editorOpen);

        const json response = session_->call(operationName, request);
        checkCode(response, code);

        if (editorOpen) {
            session_->drain();  // a change that was queued in spite of the error is made now
        }
        const bool unchanged = stateDocument(*session_) == before;
        CHECK(unchanged);
    }

    /// The same for a `set_presentation_state` with one invalid change: the change itself reports the error too.
    void expectChangeRefused(const json& request, ErrorCode code) {
        expectRefused(kSetState, request, code);

        INFO(kSetState << " " << request.dump());
        const json response = session_->call(kSetState, request);
        REQUIRE(response.contains("results"));
        const json& results = response.at("results");
        REQUIRE(results.size() == 1);
        CHECK(results.front().value("outcome", "") == Presentation::toWireName(Presentation::ChangeOutcome::Failed));
        CHECK(errorMember(results.front(), "code") == Presentation::toWireName(code));
    }

    /// A valid action that fails with `action_execution_failed`, in its response or when its turn comes.
    void expectExecutionFails(const json& request, std::string_view reason) {
        INFO(kPerform << " " << request.dump());
        const json before = stateDocument(*session_);
        REQUIRE(before.contains("state"));
        const json record = endedRecord(*session_, session_->call(kPerform, request));
        checkCode(record, ErrorCode::ActionExecutionFailed);
        CHECK(errorMember(record, "reason") == reason);
        const bool unchanged = stateDocument(*session_) == before;
        CHECK(unchanged);
    }

private:
    void checkCode(const json& document, ErrorCode code) {
        const bool matches = errorMember(document, "code") == Presentation::toWireName(code);
        CHECK(errorMember(document, "code") == Presentation::toWireName(code));
        if (matches) {
            produced_.insert(code);
        }
    }

    PresentationSession* session_;
    std::set<ErrorCode> produced_;
};

// ==============================================================================
// SC-006: the ten codes, and the case that produces each
// ==============================================================================

constexpr std::string_view kHere = "Seraphis_PresentationErrors";

struct CodeRow {
    ErrorCode code;
    std::string_view testCase;
};

constexpr std::array<CodeRow, 10> kCodeTable{{
    {.code = ErrorCode::UnsupportedApiVersion, .testCase = "Seraphis_PresentationDiscovery"},
    {.code = ErrorCode::UnknownElement, .testCase = kHere},
    {.code = ErrorCode::UnsupportedAction, .testCase = kHere},
    {.code = ErrorCode::InvalidActionArguments, .testCase = kHere},
    {.code = ErrorCode::EditorUnavailable, .testCase = kHere},
    {.code = ErrorCode::ElementUnavailable, .testCase = kHere},
    // Here with too_many_highlights and element_not_shown; every other reason in the case of its own row in the spec.
    {.code = ErrorCode::ActionExecutionFailed, .testCase = kHere},
    {.code = ErrorCode::OperationTimeout, .testCase = "Seraphis_PresentationPendingOpen"},
    {.code = ErrorCode::OperationCancelled, .testCase = "Seraphis_PresentationPendingOpen"},
    // The schemaRevision guard here, both guards with their values in Seraphis_PresentationSchemaRevision.
    {.code = ErrorCode::SchemaRevisionMismatch, .testCase = kHere},
}};
static_assert(kCodeTable.size() == Presentation::WireNameTable<ErrorCode>::kNames.size());

/// A case of this executable has the name, or the name with a suffix (a case that was split for its run time).
[[nodiscard]] bool isRegistered(std::string_view testCase) {
    const auto& cases = Catch::getRegistryHub().getTestCaseRegistry().getAllTests();
    return std::any_of(cases.begin(), cases.end(), [testCase](const Catch::TestCaseHandle& handle) {
        return handle.getTestCaseInfo().name.starts_with(testCase);
    });
}

void checkCodeTable(const Refusals& refusals) {
    for (std::size_t i = 0; i < kCodeTable.size(); ++i) {
        const CodeRow& row = kCodeTable.at(i);
        INFO(Presentation::toWireName(row.code) << " in " << row.testCase);
        CHECK(static_cast<std::size_t>(row.code) == i);  // each code once
        CHECK((row.testCase == kHere ? refusals.produced(row.code) : isRegistered(row.testCase)));
    }
}

// ==============================================================================
// SC-006, with Seraphis' elements
// ==============================================================================

/// The rows that need no editor to be open. `fresh` is the state document of an editor that was just opened.
void checkWithoutEditor(Refusals& refusals, const json& fresh, std::int64_t wrongRevision) {
    PresentationSession& session = refusals.session();
    session.closeEditor();
    REQUIRE(session.editor() == nullptr);

    const json select = action(kOtherPage, ActionType::Select);
    refusals.expectRefused(kGetState, json::object(), ErrorCode::EditorUnavailable);
    refusals.expectRefused(kSetState, oneChange(kOtherPage, StateProperty::Selected, true),
                           ErrorCode::EditorUnavailable);
    refusals.expectRefused(kSetState, oneChange(kDrawer, StateProperty::Expanded, true), ErrorCode::EditorUnavailable);
    refusals.expectRefused(kPerform, action(kDrawer, ActionType::Expand), ErrorCode::EditorUnavailable);
    refusals.expectRefused(kClearAll, json::object(), ErrorCode::EditorUnavailable);
    refusals.expectRefused(kReset, json::object(), ErrorCode::EditorUnavailable);

    // Steps 1 and 2: malformed identifier, no editor. Control: a valid one, no editor.
    refusals.expectRefused(kPerform, action(kMalformedElement, ActionType::Select), ErrorCode::InvalidActionArguments);
    refusals.expectRefused(kPerform, select, ErrorCode::EditorUnavailable);

    // Steps 2 and 3: no editor, wrong schemaRevision. Control, with an editor: checkPrecedence.
    refusals.expectRefused(kPerform, with(select, "schemaRevision", wrongRevision), ErrorCode::EditorUnavailable);

    // None of the refused requests reaches the next editor.
    REQUIRE(session.openEditor());
    session.drain();
    const bool unchanged = stateDocument(session) == fresh;
    CHECK(unchanged);
}

/// Every action that the element does not list, on one element per type: `scroll_to` on all six, `expand` on all but
/// the panel, `open` and `close` on the drawer, and the rest.
void checkUnlistedActions(Refusals& refusals) {
    struct TypeRow {
        std::string_view elementId;
        std::vector<ActionType> listed;  // FR-011 to FR-016
    };
    const std::vector<TypeRow> rows{
        {.elementId = kDrawer,
         .listed = {ActionType::Expand, ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = kSelectedPage,
         .listed = {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = kControl, .listed = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "header.global_polyphony",
         .listed = {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "drawer.handle", .listed = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = kTooltip, .listed = {ActionType::ShowTooltip, ActionType::HideTooltip}},
    };
    std::size_t refused = 0;
    for (const TypeRow& row : rows) {
        for (std::size_t i = 0; i < Presentation::WireNameTable<ActionType>::kNames.size(); ++i) {
            const auto type = static_cast<ActionType>(i);
            if (std::find(row.listed.begin(), row.listed.end(), type) == row.listed.end()) {
                refusals.expectRefused(kPerform, action(row.elementId, type), ErrorCode::UnsupportedAction);
                ++refused;
            }
        }
    }
    CHECK(refused == 43);  // 6 elements x 10 actions, less the 17 listed ones
}

/// `unknown_element` and `invalid_action_arguments`.
void checkUnknownAndMalformed(Refusals& refusals) {
    json knownAndUnknown = json::array();
    knownAndUnknown.push_back(std::string(kSelectedPage));
    knownAndUnknown.push_back(std::string(kUnknownElement));
    refusals.expectRefused(kGetState, with(json::object(), "elementIds", knownAndUnknown), ErrorCode::UnknownElement);
    for (const std::string_view elementId : {kUnknownElement, kParameterId}) {
        refusals.expectRefused(kPerform, action(elementId, ActionType::Highlight), ErrorCode::UnknownElement);
    }
    refusals.expectChangeRefused(oneChange(kUnknownElement, StateProperty::Selected, true), ErrorCode::UnknownElement);

    const json highlight = action(kControl, ActionType::Highlight);
    const json select = action(kOtherPage, ActionType::Select);
    const json expand = action(kDrawer, ActionType::Expand);
    const std::vector<json> malformedActions{
        action(kMalformedElement, ActionType::Highlight),
        with(select, "action", "press"),
        with(select, "colour", "red"),
        with(select, "arguments", json::object()),
        with(expand, "arguments", json::object()),
        with(expand, "timeoutMs", 0),
        with(highlight, "arguments", with(json::object(), "colour", "red")),
        with(highlight, "arguments", with(json::object(), "durationMs", 0)),
        with(highlight, "arguments", undeclaredStyle()),
        with(highlight, "timeoutMs", 0),
    };
    for (const json& request : malformedActions) {
        refusals.expectRefused(kPerform, request, ErrorCode::InvalidActionArguments);
    }
    refusals.expectRefused(kSetState, oneChange(kOtherPage, StateProperty::Selected, false),
                           ErrorCode::InvalidActionArguments);
    // A property that the element's type does not carry; the panel's is `expanded`, never `open`.
    refusals.expectChangeRefused(oneChange(kDrawer, StateProperty::Open, true), ErrorCode::InvalidActionArguments);
    refusals.expectChangeRefused(oneChange(kOtherPage, StateProperty::Expanded, true),
                                 ErrorCode::InvalidActionArguments);
    refusals.expectChangeRefused(oneChange(kControl, StateProperty::Open, true), ErrorCode::InvalidActionArguments);
    refusals.expectChangeRefused(oneChange(kTooltip, StateProperty::Highlighted, true),
                                 ErrorCode::InvalidActionArguments);
    refusals.expectRefused(kClearAll, with(json::object(), "timeoutMs", 0), ErrorCode::InvalidActionArguments);
    refusals.expectRefused(kReset, with(json::object(), "timeoutMs", 0), ErrorCode::InvalidActionArguments);
    const json neverIssued = with(json::object(), "operationId", 1000000);
    refusals.expectRefused(kGetOperation, neverIssued, ErrorCode::InvalidActionArguments);
    refusals.expectRefused(kCancel, neverIssued, ErrorCode::InvalidActionArguments);
}

/// FR-021: on a page that is not selected every action is refused, also one that would change nothing, wherever the
/// drawer is.
void checkUnselectedPages(Refusals& refusals) {
    const std::vector<json> hidden{
        action(kHiddenControl, ActionType::Highlight),
        action(kHiddenControl, ActionType::ClearHighlight),
        action(kHiddenMenu, ActionType::Open),
        action(kHiddenMenu, ActionType::Close),
        action(kHiddenTooltip, ActionType::ShowTooltip),
        action(kHiddenTooltip, ActionType::HideTooltip),
        action("morph.edit_slot", ActionType::Highlight),
        action("body.body_mix", ActionType::Highlight),
        action("atmos.atmos_level", ActionType::Highlight),
        action("aether.aether_mix", ActionType::Highlight),
        action("fx.fx_saturation", ActionType::Highlight),
        action("life_env.env_mode", ActionType::Highlight),
    };
    for (const ActionType drawer : {ActionType::Expand, ActionType::Collapse}) {
        INFO("after " << Presentation::toWireName(drawer));
        complete(refusals.session(), kDrawer, drawer);
        for (const json& request : hidden) {
            refusals.expectRefused(kPerform, request, ErrorCode::ElementUnavailable);
        }
    }
}

/// FR-021: `select` works on each of the seven tabs from a page where the six others are not selected.
void checkSelectStaysAvailable(PresentationSession& session) {
    constexpr std::array<std::string_view, 8> kSelections{"page.morph", "page.body", "page.atmos",    "page.aether",
                                                          "page.fx",    kSelectedPage, "page.life_env", kSelectedPage};
    for (const std::string_view selected : kSelections) {
        INFO("select " << selected);
        complete(session, selected, ActionType::Select);
        const json report = stateDocument(session);
        REQUIRE(report.contains("state"));
        const json& elements = report.at("state").at("elements");
        for (const std::string_view page : kSelections) {
            INFO(page);
            const auto state = elements.find(std::string(page));
            REQUIRE(state != elements.end());
            CHECK(state->value("available", false));
            CHECK(state->value("selected", false) == (page == selected));
        }
    }
}

/// The spec's precedence table from steps 2 and 3 on. In each pair the first request breaks both rules and gets the
/// earlier step's code; the control breaks only the later rule. Leaves no highlight.
void checkPrecedence(Refusals& refusals, std::int64_t wrongRevision) {
    PresentationSession& session = refusals.session();

    // Steps 2 and 3, the control (its pair: checkWithoutEditor).
    refusals.expectRefused(kPerform, with(action(kOtherPage, ActionType::Select), "schemaRevision", wrongRevision),
                           ErrorCode::SchemaRevisionMismatch);

    // Steps 3 and 4: wrong schemaRevision, unknown element.
    refusals.expectRefused(kPerform, with(action(kUnknownElement, ActionType::Select), "schemaRevision", wrongRevision),
                           ErrorCode::SchemaRevisionMismatch);
    refusals.expectRefused(kPerform, action(kUnknownElement, ActionType::Select), ErrorCode::UnknownElement);

    // Steps 4 and 5: unknown element, expand.
    refusals.expectRefused(kPerform, action(kUnknownElement, ActionType::Expand), ErrorCode::UnknownElement);
    refusals.expectRefused(kPerform, action(kControl, ActionType::Expand), ErrorCode::UnsupportedAction);

    // Steps 5 and 6: highlight with an undeclared style, on a tooltip.
    refusals.expectRefused(kPerform, with(action(kTooltip, ActionType::Highlight), "arguments", undeclaredStyle()),
                           ErrorCode::UnsupportedAction);
    refusals.expectRefused(kPerform, with(action(kControl, ActionType::Highlight), "arguments", undeclaredStyle()),
                           ErrorCode::InvalidActionArguments);

    // Steps 6 and 7: highlight with an undeclared style, on an element of a hidden page.
    refusals.expectRefused(kPerform,
                           with(action(kHiddenControl, ActionType::Highlight), "arguments", undeclaredStyle()),
                           ErrorCode::InvalidActionArguments);
    refusals.expectRefused(kPerform, action(kHiddenControl, ActionType::Highlight), ErrorCode::ElementUnavailable);

    // Steps 7 and 8: highlight on an element of a hidden page while 8 highlights show. The eight show with the drawer
    // collapsed.
    constexpr std::array<std::string_view, 8> kHighlighted{
        kDrawer,  kSelectedPage, "drawer.handle",      "header.zoom",
        kControl, "header.preset_browser", "macros.macro_dream", "cloud_view.constellation"};
    for (const std::string_view elementId : kHighlighted) {
        complete(session, elementId, ActionType::Highlight);
    }
    const json eightShown = stateDocument(session);
    REQUIRE(eightShown.contains("state"));
    REQUIRE(highlightCount(eightShown) == kHighlighted.size());
    refusals.expectRefused(kPerform, action(kHiddenControl, ActionType::Highlight), ErrorCode::ElementUnavailable);
    refusals.expectExecutionFails(action(kOtherPage, ActionType::Highlight), "too_many_highlights");  // the control

    CHECK(errorMember(session.call(kClearAll, json::object()), "code") == "(no error)");
    session.drain();
}

// ==============================================================================
// SC-007: the names that no document may hold
// ==============================================================================

/// View classes that editor.uidesc does not name itself.
constexpr std::array<std::string_view, 23> kViewClasses{
    // VSTGUI
    "CControl", "CDataBrowser", "CFrame", "CKnob", "CLayeredViewContainer", "CScrollView", "CScrollbar",
    "CSegmentButton", "CSplashScreen", "CTextButton", "GenericOptionMenu", "UIViewSwitchContainer", "VST3Editor",
    // Seraphis and the shared UI it uses
    "SeraphisEditSubController", "PresentationHighlightView", "PresentationTooltipView", "CategoryTabBar",
    "OutlineBrowserButton", "PresetBrowserView", "SavePresetDialogView", "UpdateBannerView", "ZoomOptionMenu",
    "ZoomSegmentButton"};

/// Control-tag names that are also words of the plugin's own language: each is a parameter's title, and FR-017 makes it
/// that element's label word for word. A schema document rightly holds them, so only the other documents are searched
/// for them.
constexpr std::array<std::string_view, 2> kTagsThatAreTitles{"Polyphony", "Seed"};

/// The contract's list of field names that would carry a position (its FR-052).
constexpr std::array<std::string_view, 17> kPositionFields{
    "x",      "y",    "width",    "height", "left",        "top",    "right", "bottom", "rect",
    "bounds", "origin", "size", "position", "point", "coordinates", "pixels", "handle"};

/// Every value that follows `opening` in the text, up to the next quote.
[[nodiscard]] std::set<std::string> quotedValues(const std::string& text, std::string_view opening) {
    std::set<std::string> values;
    for (std::size_t at = text.find(opening); at != std::string::npos; at = text.find(opening, at)) {
        at += opening.size();
        const std::size_t end = text.find('"', at);
        REQUIRE(end != std::string::npos);
        values.insert(text.substr(at, end - at));
    }
    return values;
}

/// Control-tag names (without kTagsThatAreTitles), view classes, position fields and session tag numbers.
[[nodiscard]] std::vector<std::string> forbiddenNames() {
    std::ifstream in(std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc", std::ios::binary);
    REQUIRE(in.is_open());
    const std::string uidesc{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    std::set<std::string> names = quotedValues(uidesc, "<control-tag name=\"");
    REQUIRE(names.size() == 107);  // one per parameter
    for (const std::string_view title : kTagsThatAreTitles) {
        INFO(title);
        REQUIRE(names.erase(std::string(title)) == 1);
    }

    const std::set<std::string> classes = quotedValues(uidesc, " class=\"");
    REQUIRE(classes.contains("COptionMenu"));
    names.insert(classes.begin(), classes.end());
    const std::set<std::string> customViews = quotedValues(uidesc, " custom-view-name=\"");
    REQUIRE(customViews.contains("DrawerContainer"));
    names.insert(customViews.begin(), customViews.end());
    names.insert(kViewClasses.begin(), kViewClasses.end());
    REQUIRE(quotedValues(uidesc, " uidesc-label=\"").empty());  // Seraphis has none that a document could hold

    std::vector<std::string> forbidden(names.begin(), names.end());
    for (const std::string_view field : kPositionFields) {
        std::string member = "\"";
        member += field;
        member += "\":";
        forbidden.push_back(std::move(member));
    }
    for (int tag = 9000; tag <= 9999; ++tag) {
        forbidden.push_back(std::to_string(tag));
    }
    return forbidden;
}

void checkHoldsNone(const std::string& document, const std::vector<std::string>& names) {
    for (const std::string& name : names) {
        if (document.find(name) != std::string::npos) {
            FAIL_CHECK("\"" << name << "\" in " << document.substr(0, 1000));
        }
    }
}

}  // namespace

TEST_CASE("Seraphis_PresentationErrors", "[seraphis][presentation]") {
    {
        PresentationSession session;
        checkErrors(hooksOf(session));
    }

    PresentationSession session;
    session.drain();
    const json fresh = stateDocument(session);
    REQUIRE(fresh.contains("state"));
    REQUIRE(fresh.contains("schemaRevision"));
    const std::int64_t wrongRevision = fresh.at("schemaRevision").get<std::int64_t>() + 1;

    Refusals refusals(session);
    checkUnlistedActions(refusals);
    checkUnknownAndMalformed(refusals);
    checkUnselectedPages(refusals);
    checkSelectStaysAvailable(session);
    refusals.expectExecutionFails(action(kCollapsedControl, ActionType::Highlight), "element_not_shown");
    checkWithoutEditor(refusals, fresh, wrongRevision);
    checkPrecedence(refusals, wrongRevision);
    checkCodeTable(refusals);

    const bool sameAsFresh = stateDocument(session) == fresh;
    CHECK(sameAsFresh);
}

TEST_CASE("Seraphis_PresentationBounds", "[seraphis][presentation]") {
    PresentationSession session;
    ConformanceHooks hooks = hooksOf(session);
    hooks.forbiddenText = forbiddenNames();
    hooks.forbiddenOutsideSchema.assign(kTagsThatAreTitles.begin(), kTagsThatAreTitles.end());
    checkBounds(hooks);

    // The names that a schema may hold, in the documents that hold no label: the other responses and every event.
    std::vector<std::string> all = hooks.forbiddenText;
    all.insert(all.end(), kTagsThatAreTitles.begin(), kTagsThatAreTitles.end());
    hooks.openEditor();
    session.drain();
    checkHoldsNone(stateDocument(session).dump(), all);
    for (const PresentationOperation operation :
         {PresentationOperation::GetPresentationCapabilities, PresentationOperation::GetLifecycleStatus}) {
        checkHoldsNone(session.call(Presentation::toWireName(operation), json::object()).dump(), all);
    }
    static_cast<void>(session.takeEvents());
    const std::vector<json> refused{
        action(kMalformedElement, ActionType::Select),
        action(kUnknownElement, ActionType::Select),
        action(kDrawer, ActionType::Open),
        action("header.global_polyphony", ActionType::Expand),
        action("header.global_seed", ActionType::Expand),
        action(kHiddenMenu, ActionType::Open),
        with(action(kControl, ActionType::Highlight), "arguments", undeclaredStyle()),
    };
    for (const json& request : refused) {
        const json response = session.call(kPerform, request);
        CHECK(response.contains("error"));
        checkHoldsNone(response.dump(), all);
    }
    // Refused for where the element lies, which its error must not say.
    const json notShown = session.call(kPerform, action(kCollapsedControl, ActionType::Highlight));
    checkHoldsNone(notShown.dump(), all);
    const json record = endedRecord(session, notShown);
    CHECK(errorMember(record, "reason") == "element_not_shown");
    checkHoldsNone(record.dump(), all);

    session.drain();  // sends the terminal events of the refused requests
    const std::vector<std::string> events = session.takeEvents();
    CHECK_FALSE(events.empty());
    for (const std::string& event : events) {
        checkHoldsNone(event, all);
    }
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
