// ==============================================================================
// Live per-pad edits on a ringing voice (fix plan T5.5, MB-076)
// ==============================================================================
// User ruling 2026-11-25 (a): seven per-pad fields act on a voice that is
// already sounding -- Level (smoothed), Filter Cutoff, Filter Resonance,
// Filter Env Amount, Drive, Fold and Noise Layer Mix. Every other per-pad
// field stays latched at the strike and applies from the pad's next hit.
//
// Every render drives a real Membrum::Processor on the fresh default kit at
// 48 kHz in 256-sample blocks (membrum_processor_rig.h). A pad is hit 8 times,
// 0.8 s apart; each hit resets the field to its start value at the strike,
// and the automated render changes it 200 ms into the hit. The readings are
// per hit, so a margin can be stated against the spread of the 8 hits.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"

#include "audio_features.h"
#include <allocation_detector.h>
#include <artifact_detection.h>

#include <algorithm>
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

constexpr double kRate       = 48000.0;
constexpr int    kBlock      = 256;
constexpr int    kCrash      = 49;    // Crash Cymbal 1 (pad 13)
constexpr int    kFloorTom   = 41;    // Low Floor Tom (pad 5)
constexpr int    kHits       = 8;
constexpr int    kHitSpacing = 38400; // 0.8 s
constexpr int    kChangeAt   = 9600;  // 200 ms into the hit
constexpr float  kVelocity   = 100.0f / 127.0f;

// Analysis windows, relative to the hit.
constexpr int kTailFrom  = 14400;     // 300 ms
constexpr int kTailTo    = 28800;     // 600 ms
constexpr int kClickFrom = 7200;      // 150 ms
constexpr int kClickTo   = 14400;     // 300 ms

[[nodiscard]] Steinberg::Vst::ParamID padId(int note, int offset)
{
    return static_cast<Steinberg::Vst::ParamID>(padParamId(note - kFirstDrumNote, offset));
}

/// Mono (L+R)/2 of 8 hits of `note`. Each hit sets `offset` to `fromNorm` at
/// its strike; with `automate` it steps to `toNorm` 200 ms into the hit.
[[nodiscard]] std::vector<float> renderHits(int note, int offset, double fromNorm, double toNorm,
                                            bool automate)
{
    ProcessorRig rig(kRate, kBlock);
    std::vector<RigEvent> evs;
    for (int k = 0; k < kHits; ++k)
    {
        const int t0 = k * kHitSpacing;
        evs.push_back(paramAt(t0, padId(note, offset), fromNorm));
        evs.push_back(onAt(t0, note, kVelocity));
        if (automate)
            evs.push_back(paramAt(t0 + kChangeAt, padId(note, offset), toNorm));
    }
    const auto r = render(rig, evs, kHits * kHitSpacing, /*earlyStop*/ false);
    REQUIRE(r.nonFinite == 0);
    std::vector<float> mono(r.L.size());
    for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = 0.5f * (r.L[i] + r.R[i]);
    return mono;
}

[[nodiscard]] std::vector<float> slice(const std::vector<float>& x, int hit, int from, int to)
{
    const auto t0 = static_cast<std::ptrdiff_t>(hit) * kHitSpacing;
    return {x.begin() + t0 + from, x.begin() + t0 + to};
}

[[nodiscard]] double rmsOf(const std::vector<float>& x)
{
    double acc = 0.0;
    for (const float v : x)
        acc += static_cast<double>(v) * static_cast<double>(v);
    return std::sqrt(acc / static_cast<double>(std::max<std::size_t>(1, x.size())));
}

[[nodiscard]] int clickCount(const std::vector<float>& x)
{
    Krate::DSP::TestUtils::ClickDetectorConfig cfg;
    cfg.sampleRate         = static_cast<float>(kRate);
    cfg.frameSize          = 512;
    cfg.hopSize            = 256;
    cfg.detectionThreshold = 5.0f;
    Krate::DSP::TestUtils::ClickDetector det(cfg);
    det.prepare();
    return static_cast<int>(det.detect(x.data(), x.size()).size());
}

struct Spread
{
    double lo = 1.0e30;
    double hi = -1.0e30;
    double sum = 0.0;
    void add(double v)
    {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
        sum += v;
    }
    [[nodiscard]] double mean() const { return sum / kHits; }
    [[nodiscard]] double range() const { return hi - lo; }
};

/// 300-600 ms RMS drop (dB) of each of the 8 hits, automated against unchanged.
[[nodiscard]] Spread tailDropDb(const std::vector<float>& base, const std::vector<float>& autom)
{
    Spread drop;
    for (int k = 0; k < kHits; ++k)
    {
        const double rBase = rmsOf(slice(base, k, kTailFrom, kTailTo));
        const double rAuto = rmsOf(slice(autom, k, kTailFrom, kTailTo));
        REQUIRE(rBase > 0.0);
        const double d = 20.0 * std::log10(rBase / std::max(rAuto, 1.0e-12));
        INFO("hit " << k << ": 300-600 ms drop " << d << " dB");
        drop.add(d);
    }
    return drop;
}

/// The main slot sounding `note`, or -1.
[[nodiscard]] int slotOf(VoicePool& pool, int note)
{
    for (int s = 0; s < kMaxVoices; ++s)
    {
        const auto& m = pool.voiceMeta(s);
        if (m.state == VoiceSlotState::Active && m.originatingNote == note
            && pool.mainVoiceRef(s).isActive())
            return s;
    }
    return -1;
}

} // namespace

TEST_CASE("Live per-pad edit: filter cutoff automation darkens a ringing voice", "[voice_pool][automation]")
{
    // The default crash plays its Tone Shaper filter fully open (cutoff 1.0,
    // the Lowpass bypass); 0.2 is a 79.6 Hz lowpass.
    const auto base = renderHits(kCrash, kPadTSFilterCutoff, 1.0, 0.2, false);
    const auto autom = renderHits(kCrash, kPadTSFilterCutoff, 1.0, 0.2, true);

    // The first note before the change is untouched (later hits start with
    // the previous hit's 5 ms steal fade, which differs).
    REQUIRE(slice(autom, 0, 0, kChangeAt - kBlock) == slice(base, 0, 0, kChangeAt - kBlock));

    Spread ratio;
    for (int k = 0; k < kHits; ++k)
    {
        const double cBase = Krate::Test::extractAudioFeatures(slice(base, k, kTailFrom, kTailTo), kRate).centroidHz;
        const double cAuto = Krate::Test::extractAudioFeatures(slice(autom, k, kTailFrom, kTailTo), kRate).centroidHz;
        INFO("hit " << k << ": centroid 300-600 ms " << cBase << " Hz -> " << cAuto << " Hz");
        REQUIRE(cBase > 0.0);
        const double r = cAuto / cBase;
        ratio.add(r);
        // At least 30 % lower in the same note.
        CHECK(r <= 0.70);
    }
    INFO("centroid ratio automated / unchanged: mean " << ratio.mean() << ", range " << ratio.lo << " .. "
                                                       << ratio.hi << " (spread " << ratio.range() << ")");
    CHECK(ratio.hi <= 0.70);
}

TEST_CASE("Live per-pad edit: a Level step on a ringing voice is smoothed and quieter without allocating",
          "[voice_pool][automation]")
{
    // Level 0.8 -> 0.2 is -12.04 dB on the voice. The click check plays the
    // low floor tom: the crash's own transients already trip the detector at
    // 5 sigma in the unchanged render, so it cannot tell a click there.
    for (const int note : {kCrash, kFloorTom})
    {
        const auto base = renderHits(note, kPadLevel, 0.8, 0.2, false);
        const auto autom = renderHits(note, kPadLevel, 0.8, 0.2, true);
        const Spread drop = tailDropDb(base, autom);
        INFO("note " << note << " level drop: mean " << drop.mean() << " dB, range " << drop.lo << " .. "
                     << drop.hi << " (spread " << drop.range() << ")");
        CHECK(drop.lo >= 9.0);

        if (note == kFloorTom)
        {
            int clicks = 0;
            int baseClicks = 0;
            for (int k = 0; k < kHits; ++k)
            {
                baseClicks += clickCount(slice(base, k, kClickFrom, kClickTo));
                clicks += clickCount(slice(autom, k, kClickFrom, kClickTo));
            }
            INFO("clicks 150-300 ms over 8 hits: automated " << clicks << ", unchanged " << baseClicks);
            CHECK(baseClicks == 0);
            CHECK(clicks == 0);
        }
    }

    // No allocation in the process() call that carries the change.
    ProcessorRig rig(kRate, kBlock);
    const int changeBlock = kChangeAt / kBlock;
    std::size_t allocs = 0;
    for (int b = 0; b <= changeBlock + 1; ++b)
    {
        rig.events.clear();
        rig.params.clear();
        if (b == 0)
            rig.events.addNoteOn(static_cast<Steinberg::int16>(kCrash), kVelocity, 0);
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(kBlock);
        rig.data.numSamples = kBlock;
        if (b == changeBlock)
        {
            rig.params.addChange(padId(kCrash, kPadLevel), 0.2);
            ::TestHelpers::AllocationScope scope;
            rig.proc->process(rig.data);
            allocs = scope.getAllocationCount();
        }
        else
        {
            rig.proc->process(rig.data);
        }
    }
    REQUIRE(slotOf(rig.proc->voicePoolForTest(), kCrash) >= 0);
    CHECK(allocs == 0);
}

TEST_CASE("Live per-pad edit: Noise Mix 0 takes the wash out of a ringing crash", "[voice_pool][automation]")
{
    // The crash's noise layer (mix 0.95) is a large part of its tail. Mix 0
    // mid-note removes it from the same note: over the 100 ms after the
    // change (210-310 ms), the automated render minus the unchanged one (the
    // removed wash) is within 10 dB of the unchanged render. Unforwarded, the
    // two renders are identical.
    constexpr int kWashFrom = 10080;  // 210 ms
    constexpr int kWashTo   = 14880;  // 310 ms
    const auto base = renderHits(kCrash, kPadNoiseLayerMix, 0.95, 0.0, false);
    const auto autom = renderHits(kCrash, kPadNoiseLayerMix, 0.95, 0.0, true);
    REQUIRE(slice(autom, 0, 0, kChangeAt - kBlock) == slice(base, 0, 0, kChangeAt - kBlock));

    Spread removed;
    for (int k = 0; k < kHits; ++k)
    {
        const auto b = slice(base, k, kWashFrom, kWashTo);
        const auto a = slice(autom, k, kWashFrom, kWashTo);
        std::vector<float> diff(b.size());
        for (std::size_t i = 0; i < b.size(); ++i)
            diff[i] = a[i] - b[i];
        REQUIRE(rmsOf(b) > 0.0);
        const double db = 20.0 * std::log10(std::max(rmsOf(diff), 1.0e-12) / rmsOf(b));
        INFO("hit " << k << ": removed wash 210-310 ms " << db << " dB re the unchanged render");
        removed.add(db);
        CHECK(db >= -10.0);
    }
    INFO("removed wash: mean " << removed.mean() << " dB, range " << removed.lo << " .. " << removed.hi
                               << " (spread " << removed.range() << ")");
    CHECK(removed.lo >= -10.0);
}

TEST_CASE("Live per-pad edit: the Tone Shaper edits reach only the edited pad's ringing voice",
          "[voice_pool][automation]")
{
    ProcessorRig rig(kRate, kBlock);
    // The crash (pad 13) and the snare (note 38, pad 2) ring together.
    (void)render(rig, {onAt(0, kCrash, kVelocity), onAt(0, 38, kVelocity)}, 4800, false);
    auto& pool = rig.proc->voicePoolForTest();
    const int crash = slotOf(pool, kCrash);
    const int snare = slotOf(pool, 38);
    REQUIRE(crash >= 0);
    REQUIRE(snare >= 0);

    auto& snareTs = pool.mainVoiceRef(snare).toneShaper();
    const float snareCutoff = snareTs.getFilterCutoff();
    const float snareReso   = snareTs.getFilterResonance();
    const float snareEnv    = snareTs.getFilterEnvAmount();
    const float snareDrive  = snareTs.getDriveAmount();
    const float snareFold   = snareTs.getFoldAmount();

    (void)render(rig,
                 {paramAt(0, padId(kCrash, kPadTSFilterCutoff), 0.2),
                  paramAt(0, padId(kCrash, kPadTSFilterResonance), 0.6),
                  paramAt(0, padId(kCrash, kPadTSFilterEnvAmount), 0.9),
                  paramAt(0, padId(kCrash, kPadTSDriveAmount), 0.4),
                  paramAt(0, padId(kCrash, kPadTSFoldAmount), 0.3)},
                 kBlock, false);
    REQUIRE(slotOf(pool, kCrash) == crash);

    auto& crashTs = pool.mainVoiceRef(crash).toneShaper();
    // Expected values typed from the decode in pad_config_apply.h:
    // 20 * 1000^0.2 = 20 * 10^0.6 = 79.6214 Hz; env amount 2 * 0.9 - 1 = 0.8.
    CHECK(std::abs(crashTs.getFilterCutoff() - 79.6214f) < 0.01f);
    CHECK(std::abs(crashTs.getFilterResonance() - 0.6f) < 1.0e-6f);
    CHECK(std::abs(crashTs.getFilterEnvAmount() - 0.8f) < 1.0e-6f);
    CHECK(std::abs(crashTs.getDriveAmount() - 0.4f) < 1.0e-6f);
    CHECK(std::abs(crashTs.getFoldAmount() - 0.3f) < 1.0e-6f);

    // The snare's voice is not the edited pad's: untouched.
    CHECK(snareTs.getFilterCutoff() == snareCutoff);
    CHECK(snareTs.getFilterResonance() == snareReso);
    CHECK(snareTs.getFilterEnvAmount() == snareEnv);
    CHECK(snareTs.getDriveAmount() == snareDrive);
    CHECK(snareTs.getFoldAmount() == snareFold);
}

}} // namespace KRATE_UNITY_ID
