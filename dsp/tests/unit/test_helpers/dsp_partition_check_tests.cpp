// ==============================================================================
// Self-test: dsp_partition_check.h
// ==============================================================================
// The partition helper must pass a per-sample object and must catch the planted
// defects it exists for: a control chunk restarted at every call (the shape of
// BR-036 / BR-123), a reset() that forgets state, and a residual on a silent
// reference.
//
// Reference: specs/block-rate-audit/shared-design.md section 2.21 (BR-153)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp_partition_check.h"

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::TestSupport;

namespace {

constexpr double kTwoPi = 6.283185307179586;

std::vector<float> testInput(std::size_t length) {
    std::vector<float> input(length);
    for (std::size_t i = 0; i < length; ++i) {
        input[i] = 0.5f * static_cast<float>(std::sin(kTwoPi * 0.0123 * static_cast<double>(i))) + 0.25f;
    }
    return input;
}

const PartitionCheckResult* findPlan(const std::vector<PartitionCheckResult>& results, const std::string& name) {
    for (const auto& r : results) {
        if (r.plan == name) return &r;
    }
    return nullptr;
}

// Per-sample one-pole low-pass, state carried in the object.
struct CleanLowPass {
    float y = 0.0f;
};

const auto renderCleanLowPass = [](CleanLowPass& o, std::span<const float> in, std::span<float> out,
                                   std::size_t offset, std::size_t n) {
    for (std::size_t i = offset; i < offset + n; ++i) {
        o.y += 0.05f * (in[i] - o.y);
        out[i] = o.y;
    }
};

// A gain recomputed from an internal LFO at the start of each 16-sample control
// chunk, with the chunk counter reset at the start of every call: block dependent.
struct ChunkRestartGain {
    double phase = 0.0;
    float gain = 1.0f;
    std::size_t chunkPos = 0;
};

const auto renderChunkRestartGain = [](ChunkRestartGain& o, std::span<const float> in, std::span<float> out,
                                       std::size_t offset, std::size_t n) {
    o.chunkPos = 0;  // the planted defect
    for (std::size_t i = offset; i < offset + n; ++i) {
        if (o.chunkPos == 0) o.gain = 0.5f + 0.5f * static_cast<float>(std::sin(kTwoPi * o.phase));
        o.chunkPos = (o.chunkPos + 1) % 16;
        out[i] = in[i] * o.gain;
        o.phase += 0.001;
    }
};

// A sine LFO; `leakyReset` selects a reset() that forgets to reset the phase.
struct ResetLfo {
    double phase = 0.0;
    bool leakyReset = false;
    void reset() {
        if (!leakyReset) phase = 0.0;
    }
};

const auto renderResetLfo = [](ResetLfo& o, std::span<const float>, std::span<float> out, std::size_t offset,
                               std::size_t n) {
    for (std::size_t i = offset; i < offset + n; ++i) {
        out[i] = static_cast<float>(std::sin(kTwoPi * o.phase));
        o.phase += 0.0037;
    }
};

const auto useThenResetLfo = [](ResetLfo& o) {
    std::vector<float> scratch(1000);
    std::vector<float> silence(1000, 0.0f);
    renderResetLfo(o, silence, scratch, 0, scratch.size());
    o.reset();
};

}  // namespace

TEST_CASE("PartitionCheck_StandardPartitions_AreFixed", "[partition-check][selftest]") {
    const auto plans = standardPartitions();
    REQUIRE(plans.size() == 7);
    const std::vector<std::string> names{"1", "7", "64", "513", "4097", "8192", "varying"};
    const std::vector<std::size_t> fixed{1, 7, 64, 513, 4097, 8192};
    for (std::size_t i = 0; i < names.size(); ++i) {
        CHECK(plans[i].name == names[i]);
    }
    for (std::size_t i = 0; i < fixed.size(); ++i) {
        CHECK(plans[i].sizes == std::vector<std::size_t>{fixed[i]});
    }
    const auto& varying = plans[6].sizes;
    REQUIRE(varying.size() == 64);
    bool allSame = true;
    for (const std::size_t n : varying) {
        CHECK(n >= 1);
        CHECK(n <= 2048);
        allSame = allSame && n == varying.front();
    }
    CHECK_FALSE(allSame);

    const auto again = standardPartitions();
    REQUIRE(again.size() == plans.size());
    for (std::size_t i = 0; i < plans.size(); ++i) {
        CHECK(again[i].name == plans[i].name);
        CHECK(again[i].sizes == plans[i].sizes);
    }
}

TEST_CASE("PartitionCheck_CleanToy_Passes", "[partition-check][selftest]") {
    const auto input = testInput(20000);
    const auto factory = [] { return CleanLowPass{}; };

    const auto results = measurePartitionInvariance(factory, renderCleanLowPass, input);
    REQUIRE(results.size() == 7);
    for (const auto& r : results) {
        INFO("plan " << r.plan << ": " << r.residualDbRePeak << " dB");
        CHECK(r.firstOver == -1);
    }
    checkPartitionInvariant(factory, renderCleanLowPass, input);
}

TEST_CASE("PartitionCheck_BlockDependentToy_Fails", "[partition-check][selftest]") {
    const auto input = testInput(20000);
    const auto results = measurePartitionInvariance([] { return ChunkRestartGain{}; }, renderChunkRestartGain, input);
    REQUIRE(results.size() == 7);
    for (const char* name : {"1", "7", "varying"}) {
        const auto* r = findPlan(results, name);
        REQUIRE(r != nullptr);
        INFO("plan " << r->plan << ": " << r->residualDbRePeak << " dB, first over " << r->firstOver);
        CHECK(r->firstOver >= 0);
        CHECK(r->residualDbRePeak > -80.0);
    }
}

TEST_CASE("PartitionCheck_ResetLeakToy_Fails", "[partition-check][selftest]") {
    const std::vector<float> silence(20000, 0.0f);

    SECTION("a reset() that forgets the phase is reported over the bar") {
        const auto results =
            measureResetEqualsFresh([] { return ResetLfo{0.0, true}; }, useThenResetLfo, renderResetLfo, silence);
        REQUIRE(results.size() == 1);
        INFO("residual " << results[0].residualDbRePeak << " dB");
        CHECK(results[0].firstOver >= 0);
        CHECK(results[0].residualDbRePeak > -80.0);
    }

    SECTION("a correct reset() passes") {
        checkResetEqualsFresh([] { return ResetLfo{0.0, false}; }, useThenResetLfo, renderResetLfo, silence);
    }
}

TEST_CASE("PartitionCheck_ZeroReference_RequiresExactZero", "[partition-check][selftest]") {
    // Silent everywhere, except a 1e-9 blip at the start of every 4097-sample call:
    // only the "4097" plan makes such calls.
    struct Silent {};
    const auto render = [](Silent&, std::span<const float>, std::span<float> out, std::size_t offset, std::size_t n) {
        for (std::size_t i = offset; i < offset + n; ++i) out[i] = 0.0f;
        if (n == 4097) out[offset] = 1e-9f;
    };
    const std::vector<float> input(20000, 0.0f);

    const auto results = measurePartitionInvariance([] { return Silent{}; }, render, input);
    REQUIRE(results.size() == 7);
    for (const auto& r : results) {
        INFO("plan " << r.plan << ": first over " << r.firstOver);
        if (r.plan == "4097") {
            CHECK(r.firstOver == 0);
            CHECK(r.actual == 1e-9f);
            CHECK(r.expected == 0.0f);
        } else {
            CHECK(r.firstOver == -1);
        }
    }
}

}} // namespace KRATE_UNITY_ID
