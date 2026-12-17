// Krate Demo host tests: process.stop runs its steps in order (specs/krate-demo-phase5 tasks.md T027; plan §7.1 row
// SC-036, §3.15 "Stop request"; spec FR-027, SC-036). G6 (it needs a host session): red by assertion until then.

#include "host_test_support.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::kAudioLogBlock;
using Krate::DemoHost::kAudioLogPanic;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::WavInfo;

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kBlockSize = 256;

// Waits until the current run's audio block counter reaches `blocks`; false when `guard` expires first.
bool waitForAudioBlocks(HostSessionFixture& fx, std::uint64_t blocks, std::chrono::seconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (fx.audioBlock() < blocks) {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return true;
}

// An unsigned integer the protocol carries as a JSON integer or a decimal string (common.schema.json sampleCount,
// decimalString).
std::uint64_t asU64(const nlohmann::json& value)
{
    if (value.is_string())
        return std::stoull(value.get<std::string>());
    REQUIRE(value.is_number_unsigned());
    return value.get<std::uint64_t>();
}

// FR-027's default: enough blocks to cover getTailSamples() when it is finite and at most 10 s, else 2 (plan §3.15).
// kInfiniteTail is ivstaudioprocessor.h:168. A finite tail above 10 s is not exercised here: the fixture's is
// AudioEffect's kNoTail (vstaudioeffect.h:84), and the spec's and the plan's readings of that range differ.
std::uint64_t defaultTailBlocks(std::uint64_t tailSamples)
{
    if (tailSamples == Steinberg::Vst::kInfiniteTail)
        return 2;
    REQUIRE(tailSamples <= std::uint64_t{10} * kSampleRate);
    return (tailSamples + kBlockSize - 1) / kBlockSize;
}

} // namespace

// SC-036 on the fixture, three notes sounding: the stop reply's steps are note_offs (audio), tail_blocks (audio),
// wav_closed (writer), setProcessing(false) (ui), setActive(false) (ui) in that order; the tail-block count is the
// default (from the tailSamples plugin.load reported) in run 1 and the configured 3 in run 2; the note-offs are the
// three panic records of one block at offset 0, followed by exactly tailBlocks blocks; frames = blocks · blockSize =
// the WAV's frame count.
TEST_CASE("KrateDemoHost_StopRunsStepsInOrder", "[krate-demo][host][process]")
{
    HostSessionFixture fx("StopRunsStepsInOrder");
    const nlohmann::json load = fx.loadFixture();
    REQUIRE(load.contains("tailSamples"));
    const std::uint64_t expectedDefaultTail = defaultTailBlocks(asU64(load.at("tailSamples")));

    fx.call("process.configure", {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});

    const std::vector<std::pair<std::optional<std::uint32_t>, std::string>> runs = {
        {std::nullopt, "run-1.wav"}, // the default tail-block count
        {3u, "run-2.wav"},           // the configured count
    };
    const std::set<std::uint32_t> notes = {60, 64, 67};

    std::uint32_t run = 0;
    for (const auto& [configuredTail, wavName] : runs) {
        ++run;
        INFO("run " << run);
        if (configuredTail.has_value())
            fx.call("process.configure", {{"tailBlocks", *configuredTail}});

        // Three notes queued before the start (FR-143), sounding from block 2.
        nlohmann::json entries = nlohmann::json::array();
        for (const std::uint32_t note : notes)
            entries.push_back(
                nlohmann::json{{"sample", 512}, {"kind", "noteOn"}, {"channel", 0}, {"note", note}, {"velocity", 100}});
        fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}}); // lands at 0 + sample (FR-033)

        const std::filesystem::path wav = fx.path(wavName);
        fx.call("process.start", {{"wavPath", wav.string()}});
        REQUIRE(waitForAudioBlocks(fx, 16, std::chrono::seconds{30}));
        const nlohmann::json stop = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

        // The five steps, in order, each with its thread.
        const std::vector<std::pair<std::string, std::string>> expectedSteps = {
            {"note_offs", "audio"},
            {"tail_blocks", "audio"},
            {"wav_closed", "writer"},
            {"setProcessing(false)", "ui"},
            {"setActive(false)", "ui"},
        };
        REQUIRE(stop.contains("steps"));
        REQUIRE(stop.at("steps").is_array());
        REQUIRE(stop.at("steps").size() == expectedSteps.size());
        for (std::size_t i = 0; i < expectedSteps.size(); ++i) {
            INFO("step " << i);
            CHECK(stop.at("steps").at(i).value("step", std::string{}) == expectedSteps[i].first);
            CHECK(stop.at("steps").at(i).value("thread", std::string{}) == expectedSteps[i].second);
        }

        // The tail-block count.
        const std::uint64_t tailBlocks = asU64(stop.at("tailBlocks"));
        CHECK(tailBlocks == (configuredTail.has_value() ? std::uint64_t{*configuredTail} : expectedDefaultTail));

        // The released notes: the three held.
        REQUIRE(stop.contains("releasedNotes"));
        CHECK(stop.at("releasedNotes").size() == notes.size());
        std::set<std::uint32_t> released;
        for (const nlohmann::json& note : stop.at("releasedNotes")) {
            CHECK(note.value("channel", -1) == 0);
            released.insert(note.value("note", 0u));
        }
        CHECK(released == notes);

        // The delivery log: one note_offs block P holding the three note-offs at offset 0, then exactly tailBlocks
        // blocks, the run's block indices 0 .. blocks - 1.
        const std::uint64_t blocks = asU64(stop.at("blocks"));
        const std::vector<AudioLogRecord> records = HostTestAccess::deliveryRecords(fx.app());
        std::vector<AudioLogRecord> panics;
        std::uint64_t blockRecords = 0;
        std::int64_t lastBlockIndex = -1;
        for (const AudioLogRecord& record : records) {
            if (record.run != run)
                continue;
            if (record.kind == kAudioLogPanic)
                panics.push_back(record);
            if (record.kind == kAudioLogBlock) {
                ++blockRecords;
                lastBlockIndex = std::max(lastBlockIndex, record.block);
            }
        }
        CHECK(blockRecords == blocks);
        CHECK(lastBlockIndex == static_cast<std::int64_t>(blocks) - 1);
        REQUIRE(panics.size() == notes.size());
        const std::int64_t noteOffBlock = panics.front().block;
        std::set<std::uint32_t> panicNotes;
        for (const AudioLogRecord& panic : panics) {
            CHECK(panic.block == noteOffBlock);
            CHECK(panic.offset == 0);
            CHECK(panic.transition == 0u); // the channel
            panicNotes.insert(panic.id);   // the pitch
        }
        CHECK(panicNotes == notes);
        CHECK(static_cast<std::uint64_t>(noteOffBlock) + 1 + tailBlocks == blocks);

        // The frame counts: the reply's and the WAV's (FR-026).
        const std::uint64_t frames = asU64(stop.at("frames"));
        CHECK(frames == blocks * kBlockSize);
        CHECK(asU64(stop.at("wavFrames")) == frames);
        CHECK(asU64(stop.at("wavRingOverflows")) == 0);
        const WavInfo info = readWav(wav);
        CHECK(info.formatTag == 3);
        CHECK(info.bits == 32);
        CHECK(info.sampleRate == kSampleRate);
        CHECK(info.channels == 2);
        CHECK(info.frames == frames);
    }
}
