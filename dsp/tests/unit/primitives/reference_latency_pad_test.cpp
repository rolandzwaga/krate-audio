// ==============================================================================
// Unit Tests: ReferenceLatencyPad (Layer 1)
// ==============================================================================
// Block-rate audit T5.1 (specs/block-rate-audit/shared-design.md section 2.17):
// a rate-scaled stage padded to its 44.1 kHz latency in milliseconds, the delay
// itself, partition invariance, reset == fresh and no allocation after prepare().
//
// SINGLE OWNER OF THE GLOBAL operator new/delete REPLACEMENTS FOR
// dsp_primitives_tests (no other TU of this image includes
// <allocation_operator_overrides.h>); the allocation case checks that the
// counter is armed before it asserts zero.
// ==============================================================================

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/reference_latency_pad.h>

#include <allocation_detector.h>
#include <allocation_operator_overrides.h>
#include <dsp_partition_check.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

struct PadRow {
    std::size_t latencyAt44k1;
    std::array<std::size_t, 6> stage;   // the rate-scaled stage at each rate
    std::array<std::size_t, 6> total;
    std::array<std::size_t, 6> pad;
};

/// A deterministic test signal: a decaying two-tone burst plus a step.
std::vector<float> makeSignal(std::size_t n)
{
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const auto t = static_cast<float>(i);
        x[i] = 0.5f * std::sin(0.031f * t) * std::exp(-t / 6000.0f) + 0.25f * std::sin(0.0047f * t)
               + ((i / 997) % 2 == 0 ? 0.1f : -0.1f);
    }
    return x;
}

/// Renders the left channel from `input` and the right channel from -0.5 x input; `useRight`
/// selects which channel goes to the output span.
template <bool useRight>
void renderPad(ReferenceLatencyPad& pad, std::span<const float> input, std::span<float> output, std::size_t offset,
               std::size_t n)
{
    std::vector<float> l(input.begin() + static_cast<std::ptrdiff_t>(offset),
                         input.begin() + static_cast<std::ptrdiff_t>(offset + n));
    std::vector<float> r(n);
    for (std::size_t i = 0; i < n; ++i)
        r[i] = -0.5f * l[i];
    pad.process(l.data(), r.data(), n);
    for (std::size_t i = 0; i < n; ++i)
        output[offset + i] = useRight ? r[i] : l[i];
}

} // namespace

TEST_CASE("ReferenceLatencyPad pads a rate-scaled stage to the 44.1 kHz latency in ms", "[primitives][latency-pad]")
{
    const std::array<PadRow, 3> rows{{
        {1024, {1024, 1024, 2048, 2048, 4096, 4096}, {1024, 1115, 2048, 2229, 4096, 4458}, {0, 91, 0, 181, 0, 362}},
        {2048, {2048, 2048, 4096, 4096, 8192, 8192}, {2048, 2229, 4096, 4458, 8192, 8916}, {0, 181, 0, 362, 0, 724}},
        // 3072 = the sum of a 2048 and a 1024 stage, each rate-scaled.
        {3072, {3072, 3072, 6144, 6144, 12288, 12288}, {3072, 3344, 6144, 6687, 12288, 13375},
         {0, 272, 0, 543, 0, 1087}},
    }};

    for (const auto& row : rows) {
        for (std::size_t k = 0; k < kRates.size(); ++k) {
            const double fs = kRates[k];
            INFO("latency at 44.1 kHz " << row.latencyAt44k1 << ", fs " << fs);
            // The stage size of the table is the rate-scaled one.
            if (row.latencyAt44k1 == 3072)
                REQUIRE(rateScaledPow2(2048, fs) + rateScaledPow2(1024, fs) == row.stage[k]);
            else
                REQUIRE(rateScaledPow2(row.latencyAt44k1, fs) == row.stage[k]);

            ReferenceLatencyPad pad;
            pad.prepare(fs, row.stage[k], row.latencyAt44k1);
            CHECK(pad.padSamples() == row.pad[k]);
            CHECK(pad.totalLatencySamples() == row.total[k]);
            const double totalSeconds = static_cast<double>(pad.totalLatencySamples()) / fs;
            const double referenceSeconds = static_cast<double>(row.latencyAt44k1) / 44100.0;
            CHECK(std::abs(totalSeconds - referenceSeconds) <= 1.0 / fs);
        }
    }
}

TEST_CASE("ReferenceLatencyPad delays by padSamples and is partition invariant", "[primitives][latency-pad]")
{
    SECTION("an impulse comes out exactly padSamples() later on both channels")
    {
        for (const double fs : kRates) {
            ReferenceLatencyPad pad;
            pad.prepare(fs, rateScaledPow2(1024, fs), 1024);
            const std::size_t d = pad.padSamples();
            const std::size_t n = d + 64;
            std::vector<float> l(n, 0.0f), r(n, 0.0f);
            l[3] = 1.0f;
            r[3] = -0.75f;
            pad.process(l.data(), r.data(), n);
            INFO("fs " << fs << ", pad " << d);
            for (std::size_t i = 0; i < n; ++i) {
                REQUIRE(l[i] == (i == 3 + d ? 1.0f : 0.0f));
                REQUIRE(r[i] == (i == 3 + d ? -0.75f : 0.0f));
            }
        }
    }

    SECTION("the output does not depend on how the input is cut into calls")
    {
        const std::vector<float> input = makeSignal(20000);
        for (const double fs : {48000.0, 192000.0}) {
            INFO("fs " << fs);
            auto factory = [fs] {
                ReferenceLatencyPad pad;
                pad.prepare(fs, rateScaledPow2(2048, fs), 2048);
                return pad;
            };
            Krate::TestSupport::checkPartitionInvariant(factory, renderPad<false>, std::span<const float>(input));
            Krate::TestSupport::checkPartitionInvariant(factory, renderPad<true>, std::span<const float>(input));
        }
    }

    SECTION("pad 0 is a bit-identical pass-through")
    {
        ReferenceLatencyPad pad;
        pad.prepare(44100.0, 1024, 1024);
        REQUIRE(pad.padSamples() == 0u);
        REQUIRE(pad.totalLatencySamples() == 1024u);
        const std::vector<float> input = makeSignal(4096);
        std::vector<float> l = input, r = input;
        pad.process(l.data(), r.data(), l.size());
        for (std::size_t i = 0; i < input.size(); ++i) {
            REQUIRE(l[i] == input[i]);
            REQUIRE(r[i] == input[i]);
        }
    }

    SECTION("a stage latency above the reference gives pad 0, never a negative pad")
    {
        ReferenceLatencyPad pad;
        pad.prepare(48000.0, 2048, 1024);   // a caller that scaled by more than the rate
        CHECK(pad.padSamples() == 0u);
        CHECK(pad.totalLatencySamples() == 2048u);
        pad.prepare(96000.0, 2048, 1024);   // reference 2229
        CHECK(pad.padSamples() == 181u);
        pad.prepare(44100.0, 1500, 1024);
        CHECK(pad.padSamples() == 0u);
        CHECK(pad.totalLatencySamples() == 1500u);
    }

    SECTION("no allocation after prepare()")
    {
        ReferenceLatencyPad pad;
        pad.prepare(192000.0, rateScaledPow2(3072, 192000.0), 3072);
        REQUIRE(pad.padSamples() > 0u);
        std::vector<float> l = makeSignal(8192), r = makeSignal(8192);

        TestHelpers::ThreadScopedAllocationScope scope;
        TestHelpers::allocateObservably();
        const std::size_t armed = scope.getAllocationCount();
        INFO("the detector must count in this image");
        REQUIRE(armed > 0u);

        TestHelpers::ThreadScopedAllocationScope inner;   // restarts the counter at 0
        for (std::size_t off = 0; off < l.size(); off += 257) {
            const std::size_t n = std::min<std::size_t>(257, l.size() - off);
            pad.process(l.data() + off, r.data() + off, n);
        }
        pad.reset();
        pad.process(l.data(), r.data(), l.size());
        CHECK(inner.getAllocationCount() == 0u);
    }
}

TEST_CASE("ReferenceLatencyPad reset equals fresh", "[primitives][latency-pad]")
{
    const std::vector<float> input = makeSignal(12000);
    for (const double fs : {96000.0, 176400.0, 192000.0}) {
        INFO("fs " << fs);
        auto factory = [fs] {
            ReferenceLatencyPad pad;
            pad.prepare(fs, rateScaledPow2(1024, fs), 1024);
            return pad;
        };
        auto useThenReset = [&input](ReferenceLatencyPad& pad) {
            std::vector<float> l = input, r = input;
            pad.process(l.data(), r.data(), l.size());
            pad.reset();
        };
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, renderPad<false>,
                                                  std::span<const float>(input));
        Krate::TestSupport::checkResetEqualsFresh(factory, useThenReset, renderPad<true>,
                                                  std::span<const float>(input));
    }
}

}} // namespace KRATE_UNITY_ID
