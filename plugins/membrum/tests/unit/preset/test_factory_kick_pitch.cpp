// ==============================================================================
// Factory kick pitch (fix plan T5.10, MB-239)
// ==============================================================================
// The 808 Electronic Kit, 909 Drum Machine and Trap Modern kicks (note 36) are
// three different kicks: their settled pitches differ pairwise by at least one
// semitone, and no pair is a near-duplicate under the audit's rule.
//
// The pitch is read as MB-239 asks: the kick is rendered through a real
// Processor at 512-sample blocks, the mono render is low-passed (second order,
// 150 Hz), and the instantaneous frequency is the inverse of the period between
// successive positive-going zero crossings. The settled pitch of a hit is the
// mean over 250-300 ms; each kick is read as the median over 32 hits.
//
// The 808 kick stays the producer-style 200 -> 40 Hz boom (ruling 2026-11-28,
// pre-authorized): the TR-808 circuit reference half of MB-239 is ruled out, so
// no case pins the 808 to Werner et al.'s 56 / 49.5 Hz.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "kit_sameness_helpers.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum::KitTest;

namespace {

constexpr int kPitchBlockSize = 512;
constexpr double kPitchLowpassHz = 150.0;
constexpr double kSettledFromS = 0.250;
constexpr double kSettledToS = 0.300;
constexpr double kHitSeconds = 2.0;
constexpr double kMinPeriodPeak = 1e-6;

// One positive-going zero-crossing period of the low-passed render: its
// frequency and the time of its midpoint.
struct PeriodReading
{
    double midS = 0.0;
    double hz = 0.0;
};

// Mono (L + R) / 2, low-passed by a second-order Butterworth (RBJ cookbook,
// Q = 1/sqrt(2)) at 150 Hz, then one reading per period between successive
// positive-going zero crossings (crossing times interpolated linearly).
std::vector<PeriodReading> instantaneousFrequency(const std::vector<float>& L, const std::vector<float>& R)
{
    const double w0 = 2.0 * std::numbers::pi * kPitchLowpassHz / kSampleRate;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / std::numbers::sqrt2;
    const double a0 = 1.0 + alpha;
    const double b0 = (1.0 - cw) / 2.0 / a0;
    const double b1 = (1.0 - cw) / a0;
    const double b2 = b0;
    const double a1 = -2.0 * cw / a0;
    const double a2 = (1.0 - alpha) / a0;

    std::vector<PeriodReading> out;
    double x1 = 0.0;
    double x2 = 0.0;
    double y1 = 0.0;
    double y2 = 0.0;
    double prevY = 0.0;
    double lastCrossing = -1.0;
    double periodPeak = 0.0;
    const std::size_t n = std::min(L.size(), R.size());
    for (std::size_t i = 0; i < n; ++i)
    {
        const double x = 0.5 * (static_cast<double>(L[i]) + static_cast<double>(R[i]));
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        periodPeak = std::max(periodPeak, std::abs(y));
        if (i > 0 && prevY < 0.0 && y >= 0.0)
        {
            const double t = static_cast<double>(i - 1) + prevY / (prevY - y);
            // Once the kick has ended, the filter's own decaying ring (about
            // 106 Hz) keeps crossing zero far below audibility: skip periods
            // quieter than -120 dBFS.
            if (lastCrossing >= 0.0 && periodPeak > kMinPeriodPeak)
                out.push_back({.midS = 0.5 * (t + lastCrossing) / kSampleRate,
                               .hz = kSampleRate / (t - lastCrossing)});
            lastCrossing = t;
            periodPeak = 0.0;
        }
        prevY = y;
    }
    return out;
}

// Mean frequency of the periods whose midpoint lies in [fromS, toS]; 0 if none.
double meanHzBetween(const std::vector<PeriodReading>& periods, double fromS, double toS)
{
    double sum = 0.0;
    int count = 0;
    for (const auto& p : periods)
    {
        if (p.midS < fromS || p.midS > toS)
            continue;
        sum += p.hz;
        ++count;
    }
    return count > 0 ? sum / count : 0.0;
}

double medianOf(std::vector<double> v)
{
    if (v.empty())
        return 0.0;
    std::sort(v.begin(), v.end());
    const std::size_t m = v.size() / 2;
    return v.size() % 2 == 1 ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

struct KickReading
{
    std::vector<double> settledHz; // one per hit
    std::vector<Feat> feats;       // one per hit
    Feat feat;                     // mean features over the hits (meanOf)
    double medianHz = 0.0;         // the median of settledHz
    double minHz = 0.0;
    double maxHz = 0.0;
};

// Load "<category>/<kitName>" once into a 512-sample-block Processor and hit
// note 36 `hits` times in succession at velocity 100/127 (kHitSeconds apart).
// The pitch over hits is the median of the per-hit settled pitches: the Trap
// kick's tail is bimodal from hit to hit (per-hit seeding, fix plan T2.23): in
// about one hit in five a partial near 115 Hz outweighs the 56 Hz one in the
// 250-300 ms window, which a mean of hits follows and a median does not.
KickReading readKick(const std::string& category, const std::string& kitName, int hits)
{
    KickReading k;
    for (std::size_t i = 0; i < Membrum::TestRig::kFactoryKits.size(); ++i)
    {
        const auto& ref = Membrum::TestRig::kFactoryKits[i];
        if (category != ref.category || kitName != ref.name)
            continue;
        const auto kit = Membrum::TestRig::loadFactoryKit(static_cast<int>(i));
        if (!kit.ok)
            break;
        Membrum::TestRig::ProcessorRig rig(kSampleRate, kPitchBlockSize);
        Membrum::TestRig::loadKitInto(rig, kit);
        for (int h = 0; h < hits; ++h)
        {
            const auto r = Membrum::TestRig::render(rig, {Membrum::TestRig::onAt(0, 36, kVelocity100)},
                                                    static_cast<int>(kSampleRate * kHitSeconds));
            k.feats.push_back(Membrum::TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite));
            k.settledHz.push_back(meanHzBetween(instantaneousFrequency(r.L, r.R), kSettledFromS, kSettledToS));
        }
        k.feat = meanOf(k.feats);
        break;
    }
    if (!k.settledHz.empty())
    {
        k.medianHz = medianOf(k.settledHz);
        k.minHz = *std::min_element(k.settledHz.begin(), k.settledHz.end());
        k.maxHz = *std::max_element(k.settledHz.begin(), k.settledHz.end());
    }
    return k;
}

double semitonesApart(double a, double b)
{
    return a > 0.0 && b > 0.0 ? std::abs(12.0 * std::log2(a / b)) : 0.0;
}

} // namespace

// MB-239 (distinctness half): the three factory kicks settle at pitches at
// least one semitone apart, and no two are near-duplicates.
TEST_CASE("Factory kicks: 808, 909 and Trap are distinct", "[preset][kick_pitch]")
{
    constexpr int kHits = 32;
    const KickReading k808 = readKick("Electronic", "808 Electronic Kit", kHits);
    const KickReading k909 = readKick("Electronic", "909 Drum Machine", kHits);
    const KickReading kTrap = readKick("Electronic", "Trap Modern", kHits);
    REQUIRE_FALSE(k808.feat.silent());
    REQUIRE_FALSE(k909.feat.silent());
    REQUIRE_FALSE(kTrap.feat.silent());

    const auto kickInfo = [](const KickReading& k) {
        std::ostringstream s;
        s << "settled " << k.medianHz << " Hz (median; hits " << k.minHz << " - " << k.maxHz << "), peak " << k.feat.peakDb
          << " dBFS, rms500 " << k.feat.rms500Db << " dBFS, decay " << k.feat.decayS << " s, centroid "
          << k.feat.centroidHz << " Hz";
        return s.str();
    };
    INFO("808: " << kickInfo(k808));
    INFO("909: " << kickInfo(k909));
    INFO("Trap: " << kickInfo(kTrap));
    REQUIRE(k808.medianHz > 0.0);
    REQUIRE(k909.medianHz > 0.0);
    REQUIRE(kTrap.medianHz > 0.0);

    const double st808_909 = semitonesApart(k808.medianHz, k909.medianHz);
    const double st808_trap = semitonesApart(k808.medianHz, kTrap.medianHz);
    const double st909_trap = semitonesApart(k909.medianHz, kTrap.medianHz);
    INFO("semitones apart: 808/909 " << st808_909 << ", 808/Trap " << st808_trap << ", 909/Trap " << st909_trap);
    CHECK(st808_909 >= 1.0);
    CHECK(st808_trap >= 1.0);
    CHECK(st909_trap >= 1.0);

    INFO("bandDist 808/909 " << bandDist(k808.feat, k909.feat) << " dB, 808/Trap " << bandDist(k808.feat, kTrap.feat)
                             << " dB, 909/Trap " << bandDist(k909.feat, kTrap.feat) << " dB");
    CHECK_FALSE(isNearDuplicate(k808.feat, k909.feat));
    CHECK_FALSE(isNearDuplicate(k808.feat, kTrap.feat));
    CHECK_FALSE(isNearDuplicate(k909.feat, kTrap.feat));
}

}} // namespace KRATE_UNITY_ID
