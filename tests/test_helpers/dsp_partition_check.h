// ==============================================================================
// dsp_partition_check.h - block-partition invariance checks for DSP components
// ==============================================================================
// A DSP block must produce the same output however its caller cuts the input
// into calls (bar B1 of specs/block-rate-audit/, design section 2.21). This
// header renders one input through fresh objects in different call partitions
// and compares each render with the reference: one fresh object rendered in
// calls of 512 samples (the last call shorter), the cut the plugin block-rate
// probe uses as its reference.
//
//   Factory:      () -> a prepared object (by value).
//   Render:       (Object&, std::span<const float> input, std::span<float> output,
//                  std::size_t offset, std::size_t n)
//                 renders samples [offset, offset + n) of the whole input into
//                 the same range of the whole output.
//   UseThenReset: (Object&) -> runs the object on something, then resets /
//                 re-prepares it the way its owner does.
//
// Bar: every output sample satisfies |a - b| <= barRelativeToPeak * peak(reference).
// A silent reference (peak 0) therefore allows no residual at all.
//
// Test code only: header-only, Catch2 + the standard library, no VST3 and no
// Krate DSP include, so every dsp test executable can use it. It allocates (it
// is not audio-thread code); the object under test is constructed by the factory
// before rendering, so the check never asks the object to allocate.
// ==============================================================================

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

/// One way of cutting the input into calls: `sizes` is repeated to the end of
/// the input, the last call shortened.
struct PartitionPlan {
    std::string name;
    std::vector<std::size_t> sizes;
};

/// The outcome of one comparison against the reference render.
struct PartitionCheckResult {
    std::string plan;
    /// Worst |a - b| over the whole render, in dB re the reference peak (re 1.0
    /// when the reference is silent); -400 dB when the renders are identical.
    double residualDbRePeak = -400.0;
    /// First sample index over the bar, -1 when every sample is within it.
    std::ptrdiff_t firstOver = -1;
    /// Reference and tested value at firstOver (at the worst sample when within the bar).
    float expected = 0.0f;
    float actual = 0.0f;
};

/// Reference call size (the plugin probe's reference block).
inline constexpr std::size_t kPartitionReferenceBlock = 512;

/// The standard plans, in this order: 1, 7, 64, 513, 4097, 8192, varying.
/// `varying` is a fixed list of 64 sizes drawn log-uniformly in [1, 2048] from a
/// xorshift64 seeded with 0x2545F4914F6CDD1D (the seed and draw of the plugin
/// probe's varying plan). No plan has a zero-length call.
[[nodiscard]] inline std::vector<PartitionPlan> standardPartitions() {
    std::vector<PartitionPlan> plans;
    for (const std::size_t n : {std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{513},
                                std::size_t{4097}, std::size_t{8192}}) {
        plans.push_back({std::to_string(n), {n}});
    }
    PartitionPlan varying{"varying", {}};
    std::uint64_t rng = 0x2545F4914F6CDD1Dull;
    for (int i = 0; i < 64; ++i) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        const double u = static_cast<double>(rng >> 11) * (1.0 / 9007199254740992.0);
        const double n = std::clamp(std::floor(std::exp(u * std::log(2049.0))), 1.0, 2048.0);
        varying.sizes.push_back(static_cast<std::size_t>(n));
    }
    plans.push_back(std::move(varying));
    return plans;
}

namespace partition_check_detail {

/// Renders the whole input through `object` in calls of `sizes`, cycled.
template <class Object, class Render>
[[nodiscard]] std::vector<float> renderInCalls(Object& object, Render& render, std::span<const float> input,
                                               const std::vector<std::size_t>& sizes) {
    std::vector<float> output(input.size(), 0.0f);
    std::size_t offset = 0;
    std::size_t call = 0;
    while (offset < input.size()) {
        const std::size_t n = std::min(sizes[call % sizes.size()], input.size() - offset);
        render(object, input, std::span<float>(output), offset, n);
        offset += n;
        ++call;
    }
    return output;
}

template <class Factory, class Render>
[[nodiscard]] std::vector<float> renderReference(Factory& factory, Render& render, std::span<const float> input) {
    auto object = factory();
    return renderInCalls(object, render, input, {kPartitionReferenceBlock});
}

/// Compares `actual` with `reference` sample by sample against the bar.
[[nodiscard]] inline PartitionCheckResult compare(std::string plan, const std::vector<float>& reference,
                                                  const std::vector<float>& actual, double barRelativeToPeak) {
    double peak = 0.0;
    for (const float x : reference) peak = std::max(peak, static_cast<double>(std::abs(x)));
    const double limit = barRelativeToPeak * peak;

    PartitionCheckResult result;
    result.plan = std::move(plan);
    double worst = 0.0;
    std::size_t worstIndex = 0;
    for (std::size_t i = 0; i < reference.size(); ++i) {
        const double d = std::abs(static_cast<double>(actual[i]) - static_cast<double>(reference[i]));
        // Written as !(d <= ...) on purpose: a NaN on either side makes d NaN,
        // which compares false with everything, so a non-finite output is over the
        // bar and is never taken for an unchanged sample.
        if (!(d <= worst)) {
            worst = d;
            worstIndex = i;
        }
        if (result.firstOver < 0 && !(d <= limit)) {
            result.firstOver = static_cast<std::ptrdiff_t>(i);
        }
    }
    const std::size_t at = result.firstOver >= 0 ? static_cast<std::size_t>(result.firstOver) : worstIndex;
    if (!reference.empty()) {
        result.expected = reference[at];
        result.actual = actual[at];
    }
    if (!(worst <= 0.0)) {
        result.residualDbRePeak = 20.0 * std::log10(worst / (peak > 0.0 ? peak : 1.0));
    }
    return result;
}

/// One INFO + CHECK per result (so every failing plan is listed and, with -s,
/// every plan's worst residual is printed), then one REQUIRE.
inline void requireAllWithin(const std::vector<PartitionCheckResult>& results) {
    bool allWithin = true;
    for (const auto& r : results) {
        INFO("plan " << r.plan << ": worst residual " << r.residualDbRePeak << " dB re reference peak");
        INFO("first sample over the bar: " << r.firstOver << " (reference " << r.expected << ", actual " << r.actual
                                           << ")");
        CHECK(r.firstOver == -1);
        allWithin = allWithin && r.firstOver == -1;
    }
    REQUIRE(allWithin);
}

}  // namespace partition_check_detail

/// For each plan of standardPartitions(): a fresh object from `factory` renders
/// the whole input in that plan's calls; the result compares it with the
/// 512-sample reference render.
template <class Factory, class Render>
[[nodiscard]] std::vector<PartitionCheckResult> measurePartitionInvariance(Factory&& factory, Render&& render,
                                                                           std::span<const float> input,
                                                                           double barRelativeToPeak = 1e-4) {
    const auto reference = partition_check_detail::renderReference(factory, render, input);
    std::vector<PartitionCheckResult> results;
    for (const auto& plan : standardPartitions()) {
        auto object = factory();
        const auto actual = partition_check_detail::renderInCalls(object, render, input, plan.sizes);
        results.push_back(partition_check_detail::compare(plan.name, reference, actual, barRelativeToPeak));
    }
    return results;
}

/// A fresh object and one that went through `useThenReset` render the input in
/// 512-sample calls; the one result compares them.
template <class Factory, class UseThenReset, class Render>
[[nodiscard]] std::vector<PartitionCheckResult> measureResetEqualsFresh(Factory&& factory, UseThenReset&& useThenReset,
                                                                        Render&& render, std::span<const float> input,
                                                                        double barRelativeToPeak = 1e-4) {
    const auto reference = partition_check_detail::renderReference(factory, render, input);
    auto object = factory();
    useThenReset(object);
    const auto actual = partition_check_detail::renderInCalls(object, render, input, {kPartitionReferenceBlock});
    return {partition_check_detail::compare("reset", reference, actual, barRelativeToPeak)};
}

/// REQUIREs measurePartitionInvariance to report every plan within the bar.
template <class Factory, class Render>
void checkPartitionInvariant(Factory&& factory, Render&& render, std::span<const float> input,
                             double barRelativeToPeak = 1e-4) {
    partition_check_detail::requireAllWithin(measurePartitionInvariance(
        std::forward<Factory>(factory), std::forward<Render>(render), input, barRelativeToPeak));
}

/// REQUIREs measureResetEqualsFresh to report the reset render within the bar.
template <class Factory, class UseThenReset, class Render>
void checkResetEqualsFresh(Factory&& factory, UseThenReset&& useThenReset, Render&& render,
                           std::span<const float> input, double barRelativeToPeak = 1e-4) {
    partition_check_detail::requireAllWithin(
        measureResetEqualsFresh(std::forward<Factory>(factory), std::forward<UseThenReset>(useThenReset),
                                std::forward<Render>(render), input, barRelativeToPeak));
}

}  // namespace Krate::TestSupport
