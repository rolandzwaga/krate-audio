// ==============================================================================
// Layer 1: DSP Primitive - DelayLine
// ==============================================================================
// Real-time safe circular buffer delay line with fractional interpolation.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in read/write)
// - Principle III: Modern C++ (RAII, value semantics, C++20)
// - Principle IX: Layer 1 (depends only on Layer 0 / standard library)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <array>
#include <cstddef>
#include <vector>
#include <cmath>
#include <algorithm>


namespace Krate::DSP {

/// @brief Compute next power of 2 greater than or equal to n.
/// @param n Input value
/// @return Next power of 2, or n if already power of 2
constexpr size_t nextPowerOf2(size_t n) noexcept {
    if (n == 0) return 1;
    --n;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n |= n >> 32;
    return n + 1;
}

/// @brief Real-time safe circular buffer delay line with fractional interpolation.
///
/// Provides integer, linear, and allpass interpolation modes for different use cases:
/// - read(): Integer delay, fastest, for fixed sample-aligned delays
/// - readLinear(): Fractional delay with linear interpolation, for modulated delays
/// - readAllpass(): Fractional delay with allpass interpolation, for feedback loops
///
/// @note All read/write methods are noexcept and allocation-free for real-time safety.
/// @note Memory is allocated only in prepare(), which must be called before setActive().
///
/// @example Basic usage:
/// @code
/// DelayLine delay;
/// delay.prepare(44100.0, 1.0f);  // 1 second max delay
///
/// // In audio callback:
/// delay.write(inputSample);
/// float output = delay.read(22050);  // 0.5 second delay
/// @endcode
class DelayLine {
public:
    /// @brief Default constructor. Creates an uninitialized delay line.
    /// @note prepare() must be called before use.
    DelayLine() noexcept = default;

    /// @brief Destructor.
    ~DelayLine() = default;

    // Non-copyable, movable
    DelayLine(const DelayLine&) = delete;
    DelayLine& operator=(const DelayLine&) = delete;
    DelayLine(DelayLine&&) noexcept = default;
    DelayLine& operator=(DelayLine&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods (call before audio processing)
    // =========================================================================

    /// @brief Prepare the delay line for processing.
    ///
    /// Allocates the internal buffer based on sample rate and maximum delay time.
    /// Buffer is automatically sized to the next power of 2 for efficient wraparound.
    ///
    /// @param sampleRate The sample rate in Hz (e.g., 44100.0, 48000.0, 96000.0)
    /// @param maxDelaySeconds Maximum delay time in seconds (up to 10 seconds at 192kHz)
    ///
    /// @note This method allocates memory and must be called before setActive(true).
    /// @note Calling prepare() again reconfigures the delay line and clears the buffer.
    void prepare(double sampleRate, float maxDelaySeconds) noexcept;

    /// @brief Clear the buffer to silence without reallocating.
    ///
    /// Use this when starting playback to prevent artifacts from previous audio.
    /// Faster than prepare() when buffer size doesn't need to change.
    void reset() noexcept;

    /// @brief Start a reset() whose buffer clear is spread over several calls.
    ///
    /// reset() zeroes the whole buffer at once, which costs O(buffer size): a
    /// 5 s line at 192 kHz is 4 MB, too much for one real-time callback. This
    /// resets the write head and the allpass state now and leaves the buffer to
    /// continueIncrementalReset(). Neither write nor read the line until that
    /// has returned true; the line is then exactly as reset() leaves it.
    void startIncrementalReset() noexcept;

    /// @brief Zero up to @p budget more samples of a started incremental reset.
    ///
    /// @param budget Samples this call may clear; what it clears is deducted.
    /// @return true once the whole buffer is clear (at once if no reset is
    ///         running), false while samples remain.
    bool continueIncrementalReset(std::size_t& budget) noexcept;

    // =========================================================================
    // Processing Methods (real-time safe)
    // =========================================================================

    /// @brief Write a sample to the delay line.
    ///
    /// @param sample The input sample to write.
    ///
    /// @note Call this once per sample, before any read operations.
    /// @note O(1) time complexity, no allocations.
    void write(float sample) noexcept;

    /// @brief Read a sample at an integer delay (no interpolation).
    ///
    /// @param delaySamples Number of samples to delay (0 = current sample).
    /// @return The delayed sample value.
    ///
    /// @note Delay is clamped to [0, maxDelaySamples].
    /// @note Fastest read method; use when delay time doesn't change.
    /// @note O(1) time complexity.
    [[nodiscard]] float read(size_t delaySamples) const noexcept;

    /// @brief Read a sample at a fractional delay with linear interpolation.
    ///
    /// @param delaySamples Number of samples to delay (fractional allowed).
    /// @return The interpolated sample value.
    ///
    /// @note Delay is clamped to [0, maxDelaySamples].
    /// @note Use for LFO-modulated delays (chorus, flanger, vibrato).
    /// @note O(1) time complexity.
    [[nodiscard]] float readLinear(float delaySamples) const noexcept;

    /// @brief Read a sample at a fractional delay with cubic Hermite interpolation.
    ///
    /// @param delaySamples Number of samples to delay (fractional allowed).
    /// @return The interpolated sample value.
    ///
    /// @note Delay is clamped to [1, maxDelaySamples - 1] (needs neighbors).
    /// @note Use for chorus and pitch-modulated delays requiring smooth interpolation.
    /// @note O(1) time complexity.
    [[nodiscard]] float readCubic(float delaySamples) const noexcept;

    /// @brief Read a sample at a fractional delay with allpass interpolation.
    ///
    /// First-order allpass (Thiran): unity gain at every frequency, and a delay
    /// of exactly @p delaySamples at DC (phase delay within a few thousandths
    /// of a sample up to ~1 kHz at 44.1 kHz). See makeAllpassTap.
    ///
    /// @param delaySamples Number of samples to delay (fractional allowed).
    /// @return The interpolated sample value.
    ///
    /// @note Delay is clamped to [0, maxDelaySamples]; below 0.5 it reads the
    ///       newest sample (delay 0), see makeAllpassTap.
    /// @note Use ONLY for fixed delays in feedback loops.
    /// @note Do NOT use for modulated delays (causes artifacts).
    /// @note O(1) time complexity.
    /// @warning Updates internal state; call order matters in feedback networks.
    [[nodiscard]] float readAllpass(float delaySamples) noexcept;

    /// @brief Precomputed tap for `readAllpass` at a FIXED fractional delay.
    ///
    /// `readAllpass(float)` re-derives a clamp, a `std::floor`, a subtraction
    /// and a float DIVISION on every sample. In a diffusion cascade or a
    /// static feedback loop the delay does not move from sample to sample, so
    /// all four are loop-invariant. The two indices are RELATIVE offsets from
    /// the write head (`read()` computes `(writeIndex_ - 1 - offset) & mask_`),
    /// so a tap stays valid for the life of the delay setting, across any
    /// number of `write()` calls.
    struct AllpassTap {
        std::size_t index0 = 0;  ///< the younger sample of the pair, floor(delay) or floor(delay) - 1
        std::size_t index1 = 0;  ///< index0 + 1, clamped to the maximum delay (0 below a delay of 0.5)
        float coeff = 1.0f;      ///< (1 - D) / (1 + D), D = delay - index0 in [0.5, 1.5) (0 below 0.5)
    };

    /// @brief Precomputed tap for `readLinear` at a FIXED fractional delay.
    /// @see AllpassTap - same motivation, same relative-offset guarantee.
    struct LinearTap {
        std::size_t index0 = 0;
        std::size_t index1 = 0;
        float frac = 0.0f;
    };

    /// @brief Build a `LinearTap` for `delaySamples`.
    /// @note Bit-for-bit the same clamp/floor/frac arithmetic
    ///       `readLinear(float)` performs inline.
    [[nodiscard]] LinearTap makeLinearTap(float delaySamples) const noexcept;

    /// @brief Linear-interpolated read through a precomputed tap.
    [[nodiscard]] float readLinear(const LinearTap& tap) const noexcept;

    /// @brief Build an `AllpassTap` for `delaySamples`.
    /// @note Bit-for-bit the same clamp/floor/frac/coefficient arithmetic
    ///       `readAllpass(float)` performs inline, so
    ///       `readAllpass(makeAllpassTap(d))` and `readAllpass(d)` return
    ///       identical values for identical state.
    [[nodiscard]] AllpassTap makeAllpassTap(float delaySamples) const noexcept;

    /// @brief Allpass-interpolated read through a precomputed tap.
    /// @note Advances `allpassState_` exactly as `readAllpass(float)` does.
    [[nodiscard]] float readAllpass(const AllpassTap& tap) noexcept;

    /// @brief Fused read-then-write loop at a FIXED allpass tap.
    ///
    /// For each of `numSamples` steps this performs exactly one
    /// `readAllpass(tap)` followed by exactly one `write()`, with `fn(i, y)`
    /// choosing what is written from the sample index and the interpolated
    /// read. That is the read-before-write shape every allpass and comb
    /// structure in this library uses, and expressing it as one call is what
    /// lets `buffer_`, `mask_`, `writeIndex_` and `allpassState_` live in
    /// registers for the whole block instead of being re-loaded through
    /// `this` on every sample.
    ///
    /// Bit-identical to the equivalent `readAllpass(tap)` / `write()` pair
    /// repeated `numSamples` times: same reads, same arithmetic, same order.
    ///
    /// @param tap Precomputed tap; must come from `makeAllpassTap`.
    /// @param numSamples Iteration count.
    /// @param fn Callable `float(size_t index, float interpolatedRead)`
    ///           returning the value to write.
    template <typename Fn>
    void processFixedTap(const AllpassTap& tap, std::size_t numSamples, Fn&& fn) noexcept {  // NOLINT(cppcoreguidelines-missing-std-forward): fn runs once per sample
        float* const buf = buffer_.data();
        const std::size_t m = mask_;
        std::size_t w = writeIndex_;
        float state = allpassState_;

        for (std::size_t i = 0; i < numSamples; ++i) {
            const float x0 = buf[(w - 1 - tap.index0) & m];
            const float x1 = buf[(w - 1 - tap.index1) & m];
            const float y = x1 + (tap.coeff * (x0 - state));
            state = y;

            buf[w] = fn(i, y);
            w = (w + 1) & m;
        }

        allpassState_ = state;
        writeIndex_ = w;
    }

    // =========================================================================
    // Query Methods
    // =========================================================================

    /// @brief Get the maximum delay in samples.
    /// @return Maximum delay samples, or 0 if not prepared.
    [[nodiscard]] size_t maxDelaySamples() const noexcept;

    /// @brief Get the current sample rate.
    /// @return Sample rate in Hz, or 0 if not prepared.
    [[nodiscard]] double sampleRate() const noexcept;

    /// @brief Peek at a sample that will be overwritten after N write() calls.
    ///
    /// This is useful for reading existing delay content before overwriting it,
    /// e.g., for additive excitation in physical modeling synthesis.
    ///
    /// @param offset Number of write() calls until this position is overwritten.
    ///               offset=0 returns the sample at current writeIndex_.
    /// @return The sample value at that position.
    ///
    /// @note O(1) time complexity, no allocations.
    /// @note FR-033: Enables reading existing content for additive excitation.
    [[nodiscard]] float peekNext(size_t offset) const noexcept;

    /// @brief Add to a sample already written, @p delaySamples back from the
    /// newest one (0 = the sample just written; the same indexing as read()).
    ///
    /// Lets a feedback loop write its input first and add the feedback once a
    /// block-based processor has produced it, as long as nothing has read that
    /// position yet.
    ///
    /// @note O(1) time complexity, no allocations.
    void addToRecent(size_t delaySamples, float value) noexcept;

    /// @brief The N samples at delays @p firstDelay .. @p firstDelay + N - 1,
    /// oldest first: out[k] == read(firstDelay + N - 1 - k).
    ///
    /// For a block-based FIR over the line (a windowed-sinc read): one index
    /// computation for the run, and a plain contiguous copy unless the run
    /// wraps the circular buffer.
    ///
    /// @pre firstDelay + N - 1 <= maxDelaySamples() (not clamped, unlike read()).
    /// @note O(N) time complexity, no allocations.
    template <std::size_t N>
    void readRun(size_t firstDelay, std::array<float, N>& out) const noexcept {
        const float* const buf = buffer_.data();
        const size_t start = (writeIndex_ - firstDelay - N) & mask_;
        if (start + N <= mask_ + 1) {
            for (size_t k = 0; k < N; ++k)
                out[k] = buf[start + k];
        } else {
            for (size_t k = 0; k < N; ++k)
                out[k] = buf[(start + k) & mask_];
        }
    }

    /// @brief Bytes of heap this delay line holds, i.e. its circular buffer.
    ///
    /// `capacity()`, not `size()`: the buffer IS the whole allocation, and a
    /// consumer summing these figures is accounting for the heap it holds, not
    /// for the part of it currently addressed. Zero before prepare().
    [[nodiscard]] size_t getAllocatedBytes() const noexcept {
        return buffer_.capacity() * sizeof(float);
    }

private:
    std::vector<float> buffer_;      ///< Circular buffer (power-of-2 size)
    size_t mask_ = 0;                ///< Bitmask for wraparound (bufferSize - 1)
    size_t writeIndex_ = 0;          ///< Current write position
    float allpassState_ = 0.0f;      ///< Previous output for allpass interpolation
    double sampleRate_ = 0.0;        ///< Current sample rate
    size_t maxDelaySamples_ = 0;     ///< Maximum delay (user-requested, not buffer size)
    size_t clearCursor_ = 0;         ///< Next sample an incremental reset clears; buffer size = none running
};

// =============================================================================
// Inline Implementation (Skeleton - to be completed)
// =============================================================================

inline void DelayLine::prepare(double sampleRate, float maxDelaySeconds) noexcept {
    sampleRate_ = sampleRate;
    maxDelaySamples_ = static_cast<size_t>(sampleRate * static_cast<double>(maxDelaySeconds));

    // Buffer size must be power of 2 for efficient bitwise wrap
    // Add 1 to ensure we can always read at maxDelaySamples
    const size_t bufferSize = nextPowerOf2(maxDelaySamples_ + 1);

    buffer_.resize(bufferSize);
    mask_ = bufferSize - 1;

    reset();
}

inline void DelayLine::reset() noexcept {
    std::fill(buffer_.begin(), buffer_.end(), 0.0f);
    writeIndex_ = 0;
    allpassState_ = 0.0f;
    clearCursor_ = buffer_.size();
}

inline void DelayLine::startIncrementalReset() noexcept {
    writeIndex_ = 0;
    allpassState_ = 0.0f;
    clearCursor_ = 0;
}

inline bool DelayLine::continueIncrementalReset(std::size_t& budget) noexcept {
    const std::size_t size = buffer_.size();
    if (clearCursor_ >= size) {
        clearCursor_ = size;
        return true;
    }
    const std::size_t remaining = size - clearCursor_;
    if (budget >= remaining) {
        // Fill to end(), never a budget-derived length: callers pass SIZE_MAX for a
        // full clear, and GCC 13 -O3 carried that into the length as a 2^64-byte
        // memset (-Wstringop-overflow, Linux CI, 2026-11-23).
        std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(clearCursor_), buffer_.end(), 0.0f);
        budget -= remaining;
        clearCursor_ = size;
        return true;
    }
    std::fill_n(buffer_.data() + clearCursor_, budget, 0.0f);
    clearCursor_ += budget;
    budget = 0;
    return false;
}

inline void DelayLine::write(float sample) noexcept {
    buffer_[writeIndex_] = sample;
    writeIndex_ = (writeIndex_ + 1) & mask_;
}

inline float DelayLine::read(size_t delaySamples) const noexcept {
    // Clamp delay to valid range [0, maxDelaySamples_]
    const size_t clampedDelay = std::min(delaySamples, maxDelaySamples_);

    // Read from position: (writeIndex_ - 1 - clampedDelay) & mask_
    // writeIndex_ points to next write position, so most recent sample is at writeIndex_ - 1
    const size_t readIndex = (writeIndex_ - 1 - clampedDelay) & mask_;
    return buffer_[readIndex];
}

inline float DelayLine::readLinear(float delaySamples) const noexcept {
    // Clamp delay to valid range [0, maxDelaySamples_]
    const float clampedDelay = std::clamp(delaySamples, 0.0f, static_cast<float>(maxDelaySamples_));

    // Split into integer and fractional parts
    const float intPart = std::floor(clampedDelay);
    const float frac = clampedDelay - intPart;

    // Read two adjacent samples
    const size_t index0 = static_cast<size_t>(intPart);
    const size_t index1 = std::min(index0 + 1, maxDelaySamples_);

    const float y0 = read(index0);
    const float y1 = read(index1);

    // Linear interpolation: y = y0 + frac * (y1 - y0)
    return y0 + frac * (y1 - y0);
}

inline float DelayLine::readCubic(float delaySamples) const noexcept {
    // Clamp delay to [1, maxDelaySamples_ - 1] to ensure neighbors exist
    const float clampedDelay = std::clamp(delaySamples, 1.0f,
        static_cast<float>(maxDelaySamples_ > 1 ? maxDelaySamples_ - 1 : 1));

    // Split into integer and fractional parts
    const float intPart = std::floor(clampedDelay);
    const float frac = clampedDelay - intPart;

    const size_t idx = static_cast<size_t>(intPart);

    // Read 4 adjacent samples: ym1, y0, y1, y2
    const float ym1 = read(idx - 1);
    const float y0  = read(idx);
    const float y1  = read(idx + 1);
    const float y2  = read(idx + 2);

    // Catmull-Rom spline coefficients (tension = 0.5)
    const float c0 = y0;
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);

    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

inline float DelayLine::readAllpass(float delaySamples) noexcept {
    // The tap arithmetic and the read of the two other allpass paths, so all
    // three are bit-identical by construction.
    return readAllpass(makeAllpassTap(delaySamples));
}

inline DelayLine::LinearTap DelayLine::makeLinearTap(float delaySamples) const noexcept {
    // Identical arithmetic to readLinear(float) - see that function.
    const float clampedDelay = std::clamp(delaySamples, 0.0f, static_cast<float>(maxDelaySamples_));

    const float intPart = std::floor(clampedDelay);

    LinearTap tap;
    tap.frac = clampedDelay - intPart;
    tap.index0 = static_cast<size_t>(intPart);
    tap.index1 = std::min(tap.index0 + 1, maxDelaySamples_);
    return tap;
}

inline float DelayLine::readLinear(const LinearTap& tap) const noexcept {
    const float y0 = read(tap.index0);
    const float y1 = read(tap.index1);
    return y0 + tap.frac * (y1 - y0);
}

inline DelayLine::AllpassTap DelayLine::makeAllpassTap(float delaySamples) const noexcept {
    // First-order allpass (Thiran) fractional delay, Jaffe & Smith 1983,
    // Laakso, Valimaki, Karjalainen & Laine 1996:
    //   y[n] = a x[n-k] + x[n-k-1] - a y[n-1],   a = (1 - D) / (1 + D),
    //   H(z) = z^-k (a + z^-1) / (1 + a z^-1):   delay k + D at DC.
    // D is kept in [0.5, 1.5): a fraction below 0.5 reads the pair one sample
    // younger (k = floor(d) - 1, D = frac + 1). Then |a| <= 1/3 and the pole -a
    // stays far inside the unit circle; with D = frac in [0, 1) it reaches
    // z = -1 as frac -> 0, and a change of delay leaves a Nyquist ring that
    // barely decays. Below 0.5 there is no younger pair, so such a delay reads
    // the newest sample (delay 0, a = 0) as the integer read always did.
    const float clampedDelay = std::clamp(delaySamples, 0.0f, static_cast<float>(maxDelaySamples_));

    const float intPart = std::floor(clampedDelay);
    const float frac = clampedDelay - intPart;
    const auto k = static_cast<size_t>(intPart);

    AllpassTap tap;
    if (frac >= 0.5f) {
        tap.index0 = k;
        tap.index1 = std::min(k + 1, maxDelaySamples_);
        tap.coeff = (1.0f - frac) / (1.0f + frac);
    } else if (k >= 1) {
        // D = frac + 1: (1 - D) / (1 + D) = -frac / (2 + frac), written without
        // the cancellation so frac keeps all its bits (and a = 0 exactly at 0).
        tap.index0 = k - 1;
        tap.index1 = k;
        tap.coeff = -frac / (2.0f + frac);
    } else {
        tap.index0 = 0;
        tap.index1 = 0;
        tap.coeff = 0.0f;
    }
    return tap;
}

inline float DelayLine::readAllpass(const AllpassTap& tap) noexcept {
    const float x0 = read(tap.index0);
    const float x1 = read(tap.index1);

    // y = a x0 + x1 - a y[n-1], one multiply.
    const float y = x1 + tap.coeff * (x0 - allpassState_);
    allpassState_ = y;
    return y;
}

inline size_t DelayLine::maxDelaySamples() const noexcept {
    return maxDelaySamples_;
}

inline double DelayLine::sampleRate() const noexcept {
    return sampleRate_;
}

inline float DelayLine::peekNext(size_t offset) const noexcept {
    // Read from position that will be overwritten after 'offset' write() calls
    const size_t readIndex = (writeIndex_ + offset) & mask_;
    return buffer_[readIndex];
}

inline void DelayLine::addToRecent(size_t delaySamples, float value) noexcept {
    buffer_[(writeIndex_ - 1 - delaySamples) & mask_] += value;
}

} // namespace Krate::DSP

