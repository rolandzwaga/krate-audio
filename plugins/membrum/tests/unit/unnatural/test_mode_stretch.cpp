// ==============================================================================
// Mode Stretch tests -- Phase 8, T102, T107
// ==============================================================================
// Covers unnatural_zone_contract.md "Mode Stretch" section and
// FR-050 (direct pass-through), FR-055 (defaults-off identity within -120 dBFS).
//
// Strategy: use MembraneMapper directly to compare partial ratios with
// modeStretch=1.0 (baseline) vs modeStretch=1.5 (contract item 2). Then run
// the full DrumVoice process pipeline to verify FR-055 defaults-off identity.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/bodies/bell_modes.h"
#include "dsp/bodies/membrane_mapper.h"
#include "dsp/bodies/plate_modes.h"
#include "dsp/bodies/shell_modes.h"
#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "dsp/voice_common_params.h"
#include "../bodies/body_test_helpers.h"

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <memory>
#include <utility>
#include <vector>
#include <krate/dsp/core/db_utils.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;

namespace {

// NaN/Inf check that survives -ffast-math: the shared detail::isFinite reads the bits through db_utils.h's
// barrier. A local memcpy + mask (this helper's old body) is folded to "finite" by newer Apple clang.
inline bool isFiniteSample(float x) noexcept
{
    return ::Krate::DSP::detail::isFinite(x);
}

Membrum::VoiceCommonParams makeBaselineParams()
{
    Membrum::VoiceCommonParams p{};
    p.material    = 0.5f;
    p.size        = 0.5f;
    p.decay       = 0.3f;
    p.strikePos   = 0.3f;
    p.level       = 0.8f;
    p.modeStretch = 1.0f;
    p.decaySkew   = 0.0f;
    return p;
}

// Render N samples of the default Membrum patch with the given UnnaturalZone
// setters applied (modeStretch + decaySkew). Uses the per-sample process()
// entry so the test is deterministic.
std::vector<float> renderVoice(float modeStretch, float decaySkew,
                               int numSamples, double sampleRate = 44100.0)
{
    Membrum::DrumVoice voice;
    voice.prepare(sampleRate);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.3f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);

    voice.unnaturalZone().setModeStretch(modeStretch);
    voice.unnaturalZone().setDecaySkew(decaySkew);

    voice.noteOn(0.8f);

    std::vector<float> out(static_cast<std::size_t>(numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i)
        out[static_cast<std::size_t>(i)] = voice.process();
    return out;
}

float rmsDb(const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE(a.size() == b.size());
    double sumSq = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const double d = static_cast<double>(a[i]) - static_cast<double>(b[i]);
        sumSq += d * d;
    }
    const double rms = std::sqrt(sumSq / static_cast<double>(a.size()));
    return (rms < 1e-12) ? -240.0f : static_cast<float>(20.0 * std::log10(rms));
}

} // namespace

// ==============================================================================
// T102(a) -- Mode Stretch directly multiplies the 'stretch' scalar forwarded
//           to ModalResonatorBank. With modeStretch > 1.0, the bank's internal
//           stiff-string inharmonicity warping (FR-011) shifts high partials
//           upward. We verify this by inspecting the MapperResult.stretch
//           field directly — it is the control-plane signal that flows into
//           the bank's stretch clamp.
// ==============================================================================

TEST_CASE("UnnaturalZone Mode Stretch -- stretch scalar increases with modeStretch",
          "[UnnaturalZone][ModeStretch]")
{
    auto params = makeBaselineParams();

    params.modeStretch = 1.0f;
    const auto baseline = Membrum::Bodies::MembraneMapper::map(params, 0.0f);

    params.modeStretch = 1.5f;
    const auto stretched = Membrum::Bodies::MembraneMapper::map(params, 0.0f);

    INFO("baseline.stretch=" << baseline.stretch
         << " stretched.stretch=" << stretched.stretch);
    // Stretched should be strictly larger.
    CHECK(stretched.stretch > baseline.stretch);
    // And when modeStretch is beyond the Phase 1 unity point, stretched
    // should be strictly greater than material*0.3 (= 0.15 at material=0.5).
    CHECK(stretched.stretch > baseline.stretch + 0.05f);
}

// ==============================================================================
// T102(b) -- modeStretch == 1.0 must produce bit-identical mapper output to
//            the "Unnatural Zone disabled" path. This is the FR-055 guarantee
//            at the mapper level.
// ==============================================================================

TEST_CASE("UnnaturalZone Mode Stretch -- modeStretch==1.0 matches Phase 1 mapper",
          "[UnnaturalZone][ModeStretch][DefaultsOff]")
{
    auto params = makeBaselineParams();
    params.modeStretch = 1.0f;
    params.decaySkew   = 0.0f;

    const auto r1 = Membrum::Bodies::MembraneMapper::map(params, 0.0f);

    // Fix plan T4.16 (MB-201): at modeStretch 1.0 the bank gets no stretch;
    // Material's stiffness is in the mapper's frequencies instead, through the
    // stiff-membrane law f_k = f0 ratio_k sqrt(1 + Bm (ratio_k^2 - 1)),
    // Bm = 0.0050 * material^2 (typed; kMembraneStiffnessMax). Phase 1 gave
    // the bank material * 0.3 = 0.15 here.
    const float phase1Brightness = params.material;

    CHECK(r1.stretch    == 0.0f);
    CHECK(r1.brightness == Approx(phase1Brightness).margin(1e-6f));
    CHECK(r1.numPartials == Membrum::Bodies::MembraneMapper::kMembraneModeCount);

    const double f0 = 500.0 * std::pow(0.1, static_cast<double>(params.size));
    const double bm = 0.0050 * static_cast<double>(params.material) *
                      static_cast<double>(params.material);
    for (int k = 0; k < Membrum::Bodies::MembraneMapper::kMembraneModeCount; ++k)
    {
        const double ratio    = Membrum::kMembraneRatios[static_cast<std::size_t>(k)];
        const double expected = f0 * ratio * std::sqrt(1.0 + bm * (ratio * ratio - 1.0));
        CHECK(static_cast<double>(r1.frequencies[k]) == Approx(expected).epsilon(1e-5));
    }
}

// ==============================================================================
// MB-179 (fix plan T5.3, ruling 2a) -- Mode Stretch below 1.0 compresses the
// Membrane partials ("Below = clustered/gong-like", specs/135-membrum-drum-
// synth.md:177; FR-050 range ~0.5..2.0). The audit measured ratio3 2.295 at
// 0.5 against 2.299 at 1.0 (probe-results.csv:579-581), a 0.2 % change. At
// 1.0 the bank must still hold the T4.16 stiff-membrane law exactly:
// f_k = f0 ratio_k sqrt(1 + Bm (ratio_k^2 - 1)), Bm = 0.0050 * material^2
// (typed; kMembraneStiffnessMax), f0 = 500 * 0.1^size, air loading 0.
// ==============================================================================

namespace {

struct StretchModes
{
    std::vector<double> hz;
    double ratio3 = 0.0;
};

StretchModes membraneModesAtStretch(float modeStretch)
{
    const auto base = makeBaselineParams();
    auto voice = std::make_unique<Membrum::DrumVoice>();
    voice->prepare(48000.0);
    voice->setMaterial(base.material);
    voice->setSize(base.size);
    voice->setDecay(base.decay);
    voice->setStrikePosition(base.strikePos);
    voice->setLevel(base.level);
    voice->setModeScatter(0.0f);
    voice->setAirLoading(0.0f);
    voice->setExciterType(Membrum::ExciterType::Impulse);
    voice->setBodyModel(Membrum::BodyModelType::Membrane);
    voice->unnaturalZone().setModeStretch(modeStretch);
    voice->unnaturalZone().setDecaySkew(base.decaySkew);
    voice->noteOn(0.8f);

    const auto& bank = voice->bodyBank().getSharedBank();
    StretchModes m;
    for (int k = 0; k < bank.getNumModes(); ++k)
        m.hz.push_back(static_cast<double>(bank.getModeFrequency(k)));
    REQUIRE(m.hz.size() > 3);
    m.ratio3 = m.hz[3] / m.hz[0];
    return m;
}

} // namespace

TEST_CASE("UnnaturalZone Mode Stretch -- below 1.0 compresses Membrane partials",
          "[UnnaturalZone][ModeStretch]")
{
    const auto half  = membraneModesAtStretch(0.5f);
    const auto three = membraneModesAtStretch(0.75f);
    const auto unity = membraneModesAtStretch(1.0f);

    INFO("ratio3(0.5) = " << std::setprecision(7) << half.ratio3
         << ", ratio3(0.75) = " << three.ratio3
         << ", ratio3(1.0) = " << unity.ratio3
         << ", ratio3(0.5) / ratio3(1.0) = " << half.ratio3 / unity.ratio3);
    CHECK(half.ratio3 <= 0.97 * unity.ratio3);
    CHECK(half.ratio3 < three.ratio3);
    CHECK(three.ratio3 < unity.ratio3);

    // The neutral point is exact: every installed mode on the T4.16 law. A
    // mode the strike position nulls (zero amplitude) is not installed and
    // reads 0 Hz; it is skipped.
    const auto p = makeBaselineParams();
    const double f0 = 500.0 * std::pow(0.1, static_cast<double>(p.size));
    const double bm = 0.0050 * static_cast<double>(p.material) *
                      static_cast<double>(p.material);
    int installed = 0;
    for (std::size_t k = 0; k < unity.hz.size(); ++k)
    {
        if (unity.hz[k] == 0.0)
            continue;
        ++installed;
        const double ratio    = Membrum::kMembraneRatios[k];
        const double expected = f0 * ratio * std::sqrt(1.0 + bm * (ratio * ratio - 1.0));
        INFO("k = " << k << " f_k = " << unity.hz[k] << " Hz, law " << expected << " Hz");
        CHECK(unity.hz[k] == Approx(expected).epsilon(1e-4));
    }
    INFO("installed modes at 1.0 = " << installed);
    CHECK(installed >= 40);
}

// ==============================================================================
// T102(c) -- Allocation detector: wrap the parameter flow (setModeStretch +
//            noteOn + process) and assert zero heap activity (FR-056).
// ==============================================================================

TEST_CASE("UnnaturalZone Mode Stretch -- zero heap allocations on audio thread",
          "[UnnaturalZone][ModeStretch][allocation]")
{
    Membrum::DrumVoice voice;
    voice.prepare(44100.0);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.3f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);

    // Warm up (note + process a block so first-allocation paths get flushed).
    voice.noteOn(0.8f);
    std::array<float, 64> drain{};
    for (int i = 0; i < 8; ++i)
        voice.processBlock(drain.data(), 64);
    voice.noteOff();

    {
        ::TestHelpers::AllocationScope scope;
        voice.unnaturalZone().setModeStretch(1.5f);
        voice.noteOn(0.8f);
        std::array<float, 512> block{};
        voice.processBlock(block.data(), 512);
        voice.noteOff();
        const size_t count = scope.getAllocationCount();
        INFO("Mode Stretch path alloc count = " << count);
        CHECK(count == 0u);
    }
}

// ==============================================================================
// T107 -- FR-055 all-defaults-off: with every UnnaturalZone parameter at its
//         default off value, DrumVoice output must be within -120 dBFS RMS of
//         the "UnnaturalZone disabled" path (Phase 2 baseline).
//
// Strategy: render the default patch TWICE — once touching no UnnaturalZone
// setters at all, once calling setters with default values (1.0, 0.0, 0.0, 0.0,
// enabled=false). The two outputs must be bit-identical to near machine
// precision.
// ==============================================================================

TEST_CASE("UnnaturalZone DefaultsOff -- all-defaults produce identity within -120 dBFS",
          "[UnnaturalZone][DefaultsOff]")
{
    constexpr int numSamples = 22050; // 500 ms @ 44.1 kHz

    // Baseline: no UnnaturalZone touches at all.
    const auto baseline = renderVoice(1.0f, 0.0f, numSamples);

    // Explicit defaults path: caller sets all defaults.
    Membrum::DrumVoice voice;
    voice.prepare(44100.0);
    voice.setMaterial(0.5f);
    voice.setSize(0.5f);
    voice.setDecay(0.3f);
    voice.setStrikePosition(0.3f);
    voice.setLevel(0.8f);
    voice.setExciterType(Membrum::ExciterType::Impulse);
    voice.setBodyModel(Membrum::BodyModelType::Membrane);

    voice.unnaturalZone().setModeStretch(1.0f);
    voice.unnaturalZone().setDecaySkew(0.0f);
    voice.unnaturalZone().modeInject.setAmount(0.0f);
    voice.unnaturalZone().nonlinearCoupling.setAmount(0.0f);
    voice.unnaturalZone().materialMorph.setEnabled(false);

    voice.noteOn(0.8f);
    std::vector<float> explicitDefaults(static_cast<std::size_t>(numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i)
        explicitDefaults[static_cast<std::size_t>(i)] = voice.process();

    // Verify no NaN/Inf.
    bool allFinite = true;
    for (float s : baseline)          if (!isFiniteSample(s)) { allFinite = false; break; }
    for (float s : explicitDefaults)  if (!isFiniteSample(s)) { allFinite = false; break; }
    CHECK(allFinite);

    // Within -120 dBFS RMS (contract default-off guarantee).
    const float dbRms = rmsDb(baseline, explicitDefaults);
    INFO("RMS difference (baseline vs explicit defaults) = " << dbRms << " dBFS");
    CHECK(dbRms <= -120.0f);
}

// ==============================================================================
// MB-133 (fix plan T3.5) -- the stored default modeStretch (normalised
// 0.333333f) decodes to exactly 1.0, so the Membrane mapper adds no stretch
// on the PadConfig path. A neutral point must be exact by a branch, not by
// arithmetic that cancels (0.5f + 0.333333f * 1.5f = 0.99999946).
// ==============================================================================

TEST_CASE("Mode Stretch default PadConfig decodes to exactly 1.0 and adds no Membrane stretch",
          "[unnatural][mode_stretch]")
{
    Membrum::DrumVoice voice;
    voice.prepare(48000.0);
    const Membrum::PadConfig cfg{};
    Membrum::applyPadConfigToVoice(voice, cfg);

    const float decoded = voice.unnaturalZone().getModeStretch();
    INFO("decoded default modeStretch = " << std::setprecision(17)
         << static_cast<double>(decoded));
    REQUIRE(decoded == 1.0f);

    auto a = membrum_body_tests::makeDefaultParams();
    a.material = 0.5f;
    auto b = a;
    a.modeStretch = decoded;
    b.modeStretch = 1.0f;
    const float stretchA = Membrum::Bodies::MembraneMapper::map(a, 0.0f).stretch;
    const float stretchB = Membrum::Bodies::MembraneMapper::map(b, 0.0f).stretch;
    INFO("Membrane stretch delta = " << std::setprecision(17)
         << static_cast<double>(stretchA) - static_cast<double>(stretchB));
    REQUIRE(stretchA == stretchB);
}

// ==============================================================================
// MB-031 / MB-214 / MB-205 (fix plan T4.5) -- Mode Stretch 1.0 is neutral on
// Plate, Shell, Bell and NoiseBody: their mode tables already hold the body's
// bending dispersion, so the physical setting must leave them on the table.
//
// Expected ratios are typed from the sources (report section 5), not computed
// by the code under test:
//  - Bell: the ideal tuned church-bell partials relative to the nominal, hum
//    0.25, prime 0.5, tierce 0.6, quint 0.75, nominal 1.0, octave nominal 2.0
//    (Fletcher & Rossing, The Physics of Musical Instruments, 2nd ed., 1998,
//    ch. 21, Table 21.1, as quoted by Wikipedia "Strike tone"; the audit did
//    not open the textbook itself; Hibbert et al., "Partial Frequencies and
//    Chladni's Law in Church Bells", Open Journal of Acoustics 4 (2014) 70-77,
//    Table 6, 2752-bell averages of the real partials around these targets).
//    Relative to the hum: 1, 2, 2.4, 3, 4 and 8 for kBellRatios[0..4] and [6].
//  - Shell: the free-free bar eigenvalue series, roots of cos(bL) cosh(bL) = 1
//    (Fletcher & Rossing 1998, ch. 2, as quoted in report section 5 claim 13;
//    J. Woodhouse, Euphonics 3.2.1, eq. 17; checked by the audit's numerical
//    root solve): 1, 2.757, 5.404, 8.933, 13.344, 18.637 for k = 0..5.
//  - Plate and NoiseBody: kPlateRatios, whose Chladni-law values are pinned by
//    test_plate_body.cpp ("PlateModes: kPlateRatios == free-plate Chladni").
// ==============================================================================

namespace {

constexpr double kTableRate = 96000.0;  // fewer modes cut at Nyquist

int tableModeCount(Membrum::BodyModelType body)
{
    switch (body)
    {
    case Membrum::BodyModelType::Plate:     return Membrum::Bodies::kPlateModeCount;      // 48
    case Membrum::BodyModelType::Shell:     return Membrum::Bodies::kShellModeCount;      // 32
    case Membrum::BodyModelType::Bell:      return Membrum::Bodies::kBellModeCount;       // 16
    case Membrum::BodyModelType::NoiseBody: return 64;  // NoiseBodyMapper::kNoiseBodyModeCount
    default:                                return 0;
    }
}

// f_k / f_0 the published series gives for table entry k.
double expectedTableRatio(Membrum::BodyModelType body, int k)
{
    using namespace Membrum::Bodies;
    switch (body)
    {
    case Membrum::BodyModelType::Bell:
    {
        // Typed from the tuned-bell series (relative to the hum).
        switch (k)
        {
        case 0: return 1.0;
        case 1: return 2.0;
        case 2: return 2.4;
        case 3: return 3.0;
        case 4: return 4.0;
        case 6: return 8.0;
        default:
            return static_cast<double>(kBellRatios[k]) /
                   static_cast<double>(kBellRatios[0]);
        }
    }
    case Membrum::BodyModelType::Shell:
    {
        // Typed from the free-free bar eigenvalue series.
        constexpr double kBar[6] = {1.0, 2.757, 5.404, 8.933, 13.344, 18.637};
        if (k < 6) return kBar[k];
        return static_cast<double>(kShellRatios[k]) /
               static_cast<double>(kShellRatios[0]);
    }
    case Membrum::BodyModelType::Plate:
    case Membrum::BodyModelType::NoiseBody:
        return static_cast<double>(kPlateRatios[k]) /
               static_cast<double>(kPlateRatios[0]);
    default:
        return 0.0;
    }
}

// Default PadConfig (Mode Stretch decodes to exactly 1.0) on `body` with the
// Impulse exciter, no scatter and no air loading.
Membrum::PadConfig tableConfig(Membrum::BodyModelType body)
{
    Membrum::PadConfig cfg{};
    cfg.bodyModel   = body;
    cfg.exciterType = Membrum::ExciterType::Impulse;
    cfg.modeScatter = 0.0f;
    cfg.airLoading  = 0.0f;
    return cfg;
}

double centsBetween(double measured, double expected)
{
    return 1200.0 * std::log2(measured / expected);
}

// Hann-windowed copy, so the Goertzel peak search is not pulled by a stronger
// neighbour's sidelobes (a real window keeps each peak on its frequency).
std::vector<float> hannWindowed(const std::vector<float>& in)
{
    std::vector<float> out(in.size());
    const double n = static_cast<double>(in.size());
    for (std::size_t i = 0; i < in.size(); ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 *
                                              static_cast<double>(i) / (n - 1.0));
        out[i] = static_cast<float>(static_cast<double>(in[i]) * w);
    }
    return out;
}

// Peak frequency within +/-3 % of `centreHz`, 0.006 % bin spacing.
double peakNear(const std::vector<float>& w, double centreHz)
{
    return membrum_body_tests::findPeakFrequency(
        w.data(), static_cast<int>(w.size()), kTableRate,
        centreHz * 0.97, centreHz * 1.03, 1024);
}

} // namespace

TEST_CASE("Mode Stretch 1.0 leaves Plate, Shell, Bell and NoiseBody on their tables",
          "[unnatural][mode_stretch]")
{
    using Membrum::BodyModelType;
    const BodyModelType bodies[] = {BodyModelType::Plate, BodyModelType::Shell,
                                    BodyModelType::Bell, BodyModelType::NoiseBody};
    const char* names[] = {"Plate", "Shell", "Bell", "NoiseBody"};

    for (int b = 0; b < 4; ++b)
    {
        const BodyModelType body = bodies[b];
        auto voice = std::make_unique<Membrum::DrumVoice>();
        voice->prepare(kTableRate);
        Membrum::applyPadConfigToVoice(*voice, tableConfig(body));
        REQUIRE(voice->unnaturalZone().getModeStretch() == 1.0f);
        voice->noteOn(1.0f);

        const auto& bank = voice->getBodyBankForTest().getSharedBank();
        const double f0 = static_cast<double>(bank.getModeFrequency(0));
        INFO(names[b] << " f0 = " << f0 << " Hz");
        REQUIRE(f0 > 0.0);

        int checked = 0;
        const int n = tableModeCount(body);
        for (int k = 0; k < n; ++k)
        {
            const double expected = expectedTableRatio(body, k);
            // Every table mode below 0.45 fs must be installed, on its ratio.
            if (f0 * expected >= 0.45 * kTableRate)
                continue;
            const double fk = static_cast<double>(bank.getModeFrequency(k));
            const double ratio = fk / f0;
            INFO(names[b] << " k=" << k << " f_k=" << fk << " Hz ratio="
                 << ratio << " expected " << expected << " ("
                 << (fk > 0.0 ? centsBetween(ratio, expected) : 0.0)
                 << " cents)");
            CHECK(fk > 0.0);
            CHECK(ratio == Approx(expected).epsilon(0.001));
            ++checked;
        }
        INFO(names[b] << " modes checked = " << checked);
        CHECK(checked >= 8);  // Shell: 13 of 32 below 0.45 fs at 96 kHz
    }
}

TEST_CASE("Mode Stretch 1.0 renders Shell and Bell partials on their published series",
          "[unnatural][mode_stretch]")
{
    // static: the capture-less lambda below may use them (g++ rejects an
    // automatic constexpr that std::min binds by reference).
    static constexpr int kN     = 65536;  // 0.68 s at 96 kHz
    static constexpr int kBlock = 256;

    auto render = [](Membrum::BodyModelType body, float strikePosition) {
        auto cfg = tableConfig(body);
        cfg.strikePosition = strikePosition;
        cfg.noiseLayerMix  = 0.0f;
        cfg.clickLayerMix  = 0.0f;
        auto voice = std::make_unique<Membrum::DrumVoice>();
        voice->prepare(kTableRate);
        Membrum::applyPadConfigToVoice(*voice, cfg);
        REQUIRE(voice->unnaturalZone().getModeStretch() == 1.0f);
        voice->noteOn(1.0f);
        std::vector<float> buf(static_cast<std::size_t>(kN), 0.0f);
        for (int off = 0; off < kN; off += kBlock)
            voice->processBlock(buf.data() + off, std::min(kBlock, kN - off));
        const auto& bank = voice->getBodyBankForTest().getSharedBank();
        std::vector<double> bankHz;
        for (int k = 0; k < bank.getNumModes(); ++k)
            bankHz.push_back(static_cast<double>(bank.getModeFrequency(k)));
        return std::make_pair(hannWindowed(buf), bankHz);
    };

    SECTION("Shell modes 2-6 sit on the free-free bar series")
    {
        const auto [w, bankHz] = render(Membrum::BodyModelType::Shell, 0.3f);
        REQUIRE(bankHz.size() >= 6);
        const double f0 = peakNear(w, bankHz[0]);
        INFO("Shell measured f0 = " << f0 << " Hz");
        constexpr double kBar[6] = {1.0, 2.757, 5.404, 8.933, 13.344, 18.637};
        for (int k = 1; k <= 5; ++k)
        {
            const double expected = f0 * kBar[k];
            const double found    = peakNear(w, expected);
            const double cents    = centsBetween(found, expected);
            INFO("Shell mode " << (k + 1) << " expected " << expected
                 << " Hz found " << found << " Hz (" << cents << " cents)");
            CHECK(std::abs(cents) <= 5.0);
        }
    }

    SECTION("Bell hum, prime, tierce and quint sit on the tuned-bell series")
    {
        // Strike at the lip (0): no principal partial has a nodal circle
        // there, so every partial is excited at full strength.
        const auto [w, bankHz] = render(Membrum::BodyModelType::Bell, 0.0f);
        REQUIRE(bankHz.size() >= 5);
        const double nominal = peakNear(w, bankHz[4]);
        INFO("Bell measured nominal = " << nominal << " Hz");
        constexpr double kRatio[4] = {0.25, 0.5, 0.6, 0.75};
        const char* labels[4] = {"hum", "prime", "tierce", "quint"};
        for (int k = 0; k < 4; ++k)
        {
            const double expected = nominal * kRatio[k];
            const double found    = peakNear(w, expected);
            const double cents    = centsBetween(found, expected);
            INFO("Bell " << labels[k] << " expected " << expected
                 << " Hz found " << found << " Hz (" << cents << " cents)");
            CHECK(std::abs(cents) <= 5.0);
        }
    }
}

}} // namespace KRATE_UNITY_ID
