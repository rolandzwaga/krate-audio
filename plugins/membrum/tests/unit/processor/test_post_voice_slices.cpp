// ==============================================================================
// Membrum: the post-voice stage per slice, the voice grid on a ControlClock
// (block-rate fix plan T3.13, step 2 of design section 4)
// ==============================================================================
// - The post-voice stage (aux delay, coupling, NaN rail, bus limiter, master
//   gain ramp, kit-fade and limiter-reset countdowns) renders slice by slice
//   inside Processor::render, so step 3's cuts never separate the voices of a
//   slice from their bus processing. Its buffers hold one slice of the
//   constant kVoicePoolMaxBlock, never the host's declared maximum (BR-135).
// - The voice control grid is a Krate::DSP::ControlClock in voice time with
//   today's interval (32 samples at 48 kHz in time, ruling R12 (a); BR-145).
// - THREADING: a kit load published between two calls is consumed before the
//   slicer runs; its fade counters are consumed per slice on the audio thread.
// ==============================================================================

#include "membrum_processor_rig.h"

#include "dsp/drum_voice.h"
#include "plugin_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;
using namespace Membrum::TestRig;

namespace {

constexpr double kRate = 44100.0;
constexpr int kBlock = 512;

struct Stereo
{
    std::vector<float> L, R;
};

/// One process() call of n samples on the rig's main bus (n <= rig.blockSize); appends the output to `out`.
void pvRunCall(ProcessorRig& rig, int n, Stereo& out)
{
    std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
    rig.buses.clear(n);
    rig.data.numSamples = n;
    REQUIRE(rig.proc->process(rig.data) == Steinberg::kResultOk);
    out.L.insert(out.L.end(), rig.mainL(), rig.mainL() + n);
    out.R.insert(out.R.end(), rig.mainR(), rig.mainR() + n);
    rig.events.clear();
    rig.params.clear();
}

double pvPeak(const Stereo& s)
{
    double p = 0.0;
    for (std::size_t i = 0; i < s.L.size(); ++i)
        p = std::max({p, std::abs(static_cast<double>(s.L[i])), std::abs(static_cast<double>(s.R[i]))});
    return p;
}

double pvMaxDiff(const Stereo& a, const Stereo& b)
{
    REQUIRE(a.L.size() == b.L.size());
    double d = 0.0;
    for (std::size_t i = 0; i < a.L.size(); ++i)
    {
        d = std::max(d, std::abs(static_cast<double>(a.L[i]) - static_cast<double>(b.L[i])));
        d = std::max(d, std::abs(static_cast<double>(a.R[i]) - static_cast<double>(b.R[i])));
    }
    return d;
}

int pvNonFinite(const Stereo& s)
{
    int n = 0;
    for (std::size_t i = 0; i < s.L.size(); ++i)
    {
        if (!Krate::DSP::detail::isFinite(s.L[i]))
            ++n;
        if (!Krate::DSP::detail::isFinite(s.R[i]))
            ++n;
    }
    return n;
}

/// The first factory kit whose Global Coupling and Snare Buzz are both on (index from `from`).
FactoryKit pvCouplingKit(int from = 0)
{
    FactoryKit kit;
    for (int i = from; i < static_cast<int>(kFactoryKits.size()); ++i)
    {
        kit = loadFactoryKit(i);
        if (kit.ok && kit.snap.globalCoupling > 0.0 && kit.snap.snareBuzz > 0.0)
            return kit;
    }
    return FactoryKit{};
}

/// setState(kit) on a running processor (the host's message thread, here the test thread).
void pvSetState(ProcessorRig& rig, const FactoryKit& k)
{
    using namespace Steinberg;
    MemoryStream ms;
    int32 w = 0;
    ms.write(const_cast<std::uint8_t*>(k.comp.data()), static_cast<int32>(k.comp.size()), &w);
    ms.seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(rig.proc->setState(&ms) == kResultOk);
}

/// The pad config pad `pad` of `k` installs.
PadConfig pvPadOf(const FactoryKit& k, int pad)
{
    PadConfig cfg{};
    State::applyPadSnapshot(k.snap.pads[static_cast<std::size_t>(pad)], cfg);
    return cfg;
}

bool pvSamePad(const PadConfig& a, const PadConfig& b)
{
    return a.exciterType == b.exciterType && a.bodyModel == b.bodyModel && a.material == b.material
        && a.size == b.size && a.decay == b.decay && a.level == b.level;
}

} // namespace

// Step 1 test 2: the post-voice stage follows the slices. A render with a declared maximum of 8192 nulls against
// the same 512-sample calls with a declared maximum of 512 (no buffer is sized from the host's maximum), and the bus
// limiter runs once per slice: three slices for a block with two note events.
TEST_CASE("Membrum_PostVoiceStageFollowsTheSlices", "[membrum][block-rate][post-voice]")
{
    const FactoryKit kit = pvCouplingKit();
    REQUIRE(kit.ok);
    INFO(kit.name << ": Global Coupling " << kit.snap.globalCoupling << ", Snare Buzz " << kit.snap.snareBuzz);

    constexpr int kHitCalls = 12;
    constexpr int kCalls = 40;
    const auto renderPattern = [&kit](int declaredMax) {
        ProcessorRig rig(kRate, declaredMax);
        loadKitInto(rig, kit);
        Stereo out;
        for (int c = 0; c < kCalls; ++c)
        {
            if (c < kHitCalls)
            {
                rig.events.addNoteOn(36, 1.0f, 37);
                rig.events.addNoteOn(38, 0.6f + 0.03f * static_cast<float>(c), 200);
                rig.events.addNoteOn(c % 2 == 0 ? 42 : 45, 0.8f, 401);
            }
            pvRunCall(rig, kBlock, out);
        }
        return out;
    };
    const Stereo small = renderPattern(kBlock);
    const Stereo large = renderPattern(kVoicePoolMaxBlock);
    REQUIRE(pvNonFinite(small) == 0);
    REQUIRE(pvNonFinite(large) == 0);
    const double peak = pvPeak(small);
    INFO("peak " << peak << ", max |declared 8192 - declared 512| " << pvMaxDiff(large, small));
    REQUIRE(peak > 1e-3);
    REQUIRE(pvMaxDiff(large, small) <= 1e-4 * peak);

    // One 512-sample block with notes at 100 and 300: slices [0, 100), [100, 300), [300, 512).
    ProcessorRig rig(kRate, kBlock);
    loadKitInto(rig, kit);
    Stereo warm;
    pvRunCall(rig, kBlock, warm);
    const std::uint32_t before = rig.proc->busLimiterCallsForTest();
    rig.events.addNoteOn(36, 1.0f, 100);
    rig.events.addNoteOn(38, 0.9f, 300);
    Stereo out;
    pvRunCall(rig, kBlock, out);
    INFO("bus limiter calls in the block: " << (rig.proc->busLimiterCallsForTest() - before));
    REQUIRE(rig.proc->busLimiterCallsForTest() - before == 3u);
}

// Step 1 test 3: the voice grid keeps today's interval at every rate (32 samples at 48 kHz in time, R12 (a)), and
// voice time is partition-invariant: one hit rendered in calls of 1, 7, 64 and 513 samples nulls against 512.
TEST_CASE("Membrum_VoiceGridIsUnchangedByTheClock", "[membrum][voice][control-grid]")
{
    struct RateGrid
    {
        double fs;
        int grid;
    };
    constexpr std::array<RateGrid, 4> kRates{{{44100.0, 29}, {48000.0, 32}, {96000.0, 64}, {192000.0, 128}}};

    for (const auto& rg : kRates)
    {
        INFO("sample rate " << rg.fs);
        // A Membrane under tension modulation with a 200 -> 80 Hz pitch sweep: controlStep retunes the bank at
        // every grid point, and the auto-release fires on the grid.
        const auto makeVoice = [&rg] {
            auto v = std::make_unique<DrumVoice>();
            v->prepare(rg.fs, 3u);
            v->setMaterial(0.3f);
            v->setSize(0.5f);
            v->setDecay(0.15f);
            v->setStrikePosition(0.3f);
            v->setLevel(0.8f);
            v->setExciterType(ExciterType::Mallet);
            v->setBodyModel(BodyModelType::Membrane);
            v->setTensionModAmt(0.6f);
            v->setNoiseLayerMix(0.2f);
            v->setClickLayerMix(0.2f);
            v->toneShaper().setPitchEnvStartHz(200.0f);
            v->toneShaper().setPitchEnvEndHz(80.0f);
            v->toneShaper().setPitchEnvTimeMs(120.0f);
            v->noteOn(1.0f);
            return v;
        };
        {
            const auto v = makeVoice();
            REQUIRE(v->controlGridSamples() == rg.grid);
        }

        const auto n = static_cast<int>(0.8 * rg.fs);
        const auto renderIn = [&](int callSize) {
            const auto v = makeVoice();
            std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
            for (int p = 0; p < n; p += callSize)
                v->processBlock(out.data() + p, std::min(callSize, n - p));
            return out;
        };
        const std::vector<float> ref = renderIn(512);
        double peak = 0.0;
        for (float s : ref)
            peak = std::max(peak, std::abs(static_cast<double>(s)));
        REQUIRE(peak > 1e-3);
        for (const int callSize : {1, 7, 64, 513})
        {
            const std::vector<float> got = renderIn(callSize);
            double d = 0.0;
            for (std::size_t i = 0; i < ref.size(); ++i)
                d = std::max(d, std::abs(static_cast<double>(got[i]) - static_cast<double>(ref[i])));
            INFO("calls of " << callSize << ": max |calls - 512| " << d << ", peak " << peak);
            CHECK(d <= 1e-4 * peak);
        }
    }
}

// THREADING (deterministic interleaving): the test thread publishes kit loads between process() calls; the audio
// thread consumes each at the top of the next call, before the slicer, and the fade counters are consumed per slice.
// No NaN, the fade completes and resets the bus limiter once, and a second setState during the fade is applied at
// the next call.
TEST_CASE("Membrum_KitLoadBetweenSlicedCalls", "[membrum][block-rate][post-voice][threading]")
{
    const FactoryKit kitA = pvCouplingKit();
    REQUIRE(kitA.ok);
    // Two other kits whose pad 0 differs from each other's and from kitA's.
    FactoryKit kitB;
    FactoryKit kitC;
    for (int i = 0; i < static_cast<int>(kFactoryKits.size()); ++i)
    {
        FactoryKit k = loadFactoryKit(i);
        if (!k.ok || k.name == kitA.name || pvSamePad(pvPadOf(k, 0), pvPadOf(kitA, 0)))
            continue;
        if (!kitB.ok)
            kitB = k;
        else if (!pvSamePad(pvPadOf(k, 0), pvPadOf(kitB, 0)))
        {
            kitC = k;
            break;
        }
    }
    REQUIRE(kitB.ok);
    REQUIRE(kitC.ok);
    INFO("kits: " << kitA.name << " -> " << kitB.name << " -> " << kitC.name);

    ProcessorRig rig(kRate, kBlock);
    loadKitInto(rig, kitA);
    Stereo out;

    // Call 1: kit A sounds, notes at 100 and 300.
    rig.events.addNoteOn(36, 1.0f, 100);
    rig.events.addNoteOn(38, 1.0f, 300);
    pvRunCall(rig, kBlock, out);
    REQUIRE(rig.proc->voicePoolForTest().isAnyVoiceActive());
    const std::uint32_t resets0 = rig.proc->busLimiterResetsForTest();

    // Message thread: kit B. It waits for the next call.
    pvSetState(rig, kitB);
    REQUIRE(pvSamePad(rig.proc->voicePoolForTest().padConfig(0), pvPadOf(kitA, 0)));

    // Call 2 (128 samples, shorter than the 5 ms fade): kit B is applied at its top and the fade starts.
    pvRunCall(rig, 128, out);
    REQUIRE(pvSamePad(rig.proc->voicePoolForTest().padConfig(0), pvPadOf(kitB, 0)));
    REQUIRE(rig.proc->busLimiterResetsForTest() == resets0);  // still fading

    // Message thread, during the fade: kit C. Applied at the next call, not before.
    pvSetState(rig, kitC);
    REQUIRE(pvSamePad(rig.proc->voicePoolForTest().padConfig(0), pvPadOf(kitB, 0)));

    // Call 3: kit C is applied at its top; its fade ends inside the call with nothing sounding, and the bus limiter
    // is reset once.
    pvRunCall(rig, kBlock, out);
    REQUIRE(pvSamePad(rig.proc->voicePoolForTest().padConfig(0), pvPadOf(kitC, 0)));
    REQUIRE(rig.proc->busLimiterResetsForTest() == resets0 + 1u);

    // Calls 4 and 5: kit C sounds, notes at 100 and 300; no further reset.
    for (int c = 0; c < 2; ++c)
    {
        rig.events.addNoteOn(36, 1.0f, 100);
        rig.events.addNoteOn(38, 1.0f, 300);
        pvRunCall(rig, kBlock, out);
    }
    for (int c = 0; c < 8; ++c)
        pvRunCall(rig, kBlock, out);
    REQUIRE(rig.proc->busLimiterResetsForTest() == resets0 + 1u);
    REQUIRE(pvNonFinite(out) == 0);
    REQUIRE(pvPeak(out) > 1e-3);
}

}} // namespace KRATE_UNITY_ID
