#pragma once

// ==============================================================================
// hitNoiseSeed -- the per-hit noise seed (T2.23, MB-025)
// ==============================================================================
// Every noise source of a voice (the exciters' noise and RNG, the click layer
// and the parallel noise layer) is seeded per hit from the pad and that pad's
// hit count. Two consecutive hits of one pad differ; two fresh pools that
// receive the same events render bit-identically; a stolen or choked voice
// renders what a pristine voice renders for the same pad and hit number,
// because the voice slot does not enter the seed. Each consumer XORs its own
// constant into the seed, so its stream stays distinct from the others'.
// ==============================================================================

#include <cstdint>

namespace Membrum {

/// Seed for hit `hitCount` of pad `padIndex`: the golden-ratio step over the
/// pad index plus the hit count, through the 32-bit MurmurHash3 finaliser.
/// Never 0 (an xorshift generator cannot run from 0).
[[nodiscard]] constexpr std::uint32_t hitNoiseSeed(int padIndex, std::uint32_t hitCount) noexcept
{
    std::uint32_t x = static_cast<std::uint32_t>(padIndex + 1) * 0x9E3779B9u + hitCount;
    x ^= x >> 16;
    x *= 0x85EBCA6Bu;
    x ^= x >> 13;
    x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x == 0 ? 1u : x;
}

} // namespace Membrum
