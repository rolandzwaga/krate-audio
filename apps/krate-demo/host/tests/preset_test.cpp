// Krate Demo host tests: preset.load (specs/krate-demo-phase5 tasks.md T026; plan §3.18, §7.1 row SC-012; spec
// FR-062). Red until G6 (T058 fills the fixture support, the host core and the test double), by assertion.
//
// Every preset is written into the case's temp dir with PresetFile::savePreset (vstpresetfile.h:177) over the loaded
// fixture component, on the host's UI thread; the foreign one carries the test double's audio-module class ID (DS15).
// Nothing is read from or written to a system preset folder.

#include "host_test_support.h"
#include "test_double_plugin.h"

// kGainId, kFixtureProcessorUID: fixture-plugin/src, a public include of krate_demo_fixture_core
#include "fixture_ids.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h" // kVstAudioEffectClass
#include "public.sdk/source/vst/vstpresetfile.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using nlohmann::json;

constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr std::uint64_t kChangeBlocks = 64; // 16384 samples: covers every "changes" entry below
constexpr Steinberg::Vst::ParamID kGain = Krate::DemoFixture::kGainId;
constexpr double kChangedGain = 0.55;
constexpr int kPresetRefusedCode = -32017; // errors.h: PresetRefused

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

void loadFixture(HostSessionFixture& fx)
{
    REQUIRE(fx.loadFixture().contains("classInfo"));
}

// Polls process.stats until run `run` has processed `blocks` blocks (a safety guard, no time bar).
bool waitForBlocks(HostSessionFixture& fx, std::uint64_t run, std::uint64_t blocks)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{30};
    while (std::chrono::steady_clock::now() < deadline) {
        const json stats = fx.call("process.stats");
        if (stats.at("run").get<std::uint64_t>() == run && stats.at("blocks").get<std::uint64_t>() >= blocks)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return false;
}

// One unpaced run that sets the fixture's gain to kChangedGain and plays a note, so the component state differs from
// the defaults.
void runChanges(HostSessionFixture& fx)
{
    fx.call("process.configure", {{"sampleRate", kSampleRate},
                                  {"blockSize", kBlockSize},
                                  {"pacing", "unpaced"},
                                  {"wavRingBlocks", 8192}});
    json entries = json::array();
    entries.push_back({{"sample", 256},
                       {"kind", "param"},
                       {"id", kGain},
                       {"value", kChangedGain},
                       {"transition", 0}});
    entries.push_back({{"sample", 512}, {"kind", "noteOn"}, {"channel", 0}, {"note", 64}, {"velocity", 80}});
    entries.push_back({{"sample", 12800}, {"kind", "noteOff"}, {"channel", 0}, {"note", 64}});
    const json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(upload.at("accepted").get<std::size_t>() == entries.size());
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("changes.wav"))}, {"startSample", 0}});
    REQUIRE(waitForBlocks(fx, started.at("run").get<std::uint64_t>(), kChangeBlocks));
    fx.call("process.stop");
}

// PresetFile::savePreset (vstpresetfile.h:177) over the loaded component with header class `classId`, on the host's
// UI thread.
bool savePresetFromLive(HostSessionFixture& fx, const std::filesystem::path& file, const Steinberg::FUID& classId)
{
    auto done = std::make_shared<std::promise<bool>>();
    std::future<bool> saved = done->get_future();
    HostApp& app = fx.app();
    const std::string name = file.string();
    HostTestAccess::postToUi(app, [&app, done, name, classId] {
        bool ok = false;
        if (Steinberg::Vst::IComponent* component = HostTestAccess::component(app); component != nullptr) {
            if (Steinberg::IBStream* stream = Steinberg::Vst::FileStream::open(name.c_str(), "wb"); stream != nullptr) {
                ok = Steinberg::Vst::PresetFile::savePreset(stream, classId, component);
                stream->release();
            }
        }
        done->set_value(ok);
    });
    if (saved.wait_for(std::chrono::seconds{30}) != std::future_status::ready)
        return false;
    return saved.get();
}

// The test double's audio-module class ID (DS15), read from its factory.
std::optional<Steinberg::FUID> testDoubleAudioClassId()
{
    std::shared_ptr<Krate::DemoHost::Test::TestDoubleHandle> handle;
    const VST3::Hosting::PluginFactory factory =
        Krate::DemoHost::Test::makeTestDoubleFactory(Krate::DemoHost::Test::TestDoubleOptions{}, handle);
    for (const auto& info : factory.classInfos()) {
        if (info.category() == kVstAudioEffectClass)
            return Steinberg::FUID::fromTUID(info.ID().data());
    }
    return std::nullopt;
}

std::string componentOf(const json& state)
{
    return state.at("component").at("base64").get<std::string>();
}

std::string controllerOf(const json& state)
{
    return state.at("controller").at("base64").get<std::string>();
}

void requirePresetRefused(const HostReply& reply, std::string_view reason)
{
    REQUIRE_FALSE(reply.result.has_value());
    const auto& replyError = requireValue(reply.error);
    CHECK(replyError.at("code").get<int>() == kPresetRefusedCode);
    CHECK(replyError.at("data").at("name").get<std::string>() == "preset_refused");
    CHECK(replyError.at("data").at("reason").get<std::string>() == reason);
}

// Closes the handle a case holds open with share mode 0, also when a REQUIRE leaves the scope.
class ExclusiveFile {
public:
    explicit ExclusiveFile(const std::filesystem::path& file)
        : handle_(CreateFileW(file.c_str(), GENERIC_READ, 0 /* share mode */, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr))
    {
    }
    ~ExclusiveFile()
    {
        if (handle_ != INVALID_HANDLE_VALUE)
            CloseHandle(handle_);
    }
    ExclusiveFile(const ExclusiveFile&) = delete;
    ExclusiveFile& operator=(const ExclusiveFile&) = delete;
    ExclusiveFile(ExclusiveFile&&) = delete;
    ExclusiveFile& operator=(ExclusiveFile&&) = delete;

    [[nodiscard]] bool held() const noexcept { return handle_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE handle_;
};

} // namespace

// SC-012 gate, FR-062: a fixture preset written with savePreset loads and reads back.
TEST_CASE("KrateDemoHost_LoadsFixturePreset", "[krate-demo][host][preset]")
{
    HostSessionFixture fx("KrateDemoHost_LoadsFixturePreset");
    loadFixture(fx);
    const json defaults = fx.call("state.capture");

    runChanges(fx);
    const json changed = fx.call("state.capture");
    REQUIRE(componentOf(changed) != componentOf(defaults));

    const std::filesystem::path preset = fx.path("fixture.vstpreset");
    REQUIRE(savePresetFromLive(fx, preset, Krate::DemoFixture::kFixtureProcessorUID));

    const json reset = fx.call("state.reset");
    REQUIRE(componentOf(reset) == componentOf(defaults));

    CHECK(fx.call("preset.load", {{"path", utf8(preset)}}).at("loaded").get<bool>());
    const json readBack = fx.call("state.capture");
    CHECK(componentOf(readBack) == componentOf(changed));
    CHECK(readBack.at("component").at("sha256") == changed.at("component").at("sha256"));
    // loadPreset also hands the component state to the controller (vstpresetfile.cpp:145-148).
    const json gain = fx.call("param.get", {{"id", kGain}});
    CHECK(std::abs(gain.at("value").get<double>() - kChangedGain) <= 1e-6);
}

// SC-012 gate, FR-062: foreign class, not a .vstpreset, missing, unreadable and a broken chunk list are each refused
// preset_refused with their reason, and the state bytes are unchanged after every refusal; the same file, once
// released, loads.
TEST_CASE("KrateDemoHost_RefusesForeignPreset", "[krate-demo][host][preset]")
{
    const std::optional<Steinberg::FUID> doubleClass = testDoubleAudioClassId();
    REQUIRE(doubleClass.has_value());
    REQUIRE(*doubleClass != Krate::DemoFixture::kFixtureProcessorUID);

    HostSessionFixture fx("KrateDemoHost_RefusesForeignPreset");
    loadFixture(fx);
    const json defaults = fx.call("state.capture");

    // Both presets hold the default state; the session then moves away from it, so a refusal that loaded anything
    // would show in the bytes.
    const std::filesystem::path valid = fx.path("valid.vstpreset");
    const std::filesystem::path foreign = fx.path("foreign.vstpreset");
    REQUIRE(savePresetFromLive(fx, valid, Krate::DemoFixture::kFixtureProcessorUID));
    REQUIRE(savePresetFromLive(fx, foreign, *doubleClass));

    runChanges(fx);
    const json current = fx.call("state.capture");
    REQUIRE(componentOf(current) != componentOf(defaults));

    const auto requireUnchanged = [&fx, &current] {
        const json now = fx.call("state.capture");
        CHECK(componentOf(now) == componentOf(current));
        CHECK(controllerOf(now) == controllerOf(current));
    };

    requirePresetRefused(fx.request("preset.load", {{"path", utf8(foreign)}}), "foreign_class");
    requireUnchanged();

    const std::filesystem::path text = fx.path("preset.txt");
    std::filesystem::copy_file(valid, text, std::filesystem::copy_options::overwrite_existing);
    requirePresetRefused(fx.request("preset.load", {{"path", utf8(text)}}), "not_vstpreset");
    requireUnchanged();

    const std::filesystem::path missing = fx.path("absent.vstpreset");
    REQUIRE_FALSE(std::filesystem::exists(missing));
    requirePresetRefused(fx.request("preset.load", {{"path", utf8(missing)}}), "missing");
    requireUnchanged();

    {
        // fopen fails on a file held with share mode 0 while GetFileAttributesW still sees it (plan §3.18).
        const ExclusiveFile held(valid);
        REQUIRE(held.held());
        requirePresetRefused(fx.request("preset.load", {{"path", utf8(valid)}}), "unreadable");
    }
    requireUnchanged();

    // The chunk list sits at the end of the file (vstpresetfile.h:118 readChunkList); 16 bytes less no longer
    // reads.
    const std::filesystem::path truncated = fx.path("truncated.vstpreset");
    std::filesystem::copy_file(valid, truncated, std::filesystem::copy_options::overwrite_existing);
    const std::uintmax_t size = std::filesystem::file_size(truncated);
    REQUIRE(size > 16);
    std::filesystem::resize_file(truncated, size - 16);
    requirePresetRefused(fx.request("preset.load", {{"path", utf8(truncated)}}), "load_failed");
    requireUnchanged();

    // The file refused as unreadable loads once released: each refusal above came from its own cause.
    CHECK(fx.call("preset.load", {{"path", utf8(valid)}}).at("loaded").get<bool>());
    CHECK(componentOf(fx.call("state.capture")) == componentOf(defaults));
}

// FR-062: a preset whose component state was accepted but whose controller then refused leaves the state unchanged
// (the host restores what it captured before the first state call); the same file loads once the controller accepts.
TEST_CASE("KrateDemoHost_FailedPresetLeavesStateUnchanged", "[krate-demo][host][preset]")
{
    using Krate::DemoHost::Test::TestDoubleHandle;
    using Krate::DemoHost::Test::TestDoubleOptions;

    const std::optional<Steinberg::FUID> doubleClass = testDoubleAudioClassId();
    REQUIRE(doubleClass.has_value());

    HostSessionFixture fx("KrateDemoHost_FailedPresetLeavesStateUnchanged");
    TestDoubleOptions options;
    options.componentState = true;
    TestDoubleHandle& handle = fx.loadDouble(options);

    handle.setComponentValue(7);
    const std::filesystem::path preset = fx.path("double.vstpreset");
    REQUIRE(savePresetFromLive(fx, preset, *doubleClass));
    handle.setComponentValue(3);
    const json before = fx.call("state.capture");

    handle.failNextSetComponentState();
    requirePresetRefused(fx.request("preset.load", {{"path", utf8(preset)}}), "load_failed");
    const json after = fx.call("state.capture");
    CHECK(componentOf(after) == componentOf(before));
    CHECK(controllerOf(after) == controllerOf(before));

    CHECK(fx.call("preset.load", {{"path", utf8(preset)}}).at("loaded").get<bool>());
    CHECK(componentOf(fx.call("state.capture")) != componentOf(before));
}
