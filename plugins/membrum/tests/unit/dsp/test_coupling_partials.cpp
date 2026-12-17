// ==============================================================================
// Coupling receiver modes (fix plan T2.17: MB-068; T4.1: MB-232, MB-258)
// ==============================================================================
// A pad's coupling receiver (PadReceiverBank) rings at the pad's resting
// modes, DrumVoice::restModesForCoupling, queried on the receivers' private
// probe voice after applyPadConfigToVoice. They must be the modes the pad
// settles at when struck:
//   * a pad with a pitch envelope rings at the envelope's END frequency times
//     its mode ratios (the default kick: 50 Hz, not its 160 Hz start), with
//     the bank's own per-mode decay;
//   * a String pad never configures the shared modal bank, so it must give
//     its own harmonics, not the modes the probe voice last computed for
//     another pad (one probe serves all 32 pads).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/body_model_type.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"

#include <array>
#include <cmath>
#include <cstddef>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kCpSampleRate = 44100.0;
constexpr int    kCpBlock      = 256;

void renderSamples(Membrum::DrumVoice& v, int numSamples)
{
    std::array<float, kCpBlock> buf{};
    while (numSamples > 0)
    {
        const int n = numSamples < kCpBlock ? numSamples : kCpBlock;
        v.processBlock(buf.data(), n);
        numSamples -= n;
    }
}

bool withinOnePercent(float actual, float expected)
{
    return expected > 0.0f && std::fabs(actual - expected) <= 0.01f * expected;
}

// Membrane + Impulse pad sweeping 160 Hz -> 50 Hz over 20 ms.
Membrum::PadConfig pitchEnvelopePad()
{
    Membrum::PadConfig cfg{};
    cfg.exciterType     = Membrum::ExciterType::Impulse;
    cfg.bodyModel       = Membrum::BodyModelType::Membrane;
    cfg.tsPitchEnvStart = 0.4515f;   // 160 Hz
    cfg.tsPitchEnvEnd   = 0.19897f;  // 50 Hz
    cfg.tsPitchEnvTime  = 0.04f;     // 20 ms
    return cfg;
}

// String pad at 110 Hz: 800 x 0.1^size (natural_fundamental.h).
Membrum::PadConfig stringPad110()
{
    Membrum::PadConfig cfg{};
    cfg.exciterType = Membrum::ExciterType::Impulse;
    cfg.bodyModel   = Membrum::BodyModelType::String;
    cfg.size        = 0.8617f;  // log10(800 / 110)
    return cfg;
}

constexpr int kModes = 4;

void checkStringHarmonics(Membrum::DrumVoice& probe)
{
    std::array<float, kModes> freq{};
    std::array<float, kModes> radius{};
    const int n = probe.restModesForCoupling(freq.data(), radius.data(), kModes, 20000.0f);
    REQUIRE(n == kModes);
    for (std::size_t k = 0; k < freq.size(); ++k)
    {
        const float expected = 110.0f * static_cast<float>(k + 1);
        INFO("mode " << k << " = " << freq[k] << " Hz, expected " << expected << " Hz");
        REQUIRE(withinOnePercent(freq[k], expected));
        REQUIRE(radius[k] > 0.0f);
        REQUIRE(radius[k] < 1.0f);
    }
}

} // namespace

TEST_CASE("Coupling receiver: a pitch-envelope pad rings at its settled modes",
          "[coupling][dsp]")
{
    // The pad struck: after the 20 ms envelope the bank holds the settled
    // modes and their decay.
    Membrum::DrumVoice voice;
    voice.prepare(kCpSampleRate, 0u);
    Membrum::applyPadConfigToVoice(voice, pitchEnvelopePad());
    voice.noteOn(1.0f);
    renderSamples(voice, static_cast<int>(kCpSampleRate * 0.1));
    const auto& bank = voice.bodyBank().getSharedBank();

    // The receiver's probe: configured, never struck.
    Membrum::DrumVoice probe;
    probe.prepare(kCpSampleRate, 0u);
    Membrum::applyPadConfigToVoice(probe, pitchEnvelopePad());
    std::array<float, kModes> freq{};
    std::array<float, kModes> radius{};
    const int n = probe.restModesForCoupling(freq.data(), radius.data(), kModes,
                                             0.45f * static_cast<float>(kCpSampleRate));
    REQUIRE(n == kModes);

    int k = 0;
    for (int m = 0; m < bank.getNumModes() && k < kModes; ++m)
    {
        const float settled = bank.getModeFrequency(m);
        if (settled <= 0.0f)
            continue;
        const float settledRadius = bank.getRadiusTargets()[m];
        const auto idx = static_cast<std::size_t>(k);
        INFO("mode " << k << ": settled " << settled << " Hz (radius " << settledRadius
                      << "), receiver " << freq[idx] << " Hz (radius " << radius[idx] << ")");
        CHECK(withinOnePercent(freq[idx], settled));
        CHECK(std::fabs(radius[idx] - settledRadius) <= 1.0e-6f);
        ++k;
    }
    REQUIRE(k == kModes);
    // Mode 0 of a Membrane is the 50 Hz the envelope ends at.
    CHECK(withinOnePercent(freq[0], 50.0f));
}

// Fix plan T4.11: a Dense-cloud NoiseBody pad (f0 = 250 x 0.1^size, not the
// Sparse 1500 Hz law) with the same 160 -> 50 Hz envelope. The receiver must
// scale its modes by the envelope's end over the pad's OWN natural
// fundamental, or it rings at 50 / 1062 of the Dense cloud.
TEST_CASE("Coupling receiver: a Dense-cloud NoiseBody pad with a pitch envelope rings at its settled modes",
          "[coupling][dsp][noise_body]")
{
    Membrum::PadConfig cfg = pitchEnvelopePad();
    cfg.bodyModel  = Membrum::BodyModelType::NoiseBody;
    cfg.size       = 0.15f;  // Dense: 177 Hz natural; Sparse would be 1062 Hz
    cfg.noiseCloud = 1.0f;

    Membrum::DrumVoice voice;
    voice.prepare(kCpSampleRate, 0u);
    Membrum::applyPadConfigToVoice(voice, cfg);
    voice.noteOn(1.0f);
    renderSamples(voice, static_cast<int>(kCpSampleRate * 0.1));
    const auto& bank = voice.bodyBank().getSharedBank();

    Membrum::DrumVoice probe;
    probe.prepare(kCpSampleRate, 0u);
    Membrum::applyPadConfigToVoice(probe, cfg);
    std::array<float, kModes> freq{};
    std::array<float, kModes> radius{};
    const int n = probe.restModesForCoupling(freq.data(), radius.data(), kModes,
                                             0.45f * static_cast<float>(kCpSampleRate));
    REQUIRE(n == kModes);

    int k = 0;
    for (int m = 0; m < bank.getNumModes() && k < kModes; ++m)
    {
        const float settled = bank.getModeFrequency(m);
        if (settled <= 0.0f)
            continue;
        const auto idx = static_cast<std::size_t>(k);
        INFO("mode " << k << ": settled " << settled << " Hz, receiver " << freq[idx] << " Hz");
        CHECK(withinOnePercent(freq[idx], settled));
        ++k;
    }
    REQUIRE(k == kModes);
}

TEST_CASE("Coupling receiver: a String pad rings at its own harmonics, not the probe's previous modes",
          "[coupling][dsp]")
{
    SECTION("probe last computed a 300 Hz Membrane pad")
    {
        Membrum::DrumVoice probe;
        probe.prepare(kCpSampleRate, 0u);
        Membrum::PadConfig membrane{};
        membrane.bodyModel = Membrum::BodyModelType::Membrane;
        membrane.size      = 0.2218f;  // log10(500 / 300): 300 Hz
        Membrum::applyPadConfigToVoice(probe, membrane);
        std::array<float, kModes> freq{};
        std::array<float, kModes> radius{};
        REQUIRE(probe.restModesForCoupling(freq.data(), radius.data(), kModes, 20000.0f) == kModes);
        REQUIRE(withinOnePercent(freq[0], 300.0f));

        Membrum::applyPadConfigToVoice(probe, stringPad110());
        checkStringHarmonics(probe);
    }

    SECTION("fresh probe")
    {
        Membrum::DrumVoice probe;
        probe.prepare(kCpSampleRate, 0u);
        Membrum::applyPadConfigToVoice(probe, stringPad110());
        checkStringHarmonics(probe);
    }
}

}} // namespace KRATE_UNITY_ID
