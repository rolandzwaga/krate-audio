// ==============================================================================
// Mode Inject tests -- Phase 8, T104
// ==============================================================================
// Covers unnatural_zone_contract.md "Mode Inject" section and FR-052, FR-056.
//
// (a) amount=0.5 phase randomization between triggers: trigger the same voice
//     twice and assert the injected partial waveforms differ in phase between
//     triggers (deterministic per voiceId + trigger count) while the body
//     output's modes are the same phase both times.
// (b) amount=0 exact bypass: process() returns 0.0f without running the bank.
// (c) alloc-free: trigger() + process() zero heap activity (FR-056).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/unnatural/mode_inject.h"
#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"

#include <allocation_detector.h>
#include <audio_features.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
#include <krate/dsp/core/db_utils.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 44100.0;

// NaN/Inf check that survives -ffast-math: the shared detail::isFinite reads the bits through db_utils.h's
// barrier. A local memcpy + mask (this helper's old body) is folded to "finite" by newer Apple clang.
inline bool isFiniteSample(float x) noexcept
{
    return ::Krate::DSP::detail::isFinite(x);
}

// Goertzel single-bin magnitude over [0, len).
double goertzelMag(const float* samples, int len, double sampleRate,
                   double targetHz)
{
    const double omega = 2.0 * 3.14159265358979323846 * targetHz / sampleRate;
    const double coeff = 2.0 * std::cos(omega);
    double q1 = 0.0, q2 = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double q0 = coeff * q1 - q2 + static_cast<double>(samples[i]);
        q2 = q1;
        q1 = q0;
    }
    const double mag2 = q1 * q1 + q2 * q2 - q1 * q2 * coeff;
    return std::sqrt(std::max(0.0, mag2));
}

} // namespace

// ==============================================================================
// T104(a) -- Phase randomization on every trigger. Two triggers on the same
// voice must produce different early-window samples (phases differ).
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- trigger randomizes partial phases",
          "[UnnaturalZone][ModeInject]")
{
    Membrum::ModeInject inject;
    inject.prepare(kSampleRate, /*voiceId*/ 7u);
    inject.setFundamentalHz(220.0f);
    inject.setAmount(0.5f);

    constexpr int kLen = 441; // 10 ms @ 44.1 kHz
    std::vector<float> first(kLen, 0.0f);
    std::vector<float> second(kLen, 0.0f);

    inject.trigger();
    for (int i = 0; i < kLen; ++i) first[i] = inject.process();

    inject.trigger();
    for (int i = 0; i < kLen; ++i) second[i] = inject.process();

    // Finite outputs.
    bool allFinite = true;
    for (float s : first)  if (!isFiniteSample(s)) { allFinite = false; break; }
    for (float s : second) if (!isFiniteSample(s)) { allFinite = false; break; }
    CHECK(allFinite);

    // Cumulative absolute difference: must be significantly non-zero because
    // the 8 partial phases are randomized independently on each trigger.
    double diff = 0.0;
    for (int i = 0; i < kLen; ++i)
        diff += std::abs(static_cast<double>(first[i]) - static_cast<double>(second[i]));
    INFO("Sum|first - second| = " << diff);
    CHECK(diff > 1e-3);
}

// ==============================================================================
// Audit §3-B "mode_inject 1/k^2 mislabeled natural falloff" -- the injected
// harmonic series must roll off at the NATURAL -6 dB/oct (amplitude 1/k), not
// the triangle/plucked -12 dB/oct (1/k^2). Measured as the 2nd-harmonic /
// fundamental amplitude ratio: 1/k -> 0.5, the old 1/k^2 -> 0.25.
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- partials roll off at 1/k (natural, -6 dB/oct)",
          "[UnnaturalZone][ModeInject]")
{
    Membrum::ModeInject inject;
    inject.prepare(kSampleRate, /*voiceId*/ 11u);
    inject.setFundamentalHz(220.0f);
    inject.setAmount(1.0f);
    inject.trigger();

    constexpr int kLen = 8820; // 200 ms @ 44.1 kHz (steady-state oscillators)
    std::vector<float> out(static_cast<std::size_t>(kLen), 0.0f);
    for (int i = 0; i < kLen; ++i)
        out[static_cast<std::size_t>(i)] = inject.process();

    const double h1 = goertzelMag(out.data(), kLen, kSampleRate, 220.0);
    const double h2 = goertzelMag(out.data(), kLen, kSampleRate, 440.0);
    REQUIRE(h1 > 1e-6);
    const double ratio = h2 / h1;
    INFO("2nd-harmonic / fundamental amplitude ratio = " << ratio
         << " (expect ~0.5 for 1/k, ~0.25 for 1/k^2)");
    // 1/k slope => 0.5. The old 1/k^2 (0.25) is well outside this band.
    CHECK(ratio == Catch::Approx(0.5).margin(0.12));
}

// ==============================================================================
// T104(b) -- amount == 0.0 is an exact bypass: process() returns 0.0f without
// running the oscillator bank (FR-052 zero-leak).
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- amount==0 exact bypass (zero leak)",
          "[UnnaturalZone][ModeInject][DefaultsOff]")
{
    Membrum::ModeInject inject;
    inject.prepare(kSampleRate, /*voiceId*/ 3u);
    inject.setFundamentalHz(440.0f);
    inject.setAmount(0.0f);

    inject.trigger();
    for (int i = 0; i < 100; ++i)
    {
        const float s = inject.process();
        CHECK(s == 0.0f);
    }

    // Even after a previous non-zero amount has left state in the bank,
    // setting amount back to 0 must still return exact zero.
    inject.setAmount(0.7f);
    inject.trigger();
    for (int i = 0; i < 50; ++i)
        (void) inject.process();

    inject.setAmount(0.0f);
    bool allZero = true;
    for (int i = 0; i < 100; ++i)
    {
        if (inject.process() != 0.0f) { allZero = false; break; }
    }
    CHECK(allZero);
}

// ==============================================================================
// T104(c) -- Allocation detector: trigger() + process() + setFundamentalHz()
// are zero-allocation on the audio thread.
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- zero heap allocations on audio thread",
          "[UnnaturalZone][ModeInject][allocation]")
{
    Membrum::ModeInject inject;
    inject.prepare(kSampleRate, /*voiceId*/ 5u);
    inject.setFundamentalHz(220.0f);
    inject.setAmount(0.5f);

    // Warm up once to flush any first-call paths.
    inject.trigger();
    for (int i = 0; i < 128; ++i) (void) inject.process();

    {
        ::TestHelpers::AllocationScope scope;
        inject.setFundamentalHz(330.0f);
        inject.trigger();
        for (int i = 0; i < 512; ++i) (void) inject.process();
        const size_t count = scope.getAllocationCount();
        INFO("ModeInject process/trigger alloc count = " << count);
        CHECK(count == 0u);
    }
}

// ==============================================================================
// T104 (extra) -- DrumVoice-level defaults-off: enabling the DrumVoice path
// with amount=0 must not perturb the audio output relative to the baseline.
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- DrumVoice amount==0 matches baseline",
          "[UnnaturalZone][ModeInject][DefaultsOff]")
{
    constexpr int numSamples = 4410; // 100 ms

    auto render = [](float amount) {
        Membrum::DrumVoice voice;
        voice.prepare(kSampleRate);
        voice.setMaterial(0.5f);
        voice.setSize(0.5f);
        voice.setDecay(0.3f);
        voice.setStrikePosition(0.3f);
        voice.setLevel(0.8f);
        voice.setExciterType(Membrum::ExciterType::Impulse);
        voice.setBodyModel(Membrum::BodyModelType::Membrane);
        voice.unnaturalZone().modeInject.setAmount(amount);
        voice.noteOn(0.8f);
        std::vector<float> out(static_cast<std::size_t>(numSamples), 0.0f);
        for (int i = 0; i < numSamples; ++i) out[static_cast<std::size_t>(i)] = voice.process();
        return out;
    };

    const auto baseline = render(0.0f);

    // Baseline render must differ from a non-zero amount so the test is
    // exercising a real code path (and not a no-op setter).
    const auto withInject = render(0.7f);
    double diff = 0.0;
    for (std::size_t i = 0; i < baseline.size(); ++i)
        diff += std::abs(baseline[i] - withInject[i]);
    CHECK(diff > 1e-3);

    // Baseline with amount=0.0 must match "no UnnaturalZone touch" path.
    Membrum::DrumVoice pristine;
    pristine.prepare(kSampleRate);
    pristine.setMaterial(0.5f);
    pristine.setSize(0.5f);
    pristine.setDecay(0.3f);
    pristine.setStrikePosition(0.3f);
    pristine.setLevel(0.8f);
    pristine.setExciterType(Membrum::ExciterType::Impulse);
    pristine.setBodyModel(Membrum::BodyModelType::Membrane);
    pristine.noteOn(0.8f);

    double sumSq = 0.0;
    for (int i = 0; i < numSamples; ++i)
    {
        const double p = static_cast<double>(pristine.process());
        const double b = static_cast<double>(baseline[static_cast<std::size_t>(i)]);
        sumSq += (p - b) * (p - b);
    }
    const double rms = std::sqrt(sumSq / numSamples);
    const double rmsDbv = (rms < 1e-12) ? -240.0 : 20.0 * std::log10(rms);
    INFO("pristine vs baseline RMS = " << rmsDbv << " dBFS");
    CHECK(rmsDbv <= -120.0);
}

// ==============================================================================
// Fix plan T2.16 (MB-045, MB-177): the injected harmonic series is scaled to
// the body's -6 dBFS strike-peak budget (DrumVoice::kBodyHeadroom). Before the
// fix the 1/k series (sum 2.718) was added unscaled after the 0.5-normalised
// body, so amount 1 pinned the voice on its hardClip rail (audit probe tests
// 5/10: peak 0.403 at amount 0 vs 1.000 at amount 1, 804 samples on the rail).
// ==============================================================================

TEST_CASE("UnnaturalZone ModeInject -- full amount stays inside the body budget",
          "[unnatural][modeinject]")
{
    struct Result
    {
        float peak     = 0.0f;
        int   railHits = 0;
    };

    auto render = [](float amount) {
        auto voice = std::make_unique<Membrum::DrumVoice>();
        voice->prepare(kSampleRate, /*voiceId*/ 0u);
        voice->setBodyModel(Membrum::BodyModelType::Membrane);
        voice->setExciterType(Membrum::ExciterType::Impulse);
        voice->setMaterial(0.5f);
        voice->setDecay(0.8f);
        voice->setLevel(0.8f);
        voice->setNoiseLayerMix(0.0f);
        voice->setClickLayerMix(0.0f);
        voice->unnaturalZone().modeInject.setAmount(amount);
        voice->noteOn(1.0f);

        constexpr int kBlock = 256;
        const int total = static_cast<int>(kSampleRate); // 1 s
        std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
        for (int off = 0; off < total; off += kBlock)
            voice->processBlock(out.data() + off, std::min(kBlock, total - off));

        Result r;
        for (float s : out)
        {
            const float a = std::fabs(s);
            r.peak = std::max(r.peak, a);
            if (a >= 0.999f)
                ++r.railHits;
        }
        return r;
    };

    const Result dry  = render(0.0f);
    const Result full = render(1.0f);
    const double dryDb  = Krate::Test::linToDbfs(dry.peak);
    const double fullDb = Krate::Test::linToDbfs(full.peak);
    INFO("amount 0 peak " << dry.peak << " (" << dryDb << " dBFS), amount 1 peak "
         << full.peak << " (" << fullDb << " dBFS), samples at |x| >= 0.999: "
         << full.railHits);
    REQUIRE(dry.peak > 0.0f);
    REQUIRE(full.railHits == 0);
    REQUIRE(std::abs(fullDb - dryDb) <= 6.0);
}

TEST_CASE("UnnaturalZone ModeInject -- default-kit closed hat level steps stay under 6 dB",
          "[unnatural][modeinject]")
{
    constexpr double kSr = 48000.0;
    std::array<Membrum::PadConfig, Membrum::kNumPads> kit{};
    Membrum::DefaultKit::apply(kit);
    const Membrum::PadConfig hat = kit[6]; // MIDI 42, closed hi-hat

    constexpr std::array<float, 5> amounts{0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    std::array<double, 5> rmsDb{};
    for (std::size_t a = 0; a < amounts.size(); ++a)
    {
        Membrum::PadConfig cfg = hat;
        cfg.modeInjectAmount = amounts[a];
        auto voice = std::make_unique<Membrum::DrumVoice>();
        voice->prepare(kSr, /*voiceId*/ 0u);
        Membrum::applyPadConfigToVoice(*voice, cfg);
        voice->noteOn(1.0f);
        // Fix plan T6.11: a held note holds the series as a plateau until its
        // note-off; this measures the hit with its key straight back up (the
        // MIDI note-off at once), so the series decays from the strike with
        // the pad's T60 law, the level the amount knob steps.
        voice->releaseExciter();

        constexpr int kBlock = 256;
        const int total = static_cast<int>(kSr * 0.5); // 500 ms
        std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
        for (int off = 0; off < total; off += kBlock)
            voice->processBlock(out.data() + off, std::min(kBlock, total - off));

        double acc = 0.0;
        for (float s : out)
            acc += static_cast<double>(s) * static_cast<double>(s);
        rmsDb[a] = Krate::Test::linToDbfs(std::sqrt(acc / static_cast<double>(total)));
    }

    for (std::size_t a = 1; a < amounts.size(); ++a)
    {
        const double step = rmsDb[a] - rmsDb[a - 1];
        INFO("rms500 dBFS at amount 0/0.25/0.5/0.75/1: " << rmsDb[0] << " / " << rmsDb[1]
             << " / " << rmsDb[2] << " / " << rmsDb[3] << " / " << rmsDb[4]
             << "; step " << amounts[a - 1] << " -> " << amounts[a] << " = " << step << " dB");
        REQUIRE(std::abs(step) < 6.0);
    }
}

}} // namespace KRATE_UNITY_ID
