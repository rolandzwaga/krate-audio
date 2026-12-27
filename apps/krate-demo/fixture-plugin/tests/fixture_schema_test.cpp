// Krate Demo fixture tests: the fixture's presentation schema (specs/krate-demo-phase3 tasks.md T063; plan §7.1 rows
// KrateDemoFixture_GatedSchemaHasNineElements, _SchemaStableWithAndWithoutEditor, _SchemaValidatesAgainstHelpers;
// FR-005, FR-039, FR-103, SC-020; the panel and the scroll container: specs/krate-demo-phase12 plan §3.15, FR-058,
// FR-060; the section: specs/krate-demo-phase17 FR-056, SC-033). Every case reads the schema through FixtureSession's
// typed calls and applies no view mutation, so each holds FixtureDs7DeltaGuard in Ds7Mode::ViolationsOnly (plan §7.1
// column DS7 = 0).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::ActionType;
using Presentation::Capability;
using Presentation::CapabilitySet;
using Presentation::ElementDefinition;
using Presentation::ElementType;
using Presentation::PresentationSchema;

// The five elements of phase 3 FR-004, in FR-004's order, then the three of phase 12 plan §3.15, then
// the section of phase 17 FR-056.
constexpr std::array<std::string_view, 9> kFixtureElementIds{
    "main.controls_tab", "main.about_tab", "controls.mode_popup", "controls.gain_control",
    "controls.gain_control.tooltip", "controls.tone_panel", "about.scroll_area", "about.notes_region",
    "main.header_section"};

// One element: its type and, in add. §4.3 order, exactly the actions it offers. A phase 3 element offers its type's row
// of presentation-api.md:198-207 minus scroll_to (FR-005; plan §7.1 row SchemaValidatesAgainstHelpers, binding); the
// others offer what phase 12 plan §3.15 and phase 17 FR-056 list.
struct ExpectedElement {
    std::string_view elementId;
    ElementType type;
    std::vector<ActionType> actions;
};

std::vector<ExpectedElement> expectedElements() {
    return {
        {.elementId = "main.controls_tab", .type = ElementType::Tab, .actions = {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "main.about_tab", .type = ElementType::Tab, .actions = {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "controls.mode_popup",
         .type = ElementType::Popup,
         .actions = {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "controls.gain_control", .type = ElementType::Control, .actions = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "controls.gain_control.tooltip", .type = ElementType::Tooltip, .actions = {ActionType::ShowTooltip, ActionType::HideTooltip}},
        {.elementId = "controls.tone_panel",
         .type = ElementType::Panel,
         .actions = {ActionType::Expand, ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "about.scroll_area", .type = ElementType::ScrollContainer, .actions = {ActionType::Highlight, ActionType::ClearHighlight}},
        {.elementId = "about.notes_region",
         .type = ElementType::Region,
         .actions = {ActionType::Highlight, ActionType::ClearHighlight, ActionType::ScrollTo}},
        {.elementId = "main.header_section", .type = ElementType::Section, .actions = {ActionType::Highlight, ActionType::ClearHighlight}},
    };
}

// The parent and the default of the elements phase 12 added (plan §3.15); no expanded: the element has no default.
struct ExpectedPlacement {
    std::string_view elementId;
    std::string_view parent;
    std::optional<bool> expanded;
};

std::vector<ExpectedPlacement> expectedPlacements() {
    return {
        {.elementId = "controls.tone_panel", .parent = "main.controls_tab", .expanded = false},
        {.elementId = "about.scroll_area", .parent = "main.about_tab", .expanded = std::nullopt},
        {.elementId = "about.notes_region", .parent = "about.scroll_area", .expanded = std::nullopt},
    };
}

// FR-005's capability set and the two capabilities of phase 12 plan §3.15.
CapabilitySet expectedCapabilities() {
    CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::PanelExpansion, Capability::Highlighting,
          Capability::TooltipControl, Capability::ScrollToElement, Capability::StateInspection,
          Capability::StateRestoration, Capability::AsyncCompletion, Capability::EventNotifications}) {
        set.addCapability(capability);
    }
    return set;
}

// The payload of a query response; fails the case on an error response or a missing payload.
template <typename Payload>
const Payload& requireResult(const Presentation::QueryResult<Payload>& response) {
    if (response.error.has_value()) {
        UNSCOPED_INFO("error response: " << Presentation::toWireName(response.error->code) << ": "
                                         << response.error->message);
    }
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
    return *response.result;
}

// A session starts with negotiate_presentation_version (presentation-api.md "Versioning").
void requireNegotiated(FixtureSession& session) {
    const Presentation::ApiVersion agreed = requireResult(session.negotiate());
    REQUIRE(agreed == Presentation::kApiVersion);
}

std::vector<std::string> sortedIds(const PresentationSchema& schema) {
    std::vector<std::string> ids;
    ids.reserve(schema.elements.size());
    for (const ElementDefinition& element : schema.elements)
        ids.push_back(element.elementId);
    std::sort(ids.begin(), ids.end());
    return ids;
}

const ElementDefinition* findElement(const PresentationSchema& schema, std::string_view elementId) {
    const auto it = std::find_if(schema.elements.begin(), schema.elements.end(),
                                 [elementId](const ElementDefinition& e) { return e.elementId == elementId; });
    return it == schema.elements.end() ? nullptr : &*it;
}

// Field by field: the typed schema has no operator==, and every field of the wire document is a field here.
void requireSameElement(const ElementDefinition& a, const ElementDefinition& b) {
    INFO("element " << a.elementId);
    CHECK(a.elementId == b.elementId);
    CHECK(a.type == b.type);
    CHECK(a.label == b.label);
    CHECK(a.description == b.description);
    CHECK(a.parent == b.parent);
    CHECK(a.actions == b.actions);
    CHECK(a.relatedParameters == b.relatedParameters);
    CHECK(a.tags == b.tags);
    REQUIRE(a.defaultState.has_value() == b.defaultState.has_value());
    if (a.defaultState.has_value()) {
        CHECK(a.defaultState->selected == requireValue(b.defaultState).selected);
        CHECK(a.defaultState->expanded == requireValue(b.defaultState).expanded);
    }
}

void requireSameSchema(const PresentationSchema& a, const PresentationSchema& b) {
    CHECK(a.pluginId == b.pluginId);
    CHECK(a.capabilities == b.capabilities);
    CHECK(a.highlightStyles == b.highlightStyles);
    CHECK(a.actionTypes == b.actionTypes);
    REQUIRE(a.elements.size() == b.elements.size());
    for (std::size_t i = 0; i < a.elements.size(); ++i)
        requireSameElement(a.elements[i], b.elements[i]);
}

} // namespace

// FR-103, SC-020: the gated KrateDemoFixture (no KRATE_DEMO_FIXTURE_PROBE_POPUPS) declares exactly the nine elements
// and no probe. element. Phase 12 FR-058: its plugin id and its related parameter are the sidecar's; FR-060: the panel
// and the scroll container sit where plan §3.15 puts them. Phase 17 FR-056: the section is top level, without a default.
TEST_CASE("KrateDemoFixture_GatedSchemaHasNineElements", "[krate-demo][fixture][schema]") {
    FixtureDs7DeltaGuard guard(Ds7Mode::ViolationsOnly);   // reads the schema only
    FixtureSession session;
    requireNegotiated(session);

    const PresentationSchema schema = requireResult(session.schema());

    std::vector<std::string> expected(kFixtureElementIds.begin(), kFixtureElementIds.end());
    std::sort(expected.begin(), expected.end());
    REQUIRE(sortedIds(schema) == expected);
    for (const ElementDefinition& element : schema.elements) {
        INFO("element " << element.elementId);
        CHECK_FALSE(element.elementId.starts_with("probe."));
    }

    CHECK(schema.pluginId == "fixture");
    const ElementDefinition* gain = findElement(schema, "controls.gain_control");
    REQUIRE(gain != nullptr);
    CHECK(gain->relatedParameters == std::vector<std::string>{"output.gain"});
    for (const ExpectedPlacement& row : expectedPlacements()) {
        INFO("element " << row.elementId);
        const ElementDefinition* element = findElement(schema, row.elementId);
        REQUIRE(element != nullptr);
        CHECK(element->parent == std::optional<std::string>{std::string(row.parent)});
        REQUIRE(element->defaultState.has_value() == row.expanded.has_value());
        if (element->defaultState.has_value())
            CHECK(element->defaultState->expanded == row.expanded);
    }
    const ElementDefinition* header = findElement(schema, "main.header_section");
    REQUIRE(header != nullptr);
    CHECK(header->label == "Header");
    CHECK_FALSE(header->parent.has_value());
    CHECK_FALSE(header->defaultState.has_value());

    guard.requireClean();
}

// FR-039: equal schemaRevision and schemaGeneration give an equal document, with or without an editor.
TEST_CASE("KrateDemoFixture_SchemaStableWithAndWithoutEditor", "[krate-demo][fixture][schema]") {
    FixtureDs7DeltaGuard guard(Ds7Mode::ViolationsOnly);   // opens and closes the editor, applies no operation
    FixtureSession session;
    requireNegotiated(session);

    REQUIRE_FALSE(session.editorOpen());
    const PresentationSchema before = requireResult(session.schema());

    session.openEditor();
    REQUIRE(session.editorOpen());
    const PresentationSchema withEditor = requireResult(session.schema());

    session.closeEditor();
    REQUIRE_FALSE(session.editorOpen());
    const PresentationSchema after = requireResult(session.schema());

    for (const PresentationSchema* other : {&withEditor, &after}) {
        REQUIRE(other->schemaRevision == before.schemaRevision);
        REQUIRE(other->schemaGeneration == before.schemaGeneration);
        requireSameSchema(before, *other);
    }

    guard.requireClean();
}

// FR-005: the Presentation_* helpers accept the schema and the capabilities; schemaRevision 4 and the three styles
// (specs/krate-demo-phase23 FR-008, FR-010), the default first; the capability set and each element's actions list, in
// add. §4.3 order, are the expected ones. The helpers check only a subset (isActionAllowedForType), so the equality is
// what catches a dropped action.
TEST_CASE("KrateDemoFixture_SchemaValidatesAgainstHelpers", "[krate-demo][fixture][schema]") {
    FixtureDs7DeltaGuard guard(Ds7Mode::ViolationsOnly);   // reads the schema and the capabilities only
    FixtureSession session;
    requireNegotiated(session);

    const PresentationSchema schema = requireResult(session.schema());
    const Presentation::PresentationCapabilities capabilities = requireResult(session.capabilities());

    {
        const auto failure = Presentation::validateSchemaDocument(schema);
        if (failure.has_value())
            UNSCOPED_INFO("validateSchemaDocument: " << failure->field << " " << failure->reason);
        REQUIRE_FALSE(failure.has_value());
    }
    {
        const auto failure = Presentation::validateCapabilities(capabilities);
        if (failure.has_value())
            UNSCOPED_INFO("validateCapabilities: " << failure->field << " " << failure->reason);
        REQUIRE_FALSE(failure.has_value());
    }

    CHECK(schema.schemaRevision == 4);   // phase 23 FR-010
    const std::vector<std::string> expectedStyles{"demo_focus", "measure_dark", "measure_light"};
    CHECK(schema.highlightStyles == expectedStyles);
    CHECK(capabilities.highlightStyles == expectedStyles);
    CHECK(schema.capabilities == expectedCapabilities());
    CHECK(capabilities.capabilities == expectedCapabilities());

    const std::vector<ExpectedElement> expected = expectedElements();
    REQUIRE(schema.elements.size() == expected.size());
    for (const ExpectedElement& row : expected) {
        INFO("element " << row.elementId);
        const ElementDefinition* element = findElement(schema, row.elementId);
        REQUIRE(element != nullptr);
        CHECK(Presentation::isValidElementId(element->elementId));
        CHECK(element->type == row.type);
        for (const ActionType action : element->actions) {
            INFO("action " << Presentation::toWireName(action));
            CHECK(Presentation::isActionAllowedForType(element->type, action));
        }
        CHECK(element->actions == row.actions);
    }

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
