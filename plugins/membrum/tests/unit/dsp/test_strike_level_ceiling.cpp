// ==============================================================================
// Strike normalisation acts as a ceiling: strike position, size and damping
// move the body level (Membrum audit T4.25, MB-218, MB-220)
// ==============================================================================
// The per-configuration strike normalisation trimmed every modal body to the
// same velocity-1 peak (kBodyHeadroom, -6 dBFS), so a rim strike was as loud as
// a centre strike and a big head as loud as a small one (audit probe 07a:
// every modal body within 0.7 dB of -6.02 dBFS). In a struck body the mode
// shapes at the strike point set each mode's initial amplitude under one fixed
// output scale (K. van den Doel & D. K. Pai, "Synthesis of Shape Dependent
// Sounds with Physical Modeling", ICAD 1996; N. H. Fletcher & T. D. Rossing,
// The Physics of Musical Instruments, 2nd ed., 1998, ch. 18). User ruling
// 2026-11-25: the budget is a reference and a ceiling. The body's
// configuration moves the level against the body's reference scale, and a hot
// configuration is capped at kBodyHeadroom x kStrikeCeiling.
//
// The strike position's contact stiffness (MB-249: a shorter, harder contact
// toward the rim at a constant impulse) stays level-neutral under that scale:
// A. Wagner, KTH MSc thesis 2006, measured the force peak of a forte stroke
// rising from about 98 N at the centre to about 162 N at the rim of a 14-inch
// head (Fig. 4.6) while the peak of the recorded sound fell from about 0.72 to
// about 0.22, some 10 dB (Fig. 4.8; values read from the figures). Without a
// radiation model the higher force peak would pass into the level and cancel
// the drop the mode shapes give (0.85 dB instead of the 3 dB the first case
// asks for), so the body's level is measured with its exciter type's reference
// strike, at the body's reference contact (DrumVoice::strikeLevelFactor).
//
// More generally the BODY's configuration moves the level, and how it is
// struck stays level-neutral as before: a note's gain is its per-configuration
// gain times the body's level factor. The exciters' raw outputs are not on one
// scale (a Friction bow drives the reference Membrane about 60 dB below an
// Impulse strike), and an FMImpulse note keeps peaking in proportion to its
// velocity (T1.18).
//
// MB-220: the default-kit toms' K-weighted level (ITU-R BS.1770 K filter, the
// loudness weighting built on the equal-loudness work of Y. Suzuki and
// H. Takeshima, JASA 116(2), 2004 / ISO 226:2003) must not rise from the floor
// tom to the high tom, and the floor tom reads at least 2 LU above the high tom.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

// Before the KrateDSP headers: its local kPi would otherwise hide
// Krate::DSP::kPi (MSVC C4459).
#include <k_weighting.h>

#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/hit_seed.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSR    = 48000.0;
constexpr int    kBlock = 256;

double toDb(double x)
{
    return 20.0 * std::log10(std::max(1.0e-12, x));
}

// One DrumVoice at 48 kHz playing `cfg` at velocity 1: the absolute peak of
// 300 ms. `hitSeed` (T2.23, MB-025), when non-zero, is the hit's noise seed;
// 0 keeps the voice's own first hit.
double voicePeakDb(const Membrum::PadConfig& cfg, std::uint32_t hitSeed = 0)
{
    auto voice = std::make_unique<Membrum::DrumVoice>();
    voice->prepare(kSR, 0u);
    Membrum::applyPadConfigToVoice(*voice, cfg);
    if (hitSeed != 0)
        voice->setHitSeed(hitSeed);
    voice->noteOn(1.0f);

    const int total = static_cast<int>(0.3 * kSR);
    std::vector<float> out(kBlock);
    float peak = 0.0f;
    for (int pos = 0; pos < total; pos += kBlock)
    {
        const int n = std::min(kBlock, total - pos);
        voice->processBlock(out.data(), n);
        for (int i = 0; i < n; ++i)
            peak = std::max(peak, std::abs(out[static_cast<std::size_t>(i)]));
    }
    return toDb(static_cast<double>(peak));
}

// Membrane, Impulse, velocity 1, Level 1, noise and click mix 0.
double membranePeakDb(float size, float strikePos)
{
    Membrum::PadConfig cfg;
    cfg.bodyModel      = Membrum::BodyModelType::Membrane;
    cfg.exciterType    = Membrum::ExciterType::Impulse;
    cfg.level          = 1.0f;
    cfg.noiseLayerMix  = 0.0f;
    cfg.clickLayerMix  = 0.0f;
    cfg.size           = size;
    cfg.strikePosition = strikePos;
    return voicePeakDb(cfg);
}

// One default-kit pad through a fresh VoicePool, velocity 1, 400 ms: the
// K-weighted level of the stereo pair (channel powers summed, BS.1770).
double defaultKitPadLoudness(int padIndex)
{
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->prepare(kSR, kBlock);
    Membrum::DefaultKit::apply(pool->padConfigsArray());
    pool->noteOn(static_cast<std::uint8_t>(36 + padIndex), 1.0f);

    const auto total = static_cast<std::size_t>(0.4 * kSR);
    std::vector<float> left(total, 0.0f), right(total, 0.0f);
    for (std::size_t pos = 0; pos < total; pos += kBlock)
    {
        const int n = static_cast<int>(std::min<std::size_t>(kBlock, total - pos));
        pool->processBlock(left.data() + pos, right.data() + pos, n);
    }
    const double l = Krate::DSP::TestUtils::kWeightedLevelDb(left.data(), total, kSR);
    const double r = Krate::DSP::TestUtils::kWeightedLevelDb(right.data(), total, kSR);
    return 10.0 * std::log10(std::pow(10.0, l / 10.0) + std::pow(10.0, r / 10.0));
}

} // namespace

TEST_CASE("Strike position moves the body level: a rim strike is quieter than a centre strike (MB-218)",
          "[membrum][drum_voice][level][MB218]")
{
    const double centre = membranePeakDb(0.6f, 0.1f);
    const double rim    = membranePeakDb(0.6f, 0.9f);
    INFO("Membrane size 0.6: peak strikePos 0.1 " << centre << " dBFS, strikePos 0.9 "
         << rim << " dBFS");
    CHECK(rim <= centre - 3.0);
}

TEST_CASE("Size moves the body level: a bigger head is not quieter at equal Level (MB-218)",
          "[membrum][drum_voice][level][MB218]")
{
    const double small = membranePeakDb(0.4f, 0.3f);
    const double big   = membranePeakDb(0.8f, 0.3f);
    INFO("Membrane: peak size 0.4 " << small << " dBFS, size 0.8 " << big << " dBFS");
    CHECK(big >= small);
}

// The ceiling: a hot configuration (the biggest head struck at the centre)
// is bounded at kBodyHeadroom x kStrikeCeiling = 0.8 (-1.94 dBFS), and the
// reference configuration (the default pad) still strikes at the -6 dBFS
// budget. 0.5 dB covers the note's contact-noise realisation against the
// probe's.
TEST_CASE("Strike ceiling: a hot configuration stays at kBodyHeadroom x kStrikeCeiling (MB-218)",
          "[membrum][drum_voice][level][MB218]")
{
    STATIC_CHECK(Membrum::DrumVoice::kStrikeCeiling == 1.6f);
    const double ceilingDb = toDb(static_cast<double>(Membrum::DrumVoice::kBodyHeadroom)
                                  * static_cast<double>(Membrum::DrumVoice::kStrikeCeiling));
    const double hot = membranePeakDb(1.0f, 0.0f);
    const double ref = membranePeakDb(0.5f, 0.3f);
    INFO("Membrane size 1.0 strikePos 0: " << hot << " dBFS (ceiling " << ceilingDb
         << "); reference config " << ref << " dBFS");
    CHECK(hot <= ceilingDb + 0.5);
    CHECK(std::abs(ref - toDb(static_cast<double>(Membrum::DrumVoice::kBodyHeadroom))) <= 1.0);
}

// The reference scale is per exciter type: the exciters' raw outputs are not
// on one scale (under one Impulse scale for every exciter the default Friction
// voice peaked at 0.00047, -66.6 dBFS), so the reference configuration (the
// default pad, its click included) strikes at the -6 dBFS budget with every
// exciter, within the 1 dB the reference configuration is held to.
// T2.23 (MB-025, user rulings 2026-11-25 and 2026-11-26): every hit plays its
// own noise and the gain trims the mean probe peak over 8 noise seeds, so the
// peak is read on pad 0's first kHits hits (hitNoiseSeed(0, h)) as their
// power mean.
TEST_CASE("Strike ceiling: every exciter strikes the reference configuration at the budget (MB-218)",
          "[membrum][drum_voice][level][MB218]")
{
    constexpr std::uint32_t kHits = 8;
    const double budgetDb = toDb(static_cast<double>(Membrum::DrumVoice::kBodyHeadroom));
    for (int e = 0; e < static_cast<int>(Membrum::ExciterType::kCount); ++e)
    {
        Membrum::PadConfig cfg;
        cfg.bodyModel     = Membrum::BodyModelType::Membrane;
        cfg.exciterType   = static_cast<Membrum::ExciterType>(e);
        cfg.level         = 1.0f;
        cfg.noiseLayerMix = 0.0f;
        double powerSum = 0.0;
        for (std::uint32_t h = 0; h < kHits; ++h)
        {
            const double peakDb = voicePeakDb(cfg, Membrum::hitNoiseSeed(0, h));
            UNSCOPED_INFO("exciter " << e << ", hit " << h << ": peak " << peakDb << " dBFS");
            powerSum += std::pow(10.0, peakDb / 10.0);
        }
        const double peak = 10.0 * std::log10(powerSum / kHits);
        INFO("exciter " << e << " on the default Membrane pad: peak power mean of " << kHits
                        << " hits " << peak << " dBFS");
        CHECK(std::abs(peak - budgetDb) <= 1.0);
    }
}

TEST_CASE("Default-kit toms get louder from high tom to floor tom (MB-220)",
          "[membrum][default_kit][level][MB220]")
{
    // Floor tom first: pad indices 5, 7, 9, 11, 12, 14 = MIDI 41..50, sizes
    // 0.8 down to 0.4 (default_kit.h, tomPad).
    constexpr std::array<int, 6> kTomPads = {5, 7, 9, 11, 12, 14};
    std::array<double, 6> lufs{};
    for (std::size_t i = 0; i < kTomPads.size(); ++i)
    {
        lufs[i] = defaultKitPadLoudness(kTomPads[i]);
        UNSCOPED_INFO("tom pad " << kTomPads[i] << " (MIDI " << (36 + kTomPads[i])
                      << "): " << lufs[i] << " LKFS");
    }
    for (std::size_t i = 1; i < kTomPads.size(); ++i)
    {
        INFO("pad " << kTomPads[i - 1] << " " << lufs[i - 1] << " LKFS -> pad "
             << kTomPads[i] << " " << lufs[i] << " LKFS");
        CHECK(lufs[i] <= lufs[i - 1]);
    }
    CHECK(lufs[0] >= lufs[5] + 2.0);
}

}} // namespace KRATE_UNITY_ID
