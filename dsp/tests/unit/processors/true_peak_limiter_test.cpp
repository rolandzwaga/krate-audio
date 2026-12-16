// ==============================================================================
// Unit Tests: TruePeakLimiter (look-ahead true-peak brickwall)
// ==============================================================================
// Layer 2: DSP Processor Tests
//
// Verifies the Membrum gain-staging Step 1 contract:
//  - a hot signal is bounded to the true-peak ceiling (no overshoot)
//  - quiet (below-threshold) signal passes transparently
//  - reported latency == look-ahead samples
//
// Constitution Compliance:
// - Principle VIII: Testing Discipline (DSP independently testable)
// - Principle XII: Test-First Development
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <krate/dsp/processors/true_peak_limiter.h>
#include <krate/dsp/primitives/oversampler.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

namespace {

constexpr double kSr = 48000.0;

// Independent true-peak meter using a HIGH-quality linear-phase FIR oversampler
// (different from the limiter's internal IIR detector) so the check is not
// self-referential.
float measureTruePeak(const std::vector<float>& x)
{
    Oversampler<4, 1> os;
    os.prepare(kSr, x.size(), OversamplingQuality::High, OversamplingMode::LinearPhase);
    std::vector<float> up(x.size() * 4, 0.0f);
    // upsample() is const-correct on input; copy to a mutable buffer for the API.
    std::vector<float> in = x;
    os.upsample(in.data(), up.data(), in.size(), 0);
    float peak = 0.0f;
    for (float s : up)
        peak = std::max(peak, std::fabs(s));
    return peak;
}

} // namespace

TEST_CASE("TruePeakLimiter bounds a hot signal to the ceiling", "[true_peak_limiter][gain_staging]")
{
    const int n = 4096;
    TruePeakLimiter lim;
    lim.prepare(kSr, n);
    lim.setCeilingDb(-1.0f);          // -1 dBTP, linear ~0.8913
    const float ceil = lim.getCeilingLinear();

    // A loud 1 kHz sine at +6 dBFS (amplitude 2.0) — well over the ceiling.
    std::vector<float> L(n), R(n);
    for (int i = 0; i < n; ++i)
    {
        const float s = 2.0f * std::sin(2.0f * 3.14159265f * 1000.0f
                                        * static_cast<float>(i) / static_cast<float>(kSr));
        L[i] = s;
        R[i] = s;
    }

    lim.processBlock(L.data(), R.data(), n);

    // Skip a few samples for the IIR detector to settle (zero latency -> no
    // look-ahead delay to skip).
    const int skip = 64;
    float samplePeak = 0.0f;
    std::vector<float> tail;
    for (int i = skip; i < n; ++i)
    {
        samplePeak = std::max(samplePeak, std::fabs(L[i]));
        tail.push_back(L[i]);
    }

    // Sample-level guarantee is exact (tp >= |sample|).
    REQUIRE(samplePeak <= ceil + 1.0e-4f);

    // Independent true-peak (4x FIR) must not exceed full scale, and should sit
    // at/under the ceiling within inter-sample detector tolerance.
    const float tp = measureTruePeak(tail);
    REQUIRE(tp <= 1.0f);                 // never reaches 0 dBFS
    REQUIRE(tp <= ceil + 0.06f);         // within ~0.5 dB of the -1 dBTP target
}

// Profundum Phase 9 T029: the halfband detector (opt-in) under the same bars as the IIR detector.
TEST_CASE("TruePeakLimiter halfband detector bounds a hot signal to the ceiling",
          "[true_peak_limiter][gain_staging][profundum]")
{
    const int n = 4096;
    TruePeakLimiter lim;
    lim.prepare(kSr, n);
    lim.setCeilingDb(-1.0f);
    lim.setHalfbandDetector(true);
    REQUIRE(lim.halfbandDetector());
    const float ceil = lim.getCeilingLinear();

    std::vector<float> L(n), R(n);
    for (int i = 0; i < n; ++i)
    {
        const float s = 2.0f * std::sin(2.0f * 3.14159265f * 1000.0f
                                        * static_cast<float>(i) / static_cast<float>(kSr));
        L[i] = s;
        R[i] = s;
    }
    lim.processBlock(L.data(), R.data(), n);

    const int skip = 64;
    float samplePeak = 0.0f;
    std::vector<float> tail;
    for (int i = skip; i < n; ++i)
    {
        samplePeak = std::max(samplePeak, std::fabs(L[i]));
        tail.push_back(L[i]);
    }
    REQUIRE(samplePeak <= ceil + 1.0e-4f);   // sample-level guarantee, exact
    const float tp = measureTruePeak(tail);
    REQUIRE(tp <= 1.0f);
    REQUIRE(tp <= ceil + 0.06f);             // within ~0.5 dB of the -1 dBTP target

    // Quiet input is untouched (gain stays 1) and the output is not delayed.
    TruePeakLimiter quiet;
    quiet.prepare(kSr, n);
    quiet.setHalfbandDetector(true);
    std::vector<float> qL(n, 0.0f), qR(n, 0.0f), qIn(n, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        qIn[i] = 0.25f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(i) / static_cast<float>(kSr));
        qL[i] = qIn[i];
        qR[i] = qIn[i];
    }
    quiet.processBlock(qL.data(), qR.data(), n);
    for (int i = 0; i < n; ++i)
        REQUIRE(qL[i] == Approx(qIn[i]).margin(1.0e-6));
}

TEST_CASE("TruePeakLimiter passes a quiet signal transparently", "[true_peak_limiter][gain_staging]")
{
    const int n = 2048;
    TruePeakLimiter lim;
    lim.prepare(kSr, n);
    lim.setCeilingDb(-1.0f);

    std::vector<float> in(n), L(n), R(n);
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.1f * std::sin(2.0f * 3.14159265f * 220.0f
                                        * static_cast<float>(i) / static_cast<float>(kSr)); // -20 dBFS
        in[i] = s;
        L[i]  = s;
        R[i]  = s;
    }

    lim.processBlock(L.data(), R.data(), n);

    // Zero latency + below threshold => unity gain, output equals input at the
    // SAME index, bit-exact.
    for (int i = 0; i < n; ++i)
        REQUIRE(L[i] == Approx(in[i]).margin(1.0e-6));
}

TEST_CASE("TruePeakLimiter adds no latency (output not delayed)", "[true_peak_limiter][gain_staging]")
{
    const int n = 256;
    TruePeakLimiter lim;
    lim.prepare(kSr, n);
    lim.setCeilingDb(-1.0f);

    std::vector<float> L(n, 0.0f), R(n, 0.0f);
    L[100] = 0.5f; R[100] = 0.5f;  // below the ceiling -> passes at unity
    lim.processBlock(L.data(), R.data(), n);

    REQUIRE(std::fabs(L[100]) > 0.4f);            // energy at the SAME index
    REQUIRE(L[99] == Approx(0.0f).margin(1.0e-6)); // nothing leaks earlier
}

TEST_CASE("TruePeakLimiter stays finite on extreme input", "[true_peak_limiter][gain_staging]")
{
    TruePeakLimiter lim;
    lim.prepare(kSr, 256);
    lim.setCeilingDb(-1.0f);
    const float ceil = lim.getCeilingLinear();

    const int n = 256;
    std::vector<float> L(n), R(n);
    for (int i = 0; i < n; ++i) { L[i] = (i % 2 == 0) ? 50.0f : -50.0f; R[i] = -L[i]; }

    lim.processBlock(L.data(), R.data(), n);

    const int skip = 8;
    for (int i = skip; i < n; ++i)
    {
        REQUIRE(std::isfinite(L[i]));
        REQUIRE(std::isfinite(R[i]));
        REQUIRE(std::fabs(L[i]) <= ceil + 1.0e-4f);
        REQUIRE(std::fabs(R[i]) <= ceil + 1.0e-4f);
    }
}

// S1: a host block larger than the prepared maxBlockSize must not overflow the
// oversampling scratch buffers (processBlock chunks internally).
TEST_CASE("TruePeakLimiter handles blocks larger than maxBlockSize",
          "[true_peak_limiter][gain_staging]")
{
    TruePeakLimiter lim;
    lim.prepare(kSr, /*maxBlockSize*/ 64);  // deliberately small
    lim.setCeilingDb(-1.0f);
    const float ceil = lim.getCeilingLinear();

    const int n = 300;  // > maxBlockSize -> exercises internal chunking
    std::vector<float> L(n), R(n);
    for (int i = 0; i < n; ++i)
    {
        const float s = 2.0f * std::sin(2.0f * 3.14159265f * 1000.0f
                                        * static_cast<float>(i) / static_cast<float>(kSr));
        L[i] = s; R[i] = s;
    }

    lim.processBlock(L.data(), R.data(), n);  // must not crash / overflow

    for (int i = 96; i < n; ++i)
    {
        REQUIRE(std::isfinite(L[i]));
        REQUIRE(std::fabs(L[i]) <= ceil + 1.0e-4f);
    }
}


// The header's sample-level guarantee is exact: |out| <= ceiling with no margin. A gain of
// ceiling / tp applied to a sample with |sample| == tp can round one ulp ABOVE the ceiling in
// float (found by the Profundum Phase 6 chain gates, SC-014(c) / SC-021), so this sweeps many
// settled DC levels above the ceiling, where tp == |sample| and the rounding is exposed.
TEST_CASE("TruePeakLimiter sample-level ceiling is exact (no float overshoot)",
          "[true_peak_limiter][gain_staging]")
{
    constexpr int kLevels = 2000;
    constexpr int n = 256;
    int over = 0;
    float worst = 0.0f;
    float ceil = 0.0f;
    for (int k = 0; k < kLevels; ++k)
    {
        TruePeakLimiter lim;
        lim.prepare(kSr, n);
        lim.setCeilingDb(-1.0f);
        ceil = lim.getCeilingLinear();
        const float level = 0.9f + 3.1f * static_cast<float>(k) / static_cast<float>(kLevels);
        std::vector<float> L(n, level), R(n, -level);
        lim.processBlock(L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
        {
            for (const float v : {L[i], R[i]})
            {
                const float a = std::fabs(v);
                worst = std::max(worst, a);
                if (a > ceil)
                    ++over;
            }
        }
    }
    INFO("samples above the ceiling: " << over << ", worst |out| - ceiling = " << (worst - ceil));
    CHECK(over == 0);
}

// -----------------------------------------------------------------------------
// Profundum Phase 9 G14-1 (user ruling 2026-10-21): the opt-in look-ahead
// -----------------------------------------------------------------------------

namespace {
/// A hot, asymmetric, harmonic-rich bass tone: the material on which the zero-look-ahead limiter's
/// sample-by-sample gain steps read +1.02 dBTP (SC-013) and -46 dBFS of off-lattice content (SC-021).
std::vector<float> hotAsymmetricTone(int n)
{
    std::vector<float> x(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(kSr);
        float v = 0.0f;
        for (int h = 1; h <= 40; ++h)
            v += std::sin(2.0f * 3.14159265f * 41.2f * static_cast<float>(h) * t + 0.3f * static_cast<float>(h))
                 / static_cast<float>(h);
        v = v > 0.0f ? 2.6f * v : 1.1f * v;   // asymmetric, well over the ceiling
        x[static_cast<std::size_t>(i)] = v;
    }
    return x;
}
}  // namespace

TEST_CASE("TruePeakLimiter look-ahead is off by default and bit-identical to the zero-latency path",
          "[true_peak_limiter][gain_staging][profundum]")
{
    const int n = 8192;
    TruePeakLimiter a, b;
    a.prepare(kSr, 512);
    b.setLookaheadSamples(0);
    b.prepare(kSr, 512);
    REQUIRE(a.lookaheadSamples() == 0u);
    REQUIRE(b.lookaheadSamples() == 0u);
    const std::vector<float> in = hotAsymmetricTone(n);
    std::vector<float> aL = in, aR = in, bL = in, bR = in;
    a.processBlock(aL.data(), aR.data(), n);
    b.processBlock(bL.data(), bR.data(), n);
    for (int i = 0; i < n; ++i)
    {
        REQUIRE(aL[static_cast<std::size_t>(i)] == bL[static_cast<std::size_t>(i)]);
        REQUIRE(aR[static_cast<std::size_t>(i)] == bR[static_cast<std::size_t>(i)]);
    }
}

TEST_CASE("TruePeakLimiter look-ahead delays the audio by N samples and passes quiet input bit for bit",
          "[true_peak_limiter][gain_staging][profundum]")
{
    const int n = 4096;
    const std::size_t N = 64;
    TruePeakLimiter lim;
    lim.setLookaheadSamples(N);
    lim.prepare(kSr, 512);
    REQUIRE(lim.lookaheadSamples() == N);
    std::vector<float> in(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
        in[static_cast<std::size_t>(i)] =
            0.25f * std::sin(2.0f * 3.14159265f * 220.0f * static_cast<float>(i) / static_cast<float>(kSr));
    std::vector<float> L = in, R = in;
    lim.processBlock(L.data(), R.data(), n);
    for (std::size_t i = 0; i < N; ++i)
        REQUIRE(L[i] == 0.0f);   // the delay line's initial silence
    for (std::size_t i = N; i < static_cast<std::size_t>(n); ++i)
    {
        REQUIRE(L[i] == in[i - N]);
        REQUIRE(R[i] == in[i - N]);
    }
    lim.setLookaheadSamples(TruePeakLimiter::kMaxLookaheadSamples + 5);
    lim.prepare(kSr, 512);
    REQUIRE(lim.lookaheadSamples() == TruePeakLimiter::kMaxLookaheadSamples);   // clamped
}

TEST_CASE("TruePeakLimiter look-ahead bounds the true peak where the zero-latency path overshoots",
          "[true_peak_limiter][gain_staging][profundum]")
{
    const int n = 48000;
    const std::vector<float> in = hotAsymmetricTone(n);

    TruePeakLimiter zero;
    zero.prepare(kSr, 512);
    zero.setCeilingDb(-1.0f);
    zero.setHalfbandDetector(true);
    std::vector<float> zL = in, zR = in;
    zero.processBlock(zL.data(), zR.data(), n);

    TruePeakLimiter la;
    la.setLookaheadSamples(64);
    la.prepare(kSr, 512);
    la.setCeilingDb(-1.0f);
    la.setHalfbandDetector(true);
    std::vector<float> lL = in, lR = in;
    la.processBlock(lL.data(), lR.data(), n);

    const float ceil = la.getCeilingLinear();
    const int skip = 4800;   // past the release settling
    float zPeak = 0.0f, lPeak = 0.0f;
    std::vector<float> zTail, lTail;
    for (int i = skip; i < n; ++i)
    {
        zPeak = std::max(zPeak, std::fabs(zL[static_cast<std::size_t>(i)]));
        lPeak = std::max(lPeak, std::fabs(lL[static_cast<std::size_t>(i)]));
        zTail.push_back(zL[static_cast<std::size_t>(i)]);
        lTail.push_back(lL[static_cast<std::size_t>(i)]);
    }
    REQUIRE(zPeak <= ceil + 1.0e-4f);   // both keep the sample-level guarantee
    REQUIRE(lPeak <= ceil + 1.0e-4f);
    const float zTp = measureTruePeak(zTail);
    const float lTp = measureTruePeak(lTail);
    INFO("true peak: zero-look-ahead " << 20.0f * std::log10(zTp) << " dBTP, look-ahead 64 "
                                        << 20.0f * std::log10(lTp) << " dBTP, ceiling " << 20.0f * std::log10(ceil));
    REQUIRE(lTp <= ceil * 1.0116f);   // within 0.1 dB of the ceiling (SC-013's allowance)
    REQUIRE(lTp < zTp);               // and below what the stepping gain lets through
}

// -----------------------------------------------------------------------------
// Membrum audit T4.26 (MB-242, PLAUSIBLE, VERIFY-FIRST): in-cycle gain ripple of the release law
// -----------------------------------------------------------------------------
// The finding: the fixed 80 ms one-pole release rises between the cycles of a hot kick and is pulled down
// again at the next peak, a gain ripple inside each cycle (-27.6 dB on a +9 dB default-kit kick). Its fix
// was an opt-in release hold, to be added only if this case is red without one. Measured on the limiter
// as it ships (1 ms look-ahead, as Membrum runs it, no hold): -43.4 dB, so the bar holds without a hold
// and the hold is refuted (a 25 ms hold prototype read -55.0 dB; not added). The case pins the bar.

namespace {
constexpr double kRippleSr = 44100.0;
constexpr std::size_t kRippleLookahead = 44;   // 1 ms at 44.1 kHz (Membrum's bus limiter, T4.26)
constexpr float kGainProbe = 1.0e-3f;          // DC on R: out R / kGainProbe is the applied gain

/// A decaying 50 Hz sine burst (period 20 ms, peak +8 dBFS, envelope exp(-t / 0.3 s)): a hot kick body.
std::vector<float> hotKickBurst(int n)
{
    const float peak = std::pow(10.0f, 8.0f / 20.0f);
    std::vector<float> x(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / kRippleSr;
        x[static_cast<std::size_t>(i)] =
            static_cast<float>(static_cast<double>(peak) * std::exp(-t / 0.3) * std::sin(2.0 * 3.141592653589793 * 50.0 * t));
    }
    return x;
}

/// Residual of the limiter's gain fluctuation faster than 15 Hz, in dB relative to the output, over
/// [80 ms, 300 ms] (the limiter is engaged until about 311 ms). g is read per sample from the DC probe on
/// R (|R| = 1e-3 adds nothing to the detected peak); g15 is g low-passed at 15 Hz, zero phase (one-pole
/// forward and backward), so the slow gain contour is not counted; residual = y - x(n - L) * g15 (Faust
/// compressors.lib limiter_lad: gain fluctuations above about 15 Hz are heard as timbre). The window
/// starts 80 ms in, where the 15 Hz smoother has settled from the attack step by more than 60 dB (from
/// 50 ms on the reading changes by under 2 dB; at 30 ms the smoother's own attack error dominates).
/// `interpolating`: Membrum's detector since T2.23 (MB-241).
double gainRippleResidualDb(bool interpolating)
{
    const int n = static_cast<int>(kRippleSr * 0.5);
    const std::vector<float> x = hotKickBurst(n);
    std::vector<float> L = x;
    std::vector<float> R(static_cast<std::size_t>(n), kGainProbe);
    TruePeakLimiter lim;
    lim.setLookaheadSamples(kRippleLookahead);
    lim.setInterpolatingDetector(interpolating);
    lim.prepare(kRippleSr, 512);
    lim.setCeilingDb(-1.0f);
    REQUIRE(lim.lookaheadSamples() == kRippleLookahead);
    lim.processBlock(L.data(), R.data(), n);

    const auto N = static_cast<std::size_t>(n);
    std::vector<double> g(N, 1.0);
    for (std::size_t i = kRippleLookahead; i < N; ++i)
        g[i] = static_cast<double>(R[i]) / static_cast<double>(kGainProbe);
    const double a = std::exp(-2.0 * 3.141592653589793 * 15.0 / kRippleSr);
    std::vector<double> g15(N);
    double s = g[kRippleLookahead];
    for (std::size_t i = kRippleLookahead; i < N; ++i)
    {
        s = a * s + (1.0 - a) * g[i];
        g15[i] = s;
    }
    for (std::size_t i = N; i-- > kRippleLookahead;)
    {
        s = a * s + (1.0 - a) * g15[i];
        g15[i] = s;
    }
    double eRes = 0.0;
    double eOut = 0.0;
    const auto i0 = static_cast<std::size_t>(0.080 * kRippleSr);
    const auto i1 = static_cast<std::size_t>(0.300 * kRippleSr);
    for (std::size_t i = i0; i < i1; ++i)
    {
        const double y = L[i];
        const double r = y - static_cast<double>(x[i - kRippleLookahead]) * g15[i];
        eRes += r * r;
        eOut += y * y;
    }
    return 10.0 * std::log10(std::max(eRes, 1e-30) / eOut);
}
}  // namespace

TEST_CASE("TruePeakLimiter release hold removes in-cycle gain ripple on a hot kick (MB-242)",
          "[true_peak_limiter][gain_staging][MB242]")
{
    const double residual = gainRippleResidualDb(false);
    INFO("residual y - x * g15 re output (1 ms look-ahead, fixed one-pole release, no hold): " << residual
                                                                                                << " dB");
    CHECK(residual <= -40.0);
    // T2.23 (MB-241): Membrum's bus limiter now runs the interpolating detector (ramp N - 8).
    const double residualInterp = gainRippleResidualDb(true);
    INFO("the same with the interpolating detector: " << residualInterp << " dB");
    CHECK(residualInterp <= -40.0);
}

// -----------------------------------------------------------------------------
// Membrum audit T2.23 (MB-241, user ruling 2026-11-26): the interpolating detector
// -----------------------------------------------------------------------------
// On Membrum's 16-pad downbeat the IIR detector read the raw sample as the true peak (2.1925 where the
// band-limited peak is 2.2066), so that sample left at exactly the -1 dBTP ceiling and the output's true
// peak read up to -0.88 dBTP. The opt-in interpolating detector reads the band-limited peak inside the same
// look-ahead (latency N unchanged, gain ramp N - 8).

namespace {
constexpr double kInterpSr = 44100.0;
constexpr std::size_t kInterpLookahead = 44;   // 1 ms at 44.1 kHz (Membrum's bus limiter)

/// A dense, hot, decaying high-frequency transient over a 60 Hz kick: the material whose inter-sample
/// peaks sit well above its samples. Peak about +6 dBFS.
std::vector<float> denseHotTransient(int n)
{
    constexpr double kTwoPi = 2.0 * 3.141592653589793;
    const std::array<double, 5> f{3100.0, 5730.0, 8270.0, 11930.0, 14210.0};
    const std::array<double, 5> ph{0.3, 1.9, 4.1, 2.6, 5.3};
    std::vector<float> x(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        const double t = static_cast<double>(i) / kInterpSr;
        double hf = 0.0;
        for (std::size_t k = 0; k < f.size(); ++k)
            hf += std::sin(kTwoPi * f[k] * t + ph[k]);
        const double v = 0.9 * std::exp(-t / 0.04) * hf + 1.2 * std::exp(-t / 0.2) * std::sin(kTwoPi * 60.0 * t);
        x[static_cast<std::size_t>(i)] = static_cast<float>(v);
    }
    return x;
}

/// Independent true-peak meter: 16x band-limited reconstruction by a 128-tap Hann-windowed sinc
/// (not the limiter's 16-tap Kaiser interpolator), skipping `skip` leading samples.
double sincTruePeak(const std::vector<float>& x, std::size_t skip)
{
    constexpr double kPi = 3.141592653589793;
    constexpr int kHalf = 64;
    constexpr int kOver = 16;
    double best = 0.0;
    const int n = static_cast<int>(x.size());
    for (int j = static_cast<int>(skip); j + 1 < n; ++j)
    {
        for (int p = 0; p < kOver; ++p)
        {
            const double tt = static_cast<double>(j) + static_cast<double>(p) / kOver;
            double acc = 0.0;
            for (int k = j - kHalf + 1; k <= j + kHalf; ++k)
            {
                if (k < 0 || k >= n)
                    continue;
                const double u = tt - static_cast<double>(k);
                const double s = (u == 0.0) ? 1.0 : std::sin(kPi * u) / (kPi * u);
                const double w = 0.5 + 0.5 * std::cos(kPi * u / static_cast<double>(kHalf));
                acc += static_cast<double>(x[static_cast<std::size_t>(k)]) * s * w;
            }
            best = std::max(best, std::fabs(acc));
        }
    }
    return best;
}

struct InterpReading
{
    int pinned = 0;            ///< output samples within 1e-5 of the ceiling
    float samplePeak = 0.0f;   ///< largest |output sample|
    double truePeak = 0.0;     ///< sincTruePeak of the output
};

InterpReading runDenseTransient(bool interpolating, std::size_t lookahead)
{
    const int n = static_cast<int>(kInterpSr * 0.25);
    const std::vector<float> in = denseHotTransient(n);
    std::vector<float> L = in, R = in;
    TruePeakLimiter lim;
    lim.setLookaheadSamples(lookahead);
    lim.setInterpolatingDetector(interpolating);
    lim.prepare(kInterpSr, 256);
    lim.setCeilingDb(-1.0f);
    lim.processBlock(L.data(), R.data(), n);
    const float ceil = lim.getCeilingLinear();
    InterpReading r;
    for (const float v : L)
    {
        r.samplePeak = std::max(r.samplePeak, std::fabs(v));
        if (std::fabs(std::fabs(v) - ceil) < 1.0e-5f)
            ++r.pinned;
    }
    r.truePeak = sincTruePeak(L, lookahead);
    return r;
}
}  // namespace

TEST_CASE("TruePeakLimiter interpolating detector reads the band-limited peak inside the look-ahead (MB-241)",
          "[true_peak_limiter][gain_staging][MB241]")
{
    // Off by default; engages only with a look-ahead of at least 16 samples.
    {
        TruePeakLimiter def;
        def.setLookaheadSamples(kInterpLookahead);
        def.prepare(kInterpSr, 256);
        CHECK_FALSE(def.interpolatingDetector());
        TruePeakLimiter shortLa;
        shortLa.setLookaheadSamples(15);
        shortLa.setInterpolatingDetector(true);
        shortLa.prepare(kInterpSr, 256);
        CHECK_FALSE(shortLa.interpolatingDetector());
        TruePeakLimiter on;
        on.setLookaheadSamples(kInterpLookahead);
        on.setInterpolatingDetector(true);
        on.prepare(kInterpSr, 256);
        CHECK(on.interpolatingDetector());
        CHECK(on.lookaheadSamples() == kInterpLookahead);   // latency unchanged
    }

    const float ceil = std::pow(10.0f, -1.0f / 20.0f);
    const InterpReading iir = runDenseTransient(false, kInterpLookahead);
    const InterpReading interp = runDenseTransient(true, kInterpLookahead);
    INFO("IIR detector: " << iir.pinned << " samples at the ceiling, true peak "
                          << 20.0 * std::log10(iir.truePeak) << " dBTP; interpolating: " << interp.pinned
                          << " at the ceiling, true peak " << 20.0 * std::log10(interp.truePeak)
                          << " dBTP; ceiling -1 dBTP");
    CHECK(interp.samplePeak <= ceil);                     // the sample-level bound stays exact
    CHECK(interp.pinned == 0);                            // no sample left at the ceiling
    CHECK(interp.truePeak <= ceil * 1.0023);              // true peak within 0.02 dB of the ceiling
    CHECK(interp.truePeak < iir.truePeak);

    // The delay is still N: quiet input passes bit for bit, N samples late.
    {
        const int n = 2048;
        TruePeakLimiter lim;
        lim.setLookaheadSamples(kInterpLookahead);
        lim.setInterpolatingDetector(true);
        lim.prepare(kInterpSr, 256);
        std::vector<float> in(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i)
            in[static_cast<std::size_t>(i)] =
                0.25f * std::sin(2.0f * 3.14159265f * 9000.0f * static_cast<float>(i) / static_cast<float>(kInterpSr));
        std::vector<float> L = in, R = in;
        lim.processBlock(L.data(), R.data(), n);
        for (std::size_t i = kInterpLookahead; i < static_cast<std::size_t>(n); ++i)
            REQUIRE(L[i] == in[i - kInterpLookahead]);
    }
}

// Block-rate audit T5.1 (shared-design.md 2.17): the look-ahead given as a time, resolved by prepare() to
// llround(ms x fs / 1000) samples, clamped to [0, kMaxLookaheadSamples].
TEST_CASE("TruePeakLimiter setLookaheadMs resolves at prepare to the rate", "[processors][true-peak-limiter]")
{
    constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    // Profundum's 64 samples at 44.1 kHz (BR-114) and Membrum's 1 ms (T4.26, MB-241).
    constexpr std::array<std::size_t, 6> k64At44k1{64, 70, 128, 139, 256, 279};
    constexpr std::array<std::size_t, 6> kOneMs{44, 48, 88, 96, 176, 192};

    for (std::size_t k = 0; k < kRates.size(); ++k)
    {
        INFO("fs " << kRates[k]);
        TruePeakLimiter a;
        a.setLookaheadMs(64.0 / 44.1);
        a.prepare(kRates[k], 512);
        CHECK(a.lookaheadSamples() == k64At44k1[k]);

        TruePeakLimiter b;
        b.setLookaheadMs(1.0);
        b.setInterpolatingDetector(true);   // Membrum's bus limiter
        b.prepare(kRates[k], 512);
        CHECK(b.lookaheadSamples() == kOneMs[k]);
        CHECK(b.interpolatingDetector());
    }

    SECTION("clamped to kMaxLookaheadSamples")
    {
        TruePeakLimiter lim;
        lim.setLookaheadMs(100.0);
        lim.prepare(192000.0, 512);
        CHECK(lim.lookaheadSamples() == TruePeakLimiter::kMaxLookaheadSamples);
    }

    SECTION("the last setter called before prepare() wins, in both orders")
    {
        TruePeakLimiter msLast;
        msLast.setLookaheadSamples(300);
        msLast.setLookaheadMs(1.0);
        msLast.prepare(96000.0, 512);
        CHECK(msLast.lookaheadSamples() == 96u);

        TruePeakLimiter samplesLast;
        samplesLast.setLookaheadMs(1.0);
        samplesLast.setLookaheadSamples(300);
        samplesLast.prepare(96000.0, 512);
        CHECK(samplesLast.lookaheadSamples() == 300u);
    }

    SECTION("a negative time gives no look-ahead")
    {
        TruePeakLimiter lim;
        lim.setLookaheadSamples(64);
        lim.setLookaheadMs(-1.0);
        lim.prepare(48000.0, 512);
        CHECK(lim.lookaheadSamples() == 0u);
    }

    SECTION("a re-prepare at another rate re-resolves the time")
    {
        TruePeakLimiter lim;
        lim.setLookaheadMs(1.0);
        lim.prepare(44100.0, 512);
        CHECK(lim.lookaheadSamples() == 44u);
        lim.prepare(192000.0, 512);
        CHECK(lim.lookaheadSamples() == 192u);
        lim.prepare(88200.0, 256);
        CHECK(lim.lookaheadSamples() == 88u);
    }

    SECTION("setLookaheadMs(1.0) renders bit-identically to setLookaheadSamples(llround(fs / 1000))")
    {
        for (const double fs : kRates)
        {
            INFO("fs " << fs);
            const int n = 6000;
            TruePeakLimiter viaMs, viaSamples;
            viaMs.setLookaheadMs(1.0);
            viaMs.setInterpolatingDetector(true);
            viaMs.prepare(fs, 512);
            viaMs.setCeilingDb(-1.0f);
            viaSamples.setLookaheadSamples(static_cast<std::size_t>(std::llround(fs / 1000.0)));
            viaSamples.setInterpolatingDetector(true);
            viaSamples.prepare(fs, 512);
            viaSamples.setCeilingDb(-1.0f);
            REQUIRE(viaMs.lookaheadSamples() == viaSamples.lookaheadSamples());
            const std::vector<float> in = hotAsymmetricTone(n);
            std::vector<float> aL = in, aR = in, bL = in, bR = in;
            viaMs.processBlock(aL.data(), aR.data(), n);
            viaSamples.processBlock(bL.data(), bR.data(), n);
            for (std::size_t i = 0; i < static_cast<std::size_t>(n); ++i)
            {
                REQUIRE(aL[i] == bL[i]);
                REQUIRE(aR[i] == bR[i]);
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
