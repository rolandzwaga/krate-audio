// Krate Demo fixture tests: the measuring styles (specs/krate-demo-phase23 SC-020; plan section 3.3).

#include "fixture_conformance_support.h"
#include "fixture_render_support.h"
#include "fixture_test_optional.h"

#include "presentation_highlight_look_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

void requireCompleted(FixtureSession& session, const Presentation::ActionResponse& response) {
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(session.waitTerminal(response.operationId).status == Presentation::OperationStatus::Completed);
}

} // namespace

// At the fixture's one scale, because its editor has no zoom. A tab, a section that draws nothing itself, and a control
// and a panel that lie in the page's own coordinates.
TEST_CASE("KrateDemoFixture_MeasureStyles", "[krate-demo][fixture][highlight-look]") {
    FixtureSession session;
    BrokenFixture unbroken(session);
    REQUIRE(unbroken.hooks().openEditor());

    TestSupport::HighlightLookHooks look;
    look.render = [&unbroken](double scale) { return renderFixtureFrame(unbroken.openFrame(), scale); };
    look.highlight = [&session](const std::string& elementId, const std::string& style) {
        INFO("highlight " << elementId << " with " << style);
        requireCompleted(session, session.perform(TestSupport::detail::highlightRequest(
                                      elementId, {.style = style, .durationMs = std::nullopt})));
    };
    look.clear = [&session] { requireCompleted(session, session.clearAll()); };
    look.elementRect = [&unbroken](const std::string& elementId) {
        const std::optional<TestSupport::ShownRect> shown = unbroken.hooks().shownRect(elementId);
        return requireValue(shown).design;
    };
    look.zoom = TestSupport::NoZoom{};

    const std::vector<std::string> elementIds{"main.controls_tab", "main.header_section", "controls.gain_control",
                                              "controls.tone_panel"};
    TestSupport::checkMeasuringStyles(look, elementIds);
}

} // namespace Krate::DemoFixture::Test
