// ==============================================================================
// Block-rate audit T5.45 (BR-183): Ruinae's granular, wavefolder, comb and phaser
// types measured alone, outside Ruinae, at 44.1, 48, 96 and 192 kHz
// ==============================================================================
// The Ruinae probe saw four types drift with the sample rate (dist-granular,
// dist-wavefolder, filter-comb, fx-phaser). Each case here renders one component
// with Ruinae's settings, feeds it the same signal in physical units at every
// rate, and measures it with the block-rate probe's 24 bands (40 Hz - 16 kHz, a
// band more than 60 dB under the strongest reads as that floor) and its centroid.
// The probe header (tests/test_helpers/block_rate_probe.h, energySpectrum,
// bandEnergiesDb, centroidHz) includes the VST3 SDK, which the dsp test targets do
// not link, so the measurement is test-local here, as in the other dsp rate tests.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/primitives/comb_filter.h>
#include <krate/dsp/primitives/wavefolder.h>
#include <krate/dsp/processors/granular_distortion.h>
#include <krate/dsp/processors/phaser.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr int kFtdBands = 24;
constexpr double kFtdBandLoHz = 40.0;
constexpr double kFtdBandHiHz = 16000.0;
constexpr double kFtdTwoPi = 6.28318530717958647692;
constexpr double kFtdBandBarDb = 1.5;  // B2: spectrum below 16 kHz within 1.5 dB of 44.1 kHz
constexpr std::array<double, 4> kFtdRates = {44100.0, 48000.0, 96000.0, 192000.0};

void ftdFft(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -kFtdTwoPi / static_cast<double>(len);
        const std::complex<double> w(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> c(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> t = a[i + k + len / 2] * c;
                a[i + k + len / 2] = a[i + k] - t;
                a[i + k] += t;
                c *= w;
            }
        }
    }
}

struct FtdSpectrum {
    double df = 1.0;
    std::vector<double> energy;  // bins 0..n/2
};

/// The probe's spectrum: energy per bin of x[from, to), rectangular, zero-padded to at least 1 s.
/// hann = true windows the segment (used only to split harmonic from inharmonic energy).
FtdSpectrum ftdSpectrum(const std::vector<float>& x, double sr, std::size_t from, std::size_t to, bool hann = false) {
    FtdSpectrum sp;
    const std::size_t len = to > from ? to - from : 0;
    std::size_t n = 1;
    while (n < std::max<std::size_t>(len, static_cast<std::size_t>(sr))) n <<= 1;
    sp.df = sr / static_cast<double>(n);
    sp.energy.assign(n / 2 + 1, 0.0);
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < len; ++i) {
        const double w = hann ? 0.5 - 0.5 * std::cos(kFtdTwoPi * static_cast<double>(i) / static_cast<double>(len)) : 1.0;
        a[i] = static_cast<double>(x[from + i]) * w;
    }
    ftdFft(a);
    for (std::size_t k = 1; k < n / 2; ++k) sp.energy[k] = 2.0 * std::norm(a[k]) / static_cast<double>(n) / sr;
    return sp;
}

/// The probe's 24 band levels in dB; keep(f) selects the bins counted (all by default).
template <typename Keep>
std::array<double, kFtdBands> ftdBandsDb(const FtdSpectrum& sp, Keep keep) {
    std::array<double, kFtdBands> e{};
    const double ratio = std::pow(kFtdBandHiHz / kFtdBandLoHz, 1.0 / kFtdBands);
    for (std::size_t k = 1; k < sp.energy.size(); ++k) {
        const double f = static_cast<double>(k) * sp.df;
        if (f < kFtdBandLoHz || f >= kFtdBandHiHz || !keep(f)) continue;
        const int b = std::min(kFtdBands - 1, static_cast<int>(std::floor(std::log(f / kFtdBandLoHz) / std::log(ratio))));
        e[static_cast<std::size_t>(b)] += sp.energy[k];
    }
    double mx = 0.0;
    for (double v : e) mx = std::max(mx, v);
    std::array<double, kFtdBands> db{};
    for (std::size_t b = 0; b < db.size(); ++b) db[b] = 10.0 * std::log10(std::max(e[b], mx * 1e-6 + 1e-300));
    return db;
}

std::array<double, kFtdBands> ftdBandsDb(const FtdSpectrum& sp) {
    return ftdBandsDb(sp, [](double) { return true; });
}

/// Power-weighted centroid in [20 Hz, 16 kHz], as the probe computes it.
double ftdCentroidHz(const FtdSpectrum& sp) {
    double num = 0.0;
    double den = 0.0;
    for (std::size_t k = 1; k < sp.energy.size(); ++k) {
        const double f = static_cast<double>(k) * sp.df;
        if (f < 20.0 || f > kFtdBandHiHz) continue;
        num += f * sp.energy[k];
        den += sp.energy[k];
    }
    return den > 0.0 ? num / den : 0.0;
}

/// The probe's band distance: the RMS of the 24 band differences, in dB; worst = the largest band difference.
double ftdBandDistance(const std::array<double, kFtdBands>& a, const std::array<double, kFtdBands>& ref,
                       double* worst = nullptr, int* worstBand = nullptr) {
    double s2 = 0.0;
    double w = 0.0;
    int wb = 0;
    for (std::size_t b = 0; b < a.size(); ++b) {
        const double d = a[b] - ref[b];
        s2 += d * d;
        if (std::fabs(d) > std::fabs(w)) {
            w = d;
            wb = static_cast<int>(b);
        }
    }
    if (worst != nullptr) *worst = w;
    if (worstBand != nullptr) *worstBand = wb;
    return std::sqrt(s2 / kFtdBands);
}

double ftdBandLoHz(int b) {
    return kFtdBandLoHz * std::pow(kFtdBandHiHz / kFtdBandLoHz, static_cast<double>(b) / kFtdBands);
}

/// A sum of sinusoids, the same continuous-time signal at every rate (complex rotators, renormalised).
std::vector<float> ftdSines(double fs, double seconds, const std::vector<double>& hz, const std::vector<double>& amp,
                            const std::vector<double>& phase) {
    const auto n = static_cast<std::size_t>(std::llround(seconds * fs));
    std::vector<std::complex<double>> z(hz.size());
    std::vector<std::complex<double>> w(hz.size());
    for (std::size_t p = 0; p < hz.size(); ++p) {
        z[p] = std::polar(amp[p], phase[p]);
        w[p] = std::polar(1.0, kFtdTwoPi * hz[p] / fs);
    }
    std::vector<float> x(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (std::size_t p = 0; p < z.size(); ++p) {
            acc += z[p].imag();
            z[p] *= w[p];
        }
        x[i] = static_cast<float>(acc);
        if ((i & 4095u) == 4095u) {
            for (std::size_t p = 0; p < z.size(); ++p) z[p] *= amp[p] / std::abs(z[p]);
        }
    }
    return x;
}

/// A sawtooth at f0 with every harmonic below 20 kHz (below the Nyquist of every rate), peak about amp.
std::vector<float> ftdSaw(double fs, double seconds, double f0, double amp) {
    std::vector<double> hz;
    std::vector<double> a;
    std::vector<double> ph;
    for (int k = 1; static_cast<double>(k) * f0 < 20000.0; ++k) {
        hz.push_back(static_cast<double>(k) * f0);
        a.push_back(amp * (2.0 / 3.14159265358979323846) / static_cast<double>(k));
        ph.push_back(0.0);
    }
    return ftdSines(fs, seconds, hz, a, ph);
}

/// Band-limited white noise: partials every 13.7 Hz from 20 Hz to 20 kHz, equal amplitude (flat per Hz),
/// seeded random phases, RMS about rms. The same signal in physical units at every rate.
std::vector<float> ftdNoise(double fs, double seconds, double rms) {
    std::vector<double> hz;
    std::vector<double> ph;
    std::uint32_t rng = 0x2545F491u;
    for (double f = 20.0; f < 20000.0; f += 13.7) {
        hz.push_back(f);
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        ph.push_back(kFtdTwoPi * static_cast<double>(rng) / 4294967296.0);
    }
    const double a = rms * std::sqrt(2.0 / static_cast<double>(hz.size()));
    return ftdSines(fs, seconds, hz, std::vector<double>(hz.size(), a), ph);
}

std::size_t ftdAt(double seconds, double fs) {
    return static_cast<std::size_t>(std::llround(seconds * fs));
}

const char* ftdRateLabel(double fs) {
    if (fs == 44100.0) return "44.1k";
    if (fs == 48000.0) return "48k";
    if (fs == 96000.0) return "96k";
    if (fs == 176400.0) return "176.4k";
    return "192k";
}

// -----------------------------------------------------------------------------
// Phaser
// -----------------------------------------------------------------------------

constexpr double kPhNoteOff = 1.5;   // s
constexpr double kPhSeconds = 2.0;   // s

/// Ruinae's phaser at its parameter defaults (plugins/ruinae/src/parameters/phaser_params.h: rate 0.5 Hz,
/// depth 0.5, feedback +0.5, mix 0.5, 4 stages, centre 1 kHz, spread 0, sine), processed in stereo as
/// RuinaeEffectsChain does, 512-sample blocks; a 220 Hz saw until kPhNoteOff, then silence. Left channel.
std::vector<float> ftdRenderPhaser(double fs, float feedback) {
    Phaser ph;
    ph.setRate(0.5f);
    ph.setDepth(0.5f);
    ph.setFeedback(feedback);
    ph.setMix(0.5f);
    ph.setNumStages(4);
    ph.setCenterFrequency(1000.0f);
    ph.setStereoSpread(0.0f);
    ph.setWaveform(Waveform::Sine);
    ph.prepare(fs);
    ph.reset();
    std::vector<float> l = ftdSaw(fs, kPhSeconds, 220.0, 0.5);
    std::fill(l.begin() + static_cast<std::ptrdiff_t>(ftdAt(kPhNoteOff, fs)), l.end(), 0.0f);
    std::vector<float> r = l;
    for (std::size_t i = 0; i < l.size(); i += 512) {
        const std::size_t n = std::min<std::size_t>(512, l.size() - i);
        ph.processStereo(l.data() + i, r.data() + i, n);
    }
    return l;
}

/// Time from kPhNoteOff to the level falling to half the level of the 100 ms before it, in ms
/// (RMS over 2 ms windows, 0.05 ms hops).
double ftdHalfDecayMs(const std::vector<float>& x, double fs) {
    auto rms = [&](double t0, double t1) {
        const std::size_t a = ftdAt(t0, fs);
        const std::size_t b = std::min(ftdAt(t1, fs), x.size());
        double s = 0.0;
        for (std::size_t i = a; i < b; ++i) s += static_cast<double>(x[i]) * static_cast<double>(x[i]);
        return b > a ? std::sqrt(s / static_cast<double>(b - a)) : 0.0;
    };
    const double ref = rms(kPhNoteOff - 0.1, kPhNoteOff);
    for (double t = kPhNoteOff - 0.002; t < kPhSeconds - 0.002; t += 0.00005) {
        if (t >= kPhNoteOff - 0.001 && rms(t, t + 0.002) < 0.5 * ref) return 1000.0 * (t + 0.001 - kPhNoteOff);
    }
    return 1000.0 * (kPhSeconds - kPhNoteOff);
}

struct FtdPhaserRow {
    double dist = 0.0;
    double worst = 0.0;
    int worstBand = 0;
    double centroidPct = 0.0;
    double decayMs = 0.0;
};

std::array<FtdPhaserRow, kFtdRates.size()> ftdMeasurePhaser(float feedback) {
    std::array<FtdPhaserRow, kFtdRates.size()> rows{};
    std::array<double, kFtdBands> ref{};
    double refCentroid = 0.0;
    double refDecay = 0.0;
    for (std::size_t r = 0; r < kFtdRates.size(); ++r) {
        const double fs = kFtdRates[r];
        const std::vector<float> y = ftdRenderPhaser(fs, feedback);
        const FtdSpectrum sp = ftdSpectrum(y, fs, ftdAt(0.05, fs), ftdAt(kPhNoteOff, fs));
        const auto bands = ftdBandsDb(sp);
        const double c = ftdCentroidHz(sp);
        const double d = ftdHalfDecayMs(y, fs);
        if (r == 0) {
            ref = bands;
            refCentroid = c;
            refDecay = d;
        }
        rows[r].dist = ftdBandDistance(bands, ref, &rows[r].worst, &rows[r].worstBand);
        rows[r].centroidPct = 100.0 * (c - refCentroid) / refCentroid;
        rows[r].decayMs = d - refDecay;
        std::printf("phaser fb %.2f %-6s band_distance %.4f dB (worst from %.0f Hz %+.3f dB), centroid %.1f Hz (%+.3f %%), "
                    "half-decay %.3f ms (%+.3f ms)\n",
                    static_cast<double>(feedback), ftdRateLabel(fs), rows[r].dist, ftdBandLoHz(rows[r].worstBand),
                    rows[r].worst, c, rows[r].centroidPct, d, rows[r].decayMs);
    }
    return rows;
}

// -----------------------------------------------------------------------------
// Feedback comb
// -----------------------------------------------------------------------------

/// Ruinae's comb filter (ruinae_voice.h: prepare(fs, 0.05), delay = 1000 / 220 ms in samples, resonance
/// 0.4 = Q 12.06 = feedback 0.4 x 0.98, damping 0, makeup 1), white noise in. integerDelay rounds the
/// delay to whole samples, which takes the linear-interpolation loss out of the feedback loop.
std::array<double, kFtdBands> ftdCombBands(double fs, bool integerDelay) {
    FeedbackComb comb;
    comb.prepare(fs, 0.05f);
    comb.setFeedback(0.4f * 0.98f);
    comb.setDamping(0.0f);
    const auto direct = static_cast<float>((1000.0f / 220.0f) * 0.001 * fs);
    comb.setDelaySamples(integerDelay ? std::round(direct) : direct);
    std::vector<float> x = ftdNoise(fs, 1.5, 0.1);
    for (auto& s : x) s = comb.process(s);
    return ftdBandsDb(ftdSpectrum(x, fs, ftdAt(0.5, fs), x.size()));
}

// -----------------------------------------------------------------------------
// Wavefolder
// -----------------------------------------------------------------------------

/// Ruinae's wavefolder: Triangle (fold type default 0), fold amount drive 0.7 x 10, on a 220 Hz saw.
std::vector<float> ftdFold(double fs) {
    Wavefolder wf;
    wf.setType(WavefoldType::Triangle);
    wf.setFoldAmount(0.7f * 10.0f);
    std::vector<float> x = ftdSaw(fs, 1.0, 220.0, 0.5);
    wf.processBlock(x.data(), x.size());
    return x;
}

/// True when f lies within 5 Hz of a harmonic of 220 Hz.
bool ftdHarmonic(double f) {
    const double k = std::round(f / 220.0);
    return k >= 1.0 && std::fabs(f - k * 220.0) <= 5.0;
}

/// Energy below 16 kHz that is not a harmonic of 220 Hz, relative to all of it, in dB (Hann-windowed).
double ftdInharmonicShareDb(const FtdSpectrum& sp) {
    double inh = 0.0;
    double all = 0.0;
    for (std::size_t k = 1; k < sp.energy.size(); ++k) {
        const double f = static_cast<double>(k) * sp.df;
        if (f < kFtdBandLoHz || f >= kFtdBandHiHz) continue;
        all += sp.energy[k];
        if (!ftdHarmonic(f)) inh += sp.energy[k];
    }
    return 10.0 * std::log10(std::max(inh, 1e-300) / std::max(all, 1e-300));
}

// -----------------------------------------------------------------------------
// Granular distortion
// -----------------------------------------------------------------------------

/// Ruinae's granular distortion: drive 1 + 0.7 x 19, mix 1, grain size 5 + 0.47 x 95 ms, density
/// 1 + 0.43 x 7, drive variation 0, position jitter 0 (Ruinae's defaults), 512-sample blocks, a 220 Hz saw.
/// Band energies of 0.25 s - 2 s, linear.
std::array<double, kFtdBands> ftdGranularEnergies(double fs, std::uint32_t seed) {
    GranularDistortion g;
    g.seed(seed);
    g.prepare(fs, 512);
    g.setDrive(1.0f + 0.7f * 19.0f);
    g.setMix(1.0f);
    g.setGrainSize(5.0f + 0.47f * 95.0f);
    g.setGrainDensity(1.0f + 0.43f * 7.0f);
    g.setDriveVariation(0.0f);
    g.setPositionJitter(0.0f);
    std::vector<float> x = ftdSaw(fs, 2.0, 220.0, 0.5);
    for (std::size_t i = 0; i < x.size(); i += 512) g.process(x.data() + i, std::min<std::size_t>(512, x.size() - i));
    const auto db = ftdBandsDb(ftdSpectrum(x, fs, ftdAt(0.25, fs), x.size()));
    std::array<double, kFtdBands> e{};
    for (std::size_t b = 0; b < e.size(); ++b) e[b] = std::pow(10.0, db[b] / 10.0);
    return e;
}

} // namespace

TEST_CASE("Phaser_ResponseAndDecayMatchTheReferenceRate", "[phaser][rate][block-rate]") {
    const auto withFeedback = ftdMeasurePhaser(0.5f);
    const auto noFeedback = ftdMeasurePhaser(0.0f);
    for (std::size_t r = 1; r < kFtdRates.size(); ++r) {
        INFO(ftdRateLabel(kFtdRates[r]) << ": band distance " << withFeedback[r].dist << " dB (feedback 0: "
                                        << noFeedback[r].dist << " dB), half-decay " << withFeedback[r].decayMs
                                        << " ms against 44.1k, centroid " << withFeedback[r].centroidPct << " %");
        CHECK(withFeedback[r].dist <= kFtdBandBarDb);
        CHECK(std::fabs(withFeedback[r].decayMs) <= 1.0);
        // The feedback loop adds no drift of its own: its delay is 1 / 44100 s at every rate (BR-183). With the
        // one-sample loop delay it added 0.43 dB at 96 kHz and 0.85 dB at 192 kHz to the feedback-0 distance.
        CHECK(withFeedback[r].dist <= noFeedback[r].dist + 0.25);
    }
}

TEST_CASE("FeedbackComb_RateDriftIsInterpolationLoss", "[comb_filter][rate][block-rate]") {
    const auto ref = ftdCombBands(44100.0, false);
    const auto refInt = ftdCombBands(44100.0, true);
    for (std::size_t r = 1; r < kFtdRates.size(); ++r) {
        const double fs = kFtdRates[r];
        double worst = 0.0;
        int wb = 0;
        double worstInt = 0.0;
        int wbInt = 0;
        const double dist = ftdBandDistance(ftdCombBands(fs, false), ref, &worst, &wb);
        const double distInt = ftdBandDistance(ftdCombBands(fs, true), refInt, &worstInt, &wbInt);
        std::printf("comb %-6s band_distance %.4f dB (worst from %.0f Hz %+.3f dB); integer delay %.4f dB "
                    "(worst from %.0f Hz %+.3f dB)\n",
                    ftdRateLabel(fs), dist, ftdBandLoHz(wb), worst, distInt, ftdBandLoHz(wbInt), worstInt);
        INFO(ftdRateLabel(fs) << ": band distance " << dist << " dB, integer delay " << distInt << " dB");
        CHECK(dist <= kFtdBandBarDb);
        CHECK(distInt <= kFtdBandBarDb);
    }
}

// BR-183 accepted exception under the ruling of 2026-12-06: the 44.1 kHz render is the reference (B3).
TEST_CASE("Wavefolder_RateDriftIsAliasing", "[wavefolder][rate][block-rate][.]") {
    // The 4x render (176.4 kHz) holds no alias energy below 16 kHz worth measuring; its bands, which stop at
    // 16 kHz, are those of the same render decimated to 44.1 kHz through an ideal low-pass.
    const double fs4 = 176400.0;
    const std::vector<float> y44 = ftdFold(44100.0);
    const std::vector<float> y4 = ftdFold(fs4);
    const FtdSpectrum sp44 = ftdSpectrum(y44, 44100.0, 0, y44.size());
    const FtdSpectrum sp4 = ftdSpectrum(y4, fs4, 0, y4.size());
    const FtdSpectrum h44 = ftdSpectrum(y44, 44100.0, 0, y44.size(), true);
    const FtdSpectrum h4 = ftdSpectrum(y4, fs4, 0, y4.size(), true);
    double worst = 0.0;
    int wb = 0;
    const double dist = ftdBandDistance(ftdBandsDb(sp44), ftdBandsDb(sp4), &worst, &wb);
    double worstH = 0.0;
    int wbH = 0;
    const double distHarm = ftdBandDistance(ftdBandsDb(h44, ftdHarmonic), ftdBandsDb(h4, ftdHarmonic), &worstH, &wbH);
    const double inh44 = ftdInharmonicShareDb(h44);
    const double inh4 = ftdInharmonicShareDb(h4);
    std::printf("wavefolder 44.1k vs 4x: band_distance %.4f dB (worst from %.0f Hz %+.3f dB), centroid %.1f / %.1f Hz; "
                "harmonics only %.4f dB (worst from %.0f Hz %+.3f dB); inharmonic share %.2f dB at 44.1k, %.2f dB at 4x\n",
                dist, ftdBandLoHz(wb), worst, ftdCentroidHz(sp44), ftdCentroidHz(sp4), distHarm, ftdBandLoHz(wbH),
                worstH, inh44, inh4);
    for (std::size_t r = 1; r < kFtdRates.size(); ++r) {
        const double fs = kFtdRates[r];
        const std::vector<float> y = ftdFold(fs);
        const FtdSpectrum sp = ftdSpectrum(y, fs, 0, y.size());
        double w = 0.0;
        int b = 0;
        const double d = ftdBandDistance(ftdBandsDb(sp), ftdBandsDb(sp44), &w, &b);
        std::printf("wavefolder %-6s band_distance %.4f dB against 44.1k (worst from %.0f Hz %+.3f dB), centroid %+.3f %%, "
                    "inharmonic share %.2f dB\n",
                    ftdRateLabel(fs), d, ftdBandLoHz(b), w,
                    100.0 * (ftdCentroidHz(sp) - ftdCentroidHz(sp44)) / ftdCentroidHz(sp44),
                    ftdInharmonicShareDb(ftdSpectrum(y, fs, 0, y.size(), true)));
    }
    INFO("44.1k against 4x: band distance " << dist << " dB, harmonics only " << distHarm
                                            << " dB; inharmonic share " << inh44 << " / " << inh4 << " dB");
    // The drift is aliasing when the full spectra differ beyond the bar, the harmonics alone agree, and the
    // 44.1 kHz render holds far more inharmonic (alias) energy than the 4x render.
    CHECK(dist > kFtdBandBarDb);
    CHECK(distHarm <= kFtdBandBarDb);
    CHECK(inh44 > inh4 + 10.0);
}

TEST_CASE("GranularDistortion_RateStatisticsMatch", "[granular_distortion][rate][block-rate]") {
    constexpr int kSeeds = 16;
    std::array<double, kFtdBands> ref{};
    for (std::size_t r = 0; r < kFtdRates.size(); ++r) {
        const double fs = kFtdRates[r];
        std::array<double, kFtdBands> mean{};
        for (int s = 0; s < kSeeds; ++s) {
            const auto e = ftdGranularEnergies(fs, 1000u + static_cast<std::uint32_t>(s) * 7919u);
            for (std::size_t b = 0; b < mean.size(); ++b) mean[b] += e[b] / kSeeds;
        }
        std::array<double, kFtdBands> db{};
        for (std::size_t b = 0; b < db.size(); ++b) db[b] = 10.0 * std::log10(std::max(mean[b], 1e-300));
        if (r == 0) ref = db;
        double worst = 0.0;
        int wb = 0;
        const double dist = ftdBandDistance(db, ref, &worst, &wb);
        std::printf("granular %-6s mean of %d seeds: band_distance %.4f dB (worst from %.0f Hz %+.3f dB)\n",
                    ftdRateLabel(fs), kSeeds, dist, ftdBandLoHz(wb), worst);
        INFO(ftdRateLabel(fs) << ": band distance of the seed means " << dist << " dB");
        CHECK(dist <= kFtdBandBarDb);
    }
}

}} // namespace KRATE_UNITY_ID
