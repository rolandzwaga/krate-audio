// ==============================================================================
// Resonant tone-shaper pads stay under the bus limiter (fix plan T3.4, MB-262)
// ==============================================================================
// MB-262: the strike normalisation budgets only the modal bank; the resonant
// tone-shaper filter and modeInject run after it. The audit's limiter probe saw
// Experimental FX Kit 52 and 58 cross the -1 dBTP limiter threshold (0.8913)
// pre-limiter on a first hit. After T1.15 and T2.16, Experimental FX Kit 40
// (FMImpulse / Plate, LP 5.8 kHz, resonance 0.20) still peaked at +0.63 dBFS
// on every full-velocity hit. With phases 2 to 4 committed every cited pad
// stayed under the threshold even before the T3.4 fix (worst hit -3.46 dBFS,
// 909 Drum Machine 38, velocity 127, repeated): the limiter consequence of
// MB-262 is refuted on that code. The fix (rulings (B) 2026-11-25 and (A)
// 2026-11-26: a make-up gain after the tone shaper's SVF removes the peak the
// resonance adds over Butterworth) only lowers these pads, and this case pins
// the limiter consequence. The resonance-only
// acceptance is "Tone-shaper resonance adds no peak above the Butterworth
// response on the strike" (test_tone_shaper.cpp).
// This case renders the cited pads through VoicePool (pad pan applied: the
// pre-limiter, pre-master bus signal) on fresh pools and on repeated hits, and
// requires every hit to stay under the threshold.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"
#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "state/state_codec.h"
#include "voice_pool/strike_norm_table.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 256;
constexpr float kLimiterThreshold = 0.8913f; // -1 dBTP
constexpr int kHits = 10;

// The kit's pad under test, its choke group and the kit's voice settings, as
// Processor::installKit applies them. Only the pad under test sounds, so the
// other pads stay at their defaults: a fresh pool then measures one pad's
// strike gains in prepare() instead of the whole kit's.
void installPad(VoicePool& pool, const State::KitSnapshot& kit, int pad)
{
    State::applyPadSnapshot(kit.pads[static_cast<std::size_t>(pad)], pool.padConfigMut(pad));
    pool.setPadChokeGroup(pad, pool.padConfig(pad).chokeGroup);
    pool.setMaxPolyphony(kit.maxPolyphony);
    pool.setVoiceStealingPolicy(static_cast<VoiceStealingPolicy>(kit.voiceStealingPolicy));
}

// Renders `seconds` and returns the peak over L and R of the first
// `peakSeconds` of it.
float render(VoicePool& pool, float seconds, float peakSeconds)
{
    std::vector<float> l(kBlock);
    std::vector<float> r(kBlock);
    const int total = static_cast<int>(seconds * kSampleRate);
    const int peakSamples = static_cast<int>(peakSeconds * kSampleRate);
    float peak = 0.0f;
    for (int done = 0; done < total; done += kBlock)
    {
        const int n = std::min(kBlock, total - done);
        pool.processBlock(l.data(), r.data(), n);
        for (int i = 0; i < n && done + i < peakSamples; ++i)
        {
            const auto k = static_cast<std::size_t>(i);
            peak = std::max(peak, std::max(std::fabs(l[k]), std::fabs(r[k])));
        }
    }
    return peak;
}

float toDb(float x)
{
    return 20.0f * std::log10(std::max(x, 1.0e-12f));
}

struct PadRef
{
    int kitIndex; // into TestRig::kFactoryKits
    std::uint8_t note;
};

// One cited pad, both velocities, fresh and repeated hits. One TEST_CASE per pad
// (the six below): as one case the six pads held a gate shard for ~131 s
// against a ~50-90 s median.
void checkPadStaysUnderLimiter(const PadRef& ref)
{
    constexpr std::array<float, 2> kVelocities{100.0f / 127.0f, 1.0f};

    {
        const TestRig::FactoryKit factory = TestRig::loadFactoryKit(ref.kitIndex);
        REQUIRE(factory.ok);
        const State::KitSnapshot& kit = factory.snap;
        const std::string_view kitName = factory.name;
        const int pad = ref.note - 36;
        REQUIRE(kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] >= 0.5); // pad enabled

        for (const float velocity : kVelocities)
        {
            float worstFresh = 0.0f;
            float worstRepeated = 0.0f;

            // (a) first hit on a fresh voice: a freshly prepared pool per hit.
            for (int hit = 0; hit < kHits; ++hit)
            {
                auto pool = std::make_unique<VoicePool>();
                installPad(*pool, kit, pad);
                pool->prepare(kSampleRate, kBlock);
                pool->noteOn(ref.note, velocity);
                const float peak = render(*pool, 0.3f, 0.3f);
                worstFresh = std::max(worstFresh, peak);
                INFO(kitName <<" note " << int(ref.note) << " vel " << velocity * 127.0f
                             << " fresh hit " << hit << " peak " << toDb(peak) << " dBFS");
                CHECK(peak < kLimiterThreshold);
            }

            // (b) 10 hits 2 s apart on one pool; the peak of each hit's first 300 ms.
            auto pool = std::make_unique<VoicePool>();
            installPad(*pool, kit, pad);
            pool->prepare(kSampleRate, kBlock);
            for (int hit = 0; hit < kHits; ++hit)
            {
                pool->noteOn(ref.note, velocity);
                const float peak = render(*pool, 2.0f, 0.3f);
                worstRepeated = std::max(worstRepeated, peak);
                INFO(kitName <<" note " << int(ref.note) << " vel " << velocity * 127.0f
                             << " repeated hit " << hit << " peak " << toDb(peak) << " dBFS");
                CHECK(peak < kLimiterThreshold);
            }

            UNSCOPED_INFO(kitName <<" note " << int(ref.note) << " vel " << velocity * 127.0f
                                  << ": worst fresh " << toDb(worstFresh) << " dBFS, worst repeated "
                                  << toDb(worstRepeated) << " dBFS");
        }
    }
    // Carries the per-pad worst peaks above (shown with -s or on a failure).
    SUCCEED("per-pad worst peaks above");
}

} // namespace

// TestRig::kFactoryKits: 17 = Experimental FX Kit, 6 = 909 Drum Machine.
TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "Experimental FX Kit 40",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({17, 40});
}

TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "Experimental FX Kit 52",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({17, 52});
}

TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "Experimental FX Kit 55",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({17, 55});
}

TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "Experimental FX Kit 58",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({17, 58});
}

TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "Experimental FX Kit 62",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({17, 62});
}

TEST_CASE("Resonant tone-shaper pads stay under the bus limiter threshold pre-limiter: "
          "909 Drum Machine 38",
          "[voice_pool][gain_staging]")
{
    checkPadStaysUnderLimiter({6, 38});
}

// Fix plan T3.4, user ruling (A) of 2026-11-26: the resonance make-up after the
// tone shaper's SVF is a per-pad value that VoicePool's StrikeNormTable
// measures with the strike gains (per velocity step for an FMImpulse pad) and
// supplies at note-on. The note a pool plays must carry the make-up the pad's
// own probe measures at the velocity its gain is probed at, and on these
// resonant pads the make-up must be active (below 1). Fourth ruling (Q3): an
// FMImpulse pad's table measures the make-up on a coarse velocity grid and
// interpolates between the grid steps (velocity 127 is a grid step, 100 is not).
TEST_CASE("VoicePool supplies each resonant pad's tone-shaper resonance make-up",
          "[voice_pool][gain_staging]")
{
    constexpr std::array<PadRef, 6> kPads{{
        {17, 40}, {17, 52}, {17, 55}, {17, 58}, {17, 62}, {6, 38},
    }};
    constexpr std::array<float, 2> kVelocities{100.0f / 127.0f, 1.0f};

    auto probe = std::make_unique<DrumVoice>();
    probe->prepare(kSampleRate, StrikeNormTable::kProbeVoiceId);

    for (const auto& ref : kPads)
    {
        const TestRig::FactoryKit factory = TestRig::loadFactoryKit(ref.kitIndex);
        REQUIRE(factory.ok);
        const State::KitSnapshot& kit = factory.snap;
        const int pad = ref.note - 36;

        auto pool = std::make_unique<VoicePool>();
        installPad(*pool, kit, pad);
        pool->prepare(kSampleRate, kBlock);
        const PadConfig stored = pool->padConfig(pad);

        for (const float velocity : kVelocities)
        {
            float expected = StrikeNormTable::measure(*probe, stored, 1.0f).resonance;
            if (DrumVoice::strikeNormFollowsVelocity(stored.exciterType))
            {
                const int k = DrumVoice::strikeNormVelocityStep(velocity);
                constexpr int kSpacing = StrikeNormTable::kResonanceGridSpacing;
                const int lo = 1 + ((k - 1) / kSpacing) * kSpacing;
                const auto at = [&](int step) {
                    return StrikeNormTable::measure(*probe, stored, static_cast<float>(step) / 127.0f)
                        .resonance;
                };
                expected = (lo == k) ? at(k)
                                     : StrikeNormTable::resonanceBetweenGridSteps(
                                           at(lo), at(lo + kSpacing), k);
            }

            pool->noteOn(ref.note, velocity);
            int slot = -1;
            for (int s = 0; s < kMaxVoices && slot < 0; ++s)
            {
                const auto& m = pool->voiceMeta(s);
                if (m.state == VoiceSlotState::Active && m.originatingNote == ref.note)
                    slot = s;
            }
            REQUIRE(slot >= 0);
            const float played = pool->mainVoiceRef(slot).lastStrikeNormGains().resonance;
            (void)render(*pool, 2.0f, 0.0f);

            INFO(factory.name << " note " << int(ref.note) << " vel " << velocity * 127.0f
                              << ": make-up played " << toDb(played) << " dB, probe "
                              << toDb(expected) << " dB");
            CHECK(expected < 1.0f);
            CHECK(std::abs(played - expected) <= 1.0e-6f * expected);
        }
    }
}

// Fix plan T4.40 (follow-up of MB-262, T3.4's fifth ruling, option (b)): the
// resonance make-up must hold for the hits a VoicePool plays, each with its
// own noise seed and its own Mode Inject phases, not only for the one probe
// strike it was measured on. Measured on the power mean of the strike peak
// over the pad's hits 0..kMeanHits-1 (hit replay,
// VoicePool::setPadHitCountForTest; 0.5 s apart, the peak of each hit's first
// 300 ms) against the same hits on a pool whose pad plays at resonance 0,
// within 0.5 dB. The plan's 8-hit mean moves 0.3-0.7 dB between disjoint hit
// sets against the 0.5 dB bar, so the MARGIN rule took 32 hits (0.1-0.4 dB
// between disjoint sets; 0.8 dB on 909 Drum Machine 38). Fix plan T8.7 (user
// ruling 2026-11-28, Q1 (A3)): 256 hits, against the make-up's 32 probe
// draws for a pad probed at one velocity (DrumVoice::resonanceProbeCount);
// 32 hits read 909 Drum Machine 38 at -0.78 dB by sampling chance alone. One
// case per pad, so each shard stays short. As in "Tone-shaper resonance adds
// no peak above the Butterworth response on the strike" (T3.4's second
// ruling, Q-b), the bar applies at the velocity the strike gain is probed at:
// 1.0, or the note's own velocity for an FMImpulse pad; 909 Drum Machine 38
// (NoiseBurst) at velocity 100 is recorded, not gated. Before T4.40 the
// make-up came from one probe strike and these means read -1.25 to +0.49 dB
// on the Experimental FX pads and +2.4 / +2.7 dB on 909 Drum Machine 38.
namespace {

void checkResonanceMakeupOnPoolHits(const PadRef& ref)
{
    constexpr std::array<float, 2> kVelocities{100.0f / 127.0f, 1.0f};
    constexpr int kMeanHits = 256;

    {
        const TestRig::FactoryKit factory = TestRig::loadFactoryKit(ref.kitIndex);
        REQUIRE(factory.ok);
        const State::KitSnapshot& kit = factory.snap;
        const int pad = ref.note - 36;

        for (const float velocity : kVelocities)
        {
            auto asIs = std::make_unique<VoicePool>();
            auto res0 = std::make_unique<VoicePool>();
            installPad(*asIs, kit, pad);
            installPad(*res0, kit, pad);
            REQUIRE(asIs->padConfig(pad).tsFilterResonance > 0.0f);
            res0->padConfigMut(pad).tsFilterResonance = 0.0f;
            asIs->prepare(kSampleRate, kBlock);
            res0->prepare(kSampleRate, kBlock);

            // The four disjoint quarters of the hits are kept apart as well:
            // their dRes spread is printed with the reading.
            constexpr int kQuarters = 4;
            std::array<double, kQuarters> quarterAsIs{};
            std::array<double, kQuarters> quarterRes0{};
            for (int hit = 0; hit < kMeanHits; ++hit)
            {
                asIs->setPadHitCountForTest(pad, static_cast<std::uint32_t>(hit));
                res0->setPadHitCountForTest(pad, static_cast<std::uint32_t>(hit));
                asIs->noteOn(ref.note, velocity);
                res0->noteOn(ref.note, velocity);
                const double a = render(*asIs, 0.5f, 0.3f);
                const double b = render(*res0, 0.5f, 0.3f);
                const auto q = static_cast<std::size_t>(hit / (kMeanHits / kQuarters));
                quarterAsIs[q] += a * a;
                quarterRes0[q] += b * b;
            }
            double powerAsIs = 0.0;
            double powerRes0 = 0.0;
            double quarterLo = 1.0e9;
            double quarterHi = -1.0e9;
            for (std::size_t q = 0; q < kQuarters; ++q)
            {
                REQUIRE(quarterRes0[q] > 0.0);
                const double d = 10.0 * std::log10(quarterAsIs[q] / quarterRes0[q]);
                quarterLo = std::min(quarterLo, d);
                quarterHi = std::max(quarterHi, d);
                powerAsIs += quarterAsIs[q];
                powerRes0 += quarterRes0[q];
            }
            const double dRes = 10.0 * std::log10(powerAsIs / powerRes0);
            INFO(factory.name << " note " << int(ref.note) << " vel " << velocity * 127.0f
                              << ": " << kMeanHits << "-hit power-mean dRes " << dRes
                              << " dB (its four " << kMeanHits / kQuarters << "-hit quarters "
                              << quarterLo << " .. " << quarterHi << " dB)");
            const bool probedAtThisVelocity = velocity >= 1.0f
                || asIs->padConfig(pad).exciterType == ExciterType::FMImpulse;
            if (probedAtThisVelocity)
                CHECK(std::abs(dRes) <= 0.5);
            else
                SUCCEED("recorded, not gated");
            UNSCOPED_INFO(factory.name << " note " << int(ref.note) << " vel " << velocity * 127.0f
                                       << ": dRes " << dRes << " dB, quarters " << quarterLo << " .. "
                                       << quarterHi << " dB");
        }
    }
    // Carries the readings above (shown with -s or on a failure).
    SUCCEED("dRes readings above");
}

} // namespace

// TestRig::kFactoryKits: 17 = Experimental FX Kit, 6 = 909 Drum Machine.
TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "Experimental FX Kit 40",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({17, 40});
}

TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "Experimental FX Kit 52",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({17, 52});
}

TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "Experimental FX Kit 55",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({17, 55});
}

TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "Experimental FX Kit 58",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({17, 58});
}

TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "Experimental FX Kit 62",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({17, 62});
}

TEST_CASE("Resonant pads: the resonance make-up holds on the power mean of the hits a pool plays: "
          "909 Drum Machine 38",
          "[voice_pool][gain_staging]")
{
    checkResonanceMakeupOnPoolHits({6, 38});
}

}} // namespace KRATE_UNITY_ID
