// ==============================================================================
// Signal-path audit findings H-3 + M-1: the pitch envelope and Material Morph
// must drive ALL body types, not just Membrane.
// ==============================================================================
// Before the fix, updateBodyFundamental()/refreshBodyForMaterial() and the
// block-path refreshes early-returned for every non-Membrane body, so:
//   * H-3: an 808-style pitch drop on Plate/Shell/Bell/String/NoiseBody did
//     nothing -- the body's fundamental never moved (and not even the START
//     frequency was applied).
//   * M-1: a Material Morph sweep advanced its counter but never re-ran the
//     mapper for non-Membrane bodies, so only the static start value reached
//     the body.
//
// These tests reproduce both: they fail (sweep == 0, morph render == static
// render) on the buggy code and pass once the refresh paths are generalized.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/drum_voice.h"
#include "dsp/body_model_type.h"
#include "dsp/exciter_type.h"
#include "../bodies/body_test_helpers.h"

#include <artifact_detection.h>
#include <reverb_metrics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Membrum::BodyModelType;
using Membrum::DrumVoice;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int    kBlock      = 256;

// Render `numSamples` of a prepared, note-on voice into a flat vector.
std::vector<float> render(DrumVoice& v, int numSamples)
{
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(numSamples));
    std::array<float, kBlock> buf{};
    int remaining = numSamples;
    while (remaining > 0)
    {
        const int n = remaining < kBlock ? remaining : kBlock;
        buf.fill(0.0f);
        v.processBlock(buf.data(), n);
        for (int i = 0; i < n; ++i)
            out.push_back(buf[i]);
        remaining -= n;
    }
    return out;
}

const char* bodyName(BodyModelType t)
{
    switch (t)
    {
    case BodyModelType::Membrane:  return "Membrane";
    case BodyModelType::Plate:     return "Plate";
    case BodyModelType::Shell:     return "Shell";
    case BodyModelType::String:    return "String";
    case BodyModelType::Bell:      return "Bell";
    case BodyModelType::NoiseBody: return "NoiseBody";
    default:                       return "?";
    }
}

} // namespace

TEST_CASE("H-3: pitch envelope sweeps the modal fundamental on every modal body",
          "[membrum][audit][pitch_env]")
{
    // Plate/Shell/Bell/NoiseBody share the modal-bank fundamental that
    // getModeFrequency(0) reports; Membrane is the already-working control.
    const BodyModelType bodies[] = {
        BodyModelType::Membrane,
        BodyModelType::Plate,
        BodyModelType::Shell,
        BodyModelType::Bell,
        BodyModelType::NoiseBody,
    };

    for (BodyModelType body : bodies)
    {
        DYNAMIC_SECTION(bodyName(body))
        {
            DrumVoice v;
            v.prepare(kSampleRate);
            v.setBodyModel(body);
            v.setSize(0.5f);
            v.setMaterial(0.5f);

            // Steep downward 808-style sweep: 800 Hz -> 100 Hz over 60 ms.
            v.toneShaper().setPitchEnvStartHz(800.0f);
            v.toneShaper().setPitchEnvEndHz(100.0f);
            v.toneShaper().setPitchEnvTimeMs(60.0f);

            v.noteOn(1.0f);

            // Fundamental right after note-on -- the seed should already
            // reflect the START pitch, not the body's natural f0. Read the
            // frequency the bank is RUNNING at, not its target (MB-026).
            const float startFreq = v.bodyBank().getSharedBank().getLiveModeFrequency(0);

            // Render past the end of the sweep (60 ms ~= 2880 samples).
            (void)render(v, 4000);
            const float endFreq = v.bodyBank().getSharedBank().getLiveModeFrequency(0);

            INFO("body=" << bodyName(body)
                 << " startFreq=" << startFreq << " endFreq=" << endFreq);

            // Both must be real, non-zero fundamentals.
            REQUIRE(startFreq > 0.0f);
            REQUIRE(endFreq > 0.0f);

            // The sweep must drop the fundamental substantially (8:1 pitch
            // ratio -> well under half). Buggy code leaves it static.
            CHECK(endFreq < 0.5f * startFreq);
        }
    }
}

// MB-210 (T4.3): the String waveguide's pitch is its loop length, so the pitch
// envelope must retune the loop (WaveguideString::retune), not only the
// frequency smoother, which feeds nothing but the loss gain rho. Through
// setFrequency the loop stayed at 800 Hz (799.06 Hz measured) and rho was
// computed for 100 passes a second while the loop ran 800: the ring decayed
// about 6x too fast (T60 0.241 s against 1.500 s). J.O. Smith, PASP,
// "Extended Karplus-Strong Algorithm" (pitch = loop delay + tuning allpass);
// REALSIMPLE "One-Zero String Damping Filter" (rho = 0.001^(P T / t60), tied
// to the real loop period P).
TEST_CASE("H-3: pitch envelope moves the String waveguide's pitch and keeps its decay",
          "[membrum][audit][pitch_env]")
{
    using membrum_body_tests::findPeakFrequency;
    using membrum_body_tests::goertzelWindowMag;

    constexpr int kLen = static_cast<int>(kSampleRate * 2.0);
    constexpr int kHop = 480;  // 10 ms

    // Material 1 (flat loop gain), Decay 0.2219: T60 = 4 * exp(lerp(ln 0.3,
    // ln 3, d)) = 2 s (string_mapper.h), d = (ln 0.5 - ln 0.3) / ln 10.
    // `size` sets the String's natural f0 = 800 * 0.1^size.
    auto makeVoice = [](bool pitchEnv, float size) {
        auto v = std::make_unique<DrumVoice>();
        v->prepare(kSampleRate);
        v->setExciterType(Membrum::ExciterType::Impulse);
        v->setBodyModel(BodyModelType::String);
        v->setSize(size);
        v->setMaterial(1.0f);
        v->setDecay(0.2219f);
        // Isolate the body: silence the broadband layers.
        v->setNoiseLayerMix(0.0f);
        v->setClickLayerMix(0.0f);
        if (pitchEnv)
        {
            // 800 Hz -> 100 Hz over 120 ms (normalised: start 0.80103,
            // end 0.34949, time 0.24; default_kit.h documents the encodings).
            v->toneShaper().setPitchEnvStartHz(800.0f);
            v->toneShaper().setPitchEnvEndHz(100.0f);
            v->toneShaper().setPitchEnvTimeMs(120.0f);
        }
        v->noteOn(1.0f);
        return v;
    };
    auto renderPerSample = [](DrumVoice& v, int n) {
        std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
        for (auto& s : out)
            s = v.process();
        return out;
    };
    // The fundamental in 300-400 ms: the peak within half an octave of
    // 100 Hz (a coarse search, then a fine one around the coarse winner).
    // Material 1 keeps the upper harmonics strong, so the strongest peak of
    // the whole spectrum can be the 2nd harmonic (the flat reference's is);
    // fundamentalShareDb below makes sure the peak found is a real partial.
    // The window is Hann-weighted: through the rectangular window the 2nd
    // harmonic's side lobe pulled the flat reference's peak to 100.45 Hz
    // (+7.8 cents); Hann side lobes ten bins out are below -80 dB.
    constexpr int kWinFrom = static_cast<int>(kSampleRate * 0.3);
    constexpr int kWinLen  = static_cast<int>(kSampleRate * 0.1);
    auto hannWindow = [](const std::vector<float>& x) {
        std::vector<float> w(static_cast<std::size_t>(kWinLen));
        for (int i = 0; i < kWinLen; ++i)
        {
            const double h = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846
                                                  * static_cast<double>(i)
                                                  / static_cast<double>(kWinLen - 1));
            w[static_cast<std::size_t>(i)] = static_cast<float>(
                h * static_cast<double>(x[static_cast<std::size_t>(kWinFrom + i)]));
        }
        return w;
    };
    auto peakHz = [&](const std::vector<float>& x) {
        const auto w = hannWindow(x);
        const double coarse = findPeakFrequency(w.data(), kWinLen, kSampleRate,
                                                70.0, 140.0, 141);
        return findPeakFrequency(w.data(), kWinLen, kSampleRate,
                                 coarse - 1.0, coarse + 1.0, 401);
    };
    // Level of that peak against the strongest peak in 50-1000 Hz, in dB.
    auto fundamentalShareDb = [&](const std::vector<float>& x, double f0) {
        const auto w = hannWindow(x);
        const double strongest = findPeakFrequency(w.data(), kWinLen, kSampleRate,
                                                   50.0, 1000.0, 1901);
        const double a = static_cast<double>(
            goertzelWindowMag(w.data(), 0, kWinLen, kSampleRate, f0));
        const double b = static_cast<double>(
            goertzelWindowMag(w.data(), 0, kWinLen, kSampleRate, strongest));
        return 20.0 * std::log10(std::max(a, 1e-30) / std::max(b, 1e-30));
    };
    // T60 at `hz`: Goertzel energy per 10 ms hop from 300 ms, Schroeder fit.
    auto t60At = [](const std::vector<float>& x, double hz) {
        std::vector<double> e;
        for (int start = static_cast<int>(kSampleRate * 0.3);
             start + kHop <= static_cast<int>(x.size()); start += kHop)
        {
            const double m = static_cast<double>(
                goertzelWindowMag(x.data(), start, kHop, kSampleRate, hz));
            e.push_back(m * m);
        }
        return Krate::DSP::TestUtils::schroederT60(e, static_cast<double>(kHop) / kSampleRate);
    };
    auto cents = [](double f, double ref) { return 1200.0 * std::log2(f / ref); };

    // Swept: Size 0 (natural f0 800 Hz, the envelope's start).
    auto sweptBlock  = makeVoice(true, 0.0f);
    auto sweptSample = makeVoice(true, 0.0f);
    const auto blockAudio  = render(*sweptBlock, kLen);
    const auto sampleAudio = renderPerSample(*sweptSample, kLen);
    // Flat reference: no envelope, Size log10(800 / 100) = 0.90309 (100 Hz).
    auto flat = makeVoice(false, 0.90309f);
    const auto flatAudio = render(*flat, kLen);

    const double endBlock  = peakHz(blockAudio);
    const double endSample = peakHz(sampleAudio);
    const double flatF0    = peakHz(flatAudio);
    INFO("end pitch: processBlock " << endBlock << " Hz (" << cents(endBlock, 100.0)
         << " cents), process() " << endSample << " Hz (" << cents(endSample, 100.0)
         << " cents); flat reference " << flatF0 << " Hz");
    CHECK(std::abs(cents(endBlock, 100.0)) <= 5.0);
    CHECK(std::abs(cents(endSample, 100.0)) <= 5.0);
    // The 100 Hz peak is the string's own fundamental, not leakage: it is
    // within 20 dB of the strongest partial, as on the flat reference.
    const double shareSwept = fundamentalShareDb(blockAudio, endBlock);
    const double shareFlat  = fundamentalShareDb(flatAudio, flatF0);
    INFO("fundamental vs strongest peak: swept " << shareSwept << " dB, flat "
         << shareFlat << " dB");
    CHECK(shareSwept >= -20.0);
    // The two renderers stay equivalent.
    CHECK(std::abs(cents(endBlock, endSample)) <= 1.0);

    // The swept ring keeps the decay of the same string held at 100 Hz, on
    // both renderers.
    const double t60Swept       = t60At(blockAudio, endBlock);
    const double t60SweptSample = t60At(sampleAudio, endSample);
    const double t60Flat        = t60At(flatAudio, flatF0);
    INFO("T60 at the end pitch: swept " << t60Swept << " s (process() " << t60SweptSample
         << " s), flat " << t60Flat << " s");
    REQUIRE(t60Flat > 0.0);
    CHECK(t60Swept >= 0.85 * t60Flat);
    CHECK(t60Swept <= 1.15 * t60Flat);
    CHECK(t60SweptSample >= 0.85 * t60Flat);
    CHECK(t60SweptSample <= 1.15 * t60Flat);

    // No click in the sweep, on either renderer. Before the windowed-sinc
    // read of a moving loop (WaveguideString::readGlideSinc), the allpass
    // read gave 39 detections here: the Impulse exciter's energy near Nyquist
    // jumped a sample at every crossing of the tap's fraction, and this
    // lossless loop (Material 1) recirculated each jump.
    Krate::DSP::TestUtils::ClickDetectorConfig clickConfig{
        .sampleRate = static_cast<float>(kSampleRate),
        .frameSize = 512,
        .hopSize = 256,
        .detectionThreshold = 5.0f,
        .energyThresholdDb = -60.0f,
        .mergeGap = 5};
    Krate::DSP::TestUtils::ClickDetector detector(clickConfig);
    detector.prepare();
    const auto sweepLen = static_cast<std::size_t>(kSampleRate * 0.4);
    const auto clicksSwept  = detector.detect(blockAudio.data(), sweepLen);
    const auto clicksSample = detector.detect(sampleAudio.data(), sweepLen);
    const auto clicksFlat   = detector.detect(flatAudio.data(), sweepLen);
    INFO("clicks in the first 400 ms: swept " << clicksSwept.size() << " (process() "
         << clicksSample.size() << "), flat " << clicksFlat.size());
    CHECK(clicksSwept.empty());
    CHECK(clicksSample.empty());
}

TEST_CASE("M-1: Material Morph re-runs the mapper on a non-Membrane body",
          "[membrum][audit][material_morph]")
{
    // A Plate whose material morphs 0 -> 1 over the note must render
    // differently from a Plate held statically at material 0. On the buggy
    // code the morph counter advances but the Plate mapper is never
    // re-applied, so only the static start value (0) reaches the body and the
    // two renders are identical.
    auto makePlate = [](bool morph) {
        auto v = std::make_unique<DrumVoice>();
        v->prepare(kSampleRate);
        v->setBodyModel(BodyModelType::Plate);
        v->setSize(0.5f);
        v->setStrikePosition(0.3f);
        v->setMaterial(0.0f);  // static baseline == morph start value
        if (morph)
        {
            auto& mm = v->unnaturalZone().materialMorph;
            mm.setEnabled(true);
            mm.setStart(0.0f);
            mm.setEnd(1.0f);
            mm.setDurationMs(120.0f);
        }
        v->noteOn(1.0f);
        return v;
    };

    auto staticPlate = makePlate(false);
    auto morphPlate  = makePlate(true);

    const auto staticAudio = render(*staticPlate, 12000);
    const auto morphAudio  = render(*morphPlate, 12000);

    REQUIRE(staticAudio.size() == morphAudio.size());
    double maxDiff = 0.0;
    for (std::size_t i = 0; i < staticAudio.size(); ++i)
        maxDiff = std::max(maxDiff,
            std::abs(static_cast<double>(staticAudio[i] - morphAudio[i])));
    INFO("Plate static-vs-morph maxDiff=" << maxDiff);
    CHECK(maxDiff > 1e-4);
}

TEST_CASE("Default-off: no pitch env leaves the modal fundamental static",
          "[membrum][audit][pitch_env]")
{
    // Guards against spurious per-block retuning when the envelope is disabled.
    DrumVoice v;
    v.prepare(kSampleRate);
    v.setBodyModel(BodyModelType::Plate);
    v.setSize(0.5f);
    v.noteOn(1.0f);  // pitchEnvTimeMs == 0 -> inactive

    const float f0 = v.bodyBank().getSharedBank().getModeFrequency(0);
    (void)render(v, 4000);
    const float f1 = v.bodyBank().getSharedBank().getModeFrequency(0);

    using Catch::Matchers::WithinRel;
    CHECK_THAT(f1, WithinRel(f0, 1e-3f));
}

// Fix plan T4.43: on a Membrane the pitch envelope's excursion from End
// follows the strike energy relative to a full-velocity strike, E = v^2 (the
// striker's kinetic energy 1/2 m v^2 at a fixed mass; the quasistatic tension
// rise is linear in that energy: Marogna, Avanzini & Bank, DAFx-10, eq. 20).
// The modal fundamental is pitch x a fixed mode ratio, so the seeded start
// mode frequency sits at End + E (Start - End) on it too. The expected depths
// are typed from E = v^2: 0.25 at v = 0.5, (30/127)^2 = 0.0558 at v = 30/127.
// Full velocity, a sustained drive (Friction) and a voice reused after a soft
// note keep the configured envelope.
TEST_CASE("T4.43: a softer strike starts a Membrane's pitch envelope nearer its end (depth v^2)",
          "[membrum][pitch_env][velocity]")
{
    auto startAndEnd = [](DrumVoice& v, float velocity) {
        v.noteOn(velocity);
        const float start = v.bodyBank().getSharedBank().getLiveModeFrequency(0);
        (void)render(v, 4000);  // past the 60 ms sweep
        const float end = v.bodyBank().getSharedBank().getLiveModeFrequency(0);
        return std::array<float, 2>{start, end};
    };
    auto makeVoice = [](Membrum::ExciterType exciter) {
        auto v = std::make_unique<DrumVoice>();
        v->prepare(kSampleRate);
        v->setExciterType(exciter);
        v->setBodyModel(BodyModelType::Membrane);
        v->setSize(0.5f);
        v->setMaterial(0.5f);
        v->toneShaper().setPitchEnvStartHz(800.0f);
        v->toneShaper().setPitchEnvEndHz(100.0f);
        v->toneShaper().setPitchEnvTimeMs(60.0f);
        return v;
    };
    auto depthAt = [&](Membrum::ExciterType exciter, float velocity) {
        auto full = makeVoice(exciter);
        const auto f1 = startAndEnd(*full, 1.0f);
        auto soft = makeVoice(exciter);
        const auto fv = startAndEnd(*soft, velocity);
        INFO("v " << velocity << ": start " << fv[0] << " Hz, end " << fv[1] << " Hz; v 1: start "
                  << f1[0] << " Hz, end " << f1[1] << " Hz");
        REQUIRE(f1[0] > 2.0f * f1[1]);
        CHECK(fv[1] == f1[1]);  // both settle on End
        return (fv[0] - f1[1]) / (f1[0] - f1[1]);
    };

    using Catch::Matchers::WithinAbs;
    CHECK_THAT(depthAt(Membrum::ExciterType::Mallet, 0.5f), WithinAbs(0.25, 1e-3));
    CHECK_THAT(depthAt(Membrum::ExciterType::Impulse, 0.5f), WithinAbs(0.25, 1e-3));
    CHECK_THAT(depthAt(Membrum::ExciterType::Mallet, 30.0f / 127.0f), WithinAbs(0.0558, 1e-3));
    CHECK_THAT(depthAt(Membrum::ExciterType::Friction, 0.5f), WithinAbs(1.0, 1e-6));

    // A soft note does not leave its depth on the voice: the next
    // full-velocity note sweeps exactly as on a fresh voice.
    auto fresh = makeVoice(Membrum::ExciterType::Mallet);
    fresh->noteOn(1.0f);
    const float freshStart = fresh->bodyBank().getSharedBank().getLiveModeFrequency(0);
    (void)render(*fresh, 1000);
    const float freshMid = fresh->bodyBank().getSharedBank().getLiveModeFrequency(0);
    auto reused = makeVoice(Membrum::ExciterType::Mallet);
    (void)startAndEnd(*reused, 0.3f);
    reused->noteOn(1.0f);
    CHECK(reused->bodyBank().getSharedBank().getLiveModeFrequency(0) == freshStart);
    (void)render(*reused, 1000);
    CHECK(reused->bodyBank().getSharedBank().getLiveModeFrequency(0) == freshMid);
}

}} // namespace KRATE_UNITY_ID
