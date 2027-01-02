// ==============================================================================
// Layer 2: DSP Processor - Grain Scheduler
// ==============================================================================
// Controls grain triggering timing with synchronous and asynchronous modes.
// Part of Granular Delay feature (spec 034)
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20)
// - Principle IX: Layer 2 (depends on Layer 0-1)
// ==============================================================================
#pragma once

#include <krate/dsp/core/random.h>

#include <algorithm>
#include <cstdint>

namespace Krate::DSP {

/// Scheduling mode for grain triggering
enum class SchedulingMode : uint8_t {
    Asynchronous,  ///< Stochastic timing based on density (default)
    Synchronous    ///< Regular intervals for pitched output
};

/// Controls when grains are triggered based on density settings.
/// Supports both synchronous (regular) and asynchronous (stochastic) modes.
class GrainScheduler {
public:
    /// Prepare scheduler for processing
    /// @param sampleRate Current sample rate
    void prepare(double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        reset();
    }

    /// Reset scheduler state. The jitter stream restarts at the configured seed
    /// (seed(), else kDefaultSeed), so a reset scheduler triggers as a fresh one.
    void reset() noexcept {
        samplesUntilNextGrain_ = 0.0f;
        calculateInteronset();
        rng_ = Xorshift32(seed_);
    }

    /// Set grain density (grains per second). It acts at once: what is left of the running wait is scaled with the
    /// interval, so the next grain keeps its place in it (RUI-F213). The same density again changes nothing.
    /// @param grainsPerSecond Trigger rate (1-100 typical range)
    void setDensity(float grainsPerSecond) noexcept {
        const float density = std::max(0.1f, grainsPerSecond);
        if (density == density_) return;
        density_ = density;
        const float previousInterval = interonsetSamples_;
        calculateInteronset();
        samplesUntilNextGrain_ *= interonsetSamples_ / previousInterval;
    }

    /// Get current density
    [[nodiscard]] float getDensity() const noexcept { return density_; }

    /// Set scheduling mode
    /// @param mode Synchronous or Asynchronous
    void setMode(SchedulingMode mode) noexcept { mode_ = mode; }

    /// Get current scheduling mode
    [[nodiscard]] SchedulingMode getMode() const noexcept { return mode_; }

    /// Set jitter amount (0-1)
    /// Controls timing randomness: 0 = regular intervals, 1 = maximum randomness (±50%)
    /// @param amount Jitter amount (0.0 to 1.0)
    void setJitter(float amount) noexcept {
        jitter_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// Get current jitter amount
    [[nodiscard]] float getJitter() const noexcept { return jitter_; }

    /// Process one sample
    /// @return true if a new grain should be triggered this sample
    [[nodiscard]] bool process() noexcept {
        samplesUntilNextGrain_ -= 1.0f;

        // The next interval is added to what is left of this one, so the
        // fractional remainder carries and the density is exact at every rate;
        // '<' keeps an integer interval at exactly that many samples.
        if (samplesUntilNextGrain_ < 0.0f) {
            // Time for a new grain
            if (mode_ == SchedulingMode::Asynchronous && jitter_ > 0.0f) {
                // Add user-controllable jitter for stochastic timing
                // jitter_ = 0: no variation (like sync mode)
                // jitter_ = 1: ±50% variation (maximum randomness)
                const float randomOffset = rng_.nextFloat();  // -1 to +1
                const float jitterRange = jitter_ * 0.5f;     // Max ±50%
                samplesUntilNextGrain_ += interonsetSamples_ * (1.0f + randomOffset * jitterRange);
            } else {
                // Regular intervals (sync mode or jitter = 0)
                samplesUntilNextGrain_ += interonsetSamples_;
            }
            return true;
        }

        return false;
    }

    /// Seed RNG for reproducible behavior (useful for testing); reset() restarts
    /// the stream at this seed.
    /// @param seedValue Seed for random number generator
    void seed(uint32_t seedValue) noexcept {
        seed_ = seedValue;
        rng_ = Xorshift32(seedValue);
    }

    /// Seed of a scheduler that seed() was never called on
    static constexpr std::uint32_t kDefaultSeed = 12345;

private:
    void calculateInteronset() noexcept {
        // Interonset interval = samples per grain = sampleRate / density
        interonsetSamples_ = static_cast<float>(sampleRate_) / density_;
    }

    float samplesUntilNextGrain_ = 0.0f;
    float interonsetSamples_ = 4410.0f;  // Default ~10 grains/sec at 44.1kHz
    float density_ = 10.0f;              // grains per second
    float jitter_ = 0.5f;                // Default jitter amount (0-1), 0.5 = ±25%
    SchedulingMode mode_ = SchedulingMode::Asynchronous;
    std::uint32_t seed_ = kDefaultSeed;
    Xorshift32 rng_{kDefaultSeed};
    double sampleRate_ = 44100.0;
};

}  // namespace Krate::DSP
