// ==============================================================================
// Default kit: distinct pads (fix plan T5.8, MB-062 / MB-086)
// ==============================================================================
// The default kit (every new instance's sound, Processor::initialize) gives
// its 32 GM pads their own voices: the three hi-hats are three hats, the crash
// and the ride are two cymbals, and no two pads of one PadCategory render as
// near-duplicates under the audit's rule (bandDist < 3 dB, centroid ratio
// <= 1.10, decay ratio <= 1.20; report section 4).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "unit/preset/kit_sameness_helpers.h"

#include "dsp/default_kit.h"
#include "dsp/pad_category.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum::KitTest;

namespace {

namespace R = Membrum::TestRig;

std::array<Membrum::PadConfig, Membrum::kNumPads> defaultKitPads()
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    return pads;
}

// One default-kit pad hit `hits` times (hit numbers 0 .. hits-1 of the per-hit
// seeding, fix plan T2.23), each on a fresh Processor and analysed over
// `seconds`. feat is the mean of the hits (meanOf); rms2sDb[h] is hit h's RMS
// over the first 2 s in dB (the mono mix, as analyseHit reads it).
struct DefaultPadReading
{
    Feat feat;
    std::vector<Feat> hits;
    std::vector<double> rms2sDb;
    double rms2sMeanDb = -160.0;
};

DefaultPadReading readDefaultPad(int note, double seconds, int hits)
{
    DefaultPadReading out;
    double rmsSum = 0.0;
    for (int h = 0; h < hits; ++h)
    {
        R::ProcessorRig rig(kSampleRate);
        rig.proc->voicePoolForTest().setPadHitCountForTest(note - 36, static_cast<std::uint32_t>(h));
        const auto r = R::render(rig, {R::onAt(0, note, kVelocity100)}, static_cast<int>(kSampleRate * seconds));
        const std::size_t n2 = std::min(r.L.size(), static_cast<std::size_t>(kSampleRate * 2.0));
        double ss = 0.0;
        for (std::size_t i = 0; i < n2; ++i)
        {
            const double m = 0.5 * (static_cast<double>(r.L[i]) + static_cast<double>(r.R[i]));
            ss += m * m;
        }
        const double db = R::detail::toDb(std::sqrt(ss / static_cast<double>(std::max<std::size_t>(1, n2))));
        out.rms2sDb.push_back(db);
        rmsSum += db;
        out.hits.push_back(R::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite));
    }
    out.feat = meanOf(out.hits);
    out.rms2sMeanDb = rmsSum / static_cast<double>(hits);
    return out;
}

// max - min of f(h) over the hits.
template <typename F>
double spreadOver(int hits, F f)
{
    double lo = 1e300;
    double hi = -1e300;
    for (int h = 0; h < hits; ++h)
    {
        const double v = f(static_cast<std::size_t>(h));
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    return hi - lo;
}

// Cymbal notes ring for seconds: they are read over 4 s, the others over 2 s.
bool isLongNote(int note)
{
    return note == 49 || note == 51 || note == 52 || note == 53 || note == 55 || note == 57 || note == 59;
}

const char* categoryName(Membrum::PadCategory c)
{
    switch (c)
    {
    case Membrum::PadCategory::Kick: return "Kick";
    case Membrum::PadCategory::Snare: return "Snare";
    case Membrum::PadCategory::Tom: return "Tom";
    case Membrum::PadCategory::HatCymbal: return "HatCymbal";
    case Membrum::PadCategory::Perc: return "Perc";
    default: return "?";
    }
}

} // namespace

// MB-086: 32 pads, 32 voices (the template-only kit had 12).
TEST_CASE("DefaultKit: every pad has its own PadConfig", "[default_kit]")
{
    const auto pads = defaultKitPads();
    std::array<Membrum::State::PadSnapshot, Membrum::kNumPads> snaps{};
    for (int i = 0; i < Membrum::kNumPads; ++i)
        snaps[static_cast<std::size_t>(i)] = Membrum::State::toPadSnapshot(pads[static_cast<std::size_t>(i)]);

    int distinct = 0;
    std::ostringstream shared;
    for (int a = 0; a < Membrum::kNumPads; ++a)
    {
        bool seen = false;
        for (int b = 0; b < a; ++b)
        {
            if (sameVoice(snaps[static_cast<std::size_t>(a)], snaps[static_cast<std::size_t>(b)]))
            {
                seen = true;
                shared << " " << 36 + b << "/" << 36 + a;
                break;
            }
        }
        if (!seen)
            ++distinct;
    }
    INFO("distinct configs " << distinct << "; notes sharing a voice with an earlier note:" << shared.str());
    CHECK(distinct == Membrum::kNumPads);
}

// MB-062: the open hat (46) rings longer and louder than the closed hat (42),
// the pedal hat (44) is its own sound, and the ride (51) is not the crash (49).
// Noise-excited pads vary from hit to hit, so each pad is the mean of 8 hits.
// The hats are rendered for 4 s so the open hat's decay is not cut by the
// window; the RMS is read over the first 2 s.
TEST_CASE("DefaultKit render: open hat rings longer than closed, ride differs from crash",
          "[default_kit][kit_sameness]")
{
    constexpr int kHits = 8;
    const auto closed = readDefaultPad(42, 4.0, kHits);
    const auto pedal = readDefaultPad(44, 4.0, kHits);
    const auto open = readDefaultPad(46, 4.0, kHits);
    const auto crash = readDefaultPad(49, 6.0, kHits);
    const auto ride = readDefaultPad(51, 6.0, kHits);
    for (const auto* p : {&closed, &pedal, &open, &crash, &ride})
        REQUIRE_FALSE(p->feat.silent());

    const auto describe = [](int note, const DefaultPadReading& p) {
        std::ostringstream s;
        s << note << ": peak " << p.feat.peakDb << " dBFS, rms500 " << p.feat.rms500Db << " dBFS, rms(2 s) "
          << p.rms2sMeanDb << " dB (spread " << spreadOver(kHits, [&p](std::size_t h) { return p.rms2sDb[h]; })
          << "), decay " << p.feat.decayS << " s (spread "
          << spreadOver(kHits, [&p](std::size_t h) { return p.hits[h].decayS; }) << "), centroid "
          << p.feat.centroidHz << " Hz (spread "
          << spreadOver(kHits, [&p](std::size_t h) { return p.hits[h].centroidHz; }) << ")";
        return s.str();
    };
    const double rmsGain = open.rms2sMeanDb - closed.rms2sMeanDb;
    const double rmsGainSpread =
        spreadOver(kHits, [&](std::size_t h) { return open.rms2sDb[h] - closed.rms2sDb[h]; });
    const double decayFactor = open.feat.decayS / closed.feat.decayS;
    const double decayFactorSpread =
        spreadOver(kHits, [&](std::size_t h) { return open.hits[h].decayS / closed.hits[h].decayS; });
    const double centroidRatio = ratioHiLo(crash.feat.centroidHz, ride.feat.centroidHz);
    const double decayRatio = ratioHiLo(crash.feat.decayS, ride.feat.decayS);
    const double centroidRatioSpread = spreadOver(
        kHits, [&](std::size_t h) { return ratioHiLo(crash.hits[h].centroidHz, ride.hits[h].centroidHz); });
    const double decayRatioSpread =
        spreadOver(kHits, [&](std::size_t h) { return ratioHiLo(crash.hits[h].decayS, ride.hits[h].decayS); });
    std::ostringstream summary;
    summary << describe(42, closed) << "\n" << describe(44, pedal) << "\n" << describe(46, open) << "\n"
            << describe(49, crash) << "\n" << describe(51, ride) << "\n"
            << "46-42 rms(2 s) " << rmsGain << " dB (per-hit spread " << rmsGainSpread << ", bar 6)\n"
            << "46/42 decay " << decayFactor << "x (per-hit spread " << decayFactorSpread << ", bar 3)\n"
            << "42/44: bandDist " << bandDist(closed.feat, pedal.feat) << " dB, centroid ratio "
            << ratioHiLo(closed.feat.centroidHz, pedal.feat.centroidHz) << ", decay ratio "
            << ratioHiLo(closed.feat.decayS, pedal.feat.decayS) << " (per-hit bandDist spread "
            << spreadOver(kHits, [&](std::size_t h) { return bandDist(closed.hits[h], pedal.hits[h]); })
            << ", decay ratio spread "
            << spreadOver(kHits, [&](std::size_t h) { return ratioHiLo(closed.hits[h].decayS, pedal.hits[h].decayS); })
            << ")\n"
            << "49/51: centroid ratio " << centroidRatio << " (per-hit spread " << centroidRatioSpread
            << "), decay ratio " << decayRatio << " (per-hit spread " << decayRatioSpread << "), bar 1.2";
    std::printf("[default_kit] %s\n", summary.str().c_str());
    std::fflush(stdout);
    INFO(summary.str());

    CHECK(rmsGain >= 6.0);
    CHECK(decayFactor >= 3.0);
    CHECK_FALSE(isNearDuplicate(closed.feat, pedal.feat));
    CHECK((centroidRatio >= 1.20 || decayRatio >= 1.20));
}

// MB-062 / MB-086: no two pads of one PadCategory render as near-duplicates.
TEST_CASE("DefaultKit render: no two pads of one PadCategory are near-duplicates",
          "[default_kit][kit_sameness]")
{
    const auto pads = defaultKitPads();
    std::array<Feat, Membrum::kNumPads> feats{};
    std::array<Membrum::PadCategory, Membrum::kNumPads> cats{};
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        const int note = 36 + p;
        const auto i = static_cast<std::size_t>(p);
        cats[i] = Membrum::classifyPad(pads[i]);
        feats[i] = renderDefaultKitPad(note, isLongNote(note) ? 4.0 : 2.0);
        std::printf("[default_kit] note=%2d %-9s peak=%7.2f dBFS rms500=%7.2f dBFS decay=%5.2f s centroid=%7.1f Hz\n",
                    note, categoryName(cats[i]), feats[i].peakDb, feats[i].rms500Db, feats[i].decayS,
                    feats[i].centroidHz);
        REQUIRE_FALSE(feats[i].silent());
    }
    std::fflush(stdout);

    int nearDuplicates = 0;
    std::ostringstream flagged;
    for (int a = 0; a < Membrum::kNumPads; ++a)
    {
        for (int b = a + 1; b < Membrum::kNumPads; ++b)
        {
            const auto ia = static_cast<std::size_t>(a);
            const auto ib = static_cast<std::size_t>(b);
            if (cats[ia] != cats[ib] || !isNearDuplicate(feats[ia], feats[ib]))
                continue;
            ++nearDuplicates;
            flagged << " " << 36 + a << "/" << 36 + b << " " << categoryName(cats[ia]) << " (bandDist "
                    << bandDist(feats[ia], feats[ib]) << " dB, centroid ratio "
                    << ratioHiLo(feats[ia].centroidHz, feats[ib].centroidHz) << ", decay ratio "
                    << ratioHiLo(feats[ia].decayS, feats[ib].decayS) << ")";
        }
    }
    // The closest same-category pair: its separation is the largest of the
    // three relative margins past the near-duplicate rule's bars.
    double closest = 1e300;
    int closestA = -1;
    int closestB = -1;
    for (int a = 0; a < Membrum::kNumPads; ++a)
    {
        for (int b = a + 1; b < Membrum::kNumPads; ++b)
        {
            const auto ia = static_cast<std::size_t>(a);
            const auto ib = static_cast<std::size_t>(b);
            if (cats[ia] != cats[ib])
                continue;
            const double sep = std::max({bandDist(feats[ia], feats[ib]) / kNearDupBandDistDb - 1.0,
                                         ratioHiLo(feats[ia].centroidHz, feats[ib].centroidHz)
                                                 / kNearDupCentroidRatio - 1.0,
                                         ratioHiLo(feats[ia].decayS, feats[ib].decayS) / kNearDupDecayRatio
                                                 - 1.0});
            if (sep < closest)
            {
                closest = sep;
                closestA = a;
                closestB = b;
            }
        }
    }
    std::printf("[default_kit] closest same-category pair %d/%d: separation %.3f past the near-duplicate bars\n",
                36 + closestA, 36 + closestB, closest);
    std::fflush(stdout);
    INFO("same-category near-duplicate pairs:" << flagged.str());
    CHECK(nearDuplicates == 0);
}

}} // namespace KRATE_UNITY_ID
