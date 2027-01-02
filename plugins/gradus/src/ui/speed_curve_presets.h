// ==============================================================================
// Speed Curve Shape Presets
// ==============================================================================
// Pre-computed point sets for standard waveform shapes. Each function returns
// a vector of SpeedCurvePoints that, when baked, produce the named waveform.
// ==============================================================================

#pragma once

#include "speed_curve_data.h"

#include <algorithm>
#include <numbers>
#include <vector>
#include <cstdint>

namespace Gradus {

/// Shape preset identifiers (index into dropdown).
enum class SpeedCurvePreset : std::uint8_t {
    Flat = 0,
    Sine,
    Triangle,
    SawtoothUp,
    SawtoothDown,
    Square,
    Exponential,
    kCount  ///< sentinel — number of presets
};

inline constexpr int kSpeedCurvePresetCount = static_cast<int>(SpeedCurvePreset::kCount);

/// Human-readable names for the preset dropdown.
inline const char* speedCurvePresetName(SpeedCurvePreset p) {
    switch (p) {
        case SpeedCurvePreset::Flat:         return "Flat";
        case SpeedCurvePreset::Sine:         return "Sine";
        case SpeedCurvePreset::Triangle:     return "Triangle";
        case SpeedCurvePreset::SawtoothUp:   return "Saw Up";
        case SpeedCurvePreset::SawtoothDown: return "Saw Down";
        case SpeedCurvePreset::Square:       return "Square";
        case SpeedCurvePreset::Exponential:  return "Expo";
        default:                             return "Custom";
    }
}

// =============================================================================
// Preset Generators
// =============================================================================

/// Create a point with level handles: the curve is flat there.
inline SpeedCurvePoint makeLinearPoint(float x, float y,
                                        float handleSpan = 0.1f) {
    SpeedCurvePoint p;
    p.x = x; p.y = y;
    p.cpLeftX  = std::max(0.0f, x - handleSpan);
    p.cpLeftY  = y;
    p.cpRightX = std::min(1.0f, x + handleSpan);
    p.cpRightY = y;
    return p;
}

/// Create a point with handles along the slope the curve has on each side of it. With a span of a third of the
/// distance to the next point, x runs evenly through the segment: two points on one slope make a straight line.
inline SpeedCurvePoint makeSlopedPoint(float x, float y, float slopeLeft, float slopeRight, float span) {
    const float left = std::min(span, x);
    const float right = std::min(span, 1.0f - x);
    SpeedCurvePoint p;
    p.x = x; p.y = y;
    p.cpLeftX  = x - left;
    p.cpLeftY  = y - slopeLeft * left;
    p.cpRightX = x + right;
    p.cpRightY = y + slopeRight * right;
    return p;
}

/// Flat: constant y=0.5 (no modulation).
inline std::vector<SpeedCurvePoint> generateFlatPreset() {
    SpeedCurvePoint p0;
    p0.x = 0.0f; p0.y = 0.5f;
    p0.cpLeftX = 0.0f; p0.cpLeftY = 0.5f;
    p0.cpRightX = 0.33f; p0.cpRightY = 0.5f;

    SpeedCurvePoint p1;
    p1.x = 1.0f; p1.y = 0.5f;
    p1.cpLeftX = 0.67f; p1.cpLeftY = 0.5f;
    p1.cpRightX = 1.0f; p1.cpRightY = 0.5f;

    return {p0, p1};
}

/// Sine: one cycle around 0.5, a quarter per segment, with the slope of 0.5 + 0.5 sin(2 pi x) at every point: pi
/// where it crosses 0.5, 0 at the peak and the trough. Within 0.006 of that sine everywhere.
inline std::vector<SpeedCurvePoint> generateSinePreset() {
    constexpr auto kPi = std::numbers::pi_v<float>;
    constexpr float kSpan = 0.25f / 3.0f;
    return {
        makeSlopedPoint(0.0f, 0.5f, kPi, kPi, kSpan),
        makeSlopedPoint(0.25f, 1.0f, 0.0f, 0.0f, kSpan),
        makeSlopedPoint(0.5f, 0.5f, -kPi, -kPi, kSpan),
        makeSlopedPoint(0.75f, 0.0f, 0.0f, 0.0f, kSpan),
        makeSlopedPoint(1.0f, 0.5f, kPi, kPi, kSpan),
    };
}

/// Triangle: linear ramp up to peak at center, then back down.
inline std::vector<SpeedCurvePoint> generateTrianglePreset() {
    constexpr float kSpan = 0.5f / 3.0f;
    return {
        makeSlopedPoint(0.0f, 0.0f, 2.0f, 2.0f, kSpan),
        makeSlopedPoint(0.5f, 1.0f, 2.0f, -2.0f, kSpan),
        makeSlopedPoint(1.0f, 0.0f, -2.0f, -2.0f, kSpan),
    };
}

/// Sawtooth Up: linear ramp from bottom to top.
inline std::vector<SpeedCurvePoint> generateSawtoothUpPreset() {
    return {
        makeSlopedPoint(0.0f, 0.0f, 1.0f, 1.0f, 1.0f / 3.0f),
        makeSlopedPoint(1.0f, 1.0f, 1.0f, 1.0f, 1.0f / 3.0f),
    };
}

/// Sawtooth Down: linear ramp from top to bottom.
inline std::vector<SpeedCurvePoint> generateSawtoothDownPreset() {
    return {
        makeSlopedPoint(0.0f, 1.0f, -1.0f, -1.0f, 1.0f / 3.0f),
        makeSlopedPoint(1.0f, 0.0f, -1.0f, -1.0f, 1.0f / 3.0f),
    };
}

/// Square: step function with fast transitions.
inline std::vector<SpeedCurvePoint> generateSquarePreset() {
    constexpr float edge = 0.01f;  // near-vertical transition width
    return {
        makeLinearPoint(0.0f, 1.0f, edge),
        makeLinearPoint(0.5f - edge, 1.0f, edge),
        makeLinearPoint(0.5f, 0.0f, edge),
        makeLinearPoint(1.0f - edge, 0.0f, edge),
        makeLinearPoint(1.0f, 0.0f, edge),
    };
}

/// Exponential: accelerating curve (slow start, fast end).
inline std::vector<SpeedCurvePoint> generateExponentialPreset() {
    SpeedCurvePoint p0;
    p0.x = 0.0f; p0.y = 0.0f;
    p0.cpLeftX = 0.0f; p0.cpLeftY = 0.0f;
    p0.cpRightX = 0.6f; p0.cpRightY = 0.0f;

    SpeedCurvePoint p1;
    p1.x = 1.0f; p1.y = 1.0f;
    p1.cpLeftX = 0.9f; p1.cpLeftY = 1.0f;
    p1.cpRightX = 1.0f; p1.cpRightY = 1.0f;

    return {p0, p1};
}

/// Generate points for a given preset type.
inline std::vector<SpeedCurvePoint> generatePreset(SpeedCurvePreset preset) {
    switch (preset) {
        case SpeedCurvePreset::Flat:         return generateFlatPreset();
        case SpeedCurvePreset::Sine:         return generateSinePreset();
        case SpeedCurvePreset::Triangle:     return generateTrianglePreset();
        case SpeedCurvePreset::SawtoothUp:   return generateSawtoothUpPreset();
        case SpeedCurvePreset::SawtoothDown: return generateSawtoothDownPreset();
        case SpeedCurvePreset::Square:       return generateSquarePreset();
        case SpeedCurvePreset::Exponential:  return generateExponentialPreset();
        default:                             return generateFlatPreset();
    }
}

} // namespace Gradus
