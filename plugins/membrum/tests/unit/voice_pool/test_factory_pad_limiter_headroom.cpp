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

using namespace Membrum;

namespace {

constexpr double kSampleRate = 48000.0;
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
std::vector<PadReading> measureKit(int kitIndex)
{
    const TestRig::FactoryKit factory = TestRig::loadFactoryKit(kitIndex);
    REQUIRE(factory.ok);

    auto pool = std::make_unique<VoicePool>();
    installKit(*pool, factory.snap);
    pool->prepare(kSampleRate, kBlock);

    const int hitSamples = static_cast<int>(kHitSeconds * kSampleRate);
    const int clearSamples = static_cast<int>(kClearSeconds * kSampleRate);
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
                l.data(), r.data(), l.size(), kSampleRate);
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

void checkKits(int firstKit, int lastKit)
{
    for (int kitIndex = firstKit; kitIndex <= lastKit; ++kitIndex)
    {
        const std::string kitName = TestRig::kFactoryKits[static_cast<std::size_t>(kitIndex)].name;
        for (const PadReading& p : measureKit(kitIndex))
        {
            std::printf("T429 | %s | note %d | worst %.2f dBTP | range %.2f dB\n", kitName.c_str(),
                        p.note, static_cast<double>(p.worstDb),
                        static_cast<double>(p.worstDb - p.bestDb));
            INFO(kitName << " note " << p.note << ": worst of " << kHits << " hits at velocity 127 "
                         << p.worstDb << " dBTP (range " << p.worstDb - p.bestDb
                         << " dB), limiter ceiling " << kLimiterThresholdDb << " dBTP");
            // Exposed until the follow-up task "Membrum: re-trim Drone and Sustain
            // 61 / 63 and Ghost Bones 43 under -1 dBTP at 44.1 and 48 kHz, through
            // the generator" lands (user ruling f:/tmp/block-rate-fix/rulings/
            // run10-T5.67-r1.md, option A): T5.67 gives the 48 kHz string the
            // 44.1 kHz burst, and these three pads already read above -1 dBTP at
            // 44.1 kHz. They are printed, not judged; that task restores the check.
            const bool exposedT567 = (kitName == "Drone and Sustain" && (p.note == 61 || p.note == 63))
                                     || (kitName == "Ghost Bones" && p.note == 43);
            if (!exposedT567)
                CHECK(p.worstDb < kLimiterThresholdDb);
        }
    }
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
    checkKits(15, 15);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Drone and Sustain",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(16, 16);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Experimental FX Kit",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(17, 17);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Ghost Bones",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(18, 18);
}

TEST_CASE("No Unnatural factory pad reaches the bus limiter on a velocity-127 hit: Glass Bell Garden",
          "[voice_pool][gain_staging][limiter]")
{
    checkKits(19, 19);
}
