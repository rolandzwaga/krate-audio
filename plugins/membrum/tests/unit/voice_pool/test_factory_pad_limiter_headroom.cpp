// ==============================================================================
// No factory pad reaches the bus limiter on its own (fix plan T4.29, MB-277)
// ==============================================================================
// MB-277: T3.4's limiter probe (velocity 100, voice peak x pan gain) flagged
// World Metal 67 (Mallet / Bell, size 0.02, tone-shaper resonance 0) at
// -1.46 dBFS on a stale first hit and -0.90 dBFS re-probed: one pad alone
// pushed the main bus into the -1 dBTP limiter. A single hit of a factory pad
// must leave the limiter idle: the limiter owns the coincident sum of many
// voices, not one pad's strike.
// Each pad of each factory kit is rendered through a VoicePool holding the
// whole kit (as Processor::installKit applies it; pad pan applied: the
// pre-limiter, pre-master main bus) at velocity 127, hits 0-31 each (hit
// replay: since T2.23 every hit plays its own noise), each hit on a wiped
// voice. The assertion is on the hits' worst 4x-oversampled true peak, the
// basis of the limiter's interpolating detector (user ruling 2026-11-27, Q2:
// the worst of 32 replayed hits; the hit-to-hit range is reported, not gated).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "low_frequency_metrics.h"
#include "membrum_processor_rig.h"
#include "dsp/pad_config.h"
#include "state/state_codec.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kReferenceRate = 44100.0; // the voicing reference (bar B3)
constexpr int kBlock = 256;
constexpr float kLimiterThresholdDb = -1.0f; // the bus limiter's ceiling, dBTP
constexpr int kHits = 32;
constexpr float kHitSeconds = 1.0f;
constexpr float kClearSeconds = 0.05f; // the 5 ms wipe fade plus margin

struct PadReading
{
    int note = 0;
    float worstDb = -200.0f;
    float bestDb = 0.0f;
};

void installKit(VoicePool& pool, const State::KitSnapshot& kit)
{
    pool.setMaxPolyphony(kit.maxPolyphony);
    pool.setVoiceStealingPolicy(static_cast<VoiceStealingPolicy>(kit.voiceStealingPolicy));
    for (int pad = 0; pad < kNumPads; ++pad)
        State::applyPadSnapshot(kit.pads[static_cast<std::size_t>(pad)], pool.padConfigMut(pad));
    for (int pad = 0; pad < kNumPads; ++pad)
        pool.setPadChokeGroup(pad, pool.padConfig(pad).chokeGroup);
}

void renderInto(VoicePool& pool, std::vector<float>& l, std::vector<float>& r, int total)
{
    l.assign(static_cast<std::size_t>(total), 0.0f);
    r.assign(static_cast<std::size_t>(total), 0.0f);
    for (int done = 0; done < total; done += kBlock)
        pool.processBlock(l.data() + done, r.data() + done, std::min(kBlock, total - done));
}

// The true peak of every enabled pad of factory kit `kitIndex`, kHits hits each.
std::vector<PadReading> measureKit(int kitIndex, double sampleRate)
{
    const TestRig::FactoryKit factory = TestRig::loadFactoryKit(kitIndex);
    REQUIRE(factory.ok);

    auto pool = std::make_unique<VoicePool>();
    installKit(*pool, factory.snap);
    pool->prepare(sampleRate, kBlock);

    const int hitSamples = static_cast<int>(kHitSeconds * sampleRate);
    const int clearSamples = static_cast<int>(kClearSeconds * sampleRate);
    std::vector<float> l;
    std::vector<float> r;
    std::vector<PadReading> readings;
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        if (pool->padConfig(pad).enabled < 0.5f)
            continue;
        PadReading reading;
        reading.note = pad + 36;
        for (int hit = 0; hit < kHits; ++hit)
        {
            pool->setPadHitCountForTest(pad, static_cast<std::uint32_t>(hit));
            pool->noteOn(static_cast<std::uint8_t>(reading.note), 1.0f);
            renderInto(*pool, l, r, hitSamples);
            const float tp = Krate::DSP::TestUtils::measureTruePeakDb(
                l.data(), r.data(), l.size(), sampleRate);
            reading.worstDb = std::max(reading.worstDb, tp);
            reading.bestDb = hit == 0 ? tp : std::min(reading.bestDb, tp);
            // Wipe the voice for the next hit (a kit-switch fade, 5 ms).
            pool->fadeOutAllVoicesForKitSwitch();
            renderInto(*pool, l, r, clearSamples);
        }
        readings.push_back(reading);
    }
    return readings;
}

void checkKits(int firstKit, int lastKit, double sampleRate = kSampleRate)
{
    for (int kitIndex = firstKit; kitIndex <= lastKit; ++kitIndex)
    {
        const std::string kitName = TestRig::kFactoryKits[static_cast<std::size_t>(kitIndex)].name;
        for (const PadReading& p : measureKit(kitIndex, sampleRate))
        {
            std::printf("T429 | %s | %.1f kHz | note %d | worst %.2f dBTP | range %.2f dB\n",
                        kitName.c_str(), sampleRate / 1000.0, p.note,
                        static_cast<double>(p.worstDb), static_cast<double>(p.worstDb - p.bestDb));
            INFO(kitName << " at " << sampleRate << " Hz, note " << p.note << ": worst of " << kHits
                         << " hits at velocity 127 " << p.worstDb << " dBTP (range "
                         << p.worstDb - p.bestDb << " dB), limiter ceiling " << kLimiterThresholdDb
                         << " dBTP");
            CHECK(p.worstDb < kLimiterThresholdDb);
        }
    }
}

// The Unnatural kits also run at 44.1 kHz, the voicing reference (block-rate
// fix plan T5.78): their pads were trimmed at 48 kHz.
void checkUnnaturalKit(int kitIndex)
{
    checkKits(kitIndex, kitIndex, kReferenceRate);
    checkKits(kitIndex, kitIndex, kSampleRate);
}

} // namespace

// TestRig::kFactoryKits: 0-4 Acoustic, 5-9 Electronic, 10-14 Percussive,
// 15-19 Unnatural.
TEST_CASE("No Acoustic factory pad reaches the bus limiter on a velocity-127 hit",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(0, 4);
}

TEST_CASE("No Electronic factory pad reaches the bus limiter on a velocity-127 hit",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(5, 9);
}

TEST_CASE("No Percussive factory pad reaches the bus limiter on a velocity-127 hit",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(10, 14);
}

// The Unnatural kits run one case each: as one case they held a gate shard for
// ~115 s against a ~50-90 s median.
TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Chaos Engine",
          "[voice_pool][gain_staging][limiter]")
{
    checkUnnaturalKit(15);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Drone and Sustain",
          "[voice_pool][gain_staging][limiter]")
{
    checkUnnaturalKit(16);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Experimental FX Kit",
          "[voice_pool][gain_staging][limiter]")
{
    checkUnnaturalKit(17);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Ghost Bones",
          "[voice_pool][gain_staging][limiter]")
{
    checkUnnaturalKit(18);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Glass Bell Garden",
          "[voice_pool][gain_staging][limiter]")
{
    checkUnnaturalKit(19);
}

}} // namespace KRATE_UNITY_ID
