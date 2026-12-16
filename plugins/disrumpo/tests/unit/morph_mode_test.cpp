// ==============================================================================
// MorphEngine Mode Tests
// ==============================================================================
// Unit tests for morph mode behaviors (1D Linear, 2D Planar, 2D Radial).
//
// Constitution Principle XII: Test-First Development
// Reference: specs/005-morph-system/spec.md FR-003, FR-004, FR-005, SC-005
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <catch2/catch_approx.hpp>
#include <array>
#include <cmath>
#include <cstdio>

#include "dsp/morph_engine.h"
#include "dsp/morph_node.h"
#include "dsp/distortion_types.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

// =============================================================================
// Test Fixtures
// =============================================================================

namespace {

/// @brief Configure a MorphEngine for testing.
void prepareTestEngine(Disrumpo::MorphEngine& engine) {
    engine.prepare(44100.0, 512);
}

/// @brief Create standard 2-node setup (A at 0, B at 1) for 1D Linear mode.
std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> createTwoNodes() {
    std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> nodes;
    nodes[0] = Disrumpo::MorphNode(0, 0.0f, 0.0f, Disrumpo::DistortionType::SoftClip);
    nodes[1] = Disrumpo::MorphNode(1, 1.0f, 0.0f, Disrumpo::DistortionType::Tube);
    nodes[2] = Disrumpo::MorphNode(2, 0.0f, 1.0f, Disrumpo::DistortionType::Fuzz);
    nodes[3] = Disrumpo::MorphNode(3, 1.0f, 1.0f, Disrumpo::DistortionType::SineFold);
    return nodes;
}

/// @brief Create 3-node setup for 1D Linear mode (A at 0, B at 0.5, C at 1).
std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> createThreeNodesLinear() {
    std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> nodes;
    nodes[0] = Disrumpo::MorphNode(0, 0.0f, 0.0f, Disrumpo::DistortionType::SoftClip);
    nodes[1] = Disrumpo::MorphNode(1, 0.5f, 0.0f, Disrumpo::DistortionType::Tube);
    nodes[2] = Disrumpo::MorphNode(2, 1.0f, 0.0f, Disrumpo::DistortionType::Fuzz);
    nodes[3] = Disrumpo::MorphNode(3, 1.0f, 1.0f, Disrumpo::DistortionType::SineFold);
    return nodes;
}

/// @brief Create standard 4-node setup at corners for 2D modes.
std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> createFourCornerNodes() {
    std::array<Disrumpo::MorphNode, Disrumpo::kMaxMorphNodes> nodes;
    nodes[0] = Disrumpo::MorphNode(0, 0.0f, 0.0f, Disrumpo::DistortionType::SoftClip);   // Top-left
    nodes[1] = Disrumpo::MorphNode(1, 1.0f, 0.0f, Disrumpo::DistortionType::Tube);       // Top-right
    nodes[2] = Disrumpo::MorphNode(2, 0.0f, 1.0f, Disrumpo::DistortionType::Fuzz);       // Bottom-left
    nodes[3] = Disrumpo::MorphNode(3, 1.0f, 1.0f, Disrumpo::DistortionType::SineFold);   // Bottom-right
    return nodes;
}

} // anonymous namespace

// =============================================================================
// FR-003: 1D Linear Mode Tests
// =============================================================================

TEST_CASE("MorphEngine 1D Linear mode - position 0.0 gives 100% node A", "[morph][mode][linear][FR-003]") {
    // MorphEngine is ~936 KB (five DistortionAdapters); on the stack it overflows Windows'
    // 1 MB thread stack, so it lives on the heap here as it does in BandProcessor.
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createTwoNodes();
    engine.setNodes(nodes, 2);
    engine.setMode(Disrumpo::MorphMode::Linear1D);

    engine.calculateMorphWeights(0.0f, 0.0f);
    const auto& weights = engine.getWeights();

    REQUIRE(weights[0] == Approx(1.0f).margin(0.001f));
    REQUIRE(weights[1] == Approx(0.0f).margin(0.001f));
}

TEST_CASE("MorphEngine 1D Linear mode - position 1.0 gives 100% node B", "[morph][mode][linear][FR-003]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createTwoNodes();
    engine.setNodes(nodes, 2);
    engine.setMode(Disrumpo::MorphMode::Linear1D);

    engine.calculateMorphWeights(1.0f, 0.0f);
    const auto& weights = engine.getWeights();

    REQUIRE(weights[0] == Approx(0.0f).margin(0.001f));
    REQUIRE(weights[1] == Approx(1.0f).margin(0.001f));
}

TEST_CASE("MorphEngine 1D Linear mode - position 0.5 gives 50% A, 50% B", "[morph][mode][linear][FR-003]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createTwoNodes();
    engine.setNodes(nodes, 2);
    engine.setMode(Disrumpo::MorphMode::Linear1D);

    engine.calculateMorphWeights(0.5f, 0.0f);
    const auto& weights = engine.getWeights();

    REQUIRE(weights[0] == Approx(0.5f).margin(0.01f));
    REQUIRE(weights[1] == Approx(0.5f).margin(0.01f));
}

TEST_CASE("MorphEngine 1D Linear mode - 3 nodes at 0, 0.5, 1.0 with position 0.25", "[morph][mode][linear][FR-003]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createThreeNodesLinear();
    engine.setNodes(nodes, 3);
    engine.setMode(Disrumpo::MorphMode::Linear1D);

    // Position 0.25: distances are 0.25 (to A at 0), 0.25 (to B at 0.5), 0.75 (to C at 1.0)
    engine.calculateMorphWeights(0.25f, 0.0f);
    const auto& weights = engine.getWeights();

    // A and B should have equal weights (both 0.25 distance), C should have lower weight
    REQUIRE(weights[0] == Approx(weights[1]).margin(0.01f));
    REQUIRE(weights[0] > weights[2]);
    // Sum should be 1.0
    float sum = weights[0] + weights[1] + weights[2];
    REQUIRE(sum == Approx(1.0f).margin(0.001f));
}

TEST_CASE("MorphEngine 1D Linear mode - ignores Y position", "[morph][mode][linear][FR-003]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createTwoNodes();
    engine.setNodes(nodes, 2);
    engine.setMode(Disrumpo::MorphMode::Linear1D);

    // Different Y values should produce same weights
    engine.calculateMorphWeights(0.5f, 0.0f);
    const auto weights1 = engine.getWeights();

    engine.calculateMorphWeights(0.5f, 0.5f);
    const auto weights2 = engine.getWeights();

    engine.calculateMorphWeights(0.5f, 1.0f);
    const auto weights3 = engine.getWeights();

    REQUIRE(weights1[0] == Approx(weights2[0]).margin(0.001f));
    REQUIRE(weights2[0] == Approx(weights3[0]).margin(0.001f));
}

// D-029 / D-100 (fix plan T2.11): the processor keeps its nodes at the corners A(0,0),
// B(1,0), C(0,1), D(1,1). Linear1D used node X only, so C aliased A and D aliased B:
// C and D never reached weight 1 and the on-node branch at x = 0 / 1 dropped them in
// one step. Linear1D now places the active nodes evenly along the axis.
TEST_CASE("Linear1D with 4 corner nodes sweeps A->B->C->D with no weight jump",
          "[disrumpo][morph][mode][linear][D-029][D-100]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);

    struct Sweep {
        int count = 0;
        std::array<float, Disrumpo::kMaxMorphNodes> xAtOne{-1.0f, -1.0f, -1.0f, -1.0f};
        float maxStep = 0.0f;
    };
    std::array<Sweep, 2> sweeps{};
    for (size_t c = 0; c < sweeps.size(); ++c) {
        const int count = static_cast<int>(c) + 3;
        engine.setNodes(createFourCornerNodes(), count);
        engine.setMode(Disrumpo::MorphMode::Linear1D);

        auto& xAtOne = sweeps[c].xAtOne;
        sweeps[c].count = count;
        std::array<float, Disrumpo::kMaxMorphNodes> previous{};
        float maxStep = 0.0f;
        float maxStepX = 0.0f;
        constexpr int kSteps = 1000;
        for (int s = 0; s <= kSteps; ++s) {
            const float x = static_cast<float>(s) / static_cast<float>(kSteps);
            engine.calculateMorphWeights(x, 0.5f);
            const auto& w = engine.getWeights();
            for (int i = 0; i < count; ++i) {
                if (w[i] == 1.0f && xAtOne[i] < 0.0f) xAtOne[i] = x;
                if (s > 0 && std::abs(w[i] - previous[i]) > maxStep) {
                    maxStep = std::abs(w[i] - previous[i]);
                    maxStepX = x;
                }
            }
            previous = w;
        }
        std::printf("T2.11 Linear1D %d corner nodes: weight 1 at x = A %.3f, B %.3f, C %.3f, D %.3f; "
                    "max |dw| per 1e-3 step %.4f at x = %.3f\n",
                    count, static_cast<double>(xAtOne[0]), static_cast<double>(xAtOne[1]),
                    static_cast<double>(xAtOne[2]), static_cast<double>(xAtOne[3]),
                    static_cast<double>(maxStep), static_cast<double>(maxStepX));
        sweeps[c].maxStep = maxStep;
    }

    for (const auto& sweep : sweeps) {
        INFO("active nodes " << sweep.count);
        for (int i = 0; i < sweep.count; ++i) {
            INFO("node " << i);
            REQUIRE(sweep.xAtOne[i] >= 0.0f);
            if (i > 0) REQUIRE(sweep.xAtOne[i] > sweep.xAtOne[i - 1]);  // visited in turn A, B, C, D
        }
        REQUIRE(sweep.maxStep < 0.05f);
    }
}

// A node's place on the 1D line is its own (MorphNode::linePos, the "Line Pos" parameter), apart from its 2-D
// corner: Linear1D weighs each node at its line position. A node without one (linePos < 0) keeps the even spacing
// above.
TEST_CASE("Linear1D weighs each node at its line position", "[disrumpo][morph][mode][linear][line]") {
    using Disrumpo::MorphMode;
    using Disrumpo::MorphNode;
    std::array<MorphNode, Disrumpo::kMaxMorphNodes> nodes{};
    nodes[0] = MorphNode(0, 0.0f, 0.0f, Disrumpo::DistortionType::SoftClip);
    nodes[1] = MorphNode(1, 1.0f, 0.0f, Disrumpo::DistortionType::Tube);
    nodes[0].linePos = 0.0f;
    nodes[1].linePos = 0.25f;

    // B sits at 0.25, not at the end of the line
    const auto atB = Disrumpo::MorphEngine::computeWeights(MorphMode::Linear1D, nodes, 2, 0.25f, 0.5f);
    CHECK(atB[1] == 1.0f);
    const auto atEnd = Disrumpo::MorphEngine::computeWeights(MorphMode::Linear1D, nodes, 2, 1.0f, 0.5f);
    CHECK(atEnd[1] < 0.7f);  // 0.64: B is 0.75 away, A 1.0
    CHECK(atEnd[0] > 0.3f);

    // Two nodes on the same spot share it
    nodes[2] = MorphNode(2, 0.0f, 1.0f, Disrumpo::DistortionType::Fuzz);
    nodes[1].linePos = 1.0f;
    nodes[2].linePos = 0.0f;
    const auto shared = Disrumpo::MorphEngine::computeWeights(MorphMode::Linear1D, nodes, 3, 0.0f, 0.5f);
    CHECK(shared[0] == Approx(0.5f).margin(1e-6f));
    CHECK(shared[2] == Approx(0.5f).margin(1e-6f));
    CHECK(shared[1] == 0.0f);

    // The 2-D modes ignore the line position
    const auto planar = Disrumpo::MorphEngine::computeWeights(MorphMode::Planar2D, nodes, 3, 1.0f, 0.0f);
    CHECK(planar[1] == 1.0f);  // B's corner (1, 0)
}

// =============================================================================
// FR-004: 2D Planar Mode Tests
// =============================================================================

TEST_CASE("MorphEngine 2D Planar mode - cursor at (0,0) gives node A 100%", "[morph][mode][planar][FR-004]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Planar2D);

    engine.calculateMorphWeights(0.0f, 0.0f);
    const auto& weights = engine.getWeights();

    REQUIRE(weights[0] == Approx(1.0f).margin(0.001f));
    REQUIRE(weights[1] == Approx(0.0f).margin(0.001f));
    REQUIRE(weights[2] == Approx(0.0f).margin(0.001f));
    REQUIRE(weights[3] == Approx(0.0f).margin(0.001f));
}

TEST_CASE("MorphEngine 2D Planar mode - cursor at (0.5, 0.5) gives all 4 nodes 25% each", "[morph][mode][planar][FR-004]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Planar2D);

    engine.calculateMorphWeights(0.5f, 0.5f);
    const auto& weights = engine.getWeights();

    REQUIRE(weights[0] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[1] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[2] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[3] == Approx(0.25f).margin(0.01f));
}

TEST_CASE("MorphEngine 2D Planar mode - cursor at (0.25, 0.25) gives node A highest weight", "[morph][mode][planar][FR-004]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Planar2D);

    engine.calculateMorphWeights(0.25f, 0.25f);
    const auto& weights = engine.getWeights();

    // Node A at (0,0) should have highest weight (closest)
    REQUIRE(weights[0] > weights[1]);  // A > B
    REQUIRE(weights[0] > weights[2]);  // A > C
    REQUIRE(weights[0] > weights[3]);  // A > D

    // Node D at (1,1) should have lowest weight (farthest)
    REQUIRE(weights[3] < weights[1]);
    REQUIRE(weights[3] < weights[2]);
}

TEST_CASE("MorphEngine 2D Planar mode - cursor at each corner", "[morph][mode][planar][FR-004]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Planar2D);

    SECTION("top-left corner (0,0) - node A") {
        engine.calculateMorphWeights(0.0f, 0.0f);
        const auto& weights = engine.getWeights();
        REQUIRE(weights[0] == Approx(1.0f).margin(0.001f));
    }

    SECTION("top-right corner (1,0) - node B") {
        engine.calculateMorphWeights(1.0f, 0.0f);
        const auto& weights = engine.getWeights();
        REQUIRE(weights[1] == Approx(1.0f).margin(0.001f));
    }

    SECTION("bottom-left corner (0,1) - node C") {
        engine.calculateMorphWeights(0.0f, 1.0f);
        const auto& weights = engine.getWeights();
        REQUIRE(weights[2] == Approx(1.0f).margin(0.001f));
    }

    SECTION("bottom-right corner (1,1) - node D") {
        engine.calculateMorphWeights(1.0f, 1.0f);
        const auto& weights = engine.getWeights();
        REQUIRE(weights[3] == Approx(1.0f).margin(0.001f));
    }
}

// =============================================================================
// FR-005: 2D Radial Mode Tests
// =============================================================================

TEST_CASE("MorphEngine 2D Radial mode - center gives all nodes equal weight", "[morph][mode][radial][FR-005]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Radial2D);

    // Center is at (0.5, 0.5)
    engine.calculateMorphWeights(0.5f, 0.5f);
    const auto& weights = engine.getWeights();

    // All nodes should have equal weight at center
    REQUIRE(weights[0] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[1] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[2] == Approx(0.25f).margin(0.01f));
    REQUIRE(weights[3] == Approx(0.25f).margin(0.01f));
}

TEST_CASE("MorphEngine 2D Radial mode - edge toward corner gives that node highest weight", "[morph][mode][radial][FR-005]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Radial2D);

    // Position toward top-left corner (node A at 0,0)
    // Moving from center (0.5, 0.5) toward (0, 0)
    engine.calculateMorphWeights(0.1f, 0.1f);
    const auto& weights = engine.getWeights();

    // Node A should have highest weight (angle points toward it)
    REQUIRE(weights[0] > weights[1]);
    REQUIRE(weights[0] > weights[2]);
    REQUIRE(weights[0] > weights[3]);
}

TEST_CASE("MorphEngine 2D Radial mode - weights sum to 1.0", "[morph][mode][radial][FR-005]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);
    engine.setMode(Disrumpo::MorphMode::Radial2D);

    SECTION("center position") {
        engine.calculateMorphWeights(0.5f, 0.5f);
        const auto& weights = engine.getWeights();
        float sum = weights[0] + weights[1] + weights[2] + weights[3];
        REQUIRE(sum == Approx(1.0f).margin(0.001f));
    }

    SECTION("edge position") {
        engine.calculateMorphWeights(0.9f, 0.5f);
        const auto& weights = engine.getWeights();
        float sum = weights[0] + weights[1] + weights[2] + weights[3];
        REQUIRE(sum == Approx(1.0f).margin(0.001f));
    }

    SECTION("arbitrary position") {
        engine.calculateMorphWeights(0.3f, 0.7f);
        const auto& weights = engine.getWeights();
        float sum = weights[0] + weights[1] + weights[2] + weights[3];
        REQUIRE(sum == Approx(1.0f).margin(0.001f));
    }
}

// =============================================================================
// Mode Switching Tests
// =============================================================================

TEST_CASE("MorphEngine mode switching produces different weights", "[morph][mode]") {
    auto engineOwner = std::make_unique<Disrumpo::MorphEngine>();
    auto& engine = *engineOwner;
    prepareTestEngine(engine);
    auto nodes = createFourCornerNodes();
    engine.setNodes(nodes, 4);

    // Position that should give different results in different modes
    constexpr float testX = 0.3f;
    constexpr float testY = 0.7f;

    engine.setMode(Disrumpo::MorphMode::Linear1D);
    engine.calculateMorphWeights(testX, testY);
    const auto linear1DWeights = engine.getWeights();

    engine.setMode(Disrumpo::MorphMode::Planar2D);
    engine.calculateMorphWeights(testX, testY);
    const auto planar2DWeights = engine.getWeights();

    engine.setMode(Disrumpo::MorphMode::Radial2D);
    engine.calculateMorphWeights(testX, testY);
    const auto radial2DWeights = engine.getWeights();

    // Linear1D ignores Y, so it should differ from 2D modes
    bool linearDifferent = false;
    for (int i = 0; i < 4; ++i) {
        if (std::abs(linear1DWeights[i] - planar2DWeights[i]) > 0.01f) {
            linearDifferent = true;
            break;
        }
    }
    REQUIRE(linearDifferent);

    // All modes should sum to 1.0
    float sum1D = linear1DWeights[0] + linear1DWeights[1] + linear1DWeights[2] + linear1DWeights[3];
    float sum2DP = planar2DWeights[0] + planar2DWeights[1] + planar2DWeights[2] + planar2DWeights[3];
    float sum2DR = radial2DWeights[0] + radial2DWeights[1] + radial2DWeights[2] + radial2DWeights[3];

    REQUIRE(sum1D == Approx(1.0f).margin(0.001f));
    REQUIRE(sum2DP == Approx(1.0f).margin(0.001f));
    REQUIRE(sum2DR == Approx(1.0f).margin(0.001f));
}

}} // namespace KRATE_UNITY_ID
