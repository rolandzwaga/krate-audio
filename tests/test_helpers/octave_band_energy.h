// ==============================================================================
// octave_band_energy.h -- continuous-time energy per octave band of a render
// ==============================================================================
// For tests that compare the same sound at different sample rates (fix plan
// T4.28, MB-276). The energy is continuous-time (sum x^2 / fs split by band),
// so a rate-invariant signal reads the same at every rate.
//
// It takes ONE transform of the whole render, zero-padded to a power of two of
// at least `minSeconds`, so the resolution in Hz is nearly the same at every
// rate. Frames of a fixed sample count are not rate-invariant: at 96 kHz a
// frame is half as long and its main lobe twice as wide in Hz, so a mode near
// an octave edge leaks across it differently (Membrum's default voice read
// -0.52 dB at 62.5 Hz and -1.05 dB at 250 Hz at 96 kHz through 8192-point Hann
// frames and -0.02 / -0.04 dB through this transform, same renders,
// 2026-11-27). Krate::DSP::FFT stops at 8192 points, hence the local radix-2
// transform.
// ==============================================================================
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

namespace Krate::Test {

/// Octave bands with lower edges 62.5, 125, ... 8000 Hz.
inline constexpr int kNumOctaveBands = 8;
using OctaveBands = std::array<double, kNumOctaveBands>;

/// Lower edge (Hz) of octave band `b`.
[[nodiscard]] inline double octaveBandLoHz(int b)
{
    return 62.5 * std::pow(2.0, b);
}

/// Continuous-time energy of `x` (sampled at `fs`) per octave band, by
/// Parseval: sum x^2 = (1 / N) sum |X_k|^2.
[[nodiscard]] inline OctaveBands octaveBandEnergies(const std::vector<float>& x, double fs,
                                                    double minSeconds)
{
    std::size_t n = 1;
    const auto minLen = std::max(x.size(), static_cast<std::size_t>(fs * minSeconds));
    while (n < minLen)
        n <<= 1;
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < x.size(); ++i)
        a[i] = static_cast<double>(x[i]);
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> u = a[i + k];
                const std::complex<double> v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    // Bin k stands for [f_k - df / 2, f_k + df / 2). A bin that straddles a
    // band edge is split by the share of its width on each side: the bin grid
    // differs per rate (2.7 Hz at 44.1 kHz against 2.9 Hz at 48 kHz for a
    // 0.3 s transform), and a narrow mode sitting on an edge (a 2 kHz mode on
    // the 2 kHz edge) otherwise lands on one side or the other by the grid.
    OctaveBands e{};
    const double df = fs / static_cast<double>(n);
    const auto bandOf = [](double f) { return static_cast<int>(std::floor(std::log2(f / 62.5))); };
    const auto add = [&e](int b, double v) {
        if (b >= 0 && b < kNumOctaveBands)
            e[static_cast<std::size_t>(b)] += v;
    };
    for (std::size_t k = 1; k < n / 2; ++k)
    {
        const double f = static_cast<double>(k) * df;
        const double energy = 2.0 * std::norm(a[k]) / static_cast<double>(n) / fs;
        const double lo = f - 0.5 * df;
        const double hi = f + 0.5 * df;
        const int bLo = bandOf(lo);
        const int bHi = bandOf(hi);
        if (bLo == bHi)
        {
            add(bLo, energy);
            continue;
        }
        const double edge = octaveBandLoHz(bHi);
        const double upper = (hi - edge) / df;
        add(bLo, energy * (1.0 - upper));
        add(bHi, energy * upper);
    }
    return e;
}

} // namespace Krate::Test
