// ==============================================================================
// MembraneBody contract tests (Phase 4 -- T048)
// ==============================================================================
// Contract invariants from body_contract.md §Test coverage requirements:
//   1. Allocation-free configureForNoteOn + processSample
//   2. Modal ratios within +/-2% of kMembraneRatios (SC-002)
//   3. Size sweep 0 -> 1 produces fundamental spanning >= 1 octave (US4-1)
//   4. Decay sweep 0 -> 1 produces RT60 >= 3x change (US4-2)
//   5. Finite output with all 6 exciters over 1 s (no NaN/Inf)
//   6. Sample-rate sweep {22050, 44100, 48000, 96000, 192000}
//   7. Mid-note body-switch deferral — no crash, no NaN
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "body_test_helpers.h"
#include "dsp/bodies/membrane_mapper.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_bank.h"
#include "dsp/exciter_type.h"
#include "dsp/membrane_modes.h"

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

TEST_CASE("MembraneBody: configureForNoteOn + processSample is allocation-free",
          "[membrum][body][membrane][alloc]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0);
    bank.setBodyModel(Membrum::BodyModelType::Membrane);

    {
        ::TestHelpers::AllocationScope scope;
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        for (int i = 0; i < 1024; ++i)
            (void)bank.processSample(i == 0 ? 1.0f : 0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

TEST_CASE("MembraneBody: modal ratios within 2% of kMembraneRatios (SC-002)",
          "[membrum][body][membrane][modes][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;
    auto params = makeDefaultParams();
    params.size = 0.6f;  // fundamental ~125 Hz (500*0.1^0.6 ≈ 125)

    std::vector<float> buf(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, params, kSR,
                   buf.data(), kN);

    // Find fundamental (mode 0). Expected f0 = 500 * 0.1^0.6 ≈ 125.9 Hz.
    const double expectedF0 = 500.0 * std::pow(0.1, 0.6);
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.7, expectedF0 * 1.3, 256);
    REQUIRE(measuredF0 == Approx(expectedF0).epsilon(0.05));

    // Verify a few higher Bessel ratios show up as peaks within +/-2% tolerance.
    const float tolerance = 0.02f;
    for (int k = 1; k <= 4; ++k)
    {
        const double expectedHz = measuredF0 * Membrum::kMembraneRatios[k];
        const double lo = expectedHz * (1.0 - tolerance * 1.5);
        const double hi = expectedHz * (1.0 + tolerance * 1.5);
        const double foundHz =
            findPeakFrequency(buf.data(), kN, kSR, lo, hi, 128);
        INFO("Mode " << k << " expected " << expectedHz << " found " << foundHz);
        CHECK(foundHz == Approx(expectedHz).epsilon(tolerance));
    }
}

TEST_CASE("MembraneBody: Size sweep covers >= 1 octave (US4-1)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 8192;

    Membrum::BodyBank bank;

    auto p0 = makeDefaultParams();
    p0.size = 0.0f;
    std::vector<float> buf0(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, p0, kSR,
                   buf0.data(), kN);
    const double expectedF0Size0 = 500.0;
    const double f0a = findPeakFrequency(
        buf0.data(), kN, kSR, 100.0, 1000.0, 256);

    auto p1 = makeDefaultParams();
    p1.size = 1.0f;
    std::vector<float> buf1(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, p1, kSR,
                   buf1.data(), kN);
    const double f0b = findPeakFrequency(
        buf1.data(), kN, kSR, 20.0, 200.0, 256);

    INFO("Size=0 f0≈" << f0a << " (expected " << expectedF0Size0 << ")"
         << "  Size=1 f0≈" << f0b);
    CHECK(f0a > 0.0);
    CHECK(f0b > 0.0);
    CHECK((f0a / f0b) >= 2.0);  // at least one octave
}

TEST_CASE("MembraneBody: Decay sweep produces >= 3x RT60 range (US4-2)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 2.0);

    Membrum::BodyBank bank;

    auto pLow = makeDefaultParams();
    pLow.decay = 0.0f;
    std::vector<float> bufLow(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, pLow, kSR,
                   bufLow.data(), kN);
    const float rt60Low = estimateRT60(bufLow.data(), kN, kSR);

    auto pHigh = makeDefaultParams();
    pHigh.decay = 1.0f;
    std::vector<float> bufHigh(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, pHigh, kSR,
                   bufHigh.data(), kN);
    const float rt60High = estimateRT60(bufHigh.data(), kN, kSR);

    INFO("RT60 low=" << rt60Low << " high=" << rt60High);
    REQUIRE(rt60Low > 0.0f);
    REQUIRE(rt60High > 0.0f);
    CHECK((rt60High / rt60Low) >= 3.0f);
}

TEST_CASE("MembraneBody: finite output across all exciters (SC-007)",
          "[membrum][body][membrane][finite]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR);  // 1 second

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
        bank.setBodyModel(Membrum::BodyModelType::Membrane);
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        excBank.trigger(0.8f);

        bool allFinite = true;
        float lastBody = 0.0f;
        for (int i = 0; i < kN; ++i)
        {
            const float exc  = excBank.process(lastBody);
            const float body = bank.processSample(exc);
            lastBody = body;
            if (!isFiniteSample(body))
            {
                allFinite = false;
                break;
            }
        }
        INFO("Exciter=" << static_cast<int>(et));
        CHECK(allFinite);
    }
}

TEST_CASE("MembraneBody: sample-rate sweep produces finite modal output",
          "[membrum][body][membrane][samplerate]")
{
    const double sampleRates[] = {22050.0, 44100.0, 48000.0, 96000.0, 192000.0};
    for (double sr : sampleRates)
    {
        const int kN = 4096;
        Membrum::BodyBank bank;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::Membrane,
                       makeDefaultParams(), sr, buf.data(), kN);

        bool allFinite = true;
        for (int i = 0; i < kN; ++i)
        {
            if (!isFiniteSample(buf[i])) { allFinite = false; break; }
        }
        INFO("sampleRate=" << sr);
        CHECK(allFinite);

        // Fundamental should be reasonable: f0 = 500 * 0.1^0.5 ≈ 158 Hz
        const double expectedF0 = 500.0 * std::pow(0.1, 0.5);
        const double measuredF0 = findPeakFrequency(
            buf.data(), kN, sr, expectedF0 * 0.5, expectedF0 * 2.0, 256);
        CHECK(measuredF0 > 0.0);
    }
}

TEST_CASE("MembraneBody: mid-note body switch deferred, no crash",
          "[membrum][body][membrane][deferred]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0u);
    bank.setBodyModel(Membrum::BodyModelType::Membrane);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);

    // Kick with impulse, start ringing.
    (void)bank.processSample(1.0f);

    // Request a body-model switch mid-note — should be deferred.
    bank.setBodyModel(Membrum::BodyModelType::Plate);
    CHECK(bank.getCurrentType() == Membrum::BodyModelType::Membrane);
    CHECK(bank.getPendingType() == Membrum::BodyModelType::Plate);

    bool allFinite = true;
    for (int i = 0; i < 1024; ++i)
    {
        const float s = bank.processSample(0.0f);
        if (!isFiniteSample(s)) { allFinite = false; break; }
    }
    CHECK(allFinite);
}

// ==============================================================================
// Phase 6 (T080 / US4-3): Strike Position changes spectral weighting (Bessel).
// ==============================================================================
TEST_CASE("MembraneBody: Strike Position sweep changes first-5 mode weights "
          "(US4-3 Bessel J_m)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;

    auto pA = makeDefaultParams();
    pA.size      = 0.5f;     // f0 ~ 158 Hz
    pA.decay     = 0.9f;
    pA.material  = 0.7f;
    pA.strikePos = 0.1f;     // near center -> m=0 modes strong
    std::vector<float> bufA(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, pA, kSR,
                   bufA.data(), kN);

    auto pB = pA;
    pB.strikePos = 0.85f;    // near edge -> higher-m modes relatively stronger
    std::vector<float> bufB(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::Membrane, pB, kSR,
                   bufB.data(), kN);

    // Probe the first 5 modal peaks at expected frequencies.
    const double f0 = 500.0 * std::pow(0.1, 0.5);
    const double peakFreqs[5] = {
        f0 * Membrum::kMembraneRatios[0],
        f0 * Membrum::kMembraneRatios[1],
        f0 * Membrum::kMembraneRatios[2],
        f0 * Membrum::kMembraneRatios[3],
        f0 * Membrum::kMembraneRatios[4],
    };

    float wA[5]{};
    float wB[5]{};
    REQUIRE(measureNormalizedPeakWeights(bufA.data(), kN, kSR,
                                         peakFreqs, 5, wA));
    REQUIRE(measureNormalizedPeakWeights(bufB.data(), kN, kSR,
                                         peakFreqs, 5, wB));

    const float dist = l1Distance(wA, wB, 5);
    INFO("Membrane strikePos L1 distance = " << dist);
    // The Bessel strike mapping must produce a clearly audible reweighting
    // (empirically ~0.4 for this sweep; require at least 0.15 headroom).
    CHECK(dist >= 0.15f);
}

// ==============================================================================
// Fix plan T4.18 (MB-011, MB-037): evaluateBesselJ converges over the whole
// strike range. The mapper evaluates J_m at x = j_mn * 0.9 * strikePos, up to
// 17.65 at strikePos 1.0, where a 21-term power series is truncated, not merely
// imprecise (mode 46 gave 0.533 against the true 0.176).
// ==============================================================================
namespace {

// Independent reference: the integral representation
//   J_m(x) = (1/pi) * integral_0^pi cos(m*tau - x*sin(tau)) dtau
// (Abramowitz & Stegun, Handbook of Mathematical Functions, 1964, eq. 9.1.21),
// 20000-point midpoint rule in double.
double besselJReference(int m, double x)
{
    constexpr int    kPoints = 20000;
    constexpr double kPi     = 3.14159265358979323846;
    const double     h       = kPi / kPoints;
    double           sum     = 0.0;
    for (int i = 0; i < kPoints; ++i)
    {
        const double tau = (static_cast<double>(i) + 0.5) * h;
        sum += std::cos(static_cast<double>(m) * tau - x * std::sin(tau));
    }
    return sum * h / kPi;
}

} // namespace

TEST_CASE("Membrane modes: evaluateBesselJ converges over the whole strike range (MB-011, MB-037)",
          "[membrum][body][membrane][BodyModes]")
{
    SECTION("(i) Abramowitz & Stegun Table 9.1 anchors within 1e-5")
    {
        // Typed from A&S Table 9.1 (J0, J1 at x = 1, 5, 10).
        CHECK(Membrum::evaluateBesselJ(0, 1.0f)  == Approx(0.7651976866).margin(1e-5));
        CHECK(Membrum::evaluateBesselJ(1, 1.0f)  == Approx(0.4400505857).margin(1e-5));
        CHECK(Membrum::evaluateBesselJ(0, 5.0f)  == Approx(-0.1775967713).margin(1e-5));
        CHECK(Membrum::evaluateBesselJ(1, 5.0f)  == Approx(-0.3275791376).margin(1e-5));
        CHECK(Membrum::evaluateBesselJ(0, 10.0f) == Approx(-0.2459357645).margin(1e-5));
        CHECK(Membrum::evaluateBesselJ(1, 10.0f) == Approx(0.0434727462).margin(1e-5));
    }

    SECTION("(ii) every tabulated j_mn is a zero of J_m")
    {
        for (std::size_t k = 0; k < Membrum::kMembraneBesselZeros.size(); ++k)
        {
            INFO("mode " << k << " m = " << Membrum::kMembraneBesselOrder[k]
                         << " j = " << Membrum::kMembraneBesselZeros[k]);
            CHECK(std::abs(Membrum::evaluateBesselJ(Membrum::kMembraneBesselOrder[k],
                                                    Membrum::kMembraneBesselZeros[k])) < 1e-4);
        }
    }

    SECTION("(iii) within 1e-3 of the integral reference at every mode and strike position")
    {
        constexpr std::array<float, 6> kStrikePositions{0.3f, 0.75f, 0.9f, 0.95f, 0.99f, 1.0f};
        for (const float s : kStrikePositions)
        {
            double worst     = 0.0;
            int    worstMode = -1;
            for (std::size_t k = 0; k < Membrum::kMembraneBesselZeros.size(); ++k)
            {
                const int   m = Membrum::kMembraneBesselOrder[k];
                const float x = Membrum::kMembraneBesselZeros[k] * 0.9f * s;
                const double err = std::abs(static_cast<double>(Membrum::evaluateBesselJ(m, x)) -
                                            besselJReference(m, static_cast<double>(x)));
                if (err > worst)
                {
                    worst     = err;
                    worstMode = static_cast<int>(k);
                }
            }
            INFO("strikePos " << s << ": worst |error| " << worst << " at mode " << worstMode);
            CHECK(worst < 1e-3);
        }
    }

    SECTION("(iv) mode 46 (m = 1) at strikePos 1.0 is 0.176, and no longer the loudest mode")
    {
        REQUIRE(Membrum::kMembraneBesselOrder[46] == 1);
        const float j46 = std::abs(
            Membrum::evaluateBesselJ(1, Membrum::kMembraneBesselZeros[46] * 0.9f * 1.0f));
        CHECK(j46 == Approx(0.176).margin(0.002));

        int   loudest      = -1;
        float loudestValue = -1.0f;
        for (std::size_t k = 0; k < Membrum::kMembraneBesselZeros.size(); ++k)
        {
            const float v = std::abs(Membrum::evaluateBesselJ(
                Membrum::kMembraneBesselOrder[k], Membrum::kMembraneBesselZeros[k] * 0.9f));
            if (v > loudestValue)
            {
                loudestValue = v;
                loudest      = static_cast<int>(k);
            }
        }
        INFO("loudest mode at strikePos 1.0: " << loudest << " |J| = " << loudestValue);
        CHECK(loudest != 46);
    }
}

// ==============================================================================
// Phase 6 (T080 / US4-4): Material sweep -> decay tilt changes monotonically.
// At low Material, high modes decay faster (spectral tilt darker over time).
// At high Material, modes decay more uniformly (less tilt).
// Metric: ratio of high-mode Goertzel magnitude / low-mode magnitude over a
// tail window. This ratio must INCREASE with Material.
// ==============================================================================
TEST_CASE("MembraneBody: Material sweep changes decay tilt monotonically (US4-4)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR);  // 1 second

    Membrum::BodyBank bank;

    auto base = makeDefaultParams();
    base.size      = 0.5f;       // f0 ~ 158 Hz
    base.decay     = 0.9f;
    base.strikePos = 0.37f;

    const double f0      = 500.0 * std::pow(0.1, 0.5);

    // The membrane mapper folds Material into the bank's stretch scalar
    // (stretch = material*0.3 at the unity modeStretch default), so a higher
    // Material also detunes the high modes upward via stiff-string
    // inharmonicity (audit §3-B widened B_max to 0.01). Measure each mode at
    // its ACTUAL stretch-warped frequency so this test isolates the
    // Material->brightness damping tilt it targets rather than tracking a fixed
    // (now stale) bin the mode has moved away from.
    auto warpedHz = [&](float materialVal, int idx) noexcept {
        const float stretch = std::clamp(materialVal * 0.3f, 0.0f, 1.0f);
        const double B = static_cast<double>(stretch) * stretch * 0.01;
        const double n = static_cast<double>(idx + 1);
        return f0 * static_cast<double>(Membrum::kMembraneRatios[idx])
               * std::sqrt(1.0 + B * n * n);
    };

    // Tail window: skip the first 100 ms (transient) and measure over 300 ms.
    const int tailStart  = static_cast<int>(kSR * 0.10);
    const int tailLength = static_cast<int>(kSR * 0.30);

    auto runAt = [&](float materialVal) {
        auto p = base;
        p.material = materialVal;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::Membrane, p, kSR,
                       buf.data(), kN);
        const double lowHz  = warpedHz(materialVal, 0);
        const double highHz = warpedHz(materialVal, 4);
        const float magLow =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, lowHz);
        const float magHigh =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, highHz);
        // Return high/low ratio. Low ratio => tail dominated by low modes =>
        // more tilt (dark). Higher ratio => flatter spectrum => less tilt.
        return magHigh / std::max(magLow, 1e-9f);
    };

    const float tiltLow  = runAt(0.0f);
    const float tiltHigh = runAt(1.0f);

    INFO("Membrane material-tilt ratio: low=" << tiltLow
         << " high=" << tiltHigh);
    REQUIRE(tiltLow > 0.0f);
    REQUIRE(tiltHigh > 0.0f);
    // Monotonic: high Material keeps more high-mode energy in the tail.
    CHECK(tiltHigh > tiltLow);
}

// ==============================================================================
// MB-200 / MB-246 (T4.17): Mode Scatter is an inharmonicity dither, not a
// doublet model. Law (ModalResonatorBank): f_k *= 1 + C * sin(k * kScatterD),
// C = scatter * 0.10, kScatterD = pi * (phi - 1) = 1.9416. Mode 0 (the (0,1)
// fundamental) never moves and no mode is added.
// ==============================================================================
TEST_CASE("MembraneBody: Mode Scatter detunes single partials and never moves (0,1) (MB-200, MB-246)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;

    auto measure = [&](float scatter, float& f0, float& f1, int& active) {
        Membrum::DrumVoice v;
        v.prepare(kSR, 256);
        v.setMaterial(0.0f);
        v.setSize(0.5f);
        v.setDecay(0.3f);
        v.setStrikePosition(0.3f);
        v.setLevel(0.8f);
        v.setAirLoading(0.0f);
        v.setModeScatter(scatter);
        v.setExciterType(Membrum::ExciterType::Mallet);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setTensionModAmt(0.0f);
        v.setNoiseLayerMix(0.0f);
        v.setClickLayerMix(0.0f);
        v.noteOn(1.0f);
        auto& bank = v.getBodyBankForTest().getSharedBank();
        f0     = bank.getModeFrequency(0);
        f1     = bank.getModeFrequency(1);
        active = bank.getNumActiveModes();
    };

    float f0Off = 0.0f, f1Off = 0.0f, f0On = 0.0f, f1On = 0.0f;
    int   nOff = 0, nOn = 0;
    measure(0.0f, f0Off, f1Off, nOff);
    measure(1.0f, f0On, f1On, nOn);

    CHECK(f0On == f0Off);   // (0,1) never moves
    CHECK(nOn == nOff);     // no mode is added: no doublet
    // 1 + 0.10 * sin(1.9416) = 1.0932 (typed from the documented law).
    CHECK(f1On / f1Off == Approx(1.0932).epsilon(0.001));
}

// ==============================================================================
// MB-201 (fix plan T4.16): membrane stiffness follows the stiff-membrane
// dispersion omega^2 = c^2 k^2 + kappa^2 k^4 (S. Bilbao, Numerical Sound
// Synthesis, Wiley 2009, ch. 11-12), so f_mn = f_ideal * sqrt(1 + beta j_mn^2):
// it grows with the mode's own wavenumber j_mn, not with its sorted index.
// Normalised to (0,1): f_k / (f_0 ratio_k) = sqrt(1 + Bm (ratio_k^2 - 1)),
// Bm = kMembraneStiffnessMax * material^2 at neutral Mode Stretch.
// Expected ratios are typed from the Bessel zeros of Abramowitz and Stegun,
// Handbook of Mathematical Functions, Table 9.5, not read from the code:
//   index 0  (0,1) j 2.4048    index 1  (1,1) j 3.8317
//   index 9  (5,1) j 8.7715    index 23 (4,3) j 14.3725
//   index 46 (1,6) j 19.6159
// (indices checked against kMembraneBesselOrder / kMembraneBesselRadial).
// kMembraneStiffnessMax is typed as 0.0050 (the plan's sizing: +3 % on (5,1)
// at material 1).
// ==============================================================================
TEST_CASE("MembraneMapper: stiffness follows the membrane wavenumber law (MB-201)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kStiffnessMax = 0.0050;
    constexpr double kJ01          = 2.4048;
    struct ModeRef { int index; double j; };
    constexpr std::array<ModeRef, 4> kModes{{
        {1, 3.8317}, {9, 8.7715}, {23, 14.3725}, {46, 19.6159}}};

    for (const float material : {0.0f, 0.5f, 1.0f})
    {
        auto p         = makeDefaultParams();
        p.material     = material;
        p.airLoading   = 0.0f;
        p.modeScatter  = 0.0f;
        p.decaySkew    = 0.0f;
        p.modeStretch  = 1.0f;   // neutral (T3.5 / T4.5)
        const auto r   = Membrum::Bodies::MembraneMapper::map(p, 0.0f);

        INFO("material " << material << " stretch " << r.stretch);
        // The bank's stiff-string warp is off at neutral Mode Stretch.
        CHECK(r.stretch == 0.0f);

        // Stiffness keeps the Size-derived (0,1) pitch.
        const double f0Expected = 500.0 * std::pow(0.1, static_cast<double>(p.size));
        CHECK(static_cast<double>(r.frequencies[0]) == Approx(f0Expected).epsilon(1e-6));

        const double m2 = static_cast<double>(material) * static_cast<double>(material);
        for (const auto& mode : kModes)
        {
            const double ratio    = mode.j / kJ01;
            const double measured = static_cast<double>(r.frequencies[mode.index]) /
                                    (static_cast<double>(r.frequencies[0]) * ratio);
            const double expected = std::sqrt(1.0 + kStiffnessMax * m2 * (ratio * ratio - 1.0));
            INFO("mode " << mode.index << " measured " << measured
                 << " expected " << expected);
            CHECK(measured == Approx(expected).epsilon(0.001));
        }
    }
}

// ==============================================================================
// Phase 6 (T080 / US4-5): Level = 0 -> DrumVoice output is silent.
// ==============================================================================
TEST_CASE("MembraneBody: DrumVoice with Level=0 produces silent output (US4-5)",
          "[membrum][body][membrane][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.25);  // 250 ms

    Membrum::DrumVoice voice;
    voice.prepare(kSR, 0u);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);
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
    INFO("Membrane Level=0 peakAbs=" << peakAbs);
    CHECK(allFinite);
    CHECK(peakAbs == 0.0f);
}

}} // namespace KRATE_UNITY_ID
