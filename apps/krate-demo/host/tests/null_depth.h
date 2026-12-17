#pragma once
// Krate Demo host tests: null depth between two renders (specs/krate-demo-phase5 plan §7.1 "Null depth"; tasks.md
// rule 10, T003 item 7). Never a bit-exact digest over float samples: 20·log10(rms(a − b) / rms(a)) per channel over the
// overlapping frames, worst (largest) channel. Pure, header-only.
//
// No infinity constant (tasks.md rule 7): the result is clamped to [kNullDepthFloorDb, kNullDepthCeilingDb].
//   - rms(a − b) == 0 (identical, silence included) gives the floor, -400 dB.
//   - rms(a) == 0 with rms(a − b) > 0 gives the ceiling, +400 dB (a reference of silence cannot null a signal).
//   - Different channel counts, no channel, no overlapping frame, or a non-finite sum give the ceiling, so a broken
//     comparison never passes a "≤ -80 dB" bar.

#include "host_test_support.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Krate::DemoHost::Test {

inline constexpr double kNullDepthFloorDb = -400.0;
inline constexpr double kNullDepthCeilingDb = 400.0;

[[nodiscard]] inline double nullDepthDb(const WavInfo& a, const WavInfo& b)
{
    const std::size_t channels = a.channels;
    if (channels == 0 || a.channels != b.channels)
        return kNullDepthCeilingDb;

    const std::uint64_t framesA = std::min<std::uint64_t>(a.frames, a.interleaved.size() / channels);
    const std::uint64_t framesB = std::min<std::uint64_t>(b.frames, b.interleaved.size() / channels);
    const auto frames = static_cast<std::size_t>(std::min(framesA, framesB));
    if (frames == 0)
        return kNullDepthCeilingDb;

    // rms(a − b) / rms(a) over the same frame count: the 1/N factors cancel, so the ratio of the sums is enough.
    constexpr double kFloorPowerRatio = 1e-40; // 10·log10(1e-40) = -400 dB
    double worst = kNullDepthFloorDb;
    for (std::size_t c = 0; c < channels; ++c) {
        double sumRef = 0.0;
        double sumDiff = 0.0;
        for (std::size_t f = 0; f < frames; ++f) {
            const double x = a.interleaved[(f * channels) + c];
            const double d = x - static_cast<double>(b.interleaved[(f * channels) + c]);
            sumRef += x * x;
            sumDiff += d * d;
        }
        // NaN fails both comparisons, so a non-finite sum takes the ceiling.
        if (!(sumRef >= 0.0 && sumRef <= 1e300) || !(sumDiff >= 0.0 && sumDiff <= 1e300))
            return kNullDepthCeilingDb;

        double depth = 0.0;
        if (sumDiff == 0.0)
            depth = kNullDepthFloorDb;
        else if (sumRef == 0.0)
            depth = kNullDepthCeilingDb;
        else {
            const double ratio = sumDiff / sumRef;
            depth = ratio <= kFloorPowerRatio ? kNullDepthFloorDb
                                              : std::clamp(10.0 * std::log10(ratio), kNullDepthFloorDb, kNullDepthCeilingDb);
        }
        worst = std::max(worst, depth);
    }
    return worst;
}

} // namespace Krate::DemoHost::Test
