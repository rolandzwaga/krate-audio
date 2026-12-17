// ==============================================================================
// Gain-staging Step 4 (H-2): layer-vs-body balance
// ==============================================================================
// The modal body carries the timbre-defining parameters (Material, Size,
// StrikePos, damping); the parallel noise + click layers are broadband
// ACCENTS that must sit ~6 dB UNDER the body so they don't mask it. With the
// body normalised to its strike-peak budget (kBodyHeadroom = -6 dBFS), the
// layers should peak around -18 dBFS at mix=1.0. This test pins the
// standalone-gain calibration so a future change to NoiseLayer/ClickLayer
// can't silently re-bury the body -- including the cutoff-tracking correction
// (standaloneGain()) that holds the noise layer at -18 dBFS across the actual
// per-preset cutoffs, not just the reference cutoff.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/noise_layer.h"
#include "dsp/click_layer.h"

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

constexpr double kSr = 48000.0;

float blockPeak(const std::vector<float>& x)
{
    float p = 0.0f;
    for (float s : x) p = std::max(p, std::fabs(s));
    return p;
}

float dbfs(float lin) { return 20.0f * std::log10(std::max(lin, 1.0e-9f)); }

} // namespace

TEST_CASE("Gain staging: noise layer peaks ~6 dB under the -12 dBFS body",
          "[membrum][dsp][gain_staging]")
{
    Membrum::NoiseLayer layer;
    layer.prepare(kSr, /*voiceId*/ 0);
    layer.setFilterMode(Krate::DSP::SVFMode::Lowpass);  // matches DrumVoice path

    Membrum::NoiseLayerParams p{};
    p.mix = 1.0f; p.cutoff = 0.5f; p.resonance = 0.3f; p.decay = 0.5f; p.color = 0.5f;
    layer.configure(p);
    layer.trigger(1.0f);

    const int n = 8192;
    std::vector<float> out(n, 0.0f);
    layer.processBlock(out.data(), n);

    const float rawPeak = blockPeak(out);
    const float effPeak = rawPeak * Membrum::NoiseLayer::kStandaloneOutputGain;

    INFO("noise raw peak=" << rawPeak << " (" << dbfs(rawPeak) << " dBFS)");
    INFO("noise standalone gain=" << Membrum::NoiseLayer::kStandaloneOutputGain);
    INFO("noise effective peak=" << effPeak << " (" << dbfs(effPeak) << " dBFS)");

    // Target -18 dBFS (~0.126), tolerance +/-3 dB to allow for noise variance.
    REQUIRE(dbfs(effPeak) < -15.0f);  // at least ~3 dB under the -12 dBFS body
    REQUIRE(dbfs(effPeak) > -24.0f);  // not so quiet the accent disappears
}

TEST_CASE("Gain staging: click layer peaks ~6 dB under the -12 dBFS body",
          "[membrum][dsp][gain_staging]")
{
    Membrum::ClickLayer layer;
    layer.prepare(kSr, /*voiceId*/ 0);

    Membrum::ClickLayerParams p{};
    p.mix = 1.0f; p.contactMs = 0.5f; p.brightness = 0.5f;
    layer.configure(p);
    layer.trigger(1.0f);

    const int n = 4096;
    std::vector<float> out(n, 0.0f);
    layer.processBlock(out.data(), n);

    const float rawPeak = blockPeak(out);
    const float effPeak = rawPeak * Membrum::ClickLayer::kStandaloneOutputGain;

    INFO("click raw peak=" << rawPeak << " (" << dbfs(rawPeak) << " dBFS)");
    INFO("click standalone gain=" << Membrum::ClickLayer::kStandaloneOutputGain);
    INFO("click effective peak=" << effPeak << " (" << dbfs(effPeak) << " dBFS)");

    REQUIRE(dbfs(effPeak) < -15.0f);
    REQUIRE(dbfs(effPeak) > -24.0f);
}

TEST_CASE("Gain staging: noise standalone gain tracks cutoff across presets",
          "[membrum][dsp][gain_staging]")
{
    // Fix C (INVESTIGATION-snare-body): a single fixed standalone gain was
    // calibrated at cutoff norm 0.5 (~849 Hz). Presets running a higher cutoff
    // passed more broadband energy and shipped several dB hot -- the snare's
    // 0.72 (~3.2 kHz) sat ~5 dB above the -18 dBFS budget, level with the body.
    // standaloneGain() compensates so the layer holds ~-18 dBFS at every cutoff.
    struct Case { const char* name; float cutoff; };
    const Case cases[] = {
        {"reference", 0.50f},  // ~849 Hz
        {"snare",     0.72f},  // ~3.2 kHz
        {"cymbal",    0.82f},  // ~6.0 kHz
        {"hat",       0.88f},  // ~8.7 kHz
    };

    for (const auto& c : cases)
    {
        Membrum::NoiseLayer layer;
        layer.prepare(kSr, /*voiceId*/ 0);
        layer.setFilterMode(Krate::DSP::SVFMode::Lowpass);

        Membrum::NoiseLayerParams p{};
        p.mix = 1.0f; p.cutoff = c.cutoff; p.resonance = 0.3f; p.decay = 0.5f; p.color = 0.5f;
        layer.configure(p);
        layer.trigger(1.0f);

        const int n = 8192;
        std::vector<float> out(n, 0.0f);
        layer.processBlock(out.data(), n);

        const float rawPeak = blockPeak(out);
        const float effPeak = rawPeak * layer.standaloneGain();  // per-instance gain

        INFO(c.name << " cutoff=" << c.cutoff
             << " raw=" << dbfs(rawPeak) << " dBFS"
             << " gain=" << layer.standaloneGain()
             << " eff=" << dbfs(effPeak) << " dBFS");

        // Effective peak must stay in the -18 +/-6 dB window at EVERY cutoff,
        // not just the reference. Without the cutoff correction the snare/hat
        // cutoffs land well above -15 dBFS.
        CHECK(dbfs(effPeak) < -13.0f);
        CHECK(dbfs(effPeak) > -24.0f);
    }
}

// ==============================================================================
// Fix plan T2.14 (MB-046, MB-230): the -18 dBFS calibration must hold at every
// colour, cutoff and resonance of the noise layer and at every brightness of
// the click, not only at the calibration point (Pink, cutoff 0.5, resonance
// 0.3; click brightness 0.5). One hit's level varies 1-2 dB from voiceId to
// voiceId (a different noise realisation), so the level is the mean energy over
// many voiceIds and noise sources carry no sampled-peak assertion (user ruling
// T2.13 / T2.14 (a), 2026-11-25). The -18 dBFS anchor is the calibration point
// rendered with the fixed calibration constant kStandaloneOutputGain, whose
// -18 dBFS peak the first two cases above pin; every point is expressed in
// dBFS relative to that anchor (level = -18 + 10 log10(E / E_cal)).
// ==============================================================================

namespace {

constexpr std::uint32_t kNoiseGridVoices = 64;
constexpr std::uint32_t kClickGridVoices = 256;

double blockEnergy(const std::vector<float>& x, double gain)
{
    double e = 0.0;
    for (float s : x)
    {
        const double v = static_cast<double>(s) * gain;
        e += v * v;
    }
    return e;
}

} // namespace

TEST_CASE("Gain staging: noise layer level is independent of colour, cutoff and resonance",
          "[membrum][dsp][gain_staging]")
{
    constexpr std::array<float, 4> kColours     = {0.1f, 0.4f, 0.7f, 0.95f};
    constexpr std::array<float, 5> kCutoffs     = {0.1f, 0.3f, 0.5f, 0.8f, 0.88f};
    constexpr std::array<float, 3> kResonances  = {0.0f, 0.3f, 1.0f};
    constexpr const char* kColourNames[] = {"Brown", "Pink", "White", "Violet"};
    constexpr std::size_t kPoints = kColours.size() * kCutoffs.size() * kResonances.size();

    std::array<double, kPoints> energy{};
    double calEnergy = 0.0;  // Pink, cutoff 0.5, resonance 0.3, x kStandaloneOutputGain

    // Decay 0.7 and a 2 s render (user ruling T2.14 (a), 2026-11-26): the level
    // table models the steady state, and at decay 0.5 a 74 Hz lowpass does not
    // settle inside the 200 ms hit (Pink 0.1 / r0 read -21.49 dBFS there).
    const int n = 96000;
    std::vector<float> out(n, 0.0f);
    for (std::uint32_t v = 0; v < kNoiseGridVoices; ++v)
    {
        auto layer = std::make_unique<Membrum::NoiseLayer>();
        layer->prepare(kSr, v);
        layer->setFilterMode(Krate::DSP::SVFMode::Lowpass);  // the DrumVoice path

        Membrum::NoiseLayerParams p{};
        p.mix = 1.0f; p.decay = 0.7f;

        p.color = 0.5f; p.cutoff = 0.5f; p.resonance = 0.3f;
        layer->configure(p);
        layer->trigger(1.0f);
        layer->processBlock(out.data(), n);
        calEnergy += blockEnergy(out, static_cast<double>(Membrum::NoiseLayer::kStandaloneOutputGain));

        std::size_t idx = 0;
        for (float colour : kColours)
            for (float cutoff : kCutoffs)
                for (float reso : kResonances)
                {
                    p.color = colour; p.cutoff = cutoff; p.resonance = reso;
                    layer->configure(p);
                    layer->trigger(1.0f);
                    layer->processBlock(out.data(), n);
                    energy[idx++] += blockEnergy(out, static_cast<double>(layer->standaloneGain()));
                }
    }
    REQUIRE(calEnergy > 0.0);

    std::size_t idx = 0;
    for (std::size_t c = 0; c < kColours.size(); ++c)
        for (float cutoff : kCutoffs)
            for (float reso : kResonances)
            {
                const double levelDb = -18.0 + 10.0 * std::log10(std::max(energy[idx++], 1.0e-30) / calEnergy);
                INFO(kColourNames[c] << " cutoff=" << cutoff << " resonance=" << reso
                                     << " level=" << levelDb << " dBFS");
                CHECK(levelDb > -21.0);
                CHECK(levelDb < -15.0);
            }
}

TEST_CASE("Gain staging: click layer level is independent of brightness",
          "[membrum][dsp][gain_staging]")
{
    constexpr std::array<float, 3> kBrightness = {0.1f, 0.5f, 0.9f};
    std::array<double, kBrightness.size()> energy{};
    double calEnergy = 0.0;  // brightness 0.5 x kStandaloneOutputGain

    const int n = 4096;
    std::vector<float> out(n, 0.0f);
    for (std::uint32_t v = 0; v < kClickGridVoices; ++v)
    {
        Membrum::ClickLayer layer;
        layer.prepare(kSr, v);
        Membrum::ClickLayerParams p{};
        p.mix = 1.0f; p.contactMs = 0.5f;

        p.brightness = 0.5f;
        layer.configure(p);
        layer.trigger(1.0f);
        layer.processBlock(out.data(), n);
        calEnergy += blockEnergy(out, static_cast<double>(Membrum::ClickLayer::kStandaloneOutputGain));

        for (std::size_t b = 0; b < kBrightness.size(); ++b)
        {
            p.brightness = kBrightness[b];
            layer.configure(p);
            layer.trigger(1.0f);
            layer.processBlock(out.data(), n);
            energy[b] += blockEnergy(out, static_cast<double>(layer.standaloneGain()));
        }
    }
    REQUIRE(calEnergy > 0.0);

    for (std::size_t b = 0; b < kBrightness.size(); ++b)
    {
        const double levelDb = -18.0 + 10.0 * std::log10(std::max(energy[b], 1.0e-30) / calEnergy);
        INFO("brightness=" << kBrightness[b] << " level=" << levelDb << " dBFS");
        CHECK(levelDb > -21.0);
        CHECK(levelDb < -15.0);
    }
}

}} // namespace KRATE_UNITY_ID
