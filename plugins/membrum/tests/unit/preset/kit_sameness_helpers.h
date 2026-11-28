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

#include "dsp/sound_slots.h"
#include "state/state_codec.h"

#include <algorithm>
#include <cstddef>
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

// RMS over the 24 log bands of (a - b) in dB (kit-pairs.csv's bandDist).
inline double bandDist(const Feat& a, const Feat& b)
{
    return TestRig::bandDistanceDb(a, b);
}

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

// The field-wise mean of `hits` (bands and levels averaged in dB, as each hit
// reports them). A noise-excited pad varies from hit to hit (per-hit seeding,
// fix plan T2.23), so a mean of several hits is the steadier reading.
inline Feat meanOf(const std::vector<Feat>& hits)
{
    Feat m;
    if (hits.empty())
        return m;
    m.peakDb = 0.0;
    m.rms500Db = 0.0;
    const double n = static_cast<double>(hits.size());
    for (const auto& h : hits)
    {
        m.peakDb += h.peakDb / n;
        m.rms500Db += h.rms500Db / n;
        m.dc += h.dc / n;
        m.nonFinite += h.nonFinite;
        m.decayS += h.decayS / n;
        m.decayOver = m.decayOver || h.decayOver;
        m.centroidHz += h.centroidHz / n;
        for (std::size_t b = 0; b < m.bands.size(); ++b)
            m.bands[b] += h.bands[b] / n;
    }
    return m;
}

// Load the factory kit "<category>/<kitName>" once and hit `note` `hits` times
// in succession at velocity 100/127, each from silence (`seconds` apart, the
// window each hit is analysed over). Returns the mean of the hits (meanOf), or
// a silent Feat when the kit fails to load.
inline Feat renderFactoryPadMean(const std::string& category, const std::string& kitName, int note,
                                 double seconds, int hits)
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
        TestRig::loadKitInto(rig, kit);
        std::vector<Feat> feats;
        for (int h = 0; h < hits; ++h)
        {
            const auto r = TestRig::render(rig, {TestRig::onAt(0, note, kVelocity100)},
                                           static_cast<int>(kSampleRate * seconds));
            feats.push_back(TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite));
        }
        return meanOf(feats);
    }
    return {};
}

// renderFactoryPadMean for several notes of one kit, in one Processor: the kit
// is loaded once and each note's `hits` hits follow in succession, note after
// note. Loading a kit with FMImpulse pads takes seconds (the per-pad make-up
// probes), so one load per note is the costlier read; each hit still starts
// from silence once the previous one has ended (render() runs on until the
// voices are idle). Returns one mean per note, in the order of `notes`, or
// silent Feats when the kit fails to load.
inline std::vector<Feat> renderFactoryPadMeans(const std::string& category, const std::string& kitName,
                                               const std::vector<int>& notes, double seconds, int hits)
{
    std::vector<Feat> out(notes.size());
    for (int i = 0; i < static_cast<int>(TestRig::kFactoryKits.size()); ++i)
    {
        const auto& ref = TestRig::kFactoryKits[static_cast<std::size_t>(i)];
        if (category != ref.category || kitName != ref.name)
            continue;
        const TestRig::FactoryKit kit = TestRig::loadFactoryKit(i);
        if (!kit.ok)
            break;
        TestRig::ProcessorRig rig(kSampleRate);
        TestRig::loadKitInto(rig, kit);
        for (std::size_t n = 0; n < notes.size(); ++n)
        {
            std::vector<Feat> feats;
            for (int h = 0; h < hits; ++h)
            {
                const auto r = TestRig::render(rig, {TestRig::onAt(0, notes[n], kVelocity100)},
                                               static_cast<int>(kSampleRate * seconds));
                feats.push_back(TestRig::analyseHit(r.L, r.R, kSampleRate, false, r.nonFinite));
            }
            out[n] = meanOf(feats);
        }
        break;
    }
    return out;
}

// True when two pads of a kit snapshot play one voice: every field is equal
// except the choke group, the output bus and the pan, which place a voice but
// do not change it (MB-086's generator check, fix plan T5.11).
inline bool sameVoice(const State::PadSnapshot& a, const State::PadSnapshot& b)
{
    if (a.exciterType != b.exciterType || a.bodyModel != b.bodyModel)
        return false;
    for (std::size_t i = 0; i < a.sound.size(); ++i)
    {
        if (i == kSlotChokeGroup || i == kSlotOutputBus || i == kSlotPan)
            continue;
        if (a.sound[i] != b.sound[i])
            return false;
    }
    return a.couplingAmount == b.couplingAmount && a.macros == b.macros;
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
