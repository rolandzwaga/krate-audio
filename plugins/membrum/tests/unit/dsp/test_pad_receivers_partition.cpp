// ==============================================================================
// Block-rate audit T4.6 (BR-205, BR-082): the coupling receivers' state is keyed
// to absolute time, so a coupled render does not depend on how the host (or
// the processor's slicer) cuts its calls.
//   1. PadReceiverBank: the snare-wire noise is drawn only on audible wire
//      samples, so a call that carries zero drive before a voice's onset (the
//      source's active bit is set for the whole call, as VoicePool does) and a
//      skipped quiet call give the same noise sequence.
//   2. Processor: the coupling idle skip (hold counted in rendered samples,
//      limiter envelope under its cap, delay lines and limiter reset at the
//      skip start) is an exact no-op on the output.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/coupling_matrix.h"
#include "dsp/default_kit.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_category.h"
#include "dsp/pad_config.h"
#include "dsp/pad_receivers.h"
#include "membrum_processor_rig.h"
#include "plugin_ids.h"
#include "processor/coupling_energy_limiter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kPartFs = 44100.0;

// Calls of `block` samples, or (block == 0) a seeded varying sequence 1..4096.
std::vector<int> partitionOf(int block, int total)
{
    std::vector<int> calls;
    std::mt19937 rng(0x7406u);
    std::uniform_int_distribution<int> dist(1, 4096);
    for (int done = 0; done < total;)
    {
        const int n = std::min(block > 0 ? block : dist(rng), total - done);
        calls.push_back(n);
        done += n;
    }
    return calls;
}

struct StereoRender
{
    std::vector<float> L, R;
};

// Largest |a - b| over both channels, and the reference peak.
void nullAgainst(const StereoRender& ref, const StereoRender& x, float& maxDiff, float& refPeak,
                 int& firstOver, float bar)
{
    maxDiff = 0.0f;
    refPeak = 0.0f;
    for (std::size_t i = 0; i < ref.L.size(); ++i)
        refPeak = std::max({refPeak, std::abs(ref.L[i]), std::abs(ref.R[i])});
    firstOver = -1;
    for (std::size_t i = 0; i < ref.L.size(); ++i)
    {
        const float d = std::max(std::abs(ref.L[i] - x.L[i]), std::abs(ref.R[i] - x.R[i]));
        maxDiff = std::max(maxDiff, d);
        if (firstOver < 0 && d > bar * refPeak)
            firstOver = static_cast<int>(i);
    }
}

} // namespace

TEST_CASE("PadReceiverBank wire noise does not depend on the call partition",
          "[membrum][coupling][block-rate]")
{
    constexpr int kMaxBlock = 4096;
    constexpr int kKickPad = 0;
    constexpr int kSnarePad = 2;
    const int on1 = 4410;
    const int burstLen = static_cast<int>(0.2 * kPartFs);
    const int on2 = on1 + burstLen + static_cast<int>(0.3 * kPartFs);
    const int total = on2 + burstLen + static_cast<int>(0.4 * kPartFs);

    // The kick pad's absolute drive: silence, a decaying 60 Hz burst, 0.3 s of
    // silence, a second burst.
    std::vector<float> drive(static_cast<std::size_t>(total), 0.0f);
    for (const int on : {on1, on2})
        for (int s = 0; s < burstLen; ++s)
        {
            const double t = s / kPartFs;
            drive[static_cast<std::size_t>(on + s)] = static_cast<float>(
                0.9 * std::exp(-t / 0.05) * std::sin(2.0 * 3.14159265358979323846 * 60.0 * t));
        }
    const std::vector<float> zeros(static_cast<std::size_t>(total), 0.0f);
    const auto inBurst = [&](int a, int b) {  // [a, b) meets a burst
        return (a < on1 + burstLen && b > on1) || (a < on2 + burstLen && b > on2);
    };

    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);

    // Snare Buzz 1: the kick drives the snare at the matrix's full coefficient.
    float gain[Membrum::kNumPads][Membrum::kNumPads]{};
    gain[kKickPad][kSnarePad] = Membrum::CouplingMatrix::kMaxCoefficient;

    const auto renderWith = [&](const std::vector<int>& calls) {
        Membrum::PadReceiverBank bank;
        bank.prepare(kPartFs, kMaxBlock);
        bank.setGlobalAmount(1.0f);  // Global Coupling 1
        bank.reset();
        bank.configurePad(kSnarePad, Membrum::applyMacroOffsets(pads[kSnarePad]),
                          Membrum::PadCategory::Snare, 1.0f, 1.0f);
        StereoRender out;
        out.L.assign(static_cast<std::size_t>(total), 0.0f);
        out.R.assign(static_cast<std::size_t>(total), 0.0f);
        std::array<const float*, Membrum::kNumPads> src{};
        int pos = 0;
        for (const int n : calls)
        {
            for (int p = 0; p < Membrum::kNumPads; ++p)
                src[static_cast<std::size_t>(p)] = zeros.data() + pos;
            src[kKickPad] = drive.data() + pos;
            // VoicePool sets a source's bit for the whole call (zero drive
            // before the onset).
            const std::uint32_t mask = inBurst(pos, pos + n) ? (1u << kKickPad) : 0u;
            bank.process(src.data(), mask, gain, out.L.data() + pos, out.R.data() + pos, n);
            pos += n;
        }
        return out;
    };

    const StereoRender ref = renderWith(partitionOf(512, total));
    float refPeak = 0.0f;
    for (std::size_t i = 0; i < ref.L.size(); ++i)
        refPeak = std::max(refPeak, std::abs(ref.L[i]));
    REQUIRE(refPeak > 1.0e-3f);  // the receiver answers (wires engaged)

    // The second burst sounds too.
    float peak2 = 0.0f;
    for (int i = on2; i < total; ++i)
        peak2 = std::max(peak2, std::abs(ref.L[static_cast<std::size_t>(i)]));
    REQUIRE(peak2 > 1.0e-3f);

    for (const int block : {1, 64, 4096, 0})
    {
        const StereoRender x = renderWith(partitionOf(block, total));
        float maxDiff = 0.0f;
        float pk = 0.0f;
        int firstOver = -1;
        nullAgainst(ref, x, maxDiff, pk, firstOver, 1.0e-4f);
        INFO("partition " << (block > 0 ? std::to_string(block) : std::string("varying"))
             << " vs 512: max |diff| " << maxDiff << " (" << 20.0 * std::log10(std::max(1e-30f, maxDiff / pk))
             << " dB re peak " << pk << "), first over bar at sample " << firstOver);
        CHECK(maxDiff <= 1.0e-4f * pk);
    }
}

TEST_CASE("Membrum coupling idle skip leaves the output unchanged",
          "[membrum][coupling][block-rate]")
{
    using namespace Membrum::TestRig;
    namespace M = Membrum;

    // A coupled hit: the kick, both snares and the toms at velocity 1, with
    // Global Coupling, Snare Buzz and Tom Resonance at 100 %. The default
    // kit's coupling return peaks near -30 dBFS here (more pads only steal
    // voices), under the limiter's -20 dBFS cap: the case guards the idle
    // skip and the wire noise across it; the limiter reset at the skip start
    // is exact by construction (envelope under the cap, see processor.cpp).
    const std::array<int, 8> chord{36, 38, 40, 41, 43, 45, 47, 48};
    const int hit1 = 2048;

    struct Result
    {
        StereoRender out;
        float envMax = 0.0f;
        float returnPeak = 0.0f;
        int idleAt = -1;  // first call end with no voice and no receiver ringing
    };
    const auto renderAt = [&](const std::vector<int>& calls, int hit2, int total) {
        ProcessorRig rig(kPartFs, *std::max_element(calls.begin(), calls.end()));
        Result res;
        res.out.L.assign(static_cast<std::size_t>(total), 0.0f);
        res.out.R.assign(static_cast<std::size_t>(total), 0.0f);
        int pos = 0;
        bool first = true;
        for (const int n : calls)
        {
            rig.events.clear();
            rig.params.clear();
            if (first)
            {
                rig.params.addChange(M::kGlobalCouplingId, 1.0);
                rig.params.addChange(M::kSnareBuzzId, 1.0);
                rig.params.addChange(M::kTomResonanceId, 1.0);
                first = false;
            }
            for (const int at : {hit1, hit2})
                if (at >= pos && at < pos + n)
                    for (const int pitch : chord)
                        rig.events.addNoteOn(static_cast<Steinberg::int16>(pitch), 1.0f, at - pos);
            std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
            rig.buses.clear(n);
            rig.data.numSamples = n;
            rig.proc->process(rig.data);
            for (int s = 0; s < n; ++s)
            {
                res.out.L[static_cast<std::size_t>(pos + s)] = rig.mainL()[s];
                res.out.R[static_cast<std::size_t>(pos + s)] = rig.mainR()[s];
            }
            res.envMax = std::max(res.envMax, rig.proc->energyEnvelopeForTest());
            pos += n;
            if (res.idleAt < 0 && pos > hit1 && !rig.proc->voicePoolForTest().isAnyVoiceActive()
                && !rig.proc->receiversForTest().isRinging())
                res.idleAt = pos;
        }
        res.returnPeak = rig.proc->couplingReturnPeakForTest();
        return res;
    };

    // Pre-pass at 512 (no second hit): when do voices and receivers go idle?
    const int probeLen = hit1 + static_cast<int>(20.0 * kPartFs);
    const Result probe = renderAt(partitionOf(512, probeLen), -1, probeLen);
    REQUIRE(probe.idleAt > 0);
    REQUIRE(probe.returnPeak > 0.0f);  // the coupling return sounds
    INFO("coupling return peak " << probe.returnPeak << ", limiter envelope max " << probe.envMax
         << " (cap " << M::CouplingEnergyLimiter::kThreshold << ")");

    // The second hit 0.15 s after the 512 render went idle: past the idle hold
    // (0.102 s) where the skip begins on a 512 grid, while larger calls cross
    // the hold inside a call.
    const int hit2 = probe.idleAt + static_cast<int>(0.15 * kPartFs);
    const int total = hit2 + static_cast<int>(1.0 * kPartFs);
    const Result ref = renderAt(partitionOf(512, total), hit2, total);

    for (const int block : {8192, 4096, 1021})
    {
        const Result x = renderAt(partitionOf(block, total), hit2, total);
        float maxDiff = 0.0f;
        float pk = 0.0f;
        int firstOver = -1;
        nullAgainst(ref.out, x.out, maxDiff, pk, firstOver, 1.0e-4f);
        INFO("block " << block << " vs 512: max |diff| " << maxDiff << " ("
             << 20.0 * std::log10(std::max(1e-30f, maxDiff / pk)) << " dB re peak " << pk
             << "), first over bar at sample " << firstOver << ", hit2 at " << hit2);
        CHECK(maxDiff <= 1.0e-4f * pk);
    }
}

}} // namespace KRATE_UNITY_ID
