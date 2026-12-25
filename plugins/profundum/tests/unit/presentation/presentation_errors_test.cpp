// Krate Demo Phase 11: errors and bounds of the Presentation API (SC-005, SC-032; FR-029, FR-032 to FR-034, FR-053).
//
// The common half of both cases is in the conformance checks, which name no Profundum element. This file adds the
// spec's rows with Profundum's own elements, and the internal names that no document may hold.
//
// Requests are JSON documents: a request that breaks a bound cannot be built, or its answer decoded, with the typed
// helpers (the answer to a malformed mutating request carries no operation identifier).

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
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

using namespace ProfundumPluginTest;

namespace {

using nlohmann::json;
using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::PresentationOperation;

constexpr std::string_view kGetState = Presentation::toWireName(PresentationOperation::GetPresentationState);
constexpr std::string_view kPerform = Presentation::toWireName(PresentationOperation::PerformPresentationAction);
constexpr std::string_view kSetState = Presentation::toWireName(PresentationOperation::SetPresentationState);
constexpr std::string_view kGetOperation = Presentation::toWireName(PresentationOperation::GetOperationStatus);
constexpr std::string_view kCancel = Presentation::toWireName(PresentationOperation::CancelOperation);
constexpr std::string_view kClearAll = Presentation::toWireName(PresentationOperation::ClearAllHighlights);
constexpr std::string_view kReset = Presentation::toWireName(PresentationOperation::ResetPresentationState);

// On the MAIN page, which a new editor shows.
constexpr std::string_view kControl = "the_mass.core_depth";
constexpr std::string_view kTooltip = "the_mass.core_depth.tooltip";
// On ADVANCED / SECTIONS, hidden while MAIN shows.
constexpr std::string_view kHiddenControl = "core_spectrum.core_depth";
constexpr std::string_view kHiddenMenu = "sub_anchor.anchor_waveform";
constexpr std::string_view kHiddenTooltip = "core_spectrum.core_depth.tooltip";

constexpr std::string_view kUnknownElement = "page.missing";
constexpr std::string_view kMalformedElement = "Page.Main";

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
            .takeEvents = [&session] { return session.takeEvents(); },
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

[[nodiscard]] json oneChange(std::string_view elementId, Presentation::StateProperty property, bool value) {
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

/// Sends a request that must be refused in its own response, and compares the state documents around it. Without an
/// editor both are the same `editor_unavailable`; the caller then compares the state of the next editor.
void expectRefused(PresentationSession& session, std::string_view operationName, const json& request, ErrorCode code) {
    INFO(operationName << " " << request.dump());
    const bool editorOpen = session.editor() != nullptr;
    const json before = stateDocument(session);
    REQUIRE(before.contains("state") == editorOpen);

    const json response = session.call(operationName, request);
    CHECK(errorMember(response, "code") == Presentation::toWireName(code));

    if (editorOpen) {
        session.drain();  // a change that was queued in spite of the error is made now
    }
    const bool unchanged = stateDocument(session) == before;
    CHECK(unchanged);
}

/// The same for a `set_presentation_state` with one invalid change: the change itself reports the error too.
void expectChangeRefused(PresentationSession& session, const json& request, ErrorCode code) {
    expectRefused(session, kSetState, request, code);

    INFO(kSetState << " " << request.dump());
    const json response = session.call(kSetState, request);
    REQUIRE(response.contains("results"));
    const json& results = response.at("results");
    REQUIRE(results.size() == 1);
    CHECK(results.front().value("outcome", "") == Presentation::toWireName(Presentation::ChangeOutcome::Failed));
    CHECK(errorMember(results.front(), "code") == Presentation::toWireName(code));
}

// ==============================================================================
// SC-005, with Profundum's elements
// ==============================================================================

/// The rows that need no editor to be open. `fresh` is the state document of an editor that was just opened.
void checkWithoutEditor(PresentationSession& session, const json& fresh, std::int64_t wrongRevision) {
    session.closeEditor();
    REQUIRE(session.editor() == nullptr);

    expectRefused(session, kGetState, json::object(), ErrorCode::EditorUnavailable);
    expectRefused(session, kSetState, oneChange("page.advanced", Presentation::StateProperty::Selected, true),
                  ErrorCode::EditorUnavailable);
    expectRefused(session, kClearAll, json::object(), ErrorCode::EditorUnavailable);
    expectRefused(session, kReset, json::object(), ErrorCode::EditorUnavailable);

    // Steps 1 and 2: malformed identifier, no editor. Control: a valid one, no editor.
    expectRefused(session, kPerform, action(kMalformedElement, ActionType::Select), ErrorCode::InvalidActionArguments);
    expectRefused(session, kPerform, action("page.advanced", ActionType::Select), ErrorCode::EditorUnavailable);

    // Steps 2 and 3: no editor, wrong schemaRevision. Control, with an editor: checkPrecedence.
    expectRefused(session, kPerform, with(action("page.advanced", ActionType::Select), "schemaRevision", wrongRevision),
                  ErrorCode::EditorUnavailable);

    // None of the refused requests reaches the next editor.
    REQUIRE(session.openEditor());
    session.drain();
    const bool unchanged = stateDocument(session) == fresh;
    CHECK(unchanged);
}

/// `expand`, `collapse`, `scroll_to` and every other action that the element does not list, on one element per type.
void checkUnlistedActions(PresentationSession& session) {
    struct TypeRow {
        std::string_view elementId;
        std::vector<ActionType> listed;  // FR-011 to FR-015
    };
    const std::vector<TypeRow> rows{
        {.elementId = "page.main", .listed = {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "section.the_mass", .listed = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = kControl, .listed = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "the_anchor.anchor_waveform",
         .listed = {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "header.page_switch", .listed = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = kTooltip, .listed = {ActionType::ShowTooltip, ActionType::HideTooltip}},
    };
    std::size_t refused = 0;
    for (const TypeRow& row : rows) {
        for (const std::string_view name : Presentation::WireNameTable<ActionType>::kNames) {
            const auto isThisOne = [name](ActionType listed) { return Presentation::toWireName(listed) == name; };
            if (std::none_of(row.listed.begin(), row.listed.end(), isThisOne)) {
                json request = with(json::object(), "elementId", std::string(row.elementId));
                request["action"] = std::string(name);
                expectRefused(session, kPerform, request, ErrorCode::UnsupportedAction);
                ++refused;
            }
        }
    }
    CHECK(refused == 45);  // 6 elements x 10 actions, less the 15 listed ones
}

/// The spec's code table, the codes marked "here". `editor_unavailable`: checkWithoutEditor.
void checkCodes(PresentationSession& session) {
    using Presentation::StateProperty;

    json knownAndUnknown = json::array();
    knownAndUnknown.push_back("page.main");
    knownAndUnknown.push_back(std::string(kUnknownElement));
    expectRefused(session, kGetState, with(json::object(), "elementIds", knownAndUnknown), ErrorCode::UnknownElement);
    expectRefused(session, kPerform, action(kUnknownElement, ActionType::Highlight), ErrorCode::UnknownElement);
    expectChangeRefused(session, oneChange(kUnknownElement, StateProperty::Selected, true), ErrorCode::UnknownElement);

    // The type carries `expanded`, but Profundum's sections do not offer it.
    expectChangeRefused(session, oneChange("section.the_mass", StateProperty::Expanded, true),
                        ErrorCode::UnsupportedAction);

    const json highlight = action(kControl, ActionType::Highlight);
    const json select = action("page.advanced", ActionType::Select);
    const std::vector<json> malformedActions{
        action(kMalformedElement, ActionType::Highlight),
        with(select, "action", "press"),
        with(select, "colour", "red"),
        with(select, "arguments", json::object()),
        with(highlight, "arguments", with(json::object(), "colour", "red")),
        with(highlight, "arguments", with(json::object(), "durationMs", 0)),
        with(highlight, "arguments", undeclaredStyle()),
        with(highlight, "timeoutMs", 0),
    };
    for (const json& request : malformedActions) {
        expectRefused(session, kPerform, request, ErrorCode::InvalidActionArguments);
    }
    expectRefused(session, kSetState, oneChange("page.advanced", StateProperty::Selected, false),
                  ErrorCode::InvalidActionArguments);
    // A property that the element's type does not carry.
    expectChangeRefused(session, oneChange(kControl, StateProperty::Open, true), ErrorCode::InvalidActionArguments);
    expectChangeRefused(session, oneChange(kTooltip, StateProperty::Highlighted, true),
                        ErrorCode::InvalidActionArguments);
    expectRefused(session, kClearAll, with(json::object(), "timeoutMs", 0), ErrorCode::InvalidActionArguments);
    expectRefused(session, kReset, with(json::object(), "timeoutMs", 0), ErrorCode::InvalidActionArguments);
    const json neverIssued = with(json::object(), "operationId", 1000000);
    expectRefused(session, kGetOperation, neverIssued, ErrorCode::InvalidActionArguments);
    expectRefused(session, kCancel, neverIssued, ErrorCode::InvalidActionArguments);

    // FR-020: under an unselected tab every action but the select of a nested tab, also one that would change nothing.
    const std::vector<json> hidden{
        action(kHiddenControl, ActionType::Highlight),
        action(kHiddenControl, ActionType::ClearHighlight),
        action(kHiddenMenu, ActionType::Open),
        action(kHiddenMenu, ActionType::Close),
        action(kHiddenTooltip, ActionType::ShowTooltip),
        action(kHiddenTooltip, ActionType::HideTooltip),
        action("section.core_spectrum", ActionType::Highlight),
        action("section.motion", ActionType::Highlight),
        action("advanced.tab_switch", ActionType::Highlight),
        action("page.sections", ActionType::Highlight),
    };
    for (const json& request : hidden) {
        expectRefused(session, kPerform, request, ErrorCode::ElementUnavailable);
    }
}

/// The spec's precedence table from steps 2 and 3 on. In each pair the first request breaks both rules and gets the
/// earlier step's code; the control breaks only the later rule. Leaves no highlight.
void checkPrecedence(PresentationSession& session, std::int64_t wrongRevision) {
    // Steps 2 and 3, the control (its pair: checkWithoutEditor).
    expectRefused(session, kPerform, with(action("page.advanced", ActionType::Select), "schemaRevision", wrongRevision),
                  ErrorCode::SchemaRevisionMismatch);

    // Steps 3 and 4: wrong schemaRevision, unknown element.
    expectRefused(session, kPerform, with(action(kUnknownElement, ActionType::Select), "schemaRevision", wrongRevision),
                  ErrorCode::SchemaRevisionMismatch);
    expectRefused(session, kPerform, action(kUnknownElement, ActionType::Select), ErrorCode::UnknownElement);

    // Steps 4 and 5: unknown element, expand.
    expectRefused(session, kPerform, action(kUnknownElement, ActionType::Expand), ErrorCode::UnknownElement);
    expectRefused(session, kPerform, action("section.the_mass", ActionType::Expand), ErrorCode::UnsupportedAction);

    // Steps 5 and 6: highlight with an undeclared style, on a tooltip.
    expectRefused(session, kPerform, with(action(kTooltip, ActionType::Highlight), "arguments", undeclaredStyle()),
                  ErrorCode::UnsupportedAction);
    expectRefused(session, kPerform, with(action(kControl, ActionType::Highlight), "arguments", undeclaredStyle()),
                  ErrorCode::InvalidActionArguments);

    // Steps 6 and 7: highlight with an undeclared style, on an element of a hidden page.
    expectRefused(session, kPerform,
                  with(action(kHiddenControl, ActionType::Highlight), "arguments", undeclaredStyle()),
                  ErrorCode::InvalidActionArguments);
    expectRefused(session, kPerform, action(kHiddenControl, ActionType::Highlight), ErrorCode::ElementUnavailable);

    // Steps 7 and 8: highlight on an element of a hidden page while 8 highlights show.
    constexpr std::array<std::string_view, 8> kHighlighted{
        "section.header", "section.the_mass", "section.the_anchor", "section.bass_morph",
        "header.page_switch", kControl, "the_anchor.anchor_waveform", "header.preset_browser"};
    for (const std::string_view elementId : kHighlighted) {
        INFO(elementId);
        const json response = session.call(kPerform, action(elementId, ActionType::Highlight));
        CHECK_FALSE(response.contains("error"));
    }
    session.drain();
    const json eightShown = stateDocument(session);
    REQUIRE(eightShown.contains("state"));
    REQUIRE(highlightCount(eightShown) == kHighlighted.size());
    expectRefused(session, kPerform, action(kHiddenControl, ActionType::Highlight), ErrorCode::ElementUnavailable);

    // The control. A highlight limit may be met in the response or when the request's turn comes: read the final error.
    json ninth = session.call(kPerform, action("page.main", ActionType::Highlight));
    session.drain();
    if (!ninth.contains("error")) {
        REQUIRE(ninth.contains("operationId"));
        ninth = session.call(kGetOperation, with(json::object(), "operationId", ninth.at("operationId")));
    }
    CHECK(errorMember(ninth, "code") == Presentation::toWireName(ErrorCode::ActionExecutionFailed));
    CHECK(errorMember(ninth, "reason") == "too_many_highlights");
    const bool unchanged = stateDocument(session) == eightShown;
    CHECK(unchanged);

    CHECK_FALSE(session.call(kClearAll, json::object()).contains("error"));
    session.drain();
}

// ==============================================================================
// SC-032: the names that no document may hold
// ==============================================================================

/// VSTGUI and Profundum view classes that editor.uidesc does not name itself.
constexpr std::array<std::string_view, 30> kViewClasses{
    // VSTGUI
    "CControl", "CDataBrowser", "CFrame", "CKnob", "CLayeredViewContainer", "CScrollView", "CScrollbar", "CSlider",
    "CSplashScreen", "CTextButton", "GenericOptionMenu", "UIViewSwitchContainer", "VST3Editor",
    // Profundum and the shared UI it uses
    "HarmonicBarView", "SpreadCurveView", "MorphIndicatorSlider", "OffsetRingKnob", "ProfundumPanelSubController",
    "PresentationHighlightView", "PresentationTooltipView", "ADSRExpandedOverlayView", "KrateVST3Editor",
    "OutlineBrowserButton", "PresetBrowserView", "SavePresetDialogView", "UpdateBannerView", "ZoomOptionMenu",
    "ZoomSegmentButton", "CheckForUpdatesButton", "VersionLabel"};

/// Control-tag names that are also words of the plugin's own language: each is a parameter's title in the sidecar, and
/// FR-016 makes it that element's label word for word. A schema document rightly holds them, so only the other
/// documents are searched for them.
constexpr std::array<std::string_view, 3> kTagsThatAreTitles{"Character", "Mass", "Polyphony"};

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

/// Tag numbers, view classes, control-tag names (without kTagsThatAreTitles) and hyphenated uidesc-labels.
[[nodiscard]] std::vector<std::string> forbiddenNames() {
    std::ifstream in(std::string(PROFUNDUM_RESOURCES_DIR) + "/editor.uidesc", std::ios::binary);
    REQUIRE(in.is_open());
    const std::string uidesc{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    std::set<std::string> names = quotedValues(uidesc, "<control-tag name=\"");
    REQUIRE(names.size() == 91);  // one per parameter
    for (const std::string_view title : kTagsThatAreTitles) {
        INFO(title);
        REQUIRE(names.erase(std::string(title)) == 1);
    }

    std::size_t labels = 0;
    for (const std::string& label : quotedValues(uidesc, " uidesc-label=\"")) {
        if (label.find('-') != std::string::npos) {
            names.insert(label);
            ++labels;
        }
    }
    REQUIRE(labels > 0);

    const std::set<std::string> classes = quotedValues(uidesc, " class=\"");
    REQUIRE(classes.contains("COptionMenu"));
    names.insert(classes.begin(), classes.end());
    names.merge(quotedValues(uidesc, " custom-view-name=\""));
    names.insert(kViewClasses.begin(), kViewClasses.end());

    std::vector<std::string> forbidden(names.begin(), names.end());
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

TEST_CASE("Profundum_PresentationErrors", "[profundum][presentation]") {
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

    checkUnlistedActions(session);
    checkCodes(session);
    checkWithoutEditor(session, fresh, wrongRevision);
    checkPrecedence(session, wrongRevision);

    const bool sameAsFresh = stateDocument(session) == fresh;
    CHECK(sameAsFresh);
}

TEST_CASE("Profundum_PresentationBounds", "[profundum][presentation]") {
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
    const std::vector<json> refused{
        action(kMalformedElement, ActionType::Select),
        action(kUnknownElement, ActionType::Select),
        action("section.mass", ActionType::Expand),
        action("the_mass.macro_mass", ActionType::Expand),
        action("shape_character.character_type", ActionType::Open),
        action("stereo_output.global_polyphony", ActionType::Open),
        with(action(kControl, ActionType::Highlight), "arguments", undeclaredStyle()),
    };
    for (const json& request : refused) {
        const json response = session.call(kPerform, request);
        CHECK(response.contains("error"));
        checkHoldsNone(response.dump(), all);
    }
    session.drain();  // sends the terminal events of the refused requests
    const std::vector<std::string> events = session.eventDocuments();
    CHECK_FALSE(events.empty());
    for (const std::string& event : events) {
        checkHoldsNone(event, all);
    }
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
