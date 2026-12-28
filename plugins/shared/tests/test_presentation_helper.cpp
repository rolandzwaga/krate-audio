// ==============================================================================
// Shared presentation helper - tables, their shapes, the view roster (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-005, FR-006, FR-009, FR-017; SC-003, SC-010)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.1, 3.2, 3.5, 7.2)
//
// The tables here are made up: shapes that neither product plugin has, or that only one has. No editor is opened.
// ==============================================================================

#include "presentation/helper/presentation_editor_adapter.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_service.h"
#include "presentation/helper/presentation_view_state.h"
#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"

#include "pluginterfaces/base/funknown.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

#ifndef KRATE_PRESENTATION_HELPER_DIR
#error "KRATE_PRESENTATION_HELPER_DIR must come from plugins/shared/tests/CMakeLists.txt"
#endif

using namespace Krate::Plugins::Presentation;

using Strings = std::vector<std::string>;

/// The expected list where there must be no problem.
[[nodiscard]] Strings none() { return {}; }

// ==============================================================================
// Rows and tables
// ==============================================================================

/// A row that breaks no rule, unless `id` or `parent` does. The key only has to be there: no view is bound.
[[nodiscard]] ElementRow madeUpRow(ElementType type, std::string_view id, std::string_view parent = {}) {
    ElementRow row;
    row.id = id;
    row.type = type;
    row.parent = parent;
    row.label = "Made-up element";
    row.description = "Stands for an element of a plugin.";
    row.key.controlTag = 1;
    return row;
}

[[nodiscard]] ElementRow withTooltip(ElementRow row) {
    row.hasTooltip = true;
    return row;
}

[[nodiscard]] ElementRow tabRow(std::string_view id, std::string_view parent, int segment, bool selectedByDefault) {
    ElementRow row = madeUpRow(ElementType::Tab, id, parent);
    row.rect = RectSource::StripSegment;
    row.segment = segment;
    row.selectedByDefault = selectedByDefault;
    return row;
}

[[nodiscard]] ElementRow compositeRow(std::string_view id, std::string_view parent) {
    ElementRow row = madeUpRow(ElementType::Region, id, parent);
    row.rect = RectSource::UnionOfChildren;
    row.key = {};
    return row;
}

[[nodiscard]] ElementRow browserRow(ElementType type, std::string_view id) {
    ElementRow row = madeUpRow(type, id);
    row.isPresetBrowser = true;
    return row;
}

[[nodiscard]] CapabilitySet madeUpCapabilities(bool withScrolling) {
    CapabilitySet set;
    for (std::size_t i = 0; i < WireNameTable<Capability>::kNames.size(); ++i) {
        const auto capability = static_cast<Capability>(i);
        if (withScrolling || capability != Capability::ScrollToElement) {
            set.addCapability(capability);
        }
    }
    return set;
}

/// Declares every capability but scrolling. `rows` and `texts` must outlive the result.
[[nodiscard]] ElementTable tableOf(std::span<const ElementRow> rows, std::span<const ParameterText> texts = {}) {
    ElementTable table;
    table.pluginId = "made_up";
    table.capabilities = madeUpCapabilities(false);
    table.maxHighlights = 8;
    table.rows = rows;
    table.parameterTexts = texts;
    return table;
}

// ==============================================================================
// The seven shapes of SC-003
// ==============================================================================

constexpr std::string_view kAbsent = "(absent)";

struct Shape {
    std::string_view name;
    std::string_view selectedTab;  // in the default state; kAbsent = the state must not have it
    std::vector<ElementRow> rows;
};

/// In each shape a row without a tooltip stands behind one with a tooltip or between two, so a tooltip that stands
/// beside its row gives a wrong order.
[[nodiscard]] std::vector<Shape> madeUpShapes() {
    using enum ElementType;
    return {
        {.name = "no top-level tab group",
         .selectedTab = kAbsent,
         .rows = {madeUpRow(Region, "strip"), tabRow("strip.first", "strip", 0, true),
                  tabRow("strip.second", "strip", 1, false),
                  withTooltip(madeUpRow(Control, "strip.level", "strip.first")), madeUpRow(Panel, "drawer"),
                  withTooltip(madeUpRow(Popup, "drawer.mode", "drawer")), browserRow(Popup, "header.presets")}},
        {.name = "tabs under a tab",
         .selectedTab = "page.second",
         .rows = {tabRow("page.first", "", 0, false), tabRow("page.second", "", 1, true),
                  tabRow("inner.first", "page.second", 0, false), tabRow("inner.second", "page.second", 1, true),
                  withTooltip(madeUpRow(Control, "inner.level", "inner.first")),
                  madeUpRow(Control, "inner.tone", "inner.second"), withTooltip(browserRow(Popup, "header.presets"))}},
        // The panel's group comes first, so that the first group of the table is not the top-level one.
        {.name = "tabs under a panel",
         .selectedTab = "page.first",
         .rows = {madeUpRow(Panel, "drawer"), tabRow("drawer.first", "drawer", 0, false),
                  tabRow("drawer.second", "drawer", 1, true),
                  withTooltip(madeUpRow(Control, "drawer.level", "drawer.second")), tabRow("page.first", "", 0, true),
                  tabRow("page.second", "", 1, false), withTooltip(madeUpRow(Popup, "page.mode", "page.first"))}},
        {.name = "no panel",
         .selectedTab = "page.first",
         .rows = {tabRow("page.first", "", 0, true), tabRow("page.second", "", 1, false),
                  compositeRow("page.group", "page.first"), withTooltip(madeUpRow(Control, "page.level", "page.group")),
                  madeUpRow(Section, "page.section", "page.second"),
                  withTooltip(madeUpRow(Popup, "page.mode", "page.section")), browserRow(Popup, "header.presets")}},
        {.name = "several panels",
         .selectedTab = "page.second",
         .rows = {tabRow("page.first", "", 0, false), tabRow("page.second", "", 1, true),
                  madeUpRow(Panel, "lower_panel"), withTooltip(madeUpRow(Control, "lower_panel.level", "lower_panel")),
                  madeUpRow(Panel, "upper_panel"), withTooltip(madeUpRow(Popup, "upper_panel.mode", "upper_panel")),
                  madeUpRow(Panel, "side_panel", "page.first"), browserRow(Popup, "header.presets")}},
        {.name = "no popup",
         .selectedTab = "page.first",
         .rows = {tabRow("page.first", "", 0, true), withTooltip(madeUpRow(Control, "page.level", "page.first")),
                  madeUpRow(Panel, "drawer"), withTooltip(madeUpRow(Control, "drawer.level", "drawer"))}},
        {.name = "no preset browser",
         .selectedTab = "page.first",
         .rows = {tabRow("page.first", "", 0, true), withTooltip(madeUpRow(Popup, "page.mode", "page.first")),
                  madeUpRow(Panel, "drawer"), withTooltip(madeUpRow(Popup, "drawer.mode", "drawer"))}},
    };
}

// ==============================================================================
// Table check
// ==============================================================================

constexpr std::size_t kNumTableRules = 11;

/// Base-26 letters (0 -> "a", 26 -> "aa"): an identifier segment without a digit breaks no rule.
[[nodiscard]] std::string letterName(std::size_t index) {
    std::string name;
    for (std::size_t n = index + 1; n > 0; n /= 26) {
        --n;
        name.insert(name.begin(), static_cast<char>('a' + static_cast<int>(n % 26)));
    }
    return name;
}

/// `names` must outlive the rows.
[[nodiscard]] std::vector<ElementRow> rowsNamed(std::span<const std::string> names) {
    std::vector<ElementRow> rows;
    rows.reserve(names.size());
    for (const std::string& name : names) {
        rows.push_back(madeUpRow(ElementType::Control, name));
    }
    return rows;
}

/// A problem as text, so that a failed comparison names the row and the rule.
[[nodiscard]] std::string problemText(std::string_view elementId, TableRule rule) {
    return std::string(elementId) + ": rule " + std::to_string(static_cast<int>(rule));
}

[[nodiscard]] Strings problemsOf(std::span<const ElementRow> rows) {
    Strings texts;
    for (const TableProblem& problem : checkElementTable(tableOf(rows))) {
        texts.push_back(problemText(problem.elementId, problem.rule));
    }
    return texts;
}

/// For a rule that several rows break together: at least one problem, all of `rule`, each on one of `elementIds`.
void checkOnlyRule(std::span<const ElementRow> rows, TableRule rule, const std::set<std::string>& elementIds) {
    const std::vector<TableProblem> problems = checkElementTable(tableOf(rows));
    CHECK_FALSE(problems.empty());
    for (const TableProblem& problem : problems) {
        CAPTURE(problemText(problem.elementId, problem.rule));
        CHECK(problem.rule == rule);
        CHECK(elementIds.contains(problem.elementId));
    }
}

/// Three rows without a problem, then `more`.
[[nodiscard]] std::vector<ElementRow> goodRowsAnd(const std::vector<ElementRow>& more) {
    std::vector<ElementRow> rows{tabRow("page.first", "", 0, true), tabRow("page.second", "", 1, false),
                                 withTooltip(madeUpRow(ElementType::Control, "page.level", "page.first"))};
    rows.insert(rows.end(), more.begin(), more.end());
    return rows;
}

struct BadTable {
    TableRule rule;
    std::string_view elementId;
    std::vector<ElementRow> rows;
};

// ==============================================================================
// The service
// ==============================================================================

/// A valid document for each operation, so that only the state of the service can refuse it.
[[nodiscard]] std::string requestFor(PresentationOperation operation) {
    switch (operation) {
    case PresentationOperation::NegotiatePresentationVersion:
        return Wire::encodePresentationRequest(VersionRange{.min = kApiVersion, .max = kApiVersion});
    case PresentationOperation::GetPresentationState:
        return Wire::encodePresentationRequest(StateQuery{});
    case PresentationOperation::PerformPresentationAction: {
        ActionRequest request;
        request.elementId = "page.second";
        request.action = ActionType::Select;
        return Wire::encodePresentationRequest(request);
    }
    case PresentationOperation::SetPresentationState: {
        StateChangeRequest request;
        request.changes.push_back({.elementId = "page.second", .property = StateProperty::Selected, .value = true});
        return Wire::encodePresentationRequest(request);
    }
    case PresentationOperation::GetOperationStatus:
    case PresentationOperation::CancelOperation:
        return Wire::encodeOperationIdRequest(1);
    case PresentationOperation::ClearAllHighlights:
    case PresentationOperation::ResetPresentationState:
        return Wire::encodePresentationRequest(OperationOptions{});
    case PresentationOperation::GetPresentationCapabilities:
    case PresentationOperation::GetLifecycleStatus:
    case PresentationOperation::GetPresentationSchema:
        break;
    }
    return Wire::encodeEmptyRequest();
}

/// Each of the eleven operations answers kNotInitialized and writes no document.
void checkEveryOperationIsRefused(PresentationService& service) {
    for (std::size_t i = 0; i < WireNameTable<PresentationOperation>::kNames.size(); ++i) {
        const auto operation = static_cast<PresentationOperation>(i);
        const std::string name(toWireName(operation));
        const std::string request = requestFor(operation);
        CAPTURE(name);
        PresentationResponseStream response;
        CHECK(service.invokeTransport(name.c_str(), request.c_str(), static_cast<Steinberg::int32>(request.size()),
                                      &response) == Steinberg::kNotInitialized);
        CHECK(response.bytes().empty());
    }
    CHECK(service.setReceiver(nullptr) == Steinberg::kNotInitialized);
}

/// No case here opens an editor, so the service has no reason to ask for an adapter.
[[nodiscard]] EditorAdapterFactory noAdapters() {
    return [](VSTGUI::VST3Editor& /*editor*/) -> std::unique_ptr<EditorAdapter> {
        FAIL_CHECK("the service asked for an adapter without an editor");
        return nullptr;
    };
}

// ==============================================================================
// Schema and state documents
// ==============================================================================

[[nodiscard]] Strings elementIdsOf(const PresentationSchema& schema) {
    Strings ids;
    for (const ElementDefinition& element : schema.elements) {
        ids.push_back(element.elementId);
    }
    return ids;
}

/// All rows in table order, then the tooltips in row order.
[[nodiscard]] Strings expectedElementIds(std::span<const ElementRow> rows) {
    Strings ids;
    for (const ElementRow& row : rows) {
        ids.emplace_back(row.id);
    }
    for (const ElementRow& row : rows) {
        if (row.hasTooltip) {
            ids.push_back(std::string(row.id) + ".tooltip");
        }
    }
    return ids;
}

/// "valid", or the field and the reason for which the contract's own validator refuses the document.
[[nodiscard]] std::string contractVerdict(const PresentationSchema& schema) {
    const std::optional<ValidationFailure> failure = validateSchemaDocument(schema);
    return failure.has_value() ? std::string(failure->field) + ": " + std::string(failure->reason) : "valid";
}

/// The element of that name; an empty one, after a failed check, when the document has none.
[[nodiscard]] ElementDefinition elementIn(const PresentationSchema& schema, std::string_view id) {
    const auto found = std::find_if(schema.elements.begin(), schema.elements.end(),
                                    [id](const ElementDefinition& element) { return element.elementId == id; });
    if (found == schema.elements.end()) {
        FAIL_CHECK("the schema document has no element " << id);
        return {};
    }
    return *found;
}

[[nodiscard]] std::string selectedTabIn(const ElementModel& model, const PresentationViewState& view) {
    return stateDocument(model, view, StateQuery{}).selectedTab.value_or(std::string(kAbsent));
}

// ==============================================================================
// View roster
// ==============================================================================

/// `source` without comments and without the contents of its string literals. A character literal is not tracked: a
/// quotation mark in one would hide the code behind it.
[[nodiscard]] std::string codeOnly(std::string_view source) {
    std::string code;
    std::size_t i = 0;
    while (i < source.size()) {
        const std::string_view rest = source.substr(i);
        if (rest.starts_with("//")) {
            i = std::min(source.find('\n', i), source.size());
        } else if (rest.starts_with("/*")) {
            const std::size_t closing = source.find("*/", i + 2);
            i = closing == std::string_view::npos ? source.size() : closing + 2;
            code += ' ';
        } else if (rest.front() == '"') {
            ++i;
            while (i < source.size() && source[i] != '"') {
                i += source[i] == '\\' ? 2 : 1;
            }
            ++i;
            code += "\"\"";
        } else {
            code += rest.front();
            ++i;
        }
    }
    return code;
}

struct BaseClause {
    std::string derived;
    std::string base;
};

/// One entry for each base of each class or struct that `code` defines.
[[nodiscard]] std::vector<BaseClause> baseClausesOf(const std::string& code) {
    // 1 = an enum, whose ": type" is no base; 2 = the name, with an export macro or `final` beside it; 3 = the bases.
    static const std::regex kDefinition(R"((\benum\s+)?\b(?:class|struct)\b([\w\s]+):(?!:)([^{;]*)\{)");
    std::vector<BaseClause> clauses;
    for (std::sregex_iterator match(code.begin(), code.end(), kDefinition); match != std::sregex_iterator(); ++match) {
        if ((*match)[1].matched) {
            continue;
        }
        std::string derived;
        std::istringstream names((*match)[2].str());
        for (std::string word; names >> word;) {
            if (word != "final") {
                derived = word;
            }
        }
        std::istringstream bases((*match)[3].str());
        for (std::string part; std::getline(bases, part, ',');) {
            std::string base;
            std::istringstream words(part);
            for (std::string word; words >> word;) {
                if (word != "public" && word != "protected" && word != "private" && word != "virtual") {
                    base += word;
                }
            }
            clauses.push_back({.derived = derived, .base = base});
        }
    }
    return clauses;
}

/// Every breach of the roster in the given headers. A base that is not named here is a problem, even one that is no
/// VSTGUI class: a view can also derive from another view, or name CView without its namespace.
[[nodiscard]] Strings rosterProblems(const Strings& sources) {
    Strings problems;
    Strings views;
    for (const std::string& source : sources) {
        for (const BaseClause& clause : baseClausesOf(codeOnly(source))) {
            if (clause.base == "VSTGUI::CView") {
                views.push_back(clause.derived);
            } else if (clause.base != "VSTGUI::OptionMenuListenerAdapter" && clause.base != "IPresentationProvider") {
                problems.push_back(clause.derived + " has the base " + clause.base);
            }
        }
    }
    std::sort(views.begin(), views.end());
    if (views != Strings{"PresentationHighlightView", "PresentationShadeView", "PresentationTooltipView"}) {
        std::string text = "the view classes are:";
        for (const std::string& view : views) {
            text += " " + view;
        }
        problems.push_back(text);
    }
    return problems;
}

[[nodiscard]] Strings helperHeaders() {
    Strings sources;
    for (const auto& entry : std::filesystem::directory_iterator(KRATE_PRESENTATION_HELPER_DIR)) {
        if (entry.path().extension() == ".h") {
            CAPTURE(entry.path().string());
            std::ifstream in(entry.path(), std::ios::binary);
            REQUIRE(in.is_open());
            sources.emplace_back(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
    }
    return sources;
}

// ==============================================================================
// Cases
// ==============================================================================

TEST_CASE("Shared_PresentationTableCheck", "[presentation][helper]") {
    using enum ElementType;
    namespace L = PresentationLimits;

    // What rows point to lives as long as the case.
    const std::string longLabel(L::kMaxLabelLength + 1, 'l');
    const std::string longDescription(L::kMaxDescriptionLength + 1, 'd');
    Strings names;  // one more than a table may have
    for (std::size_t i = 0; i <= L::kMaxSchemaElements; ++i) {
        names.push_back("part." + letterName(i));
    }

    SECTION("one bad table for each rule") {
        ElementRow labelRow = madeUpRow(Control, "page.tone", "page.first");
        labelRow.label = longLabel;
        ElementRow descriptionRow = madeUpRow(Control, "page.tone", "page.first");
        descriptionRow.description = longDescription;
        ElementRow textlessRow = withTooltip(madeUpRow(Control, "page.tone", "page.first"));
        textlessRow.description = {};

        const std::vector<BadTable> badTables{
            {.rule = TableRule::IdentifierInvalid,
             .elementId = "Page.Tone",
             .rows = goodRowsAnd({madeUpRow(Control, "Page.Tone", "page.first")})},
            {.rule = TableRule::IdentifierDuplicate,
             .elementId = "page.level",
             .rows = goodRowsAnd({madeUpRow(Control, "page.level", "page.second")})},
            {.rule = TableRule::ParentUnknown,
             .elementId = "page.tone",
             .rows = goodRowsAnd({madeUpRow(Control, "page.tone", "page.third")})},
            {.rule = TableRule::ParentCycle,
             .elementId = "loop",
             .rows = goodRowsAnd({madeUpRow(Region, "loop", "loop")})},
            {.rule = TableRule::TabGroupDefault,
             .elementId = "inner.only",
             .rows = goodRowsAnd({tabRow("inner.only", "page.second", 0, false)})},
            {.rule = TableRule::LabelBounds, .elementId = "page.tone", .rows = goodRowsAnd({labelRow})},
            {.rule = TableRule::DescriptionBounds, .elementId = "page.tone", .rows = goodRowsAnd({descriptionRow})},
            {.rule = TableRule::TooltipWithoutText, .elementId = "page.tone", .rows = goodRowsAnd({textlessRow})},
            {.rule = TableRule::CompositeWithoutView,
             .elementId = "page.group",
             .rows = goodRowsAnd({compositeRow("page.group", "page.first")})},
            {.rule = TableRule::UnsupportedType,
             .elementId = "page.scroller",
             .rows = goodRowsAnd({madeUpRow(ScrollContainer, "page.scroller", "page.first")})},
            // The row that is one too many: the last one.
            {.rule = TableRule::TooManyElements, .elementId = names.back(), .rows = rowsNamed(names)},
        };

        REQUIRE(problemsOf(goodRowsAnd({})) == none());  // so a problem below comes from the added row
        REQUIRE(badTables.size() == kNumTableRules);
        for (std::size_t i = 0; i < badTables.size(); ++i) {
            const BadTable& bad = badTables[i];
            REQUIRE(static_cast<std::size_t>(bad.rule) == i);  // every rule once
            CHECK(problemsOf(bad.rows) == Strings{problemText(bad.elementId, bad.rule)});
        }
    }

    SECTION("the other ways to break a rule") {
        ElementRow emptyLabel = madeUpRow(Control, "page.tone", "page.first");
        emptyLabel.label = {};
        CHECK(problemsOf(goodRowsAnd({emptyLabel})) == Strings{problemText("page.tone", TableRule::LabelBounds)});

        // The element's description is the row's text and its note; neither is too long alone.
        ElementRow longNote = madeUpRow(Control, "page.tone", "page.first");
        longNote.note = std::string_view(longDescription).substr(0, L::kMaxDescriptionLength);
        CHECK(problemsOf(goodRowsAnd({longNote})) == Strings{problemText("page.tone", TableRule::DescriptionBounds)});

        checkOnlyRule(goodRowsAnd({madeUpRow(Region, "loop.first", "loop.second"),
                                   madeUpRow(Region, "loop.second", "loop.first")}),
                      TableRule::ParentCycle, {"loop.first", "loop.second"});
        checkOnlyRule(goodRowsAnd({tabRow("inner.first", "page.second", 0, true),
                                   tabRow("inner.second", "page.second", 1, true)}),
                      TableRule::TabGroupDefault, {"inner.first", "inner.second"});

        // A derived tooltip is an element too: 4096 rows and one tooltip.
        std::vector<ElementRow> full = rowsNamed(std::span<const std::string>(names).first(L::kMaxSchemaElements));
        full.back().hasTooltip = true;
        CHECK(problemsOf(full) == Strings{problemText(full.back().id, TableRule::TooManyElements)});
    }

    SECTION("the preset browser is one popup") {
        checkOnlyRule(goodRowsAnd({browserRow(Popup, "header.presets"), browserRow(Popup, "header.more_presets")}),
                      TableRule::UnsupportedType, {"header.presets", "header.more_presets"});
        CHECK(problemsOf(goodRowsAnd({browserRow(Control, "header.presets")})) ==
              Strings{problemText("header.presets", TableRule::UnsupportedType)});
    }

    SECTION("every problem is reported, in the order of the rules") {
        ElementRow labelRow = madeUpRow(Control, "page.tone", "page.first");
        labelRow.label = longLabel;
        CHECK(problemsOf(goodRowsAnd({labelRow, madeUpRow(Control, "Page.Mode", "page.first")})) ==
              Strings{problemText("Page.Mode", TableRule::IdentifierInvalid),
                      problemText("page.tone", TableRule::LabelBounds)});
    }

    SECTION("each rule has a name of its own") {
        std::set<std::string_view> ruleNames;
        for (std::size_t i = 0; i < kNumTableRules; ++i) {
            ruleNames.insert(toText(static_cast<TableRule>(i)));
        }
        CHECK(ruleNames.size() == kNumTableRules);
        CHECK_FALSE(ruleNames.contains(""));
    }

    SECTION("what a table may have") {
        for (const Shape& shape : madeUpShapes()) {  // one of them has several panels
            CAPTURE(shape.name);
            CHECK(problemsOf(shape.rows) == none());
        }
        CHECK(problemsOf(rowsNamed(std::span<const std::string>(names).first(L::kMaxSchemaElements))) == none());

        // The limits count characters, not bytes.
        std::string longestLabel;
        for (std::size_t i = 0; i < L::kMaxLabelLength; ++i) {
            longestLabel += "\xC3\xA4";
        }
        ElementRow longest = madeUpRow(Control, "page.tone", "page.first");
        longest.label = longestLabel;
        longest.description = std::string_view(longDescription).substr(0, L::kMaxDescriptionLength);
        CHECK(problemsOf(goodRowsAnd({longest})) == none());
    }

    SECTION("a service with a refused table does not start") {
        const std::vector<ElementRow> rows = goodRowsAnd({madeUpRow(ScrollContainer, "page.scroller", "page.first")});
        PresentationService service(tableOf(rows), noAdapters());
        service.startService();
        const std::span<const TableProblem> problems = service.tableProblems();
        REQUIRE(problems.size() == 1);
        CHECK(problemText(problems.front().elementId, problems.front().rule) ==
              problemText("page.scroller", TableRule::UnsupportedType));
        checkEveryOperationIsRefused(service);

        service.editorOpened(nullptr);
        CHECK_FALSE(service.presetBrowserOpening());
        service.editorClosing(nullptr);
        service.stopService();
        service.stopService();
        checkEveryOperationIsRefused(service);
        // The destructor stops it once more.
    }

    SECTION("a service with a good table starts") {
        // The control for the section before: the same calls are refused only while the service is stopped.
        const std::vector<ElementRow> rows = goodRowsAnd({});
        PresentationService service(tableOf(rows), noAdapters());
        CHECK(service.tableProblems().empty());
        checkEveryOperationIsRefused(service);

        service.startService();
        const std::string request = Wire::encodeEmptyRequest();
        PresentationResponseStream response;
        const Steinberg::tresult answer = service.invokeTransport(
            "get_lifecycle_status", request.c_str(), static_cast<Steinberg::int32>(request.size()), &response);
        CHECK(answer == Steinberg::kResultOk);
        CHECK_FALSE(response.bytes().empty());

        service.stopService();
        checkEveryOperationIsRefused(service);
    }
}

TEST_CASE("Shared_PresentationTableShapes", "[presentation][helper]") {
    using enum ElementType;

    for (const Shape& shape : madeUpShapes()) {
        DYNAMIC_SECTION(shape.name) {
            const ElementTable table = tableOf(shape.rows);
            REQUIRE(checkElementTable(table).empty());
            const ElementModel model(table);

            const PresentationSchema schema = model.schemaDocument(1);
            CHECK(contractVerdict(schema) == "valid");
            CHECK(elementIdsOf(schema) == expectedElementIds(shape.rows));

            PresentationViewState view = defaultViewState(model);
            CHECK(selectedTabIn(model, view) == shape.selectedTab);

            const std::optional<std::size_t> group = model.topLevelGroup();
            REQUIRE(group.has_value() == (shape.selectedTab != kAbsent));
            if (group.has_value()) {
                REQUIRE(*group < view.selectedTabs.size());
                for (std::size_t row = 0; row < shape.rows.size(); ++row) {
                    if (shape.rows[row].type == Tab && shape.rows[row].parent.empty()) {
                        view.selectedTabs[*group] = row;
                        CHECK(selectedTabIn(model, view) == shape.rows[row].id);
                    }
                }
            }
        }
    }

    SECTION("the label of a tooltip") {
        // " tooltip" has 8 characters, and a label has 64 at most.
        const std::string fitting(56, 'f');
        const std::string tooLong(57, 't');
        std::vector<ElementRow> rows{withTooltip(madeUpRow(Control, "label.fitting")),
                                     withTooltip(madeUpRow(Control, "label.too_long"))};
        rows[0].label = fitting;
        rows[1].label = tooLong;

        const PresentationSchema schema = ElementModel(tableOf(rows)).schemaDocument(1);
        CHECK(contractVerdict(schema) == "valid");
        CHECK(elementIn(schema, "label.fitting.tooltip").label == fitting + " tooltip");
        CHECK(elementIn(schema, "label.too_long.tooltip").label == tooLong);
    }

    SECTION("the texts of a row") {
        const std::vector<ParameterText> texts{{.parameter = 3,
                                                .semanticId = "filter.tone",
                                                .title = "Tone",
                                                .description = "Sets the tone."}};
        std::vector<ElementRow> rows;
        for (const char* const id : {"text.plain", "text.own", "text.noted", "text.own_noted"}) {
            ElementRow row = madeUpRow(Control, id);
            row.label = {};
            row.description = {};
            row.parameters[0] = 3;
            rows.push_back(row);
        }
        rows[1].description = "Sets something else.";
        rows[2].note = "Works on this page only.";
        rows[3].description = "Sets something else.";
        rows[3].note = "Works on this page only.";

        const ElementTable table = tableOf(rows, texts);
        CHECK(checkElementTable(table).empty());
        const PresentationSchema schema = ElementModel(table).schemaDocument(1);
        CHECK(contractVerdict(schema) == "valid");
        const auto descriptionOf = [&schema](std::string_view id) {
            return elementIn(schema, id).description.value_or(std::string(kAbsent));
        };
        CHECK(elementIn(schema, "text.plain").label == "Tone");
        CHECK(descriptionOf("text.plain") == "Sets the tone.");
        CHECK(descriptionOf("text.own") == "Sets something else.");
        CHECK(descriptionOf("text.noted") == "Sets the tone. Works on this page only.");
        CHECK(descriptionOf("text.own_noted") == "Sets something else. Works on this page only.");
    }

    SECTION("a panel expands and collapses, and does not open and close") {
        // The contract allows a panel seven actions, and this table declares the capabilities for all of them.
        const std::vector<ElementRow> rows{madeUpRow(Panel, "drawer"), madeUpRow(Region, "display")};
        ElementTable table = tableOf(rows);
        table.capabilities = madeUpCapabilities(true);

        const PresentationSchema schema = ElementModel(table).schemaDocument(1);
        CHECK(contractVerdict(schema) == "valid");
        CHECK(elementIn(schema, "drawer").actions ==
              std::vector{ActionType::Expand, ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight,
                          ActionType::ScrollTo});
        CHECK(elementIn(schema, "display").actions ==
              std::vector{ActionType::Highlight, ActionType::ClearHighlight, ActionType::ScrollTo});
    }
}

TEST_CASE("Shared_PresentationHelperViewRoster", "[presentation][helper]") {
    const std::string highlight = "class PresentationHighlightView final : public VSTGUI::CView {};\n";
    const std::string shade = "class PresentationShadeView final : public VSTGUI::CView {};\n";
    const std::string tooltip = "class PresentationTooltipView final : public VSTGUI::CView {};\n";
    const std::string others =
        "class Menus final : public VSTGUI::OptionMenuListenerAdapter {};\n"
        "class Provider final : public IPresentationProvider {};\n"
        "enum class Mark : std::uint8_t { None };\n"
        "struct Plain { int a = 0; };\n"
        "class Later;\n"
        "// class Prose : public VSTGUI::CView {};\n"
        "/* class Prose : public VSTGUI::CView {}; */\n"
        "const char* const kText = \"class Prose : public VSTGUI::CView {\";\n";

    // The control: a problem below comes from the seed and not from the text around it.
    REQUIRE(rosterProblems({highlight, shade, tooltip, others}) == none());

    SECTION("a fourth view class is reported") {
        const Strings expected{
            "the view classes are: PresentationHighlightView PresentationShadeView PresentationTooltipView Third"};
        CHECK(rosterProblems({highlight, shade, tooltip, others, "class Third : public VSTGUI::CView {};\n"}) ==
              expected);
        const std::string secondBase =
            "struct Third\n    : public VSTGUI::OptionMenuListenerAdapter,\n      VSTGUI::CView\n{};\n";
        CHECK(rosterProblems({highlight, shade, tooltip, others, secondBase}) == expected);
    }

    SECTION("a missing view class is reported") {
        CHECK(rosterProblems({highlight, shade, others}) ==
              Strings{"the view classes are: PresentationHighlightView PresentationShadeView"});
        CHECK(rosterProblems({highlight, tooltip, others}) ==
              Strings{"the view classes are: PresentationHighlightView PresentationTooltipView"});
        CHECK(rosterProblems({shade, tooltip, others}) ==
              Strings{"the view classes are: PresentationShadeView PresentationTooltipView"});
    }

    SECTION("another base is reported") {
        CHECK(rosterProblems({highlight, shade, tooltip, others, "class Box : public VSTGUI::CViewContainer {};\n"}) ==
              Strings{"Box has the base VSTGUI::CViewContainer"});
        const std::string derived = "class Glow : public PresentationHighlightView {};\n";
        CHECK(rosterProblems({highlight, shade, tooltip, others, derived}) ==
              Strings{"Glow has the base PresentationHighlightView"});
    }

    SECTION("the helper's headers") {
        const Strings headers = helperHeaders();
        REQUIRE(headers.size() >= 11);  // plan 2.1; fewer = the wrong folder
        CHECK(rosterProblems(headers) == none());
    }
}

}} // namespace KRATE_UNITY_ID
