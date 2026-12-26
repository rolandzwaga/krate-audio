// Krate Demo Phase 13: the schema of the Presentation API, SC-001 to SC-005 (specs/krate-demo-phase13/plan.md, 7.2).
//
// Every schema and every answer comes through the real transport. The expectations come from the spec, the oracle's
// hand-written list, the live views, the controller's parameters and editor.uidesc. The row table and the bindings are
// read directly only where SC-002 is about them.

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"  // the session tags
#include "ui/icon_segment_button.h"
#include "ui/presentation_bindings.h"
#include "ui/preset_browser_view.h"
#include "ui/toggle_button.h"
#include "ui/update_banner_view.h"  // VersionLabel, UpdateBannerView

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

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
#include <functional>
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
#include <typeinfo>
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

using json = nlohmann::json;
using Lines = std::vector<std::string>;
using Presentation::ActionType;
using Presentation::ElementDefinition;
using Presentation::ElementType;
using Presentation::PresentationSchema;
using ::Seraphis::PresentationRow;
using ::Seraphis::UI::PresentationBindings;

// The spec's numbers (FR-011 to FR-016), not the plugin's constants.
constexpr std::size_t kElementCount = 245;
constexpr std::size_t kRowCount = 128;
constexpr std::size_t kTooltipCount = 117;
constexpr std::size_t kTabCount = 7;

constexpr std::string_view kDreamRing = "macros.macro_dream";  // shows in a new editor
constexpr std::string_view kBloomRing = "macros.macro_bloom";
constexpr std::string_view kGravityRing = "macros.macro_gravity";  // one of the six under the open drawer
constexpr std::string_view kConstellation = "cloud_view.constellation";
constexpr std::string_view kPresetBrowser = "header.preset_browser";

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
    REQUIRE(schema.elements.size() == kElementCount);
    return schema;
}

[[nodiscard]] const ElementDefinition* findElement(const PresentationSchema& schema, std::string_view id) {
    const auto it =
        std::ranges::find_if(schema.elements, [id](const ElementDefinition& e) { return e.elementId == id; });
    return it == schema.elements.end() ? nullptr : &*it;
}

/// A copy of the schema with one element changed, for the seeded negatives.
[[nodiscard]] PresentationSchema withElement(PresentationSchema schema, std::string_view id,
                                             const std::function<void(ElementDefinition&)>& change) {
    const auto it =
        std::ranges::find_if(schema.elements, [id](const ElementDefinition& e) { return e.elementId == id; });
    REQUIRE(it != schema.elements.end());
    change(*it);
    return schema;
}

[[nodiscard]] std::string readBytes(const std::filesystem::path& file) {
    INFO("file: " << file.string());
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in.is_open());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

[[nodiscard]] std::string lowered(std::string text) {
    std::ranges::transform(text, text.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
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

/// A control or popup that stands for one parameter: all but the preset browser (FR-013).
[[nodiscard]] bool standsForParameter(const ElementDefinition& element) {
    return (element.type == ElementType::Control || element.type == ElementType::Popup) &&
           element.elementId != kPresetBrowser;
}

// ==============================================================================
// SC-002: the table against the live tree
// ==============================================================================

/// FR-011 to FR-016, sorted.
[[nodiscard]] std::vector<ActionType> actionsOfType(ElementType type) {
    switch (type) {
    case ElementType::Panel:
        return {ActionType::Expand, ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tab:
        return {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Popup:
        return {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Control:
    case ElementType::Region:
        return {ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tooltip:
        return {ActionType::ShowTooltip, ActionType::HideTooltip};
    case ElementType::Section:
    case ElementType::ScrollContainer:
        break;
    }
    return {};  // Seraphis has no such element
}

/// An element's default as the listing writes it; "-" = none.
[[nodiscard]] std::string_view defaultText(const ElementDefinition& element) {
    const Presentation::ElementDefault values = element.defaultState.value_or(Presentation::ElementDefault{});
    if (values.selected.has_value()) {
        return *values.selected ? "selected" : "not_selected";
    }
    if (values.expanded.has_value()) {
        return *values.expanded ? "expanded" : "not_expanded";
    }
    return "-";
}

/// Every view below `container`. A preset browser is visited, its children are not.
void collectViews(VSTGUI::CViewContainer& container, std::vector<VSTGUI::CView*>& out) {
    for (std::uint32_t i = 0; i < container.getNbViews(); ++i) {
        VSTGUI::CView* const view = container.getView(i);
        if (view == nullptr) {
            continue;
        }
        out.push_back(view);
        if (dynamic_cast<Krate::Plugins::PresetBrowserView*>(view) != nullptr) {
            continue;
        }
        if (auto* const child = dynamic_cast<VSTGUI::CViewContainer*>(view); child != nullptr) {
            collectViews(*child, out);
        }
    }
}

[[nodiscard]] std::string tooltipOf(const VSTGUI::CView* view) {
    std::uint32_t size = 0;
    if (!view->getAttributeSize(VSTGUI::kCViewTooltipAttribute, size) || size == 0) {
        return {};
    }
    std::vector<char> buffer(static_cast<std::size_t>(size) + 1, '\0');
    std::uint32_t outSize = 0;
    if (!view->getAttribute(VSTGUI::kCViewTooltipAttribute, size, buffer.data(), outSize)) {
        return {};
    }
    return {buffer.data()};
}

/// -1 for a view that is no control or has no tag.
[[nodiscard]] std::int32_t tagOf(const VSTGUI::CView* view) {
    const auto* const control = dynamic_cast<const VSTGUI::CControl*>(view);
    return control == nullptr ? -1 : control->getTag();
}

/// Parameter tags are below the session tags.
[[nodiscard]] bool isParameterBound(const VSTGUI::CView* view) {
    return tagOf(view) >= 0 && tagOf(view) < ::Seraphis::UI::kSessionTagBase;
}

[[nodiscard]] bool isSessionTagged(const VSTGUI::CView* view) {
    return tagOf(view) >= ::Seraphis::UI::kSessionTagBase;
}

/// FR-015: the only custom views that are no element.
[[nodiscard]] bool isVersionLabel(const VSTGUI::CView* view) {
    return dynamic_cast<const Krate::Plugins::VersionLabel*>(view) != nullptr;
}
[[nodiscard]] bool isUpdateBanner(const VSTGUI::CView* view) {
    return dynamic_cast<const Krate::Plugins::UpdateBannerView*>(view) != nullptr;
}

/// What needs no element: the two custom views of FR-015, a text label, a container that only holds others. Compared by
/// exact class, so a custom view of a new class, or one that fell back to a plain CView, is not passed over.
[[nodiscard]] bool mayBeWithoutRow(const VSTGUI::CView* view) {
    if (tagOf(view) >= 0 || !tooltipOf(view).empty()) {
        return false;
    }
    return isVersionLabel(view) || isUpdateBanner(view) || typeid(*view) == typeid(VSTGUI::CTextLabel) ||
           typeid(*view) == typeid(VSTGUI::CViewContainer);
}

/// The reverse direction. A tab is a segment of the strip, and the strip has a row of its own, so tabs do not count.
/// One line per view that has not exactly one row and is not free to have none.
[[nodiscard]] Lines viewsWithoutTheirRow(VSTGUI::CFrame& frame, const PresentationBindings& bindings,
                                         std::span<const PresentationRow> rows) {
    std::map<const VSTGUI::CView*, std::size_t> rowsOfView;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const ::Seraphis::UI::BoundView* const bound = bindings.find(i);
        if (rows[i].type != ElementType::Tab && bound != nullptr && bound->view != nullptr) {
            ++rowsOfView[bound->view];
        }
    }
    std::vector<VSTGUI::CView*> views;
    collectViews(frame, views);
    Lines offending;
    for (const VSTGUI::CView* const view : views) {
        const auto it = rowsOfView.find(view);
        const std::size_t count = it == rowsOfView.end() ? 0 : it->second;
        if (count == 1 || (count == 0 && mayBeWithoutRow(view))) {
            continue;
        }
        offending.push_back(std::format(R"({} rows for the view with tag {}, a {} with the tooltip "{}")", count,
                                        tagOf(view), typeid(*view).name(), tooltipOf(view)));
    }
    return offending;
}

// ==============================================================================
// SC-003: Appendix A
// ==============================================================================

struct ParameterFact {
    std::int32_t vstId;
    std::string_view id;
};
/// Appendix A of the spec, word for word.
constexpr std::array<ParameterFact, 107> kAppendixA{{
    {.vstId = 0, .id = "global.master_gain"},
    {.vstId = 1, .id = "global.polyphony"},
    {.vstId = 2, .id = "global.soft_limit"},
    {.vstId = 3, .id = "global.seed"},
    {.vstId = 100, .id = "macro.dream"},
    {.vstId = 101, .id = "macro.bloom"},
    {.vstId = 102, .id = "macro.dissolve"},
    {.vstId = 103, .id = "macro.gravity"},
    {.vstId = 104, .id = "macro.entropy"},
    {.vstId = 200, .id = "cloud.richness"},
    {.vstId = 201, .id = "cloud.inharmonicity"},
    {.vstId = 202, .id = "cloud.tilt"},
    {.vstId = 203, .id = "cloud.mutation"},
    {.vstId = 204, .id = "cloud.gravity"},
    {.vstId = 205, .id = "cloud.drift_depth"},
    {.vstId = 206, .id = "cloud.drift_smoothness"},
    {.vstId = 207, .id = "cloud.stereo_spread"},
    {.vstId = 208, .id = "cloud.attack"},
    {.vstId = 209, .id = "cloud.decay"},
    {.vstId = 210, .id = "cloud.env_offset_spread"},
    {.vstId = 400, .id = "morph.entropy"},
    {.vstId = 401, .id = "morph.bloom"},
    {.vstId = 402, .id = "morph.position"},
    {.vstId = 403, .id = "morph.travel_mode"},
    {.vstId = 404, .id = "morph.travel_rate"},
    {.vstId = 405, .id = "morph.sync"},
    {.vstId = 406, .id = "morph.sync_note"},
    {.vstId = 407, .id = "morph.waypoint_interval"},
    {.vstId = 408, .id = "morph.state_count"},
    {.vstId = 409, .id = "morph.state_a"},
    {.vstId = 410, .id = "morph.state_b"},
    {.vstId = 411, .id = "morph.state_c"},
    {.vstId = 412, .id = "morph.state_d"},
    {.vstId = 600, .id = "life.spatial_depth"},
    {.vstId = 601, .id = "life.spatial_rate"},
    {.vstId = 602, .id = "life.spatial_coupling"},
    {.vstId = 603, .id = "life.spatial_growth"},
    {.vstId = 604, .id = "life.voice_width"},
    {.vstId = 700, .id = "env.mode"},
    {.vstId = 701, .id = "env.growth_duration"},
    {.vstId = 702, .id = "env.stage_one"},
    {.vstId = 703, .id = "env.stage_two"},
    {.vstId = 704, .id = "env.release"},
    {.vstId = 800, .id = "body.material"},
    {.vstId = 801, .id = "body.resonance"},
    {.vstId = 802, .id = "body.damping"},
    {.vstId = 803, .id = "body.key_tracking"},
    {.vstId = 804, .id = "body.drive"},
    {.vstId = 805, .id = "body.mix"},
    {.vstId = 806, .id = "body.cloud_mix"},
    {.vstId = 807, .id = "body.cloud_decay"},
    {.vstId = 808, .id = "body.cloud_size"},
    {.vstId = 809, .id = "body.cloud_damping"},
    {.vstId = 810, .id = "body.width"},
    {.vstId = 811, .id = "body.input_agc"},
    {.vstId = 812, .id = "body.resonator_bypass"},
    {.vstId = 1000, .id = "atmos.level"},
    {.vstId = 1001, .id = "atmos.blur"},
    {.vstId = 1002, .id = "atmos.density"},
    {.vstId = 1003, .id = "atmos.grain_size"},
    {.vstId = 1004, .id = "atmos.drift_depth"},
    {.vstId = 1005, .id = "atmos.pan_spread"},
    {.vstId = 1006, .id = "atmos.decorrelation"},
    {.vstId = 1007, .id = "atmos.freeze_mix"},
    {.vstId = 1008, .id = "atmos.freeze"},
    {.vstId = 1009, .id = "atmos.drift_smoothness"},
    {.vstId = 1010, .id = "atmos.drift_range"},
    {.vstId = 1011, .id = "atmos.jitter"},
    {.vstId = 1012, .id = "atmos.position"},
    {.vstId = 1013, .id = "atmos.position_spread"},
    {.vstId = 1014, .id = "atmos.pitch"},
    {.vstId = 1015, .id = "atmos.pitch_spread"},
    {.vstId = 1016, .id = "atmos.grain_envelope"},
    {.vstId = 1200, .id = "aether.mix"},
    {.vstId = 1201, .id = "aether.size"},
    {.vstId = 1202, .id = "aether.density"},
    {.vstId = 1203, .id = "aether.decay"},
    {.vstId = 1204, .id = "aether.freeze"},
    {.vstId = 1205, .id = "aether.dimensionality"},
    {.vstId = 1206, .id = "aether.damping"},
    {.vstId = 1207, .id = "aether.pre_delay"},
    {.vstId = 1208, .id = "aether.mod_depth"},
    {.vstId = 1209, .id = "aether.mod_smoothness"},
    {.vstId = 1210, .id = "aether.shimmer_octave"},
    {.vstId = 1211, .id = "aether.shimmer_fifth"},
    {.vstId = 1212, .id = "aether.bloom_send"},
    {.vstId = 1213, .id = "aether.bloom_decay"},
    {.vstId = 1214, .id = "aether.spectral_diffusion"},
    {.vstId = 1215, .id = "aether.size_breath"},
    {.vstId = 1216, .id = "aether.tide_depth"},
    {.vstId = 1217, .id = "aether.width"},
    {.vstId = 1400, .id = "fx.saturation"},
    {.vstId = 1410, .id = "fx.delay_mix"},
    {.vstId = 1411, .id = "fx.delay_time"},
    {.vstId = 1412, .id = "fx.delay_spread"},
    {.vstId = 1413, .id = "fx.delay_spread_direction"},
    {.vstId = 1414, .id = "fx.delay_feedback"},
    {.vstId = 1415, .id = "fx.delay_tilt"},
    {.vstId = 1416, .id = "fx.delay_diffusion"},
    {.vstId = 1417, .id = "fx.delay_width"},
    {.vstId = 1418, .id = "fx.delay_sync"},
    {.vstId = 1419, .id = "fx.delay_sync_note"},
    {.vstId = 1430, .id = "fx.spectral_freeze"},
    {.vstId = 1440, .id = "fx.stereo_width"},
    {.vstId = 1441, .id = "fx.wander_depth"},
    {.vstId = 1442, .id = "fx.wander_rate"},
    {.vstId = 1443, .id = "fx.azimuth_depth"},
}};

/// Every parameter the controller registers: VST ID -> title.
[[nodiscard]] std::map<std::int32_t, std::string> registeredTitles(::Seraphis::Controller& controller) {
    std::map<std::int32_t, std::string> titles;
    const Steinberg::int32 count = controller.getParameterCount();
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        std::string title;
        for (const Steinberg::Vst::TChar c : info.title) {
            if (c == 0) {
                break;
            }
            const bool ascii = c < 128;
            REQUIRE(ascii);  // so no conversion is needed
            title += static_cast<char>(c);
        }
        titles[static_cast<std::int32_t>(info.id)] = title;
    }
    REQUIRE(titles.size() == static_cast<std::size_t>(count));  // no ID twice
    return titles;
}

/// Every element of a parameter whose label is not the parameter's title, one line each.
[[nodiscard]] Lines labelDifferences(const PresentationSchema& schema,
                                     const std::map<std::string, std::string, std::less<>>& titles) {
    Lines differences;
    for (const ElementDefinition& element : schema.elements) {
        if (!standsForParameter(element)) {
            continue;
        }
        const auto title =
            element.relatedParameters.size() == 1 ? titles.find(element.relatedParameters.front()) : titles.end();
        if (title == titles.end()) {
            differences.push_back(element.elementId + ": not exactly one parameter of the controller");
        } else if (element.label != title->second) {
            differences.push_back(std::format(R"({}: the label is "{}", the controller has "{}")", element.elementId,
                                              element.label, title->second));
        }
    }
    return differences;
}

// ==============================================================================
// SC-004: the listing (plan section 4, in the block format of Profundum's)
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
        out << "default " << defaultText(element) << '\n';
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
// SC-005: the element texts
// ==============================================================================

[[nodiscard]] std::string withoutXmlComments(std::string xml) {
    for (std::size_t at = xml.find("<!--"); at != std::string::npos; at = xml.find("<!--", at)) {
        const std::size_t end = xml.find("-->", at);
        REQUIRE(end != std::string::npos);
        xml.erase(at, end + 3 - at);
    }
    return xml;
}

/// What stands between `opening` and the next quote, for each place where `opening` occurs.
[[nodiscard]] std::set<std::string> quotedAfter(const std::string& xml, std::string_view opening) {
    std::set<std::string> values;
    for (std::size_t at = xml.find(opening); at != std::string::npos; at = xml.find(opening, at)) {
        at += opening.size();
        const std::size_t end = xml.find('"', at);
        REQUIRE(end != std::string::npos);
        REQUIRE(end > at);
        values.insert(xml.substr(at, end - at));
    }
    return values;
}

/// What no element text may hold (FR-017). The names are read from editor.uidesc, so a new one is searched for too.
class ForbiddenTextSearch {
public:
    ForbiddenTextSearch() {
        const std::string uidesc =
            withoutXmlComments(readBytes(std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc"));
        classNames_.merge(quotedAfter(uidesc, " class=\""));
        classNames_.merge(quotedAfter(uidesc, "custom-view-name=\""));
        for (const std::string& name : quotedAfter(uidesc, "<control-tag name=\"")) {
            const bool innerCapital = std::any_of(name.begin() + 1, name.end(), [](unsigned char c) {
                return std::isupper(c) != 0;
            });
            (innerCapital ? controlTags_ : plainWordTags_).insert(name);
        }
        // A scan that found nothing would make every search pass.
        REQUIRE(controlTags_.size() + plainWordTags_.size() == kAppendixA.size());
        REQUIRE(classNames_.contains("MacroRingKnob"));
        REQUIRE(classNames_.contains("DrawerContainer"));
    }

    /// Control tags that are one ordinary word, which are not searched for: the exemption of FR-017.
    [[nodiscard]] const std::set<std::string>& plainWordTags() const { return plainWordTags_; }

    /// The rules that the text breaks.
    [[nodiscard]] Lines brokenRules(const std::string& text) const {
        const auto holdsOneOf = [&text](const std::set<std::string>& names) {
            return std::ranges::any_of(
                names, [&text](const std::string& name) { return text.find(name) != std::string::npos; });
        };
        Lines broken;
        if (std::regex_search(text, address_)) {
            broken.emplace_back("address");
        }
        if (std::regex_search(text, coordinate_)) {
            broken.emplace_back("coordinate");
        }
        if (std::regex_search(text, size_)) {
            broken.emplace_back("size");
        }
        if (std::regex_search(text, sessionTag_)) {
            broken.emplace_back("tag number");
        }
        if (std::regex_search(text, vstguiClass_) || holdsOneOf(classNames_)) {
            broken.emplace_back("class name");
        }
        if (holdsOneOf(controlTags_)) {
            broken.emplace_back("control tag");
        }
        return broken;
    }

private:
    std::regex address_{"0[xX][0-9a-fA-F]+"};
    // "(24, 518)"; "x 24", "y=518", but not the x of "1000 x 700", which is a size.
    std::regex coordinate_{R"(\(\s*-?[0-9]+(\.[0-9]+)?\s*[,;]\s*-?[0-9]|(^|[^0-9\s])\s*\b[xXyY]\s*[=:]?\s*-?[0-9])"};
    // "1000 x 700", also with the multiplication sign in UTF-8; "96 px", "250 units".
    std::regex size_{"[1-9][0-9]*\\s*(x|\xC3\x97)\\s*[0-9]|[0-9]\\s*(px|pixels?|units?)\\b"};
    std::regex sessionTag_{"(^|[^0-9])9[0-9]{3}([^0-9]|$)"};
    std::regex vstguiClass_{R"(\bC[A-Z][a-z][A-Za-z]*)"};  // CViewContainer, COptionMenu
    // The classes that editor.uidesc does not name, because the controller or another view creates them.
    std::set<std::string> classNames_{"ZoomOptionMenu",    "OutlineBrowserButton",    "PresetBrowserView",
                                      "UpdateBannerView",  "GenericOptionMenu",       "SeraphisEditSubController",
                                      "PresentationTooltipView", "PresentationHighlightView"};
    std::set<std::string> controlTags_;
    std::set<std::string> plainWordTags_;
};

struct FixedLabel {
    std::string_view id;
    std::string_view label;
};
/// FR-017's table: every element that stands for no parameter and is no tooltip.
constexpr std::array<FixedLabel, 18> kFixedLabels{{
    {.id = "drawer", .label = "Drawer"},
    {.id = "page.cloud", .label = "Cloud"},
    {.id = "page.morph", .label = "Morph"},
    {.id = "page.body", .label = "Body"},
    {.id = "page.atmos", .label = "Atmos"},
    {.id = "page.aether", .label = "Aether"},
    {.id = "page.fx", .label = "FX"},
    {.id = "page.life_env", .label = "Life/Env"},
    {.id = "drawer.handle", .label = "DEEP"},
    {.id = "drawer.tab_switch", .label = "Drawer Tabs"},
    {.id = kConstellation, .label = "Constellation"},
    {.id = "cloud_view.edit_mode", .label = "EDIT"},
    {.id = "cloud_view.blend", .label = "Blend A to B"},
    {.id = "cloud_view.tilt", .label = "Tilt dB/oct"},
    {.id = "morph.edit_slot", .label = "Edit slot"},
    {.id = "header.zoom", .label = "Zoom"},
    {.id = kPresetBrowser, .label = "Preset Browser"},
    {.id = "editor.update_check", .label = "Check for Updates"},
}};

/// Plan section 3.2: the one sentence of the elements that the open drawer covers.
constexpr std::string_view kCoveredSentence =
    "The open drawer covers it: it cannot be shown while the drawer is open. Collapse the drawer first.";

/// FR-017: `covered` and only they say that the drawer must be collapsed first; the constellation says that its lower
/// part is covered; the drawer names the covered elements and says what to do about highlights. One line per fault.
[[nodiscard]] Lines coverTextProblems(const PresentationSchema& schema, const std::set<std::string>& covered) {
    Lines problems;
    const auto descriptionOf = [&schema](std::string_view id) {
        const ElementDefinition* const element = findElement(schema, id);
        return element == nullptr ? std::string() : element->description.value_or("");
    };
    for (const ElementDefinition& element : schema.elements) {
        const std::string description = element.description.value_or("");
        if (covered.contains(element.elementId)) {
            if (description.find(kCoveredSentence) == std::string::npos) {
                problems.push_back(element.elementId + ": the sentence of a covered element is missing");
            }
        } else if (lowered(description).find("collapse the drawer first") != std::string::npos) {
            problems.push_back(element.elementId + ": has the sentence but is not covered");
        }
    }

    const std::string constellation = lowered(descriptionOf(kConstellation));
    for (const std::string_view word : {"lower part", "cover", "drawer"}) {
        if (constellation.find(word) == std::string::npos) {
            problems.push_back(std::format(R"({}: does not say "{}")", kConstellation, word));
        }
    }

    const std::string drawer = descriptionOf("drawer");
    for (const std::string& id : covered) {
        const ElementDefinition* const element = findElement(schema, id);
        if (element == nullptr || drawer.find(element->label) == std::string::npos) {
            problems.push_back("drawer: does not name " + id);
        }
    }
    for (const std::string_view word : {"cover", "clear", "highlight", "before"}) {
        if (lowered(drawer).find(word) == std::string::npos) {
            problems.push_back(std::format(R"(drawer: does not say "{}")", word));
        }
    }
    return problems;
}

/// The description of a tooltip element around its parent's label.
struct TooltipSentence {
    std::string before;
    std::string after;
};

}  // namespace

TEST_CASE("Seraphis_PresentationDiscovery", "[seraphis][presentation]") {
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
        .takeEvents = [&session] { return decodeEvents(session.takeEvents()); },
        .observeEvents = {},  // for checkPanel only
        .forbiddenText = {},
    };
    checkDiscovery(hooks);
    session.closeEditor();

    // FR-008: 1.0 is agreed, and a range without major 1 is refused, below and above.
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
    CHECK(report.pluginId == "seraphis");
    CHECK(report.capabilities.capabilityCount() == 9);
    for (const Capability capability :
         {Capability::TabSelection, Capability::PanelExpansion, Capability::PopupControl, Capability::Highlighting,
          Capability::TooltipControl, Capability::StateInspection, Capability::StateRestoration,
          Capability::AsyncCompletion, Capability::EventNotifications}) {
        INFO("capability " << Presentation::toWireName(capability));
        CHECK(report.capabilities.hasCapability(capability));
    }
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

TEST_CASE("Seraphis_PresentationSchemaMatchesEditor", "[seraphis][presentation]") {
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
    CHECK(countByType == std::map<std::string_view, std::size_t>{{"panel", 1},  {"tab", 7},     {"control", 96},
                                                                 {"popup", 15}, {"region", 9}, {"tooltip", 117}});

    // The 128 elements that are no tooltip, in the oracle's order; then the tooltips in the order of their parents.
    std::size_t nextTooltip = kRowCount;
    for (std::size_t i = 0; i < kOracleElements.size(); ++i) {
        const OracleElement& oracle = kOracleElements[i];
        const ElementDefinition& element = schema.elements[i];
        INFO("element " << i << ", " << oracle.id);
        CHECK(element.elementId == oracle.id);
        CHECK(Presentation::toWireName(element.type) == Presentation::toWireName(oracle.type));
        CHECK(element.parent.value_or("") == oracle.parent);
        if (oracle.hasTooltip) {
            REQUIRE(nextTooltip < schema.elements.size());
            const ElementDefinition& tooltip = schema.elements[nextTooltip++];
            CHECK(tooltip.elementId == std::string(oracle.id) + ".tooltip");
            CHECK(Presentation::toWireName(tooltip.type) == "tooltip");
            CHECK(tooltip.parent.value_or("") == oracle.id);
        }
    }
    CHECK(nextTooltip == kElementCount);

    Lines wrongActions;
    Lines wrongDefaults;
    for (const ElementDefinition& element : schema.elements) {
        std::vector<ActionType> actions = element.actions;
        std::ranges::sort(actions);
        if (actions != actionsOfType(element.type)) {
            wrongActions.push_back(element.elementId);
        }
        std::string_view expected = "-";
        if (element.type == ElementType::Panel) {
            expected = "not_expanded";
        } else if (element.type == ElementType::Tab) {
            expected = element.elementId == "page.cloud" ? "selected" : "not_selected";
        }
        if (defaultText(element) != expected) {
            wrongDefaults.push_back(element.elementId);
        }
    }
    CHECK_THAT(wrongActions, Catch::Matchers::IsEmpty());
    CHECK_THAT(wrongDefaults, Catch::Matchers::IsEmpty());

    // ---- Every row has exactly one live view, the tabs the seven segments of the one strip ----
    const std::span<const PresentationRow> table = ::Seraphis::presentationRows();
    REQUIRE(table.size() == kRowCount);
    const PresentationBindings bindings = PresentationBindings::bind(frame);
    CHECK_THAT(bindings.unboundRows(), Catch::Matchers::IsEmpty());
    const auto* const strip =
        dynamic_cast<const Krate::Plugins::IconSegmentButton*>(viewOf(session, "drawer.tab_switch"));
    REQUIRE(strip != nullptr);
    const std::string segmentNames = strip->getSegmentNames();
    CHECK(static_cast<std::size_t>(std::ranges::count(segmentNames, ',')) + 1 == kTabCount);

    std::set<const VSTGUI::CView*> ownViews;
    std::vector<int> segments;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const PresentationRow& row = table[i];
        INFO("row " << i << ", " << row.id);
        CHECK(schema.elements[i].elementId == row.id);  // the element index is the row index
        CHECK(::Seraphis::findPresentationElement(row.id) == std::optional<std::size_t>(i));
        const ::Seraphis::UI::BoundView* const bound = bindings.find(i);
        REQUIRE(bound != nullptr);
        REQUIRE(bound->view != nullptr);
        CHECK(bound->view == viewOf(session, row.id));
        CHECK(bound->insideDrawer == (kOracleElements[i].place != ::Seraphis::ViewPlace::Surface));
        if (row.type == ElementType::Tab) {
            CHECK(bound->view == strip);
            segments.push_back(bound->segment);
            const VSTGUI::CRect expected = expectedRect(session, row.id);
            const VSTGUI::CRect live = bindings.liveRect(i);
            CHECK(live.left == Catch::Approx(expected.left).margin(0.01));
            CHECK(live.top == Catch::Approx(expected.top).margin(0.01));
            CHECK(live.right == Catch::Approx(expected.right).margin(0.01));
            CHECK(live.bottom == Catch::Approx(expected.bottom).margin(0.01));
            continue;
        }
        ownViews.insert(bound->view);
        CHECK(row.hasTooltip != tooltipOf(bound->view).empty());  // exactly the views with a tooltip have the element
    }
    CHECK(segments == std::vector<int>{0, 1, 2, 3, 4, 5, 6});
    CHECK(ownViews.size() == kRowCount - kTabCount);  // no view stands for two rows

    // The tooltips belong to the rows that say so.
    REQUIRE(::Seraphis::tooltipRows().size() == kTooltipCount);
    for (std::size_t i = 0; i < kTooltipCount; ++i) {
        const std::size_t row = ::Seraphis::tooltipRows()[i];
        INFO("tooltip " << i << " of row " << row);
        REQUIRE(row < table.size());
        CHECK(table[row].hasTooltip);
        CHECK(::Seraphis::rowOfElement(kRowCount + i) == row);
        const std::string id = std::string(table[row].id) + ".tooltip";
        CHECK(schema.elements[kRowCount + i].elementId == id);
        CHECK(::Seraphis::findPresentationElement(id) == std::optional<std::size_t>(kRowCount + i));
    }

    // ---- Every live view has exactly one row, or is free to have none ----
    std::vector<VSTGUI::CView*> views;
    collectViews(frame, views);
    CHECK(std::ranges::count_if(views, isParameterBound) == 110);
    CHECK(std::ranges::count_if(views, isSessionTagged) == 7);
    CHECK(std::ranges::count_if(views, [](const VSTGUI::CView* view) { return !tooltipOf(view).empty(); }) == 117);
    CHECK(std::ranges::count_if(views, isVersionLabel) == 1);
    CHECK(std::ranges::count_if(views, isUpdateBanner) == 1);
    CHECK_THAT(viewsWithoutTheirRow(frame, bindings, table), Catch::Matchers::IsEmpty());

    // ---- Seeded: a table without one row leaves a live view over ----
    const std::size_t dream = required(::Seraphis::findPresentationElement(kDreamRing));
    REQUIRE(dream < table.size());
    std::vector<PresentationRow> oneRowShort(table.begin(), table.end());
    oneRowShort.erase(oneRowShort.begin() + static_cast<std::ptrdiff_t>(dream));
    const PresentationBindings shortBindings = PresentationBindings::bind(frame, oneRowShort);
    CHECK_THAT(shortBindings.unboundRows(), Catch::Matchers::IsEmpty());
    const Lines orphans = viewsWithoutTheirRow(frame, shortBindings, oneRowShort);
    REQUIRE(orphans.size() == 1);
    CHECK(orphans.front().starts_with(
        std::format("0 rows for the view with tag {},", static_cast<std::int32_t>(::Seraphis::kMacroDreamId))));

    // Seeded: the header's switch looked for on the page. Two rows then share one view and one has none.
    const std::size_t headerFreeze = required(::Seraphis::findPresentationElement("header.atmos_freeze"));
    REQUIRE(headerFreeze < table.size());
    std::vector<PresentationRow> wrongPlace(table.begin(), table.end());
    wrongPlace[headerFreeze].key.place = ::Seraphis::ViewPlace::Page3;
    CHECK(viewsWithoutTheirRow(frame, PresentationBindings::bind(frame, wrongPlace), wrongPlace).size() == 2);

    // ---- Seeded: a row with a wrong key ----
    std::vector<PresentationRow> wrongKey(table.begin(), table.end());
    wrongKey[dream].key.tag = ::Seraphis::UI::kSessionTagBase - 1;  // no control has it
    CHECK(PresentationBindings::bind(frame, wrongKey).unboundRows() == std::vector<std::size_t>{dream});

    ::Seraphis::PresentationTestAccess::rebind(session.controller(), wrongKey);
    const Presentation::OperationRecord unbound =
        recordAfterDrain(session, session.perform(kDreamRing, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(unbound.status) == "failed");
    const Presentation::PresentationError error = required(unbound.error);
    CHECK(Presentation::toWireName(error.code) == "action_execution_failed");
    CHECK(error.reason.value_or("") == "view_not_bound");
    CHECK(overlayCount(&frame) == 0);
    const Presentation::OperationRecord neighbour =
        recordAfterDrain(session, session.perform(kBloomRing, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(neighbour.status) == "completed");  // the other rows still work

    // The same request succeeds with the real table, so the wrong key was the cause.
    ::Seraphis::PresentationTestAccess::rebind(session.controller(), table);
    const Presentation::OperationRecord boundAgain =
        recordAfterDrain(session, session.perform(kDreamRing, ActionType::Highlight).operationId);
    CHECK(Presentation::toWireName(boundAgain.status) == "completed");
}

TEST_CASE("Seraphis_PresentationRelatedParameters", "[seraphis][presentation]") {
    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);

    // ---- The 107 are all the parameters that the controller registers ----
    const std::map<std::int32_t, std::string> registered = registeredTitles(session.controller());
    std::map<std::string, std::int32_t, std::less<>> vstIds;
    std::map<std::string, std::string, std::less<>> titles;  // by semantic ID
    std::set<std::string> allParameters;
    std::set<std::int32_t> allVstIds;
    for (const ParameterFact& parameter : kAppendixA) {
        INFO("parameter " << parameter.id);
        const auto it = registered.find(parameter.vstId);
        REQUIRE(it != registered.end());
        vstIds.emplace(parameter.id, parameter.vstId);
        titles.emplace(parameter.id, it->second);
        allParameters.emplace(parameter.id);
        allVstIds.insert(parameter.vstId);
    }
    CHECK(allParameters.size() == kAppendixA.size());
    CHECK(allVstIds.size() == kAppendixA.size());
    CHECK(registered.size() == kAppendixA.size());

    // ---- The parameter of every element ----
    std::set<std::string> covered;
    std::set<std::string> shownTwice;
    std::size_t parameterElements = 0;
    for (const ElementDefinition& element : schema.elements) {
        INFO("element " << element.elementId);
        CHECK_FALSE(allParameters.contains(element.elementId));  // DS5: identifiers are unique across kinds
        if (!standsForParameter(element)) {
            CHECK_THAT(element.relatedParameters, Catch::Matchers::IsEmpty());
            continue;
        }
        ++parameterElements;
        REQUIRE(element.relatedParameters.size() == 1);
        const std::string& parameter = element.relatedParameters.front();
        INFO("related parameter " << parameter);
        const auto vstId = vstIds.find(parameter);
        REQUIRE(vstId != vstIds.end());
        CHECK(tagOf(viewOf(session, element.elementId)) == vstId->second);
        if (!covered.insert(parameter).second) {
            shownTwice.insert(parameter);
        }

        // DS5: <area>.<parameter ID with "." written as "_">; on a page the area is the page's name.
        const std::string area = element.elementId.substr(0, element.elementId.find('.'));
        std::string flat = parameter;
        std::ranges::replace(flat, '.', '_');
        std::string expectedId = area;
        expectedId += '.';
        expectedId += flat;
        CHECK(element.elementId == expectedId);
        if (element.parent.has_value()) {
            CHECK(*element.parent == "page." + area);
        } else {
            CHECK((area == "header" || area == "macros"));
        }
    }
    CHECK(parameterElements == 110);
    CHECK((covered == allParameters));
    CHECK(shownTwice == std::set<std::string>{"aether.freeze", "atmos.freeze", "fx.spectral_freeze"});

    // ---- The labels, character for character ----
    CHECK_THAT(labelDifferences(schema, titles), Catch::Matchers::IsEmpty());

    // Seeded: one other character in one label.
    const PresentationSchema otherLabel = withElement(schema, kDreamRing, [](ElementDefinition& element) {
        REQUIRE_FALSE(element.label.empty());
        element.label.back() = element.label.back() == 'x' ? 'y' : 'x';
    });
    const Lines differences = labelDifferences(otherLabel, titles);
    REQUIRE(differences.size() == 1);
    CHECK(differences.front().starts_with(std::string(kDreamRing) + ": the label"));
}

TEST_CASE("Seraphis_PresentationSchemaRevision", "[seraphis][presentation]") {
    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);
    CHECK(schema.schemaRevision == ::Seraphis::kPresentationSchemaRevision);
    CHECK(schema.schemaGeneration == 1);

    const auto schemaDocument = [&session] {
        return documentOf(session, Presentation::PresentationOperation::GetPresentationSchema,
                          Presentation::Wire::encodeEmptyRequest());
    };
    CHECK((schemaDocument() == schemaDocument()));

    // ---- The guards: a wrong number is refused with both values, the right numbers are accepted ----
    Presentation::ActionRequest action;
    action.elementId = kDreamRing;
    action.action = ActionType::Highlight;
    Presentation::StateChangeRequest change;
    change.changes.push_back({.elementId = std::string(kDreamRing),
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
    const std::filesystem::path data(SERAPHIS_TEST_DATA_DIR);
    CHECK_THAT(listingFileProblems(data, schema.schemaRevision), Catch::Matchers::IsEmpty());
    INFO("A changed listing needs a new schemaRevision and a new file; only during Phase 13 may r1 be edited.");
    const std::string difference = listingDifference(readBytes(data / listingName(schema.schemaRevision)), built);
    INFO(difference);
    CHECK(difference.empty());
}

// Writes the listing for the reviewer to read and copy into place (FR-019, T070, T071). Hidden: no test writes into the
// source tree by itself.
TEST_CASE("Seraphis_PresentationSchemaListingWrite", "[.][presentation-listing]") {
    const std::string target = environmentVariable("SERAPHIS_PRESENTATION_LISTING_OUT");
    INFO("Set SERAPHIS_PRESENTATION_LISTING_OUT to the file to write.");
    REQUIRE_FALSE(target.empty());

    PresentationSession session;
    const std::string listing = listingOf(schemaOf(session));
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    out << listing;
    out.close();
    REQUIRE(out.good());
}

TEST_CASE("Seraphis_PresentationElementText", "[seraphis][presentation]") {
    const ForbiddenTextSearch search;
    CHECK(search.plainWordTags() == std::set<std::string>{"Polyphony", "Seed"});

    // ---- Seeded: one hit per rule, and only that rule; ordinary words and numbers break none ----
    CHECK(search.brokenRules("The view at 0x7ffd12ab.") == Lines{"address"});
    CHECK(search.brokenRules("Its corner is at (24, 518).") == Lines{"coordinate"});
    CHECK(search.brokenRules("The ring at x 24.") == Lines{"coordinate"});
    CHECK(search.brokenRules("A window of 1000 x 700.") == Lines{"size"});
    CHECK(search.brokenRules("A window of 1000 \xC3\x97 700.") == Lines{"size"});
    CHECK(search.brokenRules("A ring 96 pixels wide.") == Lines{"size"});
    CHECK(search.brokenRules("Opens tag 9100.") == Lines{"tag number"});
    CHECK(search.brokenRules("A CScrollView of values.") == Lines{"class name"});  // by VSTGUI's naming
    CHECK(search.brokenRules("The MacroRingKnob of the page.") == Lines{"class name"});
    CHECK(search.brokenRules("Turns MacroDream up.") == Lines{"control tag"});
    CHECK_THAT(search.brokenRules("Polyphony and Seed: 1 to 16 voices, 50 % to 150 %, 20 Hz to 20 kHz, -12 dB/oct."),
               Catch::Matchers::IsEmpty());

    PresentationSession session;
    session.drain();
    const PresentationSchema schema = schemaOf(session);

    // ---- All 245 elements ----
    std::map<std::string, std::string, std::less<>> fixedLabels;
    for (const FixedLabel& fixed : kFixedLabels) {
        fixedLabels.emplace(fixed.id, fixed.label);
    }
    std::optional<TooltipSentence> sentence;  // from the first tooltip; all the others must have the same
    std::size_t fixedLabelElements = 0;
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
            const ElementDefinition* const parent = findElement(schema, element.parent.value_or(""));
            REQUIRE(parent != nullptr);
            if (element.label != parent->label + " tooltip") {
                problems.push_back(std::format(R"({}: the label is "{}")", id, element.label));
            }
            if (!sentence.has_value()) {
                const std::size_t at = description.find(parent->label);
                INFO(id << ": " << description);
                REQUIRE(at != std::string::npos);  // it names its parent
                sentence = TooltipSentence{.before = description.substr(0, at),
                                           .after = description.substr(at + parent->label.size())};
                CHECK(sentence->before.size() + sentence->after.size() > 10);  // and says something about it
            }
            if (description != sentence->before + parent->label + sentence->after) {
                problems.push_back(std::format("{}: not the tooltips' sentence: {}", id, description));
            }
        } else if (!standsForParameter(element)) {  // the labels of the parameters are SC-003's
            ++fixedLabelElements;
            const auto fixed = fixedLabels.find(id);
            if (fixed == fixedLabels.end() || element.label != fixed->second) {
                problems.push_back(std::format(R"({}: the label is "{}")", id, element.label));
            }
        }
    }
    CHECK_THAT(problems, Catch::Matchers::IsEmpty());
    CHECK(fixedLabelElements == kFixedLabels.size());

    // ---- The labels that the live views show ----
    const auto* const strip =
        dynamic_cast<const Krate::Plugins::IconSegmentButton*>(viewOf(session, "drawer.tab_switch"));
    REQUIRE(strip != nullptr);
    std::string tabLabels;
    for (const ElementDefinition& element : schema.elements) {
        if (element.type == ElementType::Tab) {
            tabLabels += (tabLabels.empty() ? "" : ",") + element.label;
        }
    }
    CHECK(tabLabels == strip->getSegmentNames());
    for (const std::string_view id : {"drawer.handle", "cloud_view.edit_mode"}) {
        INFO(id);
        const auto* const toggle = dynamic_cast<const Krate::Plugins::ToggleButton*>(viewOf(session, id));
        const ElementDefinition* const element = findElement(schema, id);
        REQUIRE(toggle != nullptr);
        REQUIRE(element != nullptr);
        CHECK(element->label == toggle->getTitle());
    }

    // ---- What the open drawer covers, from the live rectangles ----
    userPressHandle(session);
    REQUIRE(expectedRect(session, "drawer").getHeight() ==
            Catch::Approx(::Seraphis::UI::DrawerContainer::kOpenRect.getHeight()));
    std::set<std::string> covered;
    Lines partlyCovered;
    for (const OracleElement& oracle : kOracleElements) {
        if (oracle.place != ::Seraphis::ViewPlace::Surface) {
            continue;  // moves with the drawer
        }
        const VSTGUI::CRect shown = expectedShownPart(session, oracle.id);
        if (shown.isEmpty()) {
            covered.emplace(oracle.id);
        } else if (shown.getHeight() < expectedRect(session, oracle.id).getHeight() - 0.01) {
            partlyCovered.emplace_back(oracle.id);
        }
    }
    CHECK(covered.size() == 6);
    CHECK(partlyCovered == Lines{std::string(kConstellation)});
    CHECK_THAT(coverTextProblems(schema, covered), Catch::Matchers::IsEmpty());

    // ---- Seeded: a missing sentence, a surplus one, and a missing word on the constellation and on the drawer ----
    REQUIRE(covered.contains(std::string(kGravityRing)));
    const auto withDescription = [&schema](std::string_view id, const std::string& description) {
        return withElement(schema, id, [&description](ElementDefinition& e) { e.description = description; });
    };
    CHECK(coverTextProblems(withDescription(kGravityRing, "Air to stone."), covered) ==
          Lines{std::string(kGravityRing) + ": the sentence of a covered element is missing"});
    CHECK(coverTextProblems(withDescription(kDreamRing, std::string(kCoveredSentence)), covered) ==
          Lines{std::string(kDreamRing) + ": has the sentence but is not covered"});
    CHECK(coverTextProblems(withDescription(kConstellation, "The open drawer covers it."), covered) ==
          Lines{std::string(kConstellation) + ": does not say \"lower part\""});
    CHECK(coverTextProblems(withDescription("drawer", "Covers things. Clear a highlight before it moves."), covered)
              .size() == covered.size());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
