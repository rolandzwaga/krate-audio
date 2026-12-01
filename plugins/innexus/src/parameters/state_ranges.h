#pragma once

// ==============================================================================
// Innexus parameter ranges: normalized <-> plain, one copy
// ==============================================================================
// The processor maps these stored normalized values to their units (toPlain);
// the factory preset generator turns authored units into the normalized values
// the state stores (toNorm), so a preset authored as "0.15 Hz" plays 0.15 Hz.
// Until the state-path audit (T4) the generator carried its own, logarithmic,
// copies of the rate and speed maps while the processor and the registered
// parameters are linear, so the factory presets played the wrong rates.
//
// The resonance decay is different: the state stores it in seconds; its log
// map turns the parameter's normalized value into those seconds (toSeconds),
// and the controller shows a loaded state's seconds through its inverse (toNorm).
//
// The level and brightness maps are the plain units the state held before
// version 3 (parameters/component_state.h migrates them) and the units the
// factory preset definitions are authored in.
// ==============================================================================

#include <cmath>

namespace Innexus {

/// A linear range: plain = min + norm * (max - min), as the processor maps it and the parameter is registered.
struct LinearParamRange {
    float min;
    float max;
    [[nodiscard]] constexpr float toPlain(float norm) const noexcept { return min + norm * (max - min); }
    [[nodiscard]] constexpr float toNorm(float plain) const noexcept { return (plain - min) / (max - min); }
};

/// Modulator 1 / 2 rate (free running), Hz: RangeParameter(0.01, 20)
inline constexpr LinearParamRange kModRateHzRange{.min = 0.01f, .max = 20.0f};

/// Evolution speed, Hz: RangeParameter(0.01, 10)
inline constexpr LinearParamRange kEvolutionSpeedHzRange{.min = 0.01f, .max = 10.0f};

/// Harmonic level, residual level, transient emphasis: plain 0..2 (the state before version 3, and the factory
/// definitions) <-> the processor's normalized value.
inline constexpr LinearParamRange kLevelPlainRange{.min = 0.0f, .max = 2.0f};

/// Residual brightness: plain -1..+1 (the state before version 3, and the factory definitions) <-> normalized.
inline constexpr LinearParamRange kBrightnessPlainRange{.min = -1.0f, .max = 1.0f};

/// Modulator range start / end: partial 1..96 in 95 steps
struct PartialRange {
    [[nodiscard]] static int toPartial(float norm) noexcept { return 1 + static_cast<int>(std::round(norm * 95.0f)); }
    [[nodiscard]] static constexpr float toNorm(int partial) noexcept {
        return static_cast<float>(partial - 1) / 95.0f;
    }
};
inline constexpr PartialRange kModPartialRange{};

/// Resonance decay: the parameter's normalized value <-> seconds, 0.01 s * 500^norm (0.01 .. 5 s)
struct ResonanceDecayRange {
    [[nodiscard]] static float toSeconds(float norm) noexcept { return 0.01f * std::pow(500.0f, norm); }
    [[nodiscard]] static float toNorm(float seconds) noexcept { return std::log(seconds / 0.01f) / std::log(500.0f); }
};
inline constexpr ResonanceDecayRange kResonanceDecayRange{};

}  // namespace Innexus
