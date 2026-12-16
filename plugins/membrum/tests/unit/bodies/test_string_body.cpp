// ==============================================================================
// StringBody contract tests (Phase 4 -- T051)
// ==============================================================================
// Plus: (8) partial ratios are harmonic (integer multiples within +/-1%,
//            US2-4 and SC-002 String row).
//       (9) processSample() ignores sharedBank and uses the internal
//           WaveguideString exclusively (shared-bank isolation).
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "body_test_helpers.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_bank.h"
#include "dsp/exciter_type.h"
#include "dsp/default_kit.h"
#include "dsp/hit_seed.h"
#include "dsp/pad_config_apply.h"
#include "membrum_processor_rig.h"
#include "test_helpers/block_rate_probe.h"

#include <allocation_detector.h>
#include <reverb_metrics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace membrum_body_tests;

TEST_CASE("StringBody: configureForNoteOn + processSample is allocation-free",
          "[membrum][body][string][alloc]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0);
    bank.setBodyModel(Membrum::BodyModelType::String);

    {
        ::TestHelpers::AllocationScope scope;
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        for (int i = 0; i < 1024; ++i)
            (void)bank.processSample(i == 0 ? 1.0f : 0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

TEST_CASE("StringBody: partials are harmonic (integer multiples +/-1%)",
          "[membrum][body][string][modes][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 32768;

    Membrum::BodyBank bank;
    auto params = makeDefaultParams();
    params.size      = 0.6f;   // f0 = 800 * 0.1^0.6 ≈ 201.2 Hz
    params.decay     = 0.9f;
    params.strikePos = 0.3f;
    params.material  = 0.6f;

    std::vector<float> buf(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, params, kSR,
                   buf.data(), kN);

    const double expectedF0 = 800.0 * std::pow(0.1, 0.6);
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.7, expectedF0 * 1.3, 256);
    INFO("String f0 expected " << expectedF0 << " measured " << measuredF0);
    REQUIRE(measuredF0 == Approx(expectedF0).epsilon(0.02));

    // Harmonic integer multiples: 2x, 3x, 4x within +/-1%
    const float tol = 0.01f;
    for (int k = 2; k <= 4; ++k)
    {
        const double expectedHz = measuredF0 * static_cast<double>(k);
        if (expectedHz >= kSR * 0.45) continue;
        const double lo = expectedHz * (1.0 - tol * 2.0);
        const double hi = expectedHz * (1.0 + tol * 2.0);
        const double found = findPeakFrequency(buf.data(), kN, kSR, lo, hi, 128);
        INFO("String harmonic " << k << "x expected " << expectedHz
             << " found " << found);
        CHECK(found == Approx(expectedHz).epsilon(tol));
    }
}

TEST_CASE("StringBody: processSample ignores sharedBank reference (FR-023)",
          "[membrum][body][string][isolation]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 4096;

    // Build a Membrane note, let its modal bank accumulate energy, then
    // switch to String. The String output must NOT be affected by any
    // residual state in the shared bank.
    Membrum::BodyBank bank;
    bank.prepare(kSR, 0u);

    // Run Membrane for a while to load the shared bank with ringing energy.
    bank.setBodyModel(Membrum::BodyModelType::Membrane);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);
    (void)bank.processSample(1.0f);
    for (int i = 0; i < 256; ++i)
        (void)bank.processSample(0.0f);

    // Now switch to String on next note-on.
    bank.setBodyModel(Membrum::BodyModelType::String);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);

    // Process with zero excitation — the string should only output the
    // energy left from its own noteOn excitation, NOT the leftover
    // membrane modal energy.
    std::vector<float> buf(kN, 0.0f);
    for (int i = 0; i < kN; ++i)
        buf[i] = bank.processSample(0.0f);

    // The waveguide must be producing reasonable output around its fundamental,
    // not broadband noise that would indicate shared-bank leakage.
    // Peak frequency should be close to f0 = 800 * 0.1^0.5 ≈ 253 Hz.
    const double expectedF0 = 800.0 * std::pow(0.1, 0.5);
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.6, expectedF0 * 1.4, 256);
    CHECK(measuredF0 == Approx(expectedF0).epsilon(0.05));

    bool allFinite = true;
    for (int i = 0; i < kN; ++i)
    {
        if (!isFiniteSample(buf[i])) { allFinite = false; break; }
    }
    CHECK(allFinite);
}

TEST_CASE("StringBody: Size sweep covers >= 1 octave",
          "[membrum][body][string][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 8192;

    Membrum::BodyBank bank;

    auto p0 = makeDefaultParams();
    p0.size = 0.0f;
    std::vector<float> buf0(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, p0, kSR,
                   buf0.data(), kN);
    const double f0a = findPeakFrequency(buf0.data(), kN, kSR, 200.0, 2000.0, 256);

    auto p1 = makeDefaultParams();
    p1.size = 1.0f;
    std::vector<float> buf1(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, p1, kSR,
                   buf1.data(), kN);
    const double f0b = findPeakFrequency(buf1.data(), kN, kSR, 40.0, 400.0, 256);

    INFO("String Size=0 f0=" << f0a << " Size=1 f0=" << f0b);
    CHECK(f0a > 0.0);
    CHECK(f0b > 0.0);
    CHECK((f0a / f0b) >= 2.0);
}

TEST_CASE("StringBody: Decay sweep produces >= 3x RT60 range",
          "[membrum][body][string][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 6.0);

    Membrum::BodyBank bank;

    auto pLow = makeDefaultParams();
    pLow.decay = 0.0f;
    std::vector<float> bufLow(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, pLow, kSR,
                   bufLow.data(), kN);
    const float rt60Low = estimateRT60(bufLow.data(), kN, kSR);

    auto pHigh = makeDefaultParams();
    pHigh.decay = 1.0f;
    std::vector<float> bufHigh(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, pHigh, kSR,
                   bufHigh.data(), kN);
    const float rt60High = estimateRT60(bufHigh.data(), kN, kSR);

    INFO("String RT60 low=" << rt60Low << " high=" << rt60High);
    REQUIRE(rt60Low > 0.0f);
    REQUIRE(rt60High > 0.0f);
    CHECK((rt60High / rt60Low) >= 3.0f);
}

TEST_CASE("StringBody: finite output across all exciters",
          "[membrum][body][string][finite]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR);

    const Membrum::ExciterType exciters[] = {
        Membrum::ExciterType::Impulse,
        Membrum::ExciterType::Mallet,
        Membrum::ExciterType::NoiseBurst,
        Membrum::ExciterType::Friction,
        Membrum::ExciterType::FMImpulse,
        Membrum::ExciterType::Feedback,
        Membrum::ExciterType::Clap,
    };

    for (auto et : exciters)
    {
        Membrum::ExciterBank excBank;
        Membrum::BodyBank    bank;
        excBank.prepare(kSR, 0u);
        bank.prepare(kSR, 0u);
        excBank.setExciterType(et);
        bank.setBodyModel(Membrum::BodyModelType::String);
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        excBank.trigger(0.8f);

        bool allFinite = true;
        float lastBody = 0.0f;
        for (int i = 0; i < kN; ++i)
        {
            const float exc  = excBank.process(lastBody);
            const float body = bank.processSample(exc);
            lastBody = body;
            if (!isFiniteSample(body)) { allFinite = false; break; }
        }
        INFO("Exciter=" << static_cast<int>(et));
        CHECK(allFinite);
    }
}

TEST_CASE("StringBody: sample-rate sweep produces finite output",
          "[membrum][body][string][samplerate]")
{
    const double sampleRates[] = {22050.0, 44100.0, 48000.0, 96000.0, 192000.0};
    for (double sr : sampleRates)
    {
        const int kN = 4096;
        Membrum::BodyBank bank;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::String,
                       makeDefaultParams(), sr, buf.data(), kN);
        bool allFinite = true;
        for (int i = 0; i < kN; ++i)
        {
            if (!isFiniteSample(buf[i])) { allFinite = false; break; }
        }
        INFO("sampleRate=" << sr);
        CHECK(allFinite);
    }
}

TEST_CASE("StringBody: mid-note body switch deferred, no crash",
          "[membrum][body][string][deferred]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0u);
    bank.setBodyModel(Membrum::BodyModelType::String);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);

    (void)bank.processSample(1.0f);

    bank.setBodyModel(Membrum::BodyModelType::NoiseBody);
    CHECK(bank.getCurrentType() == Membrum::BodyModelType::String);
    CHECK(bank.getPendingType() == Membrum::BodyModelType::NoiseBody);

    bool allFinite = true;
    for (int i = 0; i < 1024; ++i)
    {
        const float s = bank.processSample(0.0f);
        if (!isFiniteSample(s)) { allFinite = false; break; }
    }
    CHECK(allFinite);
}

// ==============================================================================
// Phase 6 (T080 / US4-3): Strike (pick) Position changes harmonic weighting.
// For a struck/plucked string, harmonic n is suppressed when pickPos = 1/n.
// pickPos=0.5 suppresses all even harmonics; pickPos=0.2 weights harmonics
// more uniformly. The first-5 harmonic normalized weight vectors must differ.
// ==============================================================================
TEST_CASE("StringBody: Strike Position sweep changes harmonic weighting "
          "(US4-3 pick-position)",
          "[membrum][body][string][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;

    auto pA = makeDefaultParams();
    pA.size      = 0.6f;     // f0 ~ 201 Hz
    pA.decay     = 0.9f;
    pA.material  = 0.6f;
    pA.strikePos = 0.5f;     // suppresses even harmonics
    std::vector<float> bufA(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, pA, kSR,
                   bufA.data(), kN);

    auto pB = pA;
    pB.strikePos = 0.15f;    // all harmonics present
    std::vector<float> bufB(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, pB, kSR,
                   bufB.data(), kN);

    const double f0 = 800.0 * std::pow(0.1, 0.6);
    const double peakFreqs[5] = {
        f0 * 1.0,
        f0 * 2.0,
        f0 * 3.0,
        f0 * 4.0,
        f0 * 5.0,
    };

    float wA[5]{};
    float wB[5]{};
    REQUIRE(measureNormalizedPeakWeights(bufA.data(), kN, kSR,
                                         peakFreqs, 5, wA));
    REQUIRE(measureNormalizedPeakWeights(bufB.data(), kN, kSR,
                                         peakFreqs, 5, wB));

    const float dist = l1Distance(wA, wB, 5);
    INFO("String strikePos (pick) L1 distance = " << dist);
    CHECK(dist >= 0.15f);
}

// ==============================================================================
// Phase 6 (T080 / US4-4): Material sweep -> waveguide loop-filter brightness
// changes decay tilt monotonically. At low Material, the loop filter damps
// high frequencies harder -> tail is darker. At high Material, high
// harmonics persist longer.
// ==============================================================================
TEST_CASE("StringBody: Material sweep changes decay tilt monotonically (US4-4)",
          "[membrum][body][string][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = static_cast<int>(kSR);  // 1 second

    Membrum::BodyBank bank;

    auto base = makeDefaultParams();
    base.size      = 0.6f;       // f0 ~ 201 Hz
    base.decay     = 0.9f;
    base.strikePos = 0.27f;

    const double f0     = 800.0 * std::pow(0.1, 0.6);
    const double lowHz  = f0 * 1.0;
    const double highHz = f0 * 5.0;

    const int tailStart  = static_cast<int>(kSR * 0.15);
    const int tailLength = static_cast<int>(kSR * 0.40);

    auto runAt = [&](float materialVal) {
        auto p = base;
        p.material = materialVal;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::String, p, kSR,
                       buf.data(), kN);
        // Measure each partial at its own peak (within +/-2 % of k x f0),
        // not at exactly k x f0: the in-loop DC blocker's phase lead makes
        // the partials slightly compressed (the 5th sits about 4.7 cents
        // below 5 x the 1st), and over this 0.4 s window the Goertzel bin
        // has its first null 2.5 Hz away. Once the String is tuned to f0
        // (T4.2, MB-211) the 5th partial lands near that null of the bin at
        // exactly 5 x f0.
        const double peakLow = findPeakFrequency(
            buf.data() + tailStart, tailLength, kSR, lowHz * 0.98, lowHz * 1.02, 401);
        const double peakHigh = findPeakFrequency(
            buf.data() + tailStart, tailLength, kSR, highHz * 0.98, highHz * 1.02, 401);
        const float magLow =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, peakLow);
        const float magHigh =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, peakHigh);
        return magHigh / std::max(magLow, 1e-9f);
    };

    const float tiltLow  = runAt(0.0f);
    const float tiltHigh = runAt(1.0f);

    INFO("String material-tilt ratio: low=" << tiltLow
         << " high=" << tiltHigh);
    REQUIRE(tiltLow > 0.0f);
    REQUIRE(tiltHigh > 0.0f);
    CHECK(tiltHigh > tiltLow);
}

// ==============================================================================
// Phase 6 (T080 / US4-5): Level = 0 -> DrumVoice output is silent.
// ==============================================================================
TEST_CASE("StringBody: DrumVoice with Level=0 produces silent output (US4-5)",
          "[membrum][body][string][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.25);

    Membrum::DrumVoice voice;
    voice.prepare(kSR, 0u);
    voice.setBodyModel(Membrum::BodyModelType::String);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.8f);
    voice.setStrikePosition(0.37f);
    voice.setLevel(0.0f);
    voice.noteOn(1.0f);

    constexpr int kBlock = 64;
    std::array<float, kBlock> block{};
    float peakAbs = 0.0f;
    bool  allFinite = true;
    int remaining = kN;
    while (remaining > 0)
    {
        const int n = remaining < kBlock ? remaining : kBlock;
        voice.processBlock(block.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const float s = block[static_cast<size_t>(i)];
            if (!isFiniteSample(s)) allFinite = false;
            const float a = s < 0.0f ? -s : s;
            peakAbs = std::max(peakAbs, a);
        }
        remaining -= n;
    }
    INFO("String Level=0 peakAbs=" << peakAbs);
    CHECK(allFinite);
    CHECK(peakAbs == 0.0f);
}

// ==============================================================================
// T2.11 (MB-035, MB-212): the note velocity reaches the string, and the loop
// stays linear (its in-loop soft clip never engages on a strike).
// ==============================================================================
namespace {

// `n` samples of an Impulse exciter struck at `velocity`.
std::vector<float> impulseExcitation(double sr, float velocity, int n)
{
    Membrum::ExciterBank ex;
    ex.prepare(sr, 0u);
    ex.setExciterType(Membrum::ExciterType::Impulse);
    ex.trigger(velocity);
    std::vector<float> out(static_cast<size_t>(n));
    for (auto& x : out)
        x = ex.process(0.0f);
    return out;
}

// A freshly prepared StringBody (voice id 0, so every instance writes the same
// burst noise) at `size`, struck at `velocity` and driven by `excitation`.
std::vector<float> renderStringBody(double sr, float size, float velocity,
                                    const std::vector<float>& excitation)
{
    Krate::DSP::ModalResonatorBank unused;
    Membrum::StringBody body;
    body.prepare(sr, 0u);
    auto p = makeDefaultParams();
    p.size = size;
    body.setNoteVelocity(velocity);
    body.configureForNoteOn(unused, p, 0.0f);
    std::vector<float> out(excitation.size());
    for (size_t i = 0; i < excitation.size(); ++i)
        out[i] = body.processSample(unused, excitation[i]);
    return out;
}

} // namespace

TEST_CASE("String body: velocity scales the string and the loop stays linear",
          "[string_body][velocity]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.1);  // first 100 ms

    float size = 1.0f;  // 80 Hz: the hottest loop (largest excitation gain)
    SECTION("Size 1 (80 Hz)") { size = 1.0f; }
    SECTION("Size 0.5 (253 Hz)") { size = 0.5f; }
    SECTION("Size 0 (800 Hz)") { size = 0.0f; }

    const auto exc = impulseExcitation(kSR, 1.0f, kN);
    std::vector<float> excQuiet(exc.size());
    for (size_t i = 0; i < exc.size(); ++i)
        excQuiet[i] = exc[i] * 0.01f;

    const auto loud  = renderStringBody(kSR, size, 1.0f, exc);
    const auto quiet = renderStringBody(kSR, size, 0.01f, excQuiet);

    double sig = 0.0;
    double err = 0.0;
    for (size_t i = 0; i < loud.size(); ++i)
    {
        const double d = static_cast<double>(loud[i]) - 100.0 * static_cast<double>(quiet[i]);
        sig += static_cast<double>(loud[i]) * static_cast<double>(loud[i]);
        err += d * d;
    }
    REQUIRE(sig > 0.0);
    const double errDb = 10.0 * std::log10(std::max(err, 1.0e-30) / sig);
    INFO("Size " << size << ": |v1 - 100 x v0.01| relative to v1 = " << errDb << " dB");
    CHECK(errDb <= -40.0);
}

TEST_CASE("String body: a velocity-0.24 strike peaks at least 6 dB below velocity 1.0",
          "[string_body][velocity]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.1);

    auto peakOf = [](const std::vector<float>& x) {
        float p = 0.0f;
        for (float s : x)
            p = std::max(p, std::abs(s));
        return p;
    };
    const float pLoud  = peakOf(renderStringBody(kSR, 0.5f, 1.0f,
                                                 impulseExcitation(kSR, 1.0f, kN)));
    const float pQuiet = peakOf(renderStringBody(kSR, 0.5f, 0.24f,
                                                 impulseExcitation(kSR, 0.24f, kN)));
    REQUIRE(pQuiet > 0.0f);
    const double dropDb = 20.0 * std::log10(static_cast<double>(pLoud / pQuiet));
    INFO("peak v1 " << pLoud << ", v0.24 " << pQuiet << ", drop " << dropDb << " dB");
    CHECK(dropDb >= 6.0);
}

// ==============================================================================
// T4.2 (MB-208): the String loop is read through an allpass, so Material 1
// (flat loop gain) keeps its upper harmonics whatever fraction of a sample
// the loop length has. With the linear read the 10th harmonic of an f0 near
// 800 Hz rang 0.108-0.161 s at every non-integer loop length against 4 s.
// ==============================================================================
TEST_CASE("StringBody: Material 1 keeps its upper harmonics at every Size near 800 Hz",
          "[string_body]")
{
    constexpr double kSR  = 48000.0;
    constexpr int    kN   = static_cast<int>(kSR * 6.0);
    constexpr int    kHop = 480;  // 10 ms

    const std::array<double, 8> f0s{790.0, 795.0, 800.0, 805.0,
                                    810.0, 815.0, 820.0, 826.0};
    for (const double f0 : f0s)
    {
        Membrum::BodyBank bank;
        auto p = makeDefaultParams();
        p.material = 1.0f;
        p.decay    = 0.5f;  // T60 = lerp(0.5, 4, 1) * exp(0) = 4 s (string_mapper.h)
        p.size     = static_cast<float>(std::log10(800.0 / f0));  // f0 = 800 * 0.1^size
        std::vector<float> buf(static_cast<size_t>(kN), 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::String, p, kSR, buf.data(), kN);

        const double measuredF0 = findPeakFrequency(
            buf.data(), static_cast<int>(kSR), kSR, f0 * 0.98, f0 * 1.02, 401);
        const double h10 = 10.0 * measuredF0;

        std::vector<double> energy;
        for (int start = 0; start + kHop <= kN; start += kHop)
        {
            const double m = static_cast<double>(
                goertzelWindowMag(buf.data(), start, kHop, kSR, h10));
            energy.push_back(m * m);
        }
        const double t60 = Krate::DSP::TestUtils::schroederT60(
            energy, static_cast<double>(kHop) / kSR);
        INFO("f0 " << f0 << " Hz (measured " << measuredF0 << "): 10th harmonic T60 "
             << t60 << " s, set 4 s");
        CHECK(t60 >= 4.0 * 0.85);
        CHECK(t60 <= 4.0 * 1.15);
    }
}

// ==============================================================================
// T4.4 (MB-209): the String's high-frequency decay is set in seconds, from
// Material, and no longer scales with f0 (Size) and the sample rate. Today's
// fixed S = 0.5 (1 - material) is the anchor: a 200 Hz String at 48 kHz
// decays at 4 kHz as it did.
// ==============================================================================
TEST_CASE("StringMapper: HF decay law reproduces the 48 kHz / 200 Hz anchor",
          "[string_body]")
{
    // Dhf(m) = -2000 log10(1 - 4 S (1 - S) sin^2(pi / 12)), S = 0.5 (1 - m):
    // 200 periods a second times the one-zero's loss per period at 4 kHz /
    // 48 kHz. Values typed from that law.
    using Membrum::Bodies::StringMapper;
    CHECK(StringMapper::hfExtraDecayRateDbPerSecond(0.0f)  == Approx(60.2249).margin(1e-3));
    CHECK(StringMapper::hfExtraDecayRateDbPerSecond(0.25f) == Approx(56.3360).margin(1e-3));
    CHECK(StringMapper::hfExtraDecayRateDbPerSecond(0.5f)  == Approx(44.7727).margin(1e-3));
    CHECK(StringMapper::hfExtraDecayRateDbPerSecond(0.75f) == Approx(25.8362).margin(1e-3));
    CHECK(StringMapper::hfExtraDecayRateDbPerSecond(1.0f)  == Approx(0.0).margin(1e-3));
}

namespace {

// T60 of the String partial nearest 4 kHz: Goertzel per 10 ms hop at the
// partial's measured frequency, then Schroeder backward integration.
double stringPartialNear4kT60(double sr, float size)
{
    const int n   = static_cast<int>(sr * 2.0);
    const int hop = static_cast<int>(std::lround(sr * 0.01));

    Membrum::BodyBank bank;
    auto p = makeDefaultParams();
    p.material = 0.0f;
    p.decay    = 0.5f;
    p.size     = size;
    std::vector<float> buf(static_cast<size_t>(n), 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::String, p, sr, buf.data(), n);

    const double f0 = 800.0 * std::pow(0.1, static_cast<double>(size));
    const double measuredF0 = findPeakFrequency(
        buf.data(), static_cast<int>(sr * 0.5), sr, f0 * 0.98, f0 * 1.02, 401);
    const double k = std::max(1.0, std::round(4000.0 / measuredF0));
    const double partial = findPeakFrequency(
        buf.data(), static_cast<int>(sr * 0.5), sr,
        k * measuredF0 * 0.99, k * measuredF0 * 1.01, 401);

    std::vector<double> energy;
    for (int start = 0; start + hop <= n; start += hop)
    {
        const double m = static_cast<double>(
            goertzelWindowMag(buf.data(), start, hop, sr, partial));
        energy.push_back(m * m);
    }
    const double t60 = Krate::DSP::TestUtils::schroederT60(
        energy, static_cast<double>(hop) / sr);
    INFO("sr " << sr << ", size " << size << ": f0 " << measuredF0
         << " Hz, partial " << partial << " Hz, T60 " << t60 << " s");
    CHECK(t60 > 0.0);
    return t60;
}

} // namespace

TEST_CASE("StringBody: HF decay is the same at 44.1, 48 and 96 kHz and across Size",
          "[string_body]")
{
    // Material 0, Decay 0.5: T60 = 0.5 * exp(lerp(ln 0.3, ln 3, 0.5))
    // = 0.5 * sqrt(0.9) = 0.474342 s (string_mapper.h); the mapper's HF
    // target is 60 / (60 / 0.474342 + 60.2249) = 0.321344 s.
    // Baseline before T4.4 (one-zero with a fixed S): 0.445 / 0.491 / 1.443 s
    // at 44.1 / 48 / 96 kHz (MB-209, measured at T60 4 s).
    constexpr double kTarget = 0.321344;
    constexpr float  kSize200Hz = 0.60206f;  // 800 * 0.1^0.60206 = 200 Hz

    const double t441 = stringPartialNear4kT60(44100.0, kSize200Hz);
    const double t48  = stringPartialNear4kT60(48000.0, kSize200Hz);
    const double t96  = stringPartialNear4kT60(96000.0, kSize200Hz);
    const double t48Size0 = stringPartialNear4kT60(48000.0, 0.0f);  // 800 Hz

    INFO("4 kHz partial T60 at 44.1 / 48 / 96 kHz: " << t441 << " / " << t48 << " / "
         << t96 << " s; Size 0 at 48 kHz: " << t48Size0 << " s; target " << kTarget << " s");
    const double lo = std::min({t441, t48, t96});
    const double hi = std::max({t441, t48, t96});
    REQUIRE(lo > 0.0);
    CHECK(hi / lo <= 1.15);
    for (const double t : {t441, t48, t96})
    {
        CHECK(t >= kTarget * 0.85);
        CHECK(t <= kTarget * 1.15);
    }
    REQUIRE(t48Size0 > 0.0);
    CHECK(std::max(t48, t48Size0) / std::min(t48, t48Size0) <= 1.15);
}

// ==============================================================================
// T9.25 (RULE-1210-OPEN-MEMBRUM-STRING-BODY): where the String body's rate
// drift comes from. body-string (the Side Stick, Mallet into String) and one
// String pad of every factory kit that has one, at the six rates, each as the
// power mean of 16 hits (hitNoiseSeed per hit, the same seeds at every rate).
// Stages, each a render of its own:
//   voice    DrumVoice with the 48 kHz String gain (as VoicePool's
//            StrikeNormTable supplies it, ruling R12): what the plugin plays.
//   string   StringBody alone (output gain 1), burst + exciter.
//   burst    the noteOn burst alone (no exciter signal into the loop).
//   exciter  the exciter alone (burst at velocity 0).
//   hf-flat  as string, the one-pole HF loss flat (a = 0): what the HF-decay
//            loss shape adds to the drift.
//   gain     the String gain the voice measures at this rate over the 48 kHz
//            one (the gain reference lead).
// Deviations are against 48 kHz (the reference ruled for the String body,
// option (a)) and against 44.1 kHz (the probe's reference).
// ==============================================================================
namespace {

namespace BRD = Krate::TestSupport::BlockRateProbeDetail;

constexpr std::array<double, 6> kLocRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr int    kLocHits       = 16;
constexpr double kLocHitSeconds = 0.5;
constexpr float  kLocVelocity   = 0.8f;
constexpr int    kLocBlock      = 256;

// Power mean of several hits: the energy density of Hann frames of about
// 46 ms (half overlap, every frame of every hit summed), the mean energy per
// hit (sum x^2 / fs) and the mean hit peak.
struct LocPowerMean
{
    double              sr = 48000.0;
    std::size_t         n  = 2048;
    std::vector<double> window;
    double              windowPower = 1.0;
    BRD::Spectrum       spectrum;
    double              energySum = 0.0;
    double              peakDbSum = 0.0;
    int                 hits      = 0;

    explicit LocPowerMean(double rate)
        : sr(rate), n(BRD::pow2AtLeast(static_cast<std::size_t>(0.04 * rate)))
    {
        window.resize(n);
        windowPower = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            window[i] = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i)
                                             / static_cast<double>(n));
            windowPower += window[i] * window[i];
        }
        spectrum.df = sr / static_cast<double>(n);
        spectrum.energy.assign(n / 2 + 1, 0.0);
    }

    void addHit(const std::vector<float>& x)
    {
        std::vector<std::complex<double>> a(n);
        for (std::size_t start = 0; start < x.size(); start += n / 2)
        {
            for (std::size_t i = 0; i < n; ++i)
                a[i] = (start + i < x.size()) ? window[i] * static_cast<double>(x[start + i]) : 0.0;
            BRD::fftInPlace(a);
            for (std::size_t k = 1; k < n / 2; ++k)
                spectrum.energy[k] += 2.0 * std::norm(a[k]) / (windowPower * sr);
        }
        double e = 0.0;
        float  peak = 0.0f;
        for (const float s : x)
        {
            e += static_cast<double>(s) * static_cast<double>(s);
            peak = std::max(peak, std::abs(s));
        }
        energySum += e / sr;
        peakDbSum += BRD::toDb(static_cast<double>(peak));
        ++hits;
    }

    [[nodiscard]] double centroidHz() const { return BRD::centroidHz(spectrum); }
    [[nodiscard]] double levelDb() const
    {
        return 10.0 * std::log10(std::max(energySum / std::max(hits, 1), 1.0e-30));
    }
    [[nodiscard]] double peakDb() const { return peakDbSum / std::max(hits, 1); }
};

struct LocPad
{
    std::string          name;
    Membrum::PadConfig   cfg;
    int                  padIndex = 0;
};

// The 48 kHz String gain of `pad` (what StrikeNormTable's 48 kHz reference
// probe hands every rate), or the gain the voice measures at `sr`.
float locStringGain(const LocPad& pad, double sr, float velocity = kLocVelocity)
{
    auto v = std::make_unique<Membrum::DrumVoice>();
    v->prepare(sr, 0u);
    Membrum::applyPadConfigToVoice(*v, pad.cfg);
    v->setHitSeed(Membrum::hitNoiseSeed(pad.padIndex, 0u));
    v->noteOn(velocity);
    return v->lastStrikeConfigGain();
}

// `holdSeconds` < 0: no note-off within the hit.
LocPowerMean locVoiceHits(const LocPad& pad, double sr, float gain48, float velocity = kLocVelocity,
                          double holdSeconds = -1.0)
{
    LocPowerMean pm(sr);
    auto v = std::make_unique<Membrum::DrumVoice>();
    v->prepare(sr, 0u);
    Membrum::applyPadConfigToVoice(*v, pad.cfg);
    Membrum::RateReferenceLevels ref;
    ref.configGain = gain48;
    v->setReferenceRateLevels(ref);
    const auto len = static_cast<std::size_t>(std::lround(kLocHitSeconds * sr));
    std::vector<float> y(len);
    for (int k = 0; k < kLocHits; ++k)
    {
        v->setHitSeed(Membrum::hitNoiseSeed(pad.padIndex, static_cast<std::uint32_t>(k)));
        v->noteOn(velocity);
        const std::size_t hold = holdSeconds < 0.0 ? len
            : std::min(len, static_cast<std::size_t>(std::llround(holdSeconds * sr)));
        for (std::size_t off = 0; off < len;)
        {
            if (off == hold)
                v->noteOff();
            const std::size_t end = std::min({off + static_cast<std::size_t>(kLocBlock), len, off < hold ? hold : len});
            v->processBlock(y.data() + off, static_cast<int>(end - off));
            off = end;
        }
        pm.addHit(y);
    }
    return pm;
}

enum class LocStage { String, Burst, Exciter, HfFlat };

LocPowerMean locStringHits(const LocPad& pad, double sr, LocStage stage)
{
    LocPowerMean pm(sr);
    Membrum::VoiceCommonParams p{};
    p.material  = pad.cfg.material;
    p.size      = pad.cfg.size;
    p.decay     = pad.cfg.decay;
    p.strikePos = pad.cfg.strikePosition;
    p.level     = 1.0f;
    const auto r = Membrum::Bodies::StringMapper::map(p, 0.0f);
    const auto len = static_cast<std::size_t>(std::lround(kLocHitSeconds * sr));
    std::vector<float> y(len);
    Krate::DSP::ModalResonatorBank unused;
    auto body = std::make_unique<Membrum::StringBody>();
    body->prepare(sr, 0u);
    Membrum::ExciterBank ex;
    ex.prepare(sr, 0u);
    ex.setExciterType(pad.cfg.exciterType);
    ex.setMalletBodySizeHint(pad.cfg.size);
    ex.setFMRatio(pad.cfg.fmRatio);
    ex.setFeedbackAmount(pad.cfg.feedbackAmount);
    ex.setFrictionPressure(pad.cfg.frictionPressure);
    ex.setNoiseBurstContactMs(pad.cfg.noiseBurstDuration);
    for (int k = 0; k < kLocHits; ++k)
    {
        const std::uint32_t seed = Membrum::hitNoiseSeed(pad.padIndex, static_cast<std::uint32_t>(k));
        body->string_.silence();
        body->setHitSeed(seed);
        body->setNoteVelocity(stage == LocStage::Exciter ? 0.0f : kLocVelocity);
        body->configureForNoteOn(unused, p, 0.0f);
        if (stage == LocStage::HfFlat)
        {
            // The same note with the one-pole's HF target at the DC T60
            // (designOnePoleLossCoeff: a = 0), the same burst noise.
            body->string_.setHighFrequencyDecay(r.decayTime, Membrum::Bodies::StringMapper::kHfRefHz);
            body->string_.prepareVoice(body->hitSeed_);
            body->string_.noteOn(r.frequencyHz, kLocVelocity * Membrum::StringBody::kStringLoopHeadroom);
        }
        ex.reset();
        ex.setHitSeed(seed);
        ex.trigger(kLocVelocity);
        for (std::size_t i = 0; i < len; ++i)
        {
            const float e = ex.process(0.0f);
            y[i] = body->processSample(unused, stage == LocStage::Burst ? 0.0f : e);
        }
        pm.addHit(y);
    }
    return pm;
}

std::vector<LocPad> locStringPads()
{
    std::vector<LocPad> pads;
    {
        std::array<Membrum::PadConfig, Membrum::kNumPads> kit{};
        Membrum::DefaultKit::apply(kit);
        LocPad p;
        p.name     = "body-string (Side Stick 37)";
        p.padIndex = 37 - Membrum::kFirstDrumNote;
        p.cfg      = kit[static_cast<std::size_t>(p.padIndex)];
        p.cfg.exciterType = Membrum::ExciterType::Mallet;
        p.cfg.bodyModel   = Membrum::BodyModelType::String;
        pads.push_back(p);
    }
    for (int i = 0; i < static_cast<int>(Membrum::TestRig::kFactoryKits.size()); ++i)
    {
        const Membrum::TestRig::FactoryKit k = Membrum::TestRig::loadFactoryKit(i);
        REQUIRE(k.ok);
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        {
            LocPad p;
            Membrum::State::applyPadSnapshot(k.snap.pads[static_cast<std::size_t>(pad)], p.cfg);
            if (p.cfg.bodyModel != Membrum::BodyModelType::String)
                continue;
            p.name     = k.name + " " + std::to_string(pad + Membrum::kFirstDrumNote);
            p.padIndex = pad;
            pads.push_back(p);
            break;
        }
    }
    return pads;
}

double locPct(double v, double ref) { return ref > 0.0 ? 100.0 * (v - ref) / ref : 0.0; }

} // namespace

TEST_CASE("StringBody: rate drift localised by stage on 16-hit power means at six rates (T9.25)",
          "[string_body][rate-localisation]")
{
    const auto pads = locStringPads();
    REQUIRE(pads.size() >= 2);

    double bodyStringCentroid96 = 0.0;
    double bodyStringCentroid192 = 0.0;
    double bodyStringCentroid48 = 0.0;
    double bodyStringCentroid441 = 0.0;
    for (std::size_t pi = 0; pi < pads.size(); ++pi)
    {
        const LocPad& pad = pads[pi];
        const float gain48 = locStringGain(pad, Membrum::DrumVoice::kLevelReferenceRate);
        REQUIRE(gain48 > 0.0f);

        struct Row
        {
            double c[5]{};   // centroid: voice, string, burst, exciter, hf-flat
            double l[5]{};   // level dB (energy)
            double peakDb = 0.0;
            double gainDb = 0.0;
        };
        std::array<Row, kLocRates.size()> rows{};
        for (std::size_t ri = 0; ri < kLocRates.size(); ++ri)
        {
            const double sr = kLocRates[ri];
            const auto voice = locVoiceHits(pad, sr, gain48);
            rows[ri].c[0] = voice.centroidHz();
            rows[ri].l[0] = voice.levelDb();
            rows[ri].peakDb = voice.peakDb();
            const std::array<LocStage, 4> stages{LocStage::String, LocStage::Burst, LocStage::Exciter,
                                                 LocStage::HfFlat};
            for (std::size_t s = 0; s < stages.size(); ++s)
            {
                const auto pm = locStringHits(pad, sr, stages[s]);
                rows[ri].c[s + 1] = pm.centroidHz();
                rows[ri].l[s + 1] = pm.levelDb();
            }
            rows[ri].gainDb = 20.0 * std::log10(static_cast<double>(locStringGain(pad, sr)) / gain48);
        }

        std::string table = pad.name + " (exciter " + std::to_string(static_cast<int>(pad.cfg.exciterType))
                          + ", size " + BRD::fmt(pad.cfg.size, 3) + ", material " + BRD::fmt(pad.cfg.material, 3)
                          + ", decay " + BRD::fmt(pad.cfg.decay, 3) + ")\n"
                          + "  rate   | centroid % vs 48k / vs 44.1k: voice | string | burst | exciter | hf-flat"
                            " || level dB vs 48k: voice | string | burst | exciter | hf-flat || peak dB vs 48k"
                            " || gain(rate)/gain(48k) dB\n";
        constexpr std::size_t k48 = 1;
        for (std::size_t ri = 0; ri < kLocRates.size(); ++ri)
        {
            char line[512];
            const Row& r = rows[ri];
            const Row& a = rows[k48];
            const Row& b = rows[0];
            std::snprintf(line, sizeof(line),
                          "  %6.1fk | %+6.2f/%+6.2f | %+6.2f/%+6.2f | %+6.2f/%+6.2f | %+6.2f/%+6.2f | %+6.2f/%+6.2f"
                          " || %+5.2f | %+5.2f | %+5.2f | %+5.2f | %+5.2f || %+5.2f || %+5.2f\n",
                          kLocRates[ri] / 1000.0,
                          locPct(r.c[0], a.c[0]), locPct(r.c[0], b.c[0]), locPct(r.c[1], a.c[1]),
                          locPct(r.c[1], b.c[1]), locPct(r.c[2], a.c[2]), locPct(r.c[2], b.c[2]),
                          locPct(r.c[3], a.c[3]), locPct(r.c[3], b.c[3]), locPct(r.c[4], a.c[4]),
                          locPct(r.c[4], b.c[4]),
                          r.l[0] - a.l[0], r.l[1] - a.l[1], r.l[2] - a.l[2], r.l[3] - a.l[3], r.l[4] - a.l[4],
                          r.peakDb - a.peakDb, r.gainDb);
            table += line;
        }
        WARN(table);
        if (pi == 0)
        {
            bodyStringCentroid441 = rows[0].c[0];
            bodyStringCentroid48  = rows[1].c[0];
            bodyStringCentroid96  = rows[3].c[0];
            bodyStringCentroid192 = rows[5].c[0];
        }
    }

    // Ruling (a), 2026-12-11: the String body follows Membrum's 48 kHz, as
    // every other Membrum body (R12); bar B2 (centroid 5 %).
    INFO("body-string voice centroid 44.1 / 48 / 96 / 192 kHz: " << bodyStringCentroid441 << " / "
         << bodyStringCentroid48 << " / " << bodyStringCentroid96 << " / " << bodyStringCentroid192 << " Hz");
    CHECK(std::abs(locPct(bodyStringCentroid96, bodyStringCentroid48)) <= 5.0);
    CHECK(std::abs(locPct(bodyStringCentroid192, bodyStringCentroid48)) <= 5.0);
    // 44.1 kHz against 48 kHz read +8.47 % on the audited code: the burst
    // stage (WaveguideString::noteOn draws it natively at 44.1 kHz and
    // resamples that burst linearly above, writeReferenceBurst). Its fix
    // waits for the follow-up ruling; the block-rate baseline keeps the rows.
    WARN("body-string voice centroid 44.1k vs 48k: " << locPct(bodyStringCentroid441, bodyStringCentroid48) << " %");
}

// T9.25: the two held T7.5 lines (Drone and Sustain peak_db at 96 / 192 kHz,
// -1.01 / -0.96 dB against 44.1 kHz). Every String pad of the kit as the
// preset scenario plays it (velocity 0.55 + 0.15 (pad % 4), note-off after
// 70 ms), voice stage, mean hit peak at the six rates.
TEST_CASE("StringBody: Drone and Sustain String pads hit peaks at six rates (T9.25)",
          "[string_body][rate-localisation]")
{
    int droneIndex = -1;
    for (int i = 0; i < static_cast<int>(Membrum::TestRig::kFactoryKits.size()); ++i)
        if (std::string(Membrum::TestRig::kFactoryKits[static_cast<std::size_t>(i)].name) == "Drone and Sustain")
            droneIndex = i;
    REQUIRE(droneIndex >= 0);
    const Membrum::TestRig::FactoryKit k = Membrum::TestRig::loadFactoryKit(droneIndex);
    REQUIRE(k.ok);
    int stringPads = 0;
    std::string table = "Drone and Sustain String pads: mean hit peak dB vs 44.1k / vs 48k\n";
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        LocPad p;
        Membrum::State::applyPadSnapshot(k.snap.pads[static_cast<std::size_t>(pad)], p.cfg);
        if (p.cfg.bodyModel != Membrum::BodyModelType::String)
            continue;
        ++stringPads;
        p.padIndex = pad;
        const float velocity = 0.55f + 0.15f * static_cast<float>(pad % 4);
        const float gain48 = locStringGain(p, Membrum::DrumVoice::kLevelReferenceRate, velocity);
        REQUIRE(gain48 > 0.0f);
        std::array<double, kLocRates.size()> peak{};
        for (std::size_t ri = 0; ri < kLocRates.size(); ++ri)
            peak[ri] = locVoiceHits(p, kLocRates[ri], gain48, velocity, 0.07).peakDb();
        char line[256];
        std::snprintf(line, sizeof(line), "  pad %d (exciter %d, v %.2f):", pad + Membrum::kFirstDrumNote,
                      static_cast<int>(p.cfg.exciterType), static_cast<double>(velocity));
        table += line;
        for (std::size_t ri = 0; ri < kLocRates.size(); ++ri)
        {
            std::snprintf(line, sizeof(line), " %.1fk %+5.2f/%+5.2f", kLocRates[ri] / 1000.0, peak[ri] - peak[0],
                          peak[ri] - peak[1]);
            table += line;
        }
        table += "\n";
        for (const double v : peak)
            CHECK(v > -120.0);
    }
    WARN(table);
    CHECK(stringPads > 0);
}

}} // namespace KRATE_UNITY_ID
