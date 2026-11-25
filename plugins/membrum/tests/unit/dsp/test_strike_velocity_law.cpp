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
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"

#include "../bodies/body_test_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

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
        bool                 fundamentalWithoutGlide; // ruling 2026-11-25 (Kick only)
    };
    const std::array<PadRef, 2> pads{{
        {0, "Kick (Impulse)", Membrum::ExciterType::Impulse, true},
        {5, "Low Floor Tom (Mallet)", Membrum::ExciterType::Mallet, false},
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
