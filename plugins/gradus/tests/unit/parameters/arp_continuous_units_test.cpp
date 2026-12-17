// ==============================================================================
// The units of the continuous shared arp parameters (state-path audit T4, ruling 2b)
// ==============================================================================
// Free Rate, Gate Length, Swing and Slide Time are registered as base Parameters (plain == normalized), so their
// units live only in plugins/shared/src/parameters/arp_params_common.h. The handler, the formatter, each controller
// parser and the factory preset generator convert through those helpers. This case pins that the handler stores
// exactly what the helper says, and that a plain value sent through arpContinuousToNormalized comes back from the
// handler as that value: the property the generator relies on.

#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <cmath>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

struct ContinuousUnit {
    const char* name;
    Steinberg::Vst::ParamID id;
    Krate::Shared::ArpContinuousRange range;
    std::atomic<float> Gradus::ArpeggiatorParams::* field;
    std::array<float, 5> plains;  // values the factory presets use, plus the range ends
};

const std::array<ContinuousUnit, 4> kUnits{{
    {"Free Rate", Gradus::kArpFreeRateId, Krate::Shared::kArpFreeRateRange, &Gradus::ArpeggiatorParams::freeRate,
     {0.5f, 4.0f, 7.5f, 12.0f, 50.0f}},
    {"Gate Length", Gradus::kArpGateLengthId, Krate::Shared::kArpGateLengthRange,
     &Gradus::ArpeggiatorParams::gateLength, {1.0f, 35.0f, 80.0f, 125.0f, 200.0f}},
    {"Swing", Gradus::kArpSwingId, Krate::Shared::kArpSwingRange, &Gradus::ArpeggiatorParams::swing,
     {0.0f, 12.0f, 25.0f, 33.0f, 75.0f}},
    {"Slide Time", Gradus::kArpSlideTimeId, Krate::Shared::kArpSlideTimeRange, &Gradus::ArpeggiatorParams::slideTime,
     {0.0f, 40.0f, 60.0f, 120.0f, 500.0f}},
}};

}  // namespace

TEST_CASE("Arp continuous units: the handler stores what the shared helper says", "[gradus][params][state]") {
    constexpr std::array<double, 8> kNormalized = {0.0, 0.0707, 0.123456789, 0.25, 0.3970, 0.5, 0.75, 1.0};
    for (const ContinuousUnit& u : kUnits) {
        for (const double n : kNormalized) {
            INFO(u.name << " at normalized " << n);
            Gradus::ArpeggiatorParams params;
            Gradus::handleArpParamChange(params, u.id, n);
            CHECK((params.*u.field).load() == Krate::Shared::arpContinuousStored(u.range, n));
        }
    }
}

TEST_CASE("Arp continuous units: a plain value comes back through toNormalized and the handler",
          "[gradus][params][state]") {
    for (const ContinuousUnit& u : kUnits) {
        for (const float plain : u.plains) {
            INFO(u.name << " plain " << plain);
            Gradus::ArpeggiatorParams params;
            Gradus::handleArpParamChange(params, u.id, Krate::Shared::arpContinuousToNormalized(u.range, plain));
            const float stored = (params.*u.field).load();
            // One ulp: fast-math (macOS) may contract the double arithmetic; the generator runs where it does not.
            CHECK(std::abs(stored - plain) <= std::abs(std::nextafter(plain, 1000.0f) - plain));
        }
    }
}

}} // namespace KRATE_UNITY_ID
