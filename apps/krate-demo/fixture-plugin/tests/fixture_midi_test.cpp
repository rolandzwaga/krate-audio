// Krate Demo fixture tests: the fixture's controllers and programs (specs/krate-demo-phase25 FR-051, tasks.md T010,
// plan §3.15): the five hidden parameters, the MIDI mapping, the unit of the program parameter, and the gain a program
// sets in the processor and in the controller.
//
// Both halves are driven in-process on the test thread through a FixtureSession, as fixture_voice_test.cpp does. No
// editor is opened, nothing is installed and no settings are touched (FixtureSession redirects them).

#include "fixture_test_support.h"

#include "fixture_ids.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstunits.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Steinberg::int16;
using Steinberg::int32;
using Steinberg::kResultFalse;
using Steinberg::kResultOk;
using Steinberg::kResultTrue;
using Steinberg::Vst::ParameterInfo;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;
using Steinberg::Vst::UnitID;

constexpr int32 kChannels = 16;            // the event input's channels
constexpr int32 kLastMappedChannel = 14;   // FR-051: channel 15 maps nothing
constexpr int32 kPrograms = 8;

// The titles are ASCII.
std::string ascii(const Steinberg::Vst::TChar* text) {
    std::string out;
    for (; *text != 0; ++text)
        out.push_back(static_cast<char>(*text));
    return out;
}

// The five rows of plan §3.15.
struct ExpectedParameter {
    ParamID id;
    const char* title;
    int32 flags;
    int32 stepCount;
    UnitID unitId;
    ParamValue defaultValue;
};

constexpr std::array<ExpectedParameter, 5> kExpectedParameters{{
    {.id = 2, .title = "Pitch Bend", .flags = ParameterInfo::kIsHidden | ParameterInfo::kCanAutomate, .stepCount = 0,
     .unitId = Steinberg::Vst::kRootUnitId, .defaultValue = 0.5},
    {.id = 3, .title = "Mod Wheel", .flags = ParameterInfo::kIsHidden, .stepCount = 0,
     .unitId = Steinberg::Vst::kRootUnitId, .defaultValue = 0.0},
    {.id = 4, .title = "Sustain", .flags = ParameterInfo::kIsHidden | ParameterInfo::kCanAutomate, .stepCount = 0,
     .unitId = Steinberg::Vst::kRootUnitId, .defaultValue = 0.0},
    {.id = 5, .title = "Channel Pressure", .flags = ParameterInfo::kIsHidden, .stepCount = 0,
     .unitId = Steinberg::Vst::kRootUnitId, .defaultValue = 0.0},
    {.id = 6, .title = "Program", .flags = ParameterInfo::kIsHidden | ParameterInfo::kIsProgramChange, .stepCount = 7,
     .unitId = 1, .defaultValue = 0.0},
}};

// The mapping of plan §3.15.
struct ExpectedMapping {
    int32 controller;
    ParamID id;
};

constexpr std::array<ExpectedMapping, 5> kExpectedMapping{{
    {.controller = 1, .id = kModWheelId},
    {.controller = 7, .id = kGainId},
    {.controller = 64, .id = kSustainId},
    {.controller = 128, .id = kChannelPressureId},
    {.controller = 129, .id = kPitchBendId},
}};

// The host side of the processor: active, and one block without audio per call, which carries the given points.
class MidiProcessHost {
public:
    explicit MidiProcessHost(FixtureProcessor& processor) : processor_(processor) {
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = 512,
                                           .sampleRate = 48000.0};
        REQUIRE(processor_.setupProcessing(setup) == kResultOk);
        REQUIRE(processor_.setActive(true) == kResultOk);
    }
    ~MidiProcessHost() { static_cast<void>(processor_.setActive(0u)); }
    MidiProcessHost(const MidiProcessHost&) = delete;
    MidiProcessHost& operator=(const MidiProcessHost&) = delete;

    void send(std::initializer_list<std::pair<ParamID, ParamValue>> points) {
        Steinberg::Vst::ParameterChanges changes(static_cast<int32>(points.size()));
        for (const auto& [id, value] : points) {
            int32 index = 0;
            Steinberg::Vst::IParamValueQueue* queue = changes.addParameterData(id, index);
            REQUIRE(queue != nullptr);
            REQUIRE(queue->addPoint(0, value, index) == kResultOk);
        }
        Steinberg::Vst::ProcessData data;
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.inputParameterChanges = &changes;
        REQUIRE(processor_.process(data) == kResultOk);
    }

private:
    FixtureProcessor& processor_;
};

std::vector<std::uint8_t> stateBytes(FixtureProcessor& processor) {
    const Steinberg::IPtr<Steinberg::MemoryStream> stream = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(processor.getState(stream) == kResultOk);
    const char* const bytes = stream->getData();
    return {bytes, bytes + stream->getSize()};
}

} // namespace

TEST_CASE("KrateDemoFixture_MapsControllersAndPrograms", "[krate-demo][fixture]") {
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureProcessor& processor = session.processor();
    auto* const editController = static_cast<Steinberg::Vst::IEditController*>(&controller);

    SECTION("the five hidden parameters") {
        REQUIRE(controller.getParameterCount() == 7);
        int32 index = 2;   // after Gain and Bypass
        for (const ExpectedParameter& expected : kExpectedParameters) {
            INFO("parameter " << expected.title);
            ParameterInfo info{};
            REQUIRE(controller.getParameterInfo(index++, info) == kResultTrue);
            CHECK(info.id == expected.id);
            CHECK(ascii(info.title) == expected.title);
            CHECK(info.flags == expected.flags);
            CHECK(info.stepCount == expected.stepCount);
            CHECK(info.unitId == expected.unitId);
            CHECK(info.defaultNormalizedValue == expected.defaultValue);
            CHECK(controller.getParamNormalized(expected.id) == expected.defaultValue);
        }
    }

    SECTION("the MIDI mapping") {
        // Found as a host finds it.
        const Steinberg::FUnknownPtr<Steinberg::Vst::IMidiMapping> mapping(editController);
        REQUIRE(mapping.get() != nullptr);
        for (int32 channel = 0; channel < kChannels; ++channel) {
            for (int32 number = 0; number < Steinberg::Vst::kCountCtrlNumber; ++number) {
                const ExpectedMapping* expected = nullptr;
                for (const ExpectedMapping& row : kExpectedMapping) {
                    if (row.controller == number && channel <= kLastMappedChannel)
                        expected = &row;
                }
                INFO("channel " << channel << " controller " << number);
                const auto ch = static_cast<int16>(channel);
                const auto cc = static_cast<Steinberg::Vst::CtrlNumber>(number);
                ParamID id = Steinberg::Vst::kNoParamId;
                const Steinberg::tresult result = mapping->getMidiControllerAssignment(0, ch, cc, id);
                REQUIRE(result == (expected != nullptr ? kResultTrue : kResultFalse));
                if (expected != nullptr)
                    REQUIRE(id == expected->id);
                REQUIRE(mapping->getMidiControllerAssignment(1, ch, cc, id) == kResultFalse);
            }
        }
    }

    SECTION("the unit of the program parameter") {
        const Steinberg::FUnknownPtr<Steinberg::Vst::IUnitInfo> units(editController);
        REQUIRE(units.get() != nullptr);
        REQUIRE(units->getUnitCount() == 1);
        Steinberg::Vst::UnitInfo info{};
        REQUIRE(units->getUnitInfo(0, info) == kResultTrue);
        CHECK(info.id == 1);
        CHECK(info.parentUnitId == Steinberg::Vst::kRootUnitId);

        using Steinberg::Vst::kAudio;
        using Steinberg::Vst::kEvent;
        using Steinberg::Vst::kInput;
        using Steinberg::Vst::kOutput;
        for (int32 channel = 0; channel < kChannels; ++channel) {
            INFO("channel " << channel);
            UnitID unit = -1;
            if (channel <= kLastMappedChannel) {
                REQUIRE(units->getUnitByBus(kEvent, kInput, 0, channel, unit) == kResultTrue);
                REQUIRE(unit == 1);
            } else {
                REQUIRE(units->getUnitByBus(kEvent, kInput, 0, channel, unit) == kResultFalse);
            }
            REQUIRE(units->getUnitByBus(kEvent, kInput, 1, channel, unit) == kResultFalse);
            REQUIRE(units->getUnitByBus(kEvent, kOutput, 0, channel, unit) == kResultFalse);
            REQUIRE(units->getUnitByBus(kAudio, kInput, 0, channel, unit) == kResultFalse);
        }
    }

    SECTION("a program sets the gain, in the processor and in the controller") {
        constexpr std::array<double, kPrograms> kGains{1.0, 0.875, 0.75, 0.625, 0.5, 0.375, 0.25, 0.125};
        REQUIRE(kProgramGains == kGains);
        MidiProcessHost host(processor);
        int32 program = 0;
        for (const double gain : kGains) {
            INFO("program " << program);
            const ParamValue normalized = static_cast<ParamValue>(program) / (kPrograms - 1);

            host.send({{kGainId, 0.9}});   // so that program 0, whose gain is the default, shows too
            REQUIRE(FixtureTestAccess::appliedGain(processor) == 0.9f);
            host.send({{kProgramId, normalized}});
            REQUIRE(static_cast<double>(FixtureTestAccess::appliedGain(processor)) == gain);

            REQUIRE(controller.setParamNormalized(kGainId, 0.9) == kResultTrue);
            REQUIRE(controller.setParamNormalized(kProgramId, normalized) == kResultTrue);
            REQUIRE(controller.getParamNormalized(kProgramId) == normalized);
            REQUIRE(controller.getParamNormalized(kGainId) == gain);
            ++program;
        }
        // A gain after a program wins and leaves the program as it is.
        host.send({{kGainId, 0.6}});
        REQUIRE(FixtureTestAccess::appliedGain(processor) == 0.6f);
        REQUIRE(controller.setParamNormalized(kGainId, 0.6) == kResultTrue);
        REQUIRE(controller.getParamNormalized(kGainId) == 0.6);
        REQUIRE(controller.getParamNormalized(kProgramId) == 1.0);
    }

    SECTION("the component state is gain and bypass, as before") {
        using Bytes = std::vector<std::uint8_t>;
        MidiProcessHost host(processor);
        // Gain (float), then bypass (int32), little-endian.
        host.send({{kGainId, 0.25}, {kBypassId, 1.0}});
        const Bytes expected{0x00, 0x00, 0x80, 0x3E, 0x01, 0x00, 0x00, 0x00};
        REQUIRE(stateBytes(processor) == expected);
        host.send({{kPitchBendId, 0.9}, {kModWheelId, 0.8}, {kSustainId, 1.0}, {kChannelPressureId, 0.7}});
        REQUIRE(stateBytes(processor) == expected);
        // A program shows in the state only as the gain it set: 0.75 for program 2.
        host.send({{kProgramId, 2.0 / 7.0}});
        REQUIRE(stateBytes(processor) == Bytes{0x00, 0x00, 0x40, 0x3F, 0x01, 0x00, 0x00, 0x00});
    }
}

} // namespace Krate::DemoFixture::Test
