// ==============================================================================
// Sample-rate invariance of the noise-based exciters, the click layer and the
// noise layer (fix plan T2.13: MB-024, MB-172)
// ==============================================================================
// Each source makes per-sample noise of fixed variance and filters it at a
// centre or cutoff fixed in Hz, so the power it passes holds a fraction
// BW / (sr / 2) of the noise power: the level fell with the host rate (Violet
// NoiseBurst about -10 dB at 96 kHz, the click about -3.4 dB, the default-kit
// crash 4.55 dB quieter at 192 kHz than at 48 kHz). The Feedback exciter's seed
// impulse lasted a fixed 2 samples. Levels are calibrated at 48 kHz
// (level_calibration.h); every other rate must match it.
//
// One hit's energy varies 1-2 dB from voiceId to voiceId (a different noise
// realisation), so every level here is the mean energy over many voiceIds
// (64, or 256 for the 1.4-5 ms click bursts), and the noise sources carry no
// sampled-peak assertion (user ruling T2.13 (a), 2026-11-25). The Feedback
// exciter's strike is dominated by its coherent pulse and keeps its peak
// assertion.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/click_layer.h"
#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/exciters/clap_exciter.h"
#include "dsp/exciters/feedback_exciter.h"
#include "dsp/exciters/noise_burst_exciter.h"
#include "dsp/noise_layer.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "../exciters/exciter_test_helpers.h"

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

constexpr double kRefRate = 48000.0;
constexpr std::array<double, 3> kOtherRates = {44100.0, 96000.0, 192000.0};

constexpr std::uint32_t kExciterVoices   = 64;
constexpr std::uint32_t kClickVoices     = 256;
constexpr std::uint32_t kNoiseLayerVoices = 64;
constexpr std::uint32_t kCrashVoices     = 8;

struct Level
{
    double energy = 0.0;  // mean over voiceIds of sum(x^2) / sr
    double peak   = 0.0;  // mean over voiceIds of max |x|
};

void accumulate(Level& l, const std::vector<float>& x, double sr, double gain)
{
    double e = 0.0;
    double p = 0.0;
    for (float s : x)
    {
        const double v = static_cast<double>(s) * gain;
        e += v * v;
        p = std::max(p, std::fabs(v));
    }
    l.energy += e / sr;
    l.peak += p;
}

void finish(Level& l, std::uint32_t n)
{
    l.energy /= static_cast<double>(n);
    l.peak /= static_cast<double>(n);
}

double powerDb(double a, double b) { return 10.0 * std::log10(a / b); }
double ampDb(double a, double b) { return 20.0 * std::log10(a / b); }

template <typename Exciter>
Level exciterLevel(double sr)
{
    Level l;
    std::vector<float> out(static_cast<std::size_t>(sr * 0.5), 0.0f);
    for (std::uint32_t v = 0; v < kExciterVoices; ++v)
    {
        auto e = std::make_unique<Exciter>();
        e->prepare(sr, v);
        membrum_exciter_tests::runBurst(*e, 1.0f, out.data(), static_cast<int>(out.size()), 0.0f);
        accumulate(l, out, sr, 1.0);
    }
    finish(l, kExciterVoices);
    return l;
}

template <typename Exciter>
void checkExciterRateInvariance(const char* name, bool checkPeak)
{
    const Level ref = exciterLevel<Exciter>(kRefRate);
    REQUIRE(ref.energy > 0.0);
    REQUIRE(ref.peak > 0.0);
    for (double sr : kOtherRates)
    {
        const Level l = exciterLevel<Exciter>(sr);
        const double eDb = powerDb(l.energy, ref.energy);
        const double pDb = ampDb(l.peak, ref.peak);
        INFO(name << " sr=" << sr << " E=" << l.energy << " (48k " << ref.energy << ", " << eDb
                  << " dB) peak=" << l.peak << " (48k " << ref.peak << ", " << pDb << " dB)");
        CHECK(std::fabs(eDb) <= 0.5);
        if (checkPeak)
            CHECK(std::fabs(pDb) <= 0.5);
    }
}

// Mean energy over voiceIds of the click at mix 1, contact 0.5, brightness
// 0.5, velocity 1, times its standalone (direct-to-output) gain.
double clickEnergy(double sr)
{
    Level l;
    std::vector<float> out(static_cast<std::size_t>(sr * 0.05), 0.0f);
    for (std::uint32_t v = 0; v < kClickVoices; ++v)
    {
        Membrum::ClickLayer layer;
        layer.prepare(sr, v);
        Membrum::ClickLayerParams p{};
        p.mix = 1.0f;
        p.contactMs = 0.5f;
        p.brightness = 0.5f;
        layer.configure(p);
        layer.trigger(1.0f);
        layer.processBlock(out.data(), static_cast<int>(out.size()));
        accumulate(l, out, sr, static_cast<double>(layer.standaloneGain()));
    }
    finish(l, kClickVoices);
    return l.energy;
}

// Mean energy over voiceIds of the noise layer x standaloneGain(), on the
// DrumVoice path (Lowpass).
double noiseLayerEnergy(double sr, float colour, float cutoff)
{
    Level l;
    std::vector<float> out(static_cast<std::size_t>(sr * 0.5), 0.0f);
    for (std::uint32_t v = 0; v < kNoiseLayerVoices; ++v)
    {
        auto layer = std::make_unique<Membrum::NoiseLayer>();
        layer->prepare(sr, v);
        layer->setFilterMode(Krate::DSP::SVFMode::Lowpass);  // the DrumVoice path
        Membrum::NoiseLayerParams p{};
        p.mix = 1.0f;
        p.cutoff = cutoff;
        p.resonance = 0.3f;
        p.decay = 0.5f;
        p.color = colour;
        layer->configure(p);
        layer->trigger(1.0f);
        layer->processBlock(out.data(), static_cast<int>(out.size()));
        accumulate(l, out, sr, static_cast<double>(layer->standaloneGain()));
    }
    finish(l, kNoiseLayerVoices);
    return l.energy;
}

// Mean over voiceIds of the default-kit crash's mean-square over 1 s.
double crashMeanSquare(double sr)
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    const long total = static_cast<long>(sr);  // 1 s
    std::vector<float> out(static_cast<std::size_t>(total), 0.0f);
    double sum = 0.0;
    for (std::uint32_t id = 0; id < kCrashVoices; ++id)
    {
        auto v = std::make_unique<Membrum::DrumVoice>();
        v->prepare(sr, id);
        Membrum::applyPadConfigToVoice(*v, pads[13]);  // pad 13 = MIDI 49, the crash
        v->noteOn(1.0f);
        long pos = 0;
        while (pos < total)
        {
            const int n = static_cast<int>(std::min<long>(512, total - pos));
            v->processBlock(out.data() + pos, n);
            pos += n;
        }
        double e = 0.0;
        for (float s : out)
            e += static_cast<double>(s) * static_cast<double>(s);
        sum += e / static_cast<double>(total);
    }
    return sum / static_cast<double>(kCrashVoices);
}

} // namespace

TEST_CASE("Sample-rate invariance: noise exciters and the click keep their energy across 44.1/96/192 kHz",
          "[dsp][exciter][click_layer][sample_rate]")
{
    checkExciterRateInvariance<Membrum::NoiseBurstExciter>("NoiseBurst", false);
    checkExciterRateInvariance<Membrum::ClapExciter>("Clap", false);
    checkExciterRateInvariance<Membrum::FeedbackExciter>("Feedback", true);

    const double refClick = clickEnergy(kRefRate);
    REQUIRE(refClick > 0.0);
    for (double sr : kOtherRates)
    {
        const double c = clickEnergy(sr);
        const double dB = powerDb(c, refClick);
        INFO("click sr=" << sr << " E=" << c << " (48k " << refClick << ", " << dB << " dB)");
        CHECK(std::fabs(dB) <= 0.5);
    }
}

TEST_CASE("Sample-rate invariance: the noise layer keeps its level across 44.1/96/192 kHz for every colour",
          "[dsp][noise_layer][sample_rate]")
{
    struct Colour { const char* name; float norm; };
    const std::array<Colour, 4> colours = {{
        {"Brown", 0.1f}, {"Pink", 0.4f}, {"White", 0.7f}, {"Violet", 0.95f}}};
    const std::array<float, 2> cutoffs = {0.5f, 0.88f};

    for (const Colour& c : colours)
    {
        for (float cutoff : cutoffs)
        {
            const double ref = noiseLayerEnergy(kRefRate, c.norm, cutoff);
            REQUIRE(ref > 0.0);
            for (double sr : kOtherRates)
            {
                const double l = noiseLayerEnergy(sr, c.norm, cutoff);
                const double dB = powerDb(l, ref);
                INFO(c.name << " cutoff=" << cutoff << " sr=" << sr << " E=" << l
                            << " (48k " << ref << ", " << dB << " dB)");
                CHECK(std::fabs(dB) <= 1.0);
            }
        }
    }
}

TEST_CASE("Sample-rate invariance: default-kit crash RMS(1 s) at 48 vs 192 kHz",
          "[dsp][noise_layer][sample_rate]")
{
    const double ms48  = crashMeanSquare(48000.0);
    const double ms192 = crashMeanSquare(192000.0);
    REQUIRE(ms48 > 0.0);
    REQUIRE(ms192 > 0.0);
    const double dB = powerDb(ms192, ms48);
    INFO("crash RMS(1 s) 48k=" << std::sqrt(ms48) << " 192k=" << std::sqrt(ms192) << " diff=" << dB
                               << " dB");
    CHECK(std::fabs(dB) <= 1.0);
}

}} // namespace KRATE_UNITY_ID
