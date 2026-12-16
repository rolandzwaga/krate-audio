// ==============================================================================
// Strike velocity law: Impulse and Mallet pads get louder up to full velocity
// (Membrum audit T4.12, MB-225)
// ==============================================================================
// ImpactExciter set the pulse amplitude as v^0.6 while (1 - v)^0.2 shortened the
// contact, so the pulse AREA (the impulse delivered to the low modes) peaked
// near v = 0.75 and a full-velocity hit drove the body less hard: the default
// Kick read 300 ms RMS 0.0810 at v = 0.9 against 0.0728 at v = 1.0, the Low
// Floor Tom 0.1135 against 0.0950. With the Hertz contact model the area is
// proportional to velocity (impulse = m v (1 + e), K. L. Johnson, Contact
// Mechanics, CUP 1985, ch. 11), so the level rises monotonically.
//
// The Kick's fundamental is read with its tensionModAmt and pitch-envelope time
// set to 0 for that reading only (user ruling 2026-11-25, T1.6 FR-033
// precedent): with Tension Mod 0.8 a harder hit glides further (T4.14 owns the
// tension law), so a bin fixed at the note-on frequency falls off the moving
// fundamental. The Goertzel then sits at the settled mode-0 frequency. The RMS
// assertions stay on the unmodified pads.
// The Low Floor Tom's fundamental is read the same way since fix plan T4.43:
// its pitch envelope's depth follows the strike energy (v^2), so the note-on
// frequency the bin was fixed at moves with velocity (83.7 Hz at v 0.75,
// 87.2 Hz at v 1) and the bin read a different frequency per hit.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/hit_seed.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"

#include "../bodies/body_test_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSR = 44100.0;
constexpr int    kBS = 256;

struct Hit
{
    float rms = 0.0f;
    float fundamental = 0.0f;
    float f0 = 0.0f;
};

// Renders 300 ms. f0 is mode 0's frequency read right after noteOn, or, with
// settledF0, after the render (the settled frequency).
Hit render(const Membrum::PadConfig& cfg, float velocity, bool settledF0)
{
    auto voice = std::make_unique<Membrum::DrumVoice>();
    voice->prepare(kSR, 0u);
    Membrum::applyPadConfigToVoice(*voice, cfg);
    voice->noteOn(velocity);
    Hit h;
    h.f0 = voice->getBodyBankForTest().getSharedBank().getModeFrequency(0);

    const int total = static_cast<int>(0.3 * kSR);
    std::vector<float> y(static_cast<std::size_t>(total), 0.0f);
    for (int off = 0; off < total; off += kBS)
        voice->processBlock(y.data() + off, std::min(kBS, total - off));

    if (settledF0)
        h.f0 = voice->getBodyBankForTest().getSharedBank().getModeFrequency(0);

    double acc = 0.0;
    for (const float s : y)
        acc += static_cast<double>(s) * s;
    h.rms = static_cast<float>(std::sqrt(acc / static_cast<double>(total)));
    h.fundamental = membrum_body_tests::goertzelWindowMag(y.data(), 0, total, kSR, static_cast<double>(h.f0));
    return h;
}

} // namespace

TEST_CASE("Strike velocity law: Impulse and Mallet pads get louder up to full velocity (MB-225)",
          "[membrum][dsp][velocity]")
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> kit{};
    Membrum::DefaultKit::apply(kit);

    struct PadRef
    {
        int                  index;
        const char*          name;
        Membrum::ExciterType exciter;
        bool                 fundamentalWithoutGlide; // ruling 2026-11-25; the tom since T4.43
    };
    const std::array<PadRef, 2> pads{{
        {0, "Kick (Impulse)", Membrum::ExciterType::Impulse, true},
        {5, "Low Floor Tom (Mallet)", Membrum::ExciterType::Mallet, true},
    }};
    const std::array<float, 7> velocities{0.25f, 0.5f, 0.75f, 0.85f, 0.9f, 0.95f, 1.0f};

    for (const auto& pad : pads)
    {
        const auto& cfg = kit[static_cast<std::size_t>(pad.index)];
        REQUIRE(cfg.exciterType == pad.exciter);

        Membrum::PadConfig noGlide = cfg;
        noGlide.tensionModAmt  = 0.0f;
        noGlide.tsPitchEnvTime = 0.0f;

        Hit prev;
        float prevV = 0.0f;
        for (const float v : velocities)
        {
            Hit h = render(cfg, v, false);
            if (pad.fundamentalWithoutGlide)
            {
                const Hit g   = render(noGlide, v, true);
                h.fundamental = g.fundamental;
                h.f0          = g.f0;
            }
            if (prevV > 0.0f)
            {
                INFO(pad.name << ": v " << prevV << " -> " << v << ", RMS " << prev.rms << " -> " << h.rms
                              << ", fundamental (" << h.f0 << " Hz) " << prev.fundamental << " -> "
                              << h.fundamental);
                CHECK(h.rms > prev.rms);
                CHECK(h.fundamental > prev.fundamental);
            }
            prev  = h;
            prevV = v;
        }
    }
}

// ==============================================================================
// The parallel noise layer follows the body's velocity law (T4.13, MB-229)
// ==============================================================================
// NoiseLayer::trigger used to drop velocity, so the layer scaled only with the
// amp envelope (v) while an Impulse or Mallet body scales with the strike (v)
// times the envelope (v): soft hits carried relatively more noise (default
// kit, v 1 -> 0.3: kick +2.5 dB, floor tom +3.0, closed hat +5.7, the snare
// with wires +11.9). The layer now takes the strike's level: on Impulse and
// Mallet pads the body's measured level sqrt(ampSq(v) / ampSq(1)) from the
// strike probe (user ruling 2026-11-26, T4.13 Q1), otherwise the exciter's
// closed-form law (ExciterBank::strikeLevel), so the noise-to-body ratio holds
// across velocity.
//
// The pads' post chain is linear (no drive, fold or Nonlinear Coupling), so
// the difference of a render with the layer and one without it is the layer.
// Per-hit seeding (T2.23): both renders of a pair share one hit seed, and the
// ratio is the power mean over 8 hit seeds (user ruling 2026-11-25, T2.23 (a)).
namespace {

constexpr double kNoiseSR = 48000.0;

// 50 ms of one hit, rendered in 256-sample blocks on a fresh voice (voiceId 0)
// with this hit seed.
std::vector<float> render50ms(const Membrum::PadConfig& cfg, bool snareWiresOff, bool noiseOff,
                              float velocity, std::uint32_t seed)
{
    auto voice = std::make_unique<Membrum::DrumVoice>();
    voice->prepare(kNoiseSR, 0u);
    Membrum::applyPadConfigToVoice(*voice, cfg);
    if (snareWiresOff)
        voice->setWireCoupling(0.0f);
    if (noiseOff)
        voice->setNoiseLayerMix(0.0f);
    voice->setHitSeed(seed);
    voice->noteOn(velocity);

    const int total = static_cast<int>(0.05 * kNoiseSR);
    std::vector<float> y(static_cast<std::size_t>(total), 0.0f);
    for (int off = 0; off < total; off += kBS)
        voice->processBlock(y.data() + off, std::min(kBS, total - off));
    return y;
}

// 20 log10(RMS(noise) / RMS(body)) over 0-50 ms, noise = full - noise-off and
// body = noise-off, as a power mean over 8 hit seeds.
double noiseToBodyDb(const Membrum::PadConfig& cfg, int pad, bool snareWiresOff, float velocity)
{
    double noiseE = 0.0;
    double bodyE  = 0.0;
    for (std::uint32_t k = 0; k < 8; ++k)
    {
        const std::uint32_t seed = Membrum::hitNoiseSeed(pad, k);
        const auto full = render50ms(cfg, snareWiresOff, false, velocity, seed);
        const auto body = render50ms(cfg, snareWiresOff, true, velocity, seed);
        for (std::size_t i = 0; i < full.size(); ++i)
        {
            const double n = static_cast<double>(full[i]) - static_cast<double>(body[i]);
            noiseE += n * n;
            bodyE  += static_cast<double>(body[i]) * static_cast<double>(body[i]);
        }
    }
    return 10.0 * std::log10(std::max(noiseE, 1e-30) / std::max(bodyE, 1e-30));
}

} // namespace

TEST_CASE("Noise layer follows the body's velocity law (MB-229)",
          "[membrum][dsp][velocity][noise_layer]")
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> kit{};
    Membrum::DefaultKit::apply(kit);

    struct PadRef
    {
        int         index;
        const char* name;
        bool        snare;
    };
    const std::array<PadRef, 4> pads{{
        {0, "Kick", false},
        {2, "Snare (wires off)", true},
        {5, "Low Floor Tom", false},
        {6, "Closed Hat", false},
    }};

    for (const auto& pad : pads)
    {
        auto cfg = kit[static_cast<std::size_t>(pad.index)];
        if (pad.index == 0)
        {
            // User ruling 2026-11-26 (T4.13 Q1, as T4.12's for the Kick
            // fundamental): the Kick is measured with its tension glide and
            // pitch envelope off. A harder hit glides further (T4.14), which
            // moves the body against the noise by 0.16 dB more than the bar.
            cfg.tensionModAmt  = 0.0f;
            cfg.tsPitchEnvTime = 0.0f;
        }
        INFO(pad.name);
        // A linear post chain: the render difference is the noise layer.
        REQUIRE(cfg.tsDriveAmount == 0.0f);
        REQUIRE(cfg.tsFoldAmount == 0.0f);
        REQUIRE(cfg.nonlinearCoupling == 0.0f);

        const double r1 = noiseToBodyDb(cfg, pad.index, pad.snare, 1.0f);
        for (const float v : {0.5f, 0.3f})
        {
            const double rv = noiseToBodyDb(cfg, pad.index, pad.snare, v);
            INFO(pad.name << ": noise/body " << r1 << " dB at v 1.0, " << rv << " dB at v " << v
                          << " (spread " << (rv - r1) << " dB)");
            CHECK(std::abs(rv - r1) <= 2.0);
        }
    }
}

}} // namespace KRATE_UNITY_ID
