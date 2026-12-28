// Krate Demo host tests: the timing cases of SC-019 (specs/krate-demo-phase5 tasks.md T031; plan §7.1 "Hidden and
// timing cases"; spec DS7, SC-019, FR-022, FR-120). A 60 s `realtime` run at 48 kHz / 256 (11250 blocks) asserts DS7's
// bars, ruled 2026-12-17, from the host's own `block` log records (plan §3.10: tNs = the block's start after pacing,
// a = its scheduled start, so lateness = tNs - a): median block-start lateness <= 1 ms, p99 <= 20 ms, maximum <= 50 ms,
// the last block <= 50 ms (no cumulative drift), 0 blocks skipped, 11250 blocks.
//
// KrateDemoHost_RealtimePacingWithControllers (specs/krate-demo-phase25 SC-020; plan §7.1, PD14) is the fixture's run
// again with one pitch-bend entry in every block, so the work of delivering a controller and of keeping the set of
// moved parameters is inside the same bars. Lane B25 runs it, after the unchanged fixture case
// (specs/krate-demo-phase25/evidence/lane-b25-build.mjs).
//
// All cases carry [performance], so no gate runs them (every gate filter ends ~[performance]); lane T5 runs them alone
// on the idle machine (specs/krate-demo-phase5/evidence/lane-t5-cpu.mjs), which parses the one line each prints,
// `P5-01-RESULT {json}` with every figure, its `case` and `pass` (printed before the assertions, so a failing run is
// recorded too). The Profundum case is also hidden ([.][krate-demo-host-profundum]): it loads the build-tree bundle
// named by KRATE_DEMO_PROFUNDUM_VST3 and holds plan §6 rule 1 (settings redirect, ScopedUserProfile, the
// update_state.json seed, and the seed checked unchanged at teardown). The fixture reads no settings (plan §6 rule 3).

#include "host_test_support.h"
#include "scoped_user_profile.h"

#include "session_env.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostSessionFixture;
using json = nlohmann::json;
using namespace std::chrono_literals;

// DS7 / SC-019 (spec.md "DS7"; the same figures as lane-t5-cpu.mjs BARS).
constexpr std::int64_t kPacingSampleRate = 48000;
constexpr std::int64_t kPacingBlockSize = 256;
constexpr std::int64_t kPacingSeconds = 60;
constexpr std::int64_t kPacingBlocks = kPacingSeconds * kPacingSampleRate / kPacingBlockSize; // 11250
static_assert(kPacingBlocks == 11250);
constexpr std::int64_t kMedianBarNs = 1'000'000;    // 1 ms
constexpr std::int64_t kP99BarNs = 20'000'000;      // 20 ms
constexpr std::int64_t kMaxBarNs = 50'000'000;      // 50 ms
constexpr std::int64_t kLastBlockBarNs = 50'000'000; // 50 ms

// The pitch bends of KrateDemoHost_RealtimePacingWithControllers: two values away from the centre (8192), so no entry
// returns the wheel and each block sees a new value.
constexpr int kPacingBendUp = 12288;
constexpr int kPacingBendDown = 4096;

constexpr std::string_view kPacingPluginName = "Profundum"; // test data: the settings folder (plan §6 rule 1)

// ------------------------------------------------------------------------------
// Plan §6 rule 1 for the Profundum case
// ------------------------------------------------------------------------------

[[nodiscard]] std::string pacingFileSha(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open())
        return {};
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return Krate::DemoHost::sha256Hex(std::as_bytes(std::span<const char>(bytes)));
}

// -1 when the seed cannot be read or holds no integer epoch; never throws (the scope's destructor calls it).
[[nodiscard]] std::int64_t pacingSeedEpoch(const std::filesystem::path& file) noexcept
{
    try {
        std::ifstream in(file);
        if (!in.is_open())
            return -1;
        const json parsed = json::parse(in, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object())
            return -1;
        const auto it = parsed.find("last_check_epoch");
        return (it != parsed.end() && it->is_number_integer()) ? it->get<std::int64_t>() : -1;
    } catch (...) { // a read that throws is an unreadable seed: the CHECK against the recorded epoch then fails
        return -1;
    }
}

// Declared before the HostSessionFixture, so the redirect outlives every settings thread the plugin starts; its
// destructor CHECKs the seed unchanged after the session has shut down.
class PacingSettingsScope {
public:
    PacingSettingsScope()
        : profile_(settings_.root()), seedFile_(seededFile(settings_.root())), seedSha_(pacingFileSha(seedFile_)),
          seedEpoch_(pacingSeedEpoch(seedFile_))
    {
        INFO("seed " << seedFile_.string());
        REQUIRE_FALSE(seedSha_.empty());
        REQUIRE(seedEpoch_ >= 0);
    }

    ~PacingSettingsScope()
    {
        CHECK(pacingFileSha(seedFile_) == seedSha_);
        CHECK(pacingSeedEpoch(seedFile_) == seedEpoch_);
    }

    PacingSettingsScope(const PacingSettingsScope&) = delete;
    PacingSettingsScope& operator=(const PacingSettingsScope&) = delete;
    PacingSettingsScope(PacingSettingsScope&&) = delete;
    PacingSettingsScope& operator=(PacingSettingsScope&&) = delete;

private:
    // Seeds the product settings under root and returns the seed file, so the members after seedFile_ read the seed.
    [[nodiscard]] static std::filesystem::path seededFile(const std::filesystem::path& root)
    {
        Krate::DemoHost::Test::seedProductSettings(root, kPacingPluginName, std::nullopt);
        return root / "Krate Audio" / std::string(kPacingPluginName) / "update_state.json";
    }

    Krate::TestSupport::ScopedSettingsDirRedirect settings_;
    Krate::DemoHost::Test::ScopedUserProfile profile_;
    std::filesystem::path seedFile_;
    std::string seedSha_;
    std::int64_t seedEpoch_ = -1;
};

// ------------------------------------------------------------------------------
// The figures
// ------------------------------------------------------------------------------

struct PacingFigures {
    std::int64_t blocks = 0;              // distinct block indices 0 .. 11249 with a `block` record
    std::int64_t skippedBlocks = 0;       // indices 0 .. 11249 without one
    std::int64_t transportMismatches = 0; // records whose projectTimeSamples != index · blockSize
    std::int64_t medianLatenessNs = 0;
    std::int64_t p99LatenessNs = 0;
    std::int64_t maxLatenessNs = 0;
    std::int64_t lastBlockLatenessNs = 0; // block 11249
};

// Median: the mean of the two middle values (n even). p99: nearest rank, the ceil(0.99 · n)-th smallest.
[[nodiscard]] PacingFigures pacingFigures(const std::vector<AudioLogRecord>& records, std::uint32_t run)
{
    PacingFigures out;
    std::vector<std::int64_t> lateness(static_cast<std::size_t>(kPacingBlocks), 0);
    std::vector<bool> seen(static_cast<std::size_t>(kPacingBlocks), false);
    for (const AudioLogRecord& r : records) {
        if (r.kind != Krate::DemoHost::kAudioLogBlock || r.run != run || r.block < 0 || r.block >= kPacingBlocks)
            continue;
        const auto index = static_cast<std::size_t>(r.block);
        if (seen[index])
            continue;
        seen[index] = true;
        lateness[index] = r.tNs - r.a;
        if (r.b != r.block * kPacingBlockSize)
            ++out.transportMismatches;
    }
    std::vector<std::int64_t> present;
    present.reserve(lateness.size());
    for (std::size_t i = 0; i < lateness.size(); ++i)
        if (seen[i])
            present.push_back(lateness[i]);
    out.blocks = static_cast<std::int64_t>(present.size());
    out.skippedBlocks = kPacingBlocks - out.blocks;
    if (present.empty())
        return out;
    out.lastBlockLatenessNs = seen.back() ? lateness.back() : 0;
    std::ranges::sort(present);
    const std::size_t n = present.size();
    out.medianLatenessNs = (n % 2 == 1) ? present[n / 2] : (present[(n / 2) - 1] + present[n / 2]) / 2;
    const std::size_t rank = ((n * 99) + 99) / 100; // ceil(0.99 · n), 1-based
    out.p99LatenessNs = present[std::max<std::size_t>(rank, 1) - 1];
    out.maxLatenessNs = present.back();
    return out;
}

[[nodiscard]] double pacingMs(std::int64_t ns)
{
    return static_cast<double>(ns) / 1e6;
}

// The final schedule.applied of an upload; null when it does not come within 5 s.
[[nodiscard]] json pacingFinalApplied(const HostSessionFixture& host, std::int64_t uploadId)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    for (;;) {
        for (const json& params : host.notifications("schedule.applied")) {
            if (params.value("uploadId", std::int64_t{-1}) == uploadId && params.value("final", false))
                return params;
        }
        if (std::chrono::steady_clock::now() > deadline)
            return nullptr;
        std::this_thread::sleep_for(20ms);
    }
}

// One 60 s realtime run on whatever `load` puts in the session; prints P5-01-RESULT and asserts DS7's bars. The
// optional `uploadSchedule` runs before the start and gives schedule.upload's reply; every entry must then be applied.
void pacingRun(HostSessionFixture& host, std::string_view caseName, const std::function<json()>& load,
               const std::function<json()>& uploadSchedule = {})
{
    (void)load();
    (void)host.call("process.configure", {{"sampleRate", kPacingSampleRate},
                                          {"blockSize", kPacingBlockSize},
                                          {"pacing", "realtime"},
                                          {"tailBlocks", 0}});
    const json upload = uploadSchedule ? uploadSchedule() : json(nullptr);
    const json start = host.call("process.start", {{"wavPath", host.path("pacing.wav").string()}});
    const auto run = start.at("run").get<std::uint32_t>();

    // Wait for the 11250th block. The guard (60 s of audio + 60 s) is a safety stop, not a bar.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(kPacingSeconds) + 60s;
    bool reached = false;
    while (!reached && std::chrono::steady_clock::now() < deadline) {
        reached = host.audioBlock() >= static_cast<std::uint64_t>(kPacingBlocks);
        if (!reached)
            std::this_thread::sleep_for(50ms);
    }
    (void)host.call("process.stop");
    const json stats = host.call("process.stats");

    // The writer drains the audio log every 1 ms (plan §3.10); read until block 11249's record is there, at most 5 s.
    std::vector<AudioLogRecord> records;
    const auto drainDeadline = std::chrono::steady_clock::now() + 5s;
    for (;;) {
        records = HostTestAccess::deliveryRecords(host.app());
        const bool lastThere = std::ranges::any_of(records, [run](const AudioLogRecord& r) {
            return r.kind == Krate::DemoHost::kAudioLogBlock && r.run == run && r.block == kPacingBlocks - 1;
        });
        if (lastThere || std::chrono::steady_clock::now() > drainDeadline)
            break;
        std::this_thread::sleep_for(20ms);
    }

    const PacingFigures f = pacingFigures(records, run);
    const auto droppedLogRecords = stats.value("droppedLogRecords", std::int64_t{-1});

    // Without a schedule all three stay 0.
    std::int64_t accepted = 0;
    std::int64_t applied = 0;
    std::int64_t dropped = 0;
    if (!upload.is_null()) {
        accepted = upload.at("accepted").get<std::int64_t>();
        const json summary = pacingFinalApplied(host, upload.at("uploadId").get<std::int64_t>());
        applied = summary.is_null() ? -1 : summary.at("applied").get<std::int64_t>();
        dropped = summary.is_null() ? -1 : summary.at("dropped").get<std::int64_t>();
    }
    const bool delivered = applied == accepted && dropped == 0;
    const bool pass = delivered && reached && f.blocks == kPacingBlocks && f.skippedBlocks == 0 &&
                      f.transportMismatches == 0 && droppedLogRecords == 0 && f.medianLatenessNs <= kMedianBarNs &&
                      f.p99LatenessNs <= kP99BarNs && f.maxLatenessNs <= kMaxBarNs &&
                      f.lastBlockLatenessNs <= kLastBlockBarNs;

    json result = {
        {"case", std::string(caseName)},
        {"pass", pass},
        {"sampleRate", kPacingSampleRate},
        {"blockSize", kPacingBlockSize},
        {"pacing", "realtime"},
        {"seconds", kPacingSeconds},
        {"reached", reached},
        {"blocks", f.blocks},
        {"skippedBlocks", f.skippedBlocks},
        {"transportMismatches", f.transportMismatches},
        {"droppedLogRecords", droppedLogRecords},
        {"lateBlocks", stats.value("lateBlocks", std::int64_t{-1})},
        {"medianLatenessNs", f.medianLatenessNs},
        {"p99LatenessNs", f.p99LatenessNs},
        {"maxLatenessNs", f.maxLatenessNs},
        {"lastBlockLatenessNs", f.lastBlockLatenessNs},
        {"medianLatenessMs", pacingMs(f.medianLatenessNs)},
        {"p99LatenessMs", pacingMs(f.p99LatenessNs)},
        {"maxLatenessMs", pacingMs(f.maxLatenessNs)},
        {"lastBlockLatenessMs", pacingMs(f.lastBlockLatenessNs)},
        {"bars",
         {{"medianLatenessMs", pacingMs(kMedianBarNs)},
          {"p99LatenessMs", pacingMs(kP99BarNs)},
          {"maxLatenessMs", pacingMs(kMaxBarNs)},
          {"lastBlockLatenessMs", pacingMs(kLastBlockBarNs)},
          {"skippedBlocks", 0},
          {"blocks", kPacingBlocks}}},
    };
    if (!upload.is_null())
        result["schedule"] = {{"accepted", accepted}, {"applied", applied}, {"dropped", dropped}};
    std::cout << "P5-01-RESULT " << result.dump() << '\n';
    std::cout.flush();

    INFO(result.dump());
    CHECK(reached);
    CHECK(f.blocks == kPacingBlocks);
    CHECK(f.skippedBlocks == 0);
    CHECK(f.transportMismatches == 0);
    CHECK(droppedLogRecords == 0);
    CHECK(f.medianLatenessNs <= kMedianBarNs);
    CHECK(f.p99LatenessNs <= kP99BarNs);
    CHECK(f.maxLatenessNs <= kMaxBarNs);
    CHECK(f.lastBlockLatenessNs <= kLastBlockBarNs);
    CHECK(applied == accepted);
    CHECK(dropped == 0);
}

} // namespace

TEST_CASE("KrateDemoHost_RealtimePacingBound", "[krate-demo][host][performance]")
{
    HostSessionFixture host("KrateDemoHost_RealtimePacingBound");
    pacingRun(host, "KrateDemoHost_RealtimePacingBound", [&host] { return host.loadFixture(); });
}

TEST_CASE("KrateDemoHost_RealtimePacingWithControllers", "[krate-demo][host][performance]")
{
    HostSessionFixture host("KrateDemoHost_RealtimePacingWithControllers");
    pacingRun(
        host, "KrateDemoHost_RealtimePacingWithControllers", [&host] { return host.loadFixture(); },
        [&host] {
            json entries = json::array();
            for (std::int64_t block = 0; block < kPacingBlocks; ++block) {
                entries.push_back(json{{"sample", block * kPacingBlockSize},
                                       {"kind", "pitchBend"},
                                       {"channel", 0},
                                       {"value", block % 2 == 0 ? kPacingBendUp : kPacingBendDown}});
            }
            json reply = host.call("schedule.upload", {{"baseSample", 0}, {"entries", std::move(entries)}});
            REQUIRE(reply.at("accepted").get<std::int64_t>() == kPacingBlocks);
            return reply;
        });
}

TEST_CASE("KrateDemoHostProfundum_RealtimePacingBound", "[.][krate-demo-host-profundum][performance]")
{
    PacingSettingsScope settings;
    HostSessionFixture host("KrateDemoHostProfundum_RealtimePacingBound");
    pacingRun(host, "KrateDemoHostProfundum_RealtimePacingBound", [&host] { return host.loadProfundum(); });
}
