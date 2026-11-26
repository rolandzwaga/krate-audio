// ==============================================================================
// Layer 0: Core Utility - Noise Color Type Definitions
// ==============================================================================
// NoiseColor: the noise spectrum type, the parameter type of
// NoiseOscillator::setColor (primitives/noise_oscillator.h).
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (trivial types, no allocation)
// - Principle III: Modern C++ (enum class, constexpr)
// - Principle IX: Layer 0 (no dependencies on higher layers)
// ==============================================================================

#pragma once

#include <cstddef>
#include <cstdint>

namespace Krate::DSP {

// =============================================================================
// Noise Color Enumeration
// =============================================================================

/// Noise spectrum types
/// Maps to NoiseType in noise_generator.h
enum class NoiseColor : uint8_t {
    White = 0,    ///< Flat spectrum (equal energy per Hz)
    Pink,         ///< 1/f spectrum (-3dB/octave)
    Brown,        ///< 1/f^2 spectrum (-6dB/octave, also called red noise)
    Blue,         ///< +3dB/octave (bright, high-frequency emphasis)
    Violet,       ///< +6dB/octave (very bright, aggressive highs)
    Grey,         ///< Inverse A-weighting (perceptually flat loudness)
    Velvet,       ///< Sparse random impulses (smooth, textural)
    RadioStatic   ///< Band-limited ~5kHz (AM radio character)
};

inline constexpr int kNoiseColorCount = 8;
inline constexpr NoiseColor kDefaultNoiseColor = NoiseColor::Pink;

/// Get noise color name for UI display
/// @param color Noise color enum value
/// @return Human-readable name
[[nodiscard]] constexpr const char* getNoiseColorName(NoiseColor color) noexcept {
    constexpr const char* kNames[] = {
        "White",
        "Pink",
        "Brown",
        "Blue",
        "Violet",
        "Grey",
        "Velvet",
        "Radio"
    };
    const auto index = static_cast<size_t>(color);
    return (index < kNoiseColorCount) ? kNames[index] : "Unknown";
}

}  // namespace Krate::DSP
