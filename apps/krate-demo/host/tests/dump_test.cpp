// Krate Demo host tests: the parameter dump (specs/krate-demo-phase5 tasks.md T024; plan §7.1 rows SC-003, DS13,
// SC-037; spec FR-030, FR-061, DS13). The fixture's seven parameters (FixtureController::initialize) and the test
// double's (DS15, defaultTestDoubleParams) as their controllers report them. Red until G6: the scaffold fixture answers
// no request.

#include "host_test_support.h"

#include "fixture_ids.h"
#include "parameter_dump.h"
#include "plugin_ui_calls.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostSessionFixture;
using Steinberg::Vst::ParameterInfo;

const nlohmann::json* findById(const nlohmann::json& parameters, std::int64_t id)
{
    for (const nlohmann::json& entry : parameters) {
        if (entry.value("id", std::int64_t{-1}) == id)
            return &entry;
    }
    return nullptr;
}

nlohmann::json listParameters(HostSessionFixture& fx)
{
    const nlohmann::json listed = fx.call("plugin.listParameters");
    REQUIRE(listed.contains("parameters"));
    REQUIRE(listed.at("parameters").is_array());
    return listed.at("parameters");
}

// The double's titles are ASCII (test_double_plugin.cpp, defaultTestDoubleParams).
std::string ascii(const std::u16string& text)
{
    std::string out;
    for (const char16_t c : text)
        out.push_back(static_cast<char>(c));
    return out;
}

bool closeTo(double a, double b)
{
    return std::abs(a - b) <= 1e-9;
}

// Runs `fn` on the session's UI thread and waits for it: the double's handler calls (restartComponent) must come from
// the UI thread, or the fixture teardown's handlerCallsOffUi CHECK fails (plan §3.17).
void runOnUi(HostSessionFixture& fx, std::function<void()> fn)
{
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    HostTestAccess::postToUi(fx.app(), [fn = std::move(fn), done] {
        fn();
        done->set_value();
    });
    REQUIRE(finished.wait_for(std::chrono::seconds{30}) == std::future_status::ready);
}

std::size_t dumpRereads(const HostSessionFixture& fx)
{
    return fx.hostLogEvents("dump_reread").size();
}

// A PluginUiCalls that records every getParamStringByValue call (PluginUiCalls is virtual for such doubles,
// plugin_ui_calls.h), so the DS13 bound is checked on the calls ParameterDump::rebuild makes.
class CountingUiCalls final : public Krate::DemoHost::PluginUiCalls {
public:
    using PluginUiCalls::PluginUiCalls;

    Steinberg::tresult getParamStringByValue(Steinberg::Vst::ParamID id, double value,
                                             Steinberg::Vst::String128 string) override
    {
        calls.emplace_back(id, value);
        return PluginUiCalls::getParamStringByValue(id, value, string);
    }

    std::vector<std::pair<Steinberg::Vst::ParamID, double>> calls;
};

} // namespace

TEST_CASE("KrateDemoHost_DumpsFixtureParameters", "[krate-demo][host][dump]")
{
    HostSessionFixture fx("DumpsFixtureParameters");
    fx.loadFixture();
    const nlohmann::json parameters = listParameters(fx);
    REQUIRE(parameters.size() == 7);

    // fixture_controller.cpp:234-235: RangeParameter "Gain", 0..1, default 1.0, continuous, kCanAutomate.
    const nlohmann::json* gain = findById(parameters, Krate::DemoFixture::kGainId);
    REQUIRE(gain != nullptr);
    CHECK(gain->value("title", std::string{}) == "Gain");
    CHECK(gain->value("flags", std::int64_t{-1}) == ParameterInfo::kCanAutomate);
    CHECK(gain->value("canAutomate", false));
    CHECK_FALSE(gain->value("isBypass", true));
    CHECK_FALSE(gain->value("isReadOnly", true));
    CHECK_FALSE(gain->value("isHidden", true));
    CHECK(gain->value("stepCount", std::int64_t{-1}) == 0);
    CHECK(closeTo(gain->value("defaultNormalizedValue", -1.0), 1.0));
    CHECK_FALSE(gain->contains("valueStrings"));        // DS13: continuous, no list
    CHECK_FALSE(gain->contains("valueStringsOmitted")); // and not "omitted" either

    // fixture_controller.cpp:236-237: "Bypass", stepCount 1, default 0, kCanAutomate | kIsBypass.
    const nlohmann::json* bypass = findById(parameters, Krate::DemoFixture::kBypassId);
    REQUIRE(bypass != nullptr);
    CHECK(bypass->value("title", std::string{}) == "Bypass");
    CHECK(bypass->value("flags", std::int64_t{-1}) == (ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass));
    CHECK(bypass->value("canAutomate", false));
    CHECK(bypass->value("isBypass", false));
    CHECK(bypass->value("stepCount", std::int64_t{-1}) == 1);
    CHECK(closeTo(bypass->value("defaultNormalizedValue", -1.0), 0.0));
    REQUIRE(bypass->contains("valueStrings"));
    CHECK(bypass->at("valueStrings").size() == 2);
    CHECK_FALSE(bypass->contains("valueStringsOmitted"));

    // The five hidden parameters (specs/krate-demo-phase25 FR-051), every field.
    struct HiddenParameter {
        std::int64_t id;
        std::string title;
        std::int64_t flags;
        std::int64_t stepCount;
        std::int64_t unitId;
        double defaultValue;
    };
    constexpr std::int64_t kHidden = ParameterInfo::kIsHidden;
    constexpr std::int64_t kHiddenAutomatable = ParameterInfo::kIsHidden | ParameterInfo::kCanAutomate;
    constexpr std::int64_t kHiddenProgram = ParameterInfo::kIsHidden | ParameterInfo::kIsProgramChange;
    const std::vector<HiddenParameter> hiddenParameters{
        {.id = Krate::DemoFixture::kPitchBendId, .title = "Pitch Bend", .flags = kHiddenAutomatable, .stepCount = 0,
         .unitId = 0, .defaultValue = 0.5},
        {.id = Krate::DemoFixture::kModWheelId, .title = "Mod Wheel", .flags = kHidden, .stepCount = 0, .unitId = 0,
         .defaultValue = 0.0},
        {.id = Krate::DemoFixture::kSustainId, .title = "Sustain", .flags = kHiddenAutomatable, .stepCount = 0,
         .unitId = 0, .defaultValue = 0.0},
        {.id = Krate::DemoFixture::kChannelPressureId, .title = "Channel Pressure", .flags = kHidden, .stepCount = 0,
         .unitId = 0, .defaultValue = 0.0},
        {.id = Krate::DemoFixture::kProgramId, .title = "Program", .flags = kHiddenProgram, .stepCount = 7,
         .unitId = 1, .defaultValue = 0.0},
    };
    for (const HiddenParameter& expected : hiddenParameters) {
        INFO("parameter " << expected.title);
        const nlohmann::json* entry = findById(parameters, expected.id);
        REQUIRE(entry != nullptr);
        const bool automatable = (expected.flags & ParameterInfo::kCanAutomate) != 0;
        const bool program = (expected.flags & ParameterInfo::kIsProgramChange) != 0;
        CHECK(entry->value("title", std::string{}) == expected.title);
        CHECK(entry->value("shortTitle", std::string{"(none)"}).empty());
        CHECK(entry->value("units", std::string{"(none)"}).empty());
        CHECK(entry->value("flags", std::int64_t{-1}) == expected.flags);
        CHECK(entry->value("canAutomate", !automatable) == automatable);
        CHECK(entry->value("isHidden", false));
        CHECK(entry->value("isProgramChange", !program) == program);
        CHECK_FALSE(entry->value("isReadOnly", true));
        CHECK_FALSE(entry->value("isWrapAround", true));
        CHECK_FALSE(entry->value("isList", true));
        CHECK_FALSE(entry->value("isBypass", true));
        CHECK(entry->value("stepCount", std::int64_t{-1}) == expected.stepCount);
        CHECK(entry->value("unitId", std::int64_t{-1}) == expected.unitId);
        CHECK(closeTo(entry->value("defaultNormalizedValue", -1.0), expected.defaultValue));
        CHECK(closeTo(entry->value("value", -1.0), expected.defaultValue));
        CHECK_FALSE(entry->value("valueString", std::string{}).empty());
        CHECK_FALSE(entry->contains("valueStringsOmitted"));
        CHECK(entry->contains("valueStrings") == program);
        if (program)
            CHECK(entry->at("valueStrings") == nlohmann::json::array({"0", "1", "2", "3", "4", "5", "6", "7"}));
    }

    // index is the position getParameterInfo was asked for.
    for (std::size_t i = 0; i < parameters.size(); ++i)
        CHECK(parameters.at(i).value("index", std::int64_t{-1}) == static_cast<std::int64_t>(i));
}

// FR-030: the listing carries the current normalized value and its display string, also after a param.set, which
// marks nothing stale (no re-read).
TEST_CASE("KrateDemoHost_DumpListsCurrentValue", "[krate-demo][host][dump]")
{
    HostSessionFixture fx("DumpListsCurrentValue");
    fx.loadFixture();
    const nlohmann::json before = listParameters(fx);
    const nlohmann::json* gainBefore = findById(before, Krate::DemoFixture::kGainId);
    REQUIRE(gainBefore != nullptr);
    CHECK(closeTo(gainBefore->value("value", -1.0), 1.0)); // the default (fixture_controller.cpp:234-235)
    const std::size_t rereads0 = dumpRereads(fx);

    fx.call("param.set", {{"id", Krate::DemoFixture::kGainId}, {"value", 0.25}});
    const nlohmann::json read = fx.call("param.get", {{"id", Krate::DemoFixture::kGainId}});

    const nlohmann::json after = listParameters(fx);
    const nlohmann::json* gain = findById(after, Krate::DemoFixture::kGainId);
    REQUIRE(gain != nullptr);
    CHECK(closeTo(gain->value("value", -1.0), 0.25));
    CHECK(gain->value("valueString", std::string{}) == read.value("valueString", std::string{"(none)"}));
    CHECK(gain->value("valueString", std::string{}) != gainBefore->value("valueString", std::string{}));
    CHECK(dumpRereads(fx) == rereads0);
}

TEST_CASE("KrateDemoHost_DumpReportsDoubleFlags", "[krate-demo][host][dump]")
{
    using Krate::DemoHost::Test::defaultTestDoubleParams;
    using Krate::DemoHost::Test::TestDoubleOptions;

    HostSessionFixture fx("DumpReportsDoubleFlags");
    fx.loadDouble(TestDoubleOptions{});
    const nlohmann::json parameters = listParameters(fx);

    const auto expected = defaultTestDoubleParams();
    REQUIRE(parameters.size() == expected.size()); // hidden ones are listed, never dropped (FR-030)
    for (const auto& param : expected) {
        INFO("parameter " << param.id);
        const nlohmann::json* entry = findById(parameters, param.id);
        REQUIRE(entry != nullptr);
        const auto flagSet = [&](std::int32_t flag) { return (param.flags & flag) != 0; };
        CHECK(entry->value("title", std::string{}) == ascii(param.title));
        CHECK(entry->value("flags", std::int64_t{-1}) == param.flags);
        CHECK(entry->value("stepCount", std::int64_t{-1}) == param.stepCount);
        CHECK(closeTo(entry->value("defaultNormalizedValue", -1.0), param.defaultValue));
        CHECK(entry->value("canAutomate", !flagSet(ParameterInfo::kCanAutomate)) == flagSet(ParameterInfo::kCanAutomate));
        CHECK(entry->value("isReadOnly", !flagSet(ParameterInfo::kIsReadOnly)) == flagSet(ParameterInfo::kIsReadOnly));
        CHECK(entry->value("isWrapAround", !flagSet(ParameterInfo::kIsWrapAround)) ==
              flagSet(ParameterInfo::kIsWrapAround));
        CHECK(entry->value("isList", !flagSet(ParameterInfo::kIsList)) == flagSet(ParameterInfo::kIsList));
        CHECK(entry->value("isHidden", !flagSet(ParameterInfo::kIsHidden)) == flagSet(ParameterInfo::kIsHidden));
        CHECK(entry->value("isProgramChange", !flagSet(ParameterInfo::kIsProgramChange)) ==
              flagSet(ParameterInfo::kIsProgramChange));
        CHECK(entry->value("isBypass", !flagSet(ParameterInfo::kIsBypass)) == flagSet(ParameterInfo::kIsBypass));
    }
}

TEST_CASE("KrateDemoHost_DumpBoundsValueStrings", "[krate-demo][host][dump]")
{
    using namespace Krate::DemoHost::Test;
    constexpr Steinberg::Vst::ParamID kSteps256 = 13; // stepCount 256 (defaultTestDoubleParams)
    constexpr Steinberg::Vst::ParamID kSteps300 = 14; // stepCount 300

    // Declared before the session: the counting dump below makes a second controller from this factory.
    std::shared_ptr<TestDoubleHandle> countingHandle;
    const VST3::Hosting::PluginFactory countingFactory = makeTestDoubleFactory(TestDoubleOptions{}, countingHandle);

    HostSessionFixture fx("DumpBoundsValueStrings");
    fx.loadDouble(TestDoubleOptions{});
    const nlohmann::json parameters = listParameters(fx);

    const nlohmann::json* steps256 = findById(parameters, kSteps256);
    REQUIRE(steps256 != nullptr);
    REQUIRE(steps256->contains("valueStrings"));
    CHECK(steps256->at("valueStrings").size() == 257);
    CHECK_FALSE(steps256->contains("valueStringsOmitted"));

    const nlohmann::json* steps300 = findById(parameters, kSteps300);
    REQUIRE(steps300 != nullptr);
    CHECK(steps300->value("valueStringsOmitted", false));
    CHECK_FALSE(steps300->contains("valueStrings"));
    CHECK(steps300->contains("valueString")); // the current value's string is still listed (FR-030)

    // The call log: the same ParameterDump::rebuild over a recording PluginUiCalls, on the UI thread. Above 256 steps
    // no step string is asked for; only the current value's.
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> calls;
    double currentValue300 = -1.0;
    runOnUi(fx, [&] {
        Steinberg::IPtr<Steinberg::Vst::IEditController> controller;
        for (const VST3::Hosting::ClassInfo& info : countingFactory.classInfos()) {
            if (info.category() == kVstComponentControllerClass)
                controller = countingFactory.createInstance<Steinberg::Vst::IEditController>(info.ID());
        }
        if (!controller)
            return;
        if (controller->initialize(nullptr) != Steinberg::kResultOk)
            return;
        {
            CountingUiCalls ui(controller.get());
            Krate::DemoHost::ParameterDump dump;
            dump.rebuild(ui);
            const nlohmann::json counted = dump.toJson();
            if (const nlohmann::json* entry = findById(counted, kSteps300))
                currentValue300 = entry->value("value", -1.0);
            calls = std::move(ui.calls);
        }
        controller->terminate();
    });

    std::size_t calls256 = 0;
    std::size_t calls300 = 0;
    for (const auto& [id, value] : calls) {
        if (id == kSteps256)
            ++calls256;
        if (id == kSteps300) {
            ++calls300;
            CHECK(closeTo(value, currentValue300)); // the current value's string, never a step's
        }
    }
    CHECK(calls256 >= 257);
    CHECK(calls300 == 1);
}

TEST_CASE("KrateDemoHost_RereadsDumpOnRestart", "[krate-demo][host][dump]")
{
    using Krate::DemoHost::Test::TestDoubleHandle;
    using Krate::DemoHost::Test::TestDoubleOptions;
    constexpr Steinberg::Vst::ParamID kContinuous = 10; // defaultTestDoubleParams: continuous, kCanAutomate

    HostSessionFixture fx("RereadsDumpOnRestart");
    TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});
    const nlohmann::json before = listParameters(fx);
    const nlohmann::json* entryBefore = findById(before, kContinuous);
    REQUIRE(entryBefore != nullptr);
    const std::string stringBefore = entryBefore->value("valueString", std::string{});
    const std::size_t rereads0 = dumpRereads(fx);

    // kParamValuesChanged: the next listing has the new value and display string, re-read once.
    runOnUi(fx, [&] {
        handle.setValue(kContinuous, 0.7);
        handle.restart(Steinberg::Vst::kParamValuesChanged);
    });
    {
        const nlohmann::json after = listParameters(fx);
        const nlohmann::json* entry = findById(after, kContinuous);
        REQUIRE(entry != nullptr);
        CHECK(std::abs(entry->value("value", -1.0) - 0.7) <= 1e-6);
        CHECK(entry->value("valueString", stringBefore) != stringBefore);
        CHECK(dumpRereads(fx) == rereads0 + 1);
        listParameters(fx); // no restart since: no further re-read
        CHECK(dumpRereads(fx) == rereads0 + 1);
    }

    // kParamTitlesChanged alone: the dump is stale, the next listing has the new title and one more re-read, and an
    // upload after it validates against the new snapshot.
    runOnUi(fx, [&] {
        handle.renameParameter(kContinuous, u"Renamed");
        handle.restart(Steinberg::Vst::kParamTitlesChanged);
    });
    {
        const nlohmann::json after = listParameters(fx);
        const nlohmann::json* entry = findById(after, kContinuous);
        REQUIRE(entry != nullptr);
        CHECK(entry->value("title", std::string{}) == "Renamed");
        CHECK(dumpRereads(fx) == rereads0 + 2);

        const nlohmann::json upload = fx.call(
            "schedule.upload",
            {{"baseSample", 0},
             {"entries",
              nlohmann::json::array(
                  {{{"sample", 48000}, {"kind", "param"}, {"id", kContinuous}, {"value", 0.25}, {"transition", 0}}})}});
        CHECK(upload.value("accepted", std::int64_t{-1}) == 1);
        fx.call("schedule.clear");
    }

    // kLatencyChanged: process.stats reports the new latency.
    constexpr std::uint32_t kNewLatency = 480;
    runOnUi(fx, [&] {
        handle.setLatency(kNewLatency);
        handle.restart(Steinberg::Vst::kLatencyChanged);
    });
    const nlohmann::json stats = fx.call("process.stats");
    CHECK(stats.value("latencySamples", std::int64_t{-1}) == kNewLatency);
}
