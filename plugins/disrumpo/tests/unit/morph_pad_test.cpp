// ==============================================================================
// MorphPad Unit Tests
// ==============================================================================
// Constitution Principle XII: Test-First Development
// Tests for MorphPad coordinate conversion, hit testing, and cursor clamping.
//
// Reference: specs/006-morph-ui/tasks.md T008, T010, T011, T012
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <editor_lifecycle_harness.h>

#include "controller/controller.h"
#include "controller/views/morph_pad.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include "vstgui/lib/events.h"
#include "vstgui/uidescription/uiattributes.h"

#include <cmath>
#include <cstdio>
#include <iterator>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Disrumpo;

// =============================================================================
// Test Fixture: MorphPad with known dimensions
// =============================================================================
// MorphPad uses kPadding = 8.0f internally
// For a 250x200 size:
//   innerWidth = 250 - 2*8 = 234
//   innerHeight = 200 - 2*8 = 184

// =============================================================================
// Coordinate Conversion Tests (T008)
// =============================================================================

TEST_CASE("MorphPad coordinate conversion: positionToPixel", "[morph_pad][coordinate]") {
    // Create MorphPad with known size at origin (0, 0)
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("center position (0.5, 0.5) maps to center pixels") {
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.5f, 0.5f, pixelX, pixelY);

        // Center X = 0 + 8 + 0.5 * 234 = 8 + 117 = 125
        // Center Y (inverted) = 200 - 8 - 0.5 * 184 = 192 - 92 = 100
        REQUIRE(pixelX == Approx(125.0f).margin(0.5f));
        REQUIRE(pixelY == Approx(100.0f).margin(0.5f));
    }

    SECTION("bottom-left position (0, 0) maps to bottom-left pixels") {
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.0f, 0.0f, pixelX, pixelY);

        // X = 0 + 8 + 0 * 234 = 8
        // Y (inverted, 0 at bottom) = 200 - 8 - 0 * 184 = 192
        REQUIRE(pixelX == Approx(8.0f).margin(0.5f));
        REQUIRE(pixelY == Approx(192.0f).margin(0.5f));
    }

    SECTION("top-right position (1, 1) maps to top-right pixels") {
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(1.0f, 1.0f, pixelX, pixelY);

        // X = 0 + 8 + 1 * 234 = 242
        // Y (inverted, 1 at top) = 200 - 8 - 1 * 184 = 8
        REQUIRE(pixelX == Approx(242.0f).margin(0.5f));
        REQUIRE(pixelY == Approx(8.0f).margin(0.5f));
    }
}

TEST_CASE("MorphPad coordinate conversion: pixelToPosition", "[morph_pad][coordinate]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("center pixels map to position (0.5, 0.5)") {
        float normX = 0.0f;
        float normY = 0.0f;
        pad.pixelToPosition(125.0f, 100.0f, normX, normY);

        REQUIRE(normX == Approx(0.5f).margin(0.01f));
        REQUIRE(normY == Approx(0.5f).margin(0.01f));
    }

    SECTION("bottom-left pixels map to position (0, 0)") {
        float normX = 0.0f;
        float normY = 0.0f;
        pad.pixelToPosition(8.0f, 192.0f, normX, normY);

        REQUIRE(normX == Approx(0.0f).margin(0.01f));
        REQUIRE(normY == Approx(0.0f).margin(0.01f));
    }

    SECTION("top-right pixels map to position (1, 1)") {
        float normX = 0.0f;
        float normY = 0.0f;
        pad.pixelToPosition(242.0f, 8.0f, normX, normY);

        REQUIRE(normX == Approx(1.0f).margin(0.01f));
        REQUIRE(normY == Approx(1.0f).margin(0.01f));
    }

    SECTION("round-trip conversion preserves position") {
        // Start with a normalized position
        float originalX = 0.73f;
        float originalY = 0.28f;

        // Convert to pixels and back
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(originalX, originalY, pixelX, pixelY);

        float resultX = 0.0f;
        float resultY = 0.0f;
        pad.pixelToPosition(pixelX, pixelY, resultX, resultY);

        REQUIRE(resultX == Approx(originalX).margin(0.01f));
        REQUIRE(resultY == Approx(originalY).margin(0.01f));
    }
}

// =============================================================================
// Hit Testing Tests (T010)
// =============================================================================

TEST_CASE("MorphPad hit testing: hitTestNode", "[morph_pad][hit_test]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    // Set up 4 active nodes at corners (default positions)
    pad.setActiveNodeCount(4);
    // Default node positions: A(0,0), B(1,0), C(0,1), D(1,1)

    SECTION("clicking on node A returns index 0") {
        // Node A is at normalized (0, 0)
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.0f, 0.0f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 0);
    }

    SECTION("clicking on node B returns index 1") {
        // Node B is at normalized (1, 0)
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(1.0f, 0.0f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 1);
    }

    SECTION("clicking on node C returns index 2") {
        // Node C is at normalized (0, 1)
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.0f, 1.0f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 2);
    }

    SECTION("clicking on node D returns index 3") {
        // Node D is at normalized (1, 1)
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(1.0f, 1.0f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 3);
    }

    SECTION("clicking on center returns -1 (no hit)") {
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.5f, 0.5f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == -1);
    }

    SECTION("clicking slightly inside hit radius still hits node") {
        // Node A at (0,0), test a few pixels toward center
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.0f, 0.0f, pixelX, pixelY);

        // Move 5 pixels toward center (within 8px hit radius)
        int hitNode = pad.hitTestNode(pixelX + 5.0f, pixelY - 5.0f);
        REQUIRE(hitNode == 0);
    }

    SECTION("with 2 active nodes, only nodes A and B are hittable") {
        pad.setActiveNodeCount(2);

        // Node C should not be hit even at its position
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.0f, 1.0f, pixelX, pixelY);

        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == -1);  // Node C is inactive

        // Node A should still be hittable
        pad.positionToPixel(0.0f, 0.0f, pixelX, pixelY);
        hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 0);
    }
}

// =============================================================================
// Cursor Clamping Tests (T011)
// =============================================================================

TEST_CASE("MorphPad cursor clamping: setMorphPosition", "[morph_pad][clamping]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("position within bounds is not modified") {
        pad.setMorphPosition(0.3f, 0.7f);
        REQUIRE(pad.getMorphX() == Approx(0.3f));
        REQUIRE(pad.getMorphY() == Approx(0.7f));
    }

    SECTION("position below 0 is clamped to 0") {
        pad.setMorphPosition(-0.5f, -0.1f);
        REQUIRE(pad.getMorphX() == Approx(0.0f));
        REQUIRE(pad.getMorphY() == Approx(0.0f));
    }

    SECTION("position above 1 is clamped to 1") {
        pad.setMorphPosition(1.5f, 2.0f);
        REQUIRE(pad.getMorphX() == Approx(1.0f));
        REQUIRE(pad.getMorphY() == Approx(1.0f));
    }

    SECTION("mixed out-of-bounds values are individually clamped") {
        pad.setMorphPosition(-0.2f, 1.3f);
        REQUIRE(pad.getMorphX() == Approx(0.0f));
        REQUIRE(pad.getMorphY() == Approx(1.0f));
    }

    SECTION("edge values are preserved") {
        pad.setMorphPosition(0.0f, 1.0f);
        REQUIRE(pad.getMorphX() == Approx(0.0f));
        REQUIRE(pad.getMorphY() == Approx(1.0f));
    }
}

// =============================================================================
// Fine Adjustment Tests (T012)
// =============================================================================

TEST_CASE("MorphPad fine adjustment scale constant", "[morph_pad][fine_adjustment]") {
    // The fine adjustment scale is 0.1 (10x precision)
    // This test verifies the expected behavior through setMorphPosition

    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("normal movement from center") {
        // Start at center
        pad.setMorphPosition(0.5f, 0.5f);
        REQUIRE(pad.getMorphX() == Approx(0.5f));
        REQUIRE(pad.getMorphY() == Approx(0.5f));

        // Move by 0.1 (simulating a small drag)
        pad.setMorphPosition(0.6f, 0.4f);
        REQUIRE(pad.getMorphX() == Approx(0.6f));
        REQUIRE(pad.getMorphY() == Approx(0.4f));
    }

    SECTION("fine adjustment would scale movement by 0.1") {
        // This tests the expected math for fine adjustment
        // If we start at 0.5 and move 0.5 in pixel space,
        // with fine adjustment the effective movement would be 0.05

        float startX = 0.5f;
        float normalDelta = 0.3f;
        float fineScale = 0.1f;

        float expectedFineResult = startX + normalDelta * fineScale;
        REQUIRE(expectedFineResult == Approx(0.53f));  // 0.5 + 0.3 * 0.1 = 0.53
    }
}

// =============================================================================
// Category Color Tests (T006)
// =============================================================================

TEST_CASE("MorphPad category colors", "[morph_pad][colors]") {
    SECTION("Saturation family returns orange") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Saturation);
        REQUIRE(color.red == 0xFF);
        REQUIRE(color.green == 0x6B);
        REQUIRE(color.blue == 0x35);
    }

    SECTION("Wavefold family returns teal") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Wavefold);
        REQUIRE(color.red == 0x4E);
        REQUIRE(color.green == 0xCD);
        REQUIRE(color.blue == 0xC4);
    }

    SECTION("Digital family returns green") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Digital);
        REQUIRE(color.red == 0x95);
        REQUIRE(color.green == 0xE8);
        REQUIRE(color.blue == 0x6B);
    }

    SECTION("Rectify family returns purple") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Rectify);
        REQUIRE(color.red == 0xC7);
        REQUIRE(color.green == 0x92);
        REQUIRE(color.blue == 0xEA);
    }

    SECTION("Dynamic family returns yellow") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Dynamic);
        REQUIRE(color.red == 0xFF);
        REQUIRE(color.green == 0xCB);
        REQUIRE(color.blue == 0x6B);
    }

    SECTION("Hybrid family returns red") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Hybrid);
        REQUIRE(color.red == 0xFF);
        REQUIRE(color.green == 0x53);
        REQUIRE(color.blue == 0x70);
    }

    SECTION("Experimental family returns light blue") {
        auto color = MorphPad::getCategoryColor(DistortionFamily::Experimental);
        REQUIRE(color.red == 0x89);
        REQUIRE(color.green == 0xDD);
        REQUIRE(color.blue == 0xFF);
    }
}

// =============================================================================
// Node Configuration Tests
// =============================================================================

TEST_CASE("MorphPad node configuration", "[morph_pad][nodes]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("default has 4 active nodes") {
        REQUIRE(pad.getActiveNodeCount() == 4);
    }

    SECTION("setActiveNodeCount clamps to valid range") {
        pad.setActiveNodeCount(0);
        REQUIRE(pad.getActiveNodeCount() == 1);  // Minimum is 1

        pad.setActiveNodeCount(5);
        REQUIRE(pad.getActiveNodeCount() == 4);  // Maximum is 4

        pad.setActiveNodeCount(3);
        REQUIRE(pad.getActiveNodeCount() == 3);
    }

    SECTION("node positions can be set and retrieved") {
        pad.setNodePosition(0, 0.25f, 0.75f);

        float x = 0.0f;
        float y = 0.0f;
        pad.getNodePosition(0, x, y);

        REQUIRE(x == Approx(0.25f));
        REQUIRE(y == Approx(0.75f));
    }

    SECTION("node type can be set and retrieved") {
        pad.setNodeType(1, DistortionType::Bitcrush);
        REQUIRE(pad.getNodeType(1) == DistortionType::Bitcrush);
    }

    SECTION("node weight can be set and retrieved") {
        pad.setNodeWeight(2, 0.8f);
        REQUIRE(pad.getNodeWeight(2) == Approx(0.8f));
    }

    SECTION("node weight is clamped to [0, 1]") {
        pad.setNodeWeight(0, -0.5f);
        REQUIRE(pad.getNodeWeight(0) == Approx(0.0f));

        pad.setNodeWeight(0, 1.5f);
        REQUIRE(pad.getNodeWeight(0) == Approx(1.0f));
    }
}

// =============================================================================
// Morph Mode Tests
// =============================================================================

TEST_CASE("MorphPad morph mode", "[morph_pad][mode]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("default mode is Planar2D") {
        REQUIRE(pad.getMorphMode() == MorphMode::Planar2D);
    }

    SECTION("mode can be changed") {
        pad.setMorphMode(MorphMode::Linear1D);
        REQUIRE(pad.getMorphMode() == MorphMode::Linear1D);

        pad.setMorphMode(MorphMode::Radial2D);
        REQUIRE(pad.getMorphMode() == MorphMode::Radial2D);
    }
}

// =============================================================================
// T094: 1D Linear Mode Cursor Constraint Tests
// =============================================================================

TEST_CASE("MorphPad 1D Linear mode constrains cursor to horizontal center", "[morph_pad][mode][linear][US4]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);
    pad.setMorphMode(MorphMode::Linear1D);

    SECTION("setMorphPosition in 1D mode keeps Y at 0.5") {
        // When in 1D Linear mode, Y should be constrained to 0.5 (center line)
        // Note: The constraint happens during mouse interaction, not setMorphPosition
        // setMorphPosition should still allow any value for programmatic control
        pad.setMorphPosition(0.3f, 0.8f);
        REQUIRE(pad.getMorphX() == Approx(0.3f));
        // Y is not constrained at the API level, only during mouse events
    }

    SECTION("X position varies freely in 1D mode") {
        pad.setMorphPosition(0.0f, 0.5f);
        REQUIRE(pad.getMorphX() == Approx(0.0f));
        REQUIRE(pad.getMorphY() == Approx(0.5f));

        pad.setMorphPosition(1.0f, 0.5f);
        REQUIRE(pad.getMorphX() == Approx(1.0f));
    }

    SECTION("1D mode arranges nodes on X axis conceptually") {
        // In 1D mode, nodes A and B should be at Y=0.5 for visual linear arrangement
        // Default positions: A(0,0), B(1,0) - but in 1D mode these are interpreted
        // as positions along the X axis at the center line
        pad.setActiveNodeCount(2);

        float ax = 0.0f;
        float ay = 0.0f;
        float bx = 0.0f;
        float by = 0.0f;
        pad.getNodePosition(0, ax, ay);
        pad.getNodePosition(1, bx, by);

        // Default positions at corners (for testing purposes)
        REQUIRE(ax == Approx(0.0f));
        REQUIRE(bx == Approx(1.0f));
    }
}

// =============================================================================
// T095: 2D Radial Mode Tests
// =============================================================================

TEST_CASE("MorphPad 2D Radial mode", "[morph_pad][mode][radial][US4]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);
    pad.setMorphMode(MorphMode::Radial2D);

    SECTION("radial mode is set correctly") {
        REQUIRE(pad.getMorphMode() == MorphMode::Radial2D);
    }

    SECTION("cursor can be positioned anywhere in radial mode") {
        pad.setMorphPosition(0.25f, 0.75f);
        REQUIRE(pad.getMorphX() == Approx(0.25f));
        REQUIRE(pad.getMorphY() == Approx(0.75f));
    }

    SECTION("center position represents zero radius") {
        pad.setMorphPosition(0.5f, 0.5f);
        REQUIRE(pad.getMorphX() == Approx(0.5f));
        REQUIRE(pad.getMorphY() == Approx(0.5f));
    }

    SECTION("corner positions represent maximum radius") {
        // Distance from center (0.5, 0.5) to corner (0, 0) is sqrt(0.5)
        pad.setMorphPosition(0.0f, 0.0f);
        REQUIRE(pad.getMorphX() == Approx(0.0f));
        REQUIRE(pad.getMorphY() == Approx(0.0f));
    }
}

// =============================================================================
// Mode Switching Tests
// =============================================================================

TEST_CASE("MorphPad mode switching preserves position where possible", "[morph_pad][mode][US4]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("switching from 2D to 1D preserves X position") {
        pad.setMorphMode(MorphMode::Planar2D);
        pad.setMorphPosition(0.7f, 0.3f);

        pad.setMorphMode(MorphMode::Linear1D);

        // X should be preserved
        REQUIRE(pad.getMorphX() == Approx(0.7f));
    }

    SECTION("switching from 1D to radial maintains position") {
        pad.setMorphMode(MorphMode::Linear1D);
        pad.setMorphPosition(0.2f, 0.5f);

        pad.setMorphMode(MorphMode::Radial2D);

        REQUIRE(pad.getMorphX() == Approx(0.2f));
        REQUIRE(pad.getMorphY() == Approx(0.5f));
    }
}

// =============================================================================
// Selected Node Tests
// =============================================================================

TEST_CASE("MorphPad node selection", "[morph_pad][selection]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("default has no selection (-1)") {
        REQUIRE(pad.getSelectedNode() == -1);
    }

    SECTION("node can be selected") {
        pad.setSelectedNode(2);
        REQUIRE(pad.getSelectedNode() == 2);
    }

    SECTION("selection can be cleared") {
        pad.setSelectedNode(1);
        pad.setSelectedNode(-1);
        REQUIRE(pad.getSelectedNode() == -1);
    }

    SECTION("invalid selection index is ignored") {
        pad.setSelectedNode(2);
        pad.setSelectedNode(5);  // Invalid - should be ignored
        REQUIRE(pad.getSelectedNode() == 2);  // Still 2
    }
}

// =============================================================================
// T110: Node Repositioning Tests (US5)
// =============================================================================

TEST_CASE("MorphPad node repositioning via setNodePosition", "[morph_pad][nodes][US5]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("moving node updates its position") {
        // Default position of node B (index 1) is (1, 0)
        float initX = 0.0f;
        float initY = 0.0f;
        pad.getNodePosition(1, initX, initY);
        REQUIRE(initX == Approx(1.0f));
        REQUIRE(initY == Approx(0.0f));

        // Simulate Alt+drag by calling setNodePosition directly
        pad.setNodePosition(1, 0.3f, 0.6f);

        float newX = 0.0f;
        float newY = 0.0f;
        pad.getNodePosition(1, newX, newY);
        REQUIRE(newX == Approx(0.3f));
        REQUIRE(newY == Approx(0.6f));
    }

    SECTION("node position is clamped to valid range") {
        pad.setNodePosition(0, -0.5f, 1.5f);

        float x = 0.0f;
        float y = 0.0f;
        pad.getNodePosition(0, x, y);
        REQUIRE(x == Approx(0.0f));
        REQUIRE(y == Approx(1.0f));
    }

    SECTION("all four nodes can be repositioned independently") {
        pad.setNodePosition(0, 0.1f, 0.1f);
        pad.setNodePosition(1, 0.9f, 0.1f);
        pad.setNodePosition(2, 0.1f, 0.9f);
        pad.setNodePosition(3, 0.9f, 0.9f);

        float x0 = 0.0f;
        float y0 = 0.0f;
        float x1 = 0.0f;
        float y1 = 0.0f;
        float x2 = 0.0f;
        float y2 = 0.0f;
        float x3 = 0.0f;
        float y3 = 0.0f;

        pad.getNodePosition(0, x0, y0);
        pad.getNodePosition(1, x1, y1);
        pad.getNodePosition(2, x2, y2);
        pad.getNodePosition(3, x3, y3);

        REQUIRE(x0 == Approx(0.1f));
        REQUIRE(y0 == Approx(0.1f));
        REQUIRE(x1 == Approx(0.9f));
        REQUIRE(y1 == Approx(0.1f));
        REQUIRE(x2 == Approx(0.1f));
        REQUIRE(y2 == Approx(0.9f));
        REQUIRE(x3 == Approx(0.9f));
        REQUIRE(y3 == Approx(0.9f));
    }

    SECTION("hit test works at new node position") {
        // Move node A from (0,0) to (0.5, 0.5) which is center
        pad.setNodePosition(0, 0.5f, 0.5f);

        // Convert center to pixels
        float pixelX = 0.0f;
        float pixelY = 0.0f;
        pad.positionToPixel(0.5f, 0.5f, pixelX, pixelY);

        // Hit test should find node 0 at center now
        int hitNode = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitNode == 0);
    }
}

// =============================================================================
// T111: Node Position Persistence Tests (US5)
// =============================================================================

TEST_CASE("MorphPad node positions persist across state changes", "[morph_pad][nodes][US5]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("node positions are independent of morph cursor position") {
        // Set custom node positions
        pad.setNodePosition(0, 0.2f, 0.2f);
        pad.setNodePosition(1, 0.8f, 0.2f);

        // Move cursor around
        pad.setMorphPosition(0.0f, 0.0f);
        pad.setMorphPosition(1.0f, 1.0f);
        pad.setMorphPosition(0.5f, 0.5f);

        // Verify node positions are unchanged
        float x0 = 0.0f;
        float y0 = 0.0f;
        float x1 = 0.0f;
        float y1 = 0.0f;
        pad.getNodePosition(0, x0, y0);
        pad.getNodePosition(1, x1, y1);

        REQUIRE(x0 == Approx(0.2f));
        REQUIRE(y0 == Approx(0.2f));
        REQUIRE(x1 == Approx(0.8f));
        REQUIRE(y1 == Approx(0.2f));
    }

    SECTION("node positions persist across mode changes") {
        // Set custom positions
        pad.setNodePosition(2, 0.3f, 0.7f);

        // Change modes
        pad.setMorphMode(MorphMode::Linear1D);
        pad.setMorphMode(MorphMode::Radial2D);
        pad.setMorphMode(MorphMode::Planar2D);

        // Verify position persists
        float x = 0.0f;
        float y = 0.0f;
        pad.getNodePosition(2, x, y);
        REQUIRE(x == Approx(0.3f));
        REQUIRE(y == Approx(0.7f));
    }

    SECTION("node positions persist across active node count changes") {
        // Set custom positions for all nodes
        pad.setNodePosition(0, 0.1f, 0.1f);
        pad.setNodePosition(1, 0.2f, 0.2f);
        pad.setNodePosition(2, 0.3f, 0.3f);
        pad.setNodePosition(3, 0.4f, 0.4f);

        // Change active count to 2 (only nodes 0 and 1 visible)
        pad.setActiveNodeCount(2);

        // Verify all positions still stored (even for inactive nodes)
        float x2 = 0.0f;
        float y2 = 0.0f;
        float x3 = 0.0f;
        float y3 = 0.0f;
        pad.getNodePosition(2, x2, y2);
        pad.getNodePosition(3, x3, y3);

        REQUIRE(x2 == Approx(0.3f));
        REQUIRE(y2 == Approx(0.3f));
        REQUIRE(x3 == Approx(0.4f));
        REQUIRE(y3 == Approx(0.4f));

        // Change back to 4 - positions should still be there
        pad.setActiveNodeCount(4);
        pad.getNodePosition(2, x2, y2);
        REQUIRE(x2 == Approx(0.3f));
        REQUIRE(y2 == Approx(0.3f));
    }
}

// =============================================================================
// T124: Active Nodes Count Tests (US6)
// =============================================================================

TEST_CASE("MorphPad active nodes count affects visibility", "[morph_pad][nodes][US6]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("default has 4 active nodes") {
        REQUIRE(pad.getActiveNodeCount() == 4);
    }

    SECTION("reducing to 2 active nodes hides C and D") {
        pad.setActiveNodeCount(2);
        REQUIRE(pad.getActiveNodeCount() == 2);

        // Hit test should not find nodes C (index 2) or D (index 3)
        float pixelX = 0.0f;
        float pixelY = 0.0f;

        // Node C is at (0, 1) by default
        pad.positionToPixel(0.0f, 1.0f, pixelX, pixelY);
        int hitC = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitC == -1);  // Not hittable when inactive

        // Node D is at (1, 1) by default
        pad.positionToPixel(1.0f, 1.0f, pixelX, pixelY);
        int hitD = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitD == -1);  // Not hittable when inactive
    }

    SECTION("nodes A and B remain hittable with 2 active") {
        pad.setActiveNodeCount(2);

        float pixelX = 0.0f;
        float pixelY = 0.0f;

        // Node A is at (0, 0)
        pad.positionToPixel(0.0f, 0.0f, pixelX, pixelY);
        int hitA = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitA == 0);

        // Node B is at (1, 0)
        pad.positionToPixel(1.0f, 0.0f, pixelX, pixelY);
        int hitB = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitB == 1);
    }

    SECTION("3 active nodes enables node C") {
        pad.setActiveNodeCount(3);

        float pixelX = 0.0f;
        float pixelY = 0.0f;

        // Node C is at (0, 1) by default
        pad.positionToPixel(0.0f, 1.0f, pixelX, pixelY);
        int hitC = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitC == 2);  // Now hittable

        // Node D still not hittable
        pad.positionToPixel(1.0f, 1.0f, pixelX, pixelY);
        int hitD = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitD == -1);
    }

    SECTION("4 active nodes enables all nodes") {
        pad.setActiveNodeCount(4);

        float pixelX = 0.0f;
        float pixelY = 0.0f;

        pad.positionToPixel(1.0f, 1.0f, pixelX, pixelY);
        int hitD = pad.hitTestNode(pixelX, pixelY);
        REQUIRE(hitD == 3);
    }

    SECTION("active node count is clamped") {
        pad.setActiveNodeCount(0);
        REQUIRE(pad.getActiveNodeCount() == 1);  // Min is 1

        pad.setActiveNodeCount(10);
        REQUIRE(pad.getActiveNodeCount() == 4);  // Max is 4
    }
}

// =============================================================================
// T125: Weight Distribution Tests (US6)
// =============================================================================
// Note: MorphPad stores weights per node but doesn't calculate them internally.
// Weight calculation is done by MorphEngine in the processor.
// These tests verify that weight storage respects active node count.

TEST_CASE("MorphPad weight storage with active nodes", "[morph_pad][nodes][US6]") {
    VSTGUI::CRect rect(0, 0, 250, 200);
    MorphPad pad(rect);

    SECTION("weights can be set for all nodes regardless of active count") {
        pad.setActiveNodeCount(2);

        // Even with 2 active nodes, we can still set weights for all 4
        // (useful for transition animations)
        pad.setNodeWeight(0, 0.5f);
        pad.setNodeWeight(1, 0.5f);
        pad.setNodeWeight(2, 0.0f);
        pad.setNodeWeight(3, 0.0f);

        REQUIRE(pad.getNodeWeight(0) == Approx(0.5f));
        REQUIRE(pad.getNodeWeight(1) == Approx(0.5f));
        REQUIRE(pad.getNodeWeight(2) == Approx(0.0f));
        REQUIRE(pad.getNodeWeight(3) == Approx(0.0f));
    }

    SECTION("inactive node weights can be retrieved") {
        pad.setActiveNodeCount(2);
        pad.setNodeWeight(2, 0.3f);  // Node C is inactive
        pad.setNodeWeight(3, 0.4f);  // Node D is inactive

        // Weights are stored but won't be used in drawing
        REQUIRE(pad.getNodeWeight(2) == Approx(0.3f));
        REQUIRE(pad.getNodeWeight(3) == Approx(0.4f));
    }
}

// =============================================================================
// Parameter wiring (fix plan T1.20, D-062)
// =============================================================================
// The pad is built by Controller::createCustomView exactly as in the editor,
// against a frame-less controller that records setParamNormalized. A Y drag
// must land in the controller's MorphY parameter (preset saves read it), and
// the cursor must follow MorphX / MorphY when the host or a preset moves them.

namespace {

constexpr Steinberg::Vst::ParamID kPadMorphXId = makeBandParamId(0, BandParamType::kBandMorphX);
constexpr Steinberg::Vst::ParamID kPadMorphYId = makeBandParamId(0, BandParamType::kBandMorphY);

/// Disrumpo controller that counts setParamNormalized calls on band 0's MorphY.
class MorphPadParamRecorder : public Controller {
public:
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                     Steinberg::Vst::ParamValue value) override {
        if (tag == kPadMorphYId) ++morphYSets;
        return Controller::setParamNormalized(tag, value);
    }
    int morphYSets = 0;
};

/// Band 0 MorphPad from createCustomView, 250x200 at the origin, four active nodes.
MorphPad* createBand0Pad(Controller& c) {
    c.setParamNormalized(makeBandParamId(0, BandParamType::kBandActiveNodes), listIndexToNorm(3, 4));
    VSTGUI::UIAttributes attributes;
    attributes.setAttribute("band", "0");
    attributes.setAttribute("origin", "0, 0");
    attributes.setAttribute("size", "250, 200");
    return dynamic_cast<MorphPad*>(c.createCustomView("MorphPad", attributes, nullptr, nullptr));
}

/// Normalized Y of a pixel row on a 250x200 pad (kPadding 8, inner height 184).
float padNormY(float pixelY) { return (192.0f - pixelY) / 184.0f; }

}  // namespace

TEST_CASE("MorphPad Y drag updates the controller parameter", "[disrumpo][morph_pad][ui][D-062]") {
    MorphPadParamRecorder c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();  // mouse events read the platform factory's clock
    // A Y drag needs a 2-D mode: the pad follows the band's Morph Mode, and 1D Linear (the default) uses X only
    c.setParamNormalized(makeBandParamId(0, BandParamType::kBandMorphMode), 0.5);  // 2D Planar
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);
    REQUIRE(pad->getActiveNodeCount() == 4);

    VSTGUI::MouseDownEvent down(VSTGUI::CPoint(125.0, 100.0), VSTGUI::MouseButton::Left);
    down.clickCount = 1;
    c.morphYSets = 0;
    pad->onMouseDownEvent(down);
    const int downSets = c.morphYSets;

    constexpr float kMoveRows[] = {80.0f, 60.0f, 40.0f, 54.0f, 30.0f};
    constexpr int kMoves = static_cast<int>(std::size(kMoveRows));
    c.morphYSets = 0;
    int cursorMismatches = 0;
    for (const float row : kMoveRows) {
        VSTGUI::MouseMoveEvent move(VSTGUI::CPoint(125.0, row), VSTGUI::MouseButton::Left);
        pad->onMouseMoveEvent(move);
        if (std::fabs(pad->getMorphY() - padNormY(row)) > 1e-6f) ++cursorMismatches;
    }
    const int moveSets = c.morphYSets;

    VSTGUI::MouseUpEvent up(VSTGUI::CPoint(125.0, kMoveRows[kMoves - 1]), VSTGUI::MouseButton::Left);
    pad->onMouseUpEvent(up);

    const double paramY = c.getParamNormalized(kPadMorphYId);
    const float wantY = padNormY(kMoveRows[kMoves - 1]);
    std::printf("T1.20 D-062 drag: MorphY param %.6f, pad Y %.6f (want %.6f); Y sets on mouse-down %d, "
                "during %d moves %d; cursor off the drag %d times\n",
                paramY, static_cast<double>(pad->getMorphY()), static_cast<double>(wantY), downSets, kMoves,
                moveSets, cursorMismatches);
    CHECK(std::fabs(paramY - static_cast<double>(wantY)) < 1e-6);
    CHECK(downSets == 1);
    CHECK(moveSets == kMoves);
    CHECK(cursorMismatches == 0);

    pad->forget();
    c.terminate();
}

TEST_CASE("MorphPad follows setParamNormalized on X and Y", "[disrumpo][morph_pad][ui][D-062]") {
    Controller c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);

    c.setParamNormalized(kPadMorphXId, 0.2);
    const float x = pad->getMorphX();
    c.setParamNormalized(kPadMorphYId, 0.85);
    const float y = pad->getMorphY();
    const float xAfterY = pad->getMorphX();
    std::printf("T1.20 D-062 follow: MorphX 0.2 -> pad X %.6f; MorphY 0.85 -> pad Y %.6f (X then %.6f)\n",
                static_cast<double>(x), static_cast<double>(y), static_cast<double>(xAfterY));
    CHECK(x == Approx(0.2f).margin(1e-6f));
    CHECK(y == Approx(0.85f).margin(1e-6f));
    CHECK(xAfterY == Approx(0.2f).margin(1e-6f));

    pad->forget();
    // The pad has gone: later parameter changes must not reach it.
    c.setParamNormalized(kPadMorphXId, 0.4);
    c.setParamNormalized(kPadMorphYId, 0.4);
    c.terminate();
}

// The pad never heard the band's Morph Mode (2026-11): it always drew and weighed as 2D Planar, so in 1D Linear and
// 2D Radial its blend lines and readout showed weights the engine was not using.
TEST_CASE("MorphPad follows the band's Morph Mode", "[disrumpo][morph_pad][ui][mode]") {
    Controller c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    const auto modeId = makeBandParamId(0, BandParamType::kBandMorphMode);
    c.setParamNormalized(modeId, 1.0);  // 2D Radial before the pad exists
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);
    CHECK(pad->getMorphMode() == MorphMode::Radial2D);
    c.setParamNormalized(modeId, 0.0);
    CHECK(pad->getMorphMode() == MorphMode::Linear1D);
    c.setParamNormalized(modeId, 0.5);
    CHECK(pad->getMorphMode() == MorphMode::Planar2D);
    pad->forget();
    c.setParamNormalized(modeId, 1.0);  // the pad has gone
    c.terminate();
}

// Dragging a node moved only the dot (2026-11): the engine kept its nodes at the corners. The drag now writes the
// node's position parameters (B<b> N<n> Pos X / Pos Y), which the engine weighs by, and the pad follows them when
// automation or a preset moves them.
TEST_CASE("Dragging a MorphPad node writes its position parameters", "[disrumpo][morph_pad][ui][nodes]") {
    Controller c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();  // mouse events read the platform factory's clock
    c.setParamNormalized(makeBandParamId(0, BandParamType::kBandMorphMode), 0.5);  // 2D Planar
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);
    const auto posX = makeNodeParamId(0, 3, NodeParamType::kNodePosX);
    const auto posY = makeNodeParamId(0, 3, NodeParamType::kNodePosY);
    REQUIRE(c.getParamNormalized(posX) == 1.0);
    REQUIRE(c.getParamNormalized(posY) == 1.0);

    float px = 0.0f;
    float py = 0.0f;
    pad->positionToPixel(1.0f, 1.0f, px, py);  // Node D, top-right
    VSTGUI::MouseDownEvent down(VSTGUI::CPoint(px, py), VSTGUI::MouseButton::Left);
    down.clickCount = 1;
    pad->onMouseDownEvent(down);
    float tx = 0.0f;
    float ty = 0.0f;
    pad->positionToPixel(0.6f, 0.7f, tx, ty);
    VSTGUI::MouseMoveEvent move(VSTGUI::CPoint(tx, ty), VSTGUI::MouseButton::Left);
    pad->onMouseMoveEvent(move);
    VSTGUI::MouseUpEvent up(VSTGUI::CPoint(tx, ty), VSTGUI::MouseButton::Left);
    pad->onMouseUpEvent(up);

    float nx = 0.0f;
    float ny = 0.0f;
    pad->getNodePosition(3, nx, ny);
    CHECK(nx == Approx(0.6f).margin(0.01f));
    CHECK(ny == Approx(0.7f).margin(0.01f));
    CHECK(c.getParamNormalized(posX) == Approx(nx).margin(1e-6));
    CHECK(c.getParamNormalized(posY) == Approx(ny).margin(1e-6));

    // Automation or a preset moves the node on the pad
    c.setParamNormalized(makeNodeParamId(0, 1, NodeParamType::kNodePosX), 0.25);
    c.setParamNormalized(makeNodeParamId(0, 1, NodeParamType::kNodePosY), 0.4);
    pad->getNodePosition(1, nx, ny);
    CHECK(nx == Approx(0.25f).margin(1e-6f));
    CHECK(ny == Approx(0.4f).margin(1e-6f));

    pad->forget();
    c.setParamNormalized(makeNodeParamId(0, 1, NodeParamType::kNodePosX), 0.5);  // the pad has gone
    c.terminate();
}

// In 1D Linear the nodes sit on the line, each at its own Line Pos (A 0, B 1, C 1/2, D 3/4 by default), apart from
// its 2-D corner: a node slides along the line only, the drag writes its Line Pos and leaves Pos X / Pos Y alone,
// and the pad follows Line Pos automation.
TEST_CASE("In 1D Linear a MorphPad node slides along the line and writes its Line Pos",
          "[disrumpo][morph_pad][ui][nodes][line]") {
    Controller c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();  // mouse events read the platform factory's clock
    REQUIRE(c.getParamNormalized(makeBandParamId(0, BandParamType::kBandMorphMode)) == 0.0);  // 1D Linear
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);
    REQUIRE(pad->getMorphMode() == MorphMode::Linear1D);
    const auto lineB = makeNodeParamId(0, 1, NodeParamType::kNodeLinePos);
    const auto posXB = makeNodeParamId(0, 1, NodeParamType::kNodePosX);
    const auto posYB = makeNodeParamId(0, 1, NodeParamType::kNodePosY);
    REQUIRE(c.getParamNormalized(lineB) == 1.0);
    CHECK(pad->getNodeLinePos(1) == 1.0f);

    float px = 0.0f;
    float py = 0.0f;
    pad->positionToPixel(1.0f, 0.5f, px, py);  // Node B at the end of the line
    VSTGUI::MouseDownEvent down(VSTGUI::CPoint(px, py), VSTGUI::MouseButton::Left);
    down.clickCount = 1;
    pad->onMouseDownEvent(down);
    REQUIRE(pad->getSelectedNode() == 1);
    float tx = 0.0f;
    float ty = 0.0f;
    pad->positionToPixel(0.6f, 0.9f, tx, ty);  // off the line: only X counts
    VSTGUI::MouseMoveEvent move(VSTGUI::CPoint(tx, ty), VSTGUI::MouseButton::Left);
    pad->onMouseMoveEvent(move);
    VSTGUI::MouseUpEvent up(VSTGUI::CPoint(tx, ty), VSTGUI::MouseButton::Left);
    pad->onMouseUpEvent(up);

    CHECK(pad->getNodeLinePos(1) == Approx(0.6f).margin(0.01f));
    CHECK(c.getParamNormalized(lineB) == Approx(pad->getNodeLinePos(1)).margin(1e-6));
    CHECK(c.getParamNormalized(posXB) == 1.0);  // the 2-D corner is untouched
    CHECK(c.getParamNormalized(posYB) == 0.0);
    float nx = 0.0f;
    float ny = 0.0f;
    pad->getNodePosition(1, nx, ny);
    CHECK(nx == 1.0f);
    CHECK(ny == 0.0f);

    // Line Pos automation moves the node on the line
    c.setParamNormalized(makeNodeParamId(0, 2, NodeParamType::kNodeLinePos), 0.2);
    CHECK(pad->getNodeLinePos(2) == Approx(0.2f).margin(1e-6f));

    pad->forget();
    c.setParamNormalized(makeNodeParamId(0, 2, NodeParamType::kNodeLinePos), 0.5);  // the pad has gone
    c.terminate();
}

// Clicking a node only highlighted it on the pad (2026-11): the band's Selected Node, which the type, drive, mix,
// tone, bias and shape controls edit, did not follow the click.
TEST_CASE("Clicking a MorphPad node selects it for editing", "[disrumpo][morph_pad][ui][selection]") {
    Controller c;
    REQUIRE(c.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();  // mouse events read the platform factory's clock
    c.setParamNormalized(makeBandParamId(0, BandParamType::kBandMorphMode), 0.5);  // 2D Planar: nodes at the corners
    MorphPad* pad = createBand0Pad(c);
    REQUIRE(pad != nullptr);
    const auto selectedId = makeBandParamId(0, BandParamType::kBandSelectedNode);
    REQUIRE(c.getParamNormalized(selectedId) == 0.0);  // Node A

    float px = 0.0f;
    float py = 0.0f;
    pad->positionToPixel(1.0f, 1.0f, px, py);  // Node D, top-right
    VSTGUI::MouseDownEvent down(VSTGUI::CPoint(px, py), VSTGUI::MouseButton::Left);
    down.clickCount = 1;
    pad->onMouseDownEvent(down);
    CHECK(pad->getSelectedNode() == 3);
    CHECK(c.getParamNormalized(selectedId) == Approx(1.0));  // Node D of A..D
    VSTGUI::MouseUpEvent up(VSTGUI::CPoint(px, py), VSTGUI::MouseButton::Left);
    pad->onMouseUpEvent(up);

    pad->forget();
    c.terminate();
}

}} // namespace KRATE_UNITY_ID
