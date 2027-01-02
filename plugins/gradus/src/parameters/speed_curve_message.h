#pragma once

// ==============================================================================
// The SpeedCurveTable message: one lane's speed curve, controller -> Processor::notify
// ==============================================================================
// Speed-curve points are not parameters, so this message is their only way into
// the processor (processor.cpp, "SpeedCurveTable"). The editor sends it through
// Controller::sendSpeedCurveTable; the factory preset generator sends the same
// message to the real Processor (state-path audit T4). One encoder for both.
//
// Attributes:
//   lane       int64, the engine lane (Vel, Gate, Pitch, Mod, Ratchet, Cond, Chord, Inv, MIDI Delay, Sequencer Note)
//   enabled    int64, 1 or 0
//   depth      int64 holding the float bits of the lane's normalized depth
//              (IAttributeList has no setFloat)
//   table      binary, the baked 256-float lookup table
//   curveData  binary, presetIndex (int32), point count (int32), then
//              x, y, cpLeftX, cpLeftY, cpRightX, cpRightY (float) per point;
//              the processor keeps it for getState
// ==============================================================================

#include "plugin_ids.h"
#include "ui/speed_curve_data.h"

#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

namespace Gradus {

inline constexpr const char* kSpeedCurveTableMsgId = "SpeedCurveTable";

/// The Speed Curve Depth parameter of each engine lane.
inline constexpr std::array<Steinberg::Vst::ParamID, kSpeedCurveLaneCount> kSpeedCurveDepthIds = {
    kArpVelocityLaneSpeedCurveDepthId, kArpGateLaneSpeedCurveDepthId,      kArpPitchLaneSpeedCurveDepthId,
    kArpModifierLaneSpeedCurveDepthId, kArpRatchetLaneSpeedCurveDepthId,   kArpConditionLaneSpeedCurveDepthId,
    kArpChordLaneSpeedCurveDepthId,    kArpInversionLaneSpeedCurveDepthId, kArpMidiDelayLaneSpeedCurveDepthId,
    kArpSequencerNoteLaneSpeedCurveDepthId};

/// Sets @p msg's ID and attributes for @p laneIndex's curve @p data at normalized @p depth.
/// @return false when the message has no attribute list (nothing to send).
inline bool fillSpeedCurveTableMessage(Steinberg::Vst::IMessage& msg, size_t laneIndex, const SpeedCurveData& data,
                                       float depth) {
    msg.setMessageID(kSpeedCurveTableMsgId);
    auto* attrs = msg.getAttributes();
    if (!attrs) return false;

    attrs->setInt("lane", static_cast<Steinberg::int64>(laneIndex));
    attrs->setInt("enabled", data.enabled ? 1 : 0);

    Steinberg::int64 depthBits = 0;
    std::memcpy(&depthBits, &depth, sizeof(float));
    attrs->setInt("depth", depthBits);

    std::array<float, 256> table{};
    data.bakeToTable(table);
    attrs->setBinary("table", table.data(), static_cast<Steinberg::uint32>(table.size() * sizeof(float)));

    const auto numPoints = static_cast<Steinberg::int32>(data.points.size());
    std::vector<char> curveBlob(2 * sizeof(Steinberg::int32) + static_cast<size_t>(numPoints) * 6 * sizeof(float));
    size_t offset = 0;
    auto put = [&](const auto value) {
        std::memcpy(curveBlob.data() + offset, &value, sizeof(value));
        offset += sizeof(value);
    };
    put(static_cast<Steinberg::int32>(data.presetIndex));
    put(numPoints);
    for (const auto& pt : data.points) {
        put(pt.x);
        put(pt.y);
        put(pt.cpLeftX);
        put(pt.cpLeftY);
        put(pt.cpRightX);
        put(pt.cpRightY);
    }
    attrs->setBinary("curveData", curveBlob.data(), static_cast<Steinberg::uint32>(curveBlob.size()));
    return true;
}

}  // namespace Gradus
