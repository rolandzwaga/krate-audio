// ==============================================================================
// Test helper: where the energy of a settled tone sits
// ==============================================================================
// A 4-term Blackman-Harris power spectrum of the end of a render (side lobes below
// -92 dB, main lobe +-4 bins), the share of its energy near given frequencies, and
// its strongest line. For tests that ask "does this sound at the right pitch?".
//
// Window: F. J. Harris, "On the use of windows for harmonic analysis with the
// discrete Fourier transform", Proc. IEEE 66(1), 1978 (minimum 4-term).
// ==============================================================================

#pragma once

#include <krate/dsp/primitives/fft.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

namespace Krate::DSP::TestUtils {

/// Power of a real signal per FFT bin.
struct ToneSpectrum {
    std::vector<double> power;  ///< |X|^2 of bins 0 .. n / 2
    double binHz = 0.0;

    [[nodiscard]] double total() const {
        double sum = 0.0;
        for (const double p : power) sum += p;
        return sum;
    }

    /// Energy of the bins within @p widthHz of any frequency of @p hz; a bin counts once.
    [[nodiscard]] double energyNear(std::span<const double> hz, double widthHz) const {
        std::vector<char> counted(power.size(), 0);
        double sum = 0.0;
        for (const double f : hz) {
            for (auto k = static_cast<std::size_t>(std::ceil(std::max(f - widthHz, 0.0) / binHz));
                 k < power.size() && static_cast<double>(k) * binHz <= f + widthHz; ++k) {
                if (counted[k] == 0) sum += power[k];
                counted[k] = 1;
            }
        }
        return sum;
    }

    /// Share (0 .. 1) of the whole energy within @p widthHz of any frequency of @p hz.
    [[nodiscard]] double shareNear(std::span<const double> hz, double widthHz) const {
        return energyNear(hz, widthHz) / std::max(total(), 1e-30);
    }

    /// Frequency of the strongest line: a parabola through the log power of its top three bins.
    [[nodiscard]] double strongestHz() const {
        const auto top = std::max_element(power.begin() + 1, power.end() - 1);
        const auto k = static_cast<double>(std::distance(power.begin(), top));
        const double a = std::log(std::max(*(top - 1), 1e-30));
        const double b = std::log(std::max(*top, 1e-30));
        const double c = std::log(std::max(*(top + 1), 1e-30));
        const double curve = a - 2.0 * b + c;
        return (k + (curve < 0.0 ? 0.5 * (a - c) / curve : 0.0)) * binHz;
    }
};

/// Spectrum of the last @p points samples (a power of two, at most the signal's length) of @p signal.
[[nodiscard]] inline ToneSpectrum toneSpectrumOfEnd(std::span<const float> signal, double sampleRate,
                                                    std::size_t points = 65536) {
    constexpr double kTau = 6.283185307179586476925;
    const auto tail = signal.last(points);
    std::vector<float> windowed(points);
    for (std::size_t i = 0; i < points; ++i) {
        const double t = kTau * static_cast<double>(i) / static_cast<double>(points);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2.0 * t) - 0.01168 * std::cos(3.0 * t);
        windowed[i] = static_cast<float>(static_cast<double>(tail[i]) * w);
    }
    FFT fft;
    fft.prepare(points);
    std::vector<Complex> bins(points / 2 + 1);
    fft.forward(windowed.data(), bins.data());
    ToneSpectrum out;
    out.power.resize(bins.size());
    for (std::size_t k = 0; k < bins.size(); ++k) {
        const auto re = static_cast<double>(bins[k].real);
        const auto im = static_cast<double>(bins[k].imag);
        out.power[k] = re * re + im * im;
    }
    out.binHz = sampleRate / static_cast<double>(points);
    return out;
}

}  // namespace Krate::DSP::TestUtils
