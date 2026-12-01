// ==============================================================================
// Seraphis perf: a FROZEN synthetic DSP workload that calibrates the machine
// ==============================================================================
// WHY (2026-12-01, user ruling). Seraphis_FullPoly_CpuBudget_WithFullSurface
// gated an absolute ns figure pinned on 2026-08-03, and the same PIN-ERA code
// reads 18-30 % slower on this machine today: the gate measured the machine.
// The case now gates FullPoly / this calibrator, measured interleaved in the
// same process, against the ratio the pin-era code reads.
//
// WHAT IT IS. A fixed DSP workload that uses NO repo DSP code, so no change to
// the plugin or KrateDSP can move it: only the machine (clock, thermal state,
// memory) and the toolchain can. Its profile follows the chain FullPoly times:
//   1. a per-voice bank of 64 magic-circle oscillators over a 512-sample block
//      (the HarmonicCloud partial bank's arithmetic shape),
//   2. a serial biquad cascade (the body / filter chains),
//   3. a 4 MB multi-tap delay network (the reverb's and atmosphere's memory
//      traffic, past L2),
//   4. radix-2 FFT passes (the spectral stages).
// kRepeat sizes one unit to roughly one FullPoly block on this machine.
//
// NEVER EDIT THIS FILE. Its cost IS the reference: an edit invalidates
// kFullPolyReferenceRatio in param_perf_test.cpp, which would then have to be
// re-measured on the pin-era code (provenance there).
// ==============================================================================
#pragma once

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace SeraphisTest::Perf {

class ChainCalibrator {
public:
    static constexpr std::size_t kBlock = 512;
    static constexpr std::size_t kVoices = 8;
    static constexpr std::size_t kPartials = 64;
    static constexpr std::size_t kBiquads = 24;
    static constexpr std::size_t kDelayFloats = std::size_t{1} << 20;  // 4 MB
    static constexpr std::size_t kTaps = 8;
    static constexpr std::size_t kFftSize = 1024;
    static constexpr int kFftPasses = 4;
    /// Tuned ONCE, 2026-12-01: 4 repeats read 0.92 ms against a 3.36 ms chain
    /// block on the reference machine, so 15 makes one unit about one block.
    static constexpr int kRepeat = 15;

    ChainCalibrator() : delay_(kDelayFloats, 0.0f), spectrum_(kFftSize), twiddle_(kFftSize / 2) {
        for (std::size_t v = 0; v < kVoices; ++v) {
            for (std::size_t p = 0; p < kPartials; ++p) {
                const double f = 55.0 * static_cast<double>(v + 1) * static_cast<double>(p + 1) / 48000.0;
                eps_[v][p] = static_cast<float>(2.0 * std::sin(3.141592653589793 * std::fmod(f, 0.45)));
                sinState_[v][p] = 0.0f;
                cosState_[v][p] = 1.0f;
                amp_[v][p] = 1.0f / static_cast<float>(p + 1);
            }
        }
        for (std::size_t s = 0; s < kBiquads; ++s) {
            const double w = 0.05 + 0.4 * static_cast<double>(s) / static_cast<double>(kBiquads);
            const double alpha = std::sin(w) / 1.4;
            const double a0 = 1.0 + alpha;
            biquad_[s] = {static_cast<float>(((1.0 - std::cos(w)) / 2.0) / a0),
                          static_cast<float>((1.0 - std::cos(w)) / a0),
                          static_cast<float>(((1.0 - std::cos(w)) / 2.0) / a0),
                          static_cast<float>((-2.0 * std::cos(w)) / a0), static_cast<float>((1.0 - alpha) / a0)};
            z_[s] = {0.0f, 0.0f};
        }
        for (std::size_t t = 0; t < kTaps; ++t) {
            tapOffset_[t] = (kDelayFloats / (kTaps + 1)) * (t + 1) + 37u * t;
        }
        for (std::size_t k = 0; k < kFftSize / 2; ++k) {
            const double a = -2.0 * 3.141592653589793 * static_cast<double>(k) / static_cast<double>(kFftSize);
            twiddle_[k] = {static_cast<float>(std::cos(a)), static_cast<float>(std::sin(a))};
        }
    }

    /// One calibration unit. Returns a value the caller must drain into a sink.
    float run() noexcept {
        float acc = 0.0f;
        for (int r = 0; r < kRepeat; ++r) {
            oscillators();
            biquads();
            delayNetwork();
            for (int pass = 0; pass < kFftPasses; ++pass) {
                fft(pass);
            }
            acc += out_[0] + out_[kBlock - 1] + spectrum_[1].real();
        }
        return acc;
    }

private:
    void oscillators() noexcept {
        out_.fill(0.0f);
        for (std::size_t v = 0; v < kVoices; ++v) {
            for (std::size_t n = 0; n < kBlock; ++n) {
                float sum = 0.0f;
                for (std::size_t p = 0; p < kPartials; ++p) {
                    const float s = sinState_[v][p] + eps_[v][p] * cosState_[v][p];
                    const float c = cosState_[v][p] - eps_[v][p] * s;
                    sinState_[v][p] = s;
                    cosState_[v][p] = c;
                    sum += amp_[v][p] * s;
                }
                out_[n] += sum;
            }
        }
    }

    void biquads() noexcept {
        for (std::size_t n = 0; n < kBlock; ++n) {
            float x = out_[n] * 0.01f;
            for (std::size_t s = 0; s < kBiquads; ++s) {
                const auto& b = biquad_[s];
                auto& z = z_[s];
                const float y = b[0] * x + z[0];
                z[0] = b[1] * x - b[3] * y + z[1];
                z[1] = b[2] * x - b[4] * y;
                x = y;
            }
            out_[n] = x;
        }
    }

    void delayNetwork() noexcept {
        for (std::size_t n = 0; n < kBlock; ++n) {
            float mix = 0.0f;
            for (std::size_t t = 0; t < kTaps; ++t) {
                mix += delay_[(writePos_ + tapOffset_[t]) & (kDelayFloats - 1)];
            }
            delay_[writePos_] = out_[n] + 0.3f * mix * (1.0f / static_cast<float>(kTaps));
            out_[n] += 0.2f * mix;
            writePos_ = (writePos_ + 1) & (kDelayFloats - 1);
        }
    }

    void fft(int pass) noexcept {
        const std::size_t base = (writePos_ + static_cast<std::size_t>(pass) * 4099u) & (kDelayFloats - 1);
        for (std::size_t i = 0; i < kFftSize; ++i) {
            spectrum_[i] = {delay_[(base + i) & (kDelayFloats - 1)], 0.0f};
        }
        // Bit reversal, then iterative radix-2 butterflies.
        for (std::size_t i = 1, j = 0; i < kFftSize; ++i) {
            std::size_t bit = kFftSize >> 1;
            for (; (j & bit) != 0; bit >>= 1) {
                j ^= bit;
            }
            j ^= bit;
            if (i < j) {
                std::swap(spectrum_[i], spectrum_[j]);
            }
        }
        for (std::size_t len = 2; len <= kFftSize; len <<= 1) {
            const std::size_t step = kFftSize / len;
            for (std::size_t i = 0; i < kFftSize; i += len) {
                for (std::size_t k = 0; k < len / 2; ++k) {
                    const std::complex<float> u = spectrum_[i + k];
                    const std::complex<float> v = spectrum_[i + k + len / 2] * twiddle_[k * step];
                    spectrum_[i + k] = u + v;
                    spectrum_[i + k + len / 2] = u - v;
                }
            }
        }
    }

    std::array<std::array<float, kPartials>, kVoices> eps_{};
    std::array<std::array<float, kPartials>, kVoices> sinState_{};
    std::array<std::array<float, kPartials>, kVoices> cosState_{};
    std::array<std::array<float, kPartials>, kVoices> amp_{};
    std::array<std::array<float, 5>, kBiquads> biquad_{};
    std::array<std::array<float, 2>, kBiquads> z_{};
    std::array<std::size_t, kTaps> tapOffset_{};
    std::array<float, kBlock> out_{};
    std::vector<float> delay_;
    std::vector<std::complex<float>> spectrum_;
    std::vector<std::complex<float>> twiddle_;
    std::size_t writePos_ = 0;
};

}  // namespace SeraphisTest::Perf
