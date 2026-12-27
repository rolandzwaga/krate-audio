// Krate Demo host tests: the hidden Profundum cases (specs/krate-demo-phase5 tasks.md T031; plan §7.1 "Hidden and timing
// cases", §6 rule 1; spec FR-122 and the Profundum halves of SC-001, SC-003, SC-004, SC-005, SC-010, SC-011, SC-012,
// SC-013, SC-014). Tags [.][krate-demo-host-profundum]: no gate runs them (every gate filter ends ~[.]); lane P5 runs
// them (specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs) with KRATE_DEMO_PROFUNDUM_VST3 naming the build-tree
// bundle; HostSessionFixture::loadProfundum loads that explicit path only, never a system VST3 folder.
// KrateDemoHostProfundum_Controllers is SC-017 of specs/krate-demo-phase25; lane B25 runs it in the same way
// (specs/krate-demo-phase25/evidence/lane-b25-build.mjs).
//
// Every case holds plan §6 rule 1 for its whole life through ProfundumSettingsScope, declared before every
// HostSessionFixture of the case: APPDATA (ScopedSettingsDirRedirect) and USERPROFILE (ScopedUserProfile) both name one
// temp directory, seedProductSettings writes Krate Audio/Profundum/update_state.json there before plugin.load, and the
// scope's destructor, which runs after every session of the case has shut down, CHECKs that the seed still has the same
// SHA-256 and the same last_check_epoch: an update check that ran (and could have opened a connection) is a failure.
//
// Plugin-specific facts are test data in this file only (tasks.md rule 6): the class ID and parameter count of P1-01
// (specs/krate-demo/probes/results.md:32), the ParamID oracle data/profundum-parameter-ids.json (derived from
// plugins/profundum/src/plugin_ids.h:132-250, see data/profundum-parameter-ids.md), the IDs SC-003 and SC-005 name, and
// the preset files, read from the repo tree (never from %PROGRAMDATA%). Null depth goes through null_depth.h, never a
// digest of float samples (tasks.md rule 10).

#include "host_test_support.h"
#include "null_depth.h"
#include "scoped_user_profile.h"

#include "fixture_test_optional.h"
#include "session_env.h"

#include "pluginterfaces/base/funknown.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::Test::requireValue;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::WavInfo;
using json = nlohmann::json;
using namespace std::chrono_literals;

// ------------------------------------------------------------------------------
// Test data (plugin-specific facts live here, never in host code)
// ------------------------------------------------------------------------------

constexpr std::string_view kProfundumName = "Profundum";                         // the settings folder (plan §6 rule 1)
constexpr std::string_view kProfundumClassId = "94C64960F7E844BEB439A0F395AF84C9"; // spec SC-001; results.md:32
constexpr std::size_t kProfundumParameterCount = 95;                             // P1-01, results.md:32
constexpr std::uint32_t kEditTargetId = 1001;   // kIsList only, not kCanAutomate (morph_params.h:283-285)
constexpr std::uint32_t kMacroWeightId = 100;   // plugin_ids.h:143
constexpr std::uint32_t kMorphPositionId = 105; // plugin_ids.h:148
constexpr std::uint32_t kAbsentId = 1012;       // kNumRoutedIds (plugin_ids.h:250): a sentinel, not a parameter
constexpr std::uint32_t kFirstHiddenId = 4;     // 4 to 7 are hidden (spec SC-003; performance_params.h:65)
constexpr std::uint32_t kLastHiddenId = 7;
constexpr std::string_view kOracleFile = "apps/krate-demo/host/tests/data/profundum-parameter-ids.json";
constexpr std::string_view kBedrockPreset = "plugins/profundum/resources/presets/Sub/Bedrock.vstpreset";      // P1-10
constexpr std::string_view kMorphSpanPreset = "plugins/profundum/resources/presets/Harmonic/Morph Span.vstpreset"; // P1-10
constexpr std::string_view kMembrumPreset =
    "plugins/membrum/resources/presets/Kit Presets/Acoustic/Acoustic Studio Kit.vstpreset"; // tasks.md T031

constexpr std::int64_t kSampleRate = 48000;
constexpr std::int64_t kBlockSize = 256;
constexpr double kReadbackTolerance = 1e-6;    // spec SC-004, SC-012
constexpr double kNullBarDb = -80.0;           // spec SC-010, SC-013, SC-014
constexpr double kSilenceRms = 1e-5;           // -100 dBFS (spec SC-011)
constexpr double kAudibleRms = 1e-3;           // -60 dBFS: a render that is to be compared is not silence
constexpr std::int64_t kSilenceWindowFrames = 4800; // 100 ms at 48 kHz (spec SC-011)
constexpr std::uint64_t kTwoSecondBlocks = 375;     // ceil(2 s · 48000 / 256)
constexpr std::uint64_t kThreeSecondBlocks = 563;   // ceil(3 s · 48000 / 256)
constexpr std::uint64_t kHalfSecondBlocks = 94;     // ceil(0.5 s · 48000 / 256)

// The four controllers Profundum maps, each to one parameter on every channel (plugins/profundum/src/controller/
// controller.cpp, getMidiControllerAssignment; plugin_ids.h:137-140; defaults: performance_params.h,
// registerPerformanceParams), with the one entry of each that specs/krate-demo-phase25 SC-017 sends.
struct ProfundumController {
    std::string_view kind;
    Krate::DemoHost::ControllerLogKind logKind;
    std::int16_t controller; // -1: the kind has no controller number
    std::uint32_t id;
    std::int32_t defaultNumber;
    double defaultValue;
    std::int64_t sample; // of the entry; not on a block start
    std::int16_t channel;
    std::int32_t number; // away from the default
};
constexpr std::array<ProfundumController, 4> kProfundumControllers{{
    {.kind = "pitchBend", .logKind = Krate::DemoHost::ControllerLogKind::PitchBend, .controller = -1, .id = 4,
     .defaultNumber = 8192, .defaultValue = 0.5, .sample = 4801, .channel = 0, .number = 12288},
    {.kind = "controlChange", .logKind = Krate::DemoHost::ControllerLogKind::ControlChange, .controller = 1, .id = 6,
     .defaultNumber = 0, .defaultValue = 0.0, .sample = 9599, .channel = 3, .number = 100},
    {.kind = "controlChange", .logKind = Krate::DemoHost::ControllerLogKind::ControlChange, .controller = 64, .id = 5,
     .defaultNumber = 0, .defaultValue = 0.0, .sample = 14455, .channel = 9, .number = 127},
    {.kind = "channelPressure", .logKind = Krate::DemoHost::ControllerLogKind::ChannelPressure, .controller = -1,
     .id = 7, .defaultNumber = 0, .defaultValue = 0.0, .sample = 19300, .channel = 15, .number = 90},
}};
constexpr std::int16_t kProfundumMidiChannels = 16;

// The note and the pedal of SC-017's second half.
constexpr std::int64_t kPedalNoteOn = 4800;
constexpr std::int64_t kPedalNoteOff = 52800;
constexpr std::int64_t kPedalUp = 144000;

// ------------------------------------------------------------------------------
// Plan §6 rule 1: the settings redirect, the seed, and the teardown check of the seed
// ------------------------------------------------------------------------------

[[nodiscard]] std::optional<std::string> profundumFileSha(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open())
        return std::nullopt;
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return Krate::DemoHost::sha256Hex(std::as_bytes(std::span<const char>(bytes)));
}

[[nodiscard]] std::optional<std::int64_t> profundumSeedEpoch(const std::filesystem::path& file)
{
    std::ifstream in(file);
    if (!in.is_open())
        return std::nullopt;
    const json parsed = json::parse(in, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object())
        return std::nullopt;
    const auto it = parsed.find("last_check_epoch");
    if (it == parsed.end() || !it->is_number_integer())
        return std::nullopt;
    return it->get<std::int64_t>();
}

// Declared first in every case, so it outlives every HostSessionFixture (and every settings thread they start).
class ProfundumSettingsScope {
public:
    ProfundumSettingsScope()
        : profile_(settings_.root()),
          seedFile_(settings_.root() / "Krate Audio" / std::string(kProfundumName) / "update_state.json")
    {
        Krate::DemoHost::Test::seedProductSettings(settings_.root(), kProfundumName, std::nullopt);
        seedSha_ = profundumFileSha(seedFile_).value_or(std::string{});
        seedEpoch_ = profundumSeedEpoch(seedFile_).value_or(-1);
        INFO("seed " << seedFile_.string());
        REQUIRE_FALSE(seedSha_.empty());
        REQUIRE(seedEpoch_ >= 0);
    }

    ~ProfundumSettingsScope()
    {
        // The seed unchanged: no update check ran (plan §6 rule 1).
        CHECK(profundumFileSha(seedFile_).value_or(std::string{}) == seedSha_);
        CHECK(profundumSeedEpoch(seedFile_).value_or(-1) == seedEpoch_);
    }

    ProfundumSettingsScope(const ProfundumSettingsScope&) = delete;
    ProfundumSettingsScope& operator=(const ProfundumSettingsScope&) = delete;
    ProfundumSettingsScope(ProfundumSettingsScope&&) = delete;
    ProfundumSettingsScope& operator=(ProfundumSettingsScope&&) = delete;

private:
    Krate::TestSupport::ScopedSettingsDirRedirect settings_; // APPDATA (tests/test_helpers/scoped_settings_dir.h:65)
    Krate::DemoHost::Test::ScopedUserProfile profile_;       // USERPROFILE, the same directory
    std::filesystem::path seedFile_;
    std::string seedSha_;
    std::int64_t seedEpoch_ = -1;
};

// ------------------------------------------------------------------------------
// Small readers
// ------------------------------------------------------------------------------

[[nodiscard]] std::filesystem::path profundumRepoPath(std::string_view relative)
{
    return std::filesystem::path(KRATE_DEMO_REPO_ROOT) / std::filesystem::path(relative);
}

[[nodiscard]] std::string profundumUpper(std::string text)
{
    std::ranges::transform(text, text.begin(),
                           [](char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c; });
    return text;
}

// 64-bit protocol values travel as integers or decimal strings (plan §3.5).
[[nodiscard]] std::int64_t profundumInt(const json& value)
{
    if (value.is_number_integer())
        return value.get<std::int64_t>();
    if (value.is_string()) {
        const auto& text = value.get_ref<const std::string&>();
        std::int64_t out = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
        if (ec == std::errc{} && end == text.data() + text.size())
            return out;
    }
    FAIL("not an integer: " << value.dump());
    return 0;
}

[[nodiscard]] std::string profundumErrorName(const HostReply& reply)
{
    if (!reply.error.has_value())
        return "<no error>";
    const json& error = *reply.error;
    const auto data = error.find("data");
    if (data == error.end() || !data->is_object())
        return "<no data>";
    const auto name = data->find("name");
    return (name != data->end() && name->is_string()) ? name->get<std::string>() : std::string("<no name>");
}

[[nodiscard]] std::string profundumErrorPath(const HostReply& reply)
{
    if (!reply.error.has_value())
        return {};
    const json& error = *reply.error;
    const auto data = error.find("data");
    if (data == error.end() || !data->is_object())
        return {};
    const auto path = data->find("path");
    return (path != data->end() && path->is_string()) ? path->get<std::string>() : std::string{};
}

// A notification as HostSessionFixture::notifications returns it: the params object, whole message or not.
[[nodiscard]] json profundumParamsOf(const json& notification)
{
    const auto params = notification.find("params");
    return (params != notification.end() && params->is_object()) ? *params : notification;
}

[[nodiscard]] json profundumDump(HostSessionFixture& host)
{
    json reply = host.call("plugin.listParameters");
    REQUIRE(reply.contains("parameters"));
    REQUIRE(reply["parameters"].is_array());
    return reply["parameters"];
}

[[nodiscard]] const json* profundumEntry(const json& dump, std::uint32_t id)
{
    for (const json& entry : dump)
        if (entry.at("id").get<std::uint32_t>() == id)
            return &entry;
    return nullptr;
}

[[nodiscard]] double profundumNearestStep(double value, std::int32_t stepCount)
{
    if (stepCount < 1)
        return value;
    const double steps = static_cast<double>(stepCount);
    return static_cast<double>(std::llround(value * steps)) / steps;
}

// Continuous: within 1e-6. Stepped: the exact step (the same step index), and within 1e-6 of it (spec SC-004).
[[nodiscard]] bool profundumMatches(double value, double target, std::int32_t stepCount)
{
    if (stepCount >= 1) {
        const double steps = static_cast<double>(stepCount);
        if (std::llround(value * steps) != std::llround(target * steps))
            return false;
    }
    return std::abs(value - target) <= kReadbackTolerance;
}

[[nodiscard]] double profundumGet(HostSessionFixture& host, std::uint32_t id)
{
    const json reply = host.call("param.get", {{"id", id}});
    return reply.at("value").get<double>();
}

[[nodiscard]] bool profundumWaitForBlock(HostSessionFixture& host, std::uint64_t target)
{
    // Guard: twice the real time the blocks take at 48 kHz / 256, plus 10 s (a safety stop, not a measurement).
    const auto guard = std::chrono::milliseconds(
        static_cast<std::int64_t>(target) * kBlockSize * 2000 / kSampleRate + 10000);
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (host.audioBlock() < target) {
        if (std::chrono::steady_clock::now() > deadline)
            return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

// The audio log records the writer drained, read again until two reads 50 ms apart hold the same count (the writer
// drains every 1 ms, plan §3.10), at most 2 s.
[[nodiscard]] std::vector<AudioLogRecord> profundumSettledRecords(HostSessionFixture& host)
{
    std::vector<AudioLogRecord> records = HostTestAccess::deliveryRecords(host.app());
    for (int i = 0; i < 40; ++i) {
        std::this_thread::sleep_for(50ms);
        std::vector<AudioLogRecord> again = HostTestAccess::deliveryRecords(host.app());
        if (again.size() == records.size())
            return again;
        records = std::move(again);
    }
    return records;
}

// Delivery as compared between two sessions: every applied param point and note event, with its scheduled and applied
// samples (plan §3.10 kinds apply_param, apply_event).
struct ProfundumDelivery {
    std::uint32_t kind = 0;
    std::int64_t scheduled = 0;
    std::int64_t applied = 0;
    std::int32_t offset = 0;
    std::uint32_t id = 0;
    double value = 0.0;
    std::uint32_t uploadId = 0;
    std::uint32_t transition = 0;
    bool operator==(const ProfundumDelivery&) const = default;
};

[[nodiscard]] std::vector<ProfundumDelivery> profundumDeliveries(const std::vector<AudioLogRecord>& records)
{
    std::vector<ProfundumDelivery> out;
    for (const AudioLogRecord& r : records) {
        if (r.kind != Krate::DemoHost::kAudioLogApplyParam && r.kind != Krate::DemoHost::kAudioLogApplyNoteOn &&
            r.kind != Krate::DemoHost::kAudioLogApplyNoteOff)
            continue;
        out.push_back(ProfundumDelivery{.kind = r.kind,
                                        .scheduled = r.a,
                                        .applied = r.b,
                                        .offset = r.offset,
                                        .id = r.id,
                                        .value = r.v,
                                        .uploadId = r.uploadId,
                                        .transition = r.transition});
    }
    return out;
}

[[nodiscard]] double profundumRms(const WavInfo& wav, std::size_t channel, std::int64_t firstFrame, std::int64_t frames)
{
    const std::size_t channels = wav.channels;
    if (channels == 0 || channel >= channels || firstFrame < 0 || frames <= 0)
        return 1.0; // a window that cannot be read is never "silent"
    const auto first = static_cast<std::size_t>(firstFrame);
    const auto count = static_cast<std::size_t>(frames);
    if ((first + count) * channels > wav.interleaved.size())
        return 1.0;
    double sum = 0.0;
    for (std::size_t f = first; f < first + count; ++f) {
        const double x = wav.interleaved[(f * channels) + channel];
        sum += x * x;
    }
    return std::sqrt(sum / static_cast<double>(count));
}

[[nodiscard]] double profundumWholeRms(const WavInfo& wav)
{
    double worst = 0.0;
    const auto frames = wav.channels == 0 ? std::int64_t{0}
                                          : static_cast<std::int64_t>(wav.interleaved.size() / wav.channels);
    for (std::size_t c = 0; c < wav.channels; ++c)
        worst = std::max(worst, profundumRms(wav, c, 0, frames));
    return worst;
}

// ------------------------------------------------------------------------------
// Schedules and runs
// ------------------------------------------------------------------------------

void profundumConfigure(HostSessionFixture& host)
{
    // Realtime is the mode recorded runs use (DS6). tailBlocks 0: each case waits for the frames it reads itself.
    (void)host.call("process.configure", {{"sampleRate", kSampleRate},
                                          {"blockSize", kBlockSize},
                                          {"channels", "stereo"},
                                          {"pacing", "realtime"},
                                          {"tailBlocks", 0}});
}

[[nodiscard]] json profundumNote(std::int64_t sample, const char* kind, int note, int velocity)
{
    return {{"sample", sample}, {"kind", kind}, {"channel", 0}, {"note", note}, {"velocity", velocity}};
}

// One schedule, test data: note 36 alone, then a 40 + 43 chord; a 500 ms MacroWeight ramp 0.2 -> 0.8 at PD7's
// 64-sample step for 256-sample blocks (plan PD7: first point at the start, one at exactly start + L with the target);
// an immediate MorphPosition set. Sorted by sample; entries of one sample keep this order.
[[nodiscard]] json profundumRenderEntries()
{
    std::vector<json> entries;
    entries.push_back(profundumNote(4800, "noteOn", 36, 100));
    entries.push_back(profundumNote(24000, "noteOn", 40, 100));
    entries.push_back(profundumNote(24000, "noteOn", 43, 100));
    entries.push_back(profundumNote(52800, "noteOff", 36, 0));
    entries.push_back(profundumNote(72000, "noteOff", 40, 0));
    entries.push_back(profundumNote(72000, "noteOff", 43, 0));
    constexpr std::int64_t kRampStart = 9600;
    constexpr std::int64_t kRampLength = 24000; // 500 ms
    constexpr std::int64_t kRampStep = 64;      // PD7 at block 256
    for (std::int64_t s = 0; s <= kRampLength; s += kRampStep) {
        const double value = s == kRampLength
                                 ? 0.8
                                 : 0.2 + (0.6 * static_cast<double>(s) / static_cast<double>(kRampLength));
        entries.push_back({{"sample", kRampStart + s},
                           {"kind", "param"},
                           {"id", kMacroWeightId},
                           {"value", value},
                           {"transition", 0}});
    }
    entries.push_back(
        {{"sample", 30000}, {"kind", "param"}, {"id", kMorphPositionId}, {"value", 0.6}, {"transition", 1}});
    std::ranges::stable_sort(entries, [](const json& a, const json& b) {
        return a.at("sample").get<std::int64_t>() < b.at("sample").get<std::int64_t>();
    });
    return entries; // the converting constructor: a JSON array of the entries
}

[[nodiscard]] json profundumHeldNotes()
{
    return json::array({profundumNote(4800, "noteOn", 36, 100), profundumNote(4800, "noteOn", 40, 100),
                        profundumNote(4800, "noteOn", 43, 100)});
}

struct ProfundumRender {
    WavInfo wav;
    std::vector<ProfundumDelivery> deliveries;
    std::size_t uploaded = 0;
};

// configure; upload `entries` while stopped (queued for this start, FR-143; baseSample 0, absolute samples); start;
// wait for `blocks` blocks; stop; read the WAV and the delivery log.
[[nodiscard]] ProfundumRender profundumRender(HostSessionFixture& host, std::string_view wavName, std::uint64_t blocks,
                                              const json& entries)
{
    ProfundumRender out;
    profundumConfigure(host);
    if (!entries.empty()) {
        const json upload = host.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
        CHECK(upload.at("accepted").get<std::size_t>() == entries.size());
        out.uploaded = entries.size();
    }
    const std::filesystem::path wavPath = host.path(wavName);
    (void)host.call("process.start", {{"wavPath", wavPath.string()}});
    REQUIRE(profundumWaitForBlock(host, blocks));
    (void)host.call("process.stop");
    out.wav = Krate::DemoHost::Test::readWav(wavPath);
    out.deliveries = profundumDeliveries(profundumSettledRecords(host));
    return out;
}

// A controller by its MIDI name, as plugin.listParameters and schedule.upload both write it.
[[nodiscard]] json profundumControllerJson(const ProfundumController& c, std::int16_t channel)
{
    json out = {{"kind", std::string(c.kind)}, {"channel", channel}};
    if (c.controller >= 0)
        out["controller"] = c.controller;
    return out;
}

[[nodiscard]] json profundumSorted(json::array_t entries)
{
    std::ranges::sort(entries, [](const json& a, const json& b) { return a.dump() < b.dump(); });
    json sorted(std::move(entries)); // parentheses: braces would wrap the array in another array
    return sorted;
}

// The final schedule.applied of the session's only upload: the UI thread has mirrored every entry (FR-147).
[[nodiscard]] bool profundumWaitForFinal(const HostSessionFixture& host)
{
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline) {
        for (const json& n : host.notifications("schedule.applied"))
            if (profundumParamsOf(n).value("final", false))
                return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

struct ProfundumPedalRun {
    WavInfo wav;
    std::int64_t tailSamples = 0;
};

// Note 36 alone in a fresh session with the plugin's default state, with or without the pedal, rendered to the end of
// the last window SC-017 measures in it.
[[nodiscard]] ProfundumPedalRun profundumPedalRun(const char* caseName, bool pedal)
{
    HostSessionFixture host(caseName);
    ProfundumPedalRun out;
    const json load = host.loadProfundum();
    out.tailSamples = profundumInt(load.at("tailSamples"));
    REQUIRE(out.tailSamples >= 0);
    // The window that proves the held note ends before the pedal goes up.
    REQUIRE(kPedalNoteOff + out.tailSamples + kSilenceWindowFrames <= kPedalUp);

    const auto sustain = [](std::int64_t sample, int value) {
        return json{{"sample", sample}, {"kind", "controlChange"}, {"channel", 0}, {"controller", 64}, {"value", value}};
    };
    json entries = json::array();
    if (pedal)
        entries.push_back(sustain(0, 127));
    entries.push_back(profundumNote(kPedalNoteOn, "noteOn", 36, 100));
    entries.push_back(profundumNote(kPedalNoteOff, "noteOff", 36, 0));
    if (pedal)
        entries.push_back(sustain(kPedalUp, 0));

    const std::int64_t needFrames = (pedal ? kPedalUp : kPedalNoteOff) + out.tailSamples + kSilenceWindowFrames;
    const auto blocks = static_cast<std::uint64_t>((needFrames + kBlockSize - 1) / kBlockSize) + 2;
    out.wav = profundumRender(host, "pedal.wav", blocks, entries).wav;
    REQUIRE(out.wav.channels == 2);
    REQUIRE(std::cmp_greater_equal(out.wav.frames, needFrames));
    return out;
}

void profundumCheckLoadReply(const json& load)
{
    REQUIRE(load.contains("classInfo"));
    CHECK(profundumUpper(load["classInfo"].at("classId").get<std::string>()) == kProfundumClassId);
    CHECK(load.at("parameterCount").get<std::size_t>() == kProfundumParameterCount);
    REQUIRE(load.contains("setupCalls"));
    REQUIRE_FALSE(load["setupCalls"].empty());
    for (const json& call : load["setupCalls"]) {
        const auto name = call.at("call").get<std::string>();
        const auto result = call.at("result").get<std::int64_t>();
        INFO("setup call " << name << " result " << result);
        CHECK(call.at("thread").get<std::string>() == "ui");
        const bool ok = result == static_cast<std::int64_t>(Steinberg::kResultOk);
        const bool processingNotImplemented =
            name.find("setProcessing") != std::string::npos &&
            result == static_cast<std::int64_t>(Steinberg::kNotImplemented);
        CHECK((ok || processingNotImplemented));
    }
}

[[nodiscard]] json profundumCapture(HostSessionFixture& host)
{
    return host.call("state.capture");
}

[[nodiscard]] json profundumApply(HostSessionFixture& host, const json& captured)
{
    return host.call("state.apply", {{"component", captured.at("component").at("base64")},
                                     {"controller", captured.at("controller").at("base64")}});
}

// Every parameter's value from the live controller.
[[nodiscard]] std::map<std::uint32_t, double> profundumValues(HostSessionFixture& host, const json& dump)
{
    std::map<std::uint32_t, double> values;
    for (const json& entry : dump) {
        const auto id = entry.at("id").get<std::uint32_t>();
        values[id] = profundumGet(host, id);
    }
    return values;
}

// P1-10's criterion (spec SC-012): the live controller's values equal a fresh controller's readback of the captured
// state. state.apply recreates the instance (DS4), so the controller it reads back from is a fresh one.
void profundumCheckFreshReadback(HostSessionFixture& host, const json& dump)
{
    const auto live = profundumValues(host, dump);
    (void)profundumApply(host, profundumCapture(host));
    const auto fresh = profundumValues(host, dump);
    for (const auto& [id, value] : live) {
        INFO("parameter " << id << " live " << value << " fresh " << fresh.at(id));
        CHECK(std::abs(value - fresh.at(id)) <= kReadbackTolerance);
    }
}

void profundumExpectPresetRefused(HostSessionFixture& host, const std::filesystem::path& path, std::string_view reason)
{
    INFO("preset " << path.string() << " expected reason " << reason);
    const json before = profundumCapture(host);
    const HostReply reply = host.request("preset.load", {{"path", path.string()}});
    const json& error = requireValue(reply.error);
    CHECK(profundumErrorName(reply) == "preset_refused");
    CHECK(error.at("data").value("reason", std::string{}) == reason);
    const json after = profundumCapture(host);
    CHECK(after.at("component").at("base64") == before.at("component").at("base64"));
    CHECK(after.at("controller").at("base64") == before.at("controller").at("base64"));
}

} // namespace

// ==============================================================================
// SC-001 on Profundum: load by explicit build-tree path, setup calls on the UI thread, unload, load again
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_LoadsByExplicitPath", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_LoadsByExplicitPath");

    profundumCheckLoadReply(host.loadProfundum());

    const json unload = host.call("plugin.unload");
    REQUIRE(unload.contains("steps"));
    CHECK_FALSE(unload["steps"].empty());
    for (const json& step : unload["steps"])
        CHECK(step.at("thread").get<std::string>() == "ui");

    // The module was released: a second load of the same path succeeds.
    profundumCheckLoadReply(host.loadProfundum());
}

// ==============================================================================
// SC-003 on Profundum: the dump against the enum-derived oracle
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_DumpMatchesEnum", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_DumpMatchesEnum");
    (void)host.loadProfundum();

    std::ifstream oracleFile(profundumRepoPath(kOracleFile));
    REQUIRE(oracleFile.is_open());
    const json oracle = json::parse(oracleFile, nullptr, false);
    REQUIRE_FALSE(oracle.is_discarded());
    REQUIRE(oracle.at("schemaVersion").get<int>() == 1); // the oracle's own version check
    const auto expected = oracle.at("ids").get<std::vector<std::uint32_t>>();
    REQUIRE(expected.size() == kProfundumParameterCount);

    const json dump = profundumDump(host);
    std::map<std::uint32_t, int> seen;
    for (const json& entry : dump)
        ++seen[entry.at("id").get<std::uint32_t>()];

    // Every listed ID exactly once, and no other ID.
    for (const std::uint32_t id : expected) {
        INFO("expected ParamID " << id);
        const auto it = seen.find(id);
        CHECK((it != seen.end() && it->second == 1));
    }
    for (const auto& [id, count] : seen) {
        INFO("dumped ParamID " << id << " x" << count);
        CHECK(std::ranges::find(expected, id) != expected.end());
    }
    CHECK(dump.size() == expected.size());

    // Hidden parameters are listed and flagged (FR-030).
    for (std::uint32_t id = kFirstHiddenId; id <= kLastHiddenId; ++id) {
        INFO("hidden ParamID " << id);
        const json* entry = profundumEntry(dump, id);
        REQUIRE(entry != nullptr);
        CHECK(entry->at("isHidden").get<bool>());
    }
    const json* editTarget = profundumEntry(dump, kEditTargetId);
    REQUIRE(editTarget != nullptr);
    CHECK(editTarget->at("isList").get<bool>());
    CHECK_FALSE(editTarget->at("canAutomate").get<bool>());

    // 1 <= stepCount <= 256: stepCount + 1 strings, each the display string at i / stepCount. The independent reading:
    // set the step on the controller (param.set) and read its display string back (param.get, FR-032), a path that
    // does not go through the dump loop.
    std::size_t stepped = 0;
    for (const json& entry : dump) {
        const auto steps = entry.at("stepCount").get<std::int32_t>();
        if (steps < 1 || steps > 256)
            continue;
        const auto id = entry.at("id").get<std::uint32_t>();
        INFO("ParamID " << id << " stepCount " << steps);
        REQUIRE(entry.contains("valueStrings"));
        const json& strings = entry["valueStrings"];
        REQUIRE(strings.size() == static_cast<std::size_t>(steps) + 1);
        ++stepped;
        if (entry.at("isReadOnly").get<bool>())
            continue; // a read-only parameter cannot be set; its count is checked above
        for (std::int32_t i = 0; i <= steps; ++i) {
            const double value = static_cast<double>(i) / static_cast<double>(steps);
            INFO("step " << i);
            (void)host.call("param.set", {{"id", id}, {"value", value}});
            const json got = host.call("param.get", {{"id", id}});
            CHECK(got.at("valueString").get<std::string>() == strings.at(static_cast<std::size_t>(i)).get<std::string>());
        }
    }
    CHECK(stepped > 0);
}

// ==============================================================================
// SC-004 on Profundum: every automatable, writable parameter set to 0.25 and 0.75 and read back
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_SetsEveryAutomatableParameter", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_SetsEveryAutomatableParameter");
    (void)host.loadProfundum();
    const json dump = profundumDump(host);
    REQUIRE(dump.size() == kProfundumParameterCount);
    profundumConfigure(host);

    const std::filesystem::path wavPath = host.path("sc004.wav");
    std::size_t covered = 0;
    for (const json& entry : dump) {
        if (!entry.at("canAutomate").get<bool>() || entry.at("isReadOnly").get<bool>())
            continue;
        const auto id = entry.at("id").get<std::uint32_t>();
        const auto steps = entry.at("stepCount").get<std::int32_t>();
        for (const double requested : {0.25, 0.75}) {
            const double target = profundumNearestStep(requested, steps);
            INFO("ParamID " << id << " stepCount " << steps << " requested " << requested << " target " << target);

            // While stopped the set reaches the controller at once and queues one point at offset 0 of the next
            // start's first block (FR-031, FR-143); the run then processes two blocks.
            (void)host.call("param.set", {{"id", id}, {"value", target}});
            (void)host.call("process.start", {{"wavPath", wavPath.string()}});
            REQUIRE(profundumWaitForBlock(host, 2));
            (void)host.call("process.stop");
            std::error_code ec;
            std::filesystem::remove(wavPath, ec);

            CHECK(profundumMatches(profundumGet(host, id), target, steps));
            // A fresh controller's readback of state.capture: state.apply recreates the instance (DS4). Hidden
            // parameters are not part of the state: Profundum's performance controllers (4 to 7) are never persisted
            // and read their defaults after a state load (Profundum FR-046, controller.cpp setComponentState), so the
            // state half covers the visible parameters (spec B-11).
            (void)profundumApply(host, profundumCapture(host));
            if (!entry.at("isHidden").get<bool>())
                CHECK(profundumMatches(profundumGet(host, id), target, steps));
        }
        ++covered;
    }
    CHECK(covered > 0);
}

// ==============================================================================
// SC-005 on Profundum: Q15 on 1001 (instant set applied and read back, ramp refused), and the named refusals
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_Q15On1001", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_Q15On1001");
    (void)host.loadProfundum();
    const json dump = profundumDump(host);
    const json* editTarget = profundumEntry(dump, kEditTargetId);
    REQUIRE(editTarget != nullptr);
    REQUIRE(editTarget->at("isList").get<bool>());
    REQUIRE_FALSE(editTarget->at("canAutomate").get<bool>());
    REQUIRE(profundumEntry(dump, kAbsentId) == nullptr);
    profundumConfigure(host);

    // A ramp (two entries of one transition) on the non-automatable parameter: refused whole.
    {
        const json ramp = json::array({{{"sample", 4800}, {"kind", "param"}, {"id", kEditTargetId}, {"value", 0.0}, {"transition", 0}},
                                       {{"sample", 9600}, {"kind", "param"}, {"id", kEditTargetId}, {"value", 1.0}, {"transition", 0}}});
        const HostReply reply = host.request("schedule.upload", {{"baseSample", 0}, {"entries", ramp}});
        CHECK(profundumErrorName(reply) == "ramp_not_automatable");
    }
    // A value of 1.5 and an unknown ID, refused by name.
    CHECK(profundumErrorName(host.request("param.set", {{"id", kEditTargetId}, {"value", 1.5}})) == "value_out_of_range");
    CHECK(profundumErrorName(host.request("param.set", {{"id", kAbsentId}, {"value", 0.5}})) == "unknown_parameter");
    // An upload whose param entry lacks `transition`: -32602 naming that entry's path.
    {
        const json entries = json::array({{{"sample", 4800}, {"kind", "param"}, {"id", kMacroWeightId}, {"value", 0.5}}});
        const HostReply reply = host.request("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
        const json& error = requireValue(reply.error);
        CHECK(error.at("code").get<int>() == -32602);
        CHECK(profundumErrorPath(reply).starts_with("/params/entries/0"));
    }
    // Every read-only parameter, if any, refuses a set.
    for (const json& entry : dump) {
        if (!entry.at("isReadOnly").get<bool>())
            continue;
        const auto id = entry.at("id").get<std::uint32_t>();
        INFO("read-only ParamID " << id);
        CHECK(profundumErrorName(host.request("param.set", {{"id", id}, {"value", 0.5}})) == "parameter_read_only");
    }

    // One instant set of 1001 inside a schedule (a transition of one entry) is accepted and applied on its sample.
    const json instant =
        json::array({{{"sample", 4800}, {"kind", "param"}, {"id", kEditTargetId}, {"value", 1.0}, {"transition", 0}}});
    const json upload = host.call("schedule.upload", {{"baseSample", 0}, {"entries", instant}});
    CHECK(upload.at("accepted").get<int>() == 1);
    (void)host.call("process.start", {{"wavPath", host.path("sc005.wav").string()}});

    // The upload's final schedule.applied: the UI thread has mirrored the entry (FR-147).
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    bool finalSeen = false;
    while (!finalSeen && std::chrono::steady_clock::now() < deadline) {
        for (const json& n : host.notifications("schedule.applied"))
            finalSeen = finalSeen || profundumParamsOf(n).value("final", false);
        if (!finalSeen)
            std::this_thread::sleep_for(10ms);
    }
    REQUIRE(finalSeen);
    CHECK(std::abs(profundumGet(host, kEditTargetId) - 1.0) <= kReadbackTolerance);

    // A live instant set back to 0 while processing: applied and read back.
    const json set = host.call("param.set", {{"id", kEditTargetId}, {"value", 0.0}});
    REQUIRE_FALSE(set.at("block").is_null());
    REQUIRE(profundumWaitForBlock(host, static_cast<std::uint64_t>(set.at("block").get<std::int64_t>()) + 2));
    CHECK(std::abs(profundumGet(host, kEditTargetId)) <= kReadbackTolerance);
    (void)host.call("process.stop");

    // Delivery: exactly the one scheduled entry applied for 1001 (nothing of the refused ramp), on its sample, and the
    // live point.
    const auto records = profundumSettledRecords(host);
    std::size_t scheduled = 0;
    std::size_t live = 0;
    for (const AudioLogRecord& r : records) {
        if (r.id != kEditTargetId)
            continue;
        if (r.kind == Krate::DemoHost::kAudioLogApplyParam) {
            ++scheduled;
            CHECK(r.a == 4800);
            CHECK(r.b == 4800);
            CHECK(std::abs(r.v - 1.0) <= kReadbackTolerance);
        } else if (r.kind == Krate::DemoHost::kAudioLogLivePoint && std::abs(r.v) <= kReadbackTolerance) {
            ++live;
        }
    }
    CHECK(scheduled == 1);
    CHECK(live >= 1);

    // The processor holds it too: a fresh controller's readback of the captured state.
    (void)profundumApply(host, profundumCapture(host));
    CHECK(std::abs(profundumGet(host, kEditTargetId)) <= kReadbackTolerance);
}

// ==============================================================================
// SC-010 on Profundum: two realtime runs of one schedule in fresh sessions null at <= -80 dB, identical delivery
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_RendersRepeatably", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    const json entries = profundumRenderEntries();

    auto renderOnce = [&entries](const char* caseName) {
        HostSessionFixture host(caseName);
        (void)host.loadProfundum();
        const json loaded = host.call("preset.load", {{"path", profundumRepoPath(kBedrockPreset).string()}});
        CHECK(loaded.at("loaded").get<bool>());
        return profundumRender(host, "render.wav", kThreeSecondBlocks, entries);
    };
    const ProfundumRender first = renderOnce("KrateDemoHostProfundum_RendersRepeatably-1");
    const ProfundumRender second = renderOnce("KrateDemoHostProfundum_RendersRepeatably-2");

    REQUIRE(first.wav.channels == 2);
    REQUIRE(second.wav.channels == 2);
    CHECK(first.wav.frames >= kThreeSecondBlocks * static_cast<std::uint64_t>(kBlockSize));
    CHECK(second.wav.frames >= kThreeSecondBlocks * static_cast<std::uint64_t>(kBlockSize));
    CHECK(profundumWholeRms(first.wav) > kAudibleRms); // two silent renders would null trivially

    // Every entry applied, at identical sample positions in both runs.
    CHECK(first.deliveries.size() == entries.size());
    CHECK(first.deliveries == second.deliveries);
    for (const ProfundumDelivery& d : first.deliveries)
        CHECK(d.scheduled == d.applied);

    const double depth = Krate::DemoHost::Test::nullDepthDb(first.wav, second.wav);
    INFO("null depth " << depth << " dB");
    CHECK(depth <= kNullBarDb);
}

// ==============================================================================
// SC-011 on Profundum: after a panic with notes held, the 100 ms window getTailSamples() after the panic block is
// <= -100 dBFS on both channels
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_PanicLeavesSilence", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_PanicLeavesSilence");
    const json load = host.loadProfundum();
    const std::int64_t tailSamples = profundumInt(load.at("tailSamples"));
    REQUIRE(tailSamples >= 0);

    profundumConfigure(host);
    const json notes = profundumHeldNotes();
    (void)host.call("schedule.upload", {{"baseSample", 0}, {"entries", notes}});
    const std::filesystem::path wavPath = host.path("panic.wav");
    (void)host.call("process.start", {{"wavPath", wavPath.string()}});
    REQUIRE(profundumWaitForBlock(host, 188)); // 1 s: the notes (at 100 ms) are sounding

    const json panic = host.call("transport.panic");
    CHECK(panic.at("released").size() == notes.size());

    // The panic block: the block start of the panic note-offs (plan §3.10 kind "panic").
    std::int64_t panicStart = -1;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (panicStart < 0 && std::chrono::steady_clock::now() < deadline) {
        for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(host.app()))
            if (r.kind == Krate::DemoHost::kAudioLogPanic)
                panicStart = panicStart < 0 ? r.a : std::min(panicStart, r.a);
        if (panicStart < 0)
            std::this_thread::sleep_for(10ms);
    }
    REQUIRE(panicStart > 0);

    const std::int64_t windowStart = panicStart + tailSamples; // startSample 0: WAV frame = absolute sample
    const std::int64_t needFrames = windowStart + kSilenceWindowFrames;
    REQUIRE(profundumWaitForBlock(host, static_cast<std::uint64_t>((needFrames + kBlockSize - 1) / kBlockSize) + 2));
    (void)host.call("process.stop");

    const WavInfo wav = Krate::DemoHost::Test::readWav(wavPath);
    REQUIRE(wav.channels == 2);
    REQUIRE(std::cmp_greater_equal(wav.frames, needFrames));
    INFO("panic block start " << panicStart << ", tail " << tailSamples << ", window " << windowStart << " + "
                              << kSilenceWindowFrames);
    for (std::size_t c = 0; c < wav.channels; ++c) {
        INFO("channel " << c);
        // Before the panic the notes sounded (the silence after it is not that of a silent patch).
        CHECK(profundumRms(wav, c, panicStart - 9600, 9600) > kAudibleRms);
        CHECK(profundumRms(wav, c, windowStart, kSilenceWindowFrames) <= kSilenceRms);
    }
}

// ==============================================================================
// SC-012 on Profundum (the host-level half): two factory presets load and read back; foreign, missing and non-preset
// paths are refused by reason with the state unchanged
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_PresetsAndForeignRefusal", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_PresetsAndForeignRefusal");
    (void)host.loadProfundum();
    const json dump = profundumDump(host);

    for (const std::string_view preset : {kBedrockPreset, kMorphSpanPreset}) {
        const std::filesystem::path path = profundumRepoPath(preset);
        INFO("factory preset " << path.string());
        REQUIRE(std::filesystem::exists(path));
        const json loaded = host.call("preset.load", {{"path", path.string()}});
        CHECK(loaded.at("loaded").get<bool>());
        profundumCheckFreshReadback(host, dump);
    }

    const std::filesystem::path membrum = profundumRepoPath(kMembrumPreset);
    REQUIRE(std::filesystem::exists(membrum));
    profundumExpectPresetRefused(host, membrum, "foreign_class");

    profundumExpectPresetRefused(host, host.path("missing.vstpreset"), "missing");

    const std::filesystem::path text = host.path("not-a-preset.txt");
    std::filesystem::create_directories(text.parent_path());
    {
        std::ofstream out(text);
        out << "not a preset\n";
    }
    profundumExpectPresetRefused(host, text, "not_vstpreset");
}

// ==============================================================================
// SC-013 on Profundum: state.reset restores the initial state bytes, and a render after it nulls against a fresh
// session's render of the same schedule
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_ResetRestoresDefaults", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    const json entries = profundumRenderEntries();

    WavInfo afterReset;
    {
        HostSessionFixture host("KrateDemoHostProfundum_ResetRestoresDefaults-reset");
        (void)host.loadProfundum();
        const json initial = profundumCapture(host);

        // Change parameters, load a preset, play notes.
        (void)host.call("param.set", {{"id", kMacroWeightId}, {"value", 0.9}});
        (void)host.call("preset.load", {{"path", profundumRepoPath(kBedrockPreset).string()}});
        (void)host.call("param.set", {{"id", kMorphPositionId}, {"value", 0.6}});
        (void)profundumRender(host, "changed.wav", kHalfSecondBlocks, profundumHeldNotes());

        const json reset = host.call("state.reset");
        CHECK(reset.at("component").at("base64") == initial.at("component").at("base64"));
        CHECK(reset.at("component").at("sha256") == initial.at("component").at("sha256"));
        CHECK(profundumCapture(host).at("component").at("base64") == initial.at("component").at("base64"));

        afterReset = profundumRender(host, "after-reset.wav", kTwoSecondBlocks, entries).wav;
    }
    WavInfo fresh;
    {
        HostSessionFixture host("KrateDemoHostProfundum_ResetRestoresDefaults-fresh");
        (void)host.loadProfundum();
        fresh = profundumRender(host, "fresh.wav", kTwoSecondBlocks, entries).wav;
    }

    REQUIRE(afterReset.channels == 2);
    REQUIRE(fresh.channels == 2);
    CHECK(profundumWholeRms(fresh) > kAudibleRms);
    const double depth = Krate::DemoHost::Test::nullDepthDb(fresh, afterReset);
    INFO("null depth " << depth << " dB");
    CHECK(depth <= kNullBarDb);
}

// ==============================================================================
// SC-014 on Profundum: state.apply S in a second session reads back S byte for byte; renders after it in two sessions
// null at <= -80 dB
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_ApplyRestoresState", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;
    const json entries = profundumRenderEntries();

    json state;
    {
        HostSessionFixture host("KrateDemoHostProfundum_ApplyRestoresState-capture");
        (void)host.loadProfundum();
        (void)host.call("preset.load", {{"path", profundumRepoPath(kMorphSpanPreset).string()}});
        (void)host.call("param.set", {{"id", kMacroWeightId}, {"value", 0.8}});
        (void)host.call("param.set", {{"id", kMorphPositionId}, {"value", 0.6}});
        (void)profundumRender(host, "changed.wav", kHalfSecondBlocks, profundumHeldNotes());
        state = profundumCapture(host);
    }

    auto applyAndRender = [&state, &entries](const char* caseName) {
        HostSessionFixture host(caseName);
        (void)host.loadProfundum();
        const json applied = profundumApply(host, state);
        CHECK(applied.at("component").at("base64") == state.at("component").at("base64"));
        CHECK(applied.at("controller").at("base64") == state.at("controller").at("base64"));
        const json readBack = profundumCapture(host);
        CHECK(readBack.at("component").at("base64") == state.at("component").at("base64"));
        CHECK(readBack.at("controller").at("base64") == state.at("controller").at("base64"));
        return profundumRender(host, "applied.wav", kTwoSecondBlocks, entries).wav;
    };
    const WavInfo first = applyAndRender("KrateDemoHostProfundum_ApplyRestoresState-1");
    const WavInfo second = applyAndRender("KrateDemoHostProfundum_ApplyRestoresState-2");

    REQUIRE(first.channels == 2);
    REQUIRE(second.channels == 2);
    CHECK(profundumWholeRms(first) > kAudibleRms);
    const double depth = Krate::DemoHost::Test::nullDepthDb(first, second);
    INFO("null depth " << depth << " dB");
    CHECK(depth <= kNullBarDb);
}

// ==============================================================================
// SC-017 of specs/krate-demo-phase25: Profundum's controller mapping, the delivery and the return of its four targets,
// and the sustain pedal as it is heard
// ==============================================================================

TEST_CASE("KrateDemoHostProfundum_Controllers", "[.][krate-demo-host-profundum]")
{
    ProfundumSettingsScope settings;

    SECTION("the mapping, the delivery and the return")
    {
        HostSessionFixture host("KrateDemoHostProfundum_Controllers-delivery");
        (void)host.loadProfundum();

        // 16 channels, four targets, and no program.
        json::array_t expected;
        for (std::int16_t channel = 0; channel < kProfundumMidiChannels; ++channel) {
            for (const ProfundumController& c : kProfundumControllers) {
                json entry = profundumControllerJson(c, channel);
                entry["id"] = c.id;
                entry["default"] = c.defaultNumber;
                expected.push_back(std::move(entry));
            }
        }
        const json listed = host.call("plugin.listParameters");
        const json& midi = listed.at("midi");
        CHECK(profundumSorted(midi.at("controllers").get<json::array_t>()) == profundumSorted(std::move(expected)));
        CHECK(midi.at("programs").empty());

        json entries = json::array();
        for (const ProfundumController& c : kProfundumControllers) {
            json entry = profundumControllerJson(c, c.channel);
            entry["sample"] = c.sample;
            entry["value"] = c.number;
            entries.push_back(std::move(entry));
        }
        profundumConfigure(host);
        const json upload = host.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
        CHECK(upload.at("accepted").get<std::size_t>() == kProfundumControllers.size());
        (void)host.call("process.start", {{"wavPath", host.path("controllers.wav").string()}});
        REQUIRE(profundumWaitForFinal(host));

        // Moved away first, so that the values after the stop say something.
        std::map<std::uint32_t, double> moved;
        for (const ProfundumController& c : kProfundumControllers) {
            moved[c.id] = profundumGet(host, c.id);
            INFO("ParamID " << c.id << " moved to " << moved[c.id]);
            CHECK(std::abs(moved[c.id] - c.defaultValue) > 0.1);
        }
        const json stop = host.call("process.stop");
        const std::vector<AudioLogRecord> records = profundumSettledRecords(host);

        CHECK(stop.at("returnedControllers").size() == kProfundumControllers.size());
        for (const ProfundumController& c : kProfundumControllers) {
            INFO("ParamID " << c.id << " " << c.kind << " controller " << c.controller);
            // One entry, one point, at its sample.
            const auto isEntry = [&c](const AudioLogRecord& r) {
                return r.kind == Krate::DemoHost::kAudioLogApplyController && r.id == c.id;
            };
            REQUIRE(std::ranges::count_if(records, isEntry) == 1);
            const AudioLogRecord& record = *std::ranges::find_if(records, isEntry);
            CHECK(record.a == c.sample);
            CHECK(record.b == c.sample);
            CHECK(std::abs(record.v - moved[c.id]) <= kReadbackTolerance);
            const Krate::DemoHost::ControllerLogFields fields = Krate::DemoHost::unpackControllerLog(record.transition);
            CHECK(fields.kind == c.logKind);
            CHECK(fields.controller == c.controller);
            CHECK(fields.channel == c.channel);
            CHECK(fields.number == c.number);

            // The stop returned it: the exact default, not one within a tolerance.
            CHECK(profundumGet(host, c.id) == c.defaultValue);
        }
    }

    SECTION("the sustain pedal, heard")
    {
        const ProfundumPedalRun plain = profundumPedalRun("KrateDemoHostProfundum_Controllers-no-pedal", false);
        const ProfundumPedalRun held = profundumPedalRun("KrateDemoHostProfundum_Controllers-pedal", true);
        INFO("tail " << plain.tailSamples << " and " << held.tailSamples << " samples");
        for (std::size_t c = 0; c < 2; ++c) {
            INFO("channel " << c);
            // The note sounded, so the silence after it is not that of a silent patch.
            CHECK(profundumRms(plain.wav, c, kPedalNoteOff - 9600, 9600) > kAudibleRms);
            CHECK(profundumRms(plain.wav, c, kPedalNoteOff + plain.tailSamples, kSilenceWindowFrames) <= kSilenceRms);
            CHECK(profundumRms(held.wav, c, kPedalNoteOff + held.tailSamples, kSilenceWindowFrames) > kAudibleRms);
            CHECK(profundumRms(held.wav, c, kPedalUp + held.tailSamples, kSilenceWindowFrames) <= kSilenceRms);
        }
    }
}
