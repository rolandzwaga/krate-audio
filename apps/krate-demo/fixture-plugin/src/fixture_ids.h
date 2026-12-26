#pragma once
// Krate Demo fixture: class IDs and parameter IDs (specs/krate-demo-phase3 plan §3.3 "Sources", FR-001, FR-003, FR-103).
// The two bundle variants carry distinct class IDs, so a host can hold both at once. Each FUID is 16 random bytes
// (specs/krate-demo-phase3/evidence/records/odr-search.md, "UUIDs and class IDs").

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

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

// The fixture's two parameters (FR-003). Host automation is their only path; the Presentation API never writes them.
enum : Steinberg::Vst::ParamID {
    kGainId = 0,
    kBypassId = 1,
};

// The schema revision the fixture publishes (FR-005, DS11). 2: specs/krate-demo-phase12 FR-058 and FR-060 (the plugin
// id, the related parameter, the panel and the scroll container). 3: specs/krate-demo-phase17 FR-056 (the section).
inline constexpr std::int64_t kFixtureSchemaRevision = 3;

} // namespace Krate::DemoFixture
