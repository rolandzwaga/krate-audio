// ==============================================================================
// Krate Demo Phase 2: the Presentation API contract (FR-060, FR-064)
// ==============================================================================
// The [presentation] cases of plugins/shared/src/presentation/presentation_contract.h: identifier grammar, size
// bounds, schema-document rules, version negotiation, the operation status machine, the type-to-action table, the
// name tables, error dispositions and precedence, allocation-free helpers, and the comparison with the wire schemas
// under KRATE_PRESENTATION_WIRE_DIR (apps/krate-demo/contracts/presentation).
//
// Plan: specs/krate-demo-phase2/plan.md section 3.3; the JSON Pointers compared are the wire pointer table of
// specs/krate-demo-phase2/tasks.md. This file is pure ASCII (PD17): the non-ASCII test input is built from hex
// escapes, and its encoding is checked before it is used.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <allocation_detector.h>
#include "presentation/presentation_contract.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

#ifndef KRATE_PRESENTATION_WIRE_DIR
#error "KRATE_PRESENTATION_WIRE_DIR must come from plugins/shared/tests/CMakeLists.txt"
#endif

using namespace Krate::Plugins::Presentation;
using nlohmann::json;

namespace {

// ------------------------------------------------------------------------------
// Wire schemas
// ------------------------------------------------------------------------------

// The eleven operation files of FR-055, by stem (file name without ".schema.json").
constexpr std::array<const char*, 11> kOperationStems{
    "negotiate-presentation-version", "get-presentation-capabilities", "get-lifecycle-status",
    "get-presentation-schema",        "get-presentation-state",        "perform-presentation-action",
    "set-presentation-state",         "get-operation-status",          "cancel-operation",
    "clear-all-highlights",           "reset-presentation-state"};

// Reads KRATE_PRESENTATION_WIRE_DIR "/" + name.
json readJsonFile(const std::string& name)
{
    const std::string path = std::string(KRATE_PRESENTATION_WIRE_DIR) + "/" + name;
    INFO("wire file: " << path);
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.is_open());
    return json::parse(in);
}

struct WireSchemaSet {
    json common;
    json element;
    json state;
    json event;
    std::map<std::string, json> operations;   // by stem
};

// All fifteen files of FR-055.
WireSchemaSet loadWireSchemaSet()
{
    WireSchemaSet set;
    set.common = readJsonFile("common.schema.json");
    set.element = readJsonFile("element.schema.json");
    set.state = readJsonFile("state.schema.json");
    set.event = readJsonFile("event.schema.json");
    for (const char* stem : kOperationStems) {
        set.operations[stem] = readJsonFile(std::string(stem) + ".schema.json");
    }
    return set;
}

struct WireMismatch {
    std::string where;    // "<file>#<JSON Pointer>"
    std::string detail;
};

// FR-064: (a) the ten wire enums against the name tables, (b) initialStatus against isValidInitialStatus, (c) the
// type-to-action rows of element#/allOf against isActionAllowedForType, (d) the bounds of the wire pointer table
// against the PresentationLimits constants. A missing pointer is a mismatch. At most one mismatch per enum, per row
// and per bound, so a single wrong value reads as exactly one mismatch.
std::vector<WireMismatch> compareContractWithWireSchema(const WireSchemaSet& set)
{
    std::vector<WireMismatch> out;
    const auto mismatch = [&out](const std::string& where, const std::string& detail) {
        WireMismatch m;
        m.where = where;
        m.detail = detail;
        out.push_back(m);
    };
    const auto namesAsJson = [](const auto& names) {
        json array = json::array();
        for (const auto name : names) {
            array.push_back(std::string(name));
        }
        return array;
    };

    // (a) The ten wire enums, by count and by name in order.
    const auto compareEnum = [&](const char* defName, const auto& names) {
        const std::string where = std::string("common#/$defs/") + defName + "/enum";
        const json::json_pointer pointer(std::string("/$defs/") + defName + "/enum");
        if (!set.common.contains(pointer) || !set.common.at(pointer).is_array()) {
            mismatch(where, "missing");
            return;
        }
        const json expected = namesAsJson(names);
        const json& found = set.common.at(pointer);
        if (found != expected) {
            mismatch(where, "expected " + expected.dump() + ", found " + found.dump());
        }
    };
    compareEnum("elementType", WireNameTable<ElementType>::kNames);
    compareEnum("actionType", WireNameTable<ActionType>::kNames);
    compareEnum("capability", WireNameTable<Capability>::kNames);
    compareEnum("eventType", WireNameTable<EventType>::kNames);
    compareEnum("operationStatus", WireNameTable<OperationStatus>::kNames);
    compareEnum("errorCode", WireNameTable<ErrorCode>::kNames);
    compareEnum("stateProperty", WireNameTable<StateProperty>::kNames);
    compareEnum("operationKind", WireNameTable<OperationKind>::kNames);
    compareEnum("changeOutcome", WireNameTable<ChangeOutcome>::kNames);
    compareEnum("operationName", WireNameTable<PresentationOperation>::kNames);

    // (b) initialStatus equals the statuses isValidInitialStatus accepts, in enum order.
    {
        const auto& statusNames = WireNameTable<OperationStatus>::kNames;
        json expected = json::array();
        for (std::size_t i = 0; i < statusNames.size(); ++i) {
            if (isValidInitialStatus(static_cast<OperationStatus>(i))) {
                expected.push_back(std::string(statusNames[i]));
            }
        }
        const json::json_pointer pointer("/$defs/initialStatus/enum");
        if (!set.common.contains(pointer)) {
            mismatch("common#/$defs/initialStatus/enum", "missing");
        } else if (set.common.at(pointer) != expected) {
            mismatch("common#/$defs/initialStatus/enum",
                     "expected " + expected.dump() + ", found " + set.common.at(pointer).dump());
        }
    }

    // (c) element#/allOf: exactly eight rows {if: {properties: {type: {const: T}}, required: ["type"]},
    //     then: {properties: {actions: {type: "array", items: {enum: [...]}}}}}, one per type, each enum the actions
    //     isActionAllowedForType(T, .) accepts, in ActionType order.
    {
        const auto& typeNames = WireNameTable<ElementType>::kNames;
        const auto& actionNames = WireNameTable<ActionType>::kNames;
        const auto rowsIt = set.element.find("allOf");
        if (rowsIt == set.element.end() || !rowsIt->is_array()) {
            mismatch("element#/allOf", "missing");
        } else {
            const json& rows = *rowsIt;
            if (rows.size() != typeNames.size()) {
                mismatch("element#/allOf", "expected " + std::to_string(typeNames.size()) + " rows, found " +
                                               std::to_string(rows.size()));
            }
            const json::json_pointer typePointer("/if/properties/type/const");
            const json::json_pointer requiredPointer("/if/required");
            const json::json_pointer arrayTypePointer("/then/properties/actions/type");
            const json::json_pointer enumPointer("/then/properties/actions/items/enum");
            const json requiredType = json::array({"type"});
            std::array<bool, WireNameTable<ElementType>::kNames.size()> seen{};
            for (std::size_t r = 0; r < rows.size(); ++r) {
                const std::string where = "element#/allOf/" + std::to_string(r);
                const json& row = rows[r];
                if (!row.is_object() || !row.contains(typePointer) || !row.at(typePointer).is_string()) {
                    mismatch(where, "no if/properties/type/const string");
                    continue;
                }
                const std::string typeName = row.at(typePointer).get<std::string>();
                std::size_t t = 0;
                while (t < typeNames.size() && typeNames[t] != typeName) {
                    ++t;
                }
                if (t == typeNames.size()) {
                    mismatch(where, "unknown type " + typeName);
                    continue;
                }
                if (seen[t]) {
                    mismatch(where, "a second row for type " + typeName);
                    continue;
                }
                seen[t] = true;
                if (!row.contains(requiredPointer) || row.at(requiredPointer) != requiredType) {
                    mismatch(where, "if/required is not [\"type\"]");
                    continue;
                }
                if (!row.contains(arrayTypePointer) || row.at(arrayTypePointer) != json("array")) {
                    mismatch(where, "then/properties/actions/type is not \"array\"");
                    continue;
                }
                json expected = json::array();
                for (std::size_t a = 0; a < actionNames.size(); ++a) {
                    if (isActionAllowedForType(static_cast<ElementType>(t), static_cast<ActionType>(a))) {
                        expected.push_back(std::string(actionNames[a]));
                    }
                }
                if (!row.contains(enumPointer)) {
                    mismatch(where, "then/properties/actions/items/enum missing for type " + typeName);
                } else if (row.at(enumPointer) != expected) {
                    mismatch(where, "type " + typeName + ": expected " + expected.dump() + ", found " +
                                        row.at(enumPointer).dump());
                }
            }
            for (std::size_t t = 0; t < seen.size(); ++t) {
                if (!seen[t] && rows.size() == typeNames.size()) {
                    mismatch("element#/allOf", "no row for type " + std::string(typeNames[t]));
                }
            }
        }
    }

    // (d) The bounds: the wire pointer table of specs/krate-demo-phase2/tasks.md, rows 1 to 29.
    {
        struct BoundRow {
            const char* file;
            const char* pointer;
            std::int64_t value;
        };
        namespace L = PresentationLimits;
        const auto sz = [](std::size_t v) { return static_cast<std::int64_t>(v); };
        const std::array<BoundRow, 29> bounds{{
            {.file = "common", .pointer = "/$defs/elementId/maxLength", .value = sz(L::kMaxElementIdLength)},
            {.file = "common", .pointer = "/$defs/segmentId/maxLength", .value = sz(L::kMaxSegmentLength)},
            {.file = "element", .pointer = "/properties/label/minLength", .value = sz(L::kMinLabelLength)},
            {.file = "element", .pointer = "/properties/label/maxLength", .value = sz(L::kMaxLabelLength)},
            {.file = "element", .pointer = "/properties/description/maxLength", .value = sz(L::kMaxDescriptionLength)},
            {.file = "common", .pointer = "/$defs/error/properties/message/maxLength", .value = sz(L::kMaxErrorMessageLength)},
            {.file = "get-presentation-schema", .pointer = "/$defs/response/oneOf/0/properties/elements/maxItems", .value =
             sz(L::kMaxSchemaElements)},
            {.file = "state", .pointer = "/properties/elements/maxProperties", .value = sz(L::kMaxSchemaElements)},
            {.file = "element", .pointer = "/properties/relatedParameters/maxItems", .value = sz(L::kMaxRelatedParameters)},
            {.file = "element", .pointer = "/properties/tags/maxItems", .value = sz(L::kMaxTags)},
            {.file = "get-presentation-capabilities", .pointer = "/$defs/response/oneOf/0/properties/highlightStyles/maxItems", .value =
             sz(L::kMaxHighlightStyles)},
            {.file = "get-presentation-schema", .pointer = "/$defs/response/oneOf/0/properties/highlightStyles/maxItems", .value =
             sz(L::kMaxHighlightStyles)},
            {.file = "get-presentation-capabilities", .pointer = "/$defs/response/oneOf/0/properties/maxHighlights/minimum", .value =
             L::kMinSimultaneousHighlights},
            {.file = "get-presentation-capabilities", .pointer = "/$defs/response/oneOf/0/properties/maxHighlights/maximum", .value =
             L::kMaxSimultaneousHighlights},
            {.file = "get-presentation-state", .pointer = "/$defs/request/properties/elementIds/maxItems", .value =
             sz(L::kMaxStateQueryElements)},
            {.file = "set-presentation-state", .pointer = "/$defs/request/properties/changes/minItems", .value = sz(L::kMinChangesPerRequest)},
            {.file = "set-presentation-state", .pointer = "/$defs/request/properties/changes/maxItems", .value = sz(L::kMaxChangesPerRequest)},
            {.file = "set-presentation-state", .pointer = "/$defs/response/properties/results/maxItems", .value = sz(L::kMaxChangesPerRequest)},
            {.file = "get-operation-status", .pointer = "/$defs/response/oneOf/0/properties/results/maxItems", .value =
             sz(L::kMaxChangesPerRequest)},
            {.file = "get-lifecycle-status", .pointer = "/$defs/response/oneOf/0/properties/nonTerminalOperations/maximum", .value =
             sz(L::kMaxNonTerminalOperations)},
            {.file = "perform-presentation-action", .pointer = "/$defs/request/properties/arguments/properties/durationMs/minimum", .value =
             L::kMinDurationMs},
            {.file = "perform-presentation-action", .pointer = "/$defs/request/properties/arguments/properties/durationMs/maximum", .value =
             L::kMaxDurationMs},
            {.file = "common", .pointer = "/$defs/timeoutMs/minimum", .value = L::kMinTimeoutMs},
            {.file = "common", .pointer = "/$defs/timeoutMs/maximum", .value = L::kMaxTimeoutMs},
            {.file = "common", .pointer = "/$defs/schemaRevision/minimum", .value = L::kMinSchemaNumber},
            {.file = "common", .pointer = "/$defs/schemaRevision/maximum", .value = L::kMaxSchemaNumber},
            {.file = "common", .pointer = "/$defs/schemaGeneration/minimum", .value = L::kMinSchemaNumber},
            {.file = "common", .pointer = "/$defs/schemaGeneration/maximum", .value = L::kMaxSchemaNumber},
            {.file = "common", .pointer = "/$defs/apiVersionV1/properties/major/const", .value = static_cast<std::int64_t>(kApiVersion.major)},
        }};
        const auto documentFor = [&set](const std::string& file) -> const json* {
            if (file == "common") {
                return &set.common;
            }
            if (file == "element") {
                return &set.element;
            }
            if (file == "state") {
                return &set.state;
            }
            if (file == "event") {
                return &set.event;
            }
            const auto it = set.operations.find(file);
            return it == set.operations.end() ? nullptr : &it->second;
        };
        for (const BoundRow& bound : bounds) {
            const std::string where = std::string(bound.file) + "#" + bound.pointer;
            const json* document = documentFor(bound.file);
            const json::json_pointer pointer{std::string(bound.pointer)};
            if (document == nullptr || !document->contains(pointer)) {
                mismatch(where, "missing; expected " + std::to_string(bound.value));
                continue;
            }
            const json& found = document->at(pointer);
            if (!found.is_number_integer() || found.get<std::int64_t>() != bound.value) {
                mismatch(where, "expected " + std::to_string(bound.value) + ", found " + found.dump());
            }
        }
    }
    return out;
}

// ------------------------------------------------------------------------------
// Test data
// ------------------------------------------------------------------------------

// PD15: base-26 letters (0 -> "a", 25 -> "z", 26 -> "aa"), so generated identifiers carry no digit and stay clear of
// rules 1 to 4.
std::string letterName(std::size_t index)
{
    std::string name;
    std::size_t n = index + 1;
    while (n > 0) {
        --n;
        name.insert(name.begin(), static_cast<char>('a' + static_cast<int>(n % 26)));
        n /= 26;
    }
    return name;
}

// A valid control element: filter.cutoff_control, highlight only.
ElementDefinition validControlElement()
{
    ElementDefinition d;
    d.elementId = "filter.cutoff_control";
    d.type = ElementType::Control;
    d.label = "Cutoff";
    d.actions.push_back(ActionType::Highlight);
    return d;
}

// A valid capabilities response payload: highlighting with demo_focus, the six editor-independent operations of
// FR-043.
PresentationCapabilities validCapabilitiesBase()
{
    PresentationCapabilities c;
    c.pluginId = "presentation_fixture";
    c.capabilities.addCapability(Capability::TabSelection);
    c.capabilities.addCapability(Capability::Highlighting);
    c.highlightStyles.emplace_back("demo_focus");
    c.maxHighlights = 4;
    c.editorIndependentOperations.push_back(PresentationOperation::NegotiatePresentationVersion);
    c.editorIndependentOperations.push_back(PresentationOperation::GetPresentationCapabilities);
    c.editorIndependentOperations.push_back(PresentationOperation::GetLifecycleStatus);
    c.editorIndependentOperations.push_back(PresentationOperation::GetPresentationSchema);
    c.editorIndependentOperations.push_back(PresentationOperation::GetOperationStatus);
    c.editorIndependentOperations.push_back(PresentationOperation::CancelOperation);
    return c;
}

// The one valid base schema of Presentation_SchemaDocumentRules (plan 3.3): a top-level tab pair with one default, a
// nested tab pair under main.b_tab with one default, a panel with default.expanded, a popup, a control with highlight
// and a tooltip with its parent; capabilities exactly those its actions need (Highlighting among them); the style
// demo_focus; actionTypes the union of the elements' actions.
PresentationSchema validSchemaBase()
{
    const auto element = [](const std::string& id, ElementType type, const std::string& label,
                            const std::vector<ActionType>& actions) {
        ElementDefinition d;
        d.elementId = id;
        d.type = type;
        d.label = label;
        d.actions = actions;
        return d;
    };
    const auto selectedByDefault = [] {
        ElementDefault def;
        def.selected = true;
        return def;
    };

    PresentationSchema s;
    s.pluginId = "presentation_fixture";
    s.schemaRevision = 1;
    s.schemaGeneration = 1;

    ElementDefinition aTab = element("main.a_tab", ElementType::Tab, "A", {ActionType::Select});
    aTab.defaultState = selectedByDefault();
    s.elements.push_back(aTab);
    s.elements.push_back(element("main.b_tab", ElementType::Tab, "B", {ActionType::Select}));

    ElementDefinition cTab = element("advanced.c_tab", ElementType::Tab, "C", {ActionType::Select});
    cTab.parent = std::string("main.b_tab");
    cTab.defaultState = selectedByDefault();
    s.elements.push_back(cTab);
    ElementDefinition dTab = element("advanced.d_tab", ElementType::Tab, "D", {ActionType::Select});
    dTab.parent = std::string("main.b_tab");
    s.elements.push_back(dTab);

    ElementDefinition panel =
        element("main.routing_panel", ElementType::Panel, "Routing", {ActionType::Expand, ActionType::Collapse});
    ElementDefault expanded;
    expanded.expanded = true;
    panel.defaultState = expanded;
    s.elements.push_back(panel);

    s.elements.push_back(
        element("main.waveform_popup", ElementType::Popup, "Waveform", {ActionType::Open, ActionType::Close}));
    s.elements.push_back(element("main.cutoff_control", ElementType::Control, "Cutoff", {ActionType::Highlight}));

    ElementDefinition tooltip =
        element("main.cutoff_control.tooltip", ElementType::Tooltip, "Cutoff help", {ActionType::ShowTooltip});
    tooltip.parent = std::string("main.cutoff_control");
    s.elements.push_back(tooltip);

    s.actionTypes = {ActionType::Select, ActionType::Open,      ActionType::Close,      ActionType::Expand,
                     ActionType::Collapse, ActionType::Highlight, ActionType::ShowTooltip};
    s.capabilities.addCapability(Capability::TabSelection);
    s.capabilities.addCapability(Capability::PopupControl);
    s.capabilities.addCapability(Capability::PanelExpansion);
    s.capabilities.addCapability(Capability::Highlighting);
    s.capabilities.addCapability(Capability::TooltipControl);
    s.highlightStyles.emplace_back("demo_focus");
    return s;
}

// ------------------------------------------------------------------------------
// Assertion helpers
// ------------------------------------------------------------------------------

void requireAccepted(const std::optional<ValidationFailure>& f, std::string_view what)
{
    INFO(what);
    if (f.has_value()) {
        UNSCOPED_INFO("rejected: field " << f->field << ", reason " << f->reason);
    }
    REQUIRE_FALSE(f.has_value());
}

// Rejected as step 1 (invalid_action_arguments) naming `field`, and `reason` when one is given.
void requireRejected(const std::optional<ValidationFailure>& f, std::string_view field, std::string_view what,
                     std::string_view reason = {})
{
    INFO(what);
    REQUIRE(f.has_value());
    const ValidationFailure v = f.value_or(ValidationFailure{});
    CHECK(v.code == ErrorCode::InvalidActionArguments);
    CHECK(v.field == field);
    if (!reason.empty()) {
        CHECK(v.reason == reason);
    }
}

} // namespace

// ==============================================================================
// 1. Identifier grammar (FR-002, FR-063, SC-004)
// ==============================================================================

TEST_CASE("Presentation_IdentifierGrammar", "[presentation]")
{
    const json fixture = readJsonFile("fixtures/identifiers.json");
    REQUIRE(fixture.at("fixtureVersion") == json(1));

    // The fixture stores the section sign as a JSON escape; parsed, it is U+00A7 in UTF-8 (0xC2 0xA7). The literal
    // is split so that "3" is not read as a third hex digit of the escape.
    const json addendumRule = std::string("addendum \xC2\xA7" "3.1");

    std::size_t addendumCount = 0;
    std::size_t elementCount = 0;
    for (const json& entry : fixture.at("elementIds")) {
        const std::string id = entry.at("id").get<std::string>();
        const bool valid = entry.at("valid").get<bool>();
        const std::string rule = entry.at("rule").get<std::string>();
        INFO(id << " rule: " << rule);
        CHECK(isValidElementId(id) == valid);
        if (entry.at("rule") == addendumRule) {
            ++addendumCount;
        }
        ++elementCount;
    }
    CHECK(elementCount > 0u);
    REQUIRE(addendumCount >= 8u);

    std::size_t segmentCount = 0;
    for (const json& entry : fixture.at("segmentIds")) {
        const std::string id = entry.at("id").get<std::string>();
        const bool valid = entry.at("valid").get<bool>();
        const std::string rule = entry.at("rule").get<std::string>();
        INFO(id << " rule: " << rule);
        CHECK(isValidSegmentId(id) == valid);
        ++segmentCount;
    }
    CHECK(segmentCount > 0u);
}

// ==============================================================================
// 2. Size bounds: every FR-050 row with a helper (15 rows)
// ==============================================================================

TEST_CASE("Presentation_SizeBounds", "[presentation]")
{
    const std::string id128 = std::string(48, 'k') + "." + std::string(48, 'm') + "." + std::string(30, 'n');
    const std::string id129 = std::string(48, 'k') + "." + std::string(48, 'm') + "." + std::string(31, 'n');
    REQUIRE(id128.size() == 128u);
    REQUIRE(id129.size() == 129u);

    const auto actionBase = [] {
        ActionRequest r;
        r.elementId = "filter.cutoff_control";
        r.action = ActionType::Highlight;
        return r;
    };
    const auto changeRequestWith = [](std::size_t count) {
        StateChangeRequest r;
        for (std::size_t i = 0; i < count; ++i) {
            StateChange c;
            c.elementId = "el_" + letterName(i);
            c.property = StateProperty::Highlighted;
            c.value = true;
            r.changes.push_back(c);
        }
        return r;
    };
    const auto errorBase = [] {
        PresentationError e;
        e.code = ErrorCode::ActionExecutionFailed;
        e.message = "failed";
        return e;
    };

    SECTION("element identifier: 128 characters, 8 segments, 48 per segment")
    {
        CHECK(isValidElementId(id128));
        CHECK_FALSE(isValidElementId(id129));
        CHECK_FALSE(isValidElementId(""));
        CHECK(isValidElementId("a.b.c.d.e.f.g.h"));
        CHECK_FALSE(isValidElementId("a.b.c.d.e.f.g.h.i"));
        CHECK(isValidElementId("main." + std::string(48, 'k')));
        CHECK_FALSE(isValidElementId("main." + std::string(49, 'k')));

        ActionRequest r = actionBase();
        r.elementId = id128;
        requireAccepted(validateActionRequest(r), "128-character elementId");
        r.elementId = id129;
        requireRejected(validateActionRequest(r), "elementId", "129-character elementId");
        r.elementId = "a.b.c.d.e.f.g.h";
        requireAccepted(validateActionRequest(r), "8 segments");
        r.elementId = "a.b.c.d.e.f.g.h.i";
        requireRejected(validateActionRequest(r), "elementId", "9 segments");
        r.elementId = "main." + std::string(48, 'k');
        requireAccepted(validateActionRequest(r), "48-character segment");
        r.elementId = "main." + std::string(49, 'k');
        requireRejected(validateActionRequest(r), "elementId", "49-character segment");
        r.elementId = "";
        requireRejected(validateActionRequest(r), "elementId", "empty elementId");
    }

    SECTION("segment identifiers (plugin id, tag, style, reason): 48 characters")
    {
        const std::string seg48(48, 'k');
        const std::string seg49(49, 'k');
        CHECK(isValidSegmentId(seg48));
        CHECK_FALSE(isValidSegmentId(seg49));

        PresentationCapabilities c = validCapabilitiesBase();
        c.pluginId = seg48;
        requireAccepted(validateCapabilities(c), "48-character pluginId");
        c.pluginId = seg49;
        requireRejected(validateCapabilities(c), "pluginId", "49-character pluginId");

        ElementDefinition d = validControlElement();
        d.tags.push_back(seg48);
        requireAccepted(validateElementDefinition(d), "48-character tag");
        d.tags.back() = seg49;
        requireRejected(validateElementDefinition(d), "tags[]", "49-character tag");

        HighlightArguments a;
        a.style = seg48;
        requireAccepted(validateHighlightArguments(a), "48-character style");
        a.style = seg49;
        requireRejected(validateHighlightArguments(a), "arguments.style", "49-character style");

        PresentationError e = errorBase();
        e.reason = seg48;
        requireAccepted(validatePresentationError(e), "48-character reason");
        e.reason = seg49;
        requireRejected(validatePresentationError(e), "reason", "49-character reason");

        PresentationSchema s = validSchemaBase();
        s.highlightStyles.push_back(seg48);
        requireAccepted(validateSchemaDocument(s), "48-character schema style");
        s.highlightStyles.back() = seg49;
        requireRejected(validateSchemaDocument(s), "highlightStyles[]", "49-character schema style");
    }

    SECTION("label: 1 to 64 code points")
    {
        ElementDefinition d = validControlElement();
        d.label = std::string(1, 'L');
        requireAccepted(validateElementDefinition(d), "1-character label");
        d.label = std::string(64, 'L');
        requireAccepted(validateElementDefinition(d), "64-character label");
        d.label = "";
        requireRejected(validateElementDefinition(d), "label", "empty label");
        d.label = std::string(65, 'L');
        requireRejected(validateElementDefinition(d), "label", "65-character label");

        // PD4 / PD17: U+00E9 is two bytes (0xC3 0xA9); 64 code points are 128 bytes and pass, 65 fail.
        const auto accented = [](std::size_t codePoints) {
            std::string label;
            for (std::size_t i = 0; i < codePoints; ++i) {
                label += "\xC3\xA9";
            }
            return label;
        };
        const auto badEncodingBytes = [](const std::string& label) {
            std::size_t bad = 0;
            for (std::size_t i = 0; i < label.size(); ++i) {
                const auto byte = static_cast<unsigned char>(label[i]);
                const bool ok = (i % 2 == 0) ? (byte == static_cast<unsigned char>(0xC3))
                                             : ((byte & 0xC0) == 0x80);
                if (!ok) {
                    ++bad;
                }
            }
            return bad;
        };
        const std::string label64 = accented(64);
        const std::string label65 = accented(65);
        REQUIRE(label64.size() == 128u);
        REQUIRE(label65.size() == 130u);
        REQUIRE(badEncodingBytes(label64) == 0u);
        REQUIRE(badEncodingBytes(label65) == 0u);

        d.label = label64;
        requireAccepted(validateElementDefinition(d), "64 code points, 128 bytes");
        d.label = label65;
        requireRejected(validateElementDefinition(d), "label", "65 code points, 130 bytes");
    }

    SECTION("description: 512 code points")
    {
        ElementDefinition d = validControlElement();
        d.description = std::string(512, 'd');
        requireAccepted(validateElementDefinition(d), "512-character description");
        d.description = std::string(513, 'd');
        requireRejected(validateElementDefinition(d), "description", "513-character description");
    }

    SECTION("error message: 512 code points")
    {
        PresentationError e = errorBase();
        e.message = std::string(512, 'm');
        requireAccepted(validatePresentationError(e), "512-character message");
        e.message = std::string(513, 'm');
        requireRejected(validatePresentationError(e), "message", "513-character message");
    }

    SECTION("elements in a schema: 4096")
    {
        // Letters-only identifiers; element 0 is the one tab of the top-level group and its default.
        const auto schemaWith = [](std::size_t count) {
            PresentationSchema s;
            s.pluginId = "presentation_fixture";
            for (std::size_t i = 0; i < count; ++i) {
                ElementDefinition d;
                d.elementId = "el_" + letterName(i);
                d.type = (i == 0) ? ElementType::Tab : ElementType::Region;
                d.label = "Element";
                if (i == 0) {
                    ElementDefault def;
                    def.selected = true;
                    d.defaultState = def;
                }
                s.elements.push_back(d);
            }
            return s;
        };
        requireAccepted(validateSchemaDocument(schemaWith(4096)), "4096 elements");
        requireRejected(validateSchemaDocument(schemaWith(4097)), "elements", "4097 elements");
    }

    SECTION("related parameters per element: 16")
    {
        ElementDefinition d = validControlElement();
        for (std::size_t i = 0; i < 16; ++i) {
            d.relatedParameters.push_back("filter.p_" + letterName(i));
        }
        requireAccepted(validateElementDefinition(d), "16 related parameters");
        d.relatedParameters.push_back("filter.p_" + letterName(16));
        requireRejected(validateElementDefinition(d), "relatedParameters", "17 related parameters");
    }

    SECTION("tags per element: 16")
    {
        ElementDefinition d = validControlElement();
        for (std::size_t i = 0; i < 16; ++i) {
            d.tags.push_back("tag_" + letterName(i));
        }
        requireAccepted(validateElementDefinition(d), "16 tags");
        d.tags.push_back("tag_" + letterName(16));
        requireRejected(validateElementDefinition(d), "tags", "17 tags");
    }

    SECTION("highlight styles: 16")
    {
        PresentationCapabilities c = validCapabilitiesBase();   // demo_focus plus 15 more
        for (std::size_t i = 0; i < 15; ++i) {
            c.highlightStyles.push_back("style_" + letterName(i));
        }
        REQUIRE(c.highlightStyles.size() == 16u);
        requireAccepted(validateCapabilities(c), "16 styles");
        c.highlightStyles.push_back("style_" + letterName(15));
        requireRejected(validateCapabilities(c), "highlightStyles", "17 styles");
    }

    SECTION("simultaneous highlights: 1 to 32")
    {
        PresentationCapabilities c = validCapabilitiesBase();
        c.maxHighlights = 1;
        requireAccepted(validateCapabilities(c), "maxHighlights 1");
        c.maxHighlights = 32;
        requireAccepted(validateCapabilities(c), "maxHighlights 32");
        c.maxHighlights = 0;
        requireRejected(validateCapabilities(c), "maxHighlights", "maxHighlights 0");
        c.maxHighlights = 33;
        requireRejected(validateCapabilities(c), "maxHighlights", "maxHighlights 33");
    }

    SECTION("elements in a state query subset: 4096")
    {
        StateQuery q;
        requireAccepted(validateStateQuery(q), "absent subset");
        std::vector<std::string> ids;
        ids.reserve(4096);
        for (std::size_t i = 0; i < 4096; ++i) {
            ids.emplace_back("el_" + letterName(i));
        }
        q.elementIds = ids;
        requireAccepted(validateStateQuery(q), "4096 identifiers");
        ids.push_back("el_" + letterName(4096));
        q.elementIds = ids;
        requireRejected(validateStateQuery(q), "elementIds", "4097 identifiers");
    }

    SECTION("changes in one set_presentation_state: 1 to 64")
    {
        requireAccepted(validateStateChangeRequest(changeRequestWith(1)), "1 change");
        requireAccepted(validateStateChangeRequest(changeRequestWith(64)), "64 changes");
        requireRejected(validateStateChangeRequest(changeRequestWith(0)), "changes", "0 changes");
        requireRejected(validateStateChangeRequest(changeRequestWith(65)), "changes", "65 changes");

        // FR-015: selected takes only true; a tab is deselected by selecting another.
        StateChangeRequest r;
        StateChange c;
        c.elementId = "main.a_tab";
        c.property = StateProperty::Selected;
        c.value = true;
        r.changes.push_back(c);
        requireAccepted(validateStateChangeRequest(r), "selected = true");
        r.changes.back().value = false;
        requireRejected(validateStateChangeRequest(r), "changes[].value", "selected = false", "selected_only_true");
    }

    SECTION("durationMs: 1 to 600000")
    {
        HighlightArguments a;
        requireAccepted(validateHighlightArguments(a), "no arguments");
        a.durationMs = 1;
        requireAccepted(validateHighlightArguments(a), "durationMs 1");
        a.durationMs = 600000;
        requireAccepted(validateHighlightArguments(a), "durationMs 600000");
        a.durationMs = 0;
        requireRejected(validateHighlightArguments(a), "arguments.durationMs", "durationMs 0");
        a.durationMs = 600001;
        requireRejected(validateHighlightArguments(a), "arguments.durationMs", "durationMs 600001");
    }

    SECTION("timeoutMs: 1 to 60000")
    {
        for (const std::int64_t value : {std::int64_t{1}, std::int64_t{60000}}) {
            INFO("timeoutMs " << value);
            ActionRequest r = actionBase();
            r.timeoutMs = value;
            requireAccepted(validateActionRequest(r), "validateActionRequest");
            StateChangeRequest s = changeRequestWith(1);
            s.timeoutMs = value;
            requireAccepted(validateStateChangeRequest(s), "validateStateChangeRequest");
            OperationOptions o;
            o.timeoutMs = value;
            requireAccepted(validateOperationOptions(o), "validateOperationOptions");
        }
        for (const std::int64_t value : {std::int64_t{0}, std::int64_t{60001}}) {
            INFO("timeoutMs " << value);
            ActionRequest r = actionBase();
            r.timeoutMs = value;
            requireRejected(validateActionRequest(r), "timeoutMs", "validateActionRequest");
            StateChangeRequest s = changeRequestWith(1);
            s.timeoutMs = value;
            requireRejected(validateStateChangeRequest(s), "timeoutMs", "validateStateChangeRequest");
            OperationOptions o;
            o.timeoutMs = value;
            requireRejected(validateOperationOptions(o), "timeoutMs", "validateOperationOptions");
        }
    }

    SECTION("schemaRevision and schemaGeneration: 1 to 2^31 - 1")
    {
        constexpr std::int64_t kTop = 2147483647;
        for (const std::int64_t value : {std::int64_t{1}, kTop}) {
            INFO("value " << value);
            PresentationSchema s = validSchemaBase();
            s.schemaRevision = value;
            s.schemaGeneration = value;
            requireAccepted(validateSchemaDocument(s), "validateSchemaDocument");
            ActionRequest r = actionBase();
            r.schemaRevision = value;
            r.schemaGeneration = value;
            requireAccepted(validateActionRequest(r), "validateActionRequest");
            StateChangeRequest c = changeRequestWith(1);
            c.schemaRevision = value;
            c.schemaGeneration = value;
            requireAccepted(validateStateChangeRequest(c), "validateStateChangeRequest");
        }
        for (const std::int64_t value : {std::int64_t{0}, kTop + 1}) {
            INFO("value " << value);
            PresentationSchema s = validSchemaBase();
            s.schemaRevision = value;
            requireRejected(validateSchemaDocument(s), "schemaRevision", "validateSchemaDocument revision");
            s = validSchemaBase();
            s.schemaGeneration = value;
            requireRejected(validateSchemaDocument(s), "schemaGeneration", "validateSchemaDocument generation");

            ActionRequest r = actionBase();
            r.schemaRevision = value;
            requireRejected(validateActionRequest(r), "schemaRevision", "validateActionRequest revision");
            r = actionBase();
            r.schemaGeneration = value;
            requireRejected(validateActionRequest(r), "schemaGeneration", "validateActionRequest generation");

            StateChangeRequest c = changeRequestWith(1);
            c.schemaRevision = value;
            requireRejected(validateStateChangeRequest(c), "schemaRevision", "validateStateChangeRequest revision");
            c = changeRequestWith(1);
            c.schemaGeneration = value;
            requireRejected(validateStateChangeRequest(c), "schemaGeneration",
                            "validateStateChangeRequest generation");
        }
    }
}

// ==============================================================================
// 3. Schema-document rules (FR-007, FR-026; SR-1): 15 schema mutations, 5 element-level, 2 capability
// ==============================================================================

TEST_CASE("Presentation_SchemaDocumentRules", "[presentation]")
{
    // Positive control: the base passes, and so does each of its elements on its own.
    const PresentationSchema base = validSchemaBase();
    REQUIRE_FALSE(validateSchemaDocument(base));
    for (const ElementDefinition& d : base.elements) {
        requireAccepted(validateElementDefinition(d), d.elementId);
    }
    REQUIRE_FALSE(validateCapabilities(validCapabilitiesBase()));

    const auto elementNamed = [](PresentationSchema& s, std::string_view id) -> ElementDefinition& {
        std::size_t i = 0;
        while (i < s.elements.size() && s.elements[i].elementId != id) {
            ++i;
        }
        REQUIRE(i < s.elements.size());
        return s.elements[i];
    };

    PresentationSchema s = base;

    SECTION("duplicate identifier")
    {
        s.elements.push_back(elementNamed(s, "main.cutoff_control"));
        requireRejected(validateSchemaDocument(s), "elements[].id", "duplicate id", "duplicate");
    }

    SECTION("parent not in the schema")
    {
        elementNamed(s, "main.cutoff_control.tooltip").parent = std::string("main.missing_control");
        requireRejected(validateSchemaDocument(s), "elements[].parent", "unknown parent", "unknown_parent");
    }

    SECTION("parent cycle between two panels")
    {
        ElementDefinition first;
        first.elementId = "main.first_panel";
        first.type = ElementType::Panel;
        first.label = "First";
        first.parent = std::string("main.second_panel");
        ElementDefinition second;
        second.elementId = "main.second_panel";
        second.type = ElementType::Panel;
        second.label = "Second";
        second.parent = std::string("main.first_panel");
        s.elements.push_back(first);
        s.elements.push_back(second);
        requireRejected(validateSchemaDocument(s), "elements[].parent", "a -> b -> a", "cycle");
    }

    SECTION("self-parent")
    {
        ElementDefinition& panel = elementNamed(s, "main.routing_panel");
        panel.parent = panel.elementId;
        requireRejected(validateSchemaDocument(s), "parent", "self-parent (schema)", "self_parent");
        requireRejected(validateElementDefinition(panel), "parent", "self-parent (element)", "self_parent");
    }

    SECTION("nested tab group with no default")
    {
        elementNamed(s, "advanced.c_tab").defaultState.reset();
        requireRejected(validateSchemaDocument(s), "elements[].default.selected", "zero defaults",
                        "no_group_default");
    }

    SECTION("top-level tab group with two defaults")
    {
        ElementDefault def;
        def.selected = true;
        elementNamed(s, "main.b_tab").defaultState = def;
        requireRejected(validateSchemaDocument(s), "elements[].default.selected", "two defaults",
                        "multiple_group_defaults");
    }

    SECTION("advertised action without its capability")
    {
        CapabilitySet withoutPopupControl;
        withoutPopupControl.addCapability(Capability::TabSelection);
        withoutPopupControl.addCapability(Capability::PanelExpansion);
        withoutPopupControl.addCapability(Capability::Highlighting);
        withoutPopupControl.addCapability(Capability::TooltipControl);
        s.capabilities = withoutPopupControl;
        requireRejected(validateSchemaDocument(s), "capabilities", "popup open without popup_control",
                        "missing_for_action");
    }

    SECTION("actionTypes missing one action of the union")
    {
        s.actionTypes.pop_back();   // ShowTooltip
        requireRejected(validateSchemaDocument(s), "actionTypes", "missing show_tooltip", "not_union");
    }

    SECTION("actionTypes with an action no element has")
    {
        s.actionTypes.push_back(ActionType::ScrollTo);
        requireRejected(validateSchemaDocument(s), "actionTypes", "extra scroll_to", "not_union");
    }

    SECTION("duplicate highlight style")
    {
        s.highlightStyles.emplace_back("demo_focus");
        requireRejected(validateSchemaDocument(s), "highlightStyles[]", "duplicate style (schema)", "duplicate");

        PresentationCapabilities c = validCapabilitiesBase();
        c.highlightStyles.emplace_back("demo_focus");
        requireRejected(validateCapabilities(c), "highlightStyles[]", "duplicate style (capabilities)", "duplicate");
    }

    SECTION("highlighting declared without demo_focus")
    {
        s.highlightStyles.clear();
        s.highlightStyles.emplace_back("soft_glow");
        requireRejected(validateSchemaDocument(s), "highlightStyles", "no demo_focus (schema)",
                        "missing_demo_focus");

        PresentationCapabilities c = validCapabilitiesBase();
        c.highlightStyles.clear();
        c.highlightStyles.emplace_back("soft_glow");
        requireRejected(validateCapabilities(c), "highlightStyles", "no demo_focus (capabilities)",
                        "missing_demo_focus");
    }

    SECTION("select on a control")
    {
        ElementDefinition& control = elementNamed(s, "main.cutoff_control");
        control.actions.push_back(ActionType::Select);
        requireRejected(validateSchemaDocument(s), "actions[]", "select on a control (schema)",
                        "not_allowed_for_type");
        requireRejected(validateElementDefinition(control), "actions[]", "select on a control (element)",
                        "not_allowed_for_type");
    }

    SECTION("duplicate action")
    {
        ElementDefinition& control = elementNamed(s, "main.cutoff_control");
        control.actions.push_back(ActionType::Highlight);
        requireRejected(validateSchemaDocument(s), "actions[]", "duplicate action (schema)", "duplicate");
        requireRejected(validateElementDefinition(control), "actions[]", "duplicate action (element)", "duplicate");
    }

    SECTION("default.expanded on a tab")
    {
        ElementDefinition& tab = elementNamed(s, "main.a_tab");
        ElementDefault def;
        def.selected = true;
        def.expanded = true;
        tab.defaultState = def;
        requireRejected(validateSchemaDocument(s), "default.expanded", "expanded on a tab (schema)", "wrong_type");
        requireRejected(validateElementDefinition(tab), "default.expanded", "expanded on a tab (element)",
                        "wrong_type");
    }

    SECTION("default.selected on a panel")
    {
        ElementDefinition& panel = elementNamed(s, "main.routing_panel");
        ElementDefault def;
        def.expanded = true;
        def.selected = true;
        panel.defaultState = def;
        requireRejected(validateSchemaDocument(s), "default.selected", "selected on a panel (schema)", "wrong_type");
        requireRejected(validateElementDefinition(panel), "default.selected", "selected on a panel (element)",
                        "wrong_type");
    }
}

// ==============================================================================
// 4. Version negotiation (FR-013; the nine rows of FR-060)
// ==============================================================================

TEST_CASE("Presentation_VersionNegotiation", "[presentation]")
{
    const auto version = [](std::uint32_t majorPart, std::uint32_t minorPart) {
        ApiVersion v;
        v.major = majorPart;
        v.minor = minorPart;
        return v;
    };
    const auto range = [](ApiVersion low, ApiVersion high) {
        VersionRange r;
        r.min = low;
        r.max = high;
        return r;
    };
    const auto text = [](ApiVersion v) {
        return "{" + std::to_string(v.major) + "," + std::to_string(v.minor) + "}";
    };
    const auto expectAgreed = [&](const VersionRange& host, ApiVersion plugin, ApiVersion agreed) {
        INFO("host " << text(host.min) << ".." << text(host.max) << ", plugin " << text(plugin) << " -> "
                     << text(agreed));
        const NegotiationOutcome o = negotiateVersion(host, plugin);
        CHECK_FALSE(o.error.has_value());
        REQUIRE(o.agreed.has_value());
        CHECK(o.agreed->major == agreed.major);
        CHECK(o.agreed->minor == agreed.minor);
    };
    const auto expectUnsupported = [&](const VersionRange& host, ApiVersion plugin) {
        INFO("host " << text(host.min) << ".." << text(host.max) << ", plugin " << text(plugin)
                     << " -> unsupported_api_version");
        const NegotiationOutcome o = negotiateVersion(host, plugin);
        CHECK_FALSE(o.agreed.has_value());
        REQUIRE(o.error.has_value());
        CHECK(*o.error == ErrorCode::UnsupportedApiVersion);
        CHECK(o.pluginVersion.major == plugin.major);   // carrying P
        CHECK(o.pluginVersion.minor == plugin.minor);
    };

    expectAgreed(range(version(0, 1), version(0, 1)), version(0, 1), version(0, 1));
    expectAgreed(range(version(0, 0), version(0, 0)), version(0, 1), version(0, 0));   // host maximum below P
    expectAgreed(range(version(0, 0), version(0, 5)), version(0, 1), version(0, 1));
    expectUnsupported(range(version(0, 2), version(0, 5)), version(0, 1));              // P minor below host minimum
    expectAgreed(range(version(0, 3), version(1, 2)), version(0, 7), version(0, 7));   // range across majors
    expectAgreed(range(version(0, 3), version(1, 2)), version(1, 5), version(1, 2));
    expectUnsupported(range(version(0, 3), version(1, 2)), version(0, 1));
    expectUnsupported(range(version(1, 0), version(1, 3)), version(0, 1));              // different major

    // v1 (FR-071): the four examples of presentation-api.md "Versioning" restated for the 1.0 plugin, and a host that
    // offers major 0 only.
    CHECK(kApiVersion == version(1, 0));
    expectUnsupported(range(version(1, 2), version(1, 5)), kApiVersion);             // P minor below host minimum
    expectAgreed(range(version(0, 3), version(2, 2)), kApiVersion, version(1, 0));   // P major inside the range
    expectAgreed(range(version(0, 3), version(1, 2)), kApiVersion, version(1, 0));   // P major the host's maximum
    expectUnsupported(range(version(1, 3), version(2, 2)), kApiVersion);             // P major the host's minimum
    expectUnsupported(range(version(0, 1), version(0, 9)), kApiVersion);             // FR-071: major 0 only

    {
        INFO("host {0,5}..{0,2} (inverted) -> invalid_action_arguments");
        const NegotiationOutcome o = negotiateVersion(range(version(0, 5), version(0, 2)), version(0, 1));
        CHECK_FALSE(o.agreed.has_value());
        REQUIRE(o.error.has_value());
        CHECK(*o.error == ErrorCode::InvalidActionArguments);
    }

    CHECK(validateVersionRange(range(version(0, 5), version(0, 2))).has_value());
    CHECK_FALSE(validateVersionRange(range(version(0, 1), version(0, 1))).has_value());
}

// ==============================================================================
// 5. Operation status machine (FR-030)
// ==============================================================================

TEST_CASE("Presentation_OperationStatusMachine", "[presentation]")
{
    // Rows: from; columns: to; both in enum order accepted, pending, completed, failed, cancelled.
    constexpr std::array<std::array<bool, 5>, 5> kAllowed{{
        {{false, true, true, true, true}},       // accepted -> pending | completed | failed | cancelled
        {{false, false, true, true, true}},      // pending -> completed | failed | cancelled
        {{false, false, false, false, false}},   // completed: terminal
        {{false, false, false, false, false}},   // failed: terminal
        {{false, false, false, false, false}},   // cancelled: terminal
    }};
    std::size_t allowedCount = 0;
    for (std::size_t from = 0; from < 5; ++from) {
        for (std::size_t to = 0; to < 5; ++to) {
            INFO("from " << from << " to " << to);
            CHECK(isValidStatusTransition(static_cast<OperationStatus>(from), static_cast<OperationStatus>(to)) ==
                  kAllowed[from][to]);
            if (kAllowed[from][to]) {
                ++allowedCount;
            }
        }
    }
    REQUIRE(allowedCount == 7u);

    CHECK(isValidInitialStatus(OperationStatus::Accepted));
    CHECK(isValidInitialStatus(OperationStatus::Pending));
    CHECK(isValidInitialStatus(OperationStatus::Completed));
    CHECK(isValidInitialStatus(OperationStatus::Failed));
    CHECK_FALSE(isValidInitialStatus(OperationStatus::Cancelled));
}

// ==============================================================================
// 6. Type-to-action table (FR-006) and the capability of each action (FR-009)
// ==============================================================================

TEST_CASE("Presentation_TypeActionTable", "[presentation]")
{
    // An independent literal copy of FR-006. Columns: select, open, close, expand, collapse, highlight,
    // clear_highlight, show_tooltip, hide_tooltip, scroll_to.
    constexpr std::array<std::array<bool, 10>, 8> kAllowed{{
        {{true, false, false, false, false, true, true, false, false, true}},    // tab
        {{false, true, true, false, false, true, true, false, false, true}},    // popup
        {{false, true, true, true, true, true, true, false, false, true}},      // panel
        {{false, false, false, true, true, true, true, false, false, true}},    // section
        {{false, false, false, false, false, true, true, false, false, true}},  // control
        {{false, false, false, false, false, false, false, true, true, false}}, // tooltip
        {{false, false, false, false, false, true, true, false, false, true}},  // scroll_container
        {{false, false, false, false, false, true, true, false, false, true}},  // region
    }};
    // FR-009, by action; open / close on a panel need panel_expansion instead (handled below).
    constexpr std::array<Capability, 10> kCapabilityOfAction{
        Capability::TabSelection,   Capability::PopupControl,   Capability::PopupControl,
        Capability::PanelExpansion, Capability::PanelExpansion, Capability::Highlighting,
        Capability::Highlighting,   Capability::TooltipControl, Capability::TooltipControl,
        Capability::ScrollToElement};

    std::size_t allowedCount = 0;
    for (std::size_t t = 0; t < 8; ++t) {
        for (std::size_t a = 0; a < 10; ++a) {
            const auto type = static_cast<ElementType>(t);
            const auto action = static_cast<ActionType>(a);
            INFO("type " << t << " action " << a);
            CHECK(isActionAllowedForType(type, action) == kAllowed[t][a]);
            const std::optional<Capability> capability = capabilityForAction(type, action);
            if (kAllowed[t][a]) {
                ++allowedCount;
                Capability expected = kCapabilityOfAction[a];
                if (type == ElementType::Panel && (action == ActionType::Open || action == ActionType::Close)) {
                    expected = Capability::PanelExpansion;
                }
                REQUIRE(capability.has_value());
                CHECK(*capability == expected);
            } else {
                CHECK_FALSE(capability.has_value());
            }
        }
    }
    REQUIRE(allowedCount == 32u);
}

// ==============================================================================
// 7. Name tables (FR-025)
// ==============================================================================

TEST_CASE("Presentation_NameTables", "[presentation]")
{
    const auto checkTable = [](auto tag, std::size_t expectedCount, std::string_view enumName) {
        using E = decltype(tag);
        const auto& names = WireNameTable<E>::kNames;
        INFO(enumName);
        CHECK(names.size() == expectedCount);
        std::size_t duplicates = 0;
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto value = static_cast<E>(i);
            INFO("value " << i << " name " << names[i]);
            CHECK(toWireName(value) == names[i]);
            CHECK(parseWireName<E>(toWireName(value)) == std::optional<E>(value));
            for (std::size_t j = i + 1; j < names.size(); ++j) {
                if (names[i] == names[j]) {
                    ++duplicates;
                }
            }
        }
        CHECK(duplicates == 0u);
        CHECK_FALSE(parseWireName<E>("").has_value());
        CHECK_FALSE(parseWireName<E>("unknown").has_value());
        CHECK(toWireName(static_cast<E>(255)).empty());
    };

    checkTable(ElementType{}, 8, "ElementType");
    checkTable(ActionType{}, 10, "ActionType");
    checkTable(Capability{}, 10, "Capability");
    checkTable(EventType{}, 6, "EventType");
    checkTable(OperationStatus{}, 5, "OperationStatus");
    checkTable(ErrorCode{}, 10, "ErrorCode");
    checkTable(StateProperty{}, 5, "StateProperty");
    checkTable(OperationKind{}, 4, "OperationKind");
    checkTable(ChangeOutcome{}, 3, "ChangeOutcome");
    checkTable(PresentationOperation{}, 11, "PresentationOperation");
    checkTable(ErrorDisposition{}, 7, "ErrorDisposition");
}

// ==============================================================================
// 8. Error dispositions (FR-048)
// ==============================================================================

TEST_CASE("Presentation_ErrorDispositions", "[presentation]")
{
    // A literal copy of the FR-048 table, in ErrorCode order.
    constexpr std::array<ErrorDisposition, 10> kExpected{
        ErrorDisposition::AbortPresentation,              // unsupported_api_version
        ErrorDisposition::Revise,                         // unknown_element
        ErrorDisposition::Revise,                         // unsupported_action
        ErrorDisposition::Revise,                         // invalid_action_arguments
        ErrorDisposition::RetryAfterEditorOpens,          // editor_unavailable
        ErrorDisposition::RetryAfterAvailableElseRevise,  // element_unavailable
        ErrorDisposition::RetryOnceThenAbortScene,        // action_execution_failed
        ErrorDisposition::RetryOnceThenAbortScene,        // operation_timeout
        ErrorDisposition::NoAction,                       // operation_cancelled
        ErrorDisposition::RefetchSchemaThenRetry,         // schema_revision_mismatch
    };
    for (std::size_t i = 0; i < kExpected.size(); ++i) {
        INFO("error code " << i);
        CHECK(defaultDisposition(static_cast<ErrorCode>(i)) == kExpected[i]);
    }
}

// ==============================================================================
// 9. Error precedence (FR-029)
// ==============================================================================

TEST_CASE("Presentation_ErrorPrecedence", "[presentation]")
{
    // Steps 1 to 8 in order (spec FR-029 table).
    constexpr std::array<ErrorCode, 8> kStepCodes{
        ErrorCode::InvalidActionArguments,   // 1 shape and bounds
        ErrorCode::EditorUnavailable,        // 2 an editor exists
        ErrorCode::SchemaRevisionMismatch,   // 3 guards
        ErrorCode::UnknownElement,           // 4 element known
        ErrorCode::UnsupportedAction,        // 5 action advertised
        ErrorCode::InvalidActionArguments,   // 6 argument values
        ErrorCode::ElementUnavailable,       // 7 element available
        ErrorCode::ActionExecutionFailed,    // 8 capacity
    };
    for (std::size_t i = 0; i < kStepCodes.size(); ++i) {
        INFO("step " << (i + 1));
        CHECK(errorCodeForCheckStep(static_cast<CheckStep>(i + 1)) == kStepCodes[i]);
    }

    CHECK_FALSE(firstFailedCheckStep(0).has_value());
    for (unsigned mask = 1; mask <= 255; ++mask) {
        unsigned lowestBit = 0;
        while (((mask >> lowestBit) & 1u) == 0u) {
            ++lowestBit;
        }
        const auto expected = static_cast<CheckStep>(lowestBit + 1);
        const std::optional<CheckStep> found = firstFailedCheckStep(static_cast<std::uint8_t>(mask));
        INFO("mask " << mask);
        CHECK(found == std::optional<CheckStep>(expected));
    }

    // Two step-1 failures at once (an over-long elementId and an out-of-range timeoutMs): one error, the earlier
    // check's field.
    ActionRequest r;
    r.elementId = std::string(48, 'k') + "." + std::string(48, 'm') + "." + std::string(31, 'n');
    REQUIRE(r.elementId.size() == 129u);
    r.action = ActionType::Highlight;
    r.timeoutMs = 0;
    requireRejected(validateActionRequest(r), "elementId", "129-character elementId and timeoutMs 0");
}

// ==============================================================================
// 10. Tooltip parent (FR-005, FR-007)
// ==============================================================================

TEST_CASE("Presentation_TooltipParent", "[presentation]")
{
    ElementDefinition tooltip;
    tooltip.elementId = "filter.cutoff_control.tooltip";
    tooltip.type = ElementType::Tooltip;
    tooltip.label = "Cutoff help";
    tooltip.actions.push_back(ActionType::ShowTooltip);
    tooltip.actions.push_back(ActionType::HideTooltip);
    requireRejected(validateElementDefinition(tooltip), "parent", "tooltip without parent", "missing");

    tooltip.parent = std::string("filter.cutoff_control");
    requireAccepted(validateElementDefinition(tooltip), "tooltip with parent");

    const ElementDefinition control = validControlElement();
    REQUIRE_FALSE(control.parent.has_value());
    requireAccepted(validateElementDefinition(control), "control without parent");
}

// ==============================================================================
// 11. Every helper allocates nothing (FR-026)
// ==============================================================================

TEST_CASE("Presentation_HelpersAllocateNothing", "[presentation]")
{
    // Every input is built before the scope.
    const auto version = [](std::uint32_t majorPart, std::uint32_t minorPart) {
        ApiVersion v;
        v.major = majorPart;
        v.minor = minorPart;
        return v;
    };
    VersionRange rangeValid;
    rangeValid.min = version(1, 0);
    rangeValid.max = version(1, 5);
    VersionRange rangeInvalid;
    rangeInvalid.min = version(0, 5);
    rangeInvalid.max = version(0, 2);

    const ElementDefinition elementValid = validControlElement();
    ElementDefinition elementInvalid;   // a tooltip without its parent
    elementInvalid.elementId = "filter.cutoff_control.tooltip";
    elementInvalid.type = ElementType::Tooltip;
    elementInvalid.label = "Cutoff help";
    elementInvalid.actions.push_back(ActionType::ShowTooltip);

    const PresentationSchema schemaValid = validSchemaBase();
    PresentationSchema schemaInvalid = validSchemaBase();   // a duplicate identifier
    schemaInvalid.elements.push_back(schemaInvalid.elements.back());

    const PresentationCapabilities capabilitiesValid = validCapabilitiesBase();
    PresentationCapabilities capabilitiesInvalid = validCapabilitiesBase();
    capabilitiesInvalid.highlightStyles.emplace_back("demo_focus");

    StateQuery queryValid;
    queryValid.elementIds = std::vector<std::string>{"filter.cutoff_control"};
    StateQuery queryInvalid;
    std::vector<std::string> tooMany;
    tooMany.reserve(4097);
    for (std::size_t i = 0; i < 4097; ++i) {
        tooMany.emplace_back("el_" + letterName(i));
    }
    queryInvalid.elementIds = tooMany;

    ActionRequest actionValid;
    actionValid.elementId = "filter.cutoff_control";
    actionValid.action = ActionType::Highlight;
    HighlightArguments highlightValid;
    highlightValid.style = std::string("demo_focus");
    highlightValid.durationMs = 1000;
    actionValid.arguments = highlightValid;
    actionValid.timeoutMs = 1000;
    ActionRequest actionInvalid = actionValid;
    actionInvalid.elementId = std::string(48, 'k') + "." + std::string(48, 'm') + "." + std::string(31, 'n');

    HighlightArguments highlightInvalid;
    highlightInvalid.durationMs = 0;

    StateChangeRequest changesValid;
    StateChange change;
    change.elementId = "main.a_tab";
    change.property = StateProperty::Selected;
    change.value = true;
    changesValid.changes.push_back(change);
    const StateChangeRequest changesInvalid;   // no change at all

    OperationOptions optionsValid;
    optionsValid.timeoutMs = 1000;
    OperationOptions optionsInvalid;
    optionsInvalid.timeoutMs = 0;

    PresentationError errorValid;
    errorValid.code = ErrorCode::UnknownElement;
    errorValid.message = "unknown element";
    errorValid.elementId = std::string("filter.cutoff_control");
    errorValid.reason = std::string("not_in_schema");
    PresentationError errorInvalid = errorValid;
    errorInvalid.message = std::string(513, 'm');

    CapabilitySet capabilitySet;

    // Results, pre-sized.
    std::array<bool, 16> flags{};
    std::array<std::optional<Capability>, 2> capabilities{};
    std::array<ErrorCode, 2> codes{};
    std::array<std::optional<CheckStep>, 2> steps{};
    std::array<NegotiationOutcome, 2> outcomes{};
    std::array<ErrorDisposition, 2> dispositions{};
    std::array<std::optional<ValidationFailure>, 20> failures{};
    std::array<std::size_t, 3> counts{};
    std::array<std::string_view, 2> wireNames{};
    std::array<std::optional<ElementType>, 2> parsed{};

    // Positive control: the counter is live in this binary.
    std::size_t probeCount = 0;
    {
        const TestHelpers::AllocationScope probe;
        TestHelpers::allocateObservably();
        probeCount = probe.getAllocationCount();
    }

    std::size_t allocationCount = 0;
    {
        const TestHelpers::AllocationScope scope;   // no Catch2 macro runs inside this block

        flags[0] = isValidElementId("filter.cutoff_control");
        flags[1] = isValidElementId("Main.tab");
        flags[2] = isValidSegmentId("demo_focus");
        flags[3] = isValidSegmentId("a.b");
        flags[4] = isActionAllowedForType(ElementType::Tab, ActionType::Select);
        flags[5] = isActionAllowedForType(ElementType::Control, ActionType::Select);
        flags[6] = isValidStatusTransition(OperationStatus::Accepted, OperationStatus::Pending);
        flags[7] = isValidStatusTransition(OperationStatus::Completed, OperationStatus::Pending);
        flags[8] = isValidInitialStatus(OperationStatus::Accepted);
        flags[9] = isValidInitialStatus(OperationStatus::Cancelled);
        flags[10] = detail::presentationSegmentPasses("demo_focus");
        flags[11] = detail::presentationSegmentPasses("knob_117");
        flags[12] = detail::presentationTokenIsDigits("117");
        flags[13] = detail::presentationTokenIsDigits("a1");
        capabilitySet.addCapability(Capability::Highlighting);
        flags[14] = capabilitySet.hasCapability(Capability::Highlighting);
        flags[15] = capabilitySet.hasCapability(Capability::TabSelection);

        capabilities[0] = capabilityForAction(ElementType::Tab, ActionType::Select);
        capabilities[1] = capabilityForAction(ElementType::Control, ActionType::Select);
        codes[0] = errorCodeForCheckStep(CheckStep::ElementKnown);
        codes[1] = errorCodeForCheckStep(CheckStep::Capacity);
        steps[0] = firstFailedCheckStep(0x06);
        steps[1] = firstFailedCheckStep(0x00);
        outcomes[0] = negotiateVersion(rangeValid, kApiVersion);
        outcomes[1] = negotiateVersion(rangeInvalid, kApiVersion);
        dispositions[0] = defaultDisposition(ErrorCode::UnknownElement);
        dispositions[1] = defaultDisposition(ErrorCode::OperationCancelled);

        failures[0] = validateVersionRange(rangeValid);
        failures[1] = validateVersionRange(rangeInvalid);
        failures[2] = validateElementDefinition(elementValid);
        failures[3] = validateElementDefinition(elementInvalid);
        failures[4] = validateSchemaDocument(schemaValid);
        failures[5] = validateSchemaDocument(schemaInvalid);
        failures[6] = validateCapabilities(capabilitiesValid);
        failures[7] = validateCapabilities(capabilitiesInvalid);
        failures[8] = validateStateQuery(queryValid);
        failures[9] = validateStateQuery(queryInvalid);
        failures[10] = validateActionRequest(actionValid);
        failures[11] = validateActionRequest(actionInvalid);
        failures[12] = validateHighlightArguments(highlightValid);
        failures[13] = validateHighlightArguments(highlightInvalid);
        failures[14] = validateStateChangeRequest(changesValid);
        failures[15] = validateStateChangeRequest(changesInvalid);
        failures[16] = validateOperationOptions(optionsValid);
        failures[17] = validateOperationOptions(optionsInvalid);
        failures[18] = validatePresentationError(errorValid);
        failures[19] = validatePresentationError(errorInvalid);

        counts[0] = detail::presentationCodePointCount("caf\xC3\xA9");
        counts[1] = detail::presentationCodePointCount("");
        counts[2] = capabilitySet.capabilityCount();
        wireNames[0] = toWireName(ElementType::Tab);
        wireNames[1] = toWireName(static_cast<ElementType>(255));
        parsed[0] = parseWireName<ElementType>("tab");
        parsed[1] = parseWireName<ElementType>("dropdown");

        allocationCount = scope.getAllocationCount();
    }

    REQUIRE(probeCount >= 1u);
    REQUIRE(allocationCount == 0u);

    // The stored results: each valid input gives the valid answer and each invalid input the invalid one, so the
    // helpers did their work inside the scope.
    const std::array<bool, 16> expectedFlags{true,  false, true, false, true,  false, true, false,
                                             true,  false, true, false, true,  false, true, false};
    for (std::size_t i = 0; i < flags.size(); ++i) {
        INFO("flag " << i);
        CHECK(flags[i] == expectedFlags[i]);
    }
    CHECK(capabilities[0] == std::optional<Capability>(Capability::TabSelection));
    CHECK_FALSE(capabilities[1].has_value());
    CHECK(codes[0] == ErrorCode::UnknownElement);
    CHECK(codes[1] == ErrorCode::ActionExecutionFailed);
    CHECK(steps[0] == std::optional<CheckStep>(CheckStep::EditorExists));
    CHECK_FALSE(steps[1].has_value());
    REQUIRE(outcomes[0].agreed.has_value());
    const ApiVersion agreed0 = outcomes[0].agreed.value_or(ApiVersion{});
    CHECK(agreed0.major == 1u);
    CHECK(agreed0.minor == 0u);
    CHECK_FALSE(outcomes[0].error.has_value());
    CHECK_FALSE(outcomes[1].agreed.has_value());
    CHECK(outcomes[1].error == std::optional<ErrorCode>(ErrorCode::InvalidActionArguments));
    CHECK(dispositions[0] == ErrorDisposition::Revise);
    CHECK(dispositions[1] == ErrorDisposition::NoAction);
    for (std::size_t i = 0; i < failures.size(); ++i) {
        INFO("validator call " << i << (i % 2 == 0 ? " (valid input)" : " (invalid input)"));
        CHECK(failures[i].has_value() == (i % 2 == 1));
    }
    CHECK(counts[0] == 4u);
    CHECK(counts[1] == 0u);
    CHECK(counts[2] == 1u);
    CHECK(wireNames[0] == "tab");
    CHECK(wireNames[1].empty());
    CHECK(parsed[0] == std::optional<ElementType>(ElementType::Tab));
    CHECK_FALSE(parsed[1].has_value());
}

// ==============================================================================
// 12. The header matches the repo's wire schemas (FR-064, SC-003)
// ==============================================================================

TEST_CASE("Presentation_ContractMatchesWireSchema", "[presentation]")
{
    const auto m = compareContractWithWireSchema(loadWireSchemaSet());
    for (const auto& x : m) {
        UNSCOPED_INFO(x.where << ": " << x.detail);
    }
    REQUIRE(m.empty());
}

// ==============================================================================
// 13. The comparison is not vacuous (FR-064)
// ==============================================================================

TEST_CASE("Presentation_ContractComparisonDetectsMismatch", "[presentation]")
{
    WireSchemaSet set = loadWireSchemaSet();
    json common = set.common;
    REQUIRE(common.contains(json::json_pointer("/$defs/elementType/enum")));
    REQUIRE(common.contains(json::json_pointer("/$defs/elementId/maxLength")));
    common["$defs"]["elementType"]["enum"].push_back("dropdown");
    common["$defs"]["elementId"]["maxLength"] = 127;
    set.common = common;

    const auto m = compareContractWithWireSchema(set);
    for (const auto& x : m) {
        UNSCOPED_INFO(x.where << ": " << x.detail);
    }
    REQUIRE(m.size() == 2u);
    const bool firstIsType = m[0].where.find("elementType") != std::string::npos;
    const WireMismatch& typeMismatch = firstIsType ? m[0] : m[1];
    const WireMismatch& idMismatch = firstIsType ? m[1] : m[0];
    CHECK(typeMismatch.where.find("elementType") != std::string::npos);
    CHECK(idMismatch.where.find("elementId") != std::string::npos);
}

}} // namespace KRATE_UNITY_ID
