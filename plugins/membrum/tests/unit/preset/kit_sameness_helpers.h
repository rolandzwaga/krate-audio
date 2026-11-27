#pragma once
// ==============================================================================
// Kit sameness helpers (fix plan T5.7-T5.13)
// ==============================================================================
// Render one factory-kit pad (or one default-kit pad) through a real Processor
// (48 kHz, block 256, 16 output buses) and read the audit's kit-quality
// features: peak, rms500, decay to -60 dB, the 200 ms centroid and the 24 log
// bands. The rig and the feature arithmetic are the audit probe's
// (membrum_processor_rig.h, ported from audit_quality_probes.cpp.txt), so the
// numbers stay comparable with specs/membrum-audit/probes/kit-pads.csv and
// kit-pairs.csv.
// ==============================================================================

#include "membrum_processor_rig.h"

#include <algorithm>
#include <string>
#include <vector>

namespace Membrum::KitTest {

using Feat = TestRig::HitFeatures;

constexpr double kSampleRate = 48000.0;
constexpr float kVelocity100 = 100.0f / 127.0f;

// The audit's near-duplicate rule (report section 4).
constexpr double kNearDupBandDistDb = 3.0;
constexpr double kNearDupCentroidRatio = 1.10;
constexpr double kNearDupDecayRatio = 1.20;

inline double ratioHiLo(double a, double b)
{
    const double lo = std::min(a, b);
    const double hi = std::max(a, b);
    return lo > 0.0 ? hi / lo : 1e9;
}

inline bool isNearDuplicate(const Feat& a, const Feat& b)
{
    return TestRig::bandDistanceDb(a, b) < kNearDupBandDistDb
           && ratioHiLo(a.centroidHz, b.centroidHz) <= kNearDupCentroidRatio
           && ratioHiLo(a.decayS, b.decayS) <= kNearDupDecayRatio;
}

// Hit `note` of the factory kit "<category>/<kitName>" at velocity 100/127 from
// silence and analyse `seconds` of the main bus. A kit that fails to load
// returns a silent Feat.
inline Feat renderFactoryPad(const std::string& category, const std::string& kitName, int note, double seconds)
{
    for (int i = 0; i < static_cast<int>(TestRig::kFactoryKits.size()); ++i)
    {
        const auto& ref = TestRig::kFactoryKits[static_cast<std::size_t>(i)];
        if (category != ref.category || kitName != ref.name)
            continue;
        const TestRig::FactoryKit kit = TestRig::loadFactoryKit(i);
        if (!kit.ok)
            break;
        TestRig::ProcessorRig rig(kSampleRate);
        const auto r = TestRig::hitPad(rig, kit, note, kVelocity100, static_cast<int>(kSampleRate * seconds), -1);
        return TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite);
    }
    return {};
}

// Hit `note` of the default kit (a fresh Processor, no setState).
inline Feat renderDefaultKitPad(int note, double seconds)
{
    TestRig::ProcessorRig rig(kSampleRate);
    const auto r = TestRig::render(rig, {TestRig::onAt(0, note, kVelocity100)},
                                   static_cast<int>(kSampleRate * seconds));
    return TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite);
}

} // namespace Membrum::KitTest
