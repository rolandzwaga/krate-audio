// ==============================================================================
// NoiseBody contract tests (Phase 4 -- T053)
// ==============================================================================
// Plus: (8) hybrid modal + noise output -- verify BOTH a modal peak and
//           broadband noise energy are present (US2-6).
//       (9) modal layer uses plate ratios at kModeCount entries within +/-3%.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "body_test_helpers.h"
#include "dsp/bodies/noise_body.h"
#include "dsp/bodies/plate_modes.h"
#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_bank.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config_apply.h"

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace membrum_body_tests;

TEST_CASE("NoiseBody: configureForNoteOn + processSample is allocation-free",
          "[membrum][body][noise][alloc]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0);
    bank.setBodyModel(Membrum::BodyModelType::NoiseBody);

    {
        ::TestHelpers::AllocationScope scope;
        bank.configureForNoteOn(makeDefaultParams(), 160.0f);
        for (int i = 0; i < 1024; ++i)
            (void)bank.processSample(i == 0 ? 1.0f : 0.0f);
        CHECK(scope.getAllocationCount() == 0);
    }
}

TEST_CASE("NoiseBody: output is hybrid modal + noise (US2-6)",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;
    auto params = makeDefaultParams();
    params.size     = 0.7f;  // f0 = 1500 * 0.1^0.7 ≈ 298.7
    params.decay    = 0.9f;
    params.material = 0.5f;

    std::vector<float> buf(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, params, kSR,
                   buf.data(), kN);

    const double expectedF0 = 1500.0 * std::pow(0.1, 0.7);
    // Window [0.7, 1.05] x f0: since fix plan T4.11 NoiseBody strikes with the
    // free-plate radial shape (computePlateAmplitude), which at this strike
    // position weights the (0,1) mode at 1.11 x f0 above the (2,0) mode at f0;
    // the old [0.7, 1.3] window then found the 1.11 partial. Tolerance kept.
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.7, expectedF0 * 1.05, 256);
    INFO("NoiseBody modal peak expected " << expectedF0
         << " measured " << measuredF0);
    // Modal peak should be present (hybrid).
    REQUIRE(measuredF0 == Approx(expectedF0).epsilon(0.08));

    // Measure RMS outside the modal-peak neighborhood to verify noise-floor
    // (broadband energy) presence. Skip the first ~100 samples (transient).
    double sumSq = 0.0;
    int    count = 0;
    for (int i = 200; i < kN; ++i)
    {
        sumSq += static_cast<double>(buf[i]) * static_cast<double>(buf[i]);
        ++count;
    }
    const float rms = static_cast<float>(std::sqrt(sumSq / std::max(1, count)));
    INFO("NoiseBody RMS (post-transient) = " << rms);
    REQUIRE(rms > 0.0f);  // hybrid: non-zero tail energy

    bool allFinite = true;
    for (int i = 0; i < kN; ++i)
    {
        if (!isFiniteSample(buf[i])) { allFinite = false; break; }
    }
    CHECK(allFinite);
}

TEST_CASE("NoiseBody: modal layer uses plate ratios within +/-3%",
          "[membrum][body][noise][modes][BodyModes]")
{
    constexpr double kSR = 96000.0;
    constexpr int    kN  = 32768;

    Membrum::BodyBank bank;
    auto params = makeDefaultParams();
    params.size      = 0.7f;  // f0 = 1500 * 0.1^0.7 ≈ 298.7
    params.decay     = 0.95f;
    // Strike near the edge (rho = 0.86): since fix plan T4.11 NoiseBody strikes
    // with the free-plate radial shape (computePlateAmplitude), and at the old
    // 0.37 (rho = 0.38) modes 2 and 4 sit near their nodal circles (weights
    // 0.23 and 0.13 against 2.13 for mode 3), so their peaks drowned in the
    // noise layer. At 0.9 modes 0, 2 and 4 weigh 1.81, 1.84 and 1.84.
    params.strikePos = 0.9f;

    std::vector<float> buf(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, params, kSR,
                   buf.data(), kN);

    const double expectedF0 = 1500.0 * std::pow(0.1, 0.7);
    const double measuredF0 = findPeakFrequency(
        buf.data(), kN, kSR, expectedF0 * 0.7, expectedF0 * 1.3, 256);
    REQUIRE(measuredF0 == Approx(expectedF0).epsilon(0.08));

    const float tol = 0.03f;
    // Free-plate Chladni ratios; check well-separated modes (index 2 -> 1.99,
    // index 4 -> 3.25) -- the low (2,0)/(0,1) pair at 1.0/1.11 is too close to
    // resolve robustly in NoiseBody's residual-rich spectrum.
    for (int k : {2, 4})
    {
        const double expectedHz =
            measuredF0 * Membrum::Bodies::kPlateRatios[k];
        if (expectedHz >= kSR * 0.45) continue;
        const double lo = expectedHz * (1.0 - tol * 2.0);
        const double hi = expectedHz * (1.0 + tol * 2.0);
        const double found = findPeakFrequency(buf.data(), kN, kSR, lo, hi, 128);
        INFO("NoiseBody plate mode " << k << " expected " << expectedHz
             << " found " << found);
        CHECK(found == Approx(expectedHz).epsilon(tol));
    }
}

TEST_CASE("NoiseBody: Size sweep covers >= 1 octave",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = 8192;

    Membrum::BodyBank bank;

    auto p0 = makeDefaultParams();
    p0.size = 0.0f;
    std::vector<float> buf0(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, p0, kSR,
                   buf0.data(), kN);
    const double f0a = findPeakFrequency(buf0.data(), kN, kSR, 300.0, 3000.0, 256);

    auto p1 = makeDefaultParams();
    p1.size = 1.0f;
    std::vector<float> buf1(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, p1, kSR,
                   buf1.data(), kN);
    const double f0b = findPeakFrequency(buf1.data(), kN, kSR, 50.0, 500.0, 256);

    INFO("NoiseBody Size=0 peak=" << f0a << " Size=1 peak=" << f0b);
    CHECK(f0a > 0.0);
    CHECK(f0b > 0.0);
    CHECK((f0a / f0b) >= 2.0);
}

TEST_CASE("NoiseBody: Decay sweep produces >= 3x RT60 range",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 3.0);

    Membrum::BodyBank bank;

    auto pLow = makeDefaultParams();
    pLow.decay = 0.0f;
    std::vector<float> bufLow(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, pLow, kSR,
                   bufLow.data(), kN);
    const float rt60Low = estimateRT60(bufLow.data(), kN, kSR);

    auto pHigh = makeDefaultParams();
    pHigh.decay = 1.0f;
    std::vector<float> bufHigh(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, pHigh, kSR,
                   bufHigh.data(), kN);
    const float rt60High = estimateRT60(bufHigh.data(), kN, kSR);

    INFO("NoiseBody RT60 low=" << rt60Low << " high=" << rt60High);
    REQUIRE(rt60Low > 0.0f);
    REQUIRE(rt60High > 0.0f);
    CHECK((rt60High / rt60Low) >= 3.0f);
}

// Phase 2 (CRASH-REDESIGN-PLAN.md): the internal noise "sizzle" wash decay
// rides the modal lowest-mode T60 for LONG-decay bodies (cymbals), so the noise
// bed and the modal skeleton die together instead of a ~90 ms bed under a
// multi-second ring. Short-decay bodies (hats/toms, decay <= 0.5) are unchanged
// (bit-identical), so the wash never balloons under a tight instrument.
TEST_CASE("NoiseBody: crash wash decay tracks the long modal ring",
          "[membrum][body][noise][wash]")
{
    // Crash-like: long decay + explicit long low b1 + f^2 HF damping.
    auto crash = makeDefaultParams();
    crash.size          = 0.3f;
    crash.decay         = 0.8f;
    crash.bodyDampingB1 = 0.020f;   // b1 ~ 1.2 s^-1 -> long low ring
    crash.bodyDampingB3 = 0.00006f;
    const auto rCrash = Membrum::Bodies::NoiseBodyMapper::map(crash, 0.0f);
    INFO("crash noiseDecayMs=" << rCrash.noiseDecayMs);
    // Long, wash-scale (not the old fixed ~113 ms), and bounded below the clamp.
    CHECK(rCrash.noiseDecayMs > 1200.0f);
    CHECK(rCrash.noiseDecayMs <= 3000.0f);

    // Closed-hat-like: short decay, no explicit damping (legacy path). The wash
    // must stay tight -- decay <= 0.5 keeps the pre-Phase-2 short formula.
    auto hat = makeDefaultParams();
    hat.size  = 0.15f;
    hat.decay = 0.1f;
    const auto rHat = Membrum::Bodies::NoiseBodyMapper::map(hat, 0.0f);
    INFO("hat noiseDecayMs=" << rHat.noiseDecayMs);
    CHECK(rHat.noiseDecayMs <= 80.0f);
}

TEST_CASE("NoiseBody: finite output across all exciters",
          "[membrum][body][noise][finite]")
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
        bank.setBodyModel(Membrum::BodyModelType::NoiseBody);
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

TEST_CASE("NoiseBody: sample-rate sweep produces finite output",
          "[membrum][body][noise][samplerate]")
{
    const double sampleRates[] = {22050.0, 44100.0, 48000.0, 96000.0, 192000.0};
    for (double sr : sampleRates)
    {
        const int kN = 4096;
        Membrum::BodyBank bank;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody,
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

TEST_CASE("NoiseBody: mid-note body switch deferred, no crash",
          "[membrum][body][noise][deferred]")
{
    Membrum::BodyBank bank;
    bank.prepare(44100.0, 0u);
    bank.setBodyModel(Membrum::BodyModelType::NoiseBody);
    bank.configureForNoteOn(makeDefaultParams(), 160.0f);

    (void)bank.processSample(1.0f);

    bank.setBodyModel(Membrum::BodyModelType::Plate);
    CHECK(bank.getCurrentType() == Membrum::BodyModelType::NoiseBody);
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
// Phase 6 (T080 / US4-3): Strike Position changes spectral weighting
// (modal layer uses plate sin(m*pi*x)*sin(n*pi*y) formula).
// ==============================================================================
TEST_CASE("NoiseBody: Strike Position sweep changes first-5 mode weights "
          "(US4-3 plate formula)",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 96000.0;
    constexpr int    kN  = 16384;

    Membrum::BodyBank bank;

    auto pA = makeDefaultParams();
    pA.size      = 0.7f;     // f0 ~ 299 Hz
    pA.decay     = 0.95f;
    pA.material  = 0.5f;
    pA.strikePos = 0.5f;     // mid strike point (radius+azimuth)
    std::vector<float> bufA(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, pA, kSR,
                   bufA.data(), kN);

    auto pB = pA;
    pB.strikePos = 0.0f;     // edge / on-axis strike point
    std::vector<float> bufB(kN, 0.0f);
    runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, pB, kSR,
                   bufB.data(), kN);

    const double f0 = 1500.0 * std::pow(0.1, 0.7);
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
    INFO("NoiseBody strikePos L1 distance = " << dist);
    CHECK(dist >= 0.10f);
}

// ==============================================================================
// Phase 6 (T080 / US4-4): Material sweep -> decay tilt changes monotonically.
// ==============================================================================
TEST_CASE("NoiseBody: Material sweep changes decay tilt monotonically (US4-4)",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 48000.0;
    constexpr int    kN  = static_cast<int>(kSR);  // 1 second

    Membrum::BodyBank bank;

    auto base = makeDefaultParams();
    base.size      = 0.7f;       // f0 ~ 299 Hz
    base.decay     = 0.9f;
    base.strikePos = 0.37f;

    const double f0     = 1500.0 * std::pow(0.1, 0.7);
    const double lowHz  = f0 * Membrum::Bodies::kPlateRatios[0];
    const double highHz = f0 * Membrum::Bodies::kPlateRatios[3];

    const int tailStart  = static_cast<int>(kSR * 0.15);
    const int tailLength = static_cast<int>(kSR * 0.40);

    auto runAt = [&](float materialVal) {
        auto p = base;
        p.material = materialVal;
        std::vector<float> buf(kN, 0.0f);
        runBodyImpulse(bank, Membrum::BodyModelType::NoiseBody, p, kSR,
                       buf.data(), kN);
        const float magLow =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, lowHz);
        const float magHigh =
            goertzelWindowMag(buf.data(), tailStart, tailLength, kSR, highHz);
        return magHigh / std::max(magLow, 1e-9f);
    };

    const float tiltLow  = runAt(0.0f);
    const float tiltHigh = runAt(1.0f);

    INFO("NoiseBody material-tilt ratio: low=" << tiltLow
         << " high=" << tiltHigh);
    REQUIRE(tiltLow > 0.0f);
    REQUIRE(tiltHigh > 0.0f);
    CHECK(tiltHigh > tiltLow);
}

// ==============================================================================
// Phase 6 (T080 / US4-5): Level = 0 -> DrumVoice output is silent.
// ==============================================================================
TEST_CASE("NoiseBody: DrumVoice with Level=0 produces silent output (US4-5)",
          "[membrum][body][noise][BodyModes]")
{
    constexpr double kSR = 44100.0;
    constexpr int    kN  = static_cast<int>(kSR * 0.25);

    Membrum::DrumVoice voice;
    voice.prepare(kSR, 0u);
    voice.setBodyModel(Membrum::BodyModelType::NoiseBody);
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
    INFO("NoiseBody Level=0 peakAbs=" << peakAbs);
    CHECK(allFinite);
    CHECK(peakAbs == 0.0f);
}

// ==============================================================================
// Fix plan T4.11 (MB-213): the mode cloud stays inside the audible band, and is
// the same installed set, at every sample rate; each pad picks its cloud
// (Noise Cloud: Sparse = the 1500 Hz law, Dense = the 250 Hz law; user ruling
// 2026-11-25 (C)). MB-215's time-evolution case went to T4.24 as the probe
// specs/membrum-audit/probes/noisebody_time_evolution_probe.cpp.txt.
// ==============================================================================
namespace {

std::unique_ptr<Membrum::DrumVoice> defaultKitVoice(Membrum::DrumTemplate tmpl,
                                                    double sampleRate)
{
    Membrum::PadConfig cfg{};
    Membrum::DefaultKit::applyTemplate(cfg, tmpl);
    auto v = std::make_unique<Membrum::DrumVoice>();
    v->prepare(sampleRate, 0u);
    Membrum::applyPadConfigToVoice(*v, cfg);
    return v;
}

// Median spacing (Hz) between the bank's installed mode frequencies in [lo, hi].
double medianInstalledGapHz(const Krate::DSP::ModalResonatorBank& bank,
                            double lo, double hi)
{
    std::vector<double> f;
    for (int k = 0; k < Krate::DSP::ModalResonatorBank::kMaxModes; ++k)
    {
        const double hz = bank.getModeFrequency(k);
        if (hz >= lo && hz <= hi)
            f.push_back(hz);
    }
    std::sort(f.begin(), f.end());
    std::vector<double> gaps;
    for (size_t i = 1; i < f.size(); ++i)
        gaps.push_back(f[i] - f[i - 1]);
    if (gaps.empty())
        return 1.0e9;
    std::sort(gaps.begin(), gaps.end());
    const size_t m = gaps.size() / 2;
    return (gaps.size() % 2 != 0) ? gaps[m] : 0.5 * (gaps[m - 1] + gaps[m]);
}

} // namespace

TEST_CASE("NoiseBody: default Hat and Cymbal keep a dense in-band cloud at every sample rate",
          "[body][noise_body][density]")
{
    const Membrum::DrumTemplate tmpls[] = {Membrum::DrumTemplate::Hat,
                                           Membrum::DrumTemplate::Cymbal};
    const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    for (auto tmpl : tmpls)
    {
        int countAtFirstRate = -1;
        for (double sr : rates)
        {
            auto v = defaultKitVoice(tmpl, sr);
            v->noteOn(1.0f);
            const auto& bank = v->bodyBank().getSharedBank();
            const int count = bank.getNumActiveModes();
            const double gap = medianInstalledGapHz(bank, 2000.0, 10000.0);
            INFO((tmpl == Membrum::DrumTemplate::Hat ? "Hat" : "Cymbal")
                 << " at " << sr << " Hz: " << count
                 << " active modes, median 2-10 kHz gap " << gap << " Hz");
            CHECK(count >= 56);
            CHECK(gap < 300.0);
            if (countAtFirstRate < 0)
                countAtFirstRate = count;
            CHECK(count == countAtFirstRate);
        }
    }
}

TEST_CASE("NoiseBodyMapper: no installed mode exceeds the audible ceiling",
          "[body][noise_body][density]")
{
    // Both clouds; the bound pins the mapper's copy of the bank's stretch and
    // scatter warps (NoiseBodyMapper::kStretchBMax / kScatterMax).
    for (float cloud : {0.0f, 1.0f})
        for (float size : {0.0f, 0.5f, 1.0f})
            for (float stretch : {0.5f, 1.0f, 1.4f, 2.0f})
                for (float scatter : {0.0f, 0.5f, 1.0f})
                {
                    Membrum::BodyBank bank;
                    bank.prepare(192000.0, 0u);
                    bank.setBodyModel(Membrum::BodyModelType::NoiseBody);
                    auto p = makeDefaultParams();
                    p.noiseCloud  = cloud;
                    p.size        = size;
                    p.modeStretch = stretch;
                    p.modeScatter = scatter;
                    bank.configureForNoteOn(p, 0.0f);
                    float highest = 0.0f;
                    const auto& sb = bank.getSharedBank();
                    for (int k = 0; k < Krate::DSP::ModalResonatorBank::kMaxModes; ++k)
                        highest = std::max(highest, sb.getModeFrequency(k));
                    INFO("cloud " << cloud << " size " << size << " stretch " << stretch
                         << " scatter " << scatter << ": highest installed mode "
                         << highest << " Hz");
                    CHECK(highest > 0.0f);
                    CHECK(highest <= 19000.0f);
                }
}

TEST_CASE("NoiseBody: Noise Cloud selects the 1500 Hz or the 250 Hz mode cloud",
          "[body][noise_body][density]")
{
    // The pad's Noise Cloud reaches the bank: mode 0 sits at f0 (Mode Stretch
    // 1.0 adds no stretch warp since fix plan T4.5; makeDefaultParams, scatter
    // 0), and the Sparse cloud is the sparser one. At the default hat's size
    // 0.15 the Sparse cloud's 19 kHz ceiling cuts its table (at size 0.5 both
    // clouds now install all 64 modes). Expected f0 typed from the laws at
    // size 0.15: 1500 x 0.1^0.15 = 1061.919 Hz, 250 x 0.1^0.15 = 176.986 Hz.
    int counts[2] = {0, 0};
    for (int dense = 0; dense < 2; ++dense)
    {
        Membrum::BodyBank bank;
        bank.prepare(48000.0, 0u);
        bank.setBodyModel(Membrum::BodyModelType::NoiseBody);
        auto p = makeDefaultParams();
        p.noiseCloud = dense != 0 ? 1.0f : 0.0f;
        p.size       = 0.15f;
        bank.configureForNoteOn(p, 0.0f);
        const auto& sb = bank.getSharedBank();
        const double expected = dense != 0 ? 176.986 : 1061.919;
        INFO("cloud " << dense << ": mode 0 " << sb.getModeFrequency(0) << " Hz, "
             << sb.getNumActiveModes() << " modes");
        CHECK(sb.getModeFrequency(0) == Approx(expected).epsilon(1e-4));
        counts[dense] = sb.getNumActiveModes();
    }
    CHECK(counts[1] > counts[0]);
}

}} // namespace KRATE_UNITY_ID
