#pragma once
// Krate Demo fixture: class IDs and parameter IDs (specs/krate-demo-phase3 plan §3.3 "Sources", FR-001, FR-003, FR-103).
// The two bundle variants carry distinct class IDs, so a host can hold both at once. Each FUID is 16 random bytes
// (specs/krate-demo-phase3/evidence/records/odr-search.md, "UUIDs and class IDs").

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/futils.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace Krate::DemoFixture {

#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
inline const Steinberg::FUID kFixtureProcessorUID(0x8249e928, 0x49a38fa1, 0xddd1cbbc, 0x1e2d1b17);
inline const Steinberg::FUID kFixtureControllerUID(0x19cca6f5, 0x28ab5a10, 0x1c640f36, 0xca6ff9b9);
inline constexpr const char* kFixtureName = "KrateDemoFixtureProbe";
inline constexpr const char* kFixtureControllerName = "KrateDemoFixtureProbeController";
#else
inline const Steinberg::FUID kFixtureProcessorUID(0xe6e4fe57, 0xc136aa06, 0xa827a457, 0x04697e0b);
inline const Steinberg::FUID kFixtureControllerUID(0xdb324afe, 0xf51ec578, 0xcdaf77b0, 0x5d1334de);
inline constexpr const char* kFixtureName = "KrateDemoFixture";
inline constexpr const char* kFixtureControllerName = "KrateDemoFixtureController";
#endif

// The fixture's parameters: the two of FR-003 and five hidden ones, the targets of MIDI controllers and program changes
// (specs/krate-demo-phase25 FR-051). Host automation is their only path; the Presentation API never writes them.
enum : Steinberg::Vst::ParamID {
    kGainId = 0,
    kBypassId = 1,
    kPitchBendId = 2,
    kModWheelId = 3,
    kSustainId = 4,
    kChannelPressureId = 5,
    kProgramId = 6,
};

// The unit of the program parameter. Channels 0 to 14 of the event input have it, and the MIDI mapping; channel 15 has
// neither (specs/krate-demo-phase25 FR-051).
inline constexpr Steinberg::Vst::UnitID kProgramUnitId = 1;
inline constexpr Steinberg::int32 kMappedChannelCount = 15;

// The gain each program sets, in the processor and in the controller.
inline constexpr std::array<double, 8> kProgramGains{1.0, 0.875, 0.75, 0.625, 0.5, 0.375, 0.25, 0.125};
inline constexpr Steinberg::int32 kProgramStepCount = static_cast<Steinberg::int32>(kProgramGains.size()) - 1;

inline double programGain(Steinberg::Vst::ParamValue normalizedProgram) {
    const Steinberg::int32 program =
        Steinberg::FromNormalized<double>(std::clamp(normalizedProgram, 0.0, 1.0), kProgramStepCount);
    return kProgramGains[static_cast<std::size_t>(program)];
}

// The schema revision the fixture publishes (FR-005, DS11). 2: specs/krate-demo-phase12 FR-058 and FR-060 (the plugin
// id, the related parameter, the panel and the scroll container). 3: specs/krate-demo-phase17 FR-056 (the section).
// 4: specs/krate-demo-phase23 FR-010 (the measuring styles).
inline constexpr std::int64_t kFixtureSchemaRevision = 4;

} // namespace Krate::DemoFixture
