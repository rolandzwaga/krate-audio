// ==============================================================================
// Layer 0: Core Utility - SIMD dispatch pinning for test executables
// ==============================================================================
// See simd_dispatch.h. Compiled once in KrateDSP, where the Highway headers are visible (they are PRIVATE to the
// library, so no test target needs them).
// ==============================================================================

#include "krate/dsp/core/simd_dispatch.h"

#include "hwy/targets.h"

#include <cstdint>

namespace Krate::DSP {

void pinSimdDispatchForTests() noexcept {
#if HWY_ARCH_X86
    constexpr std::int64_t kPinned = HWY_AVX2;
#elif HWY_ARCH_ARM
    constexpr std::int64_t kPinned = HWY_NEON;
#else
    constexpr std::int64_t kPinned = 0;
#endif
    // Compiled into the dispatch table (HWY_TARGETS) and supported by this CPU; otherwise keep the CPU's detection.
    if constexpr ((kPinned & HWY_TARGETS) != 0) {
        hwy::SetSupportedTargetsForTest(0);   // read the CPU, not an earlier mock (HwyTargetMock re-pins through here)
        if ((hwy::SupportedTargets() & kPinned) != 0)
            hwy::SetSupportedTargetsForTest(kPinned);
    }
}

} // namespace Krate::DSP
