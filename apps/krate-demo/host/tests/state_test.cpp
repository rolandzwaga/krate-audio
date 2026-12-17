// Krate Demo host tests: state.capture / state.reset / state.apply (specs/krate-demo-phase5 tasks.md T026; plan §3.18,
// §7.1 rows SC-013, SC-014, SC-038; spec FR-063 to FR-066, DS4, DS5). Red until G6 (T058 fills the fixture support,
// the host core and the fixture's DS5 voice), by assertion.
//
// Renders are `unpaced`, 2 s at 48 kHz / 256 (375 blocks), of one schedule: a gain ramp and two notes of the fixture
// voice (DS5, plan §3.23). Two renders are compared by null depth (null_depth.h, never a digest), ≤ -80 dB.

#include "host_test_support.h"
#include "null_depth.h"

// kGainId, kFixtureProcessorUID: fixture-plugin/src, a public include of krate_demo_fixture_core
#include "fixture_ids.h"

#include "public.sdk/source/vst/vstpresetfile.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::nullDepthDb;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::WavInfo;
using nlohmann::json;

constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr std::uint64_t kRenderFrames = 96000; // 2 s at 48 kHz
constexpr std::uint64_t kRenderBlocks = kRenderFrames / static_cast<std::uint64_t>(kBlockSize); // 375
constexpr std::uint64_t kChangeBlocks = 64; // 16384 samples: covers every "changes" entry below
constexpr double kNullBarDb = -80.0;
constexpr float kAudiblePeak = 0.01f; // DS5 voice: 0.1 · velocity · gain (plan §3.23); guards a silence-vs-silence null
constexpr int kProcessingActiveCode = -32016; // errors.h: ProcessingActive

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

json paramEntry(std::int64_t sample, Steinberg::Vst::ParamID id, double value, int transition)
{
    return {{"sample", sample}, {"kind", "param"}, {"id", id}, {"value", value}, {"transition", transition}};
}

json noteOn(std::int64_t sample, int note, int velocity)
{
    return {{"sample", sample}, {"kind", "noteOn"}, {"channel", 0}, {"note", note}, {"velocity", velocity}};
}

json noteOff(std::int64_t sample, int note)
{
    return {{"sample", sample}, {"kind", "noteOff"}, {"channel", 0}, {"note", note}};
}

void sortBySample(json& entries)
{
    std::stable_sort(entries.begin(), entries.end(), [](const json& a, const json& b) {
        return a.at("sample").get<std::int64_t>() < b.at("sample").get<std::int64_t>();
    });
}

// The render schedule: note 60 from 2400 to 60000, a gain ramp 1.0 → 0.4 over [12000, 36000] (transition 0, PD7's
// step at block 256: 64 samples, plan.md:114-118, one point at exactly start + L), note 67 from 30000 to 84000.
json renderSchedule()
{
    constexpr std::int64_t kRampStart = 12000;
    constexpr std::int64_t kRampLength = 24000;
    constexpr std::int64_t kRampStep = 64;
    constexpr double kFrom = 1.0;
    constexpr double kTo = 0.4;

    json entries = json::array();
    entries.push_back(noteOn(2400, 60, 100));
    for (std::int64_t t = 0; t < kRampLength; t += kRampStep) {
        const double value = kFrom + ((kTo - kFrom) * static_cast<double>(t) / static_cast<double>(kRampLength));
        entries.push_back(paramEntry(kRampStart + t, Krate::DemoFixture::kGainId, value, 0));
    }
    entries.push_back(paramEntry(kRampStart + kRampLength, Krate::DemoFixture::kGainId, kTo, 0));
    entries.push_back(noteOn(30000, 67, 90));
    entries.push_back(noteOff(60000, 60));
    entries.push_back(noteOff(84000, 67));
    sortBySample(entries);
    return entries;
}

// A parameter change and a played note, all inside kChangeBlocks.
json changesSchedule(double gain, int note)
{
    json entries = json::array();
    entries.push_back(paramEntry(256, Krate::DemoFixture::kGainId, gain, 0));
    entries.push_back(noteOn(512, note, 80));
    entries.push_back(noteOff(12800, note));
    return entries;
}

void configureUnpaced(HostSessionFixture& fx)
{
    // wavRingBlocks well above the blocks an unpaced run renders before process.stop lands (each render REQUIREs 0
    // overflows).
    const json config = fx.call("process.configure", {{"sampleRate", kSampleRate},
                                                      {"blockSize", kBlockSize},
                                                      {"pacing", "unpaced"},
                                                      {"wavRingBlocks", 8192}});
    REQUIRE(config.at("sampleRate").get<int>() == kSampleRate);
    REQUIRE(config.at("blockSize").get<int>() == kBlockSize);
    REQUIRE(config.at("pacing").get<std::string>() == "unpaced");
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

// Uploads `entries` (absolute samples, startSample 0), runs at least `minBlocks` blocks and stops; the stop reply.
json runSchedule(HostSessionFixture& fx, const json& entries, std::string_view wavName, std::uint64_t minBlocks)
{
    configureUnpaced(fx);
    const json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(upload.at("accepted").get<std::size_t>() == entries.size());
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path(wavName))}, {"startSample", 0}});
    REQUIRE(waitForBlocks(fx, started.at("run").get<std::uint64_t>(), minBlocks));
    json stopped = fx.call("process.stop");
    REQUIRE(stopped.at("blocks").get<std::uint64_t>() >= minBlocks);
    return stopped;
}

float peakAbs(const WavInfo& wav)
{
    float peak = 0.0f;
    for (const float sample : wav.interleaved)
        peak = std::max(peak, std::abs(sample));
    return peak;
}

// The render schedule's first 2 s, as written to the WAV.
WavInfo renderTwoSeconds(HostSessionFixture& fx, std::string_view wavName)
{
    const json stopped = runSchedule(fx, renderSchedule(), wavName, kRenderBlocks);
    REQUIRE(stopped.at("wavRingOverflows").get<std::uint64_t>() == 0);
    WavInfo wav = readWav(fx.path(wavName));
    REQUIRE(wav.formatTag == 3);
    REQUIRE(wav.sampleRate == static_cast<std::uint32_t>(kSampleRate));
    REQUIRE(wav.channels == 2);
    REQUIRE(wav.frames >= kRenderFrames);
    REQUIRE(wav.interleaved.size() >= kRenderFrames * wav.channels);
    wav.interleaved.resize(static_cast<std::size_t>(kRenderFrames * wav.channels));
    wav.frames = kRenderFrames;
    return wav;
}

void loadFixture(HostSessionFixture& fx)
{
    REQUIRE(fx.loadFixture().contains("classInfo"));
}

std::string componentOf(const json& state)
{
    return state.at("component").at("base64").get<std::string>();
}

std::string controllerOf(const json& state)
{
    return state.at("controller").at("base64").get<std::string>();
}

void requireProcessingActive(const HostReply& reply)
{
    REQUIRE_FALSE(reply.result.has_value());
    const auto& replyError = requireValue(reply.error);
    CHECK(replyError.at("code").get<int>() == kProcessingActiveCode);
    CHECK(replyError.at("data").at("name").get<std::string>() == "processing_active");
}

// PresetFile::savePreset (vstpresetfile.h:177) over the loaded component, on the host's UI thread.
bool savePresetFromLive(HostSessionFixture& fx, const std::filesystem::path& file)
{
    auto done = std::make_shared<std::promise<bool>>();
    std::future<bool> saved = done->get_future();
    HostApp& app = fx.app();
    const std::string name = file.string();
    HostTestAccess::postToUi(app, [&app, done, name] {
        bool ok = false;
        if (Steinberg::Vst::IComponent* component = HostTestAccess::component(app); component != nullptr) {
            if (Steinberg::IBStream* stream = Steinberg::Vst::FileStream::open(name.c_str(), "wb"); stream != nullptr) {
                ok = Steinberg::Vst::PresetFile::savePreset(stream, Krate::DemoFixture::kFixtureProcessorUID,
                                                            component);
                stream->release();
            }
        }
        done->set_value(ok);
    });
    if (saved.wait_for(std::chrono::seconds{30}) != std::future_status::ready)
        return false;
    return saved.get();
}

} // namespace

// SC-013, FR-065: change parameters, load a preset, play notes; state.reset gives back the initial component bytes, and
// a 2 s render after it nulls against a fresh session's render of the same schedule.
TEST_CASE("KrateDemoHost_ResetRestoresDefaults", "[krate-demo][host][state]")
{
    WavInfo afterReset;
    {
        HostSessionFixture fx("KrateDemoHost_ResetRestoresDefaults_A");
        loadFixture(fx);
        const json initial = fx.call("state.capture");

        runSchedule(fx, changesSchedule(0.55, 64), "changes-a.wav", kChangeBlocks);
        const std::filesystem::path preset = fx.path("changed.vstpreset");
        REQUIRE(savePresetFromLive(fx, preset));
        runSchedule(fx, changesSchedule(0.2, 65), "changes-b.wav", kChangeBlocks);
        CHECK(fx.call("preset.load", {{"path", utf8(preset)}}).at("loaded").get<bool>());
        json notesOnly = json::array({noteOn(256, 72, 100), noteOff(12800, 72)});
        runSchedule(fx, notesOnly, "notes.wav", kChangeBlocks);
        REQUIRE(componentOf(fx.call("state.capture")) != componentOf(initial));

        const json reset = fx.call("state.reset");
        CHECK(componentOf(reset) == componentOf(initial));
        CHECK(reset.at("component").at("sha256") == initial.at("component").at("sha256"));
        CHECK_FALSE(reset.at("editorReopened").get<bool>());
        CHECK(componentOf(fx.call("state.capture")) == componentOf(initial));

        afterReset = renderTwoSeconds(fx, "after-reset.wav");
    }

    WavInfo fresh;
    {
        HostSessionFixture fx("KrateDemoHost_ResetRestoresDefaults_B");
        loadFixture(fx);
        fresh = renderTwoSeconds(fx, "fresh.wav");
    }

    CHECK(peakAbs(fresh) > kAudiblePeak);
    CHECK(nullDepthDb(fresh, afterReset) <= kNullBarDb);
}

// SC-014, FR-063, FR-064: a state S captured after changes, applied in a second session, reads back byte for byte;
// renders of one schedule after state.apply S in two sessions null.
TEST_CASE("KrateDemoHost_ApplyRestoresState", "[krate-demo][host][state]")
{
    json captured;
    {
        HostSessionFixture fx("KrateDemoHost_ApplyRestoresState_S");
        loadFixture(fx);
        const json initial = fx.call("state.capture");
        runSchedule(fx, changesSchedule(0.55, 64), "changes.wav", kChangeBlocks);
        captured = fx.call("state.capture");
        REQUIRE(componentOf(captured) != componentOf(initial));
    }
    const json applyParams = {{"component", componentOf(captured)}, {"controller", controllerOf(captured)}};

    std::array<WavInfo, 2> renders;
    for (std::size_t session = 0; session < renders.size(); ++session) {
        HostSessionFixture fx("KrateDemoHost_ApplyRestoresState_" + std::to_string(session + 1));
        loadFixture(fx);
        const json applied = fx.call("state.apply", applyParams);
        CHECK(componentOf(applied) == componentOf(captured));
        CHECK(controllerOf(applied) == controllerOf(captured));
        CHECK(applied.at("component").at("sha256") == captured.at("component").at("sha256"));
        CHECK(applied.at("component").at("bytes") == captured.at("component").at("bytes"));
        CHECK(applied.at("controller").at("bytes") == captured.at("controller").at("bytes"));
        CHECK_FALSE(applied.at("editorReopened").get<bool>());
        const json readBack = fx.call("state.capture");
        CHECK(componentOf(readBack) == componentOf(captured));
        CHECK(controllerOf(readBack) == controllerOf(captured));

        renders[session] = renderTwoSeconds(fx, "after-apply.wav");
    }

    CHECK(peakAbs(renders[0]) > kAudiblePeak);
    CHECK(nullDepthDb(renders[0], renders[1]) <= kNullBarDb);
}

// SC-038, FR-066: while a run processes, state.reset and state.apply are refused processing_active and the state bytes
// are unchanged; after process.stop both succeed.
TEST_CASE("KrateDemoHost_RefusesStateWhileProcessing", "[krate-demo][host][state]")
{
    HostSessionFixture fx("KrateDemoHost_RefusesStateWhileProcessing");
    loadFixture(fx);
    // The session moves away from the defaults first, and the refused apply carries the defaults: a reset or an apply
    // that ran despite the refusal would show in the bytes.
    const json defaults = fx.call("state.capture");
    runSchedule(fx, changesSchedule(0.55, 64), "changes.wav", kChangeBlocks);
    const json before = fx.call("state.capture");
    REQUIRE(componentOf(before) != componentOf(defaults));
    const json applyDefaults = {{"component", componentOf(defaults)}, {"controller", controllerOf(defaults)}};
    const json applyBefore = {{"component", componentOf(before)}, {"controller", controllerOf(before)}};

    // Realtime: the run lasts as long as the requests below take, and writes no large WAV.
    fx.call("process.configure", {{"pacing", "realtime"}});
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    REQUIRE(waitForBlocks(fx, started.at("run").get<std::uint64_t>(), 2));

    requireProcessingActive(fx.request("state.reset"));
    requireProcessingActive(fx.request("state.apply", applyDefaults));

    const json during = fx.call("state.capture");
    CHECK(componentOf(during) == componentOf(before));
    CHECK(controllerOf(during) == controllerOf(before));
    CHECK(fx.call("process.stats").at("processing").get<bool>());

    fx.call("process.stop");

    const json reset = fx.call("state.reset");
    CHECK(componentOf(reset) == componentOf(defaults));
    const json applied = fx.call("state.apply", applyBefore);
    CHECK(componentOf(applied) == componentOf(before));
    CHECK(controllerOf(applied) == controllerOf(before));
}
