// ==============================================================================
// Vorago_DryPitchedRateAttribution (block-rate audit T5.42, BR-223)
// ==============================================================================
// BR-223: Vorago's dry-pitched scenario (the hook file's "dry-pitched": the
// harmonic cloud alone, no mutation, drift or inharmonicity, envelope stage 0
// 150 ms, release 800 ms, noise -96 dB, sub tones -60 dB, smear, body, space,
// resonance, ecology, ecosystem, bloom and life at 0, event rate 0.1) differs
// from 44.1 kHz in its 24-band spectrum at every rate from 88.2 kHz up. This
// case renders that configuration, A3 for 2 s, at 44.1, 96 and 192 kHz at five
// depths, all deterministic:
//
//   engine    VoragoEngine with the macro matrix applied (macros at their
//             neutrals, bases = the matrix literals plus the dry-pitched values)
//   eng-nostft  the same engine built without its smear and atmosphere-blur
//             STFT stages (VoragoEngineConfig), which splits the engine's stages
//             (eng-nosmear / eng-noblur leave out one STFT stage each, to name
//             which one an "engine" attribution belongs to)
//   voice    one VoragoVoice with the same voice rows
//   cloud     that voice's HarmonicCloud alone (rendered in control chunks)
//   envelope  that voice's amplitude envelope alone (its value at the end of
//             each control chunk, interpolated, times an ideal 220 Hz sine)
//
// and prints, per depth and rate, the probe's features against 44.1 kHz (band
// distance, the worst band, the band from 108.6 Hz, onset, 10-90 % attack,
// decay), then an ATTRIBUTION line per metric and rate naming the smallest
// depth whose numbers already break the bar while every depth around it breaks
// too (an inner break the outer depth does not show is masked there and names
// nothing). For the voice depth it also prints
// short-time spectra of the first 200 ms and of 1.0-1.9 s, which say whether
// the 108.6 Hz content is transient or steady. The printed table is the record;
// the case asserts B4 only (finite, not silent) and that every depth rendered.
//
// The features are those of the block-rate probe (tests/test_helpers/
// block_rate_probe.h: energySpectrum, bandEnergiesDb, envelopeTrace, firstRise,
// firstFall, maxIn), test-local because that header includes the VST3 SDK,
// which the dsp test targets do not link, and because Krate::DSP::FFT stops at
// 8192 points while the probe's band metric needs its >= 1 s zero-padded
// transform (1 Hz bins or finer; band 4 is 31 Hz wide).
// ==============================================================================

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/effects/cavern_verb.h>
#include <krate/dsp/systems/vorago_engine.h>
#include <krate/dsp/systems/vorago_macro_matrix.h>
#include <krate/dsp/systems/vorago_voice.h>

#include "vorago_voice_test_helpers.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr std::array<double, 3> kAttrRates{44100.0, 96000.0, 192000.0};
constexpr std::array<const char*, 3> kAttrRateNames{"44.1k", "96k", "192k"};
constexpr double kAttrNoteOnS = 0.1;
constexpr double kAttrNoteLenS = 2.0;
constexpr double kAttrRenderS = 3.0;      // note end 2.1 s + the 800 ms release + margin
constexpr std::uint8_t kAttrNote = 57;    // A3
constexpr std::uint8_t kAttrVelocity = 102;  // round(0.8 * 127): the hook's velocity 0.8
constexpr double kAttrA3Hz = 220.0;
constexpr std::size_t kAttrHostBlock = 512;
constexpr std::size_t kAttrChunk = VoragoVoice::kControlChunkSamples;

// The probe's constants (block_rate_probe.h): 24 log bands 40 Hz - 16 kHz, a
// 10 kHz envelope trace, the RMS window clamp(2 / fLow, 2 ms, 50 ms), fLow = A3.
constexpr int kAttrNumBands = 24;
constexpr double kAttrBandLoHz = 40.0;
constexpr double kAttrBandHiHz = 16000.0;
constexpr double kAttrTraceRate = 10000.0;
constexpr double kAttrEnvWindowS = 2.0 / kAttrA3Hz;
constexpr int kAttrBand108 = 4;  // [108.6, 139.4) Hz

// The bars of the probe's rate rows.
constexpr double kBandDistanceBarDb = 1.5;
constexpr double kOnsetBarMs = 1.0;
constexpr double kTimeBarFraction = 0.02;  // attack / decay: max(2 % of 44.1k, 1 ms)

// EngineNoSmear / EngineNoBlur leave out one STFT stage each; they split an
// "engine" attribution between the two and are not a step of the chain.
enum class AttrDepth : std::uint8_t {
    Engine = 0,
    EngineNoSmear,
    EngineNoBlur,
    EngineNoStft,
    Voice,
    Cloud,
    Envelope,
    Count
};
constexpr std::array<const char*, 7> kAttrDepthNames{"engine",     "eng-nosmear", "eng-noblur", "eng-nostft",
                                                     "voice",      "cloud",       "envelope"};
constexpr std::size_t kAttrNumDepths = static_cast<std::size_t>(AttrDepth::Count);

struct AttrRender {
    double sampleRate = 0.0;
    double noteOnS = 0.0;
    double noteOffS = 0.0;
    std::vector<float> l;
    std::vector<float> r;
};

struct AttrFeatures {
    std::vector<double> bandsDb;
    std::vector<double> earlyBandsDb;   // [note on, + 200 ms), Hann
    std::vector<double> steadyBandsDb;  // [1.0 s, 1.9 s), Hann
    double onsetMs = -1.0;
    double attackMs = -1.0;
    double decayMs = -1.0;
    double peak = 0.0;
    bool finite = true;
};

[[nodiscard]] std::size_t alignedToChunk(double seconds, double sr) {
    const auto s = static_cast<std::size_t>(std::llround(seconds * sr));
    return (s / kAttrChunk) * kAttrChunk;
}

// ---- the dry-pitched configuration ------------------------------------------

void setDryPitchedBases(VoragoMacroMatrix& m) {
    using T = VoragoMacroTarget;
    m.setMacros(VoragoMacroValues{});
    m.setTargetBase(T::CloudMutation, 0.0f);
    m.setTargetBase(T::CloudInharmonicity, 0.0f);
    m.setTargetBase(T::CloudDriftDepthCents, 0.0f);
    m.setTargetBase(T::NoiseLevelDb, -96.0f);
    m.setTargetBase(T::ResonanceMix, 0.0f);
    m.setTargetBase(T::EcologyMix, 0.0f);
    m.setTargetBase(T::BodyMix, 0.0f);
    m.setTargetBase(T::EcosystemDepth, 0.0f);
    m.setTargetBase(T::EventRateScale, 0.1f);
    m.setTargetBase(T::BloomDepth, 0.0f);
    m.setTargetBase(T::BreathingDepth, 0.0f);
    m.setTargetBase(T::TidalDepth, 0.0f);
    m.setTargetBase(T::SmearAmount, 0.0f);
    m.setTargetBase(T::GhostPeakLevel, 0.0f);  // the plugin's default (ghost_params.h)
}

/// The voice rows VoragoMacroMatrix::apply writes. With every macro at its
/// neutral each contribution is exactly 0, so the value is the target's base.
void applyVoiceRows(VoragoVoice& v, const VoragoMacroMatrix& m) {
    using T = VoragoMacroTarget;
    v.setRichness(m.getTargetBase(T::CloudRichness));
    v.setSpectralTiltDb(m.getTargetBase(T::CloudSpectralTiltDb));
    v.setMutation(m.getTargetBase(T::CloudMutation));
    v.setInharmonicity(m.getTargetBase(T::CloudInharmonicity));
    v.setDriftDepthCents(m.getTargetBase(T::CloudDriftDepthCents));
    v.setNoiseLevelDb(m.getTargetBase(T::NoiseLevelDb));
    v.setNoiseWakeBase(m.getTargetBase(T::NoiseWakeBase));
    v.setNoiseWanderRate(m.getTargetBase(T::NoiseWanderRate));
    v.setResonanceGravity(m.getTargetBase(T::ResonanceGravity));
    v.setResonanceMix(m.getTargetBase(T::ResonanceMix));
    v.setResonanceWanderRate(m.getTargetBase(T::ResonanceWanderRate));
    v.setEcologyMix(m.getTargetBase(T::EcologyMix));
    v.setEcologyLoopGain(m.getTargetBase(T::EcologyLoopGain));
    v.setBodyBlend(m.getTargetBase(T::BodyBlend));
    v.setBodyDamping(m.getTargetBase(T::BodyDamping));
    v.setBodyResonance(m.getTargetBase(T::BodyResonance));
    v.setBodyMix(m.getTargetBase(T::BodyMix));
    v.setEcosystemDepth(m.getTargetBase(T::EcosystemDepth));
    v.setEventRateScale(m.getTargetBase(T::EventRateScale));
    v.setBloomDepth(m.getTargetBase(T::BloomDepth));
    v.setBloomSpawnRateHz(m.getTargetBase(T::BloomSpawnRateHz));
    v.setBreathingDepth(m.getTargetBase(T::BreathingDepth));
    v.setBreathingIrregularity(m.getTargetBase(T::BreathingIrregularity));
    v.setTidalDepth(m.getTargetBase(T::TidalDepth));
    v.setResonanceOctaveLock(m.getTargetBase(T::ResonanceOctaveLock));
}

// ---- the four depths -----------------------------------------------------------

/// @p smear / @p blur false build the engine without the smear or the
/// atmosphere's blur STFT stage, which splits the engine's own stages: each
/// STFT stage, and the rest (sub engine, ghost tap, sum gain, output stage).
[[nodiscard]] AttrRender renderEngine(double sr, bool smear, bool blur, std::size_t& latencyOut) {
    AttrRender out;
    out.sampleRate = sr;
    const std::size_t total = static_cast<std::size_t>(std::llround(kAttrRenderS * sr));
    const std::size_t on = alignedToChunk(kAttrNoteOnS, sr);
    const std::size_t off = on + alignedToChunk(kAttrNoteLenS, sr);

    auto engine = std::make_unique<VoragoEngine>();  // ~1 MB: never on the stack
    VoragoEngineConfig cfg{};
    cfg.smearEnabled = smear;
    cfg.atmosBlurEnabled = blur;
    engine->prepare(sr, cfg);
    VoragoMacroMatrix matrix;
    setDryPitchedBases(matrix);
    matrix.apply(*engine);
    engine->setEnvelopeStageTimeMs(0, 150.0f);
    engine->setEnvelopeReleaseMs(800.0f);
    for (std::size_t t = 0; t < 3; ++t) {
        engine->setSubToneLevelDb(t, -60.0f);
    }
    const std::size_t latency = engine->getLatencySamples();
    latencyOut = latency;

    std::vector<float> l(total + latency, 0.0f);
    std::vector<float> r(total + latency, 0.0f);
    std::size_t pos = 0;
    const auto renderTo = [&](std::size_t end) {
        while (pos < end) {
            const std::size_t n = std::min(kAttrHostBlock, end - pos);
            engine->processStereoBlock(l.data() + pos, r.data() + pos, n);
            pos += n;
        }
    };
    renderTo(on);
    engine->noteOn(kAttrNote, kAttrVelocity);
    renderTo(off);
    engine->noteOff(kAttrNote);
    renderTo(total + latency);

    // The probe measures the render shifted by the reported latency.
    out.l.assign(l.begin() + static_cast<std::ptrdiff_t>(latency), l.end());
    out.r.assign(r.begin() + static_cast<std::ptrdiff_t>(latency), r.end());
    out.noteOnS = static_cast<double>(on) / sr;
    out.noteOffS = static_cast<double>(off) / sr;
    return out;
}

[[nodiscard]] std::unique_ptr<VoragoVoice> makeDryPitchedVoice(double sr) {
    auto v = std::make_unique<VoragoVoice>();
    v->setSeed(1u);
    v->prepare(sr, VoragoVoiceConfig{});
    VoragoMacroMatrix matrix;
    setDryPitchedBases(matrix);
    applyVoiceRows(*v, matrix);
    v->setEnvelopeStageTimeMs(0, 150.0f);
    v->setEnvelopeReleaseMs(800.0f);
    return v;
}

/// The voice depth and, from the same render, the envelope depth: the
/// envelope's value at the end of each control chunk, linearly interpolated
/// to the sample grid, times an ideal 220 Hz sine.
void renderVoiceAndEnvelope(double sr, AttrRender& voiceOut, AttrRender& envOut) {
    const std::size_t total = alignedToChunk(kAttrRenderS, sr);
    const std::size_t on = alignedToChunk(kAttrNoteOnS, sr);
    const std::size_t off = on + alignedToChunk(kAttrNoteLenS, sr);
    auto v = makeDryPitchedVoice(sr);

    voiceOut.sampleRate = sr;
    voiceOut.l.assign(total, 0.0f);
    voiceOut.r.assign(total, 0.0f);
    std::vector<double> envAtChunkEnd(total / kAttrChunk, 0.0);
    for (std::size_t c = 0; c * kAttrChunk < total; ++c) {
        const std::size_t s = c * kAttrChunk;
        if (s == on) {
            v->noteOn(static_cast<float>(kAttrA3Hz), static_cast<float>(kAttrVelocity) / 127.0f);
        }
        if (s == off) {
            v->noteOff();
        }
        v->processStereoBlock(voiceOut.l.data() + s, voiceOut.r.data() + s, kAttrChunk);
        envAtChunkEnd[c] = static_cast<double>(v->getEnvelopeOutput());
    }

    envOut.sampleRate = sr;
    envOut.l.assign(total, 0.0f);
    envOut.r.assign(total, 0.0f);
    for (std::size_t i = 0; i < total; ++i) {
        // Chunk c's value belongs to its last sample, c * 64 + 63.
        const double x = (static_cast<double>(i) - static_cast<double>(kAttrChunk - 1))
                         / static_cast<double>(kAttrChunk);
        double e = 0.0;
        if (x >= 0.0) {
            const auto c0 = static_cast<std::size_t>(x);
            const double f = x - static_cast<double>(c0);
            const double e0 = envAtChunkEnd[c0];
            const double e1 = (c0 + 1 < envAtChunkEnd.size()) ? envAtChunkEnd[c0 + 1] : e0;
            e = e0 + (e1 - e0) * f;
        } else {
            e = envAtChunkEnd[0] * (static_cast<double>(i) + 1.0) / static_cast<double>(kAttrChunk);
        }
        const double t = static_cast<double>(i) / sr;
        const auto y = static_cast<float>(e * std::sin(2.0 * std::numbers::pi * kAttrA3Hz * t));
        envOut.l[i] = y;
        envOut.r[i] = y;
    }
    voiceOut.noteOnS = envOut.noteOnS = static_cast<double>(on) / sr;
    voiceOut.noteOffS = envOut.noteOffS = static_cast<double>(off) / sr;
}

[[nodiscard]] AttrRender renderCloud(double sr) {
    AttrRender out;
    out.sampleRate = sr;
    const std::size_t total = alignedToChunk(kAttrRenderS, sr);
    const std::size_t on = alignedToChunk(kAttrNoteOnS, sr);
    const std::size_t off = on + alignedToChunk(kAttrNoteLenS, sr);
    auto v = makeDryPitchedVoice(sr);
    HarmonicCloud& cloud = VoragoVoiceTestHelpers::mutableCloud(*v);
    out.l.assign(total, 0.0f);
    out.r.assign(total, 0.0f);
    for (std::size_t s = 0; s < total; s += kAttrChunk) {
        if (s == on) {
            v->noteOn(static_cast<float>(kAttrA3Hz), static_cast<float>(kAttrVelocity) / 127.0f);
        }
        if (s == off) {
            v->noteOff();
        }
        cloud.processStereoBlock(out.l.data() + s, out.r.data() + s, kAttrChunk);
    }
    out.noteOnS = static_cast<double>(on) / sr;
    out.noteOffS = static_cast<double>(off) / sr;
    return out;
}

// ---- the probe's features (block_rate_probe.h) ---------------------------------

void fftInPlace(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> u = a[i + k];
                const std::complex<double> t = a[i + k + len / 2] * w;
                a[i + k] = u + t;
                a[i + k + len / 2] = u - t;
                w *= wl;
            }
        }
    }
}

/// bandEnergiesDb(energySpectrum(...)) of [from, to), zero-padded to at least
/// 1 s. @p hann windows the segment (the short-time spectra only; the full
/// render is unwindowed, as in the probe).
[[nodiscard]] std::vector<double> bandLevelsDb(const AttrRender& r, std::size_t from, std::size_t to,
                                               bool hann) {
    const double sr = r.sampleRate;
    to = std::min(to, r.l.size());
    const std::size_t len = to > from ? to - from : 0;
    std::size_t n = 2;
    while (n < std::max(len, static_cast<std::size_t>(sr))) {
        n <<= 1;
    }
    const double df = sr / static_cast<double>(n);
    std::vector<double> energy(n / 2 + 1, 0.0);
    std::vector<std::complex<double>> a(n);
    for (const std::vector<float>* ch : {&r.l, &r.r}) {
        std::fill(a.begin(), a.end(), std::complex<double>{});
        for (std::size_t i = 0; i < len; ++i) {
            double w = 1.0;
            if (hann && len > 1) {
                w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i)
                                         / static_cast<double>(len - 1));
            }
            a[i] = static_cast<double>((*ch)[from + i]) * w;
        }
        fftInPlace(a);
        for (std::size_t k = 1; k < n / 2; ++k) {
            energy[k] += 2.0 * std::norm(a[k]) / static_cast<double>(n) / sr;
        }
    }
    std::vector<double> e(kAttrNumBands, 0.0);
    const double ratio = std::pow(kAttrBandHiHz / kAttrBandLoHz, 1.0 / kAttrNumBands);
    for (std::size_t k = 1; k < energy.size(); ++k) {
        const double f = static_cast<double>(k) * df;
        if (f < kAttrBandLoHz || f >= kAttrBandHiHz) {
            continue;
        }
        const int b = std::min(kAttrNumBands - 1,
                               static_cast<int>(std::floor(std::log(f / kAttrBandLoHz) / std::log(ratio))));
        e[static_cast<std::size_t>(b)] += energy[k];
    }
    double mx = 0.0;
    for (const double v : e) {
        mx = std::max(mx, v);
    }
    std::vector<double> db(kAttrNumBands);
    for (std::size_t b = 0; b < db.size(); ++b) {
        db[b] = 10.0 * std::log10(std::max(e[b], (mx * 1e-6) + 1e-300));
    }
    return db;
}

[[nodiscard]] std::vector<double> envelopeTrace(const AttrRender& r) {
    const double sr = r.sampleRate;
    const std::size_t n = r.l.size();
    const auto w = static_cast<std::size_t>(std::max<long long>(1, std::llround(kAttrEnvWindowS * sr)));
    std::vector<double> inst(n, 0.0);
    std::vector<double> p(n, 0.0);
    double acc = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const double xl = r.l[i];
        const double xr = r.r[i];
        inst[i] = ((xl * xl) + (xr * xr)) / 2.0;
        acc += inst[i];
        if (i >= w) {
            acc -= inst[i - w];
        }
        p[i] = std::sqrt(std::max(0.0, acc / static_cast<double>(w)));
    }
    const auto m = static_cast<std::size_t>(static_cast<double>(n) / sr * kAttrTraceRate);
    std::vector<double> trace(m, 0.0);
    for (std::size_t k = 0; k < m; ++k) {
        const double pos = static_cast<double>(k) / kAttrTraceRate * sr;
        const auto i0 = static_cast<std::size_t>(pos);
        const double f = pos - static_cast<double>(i0);
        if (i0 + 1 < n) {
            trace[k] = (p[i0] * (1.0 - f)) + (p[i0 + 1] * f);
        } else if (i0 < n) {
            trace[k] = p[i0];
        }
    }
    return trace;
}

[[nodiscard]] double firstRise(const std::vector<double>& tr, double t0, double t1, double level) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, std::ceil(t0 * kAttrTraceRate)));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kAttrTraceRate)));
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] >= level) {
            if (k == k0 || tr[k] == tr[k - 1]) {
                return static_cast<double>(k) / kAttrTraceRate;
            }
            const double f = (level - tr[k - 1]) / (tr[k] - tr[k - 1]);
            return (static_cast<double>(k - 1) + f) / kAttrTraceRate;
        }
    }
    return -1.0;
}

[[nodiscard]] double firstFall(const std::vector<double>& tr, double t0, double t1, double level) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, std::ceil(t0 * kAttrTraceRate)));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kAttrTraceRate)));
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] <= level) {
            if (k == k0 || tr[k] == tr[k - 1]) {
                return static_cast<double>(k) / kAttrTraceRate;
            }
            const double f = (tr[k - 1] - level) / (tr[k - 1] - tr[k]);
            return (static_cast<double>(k - 1) + f) / kAttrTraceRate;
        }
    }
    return -1.0;
}

[[nodiscard]] double maxIn(const std::vector<double>& tr, double t0, double t1, double* at = nullptr) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, t0 * kAttrTraceRate));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kAttrTraceRate)));
    double m = 0.0;
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] > m) {
            m = tr[k];
            if (at != nullptr) {
                *at = static_cast<double>(k) / kAttrTraceRate;
            }
        }
    }
    return m;
}

[[nodiscard]] AttrFeatures extract(const AttrRender& r) {
    AttrFeatures f;
    for (std::size_t i = 0; i < r.l.size(); ++i) {
        if (!detail::isFinite(r.l[i]) || !detail::isFinite(r.r[i])) {
            f.finite = false;
            return f;
        }
        f.peak = std::max({f.peak, static_cast<double>(std::fabs(r.l[i])), static_cast<double>(std::fabs(r.r[i]))});
    }
    const double sr = r.sampleRate;
    f.bandsDb = bandLevelsDb(r, 0, r.l.size(), false);
    const auto on = static_cast<std::size_t>(std::llround(r.noteOnS * sr));
    f.earlyBandsDb = bandLevelsDb(r, on, on + static_cast<std::size_t>(std::llround(0.2 * sr)), true);
    f.steadyBandsDb = bandLevelsDb(r, static_cast<std::size_t>(std::llround(1.0 * sr)),
                                   static_cast<std::size_t>(std::llround(1.9 * sr)), true);

    const std::vector<double> tr = envelopeTrace(r);
    const double t = r.noteOnS;
    const double noteEnd = r.noteOffS;
    // Onset: the first rise, from the event on, to 10 % of the peak of the next 200 ms.
    const double pk200 = maxIn(tr, t, t + 0.2);
    if (pk200 > 1e-7) {
        const double x = firstRise(tr, t, t + 0.2, 0.1 * pk200);
        if (x >= 0.0) {
            f.onsetMs = 1000.0 * (x - t);
        }
    }
    // Attack (10-90 %) and decay (to 50 % after the peak) of the note.
    double pkAt = t;
    const double pk = maxIn(tr, t, noteEnd, &pkAt);
    if (pk > 1e-7) {
        const double a10 = firstRise(tr, t - 0.005, noteEnd, 0.1 * pk);
        const double a90 = firstRise(tr, t - 0.005, noteEnd, 0.9 * pk);
        if (a10 >= 0.0 && a90 >= a10) {
            f.attackMs = 1000.0 * (a90 - a10);
        }
        const double d = firstFall(tr, pkAt, noteEnd, 0.5 * pk);
        if (d >= 0.0) {
            f.decayMs = 1000.0 * (d - pkAt);
        }
    }
    return f;
}

struct BandCompare {
    double distance = 0.0;
    int worst = 0;
    double worstDb = 0.0;
    double band108Db = 0.0;
};

[[nodiscard]] BandCompare compareBands(const std::vector<double>& here, const std::vector<double>& ref) {
    BandCompare c;
    double s2 = 0.0;
    for (std::size_t b = 0; b < here.size(); ++b) {
        const double d = here[b] - ref[b];
        s2 += d * d;
        if (std::fabs(d) > std::fabs(c.worstDb)) {
            c.worstDb = d;
            c.worst = static_cast<int>(b);
        }
    }
    c.distance = std::sqrt(s2 / static_cast<double>(here.size()));
    c.band108Db = here[kAttrBand108] - ref[kAttrBand108];
    return c;
}

[[nodiscard]] double bandLoHz(int b) {
    return kAttrBandLoHz * std::pow(kAttrBandHiHz / kAttrBandLoHz, static_cast<double>(b) / kAttrNumBands);
}

[[nodiscard]] double relativeToStrongest(const std::vector<double>& db, int b) {
    return db[static_cast<std::size_t>(b)] - *std::max_element(db.begin(), db.end());
}

[[nodiscard]] bool timeBreaks(double here, double ref, double fraction) {
    if (here < 0.0 || ref < 0.0) {
        return here >= 0.0 || ref >= 0.0;  // measured at one rate only
    }
    return std::fabs(here - ref) > std::max(fraction * ref, 1.0);
}

}  // namespace

TEST_CASE("Vorago_DryPitchedRateAttribution", "[systems][vorago][sample_rate][attribution]") {
    // feats[depth][rate]
    std::array<std::array<AttrFeatures, kAttrRates.size()>, kAttrNumDepths> feats{};
    std::array<std::array<std::size_t, kAttrRates.size()>, 2> latency{};
    for (std::size_t ri = 0; ri < kAttrRates.size(); ++ri) {
        const double sr = kAttrRates[ri];
        AttrRender voice;
        AttrRender env;
        renderVoiceAndEnvelope(sr, voice, env);
        std::size_t unused = 0;
        feats[static_cast<std::size_t>(AttrDepth::Engine)][ri] =
            extract(renderEngine(sr, true, true, latency[0][ri]));
        feats[static_cast<std::size_t>(AttrDepth::EngineNoSmear)][ri] = extract(renderEngine(sr, false, true, unused));
        feats[static_cast<std::size_t>(AttrDepth::EngineNoBlur)][ri] = extract(renderEngine(sr, true, false, unused));
        feats[static_cast<std::size_t>(AttrDepth::EngineNoStft)][ri] =
            extract(renderEngine(sr, false, false, latency[1][ri]));
        feats[static_cast<std::size_t>(AttrDepth::Voice)][ri] = extract(voice);
        feats[static_cast<std::size_t>(AttrDepth::Cloud)][ri] = extract(renderCloud(sr));
        feats[static_cast<std::size_t>(AttrDepth::Envelope)][ri] = extract(env);
    }

    // B4 and "each depth rendered".
    for (std::size_t d = 0; d < kAttrNumDepths; ++d) {
        for (std::size_t ri = 0; ri < kAttrRates.size(); ++ri) {
            INFO(kAttrDepthNames[d] << " at " << kAttrRateNames[ri]);
            const AttrFeatures& f = feats[d][ri];
            REQUIRE(f.finite);
            REQUIRE(f.peak > 1e-6);
            REQUIRE(f.bandsDb.size() == static_cast<std::size_t>(kAttrNumBands));
            REQUIRE(f.onsetMs >= 0.0);
        }
    }

    std::printf("\n=== Vorago_DryPitchedRateAttribution (BR-223): dry-pitched, A3 for 2 s ===\n");
    for (std::size_t ri = 0; ri < kAttrRates.size(); ++ri) {
        std::printf("engine latency at %-5s: %zu samples = %.3f ms (without the STFT stages: %zu)\n",
                    kAttrRateNames[ri], latency[0][ri],
                    1000.0 * static_cast<double>(latency[0][ri]) / kAttrRates[ri], latency[1][ri]);
    }
    std::printf("44.1k reference per depth: onset / attack / decay ms, band 108.6 Hz re strongest\n");
    for (std::size_t d = 0; d < kAttrNumDepths; ++d) {
        const AttrFeatures& r = feats[d][0];
        std::printf("  %-8s onset %7.3f  attack %8.3f  decay %8.3f  band108 %7.2f dB  peak %.4f\n",
                    kAttrDepthNames[d], r.onsetMs, r.attackMs, r.decayMs,
                    relativeToStrongest(r.bandsDb, kAttrBand108), r.peak);
    }
    std::printf("depth    rate   band_dist  worst band (from Hz: dB)  band108 dB  onset d ms  attack d ms  decay d ms\n");
    for (std::size_t d = 0; d < kAttrNumDepths; ++d) {
        for (std::size_t ri = 1; ri < kAttrRates.size(); ++ri) {
            const AttrFeatures& f = feats[d][ri];
            const AttrFeatures& r = feats[d][0];
            const BandCompare c = compareBands(f.bandsDb, r.bandsDb);
            std::printf("  %-8s %-5s %8.2f   %8.1f: %+8.2f          %+8.2f    %+8.3f    %+9.3f   %+9.3f\n",
                        kAttrDepthNames[d], kAttrRateNames[ri], c.distance, bandLoHz(c.worst), c.worstDb,
                        c.band108Db, f.onsetMs - r.onsetMs, f.attackMs - r.attackMs, f.decayMs - r.decayMs);
        }
    }

    // The voice depth's 108.6 Hz band: transient (first 200 ms) or steady (1.0-1.9 s)?
    std::printf("voice depth, band 108.6 Hz re strongest band (dB) and band distance vs 44.1k, Hann windows:\n");
    {
        const auto& v = feats[static_cast<std::size_t>(AttrDepth::Voice)];
        for (std::size_t ri = 0; ri < kAttrRates.size(); ++ri) {
            const BandCompare ce = compareBands(v[ri].earlyBandsDb, v[0].earlyBandsDb);
            const BandCompare cs = compareBands(v[ri].steadyBandsDb, v[0].steadyBandsDb);
            std::printf("  %-5s first 200 ms: band108 %7.2f (d %+7.2f, dist %6.2f)   1.0-1.9 s: band108 %7.2f "
                        "(d %+7.2f, dist %6.2f)\n",
                        kAttrRateNames[ri], relativeToStrongest(v[ri].earlyBandsDb, kAttrBand108), ce.band108Db,
                        ce.distance, relativeToStrongest(v[ri].steadyBandsDb, kAttrBand108), cs.band108Db,
                        cs.distance);
        }
    }

    // ATTRIBUTION: per metric and rate, the smallest depth that already breaks
    // the bar with every depth around it breaking too. The chain is engine ->
    // engine without its STFT stages -> voice -> {cloud, envelope}; a depth
    // that breaks while the one around it does not is masked there and names
    // nothing. "engine" alone = the smear / atmosphere STFT pair; "eng-nostft"
    // = the engine's other stages (sub engine, ghost tap, sum gain, output).
    const std::array<const char*, 4> metrics{"band_distance_db", "onset_ms", "attack_ms", "decay_ms"};
    for (std::size_t mi = 0; mi < metrics.size(); ++mi) {
        for (std::size_t ri = 1; ri < kAttrRates.size(); ++ri) {
            const auto breaks = [&](AttrDepth depth) {
                const auto d = static_cast<std::size_t>(depth);
                const AttrFeatures& f = feats[d][ri];
                const AttrFeatures& r = feats[d][0];
                switch (mi) {
                    case 0: return compareBands(f.bandsDb, r.bandsDb).distance > kBandDistanceBarDb;
                    case 1: return std::fabs(f.onsetMs - r.onsetMs) > kOnsetBarMs;
                    case 2: return timeBreaks(f.attackMs, r.attackMs, kTimeBarFraction);
                    default: return timeBreaks(f.decayMs, r.decayMs, kTimeBarFraction);
                }
            };
            std::string named;
            if (!breaks(AttrDepth::Engine)) {
                named = "none (the engine render is within the bar)";
            } else if (!breaks(AttrDepth::EngineNoStft)) {
                // Which STFT stage: the one whose removal alone brings it within the bar.
                const bool smear = !breaks(AttrDepth::EngineNoSmear);
                const bool blur = !breaks(AttrDepth::EngineNoBlur);
                if (smear && blur) {
                    named = "engine: SpectralSmear + AtmosphereEngine blur STFT (removing either fixes it)";
                } else if (smear) {
                    named = "engine: SpectralSmear STFT";
                } else if (blur) {
                    named = "engine: AtmosphereEngine blur STFT";
                } else {
                    named = "engine: the two STFT stages together (neither alone fixes it)";
                }
            } else if (!breaks(AttrDepth::Voice)) {
                named = "eng-nostft (sub engine, ghost tap, sum gain, output stage)";
            } else if (!breaks(AttrDepth::Cloud) && !breaks(AttrDepth::Envelope)) {
                named = "voice (noise, resonance, ecology, body, identity layer)";
            } else {
                named = breaks(AttrDepth::Cloud) ? "cloud" : "";
                if (breaks(AttrDepth::Envelope)) {
                    named += named.empty() ? "envelope" : " + envelope";
                }
            }
            std::printf("ATTRIBUTION dry-pitched %s %s: %s\n", metrics[mi], kAttrRateNames[ri], named.c_str());
        }
    }
}

// ==============================================================================
// Vorago_VoicingRateAttribution_<voicing> (block-rate audit T9.16, BR-223)
// ==============================================================================
// BR-223's open rate rows: Vorago's level and brightness rise with the sample
// rate on the stochastic scenarios and the factory presets (43 presets, rms
// median +1.01 dB at 96k, +2.25 dB at 192k, one render per preset). These
// cases render the plugin's chain (VoragoEngine, CavernVerb, output stage, in
// the processor's order and at the processor's first-push values:
// processor.cpp onParamsDelivered and renderSlice) for three voicings: the
// QUICK default state (the plugin defaults, stage 1 150 ms, release 1.5 s),
// Ice Shelf and Hull Ark (their preset values in plain units, under the preset
// scenario's 300 ms stage 1), each at 44.1, 88.2, 96 and 192 kHz and with
// several of the plugin's seeds, once whole and once per arm with one
// default-on layer switched off (body, resonance, ecology, smear, sub, noise,
// space, ecosystem, life) or SmearDecoherence at 0.
//
// They print, per arm, the seed-mean full-band rms, the in-band (20 Hz -
// 20 kHz) rms and the 20 Hz - 16 kHz centroid against the arm's own 44.1 kHz
// mean, with two standard errors of the rms difference and the seed range,
// a RISE line per arm (a seed-mean rise beyond the rms bar plus two standard
// errors) and a SPREAD line naming the layers that carry the realisation
// spread. The printed tables are the record; the cases assert B4 only.
// ==============================================================================

namespace {

constexpr std::array<double, 4> kVoicingRates{44100.0, 88200.0, 96000.0, 192000.0};
constexpr std::array<const char*, 4> kVoicingRateNames{"44.1k", "88.2k", "96k", "192k"};
// The plugin's 16 seeds (param_mapping.h kVoragoSeedValues) and its cavern
// seed law (cavernSeedFor: index 0 -> 1, else seed ^ 'CAVE'). The layer arms
// use the first kVoicingArmSeeds; the means case uses all 16.
constexpr std::array<std::uint32_t, 16> kVoicingSeeds{
    0x00000001u, 0x82D2B16Eu, 0xE9705B48u, 0x2F922331u, 0xB7E9DB62u, 0x7EC32EA4u, 0x6F8F6B83u, 0x3EE6AA57u,
    0xD1B7E8C1u, 0x7902AADAu, 0x6B3EBF4Au, 0xAF33581Eu, 0x2673DE0Cu, 0x8F9D4B1Du, 0x95BD2F37u, 0x1DB23302u};
constexpr std::size_t kVoicingArmSeeds = 4;
constexpr std::uint32_t kVoicingCavernSalt = 0x43415645u;
constexpr std::size_t kVoicingHostBlock = 512;
constexpr double kVoicingRmsBarDb = 0.5;  // the probe's rms_db rate bar

enum class Voicing : std::uint8_t { QuickDefault = 0, IceShelf, HullArk };
constexpr std::array<const char*, 3> kVoicingNames{"quick-default", "Ice Shelf", "Hull Ark"};

enum class LayerArm : std::uint8_t {
    Full = 0,
    NoBody,
    NoResonance,
    NoEcology,
    NoSmear,
    NoSub,
    NoNoise,
    NoSpace,
    SmearDecoherence0,
    NoBloom,
    NoEcosystem,
    NoLife,
    NoSaturation,
    Count
};
constexpr std::array<const char*, 13> kLayerArmNames{"full",   "-body",  "-resonance", "-ecology", "-smear",
                                                     "-sub",   "-noise", "-space",     "decoh0",   "-bloom",
                                                     "-ecosys", "-life", "-saturation"};
constexpr std::size_t kNumLayerArms = static_cast<std::size_t>(LayerArm::Count);

struct VoicingNote {
    double onS = 0.0;
    std::uint8_t note = 0;
    float velocity = 0.0f;
    double lenS = 0.0;
};

struct VoicingLevels {
    double fullRmsDb = 0.0;
    double inBandRmsDb = 0.0;
    double centroidHz = 0.0;
    double peak = 0.0;
    bool finite = true;
};

/// processor.cpp quantiseVelocity.
[[nodiscard]] std::uint8_t voicingVelocity(float v) {
    return static_cast<std::uint8_t>(std::clamp((v * 127.0f) + 0.5f, 1.0f, 127.0f));
}

/// The preset generator's normalized values in plain units (cloud_params.h,
/// noise_params.h, space_params.h laws): tilt -12 + 24 n dB/oct, inharmonicity
/// 0.1 n, drift 50 n cents, gravity 2 n - 1, noise 108 n - 96 dB, decay
/// 0.5 * 120^n s; every other value is [0, 1] linear.
void setIceShelf(VoragoMacroMatrix& m, VoragoVoiceParams& vp) {
    using T = VoragoMacroTarget;
    vp.bodyMaterialA = ContinuousBody::BodyMaterial::Ice;
    m.setTargetBase(T::BodyBlend, 0.0f);
    m.setTargetBase(T::BodyMix, 1.0f);
    m.setTargetBase(T::BodyResonance, 0.99f);
    m.setTargetBase(T::BodyDamping, 0.01f);
    m.setTargetBase(T::CloudRichness, 0.85f);
    m.setTargetBase(T::CloudSpectralTiltDb, 12.0f);
    m.setTargetBase(T::CloudInharmonicity, 0.03f);
    m.setTargetBase(T::CloudDriftDepthCents, 20.0f);
    vp.stereoSpread = 0.95f;
    vp.cloudSpectralGravity = 0.5f;
    m.setTargetBase(T::ResonanceMix, 0.20f);
    m.setTargetBase(T::NoiseLevelDb, -44.0f);
    m.setTargetBase(T::CavernMix, 0.15f);
    m.setTargetBase(T::CavernSize, 0.55f);
    m.setTargetBase(T::CavernDarkness, 0.25f);
    m.setTargetBase(T::CavernDecaySeconds, 10.0f);
    m.setTargetBase(T::GhostPeakLevel, 0.0f);
    m.setTargetBase(T::TidalDepth, 0.10f);
    m.setTargetBase(T::EcosystemDepth, 0.0f);
}

void setHullArk(VoragoMacroMatrix& m, VoragoVoiceParams& vp) {
    using T = VoragoMacroTarget;
    vp.bodyMaterialB = ContinuousBody::BodyMaterial::WoodenHull;
    m.setTargetBase(T::BodyBlend, 1.0f);
    m.setTargetBase(T::BodyMix, 1.0f);
    m.setTargetBase(T::BodyResonance, 0.99f);
    m.setTargetBase(T::BodyDamping, 0.01f);
    m.setTargetBase(T::CloudRichness, 0.80f);
    m.setTargetBase(T::CloudSpectralTiltDb, 12.0f);
    vp.cloudSpectralGravity = -0.4f;
    m.setTargetBase(T::CloudMutation, 0.30f);
    m.setTargetBase(T::ResonanceMix, 0.30f);
    m.setTargetBase(T::NoiseLevelDb, -38.0f);
    m.setTargetBase(T::CavernMix, 0.05f);
    m.setTargetBase(T::CavernSize, 0.60f);
    m.setTargetBase(T::CavernDecaySeconds, 8.0f);
    m.setTargetBase(T::GhostPeakLevel, 0.08f);
    m.setTargetBase(T::TidalDepth, 0.65f);
    m.setTargetBase(T::EcosystemDepth, 0.0f);
}

[[nodiscard]] VoicingLevels voicingLevels(const std::vector<float>& l, const std::vector<float>& r, double sr) {
    VoicingLevels v;
    const std::size_t n = l.size();
    double s = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (!detail::isFinite(l[i]) || !detail::isFinite(r[i])) {
            v.finite = false;
            return v;
        }
        v.peak = std::max({v.peak, static_cast<double>(std::fabs(l[i])), static_cast<double>(std::fabs(r[i]))});
        s += (static_cast<double>(l[i]) * l[i]) + (static_cast<double>(r[i]) * r[i]);
    }
    const double ms = s / static_cast<double>(2 * std::max<std::size_t>(1, n));
    std::size_t nfft = 2;
    while (nfft < std::max(n, static_cast<std::size_t>(sr))) {
        nfft <<= 1;
    }
    const double df = sr / static_cast<double>(nfft);
    double eAll = 0.0;
    double eIn = 0.0;
    double num = 0.0;
    double den = 0.0;
    std::vector<std::complex<double>> a(nfft);
    for (const std::vector<float>* ch : {&l, &r}) {
        std::fill(a.begin(), a.end(), std::complex<double>{});
        for (std::size_t i = 0; i < n; ++i) {
            a[i] = static_cast<double>((*ch)[i]);
        }
        fftInPlace(a);
        for (std::size_t k = 1; k < nfft / 2; ++k) {
            const double e = std::norm(a[k]);
            const double f = static_cast<double>(k) * df;
            eAll += e;
            if (f >= 20.0 && f <= 20000.0) {
                eIn += e;
            }
            if (f >= 20.0 && f <= kAttrBandHiHz) {
                num += f * e;
                den += e;
            }
        }
    }
    v.fullRmsDb = 10.0 * std::log10(std::max(ms, 1e-30));
    v.inBandRmsDb = 10.0 * std::log10(std::max(ms * (eAll > 0.0 ? eIn / eAll : 0.0), 1e-30));
    v.centroidHz = den > 0.0 ? num / den : 0.0;
    return v;
}

/// One render of @p voicing with @p arm at @p sr and seed index @p seedIndex,
/// through the processor's chain: engine, cavern, output stage (master gain 1).
[[nodiscard]] VoicingLevels renderVoicing(Voicing voicing, LayerArm arm, double sr, std::size_t seedIndex) {
    using T = VoragoMacroTarget;
    const std::uint32_t seed = kVoicingSeeds[seedIndex];
    auto engine = std::make_unique<VoragoEngine>();  // ~1 MB: never on the stack
    engine->setSeed(seed);
    engine->prepare(sr, VoragoEngineConfig{});
    auto cavern = std::make_unique<CavernVerb>();
    CavernVerb::PrepareConfig ccfg{};
    ccfg.seed = (seedIndex == 0) ? 1u : (seed ^ kVoicingCavernSalt);
    cavern->prepare(sr, ccfg);
    // CV route (pushCavernParams) at the plugin's defaults (space_params.h).
    cavern->setDensity(0.75f);
    cavern->setDimensionality(0.50f);
    cavern->setBreath(voicing == Voicing::HullArk ? 0.85f : 0.50f);
    cavern->setEarlySizeMs(220.0f);
    cavern->setEarlyLevel(0.80f);
    cavern->setEarlyAbsorption(0.60f);
    cavern->setEarlySend(0.70f);
    cavern->setDamperRate(0.15f);
    cavern->setFreeze(false);
    engine->setPolyphony(4);

    VoragoMacroMatrix m;
    m.setMacros(VoragoMacroValues{});
    VoragoVoiceParams vp{};
    std::vector<VoicingNote> notes;
    double lastingS = 0.0;
    float stage0Ms = 150.0f;
    float releaseMs = 1500.0f;
    switch (voicing) {
        case Voicing::QuickDefault:
            notes = {{.onS = 0.05, .note = 36, .velocity = 0.8f, .lenS = 3.6}};
            lastingS = 4.0;
            break;
        case Voicing::IceShelf:
        case Voicing::HullArk:
            if (voicing == Voicing::IceShelf) {
                setIceShelf(m, vp);
            } else {
                setHullArk(m, vp);
            }
            // The preset scenario (plugins/vorago/tests/unit/block_rate_test.cpp presetScenario).
            notes = {{.onS = 0.05, .note = 36, .velocity = 0.8f, .lenS = 2.5},
                     {.onS = 0.8, .note = 43, .velocity = 0.7f, .lenS = 1.5}};
            lastingS = 3.0;
            stage0Ms = 300.0f;
            releaseMs = VoragoVoice::kDefaultReleaseMs;
            break;
    }
    std::array<float, 3> subDb{-18.0f, -24.0f, -30.0f};
    switch (arm) {
        case LayerArm::NoBody: m.setTargetBase(T::BodyMix, 0.0f); break;
        case LayerArm::NoResonance: m.setTargetBase(T::ResonanceMix, 0.0f); break;
        case LayerArm::NoEcology: m.setTargetBase(T::EcologyMix, 0.0f); break;
        case LayerArm::NoSmear: m.setTargetBase(T::SmearAmount, 0.0f); break;
        case LayerArm::NoSub: subDb = {-60.0f, -60.0f, -60.0f}; break;
        case LayerArm::NoNoise: m.setTargetBase(T::NoiseLevelDb, -96.0f); break;
        case LayerArm::NoSpace: m.setTargetBase(T::CavernMix, 0.0f); break;
        case LayerArm::SmearDecoherence0: m.setTargetBase(T::SmearDecoherence, 0.0f); break;
        case LayerArm::NoBloom: m.setTargetBase(T::BloomDepth, 0.0f); break;
        case LayerArm::NoEcosystem: m.setTargetBase(T::EcosystemDepth, 0.0f); break;
        case LayerArm::NoLife:
            m.setTargetBase(T::BreathingDepth, 0.0f);
            m.setTargetBase(T::TidalDepth, 0.0f);
            break;
        case LayerArm::NoSaturation: m.setTargetBase(T::OutputSaturation, 0.0f); break;
        default: break;
    }

    // The push step's order (onParamsDelivered): ENG, CV (above), VP, MB, matrix.
    engine->setEnvelopeStageTimeMs(0, stage0Ms);
    for (int st = 1; st < 4; ++st) {
        engine->setEnvelopeStageTimeMs(st, VoragoVoice::kDefaultStageTimesMs[static_cast<std::size_t>(st)]);
    }
    engine->setEnvelopeReleaseMs(releaseMs);
    engine->setGrowthDurationSeconds(voicing == Voicing::QuickDefault ? VoragoVoice::kDefaultGrowthDurationSeconds
                                                                      : 1.0f);
    for (std::size_t t = 0; t < subDb.size(); ++t) {
        engine->setSubToneLevelDb(t, subDb[t]);
    }
    engine->applyVoiceParams(vp);
    m.apply(*engine);
    const VoragoCavernTargets ct = m.computeCavernTargets();
    cavern->setSize(ct.size);
    cavern->setDarkness(ct.darkness);
    cavern->setDecaySeconds(ct.decaySeconds);
    cavern->setFog(ct.fog);
    cavern->setDamperDepth(ct.damperDepth);
    cavern->setMix(ct.mix);
    cavern->setWidth(ct.width);

    struct Ev {
        std::size_t at;
        bool on;
        std::uint8_t note;
        std::uint8_t vel;
    };
    std::vector<Ev> events;
    for (const VoicingNote& nt : notes) {
        events.push_back({static_cast<std::size_t>(std::llround(nt.onS * sr)), true, nt.note,
                          voicingVelocity(nt.velocity)});
        events.push_back({static_cast<std::size_t>(std::llround((nt.onS + nt.lenS) * sr)), false, nt.note, 0});
    }
    std::stable_sort(events.begin(), events.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });

    const std::size_t latency = engine->getLatencySamples() + cavern->getLatencySamples();
    const std::size_t total = static_cast<std::size_t>(std::llround(lastingS * sr)) + latency;
    std::vector<float> l(total, 0.0f);
    std::vector<float> r(total, 0.0f);
    std::size_t pos = 0;
    std::size_t ev = 0;
    while (pos < total) {
        while (ev < events.size() && events[ev].at <= pos) {
            if (events[ev].on) {
                engine->noteOn(events[ev].note, events[ev].vel);
            } else {
                engine->noteOff(events[ev].note);
            }
            ++ev;
        }
        std::size_t end = std::min(total, ((pos / kVoicingHostBlock) + 1) * kVoicingHostBlock);
        if (ev < events.size()) {
            end = std::min(end, events[ev].at);
        }
        const std::size_t n = end - pos;
        engine->processStereoBlock(l.data() + pos, r.data() + pos, n);
        cavern->processStereoBlock(l.data() + pos, r.data() + pos, l.data() + pos, r.data() + pos, n);
        engine->processOutputStage(l.data() + pos, r.data() + pos, n);
        pos = end;
    }
    // The probe measures the render shifted by the reported latency.
    l.erase(l.begin(), l.begin() + static_cast<std::ptrdiff_t>(latency));
    r.erase(r.begin(), r.begin() + static_cast<std::ptrdiff_t>(latency));
    return voicingLevels(l, r, sr);
}

struct ArmStats {
    // [rate]: the seed means of each metric, and the seed standard deviation
    // and range (max - min) of the rms.
    std::array<double, kVoicingRates.size()> rmsMean{};
    std::array<double, kVoicingRates.size()> rmsSd{};
    std::array<double, kVoicingRates.size()> rmsRange{};
    std::array<double, kVoicingRates.size()> inBandMean{};
    std::array<double, kVoicingRates.size()> centroidMean{};
    std::size_t seeds = 0;

    /// The standard error of rmsMean[ri] - rmsMean[0].
    [[nodiscard]] double riseSe(std::size_t ri) const {
        const auto n = static_cast<double>(seeds);
        return std::sqrt(((rmsSd[ri] * rmsSd[ri]) + (rmsSd[0] * rmsSd[0])) / n);
    }
};

[[nodiscard]] ArmStats measureArm(Voicing voicing, LayerArm arm, std::size_t seeds) {
    ArmStats st;
    st.seeds = seeds;
    for (std::size_t ri = 0; ri < kVoicingRates.size(); ++ri) {
        std::vector<double> rms;
        double sumIn = 0.0;
        double sumC = 0.0;
        for (std::size_t s = 0; s < seeds; ++s) {
            const VoicingLevels v = renderVoicing(voicing, arm, kVoicingRates[ri], s);
            INFO(kVoicingNames[static_cast<std::size_t>(voicing)] << " " << kLayerArmNames[static_cast<std::size_t>(arm)]
                                                                 << " at " << kVoicingRateNames[ri] << " seed " << s);
            REQUIRE(v.finite);
            REQUIRE(v.peak > 1e-6);
            rms.push_back(v.fullRmsDb);
            sumIn += v.inBandRmsDb;
            sumC += v.centroidHz;
        }
        const auto k = static_cast<double>(seeds);
        double mean = 0.0;
        for (const double x : rms) {
            mean += x / k;
        }
        double ss = 0.0;
        for (const double x : rms) {
            ss += (x - mean) * (x - mean);
        }
        st.rmsMean[ri] = mean;
        st.rmsSd[ri] = seeds > 1 ? std::sqrt(ss / (k - 1.0)) : 0.0;
        st.rmsRange[ri] = *std::max_element(rms.begin(), rms.end()) - *std::min_element(rms.begin(), rms.end());
        st.inBandMean[ri] = sumIn / k;
        st.centroidMean[ri] = sumC / k;
    }
    return st;
}

/// Prints one table row per arm and, per arm, whether its seed-mean rms rises
/// with the rate beyond the rms bar plus two standard errors (RISE), then the
/// arms whose removal cuts the 192 kHz seed range of the whole voicing to under
/// a third (SPREAD): the layers that carry the realisation spread.
void runVoicingAttribution(Voicing voicing, const std::vector<LayerArm>& arms, std::size_t seeds) {
    std::vector<ArmStats> stats;
    for (const LayerArm a : arms) {
        stats.push_back(measureArm(voicing, a, seeds));
    }
    const char* name = kVoicingNames[static_cast<std::size_t>(voicing)];
    std::printf("\n=== Vorago_VoicingRateAttribution (BR-223): %s, %zu seeds ===\n", name, seeds);
    std::printf("arm          44.1k rms dB | d rms dB 88.2k / 96k / 192k (2 SE at 192k) | d in-band dB 88.2k / 96k / "
                "192k | centroid Hz 44.1k, d %% 88.2k / 96k / 192k | seed range dB 44.1k / 192k\n");
    for (std::size_t i = 0; i < arms.size(); ++i) {
        const ArmStats& st = stats[i];
        std::printf("  %-11s %8.2f     | %+6.2f %+6.2f %+6.2f (%5.2f)             | %+6.2f %+6.2f %+6.2f           | "
                    "%7.0f  %+6.1f %+6.1f %+6.1f              | %5.2f %5.2f\n",
                    kLayerArmNames[static_cast<std::size_t>(arms[i])], st.rmsMean[0], st.rmsMean[1] - st.rmsMean[0],
                    st.rmsMean[2] - st.rmsMean[0], st.rmsMean[3] - st.rmsMean[0], 2.0 * st.riseSe(3),
                    st.inBandMean[1] - st.inBandMean[0], st.inBandMean[2] - st.inBandMean[0],
                    st.inBandMean[3] - st.inBandMean[0], st.centroidMean[0],
                    100.0 * (st.centroidMean[1] / st.centroidMean[0] - 1.0),
                    100.0 * (st.centroidMean[2] / st.centroidMean[0] - 1.0),
                    100.0 * (st.centroidMean[3] / st.centroidMean[0] - 1.0), st.rmsRange[0], st.rmsRange[3]);
    }
    for (std::size_t i = 0; i < arms.size(); ++i) {
        const ArmStats& st = stats[i];
        std::string rising;
        for (std::size_t ri = 1; ri < kVoicingRates.size(); ++ri) {
            if (st.rmsMean[ri] - st.rmsMean[0] > kVoicingRmsBarDb + (2.0 * st.riseSe(ri))) {
                rising += rising.empty() ? "" : ", ";
                rising += kVoicingRateNames[ri];
            }
        }
        std::printf("RISE %s %s: seed-mean rms above 44.1k by more than %.1f dB + 2 SE at: %s\n", name,
                    kLayerArmNames[static_cast<std::size_t>(arms[i])], kVoicingRmsBarDb,
                    rising.empty() ? "no rate" : rising.c_str());
    }
    if (arms.front() == LayerArm::Full) {
        std::string named;
        for (std::size_t i = 1; i < arms.size(); ++i) {
            if (stats[i].rmsRange[3] < stats[0].rmsRange[3] / 3.0) {
                named += named.empty() ? "" : ", ";
                named += kLayerArmNames[static_cast<std::size_t>(arms[i])];
            }
        }
        std::printf("SPREAD %s: 192k seed range %.2f dB; cut to under a third by: %s\n", name, stats[0].rmsRange[3],
                    named.empty() ? "no single layer" : named.c_str());
    }
}

/// Every default-on layer, each switched off in turn (BloomDepth and
/// OutputSaturation, measured equal to the whole voicing in all three
/// voicings at 4 seeds, are not rendered).
const std::vector<LayerArm>& layerArms() {
    static const std::vector<LayerArm> kArms{LayerArm::Full,    LayerArm::NoBody,  LayerArm::NoResonance,
                                             LayerArm::NoEcology, LayerArm::NoSmear, LayerArm::NoSub,
                                             LayerArm::NoNoise, LayerArm::NoSpace, LayerArm::SmearDecoherence0,
                                             LayerArm::NoEcosystem, LayerArm::NoLife};
    return kArms;
}

}  // namespace

// [long]: each case renders 88 to 352 seconds of audio at up to 192 kHz (5 to 10 minutes).
TEST_CASE("Vorago_VoicingRateAttribution_QuickDefault", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::QuickDefault, layerArms(), kVoicingArmSeeds);
}

TEST_CASE("Vorago_VoicingRateAttribution_IceShelf", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::IceShelf, layerArms(), kVoicingArmSeeds);
}

TEST_CASE("Vorago_VoicingRateAttribution_HullArk", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::HullArk, layerArms(), kVoicingArmSeeds);
}

// The whole voicing and the layer that carries its realisation spread, on all
// 16 seeds: whether a seed-mean rise remains.
TEST_CASE("Vorago_VoicingRateMeans_QuickDefault", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::QuickDefault, {LayerArm::Full, LayerArm::NoEcosystem}, kVoicingSeeds.size());
}

TEST_CASE("Vorago_VoicingRateMeans_IceShelf", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::IceShelf, {LayerArm::Full, LayerArm::NoBody}, kVoicingSeeds.size());
}

TEST_CASE("Vorago_VoicingRateMeans_HullArk", "[systems][vorago][sample_rate][attribution][long]") {
    runVoicingAttribution(Voicing::HullArk, {LayerArm::Full, LayerArm::NoBody}, kVoicingSeeds.size());
}

// ==============================================================================
// Vorago_BodyRateAttribution (block-rate audit T9.16, BR-223)
// ==============================================================================
// The body depth: one ContinuousBody set as VoragoVoice sets it (cloud mix
// 0.25, cloud decay 20 s, width 1, the voicing's material, resonance and
// damping), note C2 (65.41 Hz), driven by the same physical signal at every
// rate (the harmonic series of C2 to 16 kHz, flat, a 300 ms onset ramp from
// 50 ms), 3 s as in the preset scenario. Deterministic (one seed). Arms: the
// body whole, its decay cloud off, its input AGC (the excitation compensation)
// off. Prints rms, in-band rms and centroid against 44.1 kHz and the
// excitation compensation at 1, 2 and 3 s.
// ==============================================================================

namespace {

struct BodyVoicing {
    const char* name;
    ContinuousBody::BodyMaterial material;
    float resonance;
    float damping;
};

[[nodiscard]] VoicingLevels renderBody(const BodyVoicing& bv, int arm, double sr, std::array<float, 3>& comp) {
    auto body = std::make_unique<ContinuousBody>();
    body->setSeed(1u);
    body->prepare(sr);
    body->setMaterial(bv.material);
    body->setResonance(bv.resonance);
    body->setDamping(bv.damping);
    body->setMix(1.0f);
    body->setCloudMix(arm == 1 ? 0.0f : ContinuousBody::kDefaultCloudMix);
    body->setCloudDecaySec(20.0f);
    body->setWidth(ContinuousBody::kDefaultWidth);
    body->setInputAgcEnabled(arm != 2);
    constexpr double kF0 = 65.40639;
    body->setNoteFrequencyHz(static_cast<float>(kF0));
    const auto total = static_cast<std::size_t>(std::llround(3.0 * sr));
    std::vector<float> in(total, 0.0f);
    const auto partials = static_cast<int>(kAttrBandHiHz / kF0);
    for (std::size_t i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / sr;
        const double env = std::clamp((t - 0.05) / 0.3, 0.0, 1.0);
        if (env <= 0.0) {
            continue;
        }
        double x = 0.0;
        for (int k = 1; k <= partials; ++k) {
            x += std::sin((2.0 * std::numbers::pi * kF0 * k * t) + (0.1 * k * k));
        }
        in[i] = static_cast<float>(0.02 * env * x);
    }
    std::vector<float> l(total, 0.0f);
    std::vector<float> r(total, 0.0f);
    std::size_t c = 0;
    for (std::size_t pos = 0; pos < total; pos += kVoicingHostBlock) {
        const std::size_t n = std::min(kVoicingHostBlock, total - pos);
        body->processStereoBlock(in.data() + pos, in.data() + pos, l.data() + pos, r.data() + pos, n);
        if (c < comp.size() && pos + n >= static_cast<std::size_t>(std::llround(static_cast<double>(c + 1) * sr))) {
            comp[c++] = body->getExcitationComp();
        }
    }
    return voicingLevels(l, r, sr);
}

}  // namespace

TEST_CASE("Vorago_BodyRateAttribution", "[systems][vorago][sample_rate][attribution][long]") {
    using M = ContinuousBody::BodyMaterial;
    const std::array<BodyVoicing, 4> voicings{{{"Ice (Ice Shelf)", M::Ice, 0.99f, 0.01f},
                                               {"WoodenHull (Hull Ark)", M::WoodenHull, 0.99f, 0.01f},
                                               {"StoneChamber (default A)", M::StoneChamber, 0.70f, 0.25f},
                                               {"SteelTank (default B)", M::SteelTank, 0.70f, 0.25f}}};
    const std::array<const char*, 3> arms{"body", "-cloud", "-agc"};
    std::printf("\n=== Vorago_BodyRateAttribution (BR-223): one ContinuousBody, C2 harmonic drive, 3 s ===\n");
    std::printf("material / arm                     44.1k rms dB | d rms 88.2k / 96k / 192k | d in-band 88.2k / 96k / "
                "192k | centroid 44.1k, d %% 88.2k / 96k / 192k | comp 1 s / 2 s / 3 s at 44.1k | at 192k\n");
    for (const BodyVoicing& bv : voicings) {
        for (std::size_t a = 0; a < arms.size(); ++a) {
            std::array<VoicingLevels, kVoicingRates.size()> lv{};
            std::array<std::array<float, 3>, kVoicingRates.size()> comp{};
            for (std::size_t ri = 0; ri < kVoicingRates.size(); ++ri) {
                lv[ri] = renderBody(bv, static_cast<int>(a), kVoicingRates[ri], comp[ri]);
                INFO(bv.name << " " << arms[a] << " at " << kVoicingRateNames[ri]);
                REQUIRE(lv[ri].finite);
                REQUIRE(lv[ri].peak > 1e-6);
            }
            std::printf("  %-24s %-7s %8.2f    | %+6.2f %+6.2f %+6.2f     | %+6.2f %+6.2f %+6.2f       | %7.0f %+6.1f "
                        "%+6.1f %+6.1f              | %6.3f %6.3f %6.3f        | %6.3f %6.3f %6.3f\n",
                        bv.name, arms[a], lv[0].fullRmsDb, lv[1].fullRmsDb - lv[0].fullRmsDb,
                        lv[2].fullRmsDb - lv[0].fullRmsDb, lv[3].fullRmsDb - lv[0].fullRmsDb,
                        lv[1].inBandRmsDb - lv[0].inBandRmsDb, lv[2].inBandRmsDb - lv[0].inBandRmsDb,
                        lv[3].inBandRmsDb - lv[0].inBandRmsDb, lv[0].centroidHz,
                        100.0 * (lv[1].centroidHz / lv[0].centroidHz - 1.0),
                        100.0 * (lv[2].centroidHz / lv[0].centroidHz - 1.0),
                        100.0 * (lv[3].centroidHz / lv[0].centroidHz - 1.0), static_cast<double>(comp[0][0]),
                        static_cast<double>(comp[0][1]), static_cast<double>(comp[0][2]),
                        static_cast<double>(comp[3][0]), static_cast<double>(comp[3][1]),
                        static_cast<double>(comp[3][2]));
        }
    }
}

// ==============================================================================
// Vorago_IceShelfVoiceBodyAttribution (block-rate audit T9.16, BR-223)
// ==============================================================================
// Ice Shelf at voice depth: one VoragoVoice with Ice Shelf's voice rows, C2
// for 2.95 s from 50 ms, stage 1 300 ms, 3 s, four seeds per rate. Arms: the
// voice whole; the voice with body mix 0 (its body input, the excitation after
// resonance and ecology, passes dry); that dry render fed to one standalone
// Ice body (as the voice sets it), with and without its input AGC. The
// standalone body reads its excitation compensation at 1, 2 and 3 s.
// ==============================================================================

namespace {

void setIceShelfVoice(VoragoVoice& v, float bodyMix) {
    VoragoMacroMatrix m;
    m.setMacros(VoragoMacroValues{});
    VoragoVoiceParams vp{};
    setIceShelf(m, vp);
    m.setTargetBase(VoragoMacroTarget::BodyMix, bodyMix);
    applyVoiceRows(v, m);
    v.setStereoSpread(vp.stereoSpread);
    v.setCloudSpectralGravity(vp.cloudSpectralGravity);
    v.setBodyMaterialA(vp.bodyMaterialA);
    v.setEnvelopeStageTimeMs(0, 300.0f);
}

void renderIceShelfVoice(double sr, std::size_t seedIndex, float bodyMix, std::vector<float>& l,
                         std::vector<float>& r) {
    auto v = std::make_unique<VoragoVoice>();
    v->setSeed(kVoicingSeeds[seedIndex]);
    v->prepare(sr, VoragoVoiceConfig{});
    setIceShelfVoice(*v, bodyMix);
    const std::size_t total = alignedToChunk(3.0, sr);
    const std::size_t on = alignedToChunk(0.05, sr);
    l.assign(total, 0.0f);
    r.assign(total, 0.0f);
    for (std::size_t s = 0; s < total; s += kAttrChunk) {
        if (s == on) {
            v->noteOn(65.40639f, static_cast<float>(voicingVelocity(0.8f)) / 127.0f);
        }
        v->processStereoBlock(l.data() + s, r.data() + s, kAttrChunk);
    }
}

[[nodiscard]] VoicingLevels renderIceBodyOn(const std::vector<float>& inL, const std::vector<float>& inR, double sr,
                                            bool agc, std::array<float, 3>& comp) {
    auto body = std::make_unique<ContinuousBody>();
    body->setSeed(1u);
    body->prepare(sr);
    body->setMaterial(ContinuousBody::BodyMaterial::Ice);
    body->setResonance(0.99f);
    body->setDamping(0.01f);
    body->setMix(1.0f);
    body->setCloudMix(ContinuousBody::kDefaultCloudMix);
    body->setCloudDecaySec(20.0f);
    body->setWidth(ContinuousBody::kDefaultWidth);
    body->setInputAgcEnabled(agc);
    body->setNoteFrequencyHz(65.40639f);
    const std::size_t total = inL.size();
    std::vector<float> l(total, 0.0f);
    std::vector<float> r(total, 0.0f);
    std::size_t c = 0;
    for (std::size_t pos = 0; pos < total; pos += kAttrChunk) {
        const std::size_t n = std::min(kAttrChunk, total - pos);
        body->processStereoBlock(inL.data() + pos, inR.data() + pos, l.data() + pos, r.data() + pos, n);
        if (c < comp.size() && pos + n >= static_cast<std::size_t>(std::llround(static_cast<double>(c + 1) * sr))) {
            comp[c++] = body->getExcitationComp();
        }
    }
    while (c < comp.size()) {
        comp[c++] = body->getExcitationComp();
    }
    return voicingLevels(l, r, sr);
}

}  // namespace

TEST_CASE("Vorago_IceShelfVoiceBodyAttribution", "[systems][vorago][sample_rate][attribution][long]") {
    const std::array<const char*, 4> arms{"voice", "voice body-mix 0", "dry -> Ice body", "dry -> Ice body -agc"};
    // [arm][rate]: seed means; comp[rate][seed][t]
    std::array<std::array<VoicingLevels, kVoicingRates.size()>, 4> mean{};
    std::array<std::array<double, kVoicingRates.size()>, 4> spread{};
    std::array<std::array<std::array<float, 3>, kVoicingArmSeeds>, kVoicingRates.size()> comp{};
    for (std::size_t ri = 0; ri < kVoicingRates.size(); ++ri) {
        const double sr = kVoicingRates[ri];
        std::array<double, 4> lo{1e9, 1e9, 1e9, 1e9};
        std::array<double, 4> hi{-1e9, -1e9, -1e9, -1e9};
        for (std::size_t s = 0; s < kVoicingArmSeeds; ++s) {
            std::vector<float> wl;
            std::vector<float> wr;
            std::vector<float> dl;
            std::vector<float> dr;
            renderIceShelfVoice(sr, s, 1.0f, wl, wr);
            renderIceShelfVoice(sr, s, 0.0f, dl, dr);
            std::array<float, 3> unused{};
            const std::array<VoicingLevels, 4> lv{voicingLevels(wl, wr, sr), voicingLevels(dl, dr, sr),
                                                  renderIceBodyOn(dl, dr, sr, true, comp[ri][s]),
                                                  renderIceBodyOn(dl, dr, sr, false, unused)};
            for (std::size_t a = 0; a < lv.size(); ++a) {
                INFO(arms[a] << " at " << kVoicingRateNames[ri] << " seed " << s);
                REQUIRE(lv[a].finite);
                REQUIRE(lv[a].peak > 1e-7);
                const auto k = static_cast<double>(kVoicingArmSeeds);
                mean[a][ri].fullRmsDb += lv[a].fullRmsDb / k;
                mean[a][ri].inBandRmsDb += lv[a].inBandRmsDb / k;
                mean[a][ri].centroidHz += lv[a].centroidHz / k;
                lo[a] = std::min(lo[a], lv[a].fullRmsDb);
                hi[a] = std::max(hi[a], lv[a].fullRmsDb);
            }
        }
        for (std::size_t a = 0; a < lo.size(); ++a) {
            spread[a][ri] = hi[a] - lo[a];
        }
    }
    std::printf("\n=== Vorago_IceShelfVoiceBodyAttribution (BR-223): Ice Shelf voice, C2, 3 s, %zu seeds ===\n",
                kVoicingArmSeeds);
    std::printf("arm                    44.1k rms dB | d rms 88.2k / 96k / 192k | d in-band 88.2k / 96k / 192k | "
                "centroid 44.1k, d %% 88.2k / 96k / 192k | seed spread dB 44.1k / 192k\n");
    for (std::size_t a = 0; a < arms.size(); ++a) {
        const auto& m = mean[a];
        std::printf("  %-20s %8.2f     | %+6.2f %+6.2f %+6.2f     | %+6.2f %+6.2f %+6.2f       | %7.0f %+6.1f %+6.1f "
                    "%+6.1f              | %5.2f %5.2f\n",
                    arms[a], m[0].fullRmsDb, m[1].fullRmsDb - m[0].fullRmsDb, m[2].fullRmsDb - m[0].fullRmsDb,
                    m[3].fullRmsDb - m[0].fullRmsDb, m[1].inBandRmsDb - m[0].inBandRmsDb,
                    m[2].inBandRmsDb - m[0].inBandRmsDb, m[3].inBandRmsDb - m[0].inBandRmsDb, m[0].centroidHz,
                    100.0 * (m[1].centroidHz / m[0].centroidHz - 1.0), 100.0 * (m[2].centroidHz / m[0].centroidHz - 1.0),
                    100.0 * (m[3].centroidHz / m[0].centroidHz - 1.0), spread[a][0], spread[a][3]);
    }
    std::printf("standalone Ice body excitation compensation at 1 s / 2 s / 3 s, per seed:\n");
    for (std::size_t ri = 0; ri < kVoicingRates.size(); ++ri) {
        std::printf("  %-5s", kVoicingRateNames[ri]);
        for (std::size_t s = 0; s < kVoicingArmSeeds; ++s) {
            std::printf("  [%7.3f %7.3f %7.3f]", static_cast<double>(comp[ri][s][0]),
                        static_cast<double>(comp[ri][s][1]), static_cast<double>(comp[ri][s][2]));
        }
        std::printf("\n");
    }
}

}} // namespace KRATE_UNITY_ID
