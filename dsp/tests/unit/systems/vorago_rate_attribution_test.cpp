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
