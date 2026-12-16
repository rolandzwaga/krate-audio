// ==============================================================================
// One drum voice renders the same however the host cuts its blocks
// (block-rate audit T4.9, BR-207)
// ==============================================================================
// The factory-kit block-null rows of BR-207 (residuals of -50 to -73 dB at
// 32-sample and varying blocks, starting near note-ons and note-offs) were not
// localised by the plugin probe. These cases render ONE pad of a factory kit
// through a one-voice VoicePool (the kit's pad configs as the processor loads
// them), note-on at sample 0 and note-off 70 ms later as in the probe's preset
// scenario, in 512-sample calls and in 32-sample and varying calls, split at
// the note-off as the processor splits a host block at an event. Bar:
// max |a - b| <= 1e-4 x peak(512).
//
// Bisection (the hidden case at the end, plus a temporary build switch): every
// failing pad of Modular West Coast, Chaos Engine and Experimental FX Kit plays
// the Feedback exciter, so it renders on DrumVoice::processBlockSlow. Click,
// noise, tone shaper, shell and Unnatural Zone off did not null them (the flat
// tone shaper made them louder), nor did snapping the banks' coefficients after
// every smoothing pass; skipping the slow path's once-per-call
// flushSilentModes() nulled every one (-400 dB, -127 dB with the shell's flush
// still per call). The flush zeroes modes under the silence threshold at the
// end of each host call, and the Feedback exciter's loop through the body
// grows that difference to -50 dB re peak.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"
#include "dsp/pad_config.h"
#include "voice_pool/voice_pool.h"
#include "test_helpers/dsp_partition_check.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace TS = Krate::TestSupport;
namespace PC = Krate::TestSupport::partition_check_detail;

constexpr double kSr = 44100.0;
constexpr int kMaxBlock = 8192;
constexpr std::size_t kNoteOffAt = 3087;   // 70 ms at 44.1 kHz, the preset scenario's hold
constexpr std::size_t kLength = 88200;     // 2 s

using Pads = std::array<Membrum::PadConfig, Membrum::kNumPads>;

/// The pad configs of factory kit `kitIndex` (TestRig::kFactoryKits) as the
/// processor installs them on a kit load.
Pads kitPads(int kitIndex)
{
    const auto kit = Membrum::TestRig::loadFactoryKit(kitIndex);
    REQUIRE(kit.ok);
    Membrum::TestRig::ProcessorRig rig(kSr, 512, 1);
    Membrum::TestRig::loadKitInto(rig, kit);
    return rig.proc->voicePoolForTest().padConfigsArray();
}

/// The preset scenario's velocity of pad `pad` (block_rate_test.cpp).
float velocityOf(int pad)
{
    return 0.55f + 0.15f * static_cast<float>(pad % 4);
}

using PoolPtr = std::unique_ptr<Membrum::VoicePool>;

/// A fresh one-voice pool holding `pads`, pad `pad` struck at sample 0.
auto factoryFor(const Pads& pads, int pad)
{
    return [&pads, pad]() {
        auto pool = std::make_unique<Membrum::VoicePool>();
        pool->prepare(kSr, kMaxBlock);
        pool->padConfigsArray() = pads;
        pool->noteOn(static_cast<std::uint8_t>(Membrum::kFirstDrumNote + pad), velocityOf(pad));
        return pool;
    };
}

/// Renders [offset, offset + n) as L + R, the note-off at kNoteOffAt cutting
/// the call there (the processor cuts a host block at each event).
struct PoolRender
{
    std::uint8_t note = 0;
    std::vector<float> l = std::vector<float>(static_cast<std::size_t>(kMaxBlock), 0.0f);
    std::vector<float> r = std::vector<float>(static_cast<std::size_t>(kMaxBlock), 0.0f);

    void operator()(PoolPtr& pool, std::span<const float> /*input*/, std::span<float> out, std::size_t offset,
                    std::size_t n)
    {
        std::size_t s = offset;
        const std::size_t end = offset + n;
        while (s < end)
        {
            if (s == kNoteOffAt)
                pool->noteOff(note);
            std::size_t segEnd = end;
            if (s < kNoteOffAt && kNoteOffAt < end)
                segEnd = kNoteOffAt;
            const int len = static_cast<int>(segEnd - s);
            pool->processBlock(l.data(), r.data(), len, static_cast<int>(s - offset));
            for (int i = 0; i < len; ++i)
                out[s + static_cast<std::size_t>(i)] = l[static_cast<std::size_t>(i)] + r[static_cast<std::size_t>(i)];
            s = segEnd;
        }
    }
};

/// The probe's 32-sample plan and its varying plan, each against 512.
std::vector<TS::PartitionCheckResult> measurePad(const Pads& pads, int pad)
{
    const std::vector<float> silence(kLength, 0.0f);
    const std::span<const float> input(silence);
    auto factory = factoryFor(pads, pad);
    PoolRender render;
    render.note = static_cast<std::uint8_t>(Membrum::kFirstDrumNote + pad);

    const auto reference = PC::renderReference(factory, render, input);
    std::vector<TS::PartitionPlan> plans;
    plans.push_back({"32", {32}});
    for (const auto& p : TS::standardPartitions())
    {
        if (p.name == "varying")
            plans.push_back(p);
    }
    REQUIRE(plans.size() == 2);
    std::vector<TS::PartitionCheckResult> results;
    for (const auto& plan : plans)
    {
        auto pool = factory();
        const auto actual = PC::renderInCalls(pool, render, input, plan.sizes);
        results.push_back(PC::compare(plan.name, reference, actual, 1e-4));
    }
    return results;
}

void requirePadInvariant(int kitIndex, int pad)
{
    const Pads pads = kitPads(kitIndex);
    INFO("kit " << Membrum::TestRig::kFactoryKits[static_cast<std::size_t>(kitIndex)].name << " pad " << pad);
    PC::requireAllWithin(measurePad(pads, pad));
}

// ---- Bisection switches (the hidden diagnostic below) ----
enum class Switch
{
    None,
    ClickOff,
    NoiseOff,
    ToneShaperFlat,
    ShellOff,
    UnnaturalOff,
    AllOff,
};

const char* switchName(Switch s)
{
    switch (s)
    {
    case Switch::None: return "none";
    case Switch::ClickOff: return "click mix 0";
    case Switch::NoiseOff: return "noise mix 0";
    case Switch::ToneShaperFlat: return "tone shaper flat";
    case Switch::ShellOff: return "shell coupling 0";
    case Switch::UnnaturalOff: return "unnatural zone 0";
    case Switch::AllOff: return "all of them";
    }
    return "?";
}

void applySwitch(Membrum::PadConfig& c, Switch s)
{
    const bool all = s == Switch::AllOff;
    if (all || s == Switch::ClickOff)
        c.clickLayerMix = 0.0f;
    if (all || s == Switch::NoiseOff)
        c.noiseLayerMix = 0.0f;
    if (all || s == Switch::ToneShaperFlat)
    {
        c.tsDriveAmount = 0.0f;
        c.tsFoldAmount = 0.0f;
        c.tsFilterCutoff = 1.0f;
        c.tsFilterResonance = 0.0f;
        c.tsFilterEnvAmount = 0.5f;
    }
    if (all || s == Switch::ShellOff)
        c.couplingStrength = 0.0f;
    if (all || s == Switch::UnnaturalOff)
    {
        c.modeInjectAmount = 0.0f;
        c.nonlinearCoupling = 0.0f;
    }
}

}  // namespace

// One failing pad per kit (the cause, the slow path's per-call flush, is shared);
// kit indices are TestRig::kFactoryKits'. Rock Big Room has no failing pad.
TEST_CASE("DrumVoice renders the same at every call partition: Modular West Coast pad 18",
          "[voice][block-size][membrum]")
{
    requirePadInvariant(8, 18);
}

TEST_CASE("DrumVoice renders the same at every call partition: Chaos Engine pad 12",
          "[voice][block-size][membrum]")
{
    requirePadInvariant(15, 12);
}

TEST_CASE("DrumVoice renders the same at every call partition: Experimental FX Kit pad 15",
          "[voice][block-size][membrum]")
{
    requirePadInvariant(17, 15);
}

// ------------------------------------------------------------------------------
// Hidden diagnostic: every pad of the four BR-207 kits, then each failing pad
// with one stage switched off at a time.
// ------------------------------------------------------------------------------
TEST_CASE("DrumVoice partition bisection over the BR-207 kits", "[.][diagnose][membrum]")
{
    // TestRig::kFactoryKits: Rock Big Room, Modular West Coast, Chaos Engine, Experimental FX Kit.
    for (const int kitIndex : {3, 8, 15, 17})
    {
        const Pads base = kitPads(kitIndex);
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        {
            const auto r0 = measurePad(base, pad);
            const bool fails = r0[0].firstOver >= 0 || r0[1].firstOver >= 0;
            std::printf("kit %-20s pad %2d  32: %8.2f dB (first over %td)  varying: %8.2f dB (first over %td)%s\n",
                        Membrum::TestRig::kFactoryKits[static_cast<std::size_t>(kitIndex)].name, pad,
                        r0[0].residualDbRePeak, r0[0].firstOver, r0[1].residualDbRePeak, r0[1].firstOver,
                        fails ? "  FAIL" : "");
            if (!fails)
                continue;
            for (const Switch s : {Switch::ClickOff, Switch::NoiseOff, Switch::ToneShaperFlat, Switch::ShellOff,
                                   Switch::UnnaturalOff, Switch::AllOff})
            {
                Pads p = base;
                applySwitch(p[static_cast<std::size_t>(pad)], s);
                const auto r = measurePad(p, pad);
                std::printf("      %-18s 32: %8.2f dB (first over %td)  varying: %8.2f dB (first over %td)\n",
                            switchName(s), r[0].residualDbRePeak, r[0].firstOver, r[1].residualDbRePeak,
                            r[1].firstOver);
            }
            std::fflush(stdout);
        }
    }
}

}} // namespace KRATE_UNITY_ID
