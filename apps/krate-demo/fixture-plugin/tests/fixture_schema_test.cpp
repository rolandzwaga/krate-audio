// Krate Demo fixture tests: the fixture's presentation schema (specs/krate-demo-phase3 tasks.md T063; plan §7.1 rows
// KrateDemoFixture_GatedSchemaHasFiveElements, _SchemaStableWithAndWithoutEditor, _SchemaValidatesAgainstHelpers;
// FR-005, FR-039, FR-103, SC-020). Every case reads the schema through FixtureSession's typed calls and applies no view
// mutation, so each holds FixtureDs7DeltaGuard in Ds7Mode::ViolationsOnly (plan §7.1 column DS7 = 0).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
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

// The five elements of FR-004, in FR-004's order.
constexpr std::array<std::string_view, 5> kFixtureElementIds{
    "main.controls_tab", "main.about_tab", "controls.mode_popup", "controls.gain_control",
    "controls.gain_control.tooltip"};

// One FR-004 element: its type and, in add. §4.3 order, exactly its type's row of presentation-api.md:187-194 minus
// scroll_to (FR-005; plan §7.1 row SchemaValidatesAgainstHelpers, binding).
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
    };
}

// FR-005's capability set.
CapabilitySet expectedCapabilities() {
    CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::Highlighting, Capability::TooltipControl,
          Capability::StateInspection, Capability::StateRestoration, Capability::AsyncCompletion,
          Capability::EventNotifications}) {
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

// FR-103, SC-020: the gated KrateDemoFixture (no KRATE_DEMO_FIXTURE_PROBE_POPUPS) declares exactly FR-004's five
// elements and no probe. element.
TEST_CASE("KrateDemoFixture_GatedSchemaHasFiveElements", "[krate-demo][fixture][schema]") {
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

// FR-005: the Presentation_* helpers accept the schema and the capabilities; schemaRevision 1; the capability set is
// FR-005's; each element's actions list equals its type's row minus scroll_to, in add. §4.3 order. The helpers check
// only a subset (isActionAllowedForType), so the equality is what catches a dropped action.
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

    CHECK(schema.schemaRevision == 1);   // FR-005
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
