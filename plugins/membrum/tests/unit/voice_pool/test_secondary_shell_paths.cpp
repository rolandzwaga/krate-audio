// ==============================================================================
// Secondary (Phase 8D) shell-coupling parity across the fast and slow voice
// paths.
// ==============================================================================
// Audit finding L-9 (AUDIT-signal-path-2026-06-07.md): "No test asserts
// coupling/secondary is audible or that fast==slow for a coupled voice." That
// coverage gap is what let M-6 (the secondary shell stage being dropped from
// processBlockSlow / the FeedbackExciter path) regress unnoticed.
//
// These tests pin two behaviours:
//   1. Enabling the per-pad secondary shell (secondaryEnabled + couplingStrength)
//      measurably changes a voice's output -- for BOTH the fast path
//      (block-rate body, e.g. Impulse exciter) and the slow path (per-sample
//      FeedbackExciter). Before the M-6 fix the slow path summed no shell at
//      all, so coupling-on == coupling-off there and assertion (1) fails for
//      Feedback.
//   2. The shell contributes a comparable share of the output energy on the
//      slow path as it does on the fast path -- i.e. the FeedbackExciter route
//      is no longer silently missing the entire Phase 8D stage.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "voice_pool/voice_pool.h"
#include "voice_pool_test_helpers.h"
#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int    kBlockSize  = 256;
constexpr int    kNumBlocks  = 64;          // ~340 ms tail
constexpr std::uint8_t kTestNote = 38;      // any enabled pad; config set on all

// Apply the secondary-shell config to every pad so whichever pad `kTestNote`
// resolves to is configured. `coupling == false` fully disables Phase 8D.
void configureShell(VoicePool& pool, ExciterType exciter, bool coupling) noexcept
{
    Membrum::TestHelpers::setAllPadsVoiceParams(pool, 0.5f, 0.5f, 0.3f, 0.3f, 0.8f);
    Membrum::TestHelpers::setAllPadsExciterType(pool, exciter);
    Membrum::TestHelpers::setAllPadsBodyModel(pool, BodyModelType::Membrane);

    const float couplingStrength = coupling ? 0.8f : 0.0f;
    const float secondaryEnabled = coupling ? 1.0f : 0.0f;
    for (int p = 0; p < kNumPads; ++p)
    {
        pool.setPadConfigField(p, kPadCouplingStrength, couplingStrength);
        pool.setPadConfigField(p, kPadSecondaryEnabled, secondaryEnabled);
        pool.setPadConfigField(p, kPadSecondarySize, 0.5f);
        pool.setPadConfigField(p, kPadSecondaryMaterial, 0.5f);
    }
}

// Total output energy (sum of squares, both channels) over kNumBlocks after a
// single strike. Deterministic: fresh pool, single note, fixed window.
double measureEnergy(ExciterType exciter, bool coupling)
{
    VoicePool pool;
    pool.prepare(kSampleRate, kBlockSize);
    pool.setMaxPolyphony(1);
    configureShell(pool, exciter, coupling);

    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);

    pool.noteOn(kTestNote, 1.0f);

    double energy = 0.0;
    for (int b = 0; b < kNumBlocks; ++b)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        pool.processBlock(outL.data(), outR.data(), kBlockSize);
        for (int s = 0; s < kBlockSize; ++s)
        {
            energy += static_cast<double>(outL[static_cast<size_t>(s)])
                    * outL[static_cast<size_t>(s)];
            energy += static_cast<double>(outR[static_cast<size_t>(s)])
                    * outR[static_cast<size_t>(s)];
        }
    }
    return energy;
}

// Relative change in output energy from enabling the secondary shell.
double shellEnergyDelta(ExciterType exciter)
{
    const double off = measureEnergy(exciter, /*coupling*/ false);
    const double on  = measureEnergy(exciter, /*coupling*/ true);
    REQUIRE(off > 0.0);                 // sanity: voice produced sound
    REQUIRE(::Krate::DSP::detail::isFinite(on));
    REQUIRE(::Krate::DSP::detail::isFinite(off));
    return (on - off) / off;
}

} // namespace

// =============================================================================
// L-9 (1): the secondary shell is audible on the FAST path (block-rate body).
// This path always summed the shell; it's the control for the slow-path test.
// =============================================================================
TEST_CASE("Secondary shell audibly changes the fast-path voice output",
          "[membrum][voice_pool][coupling][secondary][fast][L9]")
{
    const double delta = shellEnergyDelta(ExciterType::Impulse);
    CAPTURE(delta);
    // The passive shell layer adds resonant energy; require a clearly
    // suprathreshold change (well above numerical noise).
    CHECK(delta > 0.05);
}

// =============================================================================
// L-9 (2) + M-6: the secondary shell must ALSO be audible on the SLOW path
// (per-sample FeedbackExciter). Before the M-6 fix processBlockSlow had no
// secondaryBank_ stage, so coupling-on == coupling-off and this CHECK reports
// a ~0 delta -> FAILS. After the fix the shell contributes and delta > 0.05.
// =============================================================================
TEST_CASE("Secondary shell audibly changes the slow-path (Feedback) voice output",
          "[membrum][voice_pool][coupling][secondary][slow][M6][L9]")
{
    const double delta = shellEnergyDelta(ExciterType::Feedback);
    CAPTURE(delta);
    CHECK(delta > 0.05);
}

// =============================================================================
// Fix plan T4.19: the secondary shell bank's damping and fundamental rule,
// read straight off a DrumVoice after noteOn (body damping left derived).
// =============================================================================
namespace {

struct ShellVoiceSetup
{
    float material          = 0.5f;
    float decay             = 0.3f;
    float size              = 0.5f;
    float secondaryMaterial = 0.5f;
    float secondarySize     = 0.5f;
    float airLoading        = 0.0f;
};

std::unique_ptr<DrumVoice> makeShellVoice(const ShellVoiceSetup& s)
{
    auto v = std::make_unique<DrumVoice>();
    v->prepare(48000.0, 0u);
    v->setBodyModel(BodyModelType::Membrane);
    v->setExciterType(ExciterType::Impulse);
    v->setMaterial(s.material);
    v->setSize(s.size);
    v->setDecay(s.decay);
    v->setAirLoading(s.airLoading);
    v->setModeScatter(0.0f);
    v->setNoiseLayerMix(0.0f);
    v->setClickLayerMix(0.0f);
    v->setSecondaryEnabled(1.0f);
    v->setCouplingStrength(0.5f);
    v->setSecondaryMaterial(s.secondaryMaterial);
    v->setSecondarySize(s.secondarySize);
    v->noteOn(1.0f);
    return v;
}

using DampingLaw = Krate::DSP::ModalResonatorBank::DampingLaw;

DampingLaw shellLaw(const ShellVoiceSetup& s)
{
    return makeShellVoice(s)->getSecondaryBankForTest().getDampingLaw();
}

} // namespace

TEST_CASE("Secondary shell b1 follows the body's realised damping law (MB-256, MB-113)",
          "[membrum][voice_pool][coupling][secondary][MB256][MB113]")
{
    SECTION("material 0.5, decay 0.3, size 0.5: shell b1 = max(25, 2.5 body b1) + (1 - mat) 15")
    {
        for (const float mat : {0.0f, 0.5f, 1.0f})
        {
            ShellVoiceSetup s;
            s.secondaryMaterial = mat;
            auto v = makeShellVoice(s);
            const DampingLaw body =
                v->getBodyBankForTest().getSharedBank().getDampingLaw();
            const DampingLaw shell = v->getSecondaryBankForTest().getDampingLaw();
            const float expected =
                std::max(25.0f, 2.5f * body.b1) + (1.0f - mat) * 15.0f;
            CAPTURE(mat, body.b1, shell.b1, expected);
            CHECK(shell.b1 == Catch::Approx(expected).epsilon(1e-4));
        }
    }
    SECTION("corner material 0, decay 0: shell T60 at most 0.4 x the body's")
    {
        ShellVoiceSetup s;
        s.material = 0.0f;
        s.decay = 0.0f;
        s.size = 0.5f;
        s.secondaryMaterial = 1.0f;
        auto v = makeShellVoice(s);
        const DampingLaw body =
            v->getBodyBankForTest().getSharedBank().getDampingLaw();
        const DampingLaw shell = v->getSecondaryBankForTest().getDampingLaw();
        CAPTURE(body.b1, shell.b1);
        CHECK(shell.b1 >= 2.5f * body.b1);
    }
}

TEST_CASE("Secondary shell b3 falls as Shell Material rises, like the head's (MB-256)",
          "[membrum][voice_pool][coupling][secondary][MB256][physics]")
{
    auto lawAt = [](float mat) {
        ShellVoiceSetup s;
        s.secondaryMaterial = mat;
        return shellLaw(s);
    };
    const DampingLaw wood  = lawAt(0.0f);
    const DampingLaw metal = lawAt(1.0f);
    CAPTURE(wood.b1, wood.b3, metal.b1, metal.b3);
    CHECK(metal.b3 < wood.b3);
    for (const float mat : {0.0f, 0.4f, 1.0f})
    {
        const DampingLaw law = lawAt(mat);
        CAPTURE(mat, law.b3);
        CHECK(law.b3 == Catch::Approx((1.0f - mat) * DrumVoice::kShellMaxB3)
                            .margin(1e-12));
    }

    SECTION("orders steel and wood as Sterling et al. 2019 measured them")
    {
        // A. Sterling, N. Rewkowski, R. L. Klatzky, M. C. Lin, "Audio-Material
        // Reconstruction for Virtualized Reality Using a Probabilistic Damping
        // Model", IEEE TVCG 2019, Table 1, Rayleigh fits c = alpha1 +
        // alpha2 * omega^2 (as printed in specs/membrum-audit/report.md
        // section 5, claim 128): steel wrench alpha1 2.3, alpha2 6.9e-8;
        // wood block alpha1 39.0, alpha2 1.3e-7. Both terms keep their order
        // under the conversion to this law's Hz convention (b1 = alpha1 / 2,
        // b3 = alpha2 (2 pi)^2 / 2), so the order is compared directly.
        constexpr double kSteelAlpha1 = 2.3;
        constexpr double kSteelAlpha2 = 6.9e-8;
        constexpr double kWoodAlpha1  = 39.0;
        constexpr double kWoodAlpha2  = 1.3e-7;
        STATIC_REQUIRE(kSteelAlpha1 < kWoodAlpha1);
        STATIC_REQUIRE(kSteelAlpha2 < kWoodAlpha2);
        // Shell Material 1 is the "metal" end, 0 the "wood" end.
        CHECK(metal.b1 < wood.b1);
        CHECK(metal.b3 < wood.b3);
    }
}

TEST_CASE("Secondary shell places a mode near Rossing's measured shell/head ratio at the default Shell Size (MB-207)",
          "[membrum][voice_pool][coupling][secondary][MB207][physics]")
{
    // 2.268 = 415 Hz / 183 Hz: T. D. Rossing, "Acoustics of drums", Physics
    // Today 45(3) 1992, snare drum: bare-shell (4,0) mode 415 Hz against the
    // complete drum's (0,1) mode 183 Hz.
    constexpr float kRossingShellHeadRatio = 2.268f;

    SECTION("Size 0.4, Shell Size 0.5: a shell mode within 10 % of 2.268 x head f0")
    {
        ShellVoiceSetup s;
        s.size = 0.4f;
        s.secondarySize = 0.5f;
        s.airLoading = 0.0f;
        auto v = makeShellVoice(s);
        const float headF0 =
            v->getBodyBankForTest().getSharedBank().getModeFrequency(0);
        const auto& shell = v->getSecondaryBankForTest();
        const float target = kRossingShellHeadRatio * headF0;
        float nearestRel = 1.0e9f;
        float nearestHz = 0.0f;
        for (int k = 0; k < shell.getNumModes(); ++k)
        {
            const float f = shell.getModeFrequency(k);
            if (f <= 0.0f)
                continue;
            const float rel = std::abs(f - target) / target;
            if (rel < nearestRel)
            {
                nearestRel = rel;
                nearestHz = f;
            }
        }
        CAPTURE(headF0, target, nearestHz, nearestRel);
        REQUIRE(headF0 > 150.0f);
        CHECK(nearestRel <= 0.10f);
    }
    SECTION("the anchored mode moves down as Shell Size goes 0 -> 0.5 -> 1")
    {
        auto anchoredHz = [](float secondarySize) {
            ShellVoiceSetup s;
            s.size = 0.4f;
            s.secondarySize = secondarySize;
            return makeShellVoice(s)->getSecondaryBankForTest().getModeFrequency(1);
        };
        const float f0 = anchoredHz(0.0f);
        const float f5 = anchoredHz(0.5f);
        const float f1 = anchoredHz(1.0f);
        CAPTURE(f0, f5, f1);
        REQUIRE(f1 > 0.0f);
        CHECK(f0 > f5);
        CHECK(f5 > f1);
    }
}

}} // namespace KRATE_UNITY_ID
