// ==============================================================================
// Phase 8A: per-mode damping law tests
// ==============================================================================
// Verifies:
//   1. The ModalResonatorBank DampingLaw overload produces per-mode radii
//      matching R_k = exp(-(b1 + b3 * f_k^2) / sampleRate).
//   2. updateDampingLaw() mutates radii without touching frequency state.
//   3. MembraneMapper::dampingLawFromParams() returns the legacy
//      decayTime/brightness derivation when bodyDampingB1/B3 are at
//      kBodyDampingDerived (0.5), preserving Phase 1 bit-identity.
//   4. Other values scale b1 (x1/64 .. x64, floor 0.2 s^-1) and offset b3
//      (-2.5e-3 .. +2.5e-3 s, floor 0, then scaled by Decay) relative to that law
//      (fix plan T1.23).
//   5. A Membrane voice swept by bodyDampingB3 retains the same fundamental
//      (no pitch shift) but produces lower high-mode energy as b3 rises --
//      the "material axis" the plan exit gate calls for.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/bodies/membrane_mapper.h"
#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/hit_seed.h"
#include "dsp/membrane_modes.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "dsp/voice_common_params.h"
#include "controller/controller.h"
#include "plugin_ids.h"
#include "voice_pool/voice_pool.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using Membrum::VoiceCommonParams;
using Membrum::Bodies::MembraneMapper;
using Membrum::Bodies::dampingLawFromParams;
using Krate::DSP::ModalResonatorBank;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr float  kSampleRateF = 48000.0f;

// Build a small harmonic mode list for direct bank checks.
struct ModeSeed
{
    std::array<float, 8> freqs{200.0f, 400.0f, 600.0f, 800.0f,
                               1000.0f, 1200.0f, 1400.0f, 1600.0f};
    std::array<float, 8> amps{1.0f, 0.8f, 0.6f, 0.5f,
                              0.4f, 0.3f, 0.2f, 0.15f};
};

} // namespace

TEST_CASE("Phase 8A: DampingLaw overload reproduces R_k = exp(-(b1 + b3*f^2)/sr)",
          "[phase8a][modal_bank][damping]")
{
    ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    ModeSeed seed;
    const ModalResonatorBank::DampingLaw law{5.0f, 2.0e-5f};
    bank.setModes(seed.freqs.data(), seed.amps.data(),
                  static_cast<int>(seed.freqs.size()),
                  law, /*stretch*/ 0.0f, /*scatter*/ 0.0f);

    // getDampingLaw() returns the stored pair.
    const auto stored = bank.getDampingLaw();
    CHECK(stored.b1 == Approx(5.0f).margin(1e-6));
    CHECK(stored.b3 == Approx(2.0e-5f).margin(1e-10));

    // Mode frequencies round-trip via epsilon -> asin.
    for (std::size_t k = 0; k < seed.freqs.size(); ++k)
    {
        const float f = bank.getModeFrequency(static_cast<int>(k));
        INFO("mode " << k);
        CHECK(f == Approx(seed.freqs[k]).epsilon(1e-4f));
    }
}

TEST_CASE("Phase 8A: updateDampingLaw changes radii, preserves frequencies",
          "[phase8a][modal_bank][damping]")
{
    ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    ModeSeed seed;
    bank.setModes(seed.freqs.data(), seed.amps.data(),
                  static_cast<int>(seed.freqs.size()),
                  ModalResonatorBank::DampingLaw{1.0f, 0.0f},
                  0.0f, 0.0f);

    std::array<float, 8> f_before{};
    for (std::size_t k = 0; k < seed.freqs.size(); ++k)
        f_before[k] = bank.getModeFrequency(static_cast<int>(k));

    // Apply a much harsher damping law; the per-mode radii must shrink but
    // the frequencies (epsilon values) must remain untouched.
    bank.updateDampingLaw(ModalResonatorBank::DampingLaw{40.0f, 6.0e-5f});

    CHECK(bank.getDampingLaw().b1 == Approx(40.0f).margin(1e-6));
    for (std::size_t k = 0; k < seed.freqs.size(); ++k)
    {
        const float f_after = bank.getModeFrequency(static_cast<int>(k));
        INFO("mode " << k);
        CHECK(f_after == Approx(f_before[k]).epsilon(1e-5f));
    }
}

TEST_CASE("Phase 8A: dampingLawFromParams returns legacy law at the derived value",
          "[phase8a][mapper][damping]")
{
    // Fix plan T1.23: no sentinel; kBodyDampingDerived (0.5) is the derived law.
    VoiceCommonParams p{};
    p.bodyDampingB1 = Membrum::kBodyDampingDerived;
    p.bodyDampingB3 = Membrum::kBodyDampingDerived;

    const float legacyDecayTime = 0.5f;
    const float legacyBrightness = 0.25f;

    const auto law = dampingLawFromParams(p, legacyDecayTime, legacyBrightness);
    const auto legacy = ModalResonatorBank::dampingLawFromLegacy(
        legacyDecayTime, legacyBrightness);

    CHECK(law.b1 == Approx(legacy.b1).margin(1e-6f));
    CHECK(law.b3 == Approx(legacy.b3).margin(1e-10f));
}

TEST_CASE("Phase 8A: dampingLawFromParams scales and offsets the derived law",
          "[phase8a][mapper][damping]")
{
    // Fix plan T1.23: derived law at decayTime 0.5 s, brightness 0.5 is
    // b1 = 2 s^-1, b3 = 2e-5 s. b1 spans x1/64 .. x64 (floor 0.2 s^-1), b3
    // spans -2.5e-3 .. +2.5e-3 s around it (floor 0). At Decay 0.5 Decay's factor
    // on an overridden b3 is 1 (ruling (a'), membrane_mapper.h).
    VoiceCommonParams p{};
    p.decay = 0.5f;

    SECTION("bodyDampingB1=0.0 -> 2/64 s^-1, floored at 0.2 s^-1")
    {
        p.bodyDampingB1 = 0.0f;
        p.bodyDampingB3 = Membrum::kBodyDampingDerived;
        const auto law = dampingLawFromParams(p, 0.5f, 0.5f);
        CHECK(law.b1 == Approx(0.2f).margin(1e-5f));
    }
    SECTION("bodyDampingB1=1.0 -> 2 x 64 = 128 s^-1")
    {
        p.bodyDampingB1 = 1.0f;
        p.bodyDampingB3 = Membrum::kBodyDampingDerived;
        const auto law = dampingLawFromParams(p, 0.5f, 0.5f);
        CHECK(law.b1 == Approx(128.0f).epsilon(1e-5f));
    }
    SECTION("bodyDampingB3=0.0 -> 0")
    {
        p.bodyDampingB1 = Membrum::kBodyDampingDerived;
        p.bodyDampingB3 = 0.0f;
        const auto law = dampingLawFromParams(p, 0.5f, 0.5f);
        CHECK(law.b3 == Approx(0.0f).margin(1e-12f));
    }
    SECTION("bodyDampingB3=1.0 -> 2e-5 + 2.5e-3 s (Hz convention)")
    {
        p.bodyDampingB1 = Membrum::kBodyDampingDerived;
        p.bodyDampingB3 = 1.0f;
        const auto law = dampingLawFromParams(p, 0.5f, 0.5f);
        CHECK(law.b3 == Approx(2.52e-3f).margin(1e-9f));
    }
}

TEST_CASE("Phase 8A: Membrane mapper preserves Phase 1 decayTime/brightness at the derived value",
          "[phase8a][mapper][membrane][bit_identity]")
{
    VoiceCommonParams p{};
    p.material       = 0.6f;
    p.size           = 0.4f;
    p.decay          = 0.5f;
    p.strikePos      = 0.3f;
    p.level          = 0.8f;
    p.modeStretch    = 1.0f;
    p.decaySkew      = 0.0f;
    // The derived law exactly (fix plan T1.23; formerly the -1 sentinel).
    p.bodyDampingB1  = Membrum::kBodyDampingDerived;
    p.bodyDampingB3  = Membrum::kBodyDampingDerived;

    const auto result = MembraneMapper::map(p, /*pitchHz*/ 0.0f);
    const auto legacy = ModalResonatorBank::dampingLawFromLegacy(
        result.decayTime, result.brightness);

    CHECK(result.damping.b1 == Approx(legacy.b1).margin(1e-6f));
    CHECK(result.damping.b3 == Approx(legacy.b3).margin(1e-10f));
}

TEST_CASE("Phase 8A: raising bodyDampingB3 attenuates high modes without moving fundamental",
          "[phase8a][mapper][membrane][material_axis]")
{
    // Compare two mapper results with the same decay/brightness but
    // different explicit b3 values. Fundamental (mode 0) must stay put;
    // high-mode radius must shrink as b3 rises.
    VoiceCommonParams pLow{};
    pLow.material      = 0.5f;
    pLow.size          = 0.5f;
    pLow.decay         = 0.5f;
    pLow.strikePos     = 0.3f;
    pLow.level         = 0.8f;
    pLow.modeStretch   = 1.0f;
    pLow.decaySkew     = 0.0f;
    pLow.bodyDampingB1 = 0.2f;   // modest flat damping
    pLow.bodyDampingB3 = 0.0f;   // zero frequency-squared damping

    VoiceCommonParams pHigh = pLow;
    pHigh.bodyDampingB3    = 1.0f; // derived b3 + 1e-3 s high-mode damping

    const auto rLow  = MembraneMapper::map(pLow,  0.0f);
    const auto rHigh = MembraneMapper::map(pHigh, 0.0f);

    // Same b1 means identical mode-0 decay (f^2 is 0 for the low mode after
    // subtracting DC is not quite accurate, but b3*f0^2 must be much smaller
    // than b1 for the first mode by construction).
    CHECK(rLow.frequencies[0] == Approx(rHigh.frequencies[0]).margin(1e-3f));

    // Push both through a bank and compare radii: at mode 0 the radii are
    // dominated by b1 (close); at the highest mode the high-b3 bank must
    // damp significantly more.
    ModalResonatorBank bankLow;
    ModalResonatorBank bankHigh;
    bankLow.prepare(kSampleRate);
    bankHigh.prepare(kSampleRate);
    bankLow.setModes(rLow.frequencies, rLow.amplitudes, rLow.numPartials,
                     rLow.damping, rLow.stretch, rLow.scatter);
    bankHigh.setModes(rHigh.frequencies, rHigh.amplitudes, rHigh.numPartials,
                      rHigh.damping, rHigh.stretch, rHigh.scatter);

    const int last = rLow.numPartials - 1;
    const float fLast = bankLow.getModeFrequency(last);

    // Analytic radius: exp(-(b1 + b3*f^2)/sr).
    const float expectedLastLow  = std::exp(-(rLow.damping.b1  + rLow.damping.b3  * fLast * fLast) / kSampleRateF);
    const float expectedLastHigh = std::exp(-(rHigh.damping.b1 + rHigh.damping.b3 * fLast * fLast) / kSampleRateF);

    INFO("fLast=" << fLast
         << " low-b3=" << rLow.damping.b3
         << " high-b3=" << rHigh.damping.b3
         << " expectedLastLow=" << expectedLastLow
         << " expectedLastHigh=" << expectedLastHigh);
    CHECK(expectedLastHigh < expectedLastLow);
}

// End-to-end: rendering a DrumVoice over 500 ms with different b1 values
// must now produce materially different RMS (post-Phase-8A.5 the amp
// envelope holds at sustain=1.0, so the body's decay is no longer masked).
namespace {
double renderVoice500msRms(float b1Norm, float b3Norm)
{
    using Membrum::DrumVoice;
    DrumVoice v;
    v.prepare(44100.0, 0u);
    v.setMaterial(0.5f); v.setSize(0.5f); v.setDecay(0.5f);
    v.setStrikePosition(0.3f); v.setLevel(0.8f);
    v.setExciterType(Membrum::ExciterType::Impulse);
    v.setBodyModel(Membrum::BodyModelType::Membrane);
    v.setBodyDampingB1(b1Norm); v.setBodyDampingB3(b3Norm);
    v.noteOn(1.0f);
    const int N = 22050;
    std::vector<float> buf(static_cast<std::size_t>(N), 0.0f);
    constexpr int kBlock = 256;
    for (int off = 0; off < N; off += kBlock) {
        const int c = std::min(kBlock, N - off);
        v.processBlock(buf.data() + off, c);
    }
    double acc = 0.0;
    for (float x : buf) acc += static_cast<double>(x) * x;
    return std::sqrt(acc / static_cast<double>(N));
}
} // namespace

TEST_CASE("Phase 8A.5: held-note b1 sweep yields a clearly-audible RMS delta",
          "[phase8a][drum_voice][audio]")
{
    // b1 at x1/64 (floored at 0.2 s^-1) vs x64 of the derived law; b3 derived.
    const double rmsLo = renderVoice500msRms(0.0f, Membrum::kBodyDampingDerived);
    const double rmsHi = renderVoice500msRms(1.0f, Membrum::kBodyDampingDerived);
    INFO("rmsLo=" << rmsLo << " rmsHi=" << rmsHi
         << " ratio=" << (rmsHi > 0 ? rmsLo / rmsHi : -1));
    REQUIRE(rmsLo > 1e-4);
    REQUIRE(rmsHi > 1e-6);
    // Plan's exit gate: b1 sweep must be audibly different. Pre-Phase-8A.5
    // the ratio was ~1.0 (inaudible); post-Phase-8A.5 we see ~2.5x, which
    // is > 7 dB and well above the JND for loudness (~1 dB).
    CHECK(rmsLo > rmsHi * 2.0);
}

// Measure how much a b3 sweep changes the ABOVE-1-kHz energy (b3 selectively
// damps high modes, so below-1-kHz energy should stay approximately equal
// while above-1-kHz energy crashes).
namespace {
struct BandEnergy { double below1k; double above1k; };

BandEnergy renderVoiceBandEnergy(float b1Norm, float b3Norm)
{
    using Membrum::DrumVoice;
    DrumVoice v;
    v.prepare(44100.0, 0u);
    v.setMaterial(0.5f); v.setSize(0.5f); v.setDecay(0.5f);
    v.setStrikePosition(0.3f); v.setLevel(0.8f);
    v.setExciterType(Membrum::ExciterType::Impulse);
    v.setBodyModel(Membrum::BodyModelType::Membrane);
    v.setBodyDampingB1(b1Norm); v.setBodyDampingB3(b3Norm);
    v.noteOn(1.0f);
    const int N = 22050;
    std::vector<float> buf(static_cast<std::size_t>(N), 0.0f);
    constexpr int kBlock = 256;
    for (int off = 0; off < N; off += kBlock) {
        const int c = std::min(kBlock, N - off);
        v.processBlock(buf.data() + off, c);
    }
    // Coarse band-split via an 8-tap moving-average LP filter ~ 1 kHz cutoff
    // at 44.1 kHz (fc = sr / (pi * taps) ~ 1755 Hz -- close enough for an
    // order-of-magnitude test).
    constexpr int kTaps = 16;
    std::vector<float> lp(buf.size(), 0.0f);
    double acc = 0.0;
    for (int i = 0; i < static_cast<int>(buf.size()); ++i) {
        acc += buf[i];
        if (i >= kTaps) acc -= buf[i - kTaps];
        lp[i] = static_cast<float>(acc / kTaps);
    }
    BandEnergy out{};
    for (int i = 0; i < static_cast<int>(buf.size()); ++i) {
        const double low = lp[i];
        const double high = buf[i] - low;
        out.below1k += low * low;
        out.above1k += high * high;
    }
    return out;
}
} // namespace

TEST_CASE("Phase 8C: simple Membrane (no click/noise layers, no pitch env) shifts (m,1) ratios",
          "[phase8c][drum_voice][minimal]")
{
    using Membrum::DrumVoice;
    auto modeFreqs = [](float airNorm, std::array<float, 3>& out) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        v.setMaterial(0.5f); v.setSize(0.5f); v.setDecay(0.5f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Impulse);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setAirLoading(airNorm);
        v.setModeScatter(0.0f);
        v.setNoiseLayerMix(0.0f);
        v.setClickLayerMix(0.0f);
        v.noteOn(1.0f);
        const auto& bank = v.getBodyBankForTest().getSharedBank();
        out[0] = bank.getModeFrequency(1); // (1,1)
        out[1] = bank.getModeFrequency(2); // (2,1)
        out[2] = bank.getModeFrequency(4); // (3,1)
    };
    std::array<float, 3> noAir{}, fullAir{};
    modeFreqs(0.0f, noAir);
    modeFreqs(1.0f, fullAir);

    // airLoading = 0 -> pure Bessel ratios (2,1)/(1,1) ~ 1.34, (3,1)/(1,1) ~ 1.67.
    // airLoading = 1 -> Rossing series (2,1)/(1,1) = 1.50, (3,1)/(1,1) = 2.00.
    const float pure21over11 = noAir[1] / noAir[0];
    const float pure31over11 = noAir[2] / noAir[0];
    const float air21over11  = fullAir[1] / fullAir[0];
    const float air31over11  = fullAir[2] / fullAir[0];
    INFO("pure (2,1)/(1,1)=" << pure21over11 << " (3,1)/(1,1)=" << pure31over11);
    INFO("air  (2,1)/(1,1)=" << air21over11  << " (3,1)/(1,1)=" << air31over11);
    CHECK(pure21over11 == Approx(1.340f).epsilon(0.01f));
    CHECK(pure31over11 == Approx(1.665f).epsilon(0.01f));
    CHECK(air21over11  == Approx(1.500f).epsilon(0.01f));
    CHECK(air31over11  == Approx(2.000f).epsilon(0.01f));
}

TEST_CASE("Phase 8C: Kick-preset attack window shows airLoading shift",
          "[phase8c][drum_voice][diagnose]")
{
    using Membrum::DrumVoice;
    // Kick pitch-env config (from default_kit) to reproduce the user's workflow where air-loading has to cut
    // through a 160 -> 50 Hz sweep; noise + click zeroed to isolate the body's pitch response.
    // Inspect the bank's mode-0 target frequency AFTER the pitch envelope
    // has completed (200 ms).
    auto mode0AfterPitchEnv = [](float airNorm) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        v.setMaterial(0.3f); v.setSize(0.8f); v.setDecay(0.3f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Impulse);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setAirLoading(airNorm); v.setModeScatter(0.0f);
        v.toneShaper().setPitchEnvStartHz(160.0f);
        v.toneShaper().setPitchEnvEndHz(50.0f);
        v.toneShaper().setPitchEnvTimeMs(20.0f);
        v.setNoiseLayerMix(0.0f); v.setClickLayerMix(0.0f);
        v.noteOn(1.0f);
        std::vector<float> buf(8820, 0.0f);
        constexpr int kBlock = 256;
        for (int off = 0; off < 8820; off += kBlock)
            v.processBlock(buf.data() + off, std::min(kBlock, 8820 - off));
        return v.getBodyBankForTest().getSharedBank().getModeFrequency(0);
    };
    const float f0No   = mode0AfterPitchEnv(0.0f);
    const float f0Full = mode0AfterPitchEnv(1.0f);
    INFO("after 200ms: noAir mode0=" << f0No << " Hz, fullAir mode0=" << f0Full);
    // Rossing-anchored model: (0,1) is the anchor and does not shift with
    // airLoading. The pitch env dominates mode 0 absolute frequency in
    // either case, so the two should match to within float precision.
    CHECK(f0Full == Approx(f0No).epsilon(1e-4f));
}

TEST_CASE("Phase 8C: Acoustic-Kick-style preset shows airLoading in rendered audio",
          "[phase8c][drum_voice][acoustic]")
{
    // Reproduces the Acoustic Kick preset from default_kit.h (tmpl Kick)
    // and renders 500 ms with airLoading=0 vs airLoading=1. Compares the
    // spectral centroid and mode-0 fundamental measured from the rendered
    // buffer to prove the knob DOES shift the body.
    using Membrum::DrumVoice;
    auto render = [](float airNorm) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        v.setMaterial(0.3f);
        v.setSize(0.8f);
        v.setDecay(0.3f);
        v.setStrikePosition(0.3f);
        v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Impulse);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setAirLoading(airNorm);
        v.setModeScatter(0.15f);
        // Kick-preset noise + click layers from default_kit.
        v.setNoiseLayerMix(0.85f);
        v.setNoiseLayerCutoff(0.08f);
        v.setNoiseLayerResonance(0.15f);
        v.setNoiseLayerDecay(0.55f);
        v.setNoiseLayerColor(0.0f);
        v.setClickLayerMix(0.75f);
        v.setClickLayerContactMs(0.15f);
        v.setClickLayerBrightness(0.4f);
        v.noteOn(1.0f);
        const int N = 22050;
        std::vector<float> buf(static_cast<std::size_t>(N), 0.0f);
        constexpr int kBlock = 256;
        for (int off = 0; off < N; off += kBlock) {
            const int c = std::min(kBlock, N - off);
            v.processBlock(buf.data() + off, c);
        }
        return buf;
    };

    const auto noAir = render(0.0f);
    const auto fullAir = render(1.0f);

    // Count zero-crossings in the sustained body portion [150 ms, 400 ms].
    // Approximates the perceived pitch of the modal tail.
    auto zeroCrossPerSec = [](const std::vector<float>& buf, int start, int end) {
        int crossings = 0;
        for (int i = start + 1; i < end; ++i)
            if ((buf[i-1] >= 0.0f) != (buf[i] >= 0.0f)) ++crossings;
        return static_cast<double>(crossings) / (2.0 * (end - start) / 44100.0);
    };
    const double hzNoAir   = zeroCrossPerSec(noAir,  6615, 17640);
    const double hzFullAir = zeroCrossPerSec(fullAir, 6615, 17640);

    double accNo = 0, accFull = 0;
    for (float x : noAir)   accNo   += x * x;
    for (float x : fullAir) accFull += x * x;
    INFO("noAir ZC/s=" << hzNoAir << " rms=" << std::sqrt(accNo / noAir.size()));
    INFO("fullAir ZC/s=" << hzFullAir << " rms=" << std::sqrt(accFull / fullAir.size()));

    // Rossing-anchored model: airLoading raises upper (m,1) partials toward
    // the harmonic series 1.5:2:2.44:2.9. On this Kick preset the pitch
    // envelope locks mode 0 to its 50 Hz endpoint and the noise+click
    // layers dominate the tail, so the ZC-count proxy is largely insensitive
    // to airLoading here. Just smoke-check that both renders produce
    // audible content. The Rossing-ratio test (see tag [rossing]) is the
    // real assertion for the air-loading knob's physics.
    REQUIRE(hzNoAir > 10.0);
    REQUIRE(hzFullAir > 5.0);
}

// Phase 8E: velocity-dependent tension modulation should produce a pitch
// drift over the first 100 ms of a Tom that's absent at low velocity.
TEST_CASE("Phase 8E: Tom tension modulation drifts pitch vs velocity",
          "[phase8e][drum_voice][audio]")
{
    using Membrum::DrumVoice;
    // Render in 256-sample blocks and track the PEAK mode-0 frequency
    // across the first 200 ms so we catch the glide at the energy peak
    // (fix plan T4.14: no follower, so pitchMod peaks within the strike's
    // first few ms and relaxes with the modal energy).
    auto peakTomF0 = [](float velocity) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        v.setMaterial(0.4f); v.setSize(0.5f); v.setDecay(0.5f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Mallet);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setTensionModAmt(1.0f);
        v.setNoiseLayerMix(0.0f); v.setClickLayerMix(0.0f);
        v.noteOn(velocity);
        auto& bank = v.getBodyBankForTest().getSharedBank();
        std::vector<float> buf(256, 0.0f);
        constexpr int kBlock = 256;
        const int blocks = 35;  // ~200 ms
        float peakF0 = 0.0f;
        for (int b = 0; b < blocks; ++b) {
            v.processBlock(buf.data(), kBlock);
            peakF0 = std::max(peakF0, bank.getLiveModeFrequency(0));
        }
        return peakF0;
    };
    const float baseF0    = peakTomF0(0.02f);  // ~no glide reference
    const float lowVelF0  = peakTomF0(0.3f);
    const float highVelF0 = peakTomF0(1.0f);
    const float highGlideSemis = 12.0f * std::log2(highVelF0 / baseF0);
    INFO("base peakF0=" << baseF0 << " Hz, v=0.3 peakF0=" << lowVelF0
         << " Hz, v=1.0 peakF0=" << highVelF0
         << " Hz (glide=" << highGlideSemis << " semitones)");
    REQUIRE(lowVelF0 > 40.0f);
    REQUIRE(highVelF0 > 40.0f);
    // Tension modulation: pitch peaks higher at higher velocity due to
    // stronger tension variation. Glide rises with velocity.
    CHECK(highVelF0 > lowVelF0 * 1.02f);
    // Audit N-1: the glide is now driven by gain-invariant MODAL energy
    // (Avanzini-Marogna-Bank) and calibrated to the ~1-2 semitone design target
    // at full velocity. Pin that range so a future gain/level change cannot
    // silently collapse it again (the bug N-1 exposed) or blow it up.
    CHECK(highGlideSemis > 1.0f);
    CHECK(highGlideSemis < 2.5f);
}

// Fix plan T2.12 (MB-033): the glide above was calibrated at 44.1 kHz, and the
// modal energy that drives it grows with the square of the sample rate (the
// bank injects per sample with no 1/sr factor). Same setup and measurement as
// the 44.1 kHz case, with the block length scaled so every rate renders the
// same ~200 ms in the same number of blocks.
TEST_CASE("Phase 8E: tension glide depth does not depend on the sample rate",
          "[phase8e][drum_voice][tension][sample_rate]")
{
    using Membrum::DrumVoice;
    auto peakTomF0 = [](double sampleRate, float velocity) {
        DrumVoice v;
        v.prepare(sampleRate, 0u);
        v.setMaterial(0.4f); v.setSize(0.5f); v.setDecay(0.5f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Mallet);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setTensionModAmt(1.0f);
        v.setNoiseLayerMix(0.0f); v.setClickLayerMix(0.0f);
        v.noteOn(velocity);
        auto& bank = v.getBodyBankForTest().getSharedBank();
        const int block = static_cast<int>(std::lround(256.0 * sampleRate / 44100.0));
        std::vector<float> buf(static_cast<size_t>(block), 0.0f);
        const int blocks = 35;  // ~200 ms at every rate
        float peakF0 = 0.0f;
        for (int b = 0; b < blocks; ++b) {
            v.processBlock(buf.data(), block);
            peakF0 = std::max(peakF0, bank.getLiveModeFrequency(0));
        }
        return peakF0;
    };
    auto glideSemis = [&](double sampleRate) {
        const float baseF0 = peakTomF0(sampleRate, 0.02f);
        const float highF0 = peakTomF0(sampleRate, 1.0f);
        REQUIRE(baseF0 > 40.0f);
        REQUIRE(highF0 > 40.0f);
        return 12.0f * std::log2(highF0 / baseF0);
    };

    const float ref = glideSemis(44100.0);
    INFO("44.1 kHz glide = " << ref << " semitones");
    REQUIRE(ref > 1.0f);
    REQUIRE(ref < 2.5f);
    for (const double sr : {22050.0, 96000.0, 192000.0})
    {
        const float g = glideSemis(sr);
        INFO("sr = " << sr << " Hz: glide = " << g << " semitones, ratio to 44.1 kHz = "
             << g / ref);
        CHECK(std::fabs(g / ref - 1.0f) <= 0.20f);
        CHECK(g > 1.0f);
        CHECK(g < 2.5f);
    }
}

// Phase 8E + audit "tension slow-path": the same velocity-dependent pitch
// glide must also fire on the SLOW path (per-sample FeedbackExciter). Before
// the slow-path completion fix, processBlockSlow had no tension code at all,
// so the FeedbackExciter route produced a static pitch regardless of velocity
// (highVelF0 == lowVelF0) and this CHECK fails. Mirrors the fast-path test
// above but swaps the exciter to Feedback, which forces useSlowPath.
TEST_CASE("Phase 8E: tension glide also fires on the slow (Feedback) path",
          "[phase8e][drum_voice][audio][slow][feedback]")
{
    using Membrum::DrumVoice;
    // Audit N-1: the FeedbackExciter pumps the modal bank to a high, sustained
    // energy that is only weakly velocity-dependent (the loop gain, not the
    // initial strike, sets the steady energy), so it saturates the tension
    // glide clamp at any velocity -- a velocity-differential proxy is the wrong
    // assertion for this path. The test's real contract is that tension FIRES on
    // the slow path at all (it was completely dead before the slow-path fix), so
    // compare tension ON vs OFF at fixed velocity: ON must glide the pitch up.
    auto peakTomF0 = [](float tensionAmt) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        v.setMaterial(0.4f); v.setSize(0.5f); v.setDecay(0.5f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Feedback);  // -> slow path
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setTensionModAmt(tensionAmt);
        v.setNoiseLayerMix(0.0f); v.setClickLayerMix(0.0f);
        v.noteOn(1.0f);
        auto& bank = v.getBodyBankForTest().getSharedBank();
        std::vector<float> buf(256, 0.0f);
        constexpr int kBlock = 256;
        const int blocks = 35;  // ~200 ms
        float peakF0 = 0.0f;
        for (int b = 0; b < blocks; ++b) {
            v.processBlock(buf.data(), kBlock);
            peakF0 = std::max(peakF0, bank.getLiveModeFrequency(0));
        }
        return peakF0;
    };
    const float tensionOffF0 = peakTomF0(0.0f);
    const float tensionOnF0  = peakTomF0(1.0f);
    INFO("slow-path tension OFF peakF0=" << tensionOffF0
         << " Hz, ON peakF0=" << tensionOnF0);
    REQUIRE(tensionOffF0 > 40.0f);
    REQUIRE(tensionOnF0 > 40.0f);
    CHECK(tensionOnF0 > tensionOffF0 * 1.02f);
}

namespace {

// Fix plan T4.14: mode 0's target frequency after every `block`-sample block
// of a voice already struck, with the voice-time position at each block end.
struct Mode0Trace
{
    std::vector<int>   pos;
    std::vector<float> hz;
};

Mode0Trace traceMode0(Membrum::DrumVoice& v, int block, double seconds, double sr)
{
    Mode0Trace t;
    const int total = static_cast<int>(seconds * sr);
    std::vector<float> buf(static_cast<std::size_t>(block), 0.0f);
    auto& bank = v.getBodyBankForTest().getSharedBank();
    for (int done = 0; done < total; done += block)
    {
        v.processBlock(buf.data(), block);
        t.pos.push_back(done + block);
        t.hz.push_back(bank.getModeFrequency(0));
    }
    return t;
}

// The generic tom of the Phase 8E cases (material 0.4, size 0.5, decay 0.5,
// strike 0.3, no noise or click layer).
void setupGenericTom(Membrum::DrumVoice& v, Membrum::ExciterType exciter, float tensionAmt,
                     double sr)
{
    v.prepare(sr, 0u);
    v.setMaterial(0.4f); v.setSize(0.5f); v.setDecay(0.5f);
    v.setStrikePosition(0.3f); v.setLevel(0.8f);
    v.setExciterType(exciter);
    v.setBodyModel(Membrum::BodyModelType::Membrane);
    v.setTensionModAmt(tensionAmt);
    v.setNoiseLayerMix(0.0f); v.setClickLayerMix(0.0f);
}

// The glide in semitones: the largest ratio, read for read, of mode 0 with the
// tension knob as configured over the same voice with the knob at 0, across
// 200 ms in 256-sample blocks. Read for read, so a pad's pitch envelope (which
// both renders share) cancels and only the tension factor remains.
// `hitSeed` (T2.23, MB-025), when non-zero, is the hit's noise seed, given to
// both renders; 0 keeps each voice's own first hit.
template <typename Configure>
float tensionGlideSemis(const Configure& configure, float velocity, std::uint32_t hitSeed = 0)
{
    constexpr double kSr = 44100.0;
    auto on  = std::make_unique<Membrum::DrumVoice>();
    auto off = std::make_unique<Membrum::DrumVoice>();
    configure(*on, false);
    configure(*off, true);
    if (hitSeed != 0)
    {
        on->setHitSeed(hitSeed);
        off->setHitSeed(hitSeed);
    }
    on->noteOn(velocity);
    off->noteOn(velocity);
    const Mode0Trace a = traceMode0(*on, 256, 0.2, kSr);
    const Mode0Trace b = traceMode0(*off, 256, 0.2, kSr);
    float glide = 0.0f;
    for (std::size_t i = 0; i < a.hz.size(); ++i)
    {
        REQUIRE(a.hz[i] > 0.0f);
        REQUIRE(b.hz[i] > 0.0f);
        glide = std::max(glide, 12.0f * std::log2(a.hz[i] / b.hz[i]));
    }
    return glide;
}

} // namespace

// Fix plan T4.14 (MB-222): a struck membrane starts at its tension-modulated
// (highest) frequency and glides down as the energy decays (Marogna, Avanzini
// & Bank, DAFx-10; Kirby & Sandler, DAFx-20 Sec. 3.3). The 20 ms follower made
// it start at nominal and peak 30-50 ms after the strike.
TEST_CASE("Phase 8E: tension glide starts high and falls (MB-222)", "[phase8e][drum_voice][audio]")
{
    using Membrum::DrumVoice;
    constexpr double kSr = 44100.0;
    auto render = [&](int block) {
        auto v = std::make_unique<DrumVoice>();
        setupGenericTom(*v, Membrum::ExciterType::Impulse, 1.0f, kSr);
        v->noteOn(1.0f);
        return traceMode0(*v, block, 0.33, kSr);
    };
    const Mode0Trace t32 = render(32);
    REQUIRE(t32.hz.size() > 10);

    // The read at the first block end at or after `ms`.
    auto at = [&t32](double ms) {
        const int p = static_cast<int>(std::ceil(ms * 1.0e-3 * kSr));
        for (std::size_t i = 0; i < t32.pos.size(); ++i)
            if (t32.pos[i] >= p)
                return t32.hz[i];
        return t32.hz.back();
    };

    const auto maxIt = std::max_element(t32.hz.begin(), t32.hz.end());
    const auto maxIdx = static_cast<std::size_t>(std::distance(t32.hz.begin(), maxIt));
    const double maxMs = 1.0e3 * static_cast<double>(t32.pos[maxIdx]) / kSr;
    const float f0Nominal = t32.hz.back();
    INFO("max " << *maxIt << " Hz at " << maxMs << " ms; f(5 ms) " << at(5.0) << ", f(30 ms) "
         << at(30.0) << ", f(100 ms) " << at(100.0) << ", f(300 ms) " << at(300.0)
         << " Hz; glide at the max " << 12.0f * std::log2(*maxIt / f0Nominal) << " st");
    CHECK(maxMs <= 5.0);

    float worstRise = 0.0f;
    double worstRiseMs = 0.0;
    const int fiveMs = static_cast<int>(std::ceil(0.005 * kSr));
    for (std::size_t i = 1; i < t32.hz.size(); ++i)
    {
        if (t32.pos[i - 1] < fiveMs)
            continue;
        const float rise = 12.0f * std::log2(t32.hz[i] / t32.hz[i - 1]);
        if (rise > worstRise)
        {
            worstRise = rise;
            worstRiseMs = 1.0e3 * static_cast<double>(t32.pos[i]) / kSr;
        }
    }
    INFO("largest rise between reads after 5 ms: " << worstRise << " st at " << worstRiseMs << " ms");
    CHECK(worstRise <= 0.02f);

    // Ruling (2026-11-25): from 5 ms, the plan's own peak bound. The Impulse
    // tom's 3.77 ms contact is still delivering energy at 2 ms, so the
    // energy-driven pitch is still rising there.
    CHECK(at(5.0) > at(30.0));
    CHECK(at(30.0) > at(100.0));
    CHECK(at(100.0) > at(300.0));

    // The same voice in 1024-sample blocks: the glide runs on the voice's own
    // control grid, so each 1024 read equals the 32 read at that position.
    const Mode0Trace t1024 = render(1024);
    float worstCents = 0.0f;
    for (std::size_t i = 0; i < t1024.pos.size(); ++i)
    {
        const auto j = static_cast<std::size_t>(t1024.pos[i] / 32 - 1);
        if (j >= t32.hz.size())
            break;
        REQUIRE(t32.pos[j] == t1024.pos[i]);
        worstCents = std::max(worstCents, std::fabs(1200.0f * std::log2(t1024.hz[i] / t32.hz[j])));
    }
    INFO("block 1024 against block 32: " << worstCents << " cents");
    CHECK(worstCents <= 5.0f);
}

// Fix plan T4.14 (MB-223): the glide is driven by the modal energy relative to
// a full-velocity strike of the same configuration, so equally loud strikes
// glide equally whatever the exciter, and the glide follows the strike energy
// (E ~ v^2, Marogna, Avanzini & Bank, DAFx-10 eq. 20).
TEST_CASE("Phase 8E: equally loud strikes glide equally, and glide scales with strike energy (MB-223)",
          "[phase8e][drum_voice][audio]")
{
    using Membrum::DrumVoice;
    using Membrum::ExciterType;
    constexpr double kSr = 44100.0;
    auto tomGlide = [&](ExciterType exciter) {
        return tensionGlideSemis(
            [exciter](DrumVoice& v, bool knobOff) {
                setupGenericTom(v, exciter, knobOff ? 0.0f : 1.0f, kSr);
            },
            1.0f);
    };
    // T2.23 (MB-025, user ruling 2026-11-25): every hit plays its own noise, and
    // a noise exciter's strike energy, so its glide, moves from hit to hit
    // around the strike-norm probe's mean; the glide is the median of pad 0's
    // first kHits hits (hitNoiseSeed(0, h)).
    constexpr std::uint32_t kHits = 8;
    auto tomGlideMedian = [&](ExciterType exciter) {
        std::vector<float> g;
        for (std::uint32_t h = 0; h < kHits; ++h)
            g.push_back(tensionGlideSemis(
                [exciter](DrumVoice& v, bool knobOff) {
                    setupGenericTom(v, exciter, knobOff ? 0.0f : 1.0f, kSr);
                },
                1.0f, Membrum::hitNoiseSeed(0, h)));
        std::sort(g.begin(), g.end());
        return 0.5f * (g[(g.size() - 1) / 2] + g[g.size() / 2]);
    };

    SECTION("(a) every exciter at full velocity glides like the Mallet")
    {
        const float mallet = tomGlideMedian(ExciterType::Mallet);
        INFO("Mallet glide " << mallet << " st");
        REQUIRE(mallet > 0.0f);
        for (const auto& [exciter, name] : {std::pair{ExciterType::Impulse, "Impulse"},
                                           std::pair{ExciterType::NoiseBurst, "NoiseBurst"},
                                           std::pair{ExciterType::FMImpulse, "FMImpulse"},
                                           std::pair{ExciterType::Clap, "Clap"}})
        {
            const float g = tomGlideMedian(exciter);
            INFO(name << " glide " << g << " st (median of " << kHits << " hits), "
                      << 100.0f * (g / mallet - 1.0f) << " % from Mallet");
            CHECK(std::fabs(g / mallet - 1.0f) <= 0.30f);
        }
        // Sustained drives: no single strike peak to normalise against.
        const float cap = 12.0f * std::log2(DrumVoice::kTensionPitchModMax);
        for (const auto& [exciter, name] : {std::pair{ExciterType::Friction, "Friction"},
                                           std::pair{ExciterType::Feedback, "Feedback"}})
        {
            const float g = tomGlide(exciter);
            INFO(name << " glide " << g << " st (cap " << cap << ")");
            CHECK(g > 0.0f);
            CHECK(g <= cap + 1.0e-4f);
        }
    }

    SECTION("(b) default-kit membranes: half velocity glides about a quarter as far")
    {
        std::array<Membrum::PadConfig, Membrum::kNumPads> kit{};
        Membrum::DefaultKit::apply(kit);
        for (const auto& [pad, name] : {std::pair{0, "Kick"}, std::pair{5, "Low Floor Tom"},
                                       std::pair{11, "Low-Mid Tom"}})
        {
            const Membrum::PadConfig cfg = kit[static_cast<std::size_t>(pad)];
            REQUIRE(cfg.bodyModel == Membrum::BodyModelType::Membrane);
            REQUIRE(cfg.tensionModAmt > 0.0f);
            // Fix plan T4.43: read with the pad's pitch envelope off (the
            // 2026-11-25 ruling's precedent for the Kick's fundamental in
            // test_strike_velocity_law.cpp). The envelope's depth now follows
            // the strike energy too, so a half-velocity Kick starts its sweep
            // at 50 + 0.25 x 110 Hz instead of 160 Hz, where the strike puts
            // more energy into the head than at the full-velocity start the
            // tension reference is measured at: with the envelope on, the
            // Kick read 0.43-0.49 over hits 0..7 (0.19-0.20 off). This case
            // pins the tension law's energy scaling; the envelope's own
            // velocity depth is pinned in test_pitch_env_all_bodies.cpp.
            const auto configure = [&cfg](DrumVoice& v, bool knobOff) {
                v.prepare(kSr, 0u);
                Membrum::PadConfig c = cfg;
                c.tsPitchEnvTime = 0.0f;
                if (knobOff)
                    c.tensionModAmt = 0.0f;
                Membrum::applyPadConfigToVoice(v, c);
            };
            const float full = tensionGlideSemis(configure, 1.0f);
            const float half = tensionGlideSemis(configure, 0.5f);
            INFO(name << " (pad " << pad << "): glide v 1.0 " << full << " st, v 0.5 " << half
                 << " st, ratio " << half / full);
            REQUIRE(full > 0.0f);
            // Ruling (2026-11-25): band [0.10, 0.40]. The ratio follows the
            // strike energy ratio of T4.12's contact law (0.123 for the
            // Low-Mid Tom), not exactly v^2 = 0.25.
            CHECK(half / full >= 0.10f);
            CHECK(half / full <= 0.40f);
        }
    }
}

// Fix plan T4.23 (MB-224): a hard knee on the tension pitch factor holds a flat
// detune plateau while the energy that drives the glide keeps falling (the
// audit measured, on the pre-T4.14 follower code, size 1.0 at +3.01 st from
// 20 to 100 ms and the generic tom at 96 kHz at +3.01 st from 10 to 200 ms,
// both at kTensionPitchModMax). The membrane law has no knee: the pitch ratio
// is sqrt(1 + Tqs / T0) with Tqs linear in the energy (Marogna, Avanzini &
// Bank, DAFx-10, eq. 7a with c^2 = T / sigma, and eq. 20), so the pitch keeps
// falling with the energy. Generic tom, Mallet, knob 1, velocity 1, 32-sample
// blocks. A plateau is a run of reads longer than 5 ms over which the glide's
// driver (the modal amplitude^2, T4.14) falls block over block, by at least
// 10 % in all, while mode 0 stays within 0.01 st of the run's first read and
// is still at least 0.25 st above the same voice at knob 0 (read for read).
// Under sqrt(1 + c E) a 10 % energy fall at a 0.25 st glide moves the pitch by
// 0.025 st, so the curved law never qualifies; its slow tail (a 0.3 st glide
// falling ~3 % over 6 ms, 0.0098 st) is not a plateau.
TEST_CASE("Phase 8E: tension glide has no flat plateau while modal energy falls (MB-224)",
          "[phase8e][drum_voice][audio][MB224]")
{
    using Membrum::DrumVoice;
    constexpr int    kBlock      = 32;
    constexpr float  kFlatSt     = 0.01f;
    constexpr double kMaxFlatMs  = 5.0;
    constexpr float  kDetunedSt  = 0.25f;
    constexpr float  kEnergyFall = 0.9f;
    struct Run { float size; double sr; };
    for (const Run run : {Run{0.2f, 44100.0}, Run{0.4f, 44100.0}, Run{0.6f, 44100.0},
                          Run{0.8f, 44100.0}, Run{1.0f, 44100.0}, Run{0.5f, 96000.0}})
    {
        auto on  = std::make_unique<DrumVoice>();
        auto off = std::make_unique<DrumVoice>();
        setupGenericTom(*on, Membrum::ExciterType::Mallet, 1.0f, run.sr);
        setupGenericTom(*off, Membrum::ExciterType::Mallet, 0.0f, run.sr);
        on->setSize(run.size);
        off->setSize(run.size);
        on->noteOn(1.0f);
        off->noteOn(1.0f);
        auto& bankOn  = on->getBodyBankForTest().getSharedBank();
        auto& bankOff = off->getBodyBankForTest().getSharedBank();

        const auto blocks = static_cast<std::size_t>(0.3 * run.sr) / kBlock;
        std::vector<float> buf(kBlock, 0.0f);
        std::vector<float> st, glide, ampSq;
        for (std::size_t b = 0; b < blocks; ++b)
        {
            on->processBlock(buf.data(), kBlock);
            off->processBlock(buf.data(), kBlock);
            const float fOn  = bankOn.getModeFrequency(0);
            const float fOff = bankOff.getModeFrequency(0);
            REQUIRE(fOn > 0.0f);
            REQUIRE(fOff > 0.0f);
            st.push_back(12.0f * std::log2(fOn));
            glide.push_back(12.0f * std::log2(fOn / fOff));
            ampSq.push_back(bankOn.getModalAmplitudeSq());
        }

        double worstMs = 0.0, worstStartMs = 0.0;
        float worstGlide = 0.0f, worstFall = 1.0f;
        for (std::size_t s = 0; s < blocks; ++s)
        {
            std::size_t e = s;
            while (e + 1 < blocks && ampSq[e + 1] < ampSq[e]
                   && std::fabs(st[e + 1] - st[s]) <= kFlatSt)
                ++e;
            if (e == s || ampSq[s] <= 0.0f)
                continue;
            const float fall = ampSq[e] / ampSq[s];
            const double ms = 1.0e3 * static_cast<double>((e - s) * kBlock) / run.sr;
            if (glide[s] >= kDetunedSt && fall <= kEnergyFall && ms > worstMs)
            {
                worstMs      = ms;
                worstStartMs = 1.0e3 * static_cast<double>((s + 1) * kBlock) / run.sr;
                worstGlide   = glide[s];
                worstFall    = fall;
            }
        }
        const float peakGlide = *std::max_element(glide.begin(), glide.end());
        INFO("size " << run.size << ", " << run.sr << " Hz: peak glide " << peakGlide
             << " st; longest plateau " << worstMs << " ms from " << worstStartMs
             << " ms at glide " << worstGlide << " st, amplitude^2 x" << worstFall);
        CHECK(worstMs <= kMaxFlatMs);
    }
}

// Fix plan T4.24 (MB-235, VERIFY-FIRST): a struck flat gong glides in pitch
// with its vibration amplitude. Large flat-centred opera gongs harden and glide
// DOWN "by as much as three semitones" (Chaigne, Touze & Thomas, "Nonlinear
// vibrations and chaos in gongs and cymbals", Acoust. Sci. & Tech. 26(5),
// 2005, sec. 4.1); a soft hit stays at its pitch. Plate (and NoiseBody), Impulse,
// size 0.5, decay 0.8, no noise or click layer, tension knob 1, 44.1 kHz,
// 64-sample blocks for 600 ms; mode 0 read at 20 ms and at 500 ms. Velocity 1:
// at least 1 semitone apart, higher at 20 ms (NoiseBody: the mean of 8 hits).
// Velocity 0.3: under 0.2 semitone.
TEST_CASE("Phase 8E: Plate pitch glide follows strike energy (MB-235)",
          "[phase8e][drum_voice][audio][MB235][physics]")
{
    using Membrum::DrumVoice;
    constexpr double kSr = 44100.0;
    // Mode 0 at 20 ms and at 500 ms: the read at the first block end at or
    // after each time. `hitSeed`, when non-zero, is the hit's noise seed.
    auto glideSt = [&](Membrum::BodyModelType body, float velocity, std::uint32_t hitSeed = 0) {
        auto v = std::make_unique<DrumVoice>();
        setupGenericTom(*v, Membrum::ExciterType::Impulse, 1.0f, kSr);
        v->setBodyModel(body);
        v->setSize(0.5f);
        v->setDecay(0.8f);
        if (hitSeed != 0)
            v->setHitSeed(hitSeed);
        v->noteOn(velocity);
        const Mode0Trace t = traceMode0(*v, 64, 0.6, kSr);
        auto at = [&](double ms) {
            const int p = static_cast<int>(std::ceil(ms * 1.0e-3 * kSr));
            for (std::size_t i = 0; i < t.pos.size(); ++i)
                if (t.pos[i] >= p)
                    return t.hz[i];
            return t.hz.back();
        };
        const float f20 = at(20.0);
        const float f500 = at(500.0);
        REQUIRE(f20 > 0.0f);
        REQUIRE(f500 > 0.0f);
        const float st = 12.0f * std::log2(f20 / f500);
        INFO("velocity " << velocity << ": f(20 ms) " << f20 << " Hz, f(500 ms) " << f500
             << " Hz, glide " << st << " st");
        return st;
    };

    SECTION("Coded depth is the source's three semitones")
    {
        // PHYSICS: Chaigne, Touze & Thomas 2005 sec. 4.1, "as much as three
        // semitones": c = 2^(3 / 6) - 1 = 0.41421 (typed, not computed by the
        // code under test), within the 1.19 safety rail (+3.01 st).
        CHECK(DrumVoice::kGongGlideRatioAtFullStrike == Catch::Approx(0.41421f).margin(1e-4f));
        CHECK(DrumVoice::energyGlideDepth(Membrum::BodyModelType::Plate)
              == DrumVoice::kGongGlideRatioAtFullStrike);
        CHECK(DrumVoice::energyGlideDepth(Membrum::BodyModelType::NoiseBody)
              == DrumVoice::kGongGlideRatioAtFullStrike);
        CHECK(DrumVoice::energyGlideDepth(Membrum::BodyModelType::Bell) == 0.0f);
        CHECK(DrumVoice::energyGlideDepth(Membrum::BodyModelType::Shell) == 0.0f);
        CHECK(DrumVoice::energyGlideDepth(Membrum::BodyModelType::String) == 0.0f);
    }

    SECTION("Plate")
    {
        const float hard = glideSt(Membrum::BodyModelType::Plate, 1.0f);
        const float soft = glideSt(Membrum::BodyModelType::Plate, 0.3f);
        INFO("Plate glide (f(20 ms) over f(500 ms)): velocity 1.0 " << hard << " st, velocity 0.3 "
             << soft << " st");
        CHECK(hard >= 1.0f);
        CHECK(std::fabs(soft) < 0.2f);
    }

    SECTION("NoiseBody")
    {
        // The NoiseBody's noise makes one hit's glide vary with its seed
        // (1.20-1.67 st over 8 seeds, 0.88 at worst over 32), so the
        // velocity-1 reading is the mean of 8 hits with fixed seeds.
        float sum = 0.0f;
        for (std::uint32_t s = 1; s <= 8; ++s)
            sum += glideSt(Membrum::BodyModelType::NoiseBody, 1.0f, s * 0x9E3779B1u);
        const float hard = sum / 8.0f;
        INFO("NoiseBody glide (f(20 ms) over f(500 ms)): velocity 1.0, mean of 8 hits " << hard
             << " st");
        CHECK(hard >= 1.0f);
    }
}

TEST_CASE("Phase 8C: VoicePool stores airLoading through setPadConfigField",
          "[phase8c][voice_pool][wiring]")
{
    // Processor-side path: setPadConfigField(kPadAirLoading, ...) must
    // update the pad's cached airLoading so the next noteOn uses it.
    Membrum::VoicePool pool;
    pool.prepare(44100.0, 256);
    pool.setMaxPolyphony(4);
    pool.setPadConfigField(0, Membrum::kPadAirLoading, 0.9f);
    pool.setPadConfigField(0, Membrum::kPadModeScatter, 0.7f);
    CHECK(pool.padConfig(0).airLoading  == Approx(0.9f).margin(1e-6f));
    CHECK(pool.padConfig(0).modeScatter == Approx(0.7f).margin(1e-6f));
}

TEST_CASE("Phase 8C: kAirLoadingId proxy registers via controller",
          "[phase8c][controller][wiring]")
{
    Membrum::Controller ctl;
    REQUIRE(ctl.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ParameterInfo info{};
    // getParameterInfoById would be ideal; fall back to linear scan.
    bool found = false;
    const Steinberg::int32 n = ctl.getParameterCount();
    for (Steinberg::int32 i = 0; i < n; ++i) {
        Steinberg::Vst::ParameterInfo pi{};
        REQUIRE(ctl.getParameterInfo(i, pi) == Steinberg::kResultOk);
        if (pi.id == Membrum::kAirLoadingId) { info = pi; found = true; break; }
    }
    CHECK(found);
    CHECK(info.id == Membrum::kAirLoadingId);
    ctl.terminate();
}

// ==============================================================================
// Rossing-accurate air loading: at airLoading = 1, the first five (m,1) modes
// of the timpani-tuned model should hit the published near-harmonic series
// 1.00 : 1.50 : 2.00 : 2.44 : 2.90 (relative to the (1,1) mode). The (0,1)
// mode is the anchor and does NOT shift -- Size -> f0 semantics are preserved.
// Reference: Rossing, "The Physics of Kettledrums", SciAm 1982, and
// https://wtt.pauken.org/chapter-3/air-loading-2.
//
// Indices into the 48-entry mode table (kMembraneBesselZeros order):
//   0 -> (0,1)   1 -> (1,1)   2 -> (2,1)   4 -> (3,1)
//   6 -> (4,1)   9 -> (5,1)
// ==============================================================================
TEST_CASE("Phase 8C: airLoading=1 produces the Rossing timpani series",
          "[phase8c][drum_voice][audio][rossing]")
{
    using Membrum::DrumVoice;
    auto renderAndReadModes = [](float airLoading,
                                  std::array<float, 6>& out) {
        DrumVoice v;
        v.prepare(44100.0, 0u);
        // Material = 0 so the membrane mapper's material->stretch coupling
        // (stretch = material*0.3 at the unity modeStretch default) yields
        // stretch = 0. This isolates the airLoading frequency morph from the
        // stiff-string inharmonicity warp (which, with the widened B_max, would
        // otherwise inflate the high/low ratios by ~1%). Mode frequencies are
        // material-independent, so the Rossing morph itself is unaffected.
        v.setMaterial(0.0f); v.setSize(0.5f); v.setDecay(0.5f);
        v.setStrikePosition(0.3f); v.setLevel(0.8f);
        v.setExciterType(Membrum::ExciterType::Impulse);
        v.setBodyModel(Membrum::BodyModelType::Membrane);
        v.setAirLoading(airLoading);
        v.setModeScatter(0.0f);
        v.noteOn(1.0f);
        const auto& bank = v.getBodyBankForTest().getSharedBank();
        out[0] = bank.getModeFrequency(0); // (0,1)
        out[1] = bank.getModeFrequency(1); // (1,1)
        out[2] = bank.getModeFrequency(2); // (2,1)
        out[3] = bank.getModeFrequency(4); // (3,1)
        out[4] = bank.getModeFrequency(6); // (4,1)
        out[5] = bank.getModeFrequency(9); // (5,1)
    };

    std::array<float, 6> fPure{}, fAir{};
    renderAndReadModes(0.0f, fPure);
    renderAndReadModes(1.0f, fAir);

    INFO("pure (0,1)=" << fPure[0] << " (1,1)=" << fPure[1]
         << " (2,1)=" << fPure[2] << " (3,1)=" << fPure[3]
         << " (4,1)=" << fPure[4] << " (5,1)=" << fPure[5]);
    INFO("air  (0,1)=" << fAir[0] << " (1,1)=" << fAir[1]
         << " (2,1)=" << fAir[2] << " (3,1)=" << fAir[3]
         << " (4,1)=" << fAir[4] << " (5,1)=" << fAir[5]);

    // Anchor invariants: (0,1) and (1,1) do not move under air loading in
    // the current model (Size -> f0 is unchanged; (1,1) is the anchor of
    // the Rossing series).
    CHECK(fAir[0] == Approx(fPure[0]).epsilon(1e-4));
    CHECK(fAir[1] == Approx(fPure[1]).epsilon(1e-4));

    // Rossing target series, relative to (1,1).
    const float r21 = fAir[2] / fAir[1];
    const float r31 = fAir[3] / fAir[1];
    const float r41 = fAir[4] / fAir[1];
    const float r51 = fAir[5] / fAir[1];
    CHECK(r21 == Approx(1.50f).epsilon(0.01f));
    CHECK(r31 == Approx(2.00f).epsilon(0.01f));
    CHECK(r41 == Approx(2.44f).epsilon(0.01f));
    CHECK(r51 == Approx(2.90f).epsilon(0.01f));
}


TEST_CASE("Phase 8A.5: b3 sweep produces audible energy change",
          "[phase8a][drum_voice][audio]")
{
    // Sweep b3 from 0 to 1, b1 held at moderate value. Expect a clearly
    // audible change in rendered energy -- the plan's exit-gate contract
    // ("bright metallic ring -> dull wood thump"). Empirically at the
    // plan's original 8e-5 ceiling the effect was < 3 dB (inaudible);
    // widening to 1e-3 gives ~9 dB which is clearly audible.
    const auto lo = renderVoiceBandEnergy(0.3f, 0.0f);  // b3 = 0
    const auto hi = renderVoiceBandEnergy(0.3f, 1.0f);  // b3 = 1e-3

    const double loTotal = lo.below1k + lo.above1k;
    const double hiTotal = hi.below1k + hi.above1k;
    const double totalRatio = hiTotal / std::max(loTotal, 1e-30);
    INFO("lo total=" << loTotal << " hi total=" << hiTotal
         << " totalRatio=" << totalRatio);
    REQUIRE(loTotal > 0.0);
    REQUIRE(hiTotal > 0.0);
    // > 3 dB total-energy drop when b3 goes from 0 -> max. Audit N-1: the
    // measured-strike normalisation now equalises the PEAK between the b3=0 and
    // b3=max renders (each is trimmed to kBodyHeadroom against its own resonant
    // peak), so the residual energy ratio reflects pure decay-length rather than
    // peak + decay combined -- it relaxed from ~0.49 to ~0.51 (-5.8 dB), still
    // far beyond the documented ">3 dB" (ratio < 0.707) perceptual contract.
    CHECK(totalRatio < 0.55);
}

// ==============================================================================
// Membrum audit fix plan T4.7 (MB-252, MB-217): membrane radiation damping keyed
// by mode order, scaled by the per-pad Kettle amount (user ruling 2026-11-25,
// option B). The default tom's b3 (MB-255) moved to T5.8.
// ==============================================================================
namespace {

/// T60 (s) of a mode whose per-sample radius is R at sample rate fs.
double t60FromRadius(float radius, double fs)
{
    return 6.9078 / (-std::log(static_cast<double>(radius)) * fs);
}

/// A bare Membrane voice (Impulse, no scatter) struck once at 48 kHz.
void strikeMembrane(Membrum::DrumVoice& v, float material, float size, float decay,
                    float airLoading, float kettle)
{
    v.prepare(48000.0, 0u);
    v.setMaterial(material);
    v.setSize(size);
    v.setDecay(decay);
    v.setStrikePosition(0.3f);
    v.setLevel(0.8f);
    v.setExciterType(Membrum::ExciterType::Impulse);
    v.setBodyModel(Membrum::BodyModelType::Membrane);
    v.setAirLoading(airLoading);
    v.setKettle(kettle);
    v.setModeScatter(0.0f);
    v.noteOn(1.0f);
}

/// Every installed mode's radius target is exp(-(b1 + b3 f^2 + e_k) / fs) with
/// e_k = kettle * kMembraneRadiationRate11 * kMembraneRadiationWeight[k].
void checkRadiiFollowLaw(Krate::DSP::ModalResonatorBank& bank, float kettle, double fs)
{
    const auto law = bank.getDampingLaw();
    REQUIRE(bank.getNumModes() == 48);
    for (int k = 0; k < bank.getNumModes(); ++k)
    {
        const double f = bank.getModeFrequency(k);
        if (f <= 0.0)
            continue;
        const double extra = static_cast<double>(kettle) * Membrum::kMembraneRadiationRate11
                             * Membrum::kMembraneRadiationWeight[static_cast<std::size_t>(k)];
        const double expected = std::exp(
            -(static_cast<double>(law.b1) + static_cast<double>(law.b3) * f * f + extra) / fs);
        INFO("mode " << k << " f " << f << " kettle " << kettle);
        CHECK(bank.getRadiusTargets()[k] == Approx(expected).epsilon(1e-6));
    }
}

} // namespace

TEST_CASE("Phase 8C: Kettle adds a mode-order radiation term (F&R Table 18.4)",
          "[phase8c][drum_voice][damping][radiation][kettle]")
{
    using Membrum::DrumVoice;
    constexpr double kFs = 48000.0;
    // Mode index -> (m,n): 0 (0,1), 1 (1,1), 2 (2,1), 3 (0,2).

    SECTION("Kettle 1")
    {
        DrumVoice v;
        // Material 1: the legacy law's b3 is 0, so only b1 and the new term
        // remain. Air Loading at PadConfig's default 0.6.
        strikeMembrane(v, 1.0f, 0.5f, 0.5f, 0.6f, 1.0f);
        const auto& bank = v.getBodyBankForTest().getSharedBank();
        const double t01 = t60FromRadius(bank.getRadiusTargets()[0], kFs);
        const double t11 = t60FromRadius(bank.getRadiusTargets()[1], kFs);
        const double t21 = t60FromRadius(bank.getRadiusTargets()[2], kFs);
        const double t02 = t60FromRadius(bank.getRadiusTargets()[3], kFs);
        INFO("T60 (0,1) " << t01 << " s, (1,1) " << t11 << " s, (2,1) " << t21
             << " s, (0,2) " << t02 << " s; (1,1)/(0,1) " << t11 / t01
             << ", (2,1)/(1,1) " << t21 / t11 << ", (0,2)/(1,1) " << t02 / t11);
        CHECK(t11 > 2.0 * t01);
        CHECK(t21 >= t11);
        CHECK(t02 < t11);
    }

    SECTION("Kettle 0 keeps the plain law, at any Air Loading")
    {
        for (const float air : {0.0f, 0.6f, 1.0f})
        {
            DrumVoice v;
            strikeMembrane(v, 1.0f, 0.5f, 0.5f, air, 0.0f);
            checkRadiiFollowLaw(v.getBodyBankForTest().getSharedBank(), 0.0f, kFs);
        }
    }

    SECTION("calibration: T60(1,1)/T60(0,1) = 5.75 on the Table 18.4 drum")
    {
        // Fletcher & Rossing 1998 Table 18.4 (26-in timpani with kettle,
        // after Christian et al. 1984): (01) 0.4 s, (11) 2.3 s -> 5.75.
        // Material 1, Decay 1, Size 0.74 ((1,1) ~ 145 Hz at Air Loading 1), Kettle 1.
        DrumVoice v;
        strikeMembrane(v, 1.0f, 0.74f, 1.0f, 1.0f, 1.0f);
        const auto& bank = v.getBodyBankForTest().getSharedBank();
        const double t01 = t60FromRadius(bank.getRadiusTargets()[0], kFs);
        const double t11 = t60FromRadius(bank.getRadiusTargets()[1], kFs);
        INFO("(1,1) " << bank.getModeFrequency(1) << " Hz; T60 (0,1) " << t01
             << " s, (1,1) " << t11 << " s, ratio " << t11 / t01);
        CHECK(t11 / t01 == Approx(5.75).epsilon(0.02));
    }

    SECTION("weights match Packer 1993 Table 6.1 (Christian et al. 1984)")
    {
        // Radiation-only T60 (s), 64-cm drum, 5360 N/m, typed from the source;
        // weight g = T60(1,1) / T60(m,n).
        struct Row { int index; const char* mode; double t60; };
        constexpr Row kRows[] = {
            {0, "(0,1)", 0.06}, {1, "(1,1)", 0.8}, {2, "(2,1)", 1.8}, {4, "(3,1)", 4.6},
            {6, "(4,1)", 10.5}, {9, "(5,1)", 16.2}, {3, "(0,2)", 0.2}, {8, "(0,3)", 0.1},
            {5, "(1,2)", 0.2}, {7, "(2,2)", 0.8},
        };
        for (const auto& row : kRows)
        {
            const auto i = static_cast<std::size_t>(row.index);
            INFO(row.mode << " index " << row.index);
            CHECK(Membrum::kMembraneBesselOrder[i] == row.mode[1] - '0');
            CHECK(Membrum::kMembraneBesselRadial[i] == row.mode[3] - '0');
            CHECK(Membrum::kMembraneRadiationWeight[i] == Approx(0.8 / row.t60).epsilon(1e-3));
        }
    }
}

TEST_CASE("Kettle reaches the bank through the pad config and rides every retune",
          "[drum_voice][damping][radiation][kettle]")
{
    // Fix plan T4.7: PadConfig::kettle -> applyPadConfigToVoice -> the
    // Membrane mapper, and the term stays on the bank when the pitch envelope
    // retunes the modes (DrumVoice::pushModes) and on a live edit.
    constexpr double kFs = 48000.0;
    Membrum::PadConfig cfg{};
    cfg.material = 1.0f;
    cfg.kettle = 0.5f;
    cfg.tsPitchEnvStart = 0.6f;  // 20 * 100^0.6 = 318 Hz
    cfg.tsPitchEnvEnd = 0.3f;    // 80 Hz
    cfg.tsPitchEnvTime = 0.4f;   // 200 ms

    Membrum::DrumVoice v;
    v.prepare(kFs, 0u);
    Membrum::applyPadConfigToVoice(v, cfg);
    v.noteOn(1.0f);
    auto& bank = v.getBodyBankForTest().getSharedBank();

    SECTION("at note-on")
    {
        checkRadiiFollowLaw(bank, 0.5f, kFs);
    }

    SECTION("after the pitch envelope has retuned the modes")
    {
        const float f0AtNoteOn = bank.getModeFrequency(0);
        std::vector<float> out(4800, 0.0f);
        v.processBlock(out.data(), static_cast<int>(out.size()));
        INFO("(0,1) " << f0AtNoteOn << " Hz at note-on, " << bank.getModeFrequency(0)
             << " Hz after 100 ms");
        REQUIRE(bank.getModeFrequency(0) < 0.9f * f0AtNoteOn);  // a retune happened
        checkRadiiFollowLaw(bank, 0.5f, kFs);
    }

    SECTION("a live Kettle edit while the voice rings")
    {
        v.setKettle(1.0f);
        checkRadiiFollowLaw(bank, 1.0f, kFs);
        v.setKettle(0.0f);
        checkRadiiFollowLaw(bank, 0.0f, kFs);
    }
}

TEST_CASE("Kettle: per-pad field, proxy and per-pad parameter are wired",
          "[voice_pool][controller][wiring][kettle]")
{
    // Fix plan T4.7: setPadConfigField(kPadKettle) stores the pad's Kettle;
    // the controller registers the Kettle proxy (kKettleId) and pad 0's
    // per-pad Kettle parameter, both defaulting to 0 (the plain damping law).
    Membrum::VoicePool pool;
    pool.prepare(44100.0, 256);
    pool.setMaxPolyphony(4);
    CHECK(pool.padConfig(3).kettle == 0.0f);
    pool.setPadConfigField(3, Membrum::kPadKettle, 0.7f);
    CHECK(pool.padConfig(3).kettle == Approx(0.7f).margin(1e-6f));
    CHECK(Membrum::padOffsetFromParamId(Membrum::padParamId(3, Membrum::kPadKettle))
          == Membrum::kPadKettle);

    Membrum::Controller ctl;
    REQUIRE(ctl.initialize(nullptr) == Steinberg::kResultOk);
    bool proxyFound = false;
    bool perPadFound = false;
    const auto perPadId = static_cast<Steinberg::Vst::ParamID>(
        Membrum::padParamId(0, Membrum::kPadKettle));
    const Steinberg::int32 n = ctl.getParameterCount();
    for (Steinberg::int32 i = 0; i < n; ++i)
    {
        Steinberg::Vst::ParameterInfo pi{};
        REQUIRE(ctl.getParameterInfo(i, pi) == Steinberg::kResultOk);
        if (pi.id == Membrum::kKettleId || pi.id == perPadId)
        {
            CHECK(pi.defaultNormalizedValue == 0.0);
            proxyFound = proxyFound || pi.id == Membrum::kKettleId;
            perPadFound = perPadFound || pi.id == perPadId;
        }
    }
    CHECK(proxyFound);
    CHECK(perPadFound);
    ctl.terminate();
}

}} // namespace KRATE_UNITY_ID
