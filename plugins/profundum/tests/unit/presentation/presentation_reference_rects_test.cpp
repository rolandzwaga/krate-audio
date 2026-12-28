// Krate Demo Phase 23: the hidden case that writes the elements' rectangles for the measuring lanes (plan section 3.3).
//
// The lanes compare what they measure in a recording with these rectangles, so they come from the live views
// (presentation_oracle.h) and never from the plugin's Presentation API, which gives no coordinates.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"
#include "ui/editor_zoom.h"  // frameDesignRect

#include "vstgui/lib/crect.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace ProfundumPluginTest;

using Presentation::ElementDefinition;
using Presentation::ElementType;

/// An environment variable, "" when it is not set. getenv_s avoids MSVC's C4996.
[[nodiscard]] std::string environmentVariable(const char* name) {
    std::array<char, 1024> buffer{};
    std::size_t length = 0;
    if (getenv_s(&length, buffer.data(), buffer.size(), name) != 0 || length == 0) {
        return {};
    }
    return {buffer.data()};
}

/// The elements that have a rectangle of their own, which is all but the tooltips, by the tabs above them, outermost
/// first.
[[nodiscard]] std::map<std::vector<std::string>, std::vector<std::string>> elementsByTabs(
    const Presentation::PresentationSchema& schema) {
    std::map<std::string, const ElementDefinition*> byId;
    for (const ElementDefinition& element : schema.elements) {
        byId.emplace(element.elementId, &element);
    }
    std::map<std::vector<std::string>, std::vector<std::string>> pages;
    for (const ElementDefinition& element : schema.elements) {
        if (element.type == ElementType::Tooltip) {
            continue;
        }
        std::vector<std::string> tabs;
        for (std::optional<std::string> parent = element.parent; parent.has_value();) {
            INFO("parent " << *parent << " of " << element.elementId);
            const auto found = byId.find(*parent);
            REQUIRE(found != byId.end());
            if (found->second->type == ElementType::Tab) {
                tabs.insert(tabs.begin(), *parent);
            }
            REQUIRE(tabs.size() <= 2);
            parent = found->second->parent;
        }
        pages[tabs].push_back(element.elementId);
    }
    return pages;
}

void selectTab(PresentationSession& session, const std::string& tabId) {
    INFO("select " << tabId);
    const Presentation::ActionResponse response = session.perform(tabId, Presentation::ActionType::Select);
    REQUIRE_FALSE(response.error.has_value());
    session.drain();
    const Presentation::OperationStatusResponse status = session.operation(response.operationId);
    REQUIRE(status.result.value_or(Presentation::OperationRecord{}).status ==
            Presentation::OperationStatus::Completed);
}

// Hidden: only a lane asks for the file. In design units, for the script that reads it (readReferences in
// specs/krate-demo-phase23/evidence/lane-m23.mjs).
TEST_CASE("Profundum_ReferenceRects", "[profundum][presentation][.][reference-rects]") {
    const std::string folder = environmentVariable("KRATE_DEMO_REFERENCE_RECTS_DIR");
    if (folder.empty()) {
        FAIL("Set KRATE_DEMO_REFERENCE_RECTS_DIR to the folder that reference-rects.json goes into.");
    }

    PresentationSession session;
    const Presentation::SchemaResponse response = session.schema();
    REQUIRE(response.result.has_value());
    const Presentation::PresentationSchema schema = response.result.value_or(Presentation::PresentationSchema{});

    nlohmann::json elements = nlohmann::json::array();
    for (const auto& [tabs, elementIds] : elementsByTabs(schema)) {
        for (const std::string& tabId : tabs) {
            selectTab(session, tabId);
        }
        for (const std::string& elementId : elementIds) {
            INFO(elementId);
            const std::optional<VSTGUI::CRect> shown = expectedRectIfShown(session, elementId);
            REQUIRE(shown.has_value());
            const VSTGUI::CRect rect = shown.value_or(VSTGUI::CRect());
            REQUIRE_FALSE(rect.isEmpty());
            elements.push_back({{"id", elementId},
                                {"x", rect.left},
                                {"y", rect.top},
                                {"width", rect.getWidth()},
                                {"height", rect.getHeight()}});
        }
    }
    REQUIRE(elements.size() == 147);  // everything but the tooltips

    REQUIRE(session.frame() != nullptr);
    const VSTGUI::CRect editor = Krate::Plugins::frameDesignRect(*session.frame());
    const nlohmann::json document = {{"schemaVersion", 1},
                                     {"editor", {{"width", editor.getWidth()}, {"height", editor.getHeight()}}},
                                     {"elements", std::move(elements)}};

    std::filesystem::create_directories(folder);
    std::ofstream out(std::filesystem::path(folder) / "reference-rects.json", std::ios::binary | std::ios::trunc);
    out << document.dump(2) << '\n';
    out.close();
    REQUIRE(out.good());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
