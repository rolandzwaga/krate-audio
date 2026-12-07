// ==============================================================================
// EvolutionEngine -- Autonomous Timbral Drift
// ==============================================================================
// Plugin-local DSP class for Innexus M6 Phase 19.
// Location: plugins/innexus/src/dsp/evolution_engine.h
//
// Spec: specs/120-creative-extensions/spec.md
// Covers: FR-014 to FR-023
// ==============================================================================

#pragma once

#include <krate/dsp/processors/harmonic_frame_utils.h>
#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/core/random.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Innexus {

/// Evolution traversal modes (FR-017).
enum class EvolutionMode : std::uint8_t {
    Cycle = 0,      ///< Wrap: 1->2->3->4->1->2->...
    PingPong = 1,   ///< Bounce: 1->2->3->4->3->2->1->...
    RandomWalk = 2  ///< Random drift within depth range
};

/// @brief Autonomous timbral drift engine using memory slot waypoints (FR-014).
///
/// Drives a morph position through a sequence of occupied memory slots,
/// producing interpolated HarmonicFrame + ResidualFrame output per sample.
/// The phase is global (not per-note, FR-020) and free-running.
///
/// @par Thread Safety: Single-threaded (audio thread only).
/// @par Real-Time Safety: All methods noexcept, no allocations.
class EvolutionEngine {
public:
    EvolutionEngine() noexcept = default;

    /// @brief Initialize for processing.
    /// @param sampleRate Sample rate in Hz
    /// @note NOT real-time safe (called from setupProcessing)
    void prepare(double sampleRate) noexcept
    {
        inverseSampleRate_ = 1.0 / sampleRate;
        // BR-067: the RandomWalk is a diffusion, its step scales with sqrt(dt).
        // Exactly 1 at the 44.1 kHz voicing reference by a branch (fast-math).
        walkStepScale_ = (sampleRate == Krate::DSP::kVoicingReferenceRateHz)
                             ? 1.0
                             : std::sqrt(sampleRate / Krate::DSP::kVoicingReferenceRateHz);
    }

    /// @brief Reset phase and direction to initial state.
    void reset() noexcept
    {
        phase_ = 0.0;
        direction_ = 1;
    }

    /// @brief Update the waypoint list from current memory slots (FR-018).
    ///
    /// Scans the 8 memory slots, collects indices of occupied ones.
    /// Must be called when slots change (capture, recall, state load).
    ///
    /// @param slots Array of 8 MemorySlot references
    void updateWaypoints(const std::array<Krate::DSP::MemorySlot, 8>& slots) noexcept
    {
        numWaypoints_ = 0;
        for (int i = 0; i < 8; ++i)
        {
            if (slots[static_cast<size_t>(i)].occupied)
            {
                waypointIndices_[static_cast<size_t>(numWaypoints_)] = i;
                ++numWaypoints_;
            }
        }
    }

    /// @brief Set evolution mode (FR-017).
    void setMode(EvolutionMode mode) noexcept
    {
        mode_ = mode;
    }

    /// @brief Set evolution speed in Hz (FR-015).
    /// @param speedHz [0.01, 10.0]
    void setSpeed(float speedHz) noexcept
    {
        speed_ = speedHz;
    }

    /// @brief Set evolution depth (FR-016).
    /// @param depth [0.0, 1.0]
    void setDepth(float depth) noexcept
    {
        depth_ = depth;
    }

    /// @brief Set manual morph offset for coexistence with manual control (FR-021).
    /// @param offset Bipolar offset from manual morph position centered at 0.5
    void setManualOffset(float offset) noexcept
    {
        manualOffset_ = offset;
    }

    /// @brief Advance the evolution phase by one sample.
    ///
    /// Updates internal phase according to current mode, speed, and depth.
    /// Call once per sample from the audio thread.
    ///
    /// @note Real-time safe
    void advance() noexcept
    {
        if (numWaypoints_ < 2)
            return;

        // QS-12: double accumulator. Evolution speed reaches very low values,
        // where a float increment is only a couple of ULP of a phase near 1.0
        // and rounds away with a systematic bias.
        const double phaseIncrement = static_cast<double>(speed_) * inverseSampleRate_;

        switch (mode_)
        {
        case EvolutionMode::Cycle:
            phase_ += phaseIncrement;
            if (phase_ >= 1.0)
                phase_ -= 1.0;
            break;

        case EvolutionMode::PingPong:
            phase_ += static_cast<double>(direction_) * phaseIncrement;
            if (phase_ >= 1.0)
            {
                phase_ = 2.0 - phase_; // Reflect
                direction_ = -1;
            }
            else if (phase_ <= 0.0)
            {
                phase_ = -phase_; // Reflect
                direction_ = 1;
            }
            break;

        case EvolutionMode::RandomWalk:
        {
            // Random bipolar step scaled by speed and 0.1 factor
            // (data-model.md: limits max per-sample step), times
            // sqrt(fs / 44100) so the spread in time matches 44.1 kHz (BR-067)
            double step = static_cast<double>(rng_.nextFloat()) * phaseIncrement * 0.1
                        * walkStepScale_;
            phase_ += step;
            phase_ = std::clamp(phase_, 0.0, 1.0 - 1e-7);
            break;
        }
        }
    }

    /// @brief Get the current interpolated frame from evolution waypoints (FR-019).
    ///
    /// Maps the current position to a pair of adjacent waypoints and
    /// interpolates using lerpHarmonicFrame(). Returns false if < 2 waypoints.
    ///
    /// @param slots The memory slot array (for snapshot data access)
    /// @param[out] frame Interpolated harmonic frame
    /// @param[out] residual Interpolated residual frame
    /// @param[out] adsrOut Optional: if non-null, receives interpolated ADSR values
    ///   using geometric mean for time params (A/D/R) and linear for others (FR-017)
    /// @return true if valid output produced, false if insufficient waypoints
    [[nodiscard]] bool getInterpolatedFrame(
        const std::array<Krate::DSP::MemorySlot, 8>& slots,
        Krate::DSP::HarmonicFrame& frame,
        Krate::DSP::ResidualFrame& residual,
        Krate::DSP::MemorySlot* adsrOut = nullptr) const noexcept
    {
        if (numWaypoints_ < 2)
            return false;

        // Apply manual offset and depth, clamp to [0, 1] (FR-021)
        float effectivePos = std::clamp(
            static_cast<float>(phase_) * depth_ + manualOffset_, 0.0f, 1.0f);

        // Map position to waypoint pair
        const float scaledPos = effectivePos * static_cast<float>(numWaypoints_ - 1);
        const int idxA = std::clamp(
            static_cast<int>(scaledPos),
            0, numWaypoints_ - 2);
        const int idxB = idxA + 1;
        const float localT = scaledPos - static_cast<float>(idxA);

        // Reconstruct frames from snapshots
        const int slotA = waypointIndices_[static_cast<size_t>(idxA)];
        const int slotB = waypointIndices_[static_cast<size_t>(idxB)];

        Krate::DSP::HarmonicFrame frameA{};
        Krate::DSP::ResidualFrame residualA{};
        Krate::DSP::recallSnapshotToFrame(
            slots[static_cast<size_t>(slotA)].snapshot, frameA, residualA);

        Krate::DSP::HarmonicFrame frameB{};
        Krate::DSP::ResidualFrame residualB{};
        Krate::DSP::recallSnapshotToFrame(
            slots[static_cast<size_t>(slotB)].snapshot, frameB, residualB);

        // Interpolate (FR-019)
        frame = Krate::DSP::lerpHarmonicFrame(frameA, frameB, localT);
        residual = Krate::DSP::lerpResidualFrame(residualA, residualB, localT);

        // Spec 124 FR-017: ADSR interpolation for evolution engine
        if (adsrOut)
        {
            const auto& msA = slots[static_cast<size_t>(slotA)];
            const auto& msB = slots[static_cast<size_t>(slotB)];
            interpolateSlotADSR(msA, msB, localT, *adsrOut);
        }

        return true;
    }

    /// @brief Get current evolution position [0.0, 1.0].
    [[nodiscard]] float getPosition() const noexcept
    {
        return std::clamp(
            static_cast<float>(phase_) * depth_ + manualOffset_, 0.0f, 1.0f);
    }

    /// @brief Get number of active waypoints.
    [[nodiscard]] int getNumWaypoints() const noexcept
    {
        return numWaypoints_;
    }

    /// @brief Interpolate ADSR fields between two MemorySlots (FR-016, FR-017).
    ///
    /// Uses geometric mean for time parameters (Attack, Decay, Release)
    /// and linear interpolation for all others (Sustain, Amount, TimeScale, curves).
    /// Geometric mean: exp((1-t)*log(a) + t*log(b))
    /// Linear: a*(1-t) + b*t
    static void interpolateSlotADSR(
        const Krate::DSP::MemorySlot& a,
        const Krate::DSP::MemorySlot& b,
        float t,
        Krate::DSP::MemorySlot& out) noexcept
    {
        const float oneMinusT = 1.0f - t;

        // Geometric mean for time parameters (Attack, Decay, Release)
        // Guard against zero/negative times by clamping to 1ms minimum
        auto geomInterp = [oneMinusT, t](float va, float vb) {
            float safeA = std::max(va, 1.0f);
            float safeB = std::max(vb, 1.0f);
            return std::exp(oneMinusT * std::log(safeA) + t * std::log(safeB));
        };

        out.adsrAttackMs = geomInterp(a.adsrAttackMs, b.adsrAttackMs);
        out.adsrDecayMs = geomInterp(a.adsrDecayMs, b.adsrDecayMs);
        out.adsrReleaseMs = geomInterp(a.adsrReleaseMs, b.adsrReleaseMs);

        // Linear interpolation for Sustain, Amount, TimeScale, curves
        out.adsrSustainLevel = oneMinusT * a.adsrSustainLevel + t * b.adsrSustainLevel;
        out.adsrAmount = oneMinusT * a.adsrAmount + t * b.adsrAmount;
        out.adsrTimeScale = oneMinusT * a.adsrTimeScale + t * b.adsrTimeScale;
        out.adsrAttackCurve = oneMinusT * a.adsrAttackCurve + t * b.adsrAttackCurve;
        out.adsrDecayCurve = oneMinusT * a.adsrDecayCurve + t * b.adsrDecayCurve;
        out.adsrReleaseCurve = oneMinusT * a.adsrReleaseCurve + t * b.adsrReleaseCurve;
    }

private:
    double phase_ = 0.0;   ///< double: see advance() (QS-12)
    int direction_ = 1;  // +1 or -1 for PingPong
    EvolutionMode mode_ = EvolutionMode::Cycle;
    float speed_ = 0.1f;
    float depth_ = 0.5f;
    float manualOffset_ = 0.0f;
    double inverseSampleRate_ = 1.0 / 44100.0;
    double walkStepScale_ = 1.0; ///< sqrt(fs / 44100), see prepare() (BR-067)

    int numWaypoints_ = 0;
    std::array<int, 8> waypointIndices_{};

    Krate::DSP::Xorshift32 rng_{42};
};

} // namespace Innexus
