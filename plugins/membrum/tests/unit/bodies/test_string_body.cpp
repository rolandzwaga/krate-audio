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

#include <allocation_detector.h>
#include <reverb_metrics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using Catch::Approx;
using namespace membrum_body_tests;

TEST_CASE("StringBody: configureForNoteOn + processSample is allocation-free",
          "[membrum][body][string][alloc]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0);
    bank.setBodyModel(Membrum::BodyModelType::String);

    {
        TestHelpers::AllocationScope scope;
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
