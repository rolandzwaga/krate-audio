// Krate Demo host tests: loading a plugin (specs/krate-demo-phase5 tasks.md T024; plan §7.1 rows SC-001, FR-003,
// SC-034; spec FR-002 to FR-006). The fixture is loaded from the build tree by explicit path (fixtureBundlePath(),
// never a system VST3 folder); the class-selection case loads the in-process test double (DS15) through the same
// session code. Red until G6: the scaffold fixture answers no request.

#include "host_test_support.h"

#include "errors.h"
#include "fixture_ids.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::HostErrorName;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::fixtureBundlePath;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;

// kFixtureProcessorUID (fixture_ids.h:19) as UID::toString writes it (uid.h:172-201, upper-case hex).
constexpr std::int64_t kGainId = Krate::DemoFixture::kGainId;

constexpr const char* kFixtureClassId = "E6E4FE57C136AA06A827A45704697E0B";

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// data.name of a wire error object (plan §3.3), empty when absent.
std::string errorName(const nlohmann::json& error)
{
    if (!error.contains("data") || !error.at("data").is_object())
        return {};
    return error.at("data").value("name", std::string{});
}

std::string loadedClassId(const nlohmann::json& loadResult)
{
    if (!loadResult.contains("classInfo") || !loadResult.at("classInfo").is_object())
        return {};
    return loadResult.at("classInfo").value("classId", std::string{});
}

} // namespace

TEST_CASE("KrateDemoHost_LoadsFixtureByExplicitPath", "[krate-demo][host][load]")
{
    HostSessionFixture fx("LoadsFixtureByExplicitPath");

    const nlohmann::json loaded = fx.loadFixture();
    REQUIRE(loaded.contains("classInfo"));
    CHECK(loadedClassId(loaded) == kFixtureClassId);
    CHECK(loaded.value("parameterCount", std::int64_t{-1}) == 2);

    REQUIRE(loaded.contains("setupCalls"));
    const nlohmann::json& calls = loaded.at("setupCalls");
    REQUIRE(calls.is_array());
    REQUIRE_FALSE(calls.empty());
    constexpr auto kOk = static_cast<std::int64_t>(Steinberg::kResultOk);
    constexpr auto kNotImpl = static_cast<std::int64_t>(Steinberg::kNotImplemented);
    bool sawSetProcessing = false;
    for (const nlohmann::json& call : calls) {
        const std::string name = call.value("call", std::string{});
        const auto result = call.value("result", std::int64_t{1});
        INFO("setup call " << name << " result " << result);
        CHECK(call.value("thread", std::string{}) == "ui");
        // FR-003: setProcessing may answer kNotImplemented (P1-01, results.md:33); every other call kResultOk.
        if (name.starts_with("setProcessing")) {
            sawSetProcessing = true;
            CHECK((result == kOk || result == kNotImpl));
        } else {
            CHECK(result == kOk);
        }
    }
    CHECK(sawSetProcessing);

    // FR-003: every call, its tresult and its thread are in the host log (the --log file) on a successful load too.
    const auto loggedSetupCalls = [&fx](std::size_t line) {
        const std::vector<std::string> lines = fx.hostLogEvents("setup_calls");
        REQUIRE(lines.size() > line);
        const nlohmann::json record = nlohmann::json::parse(lines[line]);
        CHECK(record.value("thread", std::string{}) == "ui");
        return record.at("fields");
    };
    const nlohmann::json logged = loggedSetupCalls(0);
    CHECK(logged.value("classId", std::string{}) == kFixtureClassId);
    CHECK(logged.value("ok", false));
    CHECK(logged.at("calls") == calls);

    // plugin.unload releases the instance and the module: a second load succeeds.
    fx.call("plugin.unload");
    const nlohmann::json reloaded = fx.loadFixture();
    CHECK(loadedClassId(reloaded) == kFixtureClassId);
    CHECK(reloaded.value("parameterCount", std::int64_t{-1}) == 2);
    CHECK(loggedSetupCalls(1).at("calls") == reloaded.at("setupCalls"));
}

TEST_CASE("KrateDemoHost_PicksClassById", "[krate-demo][host][load]")
{
    using namespace Krate::DemoHost::Test;

    // Declared before the session, so the factory outlives every instance the session creates from it.
    TestDoubleOptions options;
    options.classCount = 2;
    std::shared_ptr<TestDoubleHandle> handle;
    const VST3::Hosting::PluginFactory factory = makeTestDoubleFactory(options, handle);

    std::vector<std::string> audioClassIds;
    for (const VST3::Hosting::ClassInfo& info : factory.classInfos()) {
        if (info.category() == kVstAudioEffectClass)
            audioClassIds.push_back(info.ID().toString());
    }
    REQUIRE(audioClassIds.size() == 2);

    HostSessionFixture fx("PicksClassById");

    // Two audio-module classes and no classId: class_not_found naming both, nothing created.
    {
        auto outcome = HostTestAccess::loadFromFactory(fx.app(), factory, std::nullopt);
        REQUIRE_FALSE(outcome.ok());
        const auto& outcomeError = requireValue(outcome.error);
        CHECK(outcomeError.name == HostErrorName::ClassNotFound);
        for (const std::string& id : audioClassIds) {
            INFO("class " << id << " in message: " << outcomeError.message);
            CHECK(outcomeError.message.find(id) != std::string::npos);
        }
        const HostReply listed = fx.request("plugin.listParameters");
        REQUIRE(listed.error.has_value());
        CHECK(errorName(*listed.error) == "no_plugin_loaded");
    }

    // Each ID loads that class.
    for (const std::string& id : audioClassIds) {
        INFO("class " << id);
        auto outcome = HostTestAccess::loadFromFactory(fx.app(), factory, id);
        REQUIRE(outcome.ok());
        CHECK(loadedClassId(*outcome.value) == id);
        fx.call("plugin.unload");
    }

    // An ID the factory does not hold: class_not_found.
    {
        auto outcome = HostTestAccess::loadFromFactory(fx.app(), factory, std::string{"0123456789ABCDEF0123456789ABCDEF"});
        REQUIRE_FALSE(outcome.ok());
        const auto& outcomeError = requireValue(outcome.error);
        CHECK(outcomeError.name == HostErrorName::ClassNotFound);
    }
}

TEST_CASE("KrateDemoHost_HoldsOneInstance", "[krate-demo][host][load]")
{
    HostSessionFixture fx("HoldsOneInstance");
    const nlohmann::json first = fx.loadFixture();
    REQUIRE(loadedClassId(first) == kFixtureClassId);

    // A second plugin.load while one is loaded: plugin_already_loaded (FR-006).
    const HostReply second = fx.request("plugin.load", {{"path", utf8(fixtureBundlePath())}});
    CHECK_FALSE(second.result.has_value());
    const auto& secondError = requireValue(second.error);
    CHECK(secondError.value("code", 0) == Krate::DemoHost::codeOf(HostErrorName::PluginAlreadyLoaded));
    CHECK(errorName(secondError) == "plugin_already_loaded");

    // The loaded instance still answers.
    const nlohmann::json got = fx.call("param.get", {{"id", kGainId}});
    CHECK(got.value("id", std::int64_t{-1}) == kGainId);
    CHECK(got.contains("value"));

    // After plugin.unload a load succeeds.
    fx.call("plugin.unload");
    const nlohmann::json again = fx.loadFixture();
    CHECK(loadedClassId(again) == kFixtureClassId);
}
