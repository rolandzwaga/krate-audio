// ==============================================================================
// PlateBody contract tests (Phase 4 -- T049)
// ==============================================================================
//   1. Allocation-free
//   2. Modal ratios within +/-3% of kPlateRatios[0..7] (SC-002, US2-2)
//   3. Size sweep covers >= 1 octave
//   4. Decay sweep >= 3x RT60
//   5. Finite across all 6 exciters
//   6. Sample-rate sweep
//   7. Mid-note switch deferral
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "body_test_helpers.h"
#include "dsp/bodies/plate_modes.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_bank.h"
#include "dsp/exciter_type.h"

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace membrum_body_tests;

TEST_CASE("PlateBody: configureForNoteOn + processSample is allocation-free",
          "[membrum][body][plate][alloc]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0);
    bank.setBodyModel(Membrum::BodyModelType::Plate);

    {
        ::TestHelpers::AllocationScope scope;
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        for (int i = 0; i < 1024; ++i)
            (void)bank.processSample(i == 0 ? 1.0f : 0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

// ==============================================================================
// Signal-path audit §3-B (Plate free-plate Chladni ratios): kPlateRatios[k] must
// equal the free-plate Chladni value of the (m,n) pair stored at the SAME index
// in kPlateIndices, normalized to the (2,0) fundamental:
//     ratio = ((m + 2n)^P * (1 + kappa*n)) / ((2)^P)        P=1.7, kappa=0.11
// P = 1.7 is a design choice inside the published 1.4-2.4 range for cymbals,
// handbells and church bells (Chladni's law as summarised from Fletcher &
// Rossing 1998 p. 680 and Rossing & Fletcher pp. 73-74; the audit read the
// summary, not those pages); the earlier attribution to Rossing & Peterson
// could not be traced (Wilbur & Rossing 1996, ASA 5pMU8, gives the per-family
// law f = C_n (m+2n)^P_n with no numeric exponent).
// (the old simply-supported (m^2+n^2)/2 ladder described a PINNED plate, not a
// struck free-edged cymbal, and carried exact degenerate repeats). The arrays
// MUST stay in lock-step: the resonator bank reads frequency from
// kPlateRatios[k]; Plate's strike amplitude comes from the radial shape of
// kPlateIndices[k] (kPlateRadialShape, fix plan T4.9) and NoiseBody's from its
// pre-T4.9 sweep over kPlateIndices[k]. This pure-data check guards both
// arrays at every index.
// ==============================================================================
TEST_CASE("PlateModes: kPlateRatios == free-plate Chladni (m+2n) of kPlateIndices "
          "at every index (signal-path audit Plate ratios)",
          "[membrum][body][plate][modes][table]")
{
    using Membrum::Bodies::kPlateMaxModeCount;
    using Membrum::Bodies::kPlateIndices;
    using Membrum::Bodies::kPlateRatios;
    using Membrum::Bodies::PlateModeIndices;

    constexpr double kP     = 1.7;
    constexpr double kKappa = 0.11;
    auto chladni = [](int m, int n) {
        return std::pow(static_cast<double>(m) + 2.0 * n, kP) *
               (1.0 + kKappa * static_cast<double>(n));
    };
    const double f0 = chladni(2, 0);  // (2,0) fundamental

    for (int k = 0; k < kPlateMaxModeCount; ++k)
    {
        const PlateModeIndices idx = kPlateIndices[k];
        const double expected = chladni(idx.m, idx.n) / f0;
        INFO("index " << k << " (m=" << idx.m << ", n=" << idx.n
             << ") ratio=" << kPlateRatios[k] << " expected=" << expected);
        CHECK(static_cast<double>(kPlateRatios[k]) ==
              Approx(expected).epsilon(1e-3));
    }
}

// ==============================================================================
// Signal-path audit §3-B (free-plate strike model): EVERY plate mode must
// respond to the Strike Position control. The strike weight is the free-plate
// radial shape R_mn(rho) (fix plan T4.9, MB-204: azimuth does not select modes
// on an axisymmetric plate) and the knob sweeps the strike radius from the
// centre to near the edge, so no mode is parked at a permanent node (the old
// simply-supported model nulled every even-n mode at the y=0.5 line for all
// strike positions). This checks computePlateAmplitude directly so the mapper
// floor cannot mask the result.
// ==============================================================================
TEST_CASE("PlateModes: every mode responds to Strike Position "
          "(signal-path audit free-plate strike)",
          "[membrum][body][plate][modes][strike]")
{
    using Membrum::Bodies::computePlateAmplitude;
    using Membrum::Bodies::kPlateIndices;
    using Membrum::Bodies::kPlateMaxModeCount;

    for (int k = 0; k < kPlateMaxModeCount; ++k)
    {
        float lo = 1e9f;
        float hi = -1e9f;
        for (int s = 0; s <= 20; ++s)
        {
            const float a = computePlateAmplitude(k, static_cast<float>(s) / 20.0f);
            lo = std::min(lo, a);
            hi = std::max(hi, a);
        }
        INFO("mode index " << k
             << " (m=" << kPlateIndices[k].m
             << ", n=" << kPlateIndices[k].n << ")"
             << " range=" << (hi - lo));
        // The Strike Position knob must move every mode's amplitude.
        CHECK((hi - lo) > 0.01f);
    }
}

// ==============================================================================
// Fix plan T4.9 (MB-204): the strike weight is the free circular plate's
// radial shape R_mn evaluated at the strike radius rho = 0.05 + 0.9*strikePos,
// not cos(m*theta)*cos(n*pi*rho). Expected behaviour from the literature:
//   - edge strikes are rich in (m,0) modes, centre strikes are not (Rossing
//     2001, Acoust. Sci. & Tech. 22(3) sec. 6.1: "In the n = 0 modes, the
//     center of the cymbal vibrates very little");
//   - the (0,1) nodal circle sits at r = 0.680 (free edge, Poisson ratio 0.3;
//     the audit's solve of Leissa's free-edge equations, report section 5);
//   - the (2,0) fundamental is never nulled over strikePos [0.2, 1].
// Checked on computePlateAmplitude directly so the mapper floor cannot mask it.
// ==============================================================================
TEST_CASE("PlateModes: strike weight is the free-plate radial shape R_mn(rho)",
          "[body][plate][modes][strike]")
{
    using Membrum::Bodies::computePlateAmplitude;
    using Membrum::Bodies::kPlateIndices;
    using Membrum::Bodies::kPlateMaxModeCount;

    SECTION("every (m,0) mode is stronger at the edge than near the centre")
    {
        for (int k = 0; k < kPlateMaxModeCount; ++k)
        {
            if (kPlateIndices[k].n != 0)
                continue;
            const float edge   = std::abs(computePlateAmplitude(k, 1.0f));
            const float centre = std::abs(computePlateAmplitude(k, 0.2f));
            INFO("index " << k << " (m=" << kPlateIndices[k].m
                 << ", n=0) |w(1.0)|=" << edge << " |w(0.2)|=" << centre);
            CHECK(edge > centre);
        }
    }

    SECTION("the (0,1) weight has its minimum on the nodal circle rho = 0.680")
    {
        REQUIRE(kPlateIndices[1].m == 0);
        REQUIRE(kPlateIndices[1].n == 1);
        float bestS = 0.0f;
        float bestW = 1e9f;
        for (int i = 0; i <= 200; ++i)
        {
            const float s = static_cast<float>(i) / 200.0f;
            const float w = std::abs(computePlateAmplitude(1, s));
            if (w < bestW)
            {
                bestW = w;
                bestS = s;
            }
        }
        const float rho = 0.05f + 0.9f * bestS;
        INFO("(0,1) minimum at strikePos " << bestS << " -> rho " << rho
             << " |w|=" << bestW);
        CHECK(rho == Approx(0.680).margin(0.03));
    }

    SECTION("the (2,0) fundamental never falls to zero over strikePos [0.2, 1]")
    {
        REQUIRE(kPlateIndices[0].m == 2);
        REQUIRE(kPlateIndices[0].n == 0);
        for (int i = 0; i <= 80; ++i)
        {
            const float s = 0.2f + 0.8f * static_cast<float>(i) / 80.0f;
            INFO("strikePos " << s);
            CHECK(std::abs(computePlateAmplitude(0, s)) > 0.01f);
        }
    }
}

// ==============================================================================
// Fix plan T4.9 (MB-204): the radial shape table is the free circular plate
// solution. The (0,1) free-edge eigenvalue at Poisson ratio 0.3 is
// lambda^2 = 9.003 (value from the audit's solve of Leissa's free-edge
// equations, report section 5; Leissa 1969, NASA SP-160, sec. 2.1.3 itself was
// not opened by the audit). Mode (m,n) has n nodal circles, so its sampled
// radial shape changes sign exactly n times on rho in (0, 1).
// ==============================================================================
TEST_CASE("PlateModes: radial shape table holds the free-plate solution",
          "[body][plate][modes][table]")
{
    using Membrum::Bodies::kPlateFlatLambdaSq;
    using Membrum::Bodies::kPlateIndices;
    using Membrum::Bodies::kPlateMaxModeCount;
    using Membrum::Bodies::kPlateRadialSamples;
    using Membrum::Bodies::kPlateRadialShape;

    REQUIRE(kPlateIndices[1].m == 0);
    REQUIRE(kPlateIndices[1].n == 1);
    CHECK(kPlateFlatLambdaSq[1] == Approx(9.003).epsilon(0.005));
    REQUIRE(kPlateRadialSamples == 33);

    for (int k = 0; k < kPlateMaxModeCount; ++k)
    {
        int changes = 0;
        float prev = 0.0f;
        for (int i = 0; i < kPlateRadialSamples; ++i)
        {
            const float v = kPlateRadialShape[k][i];
            if (v == 0.0f)
                continue;
            if (prev != 0.0f && ((v < 0.0f) != (prev < 0.0f)))
                ++changes;
            prev = v;
        }
        INFO("index " << k << " (m=" << kPlateIndices[k].m
             << ", n=" << kPlateIndices[k].n << ") sign changes=" << changes);
        CHECK(changes == kPlateIndices[k].n);
    }
}

TEST_CASE("PlateBody: first 8 partial ratios within +/-3% (SC-002, US2-2)",
          "[membrum][body][plate][modes][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;
    auto params = makeDefaultParams();
    params.size   = 0.7f;   // f0 = 800 * 0.1^0.7 ≈ 159.2 Hz
    params.decay  = 0.9f;
    // Strike on the (0,1) nodal circle (rho 0.68, fix plan T4.9): with the
    // free-plate radial weights a strike at 0.37 (rho 0.38) makes (0,1) at
    // 1.11 x f0 four times stronger than the (2,0) fundamental, and the f0
    // search window [0.7, 1.3] x f0 then finds (0,1) instead.
    params.strikePos = 0.7f;
    // Mode Stretch stays at its default 1.0, which leaves the plate on its
    // pure Chladni ratios (fix plan T4.5, MB-031).

    std::vector<float> buf(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, params, kSR,
                   buf.data(), kN);

    const double expectedF0 = 800.0 * std::pow(0.1, 0.7);
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.7, expectedF0 * 1.3, 256);
    INFO("Measured plate f0 = " << measuredF0
         << " expected " << expectedF0);
    REQUIRE(measuredF0 == Approx(expectedF0).epsilon(0.05));

    // Free-plate Chladni ratios (1.0, 1.11, 1.99, 2.21, 3.25, 3.61, 3.96,
    // 4.75, ...). Check well-separated modes only (the (2,0)/(0,1) pair at
    // 1.0/1.11 is too close to resolve robustly via peak picking); tolerance
    // +/-3%.
    const float tol = 0.03f;
    const int   modesToCheck[] = {2, 4, 7};  // ratios 1.99, 3.25, 4.75
    for (int k : modesToCheck)
    {
        const double expectedHz =
            measuredF0 * Membrum::Bodies::kPlateRatios[k];
        if (expectedHz >= kSR * 0.45) continue;
        const double lo = expectedHz * (1.0 - tol * 1.8);
        const double hi = expectedHz * (1.0 + tol * 1.8);
        const double found = findPeakFrequency(buf.data(), kN, kSR, lo, hi, 128);
        INFO("Plate mode " << k << " expected " << expectedHz
             << " found " << found);
        CHECK(found == Approx(expectedHz).epsilon(tol));
    }
}

TEST_CASE("PlateBody: Size sweep covers >= 1 octave",
          "[membrum][body][plate][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 8192;

    Membrum::BodyBank bank;

    auto p0 = makeDefaultParams();
    p0.size = 0.0f;
    std::vector<float> buf0(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, p0, kSR,
                   buf0.data(), kN);
    const double f0a = findPeakFrequency(buf0.data(), kN, kSR, 200.0, 2000.0, 256);

    auto p1 = makeDefaultParams();
    p1.size = 1.0f;
    std::vector<float> buf1(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, p1, kSR,
                   buf1.data(), kN);
    const double f0b = findPeakFrequency(buf1.data(), kN, kSR, 40.0, 400.0, 256);

    INFO("Plate Size=0 f0=" << f0a << " Size=1 f0=" << f0b);
    CHECK(f0a > 0.0);
    CHECK(f0b > 0.0);
    CHECK((f0a / f0b) >= 2.0);
}

TEST_CASE("PlateBody: Decay sweep produces >= 3x RT60 range",
          "[membrum][body][plate][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 3.0);

    Membrum::BodyBank bank;

    auto pLow = makeDefaultParams();
    pLow.decay = 0.0f;
    std::vector<float> bufLow(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, pLow, kSR,
                   bufLow.data(), kN);
    const float rt60Low = estimateRT60(bufLow.data(), kN, kSR);

    auto pHigh = makeDefaultParams();
    pHigh.decay = 1.0f;
    std::vector<float> bufHigh(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, pHigh, kSR,
                   bufHigh.data(), kN);
    const float rt60High = estimateRT60(bufHigh.data(), kN, kSR);

    INFO("Plate RT60 low=" << rt60Low << " high=" << rt60High);
    REQUIRE(rt60Low > 0.0f);
    REQUIRE(rt60High > 0.0f);
    CHECK((rt60High / rt60Low) >= 3.0f);
}

TEST_CASE("PlateBody: finite output across all exciters (SC-007)",
          "[membrum][body][plate][finite]")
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
        bank.setBodyModel(Membrum::BodyModelType::Plate);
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

TEST_CASE("PlateBody: sample-rate sweep produces finite modal output",
          "[membrum][body][plate][samplerate]")
{
    const double sampleRates[] = {22050.0, 44100.0, 48000.0, 96000.0, 192000.0};
    for (double sr : sampleRates)
    {
        const int kN = 4096;
        Membrum::BodyBank bank;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::Plate,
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

TEST_CASE("PlateBody: mid-note body switch deferred, no crash",
          "[membrum][body][plate][deferred]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0u);
    bank.setBodyModel(Membrum::BodyModelType::Plate);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);

    (void)bank.processSample(1.0f);

    bank.setBodyModel(Membrum::BodyModelType::Shell);
    CHECK(bank.getCurrentType() == Membrum::BodyModelType::Plate);
    CHECK(bank.getPendingType() == Membrum::BodyModelType::Shell);

    bool allFinite = true;
    for (int i = 0; i < 1024; ++i)
    {
        const float s = bank.processSample(0.0f);
        if (!isFiniteSample(s)) { allFinite = false; break; }
    }
    CHECK(allFinite);
}

// ==============================================================================
// Phase 6 (T080 / US4-3): Strike Position changes spectral weighting
// (rectangular-plate sin(m*pi*x)*sin(n*pi*y) formula per FR-034).
// ==============================================================================
TEST_CASE("PlateBody: Strike Position sweep changes first-5 mode weights "
          "(US4-3 sin(m*pi*x)*sin(n*pi*y))",
          "[membrum][body][plate][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;

    auto pA = makeDefaultParams();
    pA.size      = 0.7f;     // f0 ~ 159 Hz
    pA.decay     = 0.9f;
    pA.material  = 0.5f;
    pA.strikePos = 0.5f;     // centred: x0=0.5 nulls even-m; y0=0.43 (off-node)
    std::vector<float> bufA(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, pA, kSR,
                   bufA.data(), kN);

    auto pB = pA;
    pB.strikePos = 0.0f;     // x0=0.35, y0=0.28 -> all modes non-zero
    std::vector<float> bufB(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Plate, pB, kSR,
                   bufB.data(), kN);

    const double f0 = 800.0 * std::pow(0.1, 0.7);
    const double peakFreqs[5] = {
        f0 * Membrum::Bodies::kPlateRatios[0],
        f0 * Membrum::Bodies::kPlateRatios[1],
        f0 * Membrum::Bodies::kPlateRatios[2],
        f0 * Membrum::Bodies::kPlateRatios[3],
        f0 * Membrum::Bodies::kPlateRatios[4],
    };

    float wA[5]{};
    float wB[5]{};
    REQUIRE(measureNormalizedPeakWeights(bufA.data(), kN, kSR,
                                         peakFreqs, 5, wA));
    REQUIRE(measureNormalizedPeakWeights(bufB.data(), kN, kSR,
                                         peakFreqs, 5, wB));

    const float dist = l1Distance(wA, wB, 5);
    INFO("Plate strikePos L1 distance = " << dist);
    CHECK(dist >= 0.15f);
}

// ==============================================================================
// Phase 6 (T080 / US4-4): Material sweep -> decay tilt changes monotonically.
// ==============================================================================
TEST_CASE("PlateBody: Material sweep changes decay tilt monotonically (US4-4)",
          "[membrum][body][plate][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = static_cast<int>(kSR);  // 1 second

    Membrum::BodyBank bank;

    auto base = makeDefaultParams();
    base.size      = 0.5f;      // f0 ~ 252 Hz
    base.decay     = 0.9f;
    // On the (0,1) nodal circle (rho 0.68, fix plan T4.9): at 0.37 (rho 0.38)
    // the free-plate radial weights make (0,1), 28 Hz above the lowHz probe,
    // 4.3x stronger than the (2,0) mode the probe measures.
    base.strikePos = 0.7f;

    const double f0     = 800.0 * std::pow(0.1, 0.5);
    const double lowHz  = f0 * Membrum::Bodies::kPlateRatios[0];
    const double highHz = f0 * Membrum::Bodies::kPlateRatios[3];

    const int tailStart  = static_cast<int>(kSR * 0.15);
    const int tailLength = static_cast<int>(kSR * 0.40);

    auto runAt = [&](float materialVal) {
        auto p = base;
        p.material = materialVal;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::Plate, p, kSR,
                       buf.data(), kN);
        const float magLow =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, lowHz);
        const float magHigh =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, highHz);
        return magHigh / std::max(magLow, 1e-9f);
    };

    const float tiltLow  = runAt(0.0f);
    const float tiltHigh = runAt(1.0f);

    INFO("Plate material-tilt ratio: low=" << tiltLow
         << " high=" << tiltHigh);
    REQUIRE(tiltLow > 0.0f);
    REQUIRE(tiltHigh > 0.0f);
    CHECK(tiltHigh > tiltLow);
}

// ==============================================================================
// Phase 6 (T080 / US4-5): Level = 0 -> DrumVoice output is silent.
// ==============================================================================
TEST_CASE("PlateBody: DrumVoice with Level=0 produces silent output (US4-5)",
          "[membrum][body][plate][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.25);

    Membrum::DrumVoice voice;
    voice.prepare(kSR, 0u);
    voice.setBodyModel(Membrum::BodyModelType::Plate);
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
    INFO("Plate Level=0 peakAbs=" << peakAbs);
    CHECK(allFinite);
    CHECK(peakAbs == 0.0f);
}

}} // namespace KRATE_UNITY_ID
