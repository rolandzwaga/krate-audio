// ==============================================================================
// Layer 0: Core Utility - Rate Reference
// ==============================================================================
// The laws that bring a quantity voiced at the 44.1 kHz reference to the running
// sample rate, so that every rate does the same thing in physical units and the
// 44.1 kHz sound stays (block-rate audit bars B2 / B3,
// specs/block-rate-audit/shared-design.md section 2.10).
//
// Contract:
// - Every function returns its 44.1 kHz value at fs == 44100 through a BRANCH,
//   never through arithmetic that happens to cancel (the macOS fast-math rule).
// - Every argument of pow / sqrt / log2 is clamped to its domain first; a
//   negative base is never fed to pow (a one-pole's sign is carried separately).
// - No state, no allocation, no infinity or NaN constant.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations)
// - Principle III: Modern C++ (constexpr, [[nodiscard]], C++20)
// - Principle IX: Layer 0 (stdlib only)
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace Krate::DSP {

/// The voicing reference: the rate at which every plugin's sound was voiced.
inline constexpr double kVoicingReferenceRateHz = 44100.0;
/// Nyquist of the voicing reference.
inline constexpr double kVoicingReferenceNyquistHz = 22050.0;

namespace detail {
/// fs floored at 1 Hz: every law below divides by it or takes its log.
[[nodiscard]] inline double flooredRateHz(double fs) noexcept {
    return fs > 1.0 ? fs : 1.0;
}
} // namespace detail

/// @brief A power-of-two size (FFT, table) scaled to the rate's octave:
/// sizeAt44k1 x 2^round(log2(fs / 44100)). 1x at 44.1 / 48 kHz, 2x at
/// 88.2 / 96 kHz, 4x at 176.4 / 192 kHz; never below 1.
[[nodiscard]] inline std::size_t rateScaledPow2(std::size_t sizeAt44k1, double fs) noexcept {
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return sizeAt44k1;
    constexpr long kMaxShift = 63;
    const long k = std::clamp(std::lround(std::log2(fs / kVoicingReferenceRateHz)),
                              -kMaxShift, kMaxShift);
    if (k >= 0)
        return sizeAt44k1 << static_cast<unsigned>(k);
    const std::size_t shifted = sizeAt44k1 >> static_cast<unsigned>(-k);
    return shifted > 0 ? shifted : std::size_t{1};
}

/// @brief A duration given in samples at 44.1 kHz, in samples at fs:
/// llround(n x fs / 44100) (the musical-time rule: never a truncating cast).
[[nodiscard]] inline std::int64_t referenceScaledSamples(double samplesAt44k1, double fs) noexcept {
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return static_cast<std::int64_t>(std::llround(samplesAt44k1));
    return static_cast<std::int64_t>(std::llround(samplesAt44k1 * fs / kVoicingReferenceRateHz));
}

/// @brief A one-pole's pole (y = p y + ...) voiced at 44.1 kHz, mapped to fs with
/// the same time constant in seconds: sign(p) x |p|^(44100 / fs). The pole is
/// clamped to [-1, 1]; its sign is restored after pow, never fed to it.
[[nodiscard]] inline double onePolePoleAtRate(double poleAt44k1, double fs) noexcept {
    const double p = std::clamp(poleAt44k1, -1.0, 1.0);
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return p;
    const double mag = std::pow(std::clamp(std::fabs(p), 0.0, 1.0), kVoicingReferenceRateHz / fs);
    return (p < 0.0) ? -mag : mag;
}

/// @brief A one-pole's coefficient a (the form y += a (x - y)) voiced at
/// 44.1 kHz, mapped to fs with the same time constant: 1 - onePolePoleAtRate(1 - a).
/// a <= 0 returns 0, a >= 1 returns 1.
[[nodiscard]] inline double onePoleCoeffAtRate(double coeffAt44k1, double fs) noexcept {
    if (coeffAt44k1 <= 0.0)
        return 0.0;
    if (coeffAt44k1 >= 1.0)
        return 1.0;
    if (detail::flooredRateHz(fs) == kVoicingReferenceRateHz)
        return coeffAt44k1;
    return 1.0 - onePolePoleAtRate(1.0 - coeffAt44k1, fs);
}

/// @brief The gain that keeps white noise at the same level per Hz:
/// sqrt(fs / refFs). It raises the full-band peak by the same factor, so a
/// consumer with a ceiling re-checks its cap.
[[nodiscard]] inline double whiteNoiseDensityGain(double fs,
                                                  double refFs = kVoicingReferenceRateHz) noexcept {
    fs = detail::flooredRateHz(fs);
    refFs = detail::flooredRateHz(refFs);
    if (fs == refFs)
        return 1.0;
    return std::sqrt(fs / refFs);
}

/// @brief A frequency given as a fraction of Nyquist, anchored at the
/// reference Nyquist: fraction x 22050 Hz.
[[nodiscard]] inline double hzAtReferenceNyquist(double fractionOfNyquist) noexcept {
    return fractionOfNyquist * kVoicingReferenceNyquistHz;
}

/// @brief Jot's per-loop damping coefficient a (the form y += a (x - y)) of
/// effects/fdn_reverb.h, computed at the reference and mapped to fs by
/// MAGNITUDE MATCH at 11.025 kHz (half the reference Nyquist):
///   L = loop x 44100, gDC = 10^(-3 L / (t60Dc x 44100)),
///   gNyq = 10^(-3 L / (t60Nyq x 44100)), ratio = clamp(gNyq / gDC, 0, 1)
///   (1 when gDC <= 1e-10), a44 = 2 ratio / (1 + ratio);
///   a = a44 at 44.1 kHz (a branch); elsewhere the coefficient whose |H| at
///   11.025 kHz equals the 44.1 kHz filter's: with G2 = |H44(11025 Hz)|^2,
///   c = cos(2 pi 11025 / fs), p = 1 - G2 c, q = 1 - G2, the pole is
///   b = (p - sqrt(p^2 - q^2)) / q = q / (p + sqrt(p^2 - q^2)) and a = 1 - b.
/// Why not design 2.10's corner-in-Hz law (onePoleCoeffAtRate): the 44.1 kHz
/// corner can sit above the reference Nyquist (FDN roomSize 0.5 / damping 0.5:
/// a44 = 0.966, corner about 23.7 kHz). At 44.1 kHz that filter is a gentle
/// tilt; kept in Hz at 192 kHz it becomes a real low-pass that loses 2.4x the
/// dB per loop at 8 kHz, so the 8 kHz T60 fell 29 % (BR-044 ruling, 2026-12-09).
/// Both decay times and the loop time are floored above 0. The result is
/// clamped to [0, 1]: damping 0 gives ratio 1 and a = 1, a legal value in
/// fdn_reverb.h's formula (design 2.10 wrote [0, 1)). a44 = 0 returns 0 and
/// G2 near 1 (no damping) returns 1, both by a branch.
[[nodiscard]] inline double jotDampingCoeff(double t60Dc, double t60AtRefNyquist, double loopSeconds,
                                            double fs) noexcept {
    constexpr double kMinSeconds = 1e-9;
    t60Dc = std::max(t60Dc, kMinSeconds);
    t60AtRefNyquist = std::max(t60AtRefNyquist, kMinSeconds);
    loopSeconds = std::max(loopSeconds, kMinSeconds);
    const double loopSamples = loopSeconds * kVoicingReferenceRateHz;
    const double gDC = std::pow(10.0, -3.0 * loopSamples / (t60Dc * kVoicingReferenceRateHz));
    const double gNyq = std::pow(10.0, -3.0 * loopSamples / (t60AtRefNyquist * kVoicingReferenceRateHz));
    const double ratio = std::clamp((gDC > 1e-10) ? (gNyq / gDC) : 1.0, 0.0, 1.0);
    const double a44 = std::clamp(2.0 * ratio / (1.0 + ratio), 0.0, 1.0);
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return a44;
    if (a44 <= 0.0)
        return 0.0;
    // |H44|^2 at 11.025 kHz, where w = pi / 2 at 44.1 kHz and cos(w) = 0:
    // a44^2 / (1 + b44^2).
    const double b44 = 1.0 - a44;
    const double g2 = std::clamp(a44 * a44 / (1.0 + b44 * b44), 0.0, 1.0);
    const double q = 1.0 - g2;
    constexpr double kNoDampingEpsilon = 1e-12;
    if (q <= kNoDampingEpsilon)
        return 1.0;
    // Written without cancellation (a44 can be 1e-4, G2 1e-8): 1 - c as
    // 2 sin^2(w / 2), p - q = G2 (1 - c), and a = 1 - b = (p - q + s) / (p + s).
    const double sinHalf = std::sin(std::numbers::pi * (0.5 * kVoicingReferenceNyquistHz) / fs);
    const double oneMinusC = 2.0 * sinHalf * sinHalf;
    const double pMinusQ = g2 * oneMinusC;
    const double p = q + pMinusQ;  // = 1 - G2 c >= q > 0
    const double s = std::sqrt(std::max(pMinusQ * (p + q), 0.0));
    return std::clamp((pMinusQ + s) / (p + s), 0.0, 1.0);
}

// =============================================================================
// fitSectionToReference (design section 2.24, task T5.60)
// =============================================================================

/// One fitted section H(z) = (b0 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2);
/// a first-order fit has b2 = a2 = 0. The identity is {1, 0, 0, 0, 0}.
struct ReferenceSectionFit {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
    /// max |20 log10(|H_fs(f) H_fit(f)| / target(f))| over 256 log-spaced
    /// frequencies of [fLowHz, fHighHz] (0 for the identity branches).
    double maxErrorDb = 0.0;
};

namespace detail::section_fit {

inline constexpr int kBandPoints = 64;    // log-spaced on [fLow, fHigh]: the fit
inline constexpr int kCapPoints = 32;     // linear in w on (fHigh, 0.999 Nyquist]: the cap
inline constexpr int kPoints = kBandPoints + kCapPoints;
inline constexpr int kCheckPoints = 256;  // log-spaced on [fLow, fHigh]: maxErrorDb
inline constexpr int kMaxParams = 5;      // ln gain, b1, b2, a1, a2
inline constexpr int kSkIterations = 12;
inline constexpr int kLmIterations = 150;
inline constexpr int kLmLawsonStart = 50;
inline constexpr int kLmTries = 12;
inline constexpr double kMaxRootRadius = 0.9999;
inline constexpr double kSeedPreferenceDb = 1e-3;   // a seed start is kept within this of the best
inline constexpr double kDbPerLogPower = 4.342944819032518;   // 10 / ln 10
inline constexpr double kTwoPi = 6.283185307179586;
inline constexpr double kPi = std::numbers::pi;

/// A monic polynomial {1, c1, c2} in z^-1.
using Poly = std::array<double, 3>;
using Params = std::array<double, kMaxParams>;
using Matrix = std::array<double, static_cast<std::size_t>(kPoints) * kMaxParams>;
using Column = std::array<double, kPoints>;

/// A magnitude the caller returned, kept finite and positive.
[[nodiscard]] inline double sanitizedMagnitude(double m) noexcept {
    if (!isFinite(m))
        return 1.0;
    return std::clamp(m, 1e-9, 1e9);
}

/// Least squares a x = b (m rows, n columns, row-major) by Householder QR.
/// a and b are overwritten; false when the system is rank-deficient.
[[nodiscard]] inline bool solveLeastSquares(Matrix& a, Column& b, int m, int n, Params& x) noexcept {
    for (int k = 0; k < n; ++k) {
        double norm = 0.0;
        for (int i = k; i < m; ++i)
            norm += a[i * n + k] * a[i * n + k];
        norm = std::sqrt(norm);
        if (!(norm > 0.0))
            return false;
        const double alpha = (a[k * n + k] > 0.0) ? -norm : norm;
        Column v{};
        for (int i = k; i < m; ++i)
            v[i] = a[i * n + k];
        v[k] -= alpha;
        double vv = 0.0;
        for (int i = k; i < m; ++i)
            vv += v[i] * v[i];
        if (!(vv > 0.0))
            continue;
        for (int j = k; j < n; ++j) {
            double s = 0.0;
            for (int i = k; i < m; ++i)
                s += v[i] * a[i * n + j];
            s = 2.0 * s / vv;
            for (int i = k; i < m; ++i)
                a[i * n + j] -= s * v[i];
        }
        double s = 0.0;
        for (int i = k; i < m; ++i)
            s += v[i] * b[i];
        s = 2.0 * s / vv;
        for (int i = k; i < m; ++i)
            b[i] -= s * v[i];
    }
    for (int r = n - 1; r >= 0; --r) {
        double s = b[r];
        for (int k = r + 1; k < n; ++k)
            s -= a[r * n + k] * x[k];
        const double d = a[r * n + r];
        if (!(std::fabs(d) > 1e-300))
            return false;
        x[r] = s / d;
        if (!isFinite(x[r]))
            return false;
    }
    return true;
}

/// The largest root magnitude of z^2 + c1 z + c2 (of z + c1 when c2 == 0).
[[nodiscard]] inline double rootRadius(const Poly& p) noexcept {
    const double disc = p[1] * p[1] - 4.0 * p[2];
    if (disc >= 0.0) {
        const double sq = std::sqrt(disc);
        return 0.5 * std::max(std::fabs(-p[1] + sq), std::fabs(-p[1] - sq));
    }
    return std::sqrt(std::max(p[2], 0.0));
}

/// p with its roots scaled inside kMaxRootRadius.
[[nodiscard]] inline Poly shrinkRoots(const Poly& p) noexcept {
    const double r = rootRadius(p);
    if (!(r > kMaxRootRadius))
        return p;
    const double k = 0.999 * kMaxRootRadius / r;
    return {1.0, p[1] * k, p[2] * k * k};
}

/// The root of r + 1/r = s with |r| <= 1; |s| < 2 is moved to +-2 (r = +-1).
[[nodiscard]] inline double unitDiscRoot(double s) noexcept {
    if (s >= 0.0) {
        s = std::max(s, 2.0);
        return 0.5 * (s - std::sqrt(std::max(s * s - 4.0, 0.0)));
    }
    s = std::min(s, -2.0);
    return 0.5 * (s + std::sqrt(std::max(s * s - 4.0, 0.0)));
}

struct SpectralFactor {
    Poly poly{1.0, 0.0, 0.0};
    double gain = 0.0;
};

/// The monic polynomial with roots in |z| <= 1 and the gain g such that
/// g^2 |poly(e^jw)|^2 = c0 + c1 cos w + c2 cos 2w. A trigonometric polynomial
/// that is negative somewhere is projected: its roots go onto the unit circle.
[[nodiscard]] inline SpectralFactor spectralFactor(double c0, double c1, double c2) noexcept {
    // In s = 2 cos w: P(s) = qa s^2 + qb s + qc, and every root s_k gives one
    // factor (1 + r^2 - r s) with r + 1/r = s_k.
    const double qa = 0.5 * c2;
    const double qb = 0.5 * c1;
    const double qc = c0 - c2;
    const double scale = std::fabs(qa) + std::fabs(qb) + std::fabs(qc);
    SpectralFactor out;
    if (std::fabs(qa) > 1e-12 * scale) {
        const double disc = qb * qb - 4.0 * qa * qc;
        if (disc < 0.0) {
            // s = sre +- j sim; r = (s - sqrt(s^2 - 4)) / 2, the root inside the circle.
            const double sre = -qb / (2.0 * qa);
            const double sim = std::sqrt(-disc) / (2.0 * std::fabs(qa));
            const double zr = sre * sre - sim * sim - 4.0;
            const double zi = 2.0 * sre * sim;
            const double mag = std::sqrt(zr * zr + zi * zi);
            const double sqr = std::sqrt(std::max(0.5 * (mag + zr), 0.0));
            const double sqi = ((zi >= 0.0) ? 1.0 : -1.0) * std::sqrt(std::max(0.5 * (mag - zr), 0.0));
            double rr = 0.5 * (sre - sqr);
            double ri = 0.5 * (sim - sqi);
            const double rr2 = 0.5 * (sre + sqr);
            const double ri2 = 0.5 * (sim + sqi);
            if (rr2 * rr2 + ri2 * ri2 < rr * rr + ri * ri) {
                rr = rr2;
                ri = ri2;
            }
            out.poly = {1.0, -2.0 * rr, rr * rr + ri * ri};
        } else {
            const double sq = std::sqrt(disc);
            const double s1 = (qb >= 0.0) ? (-qb - sq) / (2.0 * qa) : (-qb + sq) / (2.0 * qa);
            const double s2 = (s1 != 0.0) ? qc / (qa * s1) : 0.0;
            if (std::fabs(s1) < 2.0 && std::fabs(s2) < 2.0) {
                const double m = std::clamp(0.5 * (s1 + s2), -2.0, 2.0);   // a double root on the circle
                out.poly = {1.0, -m, 1.0};
            } else {
                const double r1 = unitDiscRoot(s1);
                const double r2 = unitDiscRoot(s2);
                out.poly = {1.0, -(r1 + r2), r1 * r2};
            }
        }
    } else if (std::fabs(qb) > 1e-12 * scale) {
        out.poly = {1.0, -unitDiscRoot(-qc / qb), 0.0};
    }
    // The gain where |poly| is the larger of its values at w = 0 and w = pi.
    const double at0 = 1.0 + out.poly[1] + out.poly[2];
    const double atPi = 1.0 - out.poly[1] + out.poly[2];
    const bool useZero = at0 * at0 >= atPi * atPi;
    const double polyMag2 = useZero ? at0 * at0 : atPi * atPi;
    const double trigValue = useZero ? (c0 + c1 + c2) : (c0 - c1 + c2);
    out.gain = (polyMag2 > 0.0) ? std::sqrt(std::max(trigValue, 0.0) / polyMag2) : 0.0;
    return out;
}

/// The fit grid: per point w, cos / sin of w and 2w, the target in dB
/// (10 log10 of the squared ratio) and whether it is a band or a cap point.
struct Grid {
    std::array<double, kPoints> c1{}, s1{}, c2{}, s2{}, targetDb{}, ratio2{};
    std::array<bool, kPoints> band{};
    int count = 0;
};

[[nodiscard]] inline double logMag2Db(const Poly& p, const Grid& g, int i, double& re, double& im) noexcept {
    re = 1.0 + p[1] * g.c1[i] + p[2] * g.c2[i];
    im = -(p[1] * g.s1[i] + p[2] * g.s2[i]);
    return kDbPerLogPower * std::log(std::max(re * re + im * im, 1e-300));
}

/// Parameters q = {ln gain, b1, (b2), a1, (a2)}.
struct Section {
    double lnGain = 0.0;
    Poly b{1.0, 0.0, 0.0};
    Poly a{1.0, 0.0, 0.0};
};

[[nodiscard]] inline Section unpack(const Params& q, int order) noexcept {
    Section s;
    s.lnGain = q[0];
    s.b = {1.0, q[1], (order == 2) ? q[2] : 0.0};
    s.a = {1.0, q[static_cast<std::size_t>(order) + 1], (order == 2) ? q[4] : 0.0};
    return s;
}

[[nodiscard]] inline bool feasible(const Section& s) noexcept {
    return isFinite(s.lnGain) && isFinite(s.b[1]) && isFinite(s.b[2]) && isFinite(s.a[1]) &&
           isFinite(s.a[2]) && rootRadius(s.b) <= kMaxRootRadius && rootRadius(s.a) <= kMaxRootRadius;
}

/// Residuals in dB: band points the signed error, cap points only the excess.
inline void residuals(const Section& s, const Grid& g, Column& r) noexcept {
    double re = 0.0;
    double im = 0.0;
    for (int i = 0; i < g.count; ++i) {
        const double v = 2.0 * kDbPerLogPower * s.lnGain + logMag2Db(s.b, g, i, re, im) -
                         logMag2Db(s.a, g, i, re, im) - g.targetDb[i];
        r[i] = g.band[i] ? v : std::max(v, 0.0);
    }
}

[[nodiscard]] inline double weightedCost(const Column& r, const Column& weights, int count) noexcept {
    double sum = 0.0;
    for (int i = 0; i < count; ++i)
        sum += weights[i] * r[i] * r[i];
    return sum;
}

[[nodiscard]] inline double worstResidual(const Column& r, int count) noexcept {
    double worst = 0.0;
    for (int i = 0; i < count; ++i)
        worst = std::max(worst, std::fabs(r[i]));
    return worst;
}

/// Levenberg-Marquardt on the dB residuals from `q`, steps that leave the
/// root-radius bound rejected; Lawson reweighting of the band points after
/// kLmLawsonStart iterations moves the least-squares fit towards minimax.
/// Returns the worst residual of the final q (written back).
[[nodiscard]] inline double refine(Params& q, int order, const Grid& g) noexcept {
    const int nP = 1 + 2 * order;
    Column weights{};
    for (int i = 0; i < g.count; ++i)
        weights[i] = 1.0;
    Column r{};
    double lambda = 1e-2;
    for (int it = 0; it < kLmIterations; ++it) {
        const Section s = unpack(q, order);
        residuals(s, g, r);
        const double base = weightedCost(r, weights, g.count);
        std::array<double, static_cast<std::size_t>(kMaxParams) * kMaxParams> h{};
        Params grad{};
        for (int i = 0; i < g.count; ++i) {
            if (!g.band[i] && !(r[i] > 0.0))
                continue;
            double bre = 0.0;
            double bim = 0.0;
            double are = 0.0;
            double aim = 0.0;
            (void)logMag2Db(s.b, g, i, bre, bim);
            (void)logMag2Db(s.a, g, i, are, aim);
            const double bm = std::max(bre * bre + bim * bim, 1e-300);
            const double am = std::max(are * are + aim * aim, 1e-300);
            Params row{};
            row[0] = 2.0 * kDbPerLogPower;
            row[1] = 2.0 * kDbPerLogPower * (g.c1[i] * bre - g.s1[i] * bim) / bm;
            if (order == 2)
                row[2] = 2.0 * kDbPerLogPower * (g.c2[i] * bre - g.s2[i] * bim) / bm;
            row[static_cast<std::size_t>(order) + 1] = -2.0 * kDbPerLogPower * (g.c1[i] * are - g.s1[i] * aim) / am;
            if (order == 2)
                row[4] = -2.0 * kDbPerLogPower * (g.c2[i] * are - g.s2[i] * aim) / am;
            for (int a = 0; a < nP; ++a) {
                grad[a] += weights[i] * row[a] * r[i];
                for (int b = 0; b < nP; ++b)
                    h[a * nP + b] += weights[i] * row[a] * row[b];
            }
        }
        for (int t = 0; t < kLmTries; ++t) {
            Matrix m{};
            Column rhs{};
            for (int a = 0; a < nP; ++a) {
                for (int b = 0; b < nP; ++b)
                    m[a * nP + b] = h[a * nP + b] + ((a == b) ? lambda * h[a * nP + a] + 1e-12 : 0.0);
                rhs[a] = -grad[a];
            }
            Params step{};
            if (solveLeastSquares(m, rhs, nP, nP, step)) {
                Params next = q;
                for (int k = 0; k < nP; ++k)
                    next[k] += step[k];
                const Section ns = unpack(next, order);
                if (feasible(ns)) {
                    Column nr{};
                    residuals(ns, g, nr);
                    if (weightedCost(nr, weights, g.count) < base) {
                        q = next;
                        lambda = std::max(lambda * 0.3, 1e-12);
                        break;
                    }
                }
            }
            lambda *= 10.0;
        }
        if (it >= kLmLawsonStart) {
            residuals(unpack(q, order), g, r);
            double worst = 0.0;
            for (int i = 0; i < g.count; ++i)
                if (g.band[i])
                    worst = std::max(worst, std::fabs(r[i]));
            if (worst > 0.0) {
                double sum = 0.0;
                int n = 0;
                for (int i = 0; i < g.count; ++i) {
                    if (!g.band[i])
                        continue;
                    weights[i] *= std::sqrt(std::fabs(r[i]) / worst) + 1e-3;
                    sum += weights[i];
                    ++n;
                }
                for (int i = 0; i < g.count; ++i)
                    if (g.band[i])
                        weights[i] *= static_cast<double>(n) / sum;
            }
        }
    }
    residuals(unpack(q, order), g, r);
    return worstResidual(r, g.count);
}

} // namespace detail::section_fit

/// @brief Fit one section so that |H_fs(f) x H_fit(f)| matches target(f) on
/// [fLowHz, fHighHz] (design 2.24: match the 44.1 kHz response up to a corner).
///
/// @param target       f (Hz) -> the 44.1 kHz reference magnitude (linear) the caller evaluates
/// @param currentAtFs  f (Hz) -> the magnitude of the stage as it runs at fs (return 1 to refit it)
/// @param fs           the rate the fitted section runs at
/// @param order        1 (one pole, one zero) or 2 (biquad); anything else is clamped
/// @param seed         optional: a neighbouring fit (a table interpolated between nodes passes the previous
///                     node's fit). It is refined as a third start and kept unless another start is better by
///                     more than kSeedPreferenceDb: where the band match is degenerate (at 88.2 kHz, twice the
///                     reference, a family of sections matches the band exactly and differs only above it) the
///                     plain choice follows the last bits of the arithmetic, so neighbouring nodes landed in
///                     different families and the blend between them missed the band by 0.07 dB on one compiler.
///
/// Control-thread code (prepare() or a parameter change, never per sample);
/// deterministic, no allocation (fixed-size arrays), no infinity / NaN constant.
/// Method: a Sanathanan-Koerner fit of the squared magnitude (spectrally
/// factored and projected to a realisable section) and the identity are both
/// refined by Levenberg-Marquardt on the dB error with Lawson reweighting; the
/// better one is returned. Zeros and poles stay inside radius 0.9999, and above
/// fHighHz the total response |H_fs H_fit| is held at or below the largest
/// target value of the band (a one-sided penalty), so a fitted section adds no
/// out-of-band boost.
/// Identity {1, 0, 0, 0, 0} by a branch at fs == 44.1 kHz, when target and
/// current agree on the whole band, and for an empty band; out-of-range
/// arguments are clamped (fHighHz to 0.49 fs) and a non-finite magnitude
/// counts as 1.
template <class TargetFn, class CurrentFn>
[[nodiscard]] ReferenceSectionFit fitSectionToReference(TargetFn target, CurrentFn currentAtFs, double fs,
                                                        double fLowHz, double fHighHz, int order = 2,
                                                        const ReferenceSectionFit* seed = nullptr) noexcept {
    namespace sf = detail::section_fit;
    const ReferenceSectionFit identity{};
    if (!detail::isFinite(fs))
        return identity;
    fs = detail::flooredRateHz(fs);
    if (fs == kVoicingReferenceRateHz)
        return identity;
    order = (order <= 1) ? 1 : 2;
    const double fHigh = std::min(detail::isFinite(fHighHz) ? fHighHz : 16000.0, 0.49 * fs);
    const double fLow = std::max(detail::isFinite(fLowHz) ? fLowHz : 20.0, 1e-3);
    if (!(fLow < fHigh))
        return identity;

    auto ratioDb = [&](double f, double& targetDb) noexcept {
        const double t = sf::sanitizedMagnitude(static_cast<double>(target(f)));
        const double c = sf::sanitizedMagnitude(static_cast<double>(currentAtFs(f)));
        targetDb = 2.0 * sf::kDbPerLogPower * std::log(t);
        return 2.0 * sf::kDbPerLogPower * (std::log(t) - std::log(c));
    };
    auto setTrig = [&](sf::Grid& g, int i, double w) noexcept {
        g.c1[i] = std::cos(w);
        g.s1[i] = std::sin(w);
        g.c2[i] = std::cos(2.0 * w);
        g.s2[i] = std::sin(2.0 * w);
    };

    sf::Grid grid;
    double maxTargetDb = -1e300;
    bool allZero = true;
    const double logSpan = std::log(fHigh / fLow);
    for (int i = 0; i < sf::kBandPoints; ++i) {
        const double f = (i == sf::kBandPoints - 1)
                             ? fHigh
                             : fLow * std::exp(logSpan * static_cast<double>(i) / (sf::kBandPoints - 1));
        double tDb = 0.0;
        grid.targetDb[i] = ratioDb(f, tDb);
        grid.ratio2[i] = std::exp(grid.targetDb[i] / sf::kDbPerLogPower);
        grid.band[i] = true;
        setTrig(grid, i, sf::kTwoPi * f / fs);
        maxTargetDb = std::max(maxTargetDb, tDb);
        allZero = allZero && std::fabs(grid.targetDb[i]) <= 1e-12;
    }
    if (allZero)
        return identity;
    const double wHigh = sf::kTwoPi * fHigh / fs;
    for (int k = 1; k <= sf::kCapPoints; ++k) {
        const int i = sf::kBandPoints + k - 1;
        const double w = wHigh + (0.999 * sf::kPi - wHigh) * static_cast<double>(k) / sf::kCapPoints;
        const double c = sf::sanitizedMagnitude(static_cast<double>(currentAtFs(w * fs / sf::kTwoPi)));
        grid.targetDb[i] = maxTargetDb - 2.0 * sf::kDbPerLogPower * std::log(c);
        grid.ratio2[i] = 0.0;
        grid.band[i] = false;
        setTrig(grid, i, w);
    }
    grid.count = sf::kPoints;

    // Start 1: Sanathanan-Koerner on the squared magnitude (band points),
    // N(w) = n0 + n1 cos w + n2 cos 2w over D(w) = 1 + d1 cos w + d2 cos 2w.
    const int nN = order + 1;
    const int nU = nN + order;
    std::array<sf::Params, 3> starts{};
    std::array<bool, 3> startValid{false, true, false};   // starts[1]: the identity, starts[2]: the seed
    if (seed != nullptr && seed->b0 > 0.0 && detail::isFinite(seed->b0)) {
        sf::Params q{};
        q[0] = std::log(seed->b0);
        q[1] = seed->b1 / seed->b0;
        if (order == 2)
            q[2] = seed->b2 / seed->b0;
        q[static_cast<std::size_t>(order) + 1] = seed->a1;
        if (order == 2)
            q[4] = seed->a2;
        starts[2] = q;
        startValid[2] = sf::feasible(sf::unpack(q, order));
    }
    {
        sf::Column dPrev{};
        for (int i = 0; i < sf::kBandPoints; ++i)
            dPrev[i] = 1.0;
        sf::Params u{};
        bool solved = false;
        for (int it = 0; it < sf::kSkIterations; ++it) {
            sf::Matrix m{};
            sf::Column rhs{};
            for (int i = 0; i < sf::kBandPoints; ++i) {
                const double g2 = grid.ratio2[i];
                const double s = 1.0 / (g2 * dPrev[i]);
                const std::array<double, 3> cosK{1.0, grid.c1[i], grid.c2[i]};
                for (int k = 0; k < nN; ++k)
                    m[i * nU + k] = s * cosK[k];
                for (int k = 1; k <= order; ++k)
                    m[i * nU + nN + k - 1] = -s * g2 * cosK[k];
                rhs[i] = s * g2;
            }
            sf::Params x{};
            if (!sf::solveLeastSquares(m, rhs, sf::kBandPoints, nU, x))
                break;
            u = x;
            solved = true;
            for (int i = 0; i < sf::kBandPoints; ++i) {
                const double d = 1.0 + u[static_cast<std::size_t>(nN)] * grid.c1[i] +
                                 ((order == 2) ? u[static_cast<std::size_t>(nN) + 1] * grid.c2[i] : 0.0);
                dPrev[i] = std::max(std::fabs(d), 1e-12);
            }
        }
        if (solved) {
            const sf::SpectralFactor num = sf::spectralFactor(u[0], u[1], (order == 2) ? u[2] : 0.0);
            const sf::SpectralFactor den = sf::spectralFactor(
                1.0, u[static_cast<std::size_t>(nN)], (order == 2) ? u[static_cast<std::size_t>(nN) + 1] : 0.0);
            if (num.gain > 0.0 && den.gain > 0.0) {
                const sf::Poly b = sf::shrinkRoots(num.poly);
                const sf::Poly a = sf::shrinkRoots(den.poly);
                sf::Params q{};
                q[0] = std::log(num.gain / den.gain);
                q[1] = b[1];
                if (order == 2)
                    q[2] = b[2];
                q[static_cast<std::size_t>(order) + 1] = a[1];
                if (order == 2)
                    q[4] = a[2];
                starts[0] = q;
                startValid[0] = sf::feasible(sf::unpack(q, order));
            }
        }
    }

    // Refine the starts; keep the best (the seed unless another is better by more than kSeedPreferenceDb).
    sf::Params best{};
    double bestWorst = 0.0;
    bool haveBest = false;
    sf::Params seeded{};
    double seededWorst = 0.0;
    bool haveSeeded = false;
    for (std::size_t s = 0; s < starts.size(); ++s) {
        if (!startValid[s])
            continue;
        sf::Params q = starts[s];
        sf::Column r{};
        sf::residuals(sf::unpack(q, order), grid, r);
        double mean = 0.0;
        for (int i = 0; i < sf::kBandPoints; ++i)
            mean += r[i];
        q[0] -= mean / sf::kBandPoints / (2.0 * sf::kDbPerLogPower);
        const double worst = sf::refine(q, order, grid);
        if (detail::isFinite(worst) && (!haveBest || worst < bestWorst)) {
            best = q;
            bestWorst = worst;
            haveBest = true;
        }
        if (s == 2 && detail::isFinite(worst)) {
            seeded = q;
            seededWorst = worst;
            haveSeeded = true;
        }
    }
    if (haveSeeded && seededWorst <= bestWorst + sf::kSeedPreferenceDb)
        best = seeded;
    sf::Section fitted;
    if (haveBest)
        fitted = sf::unpack(best, order);

    const double gain = std::exp(fitted.lnGain);
    ReferenceSectionFit out;
    out.b0 = gain;
    out.b1 = gain * fitted.b[1];
    out.b2 = gain * fitted.b[2];
    out.a1 = fitted.a[1];
    out.a2 = fitted.a[2];

    // maxErrorDb on a denser band grid.
    sf::Grid check;
    double worst = 0.0;
    for (int i = 0; i < sf::kCheckPoints; ++i) {
        const double f = (i == sf::kCheckPoints - 1)
                             ? fHigh
                             : fLow * std::exp(logSpan * static_cast<double>(i) / (sf::kCheckPoints - 1));
        double tDb = 0.0;
        check.targetDb[0] = ratioDb(f, tDb);
        setTrig(check, 0, sf::kTwoPi * f / fs);
        double re = 0.0;
        double im = 0.0;
        const double e = 2.0 * sf::kDbPerLogPower * fitted.lnGain + sf::logMag2Db(fitted.b, check, 0, re, im) -
                         sf::logMag2Db(fitted.a, check, 0, re, im) - check.targetDb[0];
        worst = std::max(worst, std::fabs(e));
    }
    out.maxErrorDb = worst;
    return out;
}

} // namespace Krate::DSP
