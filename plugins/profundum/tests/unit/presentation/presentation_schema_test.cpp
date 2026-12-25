// Krate Demo Phase 11: the schema of the Presentation API
// (SC-001, SC-002, SC-003, SC-004, SC-036).
//
// Every schema and every answer comes through the real transport. The expectations come from the oracle's hand-written
// lists, the live views, the sidecar plugins/profundum/demo/metadata.json and editor.uidesc. The row table and the
// bindings are read directly only where SC-002 is about them.

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"

#include "controller/presentation_schema.h"
#include "plugin_ids.h"
#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "ui/panel_sub_controller.h"  // kSessionTagBase
#include "ui/presentation_bindings.h"
#include "ui_tree_helpers.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/uidescription/viewcreator/viewcreator.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_container_properties.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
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

using json = nlohmann::json;
using Lines = std::vector<std::string>;
using Presentation::ActionType;
using Presentation::ElementDefinition;
using Presentation::ElementType;
using Presentation::PresentationSchema;
using ::Profundum::PresentationRow;
using ::Profundum::UI::PresentationBindings;

constexpr std::string_view kDepthKnob = "the_mass.core_depth";  // on MAIN, so available in a new editor
constexpr std::string_view kBodyKnob = "the_mass.core_body";
constexpr std::string_view kEnvelopeDisplay = "pitch_envelopes.amp_envelope_display";
constexpr std::string_view kPresetBrowser = "header.preset_browser";
constexpr std::array<std::string_view, 3> kReadouts{
    "header.note_portamento_readout",
    "bass_morph.macro_morph_position_readout",
    "bass_morph.morph_mod_amount_readout",
};

/// The value; fails the case when there is none.
template <typename T>
[[nodiscard]] T required(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("no value");  // never reached; REQUIRE has thrown
    }
    return *value;
}

[[nodiscard]] PresentationSchema schemaOf(PresentationSession& session) {
    const Presentation::SchemaResponse response = session.schema();
    CHECK_FALSE(response.error.has_value());
    PresentationSchema schema = required(response.result);
    REQUIRE(schema.elements.size() == ::Profundum::kNumPresentationElements);
    return schema;
}

[[nodiscard]] const ElementDefinition* findElement(const PresentationSchema& schema, std::string_view id) {
    const auto it =
        std::ranges::find_if(schema.elements, [id](const ElementDefinition& e) { return e.elementId == id; });
    return it == schema.elements.end() ? nullptr : &*it;
}

[[nodiscard]] ElementDefinition* findElement(PresentationSchema& schema, std::string_view id) {
    const auto it =
        std::ranges::find_if(schema.elements, [id](const ElementDefinition& e) { return e.elementId == id; });
    return it == schema.elements.end() ? nullptr : &*it;
}

[[nodiscard]] std::string readBytes(const std::filesystem::path& file) {
    INFO("file: " << file.string());
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in.is_open());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Another ASCII character in place of the last one.
void changeOneCharacter(std::string& text) {
    REQUIRE_FALSE(text.empty());
    text.back() = text.back() == 'x' ? 'y' : 'x';
}

/// The raw response document of an operation.
[[nodiscard]] std::string documentOf(PresentationSession& session, Presentation::PresentationOperation operation,
                                     const std::string& request) {
    return session.call(Presentation::toWireName(operation), json::parse(request)).dump();
}

/// The record of an operation after one more tick.
[[nodiscard]] Presentation::OperationRecord recordAfterDrain(PresentationSession& session,
                                                             Presentation::OperationId operationId) {
    session.drain();
    return required(session.operation(operationId).result);
}

// ==============================================================================
// SC-002: the table against the live tree
// ==============================================================================

struct SectionSize {
    std::string_view section;
    std::size_t controlsAndPopups;
    std::size_t popups;
};
/// Counted in editor.uidesc (tasks.md T034). The sum is 110: 109 bound views and the preset browser.
constexpr std::array<SectionSize, 14> kSectionSizes{{
    {.section = "section.header", .controlsAndPopups = 4, .popups = 1},
    {.section = "section.the_mass", .controlsAndPopups = 10, .popups = 0},
    {.section = "section.the_anchor", .controlsAndPopups = 3, .popups = 1},
    {.section = "section.bass_morph", .controlsAndPopups = 6, .popups = 1},
    {.section = "section.core_spectrum", .controlsAndPopups = 10, .popups = 0},
    {.section = "section.excitation_fold", .controlsAndPopups = 4, .popups = 0},
    {.section = "section.shape_character", .controlsAndPopups = 4, .popups = 1},
    {.section = "section.mass", .controlsAndPopups = 2, .popups = 0},
    {.section = "section.sub_anchor", .controlsAndPopups = 8, .popups = 1},
    {.section = "section.stereo_output", .controlsAndPopups = 13, .popups = 2},
    {.section = "section.pitch_envelopes", .controlsAndPopups = 20, .popups = 1},
    {.section = "section.morph_behaviour", .controlsAndPopups = 2, .popups = 0},
    {.section = "section.motion", .controlsAndPopups = 15, .popups = 3},
    {.section = "section.morph_modulation", .controlsAndPopups = 9, .popups = 3},
}};

struct TabFacts {
    std::string_view id;
    std::string_view parent;  // "" = none
    bool selectedByDefault;
};
constexpr std::array<TabFacts, 5> kTabs{{
    {.id = "page.main", .parent = "", .selectedByDefault = true},
    {.id = "page.advanced", .parent = "", .selectedByDefault = false},
    {.id = "page.sections", .parent = "page.advanced", .selectedByDefault = true},
    {.id = "page.modulation", .parent = "page.advanced", .selectedByDefault = false},
    {.id = "page.settings", .parent = "page.advanced", .selectedByDefault = false},
}};

/// FR-011 to FR-015, sorted.
[[nodiscard]] std::vector<ActionType> actionsOfType(ElementType type) {
    switch (type) {
    case ElementType::Tab:
        return {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Popup:
        return {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Section:
    case ElementType::Control:
    case ElementType::Region:
        return {ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tooltip:
        return {ActionType::ShowTooltip, ActionType::HideTooltip};
    case ElementType::Panel:
    case ElementType::ScrollContainer:
        break;
    }
    return {};  // Profundum has no such element
}

/// Every element of an oracle list is in the schema with its type, label and parent.
template <std::size_t N>
void checkOracleList(const PresentationSchema& schema, const std::array<OracleElement, N>& expected, ElementType type) {
    for (const OracleElement& oracle : expected) {
        INFO("element " << oracle.id);
        const ElementDefinition* element = findElement(schema, oracle.id);
        REQUIRE(element != nullptr);
        CHECK(Presentation::toWireName(element->type) == Presentation::toWireName(type));
        CHECK(element->label == oracle.label);
        CHECK(element->parent.value_or("") == oracle.parent);
    }
}

[[nodiscard]] std::string attributeText(const VSTGUI::CView* view, VSTGUI::CViewAttributeID id) {
    std::uint32_t size = 0;
    if (!view->getAttributeSize(id, size) || size == 0) {
        return {};
    }
    std::vector<char> buffer(static_cast<std::size_t>(size) + 1, '\0');
    std::uint32_t outSize = 0;
    if (!view->getAttribute(id, size, buffer.data(), outSize)) {
        return {};
    }
    return {buffer.data()};
}

[[nodiscard]] std::string tooltipOf(const VSTGUI::CView* view) {
    return attributeText(view, VSTGUI::kCViewTooltipAttribute);
}

/// DS4: the one view with a tooltip that is not exposed.
[[nodiscard]] bool isHeldAtA(const VSTGUI::CView* view) {
    return attributeText(view, VSTGUI::UIViewCreator::ViewCreator::labelAttrID) == "held-at-a";
}

/// Parameter tags are below the session tags.
[[nodiscard]] bool isParameterBound(const VSTGUI::CView* view) {
    const auto* control = dynamic_cast<const VSTGUI::CControl*>(view);
    return control != nullptr && control->getTag() >= 0 && control->getTag() < ::Profundum::UI::kSessionTagBase;
}

/// The reverse direction: every parameter-bound view and every view with a tooltip belongs to exactly one row. A tab is
/// a segment of a strip, and the strip has a row of its own, so tabs do not count. One line per offending view.
[[nodiscard]] Lines viewsWithoutExactlyOneRow(VSTGUI::CFrame& frame, const PresentationBindings& bindings,
                                              std::span<const PresentationRow> rows) {
    std::map<const VSTGUI::CView*, std::size_t> rowsOfView;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const ::Profundum::UI::BoundView* bound = bindings.find(i);
        if (rows[i].type != ElementType::Tab && bound != nullptr && bound->view != nullptr) {
            ++rowsOfView[bound->view];
        }
    }
    Lines offending;
    for (const VSTGUI::CView* view : collectViewsOfType<VSTGUI::CView>(&frame)) {
        const std::string tooltip = tooltipOf(view);
        if ((!isParameterBound(view) && tooltip.empty()) || isHeldAtA(view)) {
            continue;
        }
        const auto it = rowsOfView.find(view);
        const std::size_t count = it == rowsOfView.end() ? 0 : it->second;
        if (count != 1) {
            const auto* control = dynamic_cast<const VSTGUI::CControl*>(view);
            offending.push_back(std::to_string(count) + " rows for the view with tag " +
                                (control == nullptr ? std::string("none") : std::to_string(control->getTag())) +
                                " and tooltip \"" + tooltip + "\"");
        }
    }
    return offending;
}

// ==============================================================================
// SC-003: the sidecar
// ==============================================================================

[[nodiscard]] json readSidecar() {
    json metadata = json::parse(readBytes(PROFUNDUM_DEMO_METADATA));
    REQUIRE(metadata.at("schemaVersion").get<int>() == 1);  // before anything else is read
    REQUIRE(metadata.at("parameters").size() == 91);
    REQUIRE(metadata.at("pages").size() == 5);
    return metadata;
}

[[nodiscard]] bool isReadout(std::string_view id) { return std::ranges::find(kReadouts, id) != kReadouts.end(); }

/// FR-016: a control or popup whose label and description are the parameter's. The readouts, the envelope display and
/// the preset browser have texts of their own.
[[nodiscard]] bool standsForOneParameter(const ElementDefinition& element) {
    return (element.type == ElementType::Control || element.type == ElementType::Popup) &&
           element.elementId != kEnvelopeDisplay && element.elementId != kPresetBrowser &&
           !isReadout(element.elementId);
}

/// Every label and description that differs from the sidecar's, one line each.
[[nodiscard]] Lines textDifferences(const json& metadata, const PresentationSchema& schema) {
    std::map<std::string, std::pair<std::string, std::string>> parameters;  // semantic ID -> title, description
    for (const json& parameter : metadata.at("parameters")) {
        parameters[parameter.at("id").get<std::string>()] = {parameter.at("title").get<std::string>(),
                                                             parameter.at("description").get<std::string>()};
    }
    std::map<std::string, std::string> pages;  // identifier -> description
    for (const json& page : metadata.at("pages")) {
        pages[page.at("id").get<std::string>()] = page.at("description").get<std::string>();
    }

    Lines differences;
    const auto compare = [&differences](const std::string& id, std::string_view what, const std::string& actual,
                                        const std::string& expected) {
        if (actual != expected) {
            differences.push_back(
                std::format(R"({}: {} is "{}", the sidecar has "{}")", id, what, actual, expected));
        }
    };
    for (const ElementDefinition& element : schema.elements) {
        const std::string description = element.description.value_or("");
        if (element.type == ElementType::Tab) {
            const auto page = pages.find(element.elementId);
            if (page == pages.end()) {
                differences.push_back(element.elementId + ": no page of the sidecar");
            } else {
                compare(element.elementId, "description", description, page->second);
            }
        } else if (standsForOneParameter(element)) {
            const auto parameter = element.relatedParameters.size() == 1
                                       ? parameters.find(element.relatedParameters.front())
                                       : parameters.end();
            if (parameter == parameters.end()) {
                differences.push_back(element.elementId + ": not exactly one parameter of the sidecar");
            } else {
                compare(element.elementId, "label", element.label, parameter->second.first);
                compare(element.elementId, "description", description, parameter->second.second);
            }
        }
    }
    return differences;
}

// ==============================================================================
// SC-004: the listing (plan section 4)
// ==============================================================================

constexpr std::string_view kListingPrefix = "presentation-schema.";

[[nodiscard]] std::string listingName(std::int64_t revision) {
    return std::string(kListingPrefix) + "r" + std::to_string(revision) + ".txt";
}

[[nodiscard]] std::string listingOf(const PresentationSchema& schema) {
    std::ostringstream out;
    out << "schemaRevision " << schema.schemaRevision << '\n';
    for (const ElementDefinition& element : schema.elements) {
        out << '[' << element.elementId << "]\n";
        out << "type " << Presentation::toWireName(element.type) << '\n';
        out << "label " << element.label << '\n';
        out << "parent " << element.parent.value_or("-") << '\n';
        out << "actions";
        for (const ActionType action : element.actions) {
            out << ' ' << Presentation::toWireName(action);
        }
        out << (element.actions.empty() ? " -\n" : "\n");
        out << "related";
        for (const std::string& parameter : element.relatedParameters) {
            out << ' ' << parameter;
        }
        out << (element.relatedParameters.empty() ? " -\n" : "\n");
        const std::optional<bool> selected =
            element.defaultState.value_or(Presentation::ElementDefault{}).selected;
        std::string_view defaultText = "-";
        if (selected.has_value()) {
            defaultText = *selected ? "selected" : "not_selected";
        }
        out << "default " << defaultText << '\n';
        out << "description " << element.description.value_or("-") << '\n';
    }
    return out.str();
}

/// CRLF becomes LF, so a checkout setting cannot turn the case red.
[[nodiscard]] std::string withoutCarriageReturns(std::string text) {
    for (std::size_t at = text.find("\r\n"); at != std::string::npos; at = text.find("\r\n", at)) {
        text.erase(at, 1);
    }
    return text;
}

/// The first line that differs; "" when the two are equal.
[[nodiscard]] std::string listingDifference(const std::string& committed, const std::string& built) {
    const std::string expected = withoutCarriageReturns(committed);
    if (expected == built) {
        return {};
    }
    std::istringstream expectedLines(expected);
    std::istringstream builtLines(built);
    for (int number = 1;; ++number) {
        std::string expectedLine;
        std::string builtLine;
        const bool hasExpected = static_cast<bool>(std::getline(expectedLines, expectedLine));
        const bool hasBuilt = static_cast<bool>(std::getline(builtLines, builtLine));
        if (!hasExpected && !hasBuilt) {
            return "only the final newline differs";
        }
        if (hasExpected != hasBuilt || expectedLine != builtLine) {
            return std::format(R"(line {}: the listing has "{}", the schema has "{}")", number, expectedLine,
                               builtLine);
        }
    }
}

/// The listing files of a folder must be exactly r1 to r<revision>. One line per missing or surplus file.
[[nodiscard]] Lines listingFileProblems(const std::filesystem::path& folder, std::int64_t revision) {
    std::set<std::string> missing;
    for (std::int64_t i = 1; i <= revision; ++i) {
        missing.insert(listingName(i));
    }
    Lines problems;
    std::error_code ec;
    std::filesystem::directory_iterator it(folder, ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.starts_with(kListingPrefix) && missing.erase(name) == 0) {
            problems.push_back("surplus: " + name);
        }
    }
    for (const std::string& name : missing) {
        problems.push_back("missing: " + name);
    }
    return problems;
}

/// The error of a request whose guards do not match: the expected and the actual number of the guard that differs.
void checkMismatch(const std::optional<Presentation::PresentationError>& reported,
                   std::optional<std::int64_t> expectedRevision, std::optional<std::int64_t> actualRevision,
                   std::optional<std::int64_t> expectedGeneration, std::optional<std::int64_t> actualGeneration) {
    const Presentation::PresentationError error = required(reported);
    CHECK(Presentation::toWireName(error.code) == "schema_revision_mismatch");
    CHECK(error.expectedSchemaRevision == expectedRevision);
    CHECK(error.actualSchemaRevision == actualRevision);
    CHECK(error.expectedSchemaGeneration == expectedGeneration);
    CHECK(error.actualSchemaGeneration == actualGeneration);
}

/// An environment variable, "" when it is not set. getenv_s avoids MSVC's C4996.
[[nodiscard]] std::string environmentVariable(const char* name) {
    std::array<char, 1024> buffer{};
    std::size_t length = 0;
    if (getenv_s(&length, buffer.data(), buffer.size(), name) != 0 || length == 0) {
        return {};
    }
    return {buffer.data()};
}

// ==============================================================================
// SC-036: the search of SC-032 over the element texts
// ==============================================================================

[[nodiscard]] std::string lowered(std::string text) {
    std::ranges::transform(text, text.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

/// What no element text may hold (SC-032). The names are read from editor.uidesc, so a new one is searched for too.
class ForbiddenTextSearch {
public:
    ForbiddenTextSearch() {
        const std::string uidesc = readBytes(std::string(PROFUNDUM_RESOURCES_DIR) + "/editor.uidesc");
        const XmlScan scan = scanUidesc(uidesc);
        REQUIRE(scan.wellFormed);
        for (const XmlNode& node : scan.nodes) {
            for (const char* attribute : {"class", "custom-view-name"}) {
                if (node.has(attribute)) {
                    classNames_.insert(node.get(attribute));
                }
            }
            const std::string label = node.get("uidesc-label");
            if (label.find('-') != std::string::npos) {
                uidescLabels_.insert(lowered(label));
            }
        }
        const std::string opening = "<control-tag name=\"";
        for (std::size_t at = uidesc.find(opening); at != std::string::npos; at = uidesc.find(opening, at)) {
            at += opening.size();
            const std::string name = uidesc.substr(at, uidesc.find('"', at) - at);
            REQUIRE_FALSE(name.empty());
            const bool innerCapital = std::any_of(name.begin() + 1, name.end(), [](unsigned char c) {
                return std::isupper(c) != 0;
            });
            (innerCapital ? controlTags_ : plainWordTags_).insert(name);
        }
        // A scan that found nothing would make every search pass.
        REQUIRE(controlTags_.size() + plainWordTags_.size() == 91);
        REQUIRE(classNames_.contains("OffsetRingKnob"));
        REQUIRE(uidescLabels_.contains("section-core-spectrum"));
    }

    /// Control tags that are one ordinary word. They are the sidecar's titles of their parameters too, so a text that
    /// holds one names the parameter, not the tag.
    [[nodiscard]] const std::set<std::string>& plainWordTags() const { return plainWordTags_; }

    /// The rules that the text breaks.
    [[nodiscard]] Lines brokenRules(const std::string& text) const {
        const auto holdsOneOf = [](const std::string& searched, const std::set<std::string>& names) {
            return std::ranges::any_of(
                names, [&searched](const std::string& name) { return searched.find(name) != std::string::npos; });
        };
        Lines broken;
        if (std::regex_search(text, address_)) {
            broken.emplace_back("address");
        }
        if (std::regex_search(text, sessionTag_)) {
            broken.emplace_back("tag number");
        }
        if (std::regex_search(text, vstguiClass_) || holdsOneOf(text, classNames_)) {
            broken.emplace_back("class name");
        }
        if (holdsOneOf(text, controlTags_)) {
            broken.emplace_back("control tag");
        }
        if (holdsOneOf(lowered(text), uidescLabels_)) {
            broken.emplace_back("uidesc label");
        }
        return broken;
    }

private:
    std::regex address_{"0[xX][0-9a-fA-F]+"};
    std::regex sessionTag_{"(^|[^0-9])9[0-9]{3}([^0-9]|$)"};
    std::regex vstguiClass_{R"(\bC[A-Z][a-z][A-Za-z]*)"};  // CViewContainer, COptionMenu
    // The classes that editor.uidesc does not name, because the controller or another view creates them.
    std::set<std::string> classNames_{"SpreadCurveView",      "OutlineBrowserButton",      "ZoomSegmentButton",
                                      "PresetBrowserView",    "UpdateBannerView",          "GenericOptionMenu",
                                      "PresentationTooltipView", "PresentationHighlightView"};
    std::set<std::string> controlTags_;
    std::set<std::string> plainWordTags_;
    std::set<std::string> uidescLabels_;  // hyphenated ones, in lower case
};

}  // namespace

TEST_CASE("Profundum_PresentationDiscovery", "[profundum][presentation]") {
    PresentationSession session(PresentationSessionOptions{.editor = SessionEditor::None});
    const auto openEditor = [&session] {
        if (session.editor() == nullptr) {
            REQUIRE(session.openEditor());
        }
    };
    REQUIRE(session.transport() != nullptr);  // the interface is found

    const ConformanceHooks hooks{
        .openEditor = openEditor,
        .closeEditor = [&session] { session.closeEditor(); },
        .drain = [&session] { session.drain(); },
        .transport = [&session] { return session.transport(); },
        .readViews = [&session] { return readViews(session); },
        .takeEvents = [&session] { return session.takeEvents(); },
        .forbiddenText = {},
    };
    checkDiscovery(hooks);
    session.closeEditor();

    // FR-008: 1.0 is agreed, and a range without major 1 is refused, above and below.
    const Presentation::NegotiateResponse agreed = session.negotiate();
    CHECK_FALSE(agreed.error.has_value());
    CHECK(required(agreed.result) == Presentation::ApiVersion{.major = 1, .minor = 0});
    for (const std::uint32_t major : {0U, 2U}) {
        INFO("offered major " << major);
        const Presentation::ApiVersion other{.major = major, .minor = 0};
        const Presentation::NegotiateResponse refused = session.negotiate({.min = other, .max = other});
        CHECK_FALSE(refused.result.has_value());
        CHECK(Presentation::toWireName(required(refused.error).code) == "unsupported_api_version");
    }

    // FR-009, field by field.
    using Presentation::Capability;
    using Presentation::PresentationOperation;
    const Presentation::PresentationCapabilities report = required(session.capabilities().result);
    CHECK(report.pluginId == "profundum");
    CHECK(report.capabilities.capabilityCount() == 8);
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::Highlighting, Capability::TooltipControl,
          Capability::StateInspection, Capability::StateRestoration, Capability::AsyncCompletion,
          Capability::EventNotifications}) {
        INFO("capability " << Presentation::toWireName(capability));
        CHECK(report.capabilities.hasCapability(capability));
    }
    CHECK_FALSE(report.capabilities.hasCapability(Capability::PanelExpansion));
    CHECK_FALSE(report.capabilities.hasCapability(Capability::ScrollToElement));
    CHECK(report.highlightStyles == Lines{"demo_focus"});
    CHECK(report.maxHighlights == 8);
    std::vector<PresentationOperation> operations = report.editorIndependentOperations;
    std::ranges::sort(operations);
    CHECK(operations == std::vector<PresentationOperation>{
                            PresentationOperation::NegotiatePresentationVersion,
                            PresentationOperation::GetPresentationCapabilities,
                            PresentationOperation::GetLifecycleStatus, PresentationOperation::GetPresentationSchema,
                            PresentationOperation::GetOperationStatus, PresentationOperation::CancelOperation});

    // The schema repeats the report's facts.
    const PresentationSchema schema = schemaOf(session);
    CHECK(schema.pluginId == report.pluginId);
    CHECK(schema.capabilities == report.capabilities);
    CHECK(schema.highlightStyles == report.highlightStyles);

    // The same documents without an editor, with one, and after it has closed.
    const auto documents = [&session] {
        const Presentation::VersionRange one{.min = Presentation::kApiVersion, .max = Presentation::kApiVersion};
        return Lines{documentOf(session, PresentationOperation::NegotiatePresentationVersion,
                                Presentation::Wire::encodePresentationRequest(one)),
                     documentOf(session, PresentationOperation::GetPresentationCapabilities,
                                Presentation::Wire::encodeEmptyRequest()),
                     documentOf(session, PresentationOperation::GetPresentationSchema,
                                Presentation::Wire::encodeEmptyRequest())};
    };
    const Lines without = documents();
    openEditor();
    session.drain();
    CHECK((documents() == without));
    session.closeEditor();
    CHECK((documents() == without));
}

TEST_CASE("Profundum_PresentationSchemaMatchesEditor", "[profundum][presentation]") {
    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);
    REQUIRE(session.frame() != nullptr);
    VSTGUI::CFrame& frame = *session.frame();

    // ---- The element list ----
    std::map<std::string_view, std::size_t> countByType;
    for (const ElementDefinition& element : schema.elements) {
        ++countByType[Presentation::toWireName(element.type)];
    }
    CHECK(countByType == std::map<std::string_view, std::size_t>{{"tab", 5},      {"section", 14}, {"control", 96},
                                                                 {"popup", 14},   {"region", 18},  {"tooltip", 128}});

    std::size_t inSections = 0;
    for (const SectionSize& expected : kSectionSizes) {
        INFO(expected.section);
        std::size_t controlsAndPopups = 0;
        std::size_t popups = 0;
        for (const ElementDefinition& element : schema.elements) {
            if (element.parent.value_or("") == expected.section) {
                popups += element.type == ElementType::Popup ? 1U : 0U;
                controlsAndPopups +=
                    element.type == ElementType::Popup || element.type == ElementType::Control ? 1U : 0U;
            }
        }
        CHECK(controlsAndPopups == expected.controlsAndPopups);
        CHECK(popups == expected.popups);
        inSections += controlsAndPopups;
    }
    CHECK(inSections == 110);

    checkOracleList(schema, kOracleSections, ElementType::Section);
    checkOracleList(schema, kOracleMenus, ElementType::Popup);
    checkOracleList(schema, kOracleRegions, ElementType::Region);
    const ElementDefinition* browser = findElement(schema, kPresetBrowser);
    REQUIRE(browser != nullptr);
    CHECK(Presentation::toWireName(browser->type) == "popup");
    for (const TabFacts& expected : kTabs) {
        INFO(expected.id);
        const ElementDefinition* tab = findElement(schema, expected.id);
        REQUIRE(tab != nullptr);
        CHECK(Presentation::toWireName(tab->type) == "tab");
        CHECK(tab->parent.value_or("") == expected.parent);
        CHECK(tab->defaultState.value_or(Presentation::ElementDefault{}).selected.value_or(false) ==
              expected.selectedByDefault);
    }

    Lines wrongActions;
    Lines wrongTooltips;
    for (const ElementDefinition& element : schema.elements) {
        std::vector<ActionType> actions = element.actions;
        std::ranges::sort(actions);
        if (actions != actionsOfType(element.type)) {
            wrongActions.push_back(element.elementId);
        }
        // FR-015: a tooltip for every control, popup and region, and for nothing else.
        const ElementDefinition* tooltip = findElement(schema, element.elementId + ".tooltip");
        const bool wanted = element.type == ElementType::Control || element.type == ElementType::Popup ||
                            element.type == ElementType::Region;
        const bool present = tooltip != nullptr && tooltip->type == ElementType::Tooltip &&
                             tooltip->parent.value_or("") == element.elementId;
        if (wanted != present) {
            wrongTooltips.push_back(element.elementId);
        }
    }
    CHECK_THAT(wrongActions, Catch::Matchers::IsEmpty());
    CHECK_THAT(wrongTooltips, Catch::Matchers::IsEmpty());

    // ---- Every row has exactly one live view ----
    const std::span<const PresentationRow> table = ::Profundum::presentationRows();
    REQUIRE(table.size() == ::Profundum::kNumPresentationRows);
    const PresentationBindings bindings = PresentationBindings::bind(frame);
    CHECK_THAT(bindings.unboundRows(), Catch::Matchers::IsEmpty());
    std::set<const VSTGUI::CView*> ownViews;
    Lines unions;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const PresentationRow& row = table[i];
        INFO("row " << i << ", " << row.id);
        CHECK(schema.elements[i].elementId == row.id);  // the element index is the row index
        CHECK(::Profundum::findPresentationElement(row.id) == std::optional<std::size_t>(i));
        const ::Profundum::UI::BoundView* bound = bindings.find(i);
        REQUIRE(bound != nullptr);
        if (row.rectSource == ::Profundum::RectSource::UnionOfChildren) {
            unions.emplace_back(row.id);
            const VSTGUI::CRect expected = expectedRect(session, row.id);
            CHECK(bound->designRect.left == Catch::Approx(expected.left).margin(0.01));
            CHECK(bound->designRect.top == Catch::Approx(expected.top).margin(0.01));
            CHECK(bound->designRect.right == Catch::Approx(expected.right).margin(0.01));
            CHECK(bound->designRect.bottom == Catch::Approx(expected.bottom).margin(0.01));
            continue;
        }
        REQUIRE(bound->view != nullptr);
        CHECK(bound->view == viewOf(session, row.id));
        if (row.type != ElementType::Tab) {
            ownViews.insert(bound->view);
        }
    }
    CHECK(unions == Lines{"section.motion", "section.morph_modulation"});
    CHECK(ownViews.size() == 140);  // 147 rows without the 5 tabs and the 2 unions: no view stands for two rows

    // ---- Every live view has exactly one row ----
    std::size_t boundViews = 0;
    std::size_t tooltipViews = 0;
    std::size_t notExposed = 0;
    for (const VSTGUI::CView* view : collectViewsOfType<VSTGUI::CView>(&frame)) {
        boundViews += isParameterBound(view) ? 1U : 0U;
        tooltipViews += tooltipOf(view).empty() ? 0U : 1U;
        notExposed += isHeldAtA(view) ? 1U : 0U;
    }
    CHECK(boundViews == 109);
    CHECK(tooltipViews == 129);
    CHECK(notExposed == 1);
    CHECK_THAT(viewsWithoutExactlyOneRow(frame, bindings, table), Catch::Matchers::IsEmpty());

    // ---- Seeded: a row with a wrong key ----
    const std::size_t depth = required(::Profundum::findPresentationElement(kDepthKnob));
    REQUIRE(depth < table.size());
    std::vector<PresentationRow> wrongKey(table.begin(), table.end());
    wrongKey[depth].key.tag = ::Profundum::UI::kSessionTagBase - 1;  // no control has it
    CHECK(PresentationBindings::bind(frame, wrongKey).unboundRows() == std::vector<std::size_t>{depth});

    ::Profundum::PresentationTestAccess::rebind(session.controller(), wrongKey);
    const Presentation::OperationRecord unbound =
        recordAfterDrain(session, session.perform(kDepthKnob, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(unbound.status) == "failed");
    const Presentation::PresentationError error = required(unbound.error);
    CHECK(Presentation::toWireName(error.code) == "action_execution_failed");
    CHECK(error.reason.value_or("") == "view_not_bound");
    CHECK(overlayCount(&frame) == 0);
    const Presentation::OperationRecord neighbour =
        recordAfterDrain(session, session.perform(kBodyKnob, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(neighbour.status) == "completed");  // the other rows still work

    // The same request succeeds with the real table, so the wrong key was the cause.
    ::Profundum::PresentationTestAccess::rebind(session.controller(), table);
    const Presentation::OperationRecord boundAgain =
        recordAfterDrain(session, session.perform(kDepthKnob, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(boundAgain.status) == "completed");

    // ---- Seeded: a live view without a row ----
    std::vector<PresentationRow> oneRowShort(table.begin(), table.end());
    oneRowShort.erase(oneRowShort.begin() + static_cast<std::ptrdiff_t>(depth));
    const PresentationBindings shortBindings = PresentationBindings::bind(frame, oneRowShort);
    CHECK_THAT(shortBindings.unboundRows(), Catch::Matchers::IsEmpty());
    const Lines orphans = viewsWithoutExactlyOneRow(frame, shortBindings, oneRowShort);
    REQUIRE(orphans.size() == 1);
    const auto depthTag = static_cast<std::int32_t>(::Profundum::kCoreDepthId);
    CHECK(orphans.front().starts_with("0 rows for the view with tag " + std::to_string(depthTag) + " "));
}

TEST_CASE("Profundum_PresentationRelatedParameters", "[profundum][presentation]") {
    const json metadata = readSidecar();
    std::map<std::string, std::int32_t> vstIds;
    std::set<std::string> allParameters;
    for (const json& parameter : metadata.at("parameters")) {
        const auto id = parameter.at("id").get<std::string>();
        vstIds[id] = parameter.at("vstId").get<std::int32_t>();
        allParameters.insert(id);
    }
    REQUIRE(allParameters.size() == 91);

    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);

    // ---- The parameters of every element ----
    std::set<std::string> covered;
    std::size_t oneParameterElements = 0;
    for (const ElementDefinition& element : schema.elements) {
        INFO("element " << element.elementId);
        std::vector<std::int32_t> related;
        for (const std::string& parameter : element.relatedParameters) {
            INFO("related parameter " << parameter);
            const auto it = vstIds.find(parameter);
            REQUIRE(it != vstIds.end());
            related.push_back(it->second);
            covered.insert(parameter);
        }
        if (element.type == ElementType::Region || element.elementId == kPresetBrowser) {
            CHECK_THAT(element.relatedParameters, Catch::Matchers::IsEmpty());  // FR-013, FR-014
        }
        if ((element.type != ElementType::Control && element.type != ElementType::Popup) ||
            element.elementId == kPresetBrowser) {
            continue;
        }
        const auto* control = dynamic_cast<const VSTGUI::CControl*>(viewOf(session, element.elementId));
        REQUIRE(control != nullptr);
        if (element.elementId == kEnvelopeDisplay) {
            CHECK(control->getTag() == static_cast<std::int32_t>(::Profundum::kAmpAttackId));
            std::ranges::sort(related);
            CHECK(related == std::vector<std::int32_t>{420, 421, 422, 423, 424, 425, 426});
            continue;
        }
        CHECK(related == std::vector<std::int32_t>{control->getTag()});

        // FR-013: <area>.<parameter>, the area being the section's last segment; a readout says so.
        REQUIRE(element.relatedParameters.size() == 1);
        std::string parameter = element.relatedParameters.front();
        std::ranges::replace(parameter, '.', '_');
        const std::string section = element.parent.value_or("");
        CHECK(element.elementId == section.substr(section.rfind('.') + 1) + "." + parameter +
                                       (isReadout(element.elementId) ? "_readout" : ""));
        oneParameterElements += standsForOneParameter(element) ? 1U : 0U;
    }
    CHECK(covered == allParameters);
    CHECK(oneParameterElements == 105);  // 109 bound views without the three readouts and the envelope display

    // ---- The pages, with their parents ----
    std::set<std::pair<std::string, std::string>> pages;
    for (const json& page : metadata.at("pages")) {
        pages.emplace(page.at("id").get<std::string>(), page.value("parentPageId", std::string()));
    }
    std::set<std::pair<std::string, std::string>> tabs;
    for (const ElementDefinition& element : schema.elements) {
        if (element.type == ElementType::Tab) {
            tabs.emplace(element.elementId, element.parent.value_or(""));
        }
    }
    CHECK((tabs == pages));

    // ---- The texts, character for character ----
    CHECK_THAT(textDifferences(metadata, schema), Catch::Matchers::IsEmpty());

    // Seeded: one character of a label, of a control's description and of a tab's description.
    PresentationSchema otherLabel = schema;
    ElementDefinition* knob = findElement(otherLabel, kDepthKnob);
    REQUIRE(knob != nullptr);
    changeOneCharacter(knob->label);
    const Lines labelDifferences = textDifferences(metadata, otherLabel);
    REQUIRE(labelDifferences.size() == 1);
    CHECK(labelDifferences.front().starts_with(std::string(kDepthKnob) + ": label"));
    for (const std::string_view id : {kDepthKnob, std::string_view("page.main")}) {
        INFO("changed description of " << id);
        PresentationSchema otherDescription = schema;
        ElementDefinition* element = findElement(otherDescription, id);
        REQUIRE(element != nullptr);
        std::string description = element->description.value_or("");
        changeOneCharacter(description);
        element->description = description;
        const Lines differences = textDifferences(metadata, otherDescription);
        REQUIRE(differences.size() == 1);
        CHECK(differences.front().starts_with(std::string(id) + ": description"));
    }
}

TEST_CASE("Profundum_PresentationSchemaRevision", "[profundum][presentation]") {
    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);
    CHECK(schema.schemaRevision == ::Profundum::kPresentationSchemaRevision);
    CHECK(schema.schemaGeneration == 1);

    const auto schemaDocument = [&session] {
        return documentOf(session, Presentation::PresentationOperation::GetPresentationSchema,
                          Presentation::Wire::encodeEmptyRequest());
    };
    CHECK((schemaDocument() == schemaDocument()));

    // ---- The guards: a wrong number is refused with both values, the right numbers are accepted ----
    Presentation::ActionRequest action;
    action.elementId = kDepthKnob;
    action.action = ActionType::Highlight;
    Presentation::StateChangeRequest change;
    change.changes.push_back({.elementId = std::string(kDepthKnob),
                              .property = Presentation::StateProperty::Highlighted,
                              .value = true});
    const std::int64_t wrongRevision = schema.schemaRevision + 1;
    const std::int64_t wrongGeneration = schema.schemaGeneration + 1;

    action.schemaRevision = wrongRevision;
    change.schemaRevision = wrongRevision;
    checkMismatch(session.perform(action).error, wrongRevision, schema.schemaRevision, std::nullopt, std::nullopt);
    checkMismatch(session.setState(change).error, wrongRevision, schema.schemaRevision, std::nullopt, std::nullopt);

    action.schemaRevision = schema.schemaRevision;
    change.schemaRevision = schema.schemaRevision;
    action.schemaGeneration = wrongGeneration;
    change.schemaGeneration = wrongGeneration;
    checkMismatch(session.perform(action).error, std::nullopt, std::nullopt, wrongGeneration, schema.schemaGeneration);
    checkMismatch(session.setState(change).error, std::nullopt, std::nullopt, wrongGeneration, schema.schemaGeneration);
    session.drain();
    CHECK(overlayCount(session.frame()) == 0);

    action.schemaGeneration = schema.schemaGeneration;
    const Presentation::OperationRecord accepted =
        recordAfterDrain(session, session.perform(action).operationId);
    CHECK(Presentation::toWireName(accepted.status) == "completed");

    // ---- The comparison itself: CRLF is accepted, one changed character is not ----
    const std::string built = listingOf(schema);
    std::string withCrlf;
    for (const char c : built) {
        withCrlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    }
    CHECK(listingDifference(withCrlf, built).empty());
    std::string changed = built;
    changed[changed.find("label ") + 6] = '#';
    CHECK_FALSE(listingDifference(changed, built).empty());

    // ---- Seeded file sets ----
    const std::filesystem::path seeded = session.presetFolder() / "listings";
    std::filesystem::create_directories(seeded);
    for (const std::int64_t revision : {1, 2}) {
        std::ofstream(seeded / listingName(revision), std::ios::binary) << "schemaRevision " << revision << '\n';
    }
    CHECK_THAT(listingFileProblems(seeded, 2), Catch::Matchers::IsEmpty());
    CHECK(listingFileProblems(seeded, 3) == Lines{"missing: presentation-schema.r3.txt"});
    CHECK(listingFileProblems(seeded, 1) == Lines{"surplus: presentation-schema.r2.txt"});

    // ---- The committed listing ----
    const std::filesystem::path data(PROFUNDUM_TEST_DATA_DIR);
    CHECK_THAT(listingFileProblems(data, schema.schemaRevision), Catch::Matchers::IsEmpty());
    INFO("A changed listing needs a new schemaRevision and a new file; only during Phase 11 may r1 be edited.");
    const std::string difference = listingDifference(readBytes(data / listingName(schema.schemaRevision)), built);
    INFO(difference);
    CHECK(difference.empty());
}

// Writes the listing for the reviewer to read and copy into place (tasks.md, correction 4). Hidden: no test writes into
// the source tree by itself.
TEST_CASE("Profundum_PresentationSchemaListingWrite", "[.][presentation-listing]") {
    const std::string target = environmentVariable("PROFUNDUM_PRESENTATION_LISTING_OUT");
    INFO("Set PROFUNDUM_PRESENTATION_LISTING_OUT to the file to write.");
    REQUIRE_FALSE(target.empty());

    PresentationSession session;
    const std::string listing = listingOf(schemaOf(session));
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    out << listing;
    out.close();
    REQUIRE(out.good());
}

TEST_CASE("Profundum_PresentationElementText", "[profundum][presentation]") {
    const ForbiddenTextSearch search;
    CHECK(search.plainWordTags() == std::set<std::string>{"Character", "Mass", "Polyphony"});

    // ---- Seeded: one hit per rule, and only that rule; ordinary words break none ----
    CHECK(search.brokenRules("The view at 0x7ffd12ab.") == Lines{"address"});
    CHECK(search.brokenRules("Opens tag 9110.") == Lines{"tag number"});
    CHECK(search.brokenRules("A CScrollView of values.") == Lines{"class name"});  // by VSTGUI's naming
    CHECK(search.brokenRules("The HarmonicBarView of the page.") == Lines{"class name"});
    CHECK(search.brokenRules("Turns CoreDepth up.") == Lines{"control tag"});
    CHECK(search.brokenRules("Inside section-core-spectrum.") == Lines{"uidesc label"});
    CHECK_THAT(search.brokenRules("Mass, Polyphony and Character cost CPU below 19000 Hz."),
               Catch::Matchers::IsEmpty());

    // ---- All 275 elements ----
    PresentationSession session;
    const PresentationSchema schema = schemaOf(session);
    Lines problems;
    for (const ElementDefinition& element : schema.elements) {
        const std::string& id = element.elementId;
        const std::string description = element.description.value_or("");
        if (!Presentation::isValidElementId(id)) {
            problems.push_back(id + ": invalid identifier");
        }
        const std::size_t labelLength = Presentation::detail::presentationCodePointCount(element.label);
        if (labelLength < 1 || labelLength > 64) {
            problems.push_back(id + ": label of " + std::to_string(labelLength) + " characters");
        }
        const std::size_t descriptionLength = Presentation::detail::presentationCodePointCount(description);
        if (descriptionLength < 1 || descriptionLength > 512) {
            problems.push_back(id + ": description of " + std::to_string(descriptionLength) + " characters");
        }
        for (const std::string& text : {id, element.label, description}) {
            for (const std::string& rule : search.brokenRules(text)) {
                problems.push_back(std::format(R"({}: {} in "{}")", id, rule, text));
            }
        }
        if (element.type == ElementType::Tooltip) {
            // FR-016: one fixed sentence that names the parent's label (plan section 3.2).
            const ElementDefinition* parent = findElement(schema, element.parent.value_or(""));
            if (parent == nullptr ||
                description != "Shows the editor's own help text for " + parent->label + ".") {
                problems.push_back(std::format("{}: not the tooltips' sentence: {}", id, description));
            }
        }
    }
    CHECK_THAT(problems, Catch::Matchers::IsEmpty());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
