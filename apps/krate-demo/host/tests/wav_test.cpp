// Krate Demo host tests: the WAV writer and the WAV ring's overflow count (specs/krate-demo-phase5 tasks.md T027,
// correction 6; plan §3.11 WavWriter, §7.1 row SC-023; spec FR-025, FR-026, SC-023 C++ half).
// KrateDemoHost_WavWriterFormat is green from T054 (with T058's readWav); KrateDemoHost_CountsWavRingOverflow is G6.

#include "host_test_support.h"

#include "wav_writer.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::WavWriter;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::WavInfo;

// A directory under the OS temp directory for one case, removed on exit (tasks.md rule 2).
class WavTempDir {
public:
    explicit WavTempDir(std::string_view caseName)
        : dir_(std::filesystem::temp_directory_path() /
               ("krate-demo-host-" + std::to_string(GetCurrentProcessId()) + "-" + std::string(caseName)))
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
        std::filesystem::create_directories(dir_, ec);
    }
    ~WavTempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }
    WavTempDir(const WavTempDir&) = delete;
    WavTempDir& operator=(const WavTempDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return dir_; }

private:
    std::filesystem::path dir_;
};

// Sets TestSeams::holdWriter for its lifetime, so a failed assertion never leaves the writer held (the fixture's
// teardown needs the writer to finish a stop).
class HoldWriterGuard {
public:
    HoldWriterGuard() { HostTestAccess::seams().holdWriter.store(true); }
    ~HoldWriterGuard() { release(); }
    HoldWriterGuard(const HoldWriterGuard&) = delete;
    HoldWriterGuard& operator=(const HoldWriterGuard&) = delete;

    static void release() { HostTestAccess::seams().holdWriter.store(false); }
};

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

// An unsigned count the protocol carries as a JSON integer or a decimal string.
std::uint64_t asU64(const nlohmann::json& value)
{
    if (value.is_string())
        return std::stoull(value.get<std::string>());
    REQUIRE(value.is_number_unsigned());
    return value.get<std::uint64_t>();
}

std::uint32_t readU32(const std::vector<std::uint8_t>& bytes, std::size_t at)
{
    REQUIRE(at + 4 <= bytes.size());
    return static_cast<std::uint32_t>(bytes[at]) | (static_cast<std::uint32_t>(bytes[at + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[at + 2]) << 16) | (static_cast<std::uint32_t>(bytes[at + 3]) << 24);
}

std::uint16_t readU16(const std::vector<std::uint8_t>& bytes, std::size_t at)
{
    REQUIRE(at + 2 <= bytes.size());
    return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8));
}

bool hasTag(const std::vector<std::uint8_t>& bytes, std::size_t at, std::string_view tag)
{
    return at + tag.size() <= bytes.size() && std::memcmp(bytes.data() + at, tag.data(), tag.size()) == 0;
}

// A RIFF chunk: where its payload starts and its declared size.
struct WavChunk {
    std::size_t payload = 0;
    std::uint32_t size = 0;
};

// Walks the chunk list after "RIFF" <size> "WAVE" (a chunk's payload is padded to an even length).
std::optional<WavChunk> findChunk(const std::vector<std::uint8_t>& bytes, std::string_view id)
{
    std::size_t at = 12;
    while (at + 8 <= bytes.size()) {
        const std::uint32_t size = readU32(bytes, at + 4);
        if (hasTag(bytes, at, id))
            return WavChunk{.payload = at + 8, .size = size};
        at += 8 + static_cast<std::size_t>(size) + (size & 1u);
    }
    return std::nullopt;
}

} // namespace

// Correction 6 (green from T054): WavWriter writes 3 blocks of 256 stereo frames of known values at 48000; readWav
// gives format tag 3, 32 bit, 48000, 2 channels, 768 frames and the same samples; finalize patches the RIFF and data
// sizes, checked from the raw bytes (FR-025, FR-026). The known values are exact binary fractions, so the round trip
// through the file is exact by construction (a format check, not a render comparison).
TEST_CASE("KrateDemoHost_WavWriterFormat", "[krate-demo][host][wav]")
{
    constexpr std::uint32_t kFramesPerBlock = 256;
    constexpr std::uint32_t kBlocks = 3;
    constexpr std::uint16_t kChannels = 2;
    constexpr std::uint32_t kSampleRate = 48000;
    constexpr std::size_t kFrames = std::size_t{kFramesPerBlock} * kBlocks; // 768
    constexpr std::size_t kSamples = kFrames * kChannels;

    const WavTempDir dir("WavWriterFormat");
    const std::filesystem::path file = dir.path() / "writer.wav";

    std::vector<float> expected(kSamples);
    for (std::size_t i = 0; i < kSamples; ++i)
        expected[i] = static_cast<float>(static_cast<int>(i) - static_cast<int>(kFrames)) / 1024.0f;

    {
        WavWriter writer;
        REQUIRE(writer.open(file, kSampleRate, kChannels));
        for (std::uint32_t b = 0; b < kBlocks; ++b)
            REQUIRE(writer.write(expected.data() + (std::size_t{b} * kFramesPerBlock * kChannels), kFramesPerBlock));
        CHECK(writer.frames() == kFrames);
        REQUIRE(writer.finalize());
    }

    const WavInfo info = readWav(file);
    CHECK(info.formatTag == 3);
    CHECK(info.bits == 32);
    CHECK(info.sampleRate == kSampleRate);
    CHECK(info.channels == kChannels);
    CHECK(info.frames == kFrames);
    CHECK(info.interleaved == expected);

    // The raw bytes: RIFF size = file size - 8; fmt as written; data size = 768 · 2 · 4 and the samples in order.
    std::vector<std::uint8_t> bytes;
    {
        std::ifstream in(file, std::ios::binary);
        REQUIRE(in.good());
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    REQUIRE(bytes.size() >= 12);
    CHECK(hasTag(bytes, 0, "RIFF"));
    CHECK(hasTag(bytes, 8, "WAVE"));
    CHECK(readU32(bytes, 4) == bytes.size() - 8);

    const std::optional<WavChunk> fmt = findChunk(bytes, "fmt ");
    const auto& fmtValue = requireValue(fmt);
    REQUIRE(fmtValue.size >= 16);
    CHECK(readU16(bytes, fmtValue.payload + 0) == 3); // WAVE_FORMAT_IEEE_FLOAT
    CHECK(readU16(bytes, fmtValue.payload + 2) == kChannels);
    CHECK(readU32(bytes, fmtValue.payload + 4) == kSampleRate);
    CHECK(readU32(bytes, fmtValue.payload + 8) == kSampleRate * kChannels * 4); // byte rate
    CHECK(readU16(bytes, fmtValue.payload + 12) == kChannels * 4);              // block align
    CHECK(readU16(bytes, fmtValue.payload + 14) == 32);

    const std::optional<WavChunk> data = findChunk(bytes, "data");
    const auto& dataValue = requireValue(data);
    CHECK(dataValue.size == kSamples * sizeof(float));
    REQUIRE(dataValue.payload + (kSamples * sizeof(float)) <= bytes.size());
    std::vector<float> raw(kSamples);
    std::memcpy(raw.data(), bytes.data() + dataValue.payload, kSamples * sizeof(float));
    CHECK(raw == expected);
}

// SC-023 C++ half (FR-025): with the WAV ring set to 1 block and the writer thread held by the test seam, process.stats
// during the run and the stop reply report wavRingOverflows > 0; each overflow drops one block (plan §3.11), so the WAV
// holds (blocks - overflows) · blockSize frames.
TEST_CASE("KrateDemoHost_CountsWavRingOverflow", "[krate-demo][host][wav]")
{
    constexpr std::uint64_t kBlockSize = 256;

    HostSessionFixture fx("CountsWavRingOverflow");
    fx.loadFixture();
    const nlohmann::json effective = fx.call(
        "process.configure", {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}, {"wavRingBlocks", 1}});
    CHECK(effective.value("wavRingBlocks", 0) == 1);

    const std::filesystem::path wav = fx.path("overflow.wav");
    HoldWriterGuard hold; // destroyed before fx: the writer is never left held for the teardown
    fx.call("process.start", {{"wavPath", wav.string()}});
    REQUIRE(waitForAudioBlocks(fx, 16, std::chrono::seconds{30}));

    const nlohmann::json stats = fx.call("process.stats");
    CHECK(stats.value("processing", false));
    const std::uint64_t statsOverflows = asU64(stats.at("wavRingOverflows"));
    CHECK(statsOverflows > 0);

    HoldWriterGuard::release(); // the stop's wav_closed step runs on the writer
    const nlohmann::json stop = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
    const std::uint64_t stopOverflows = asU64(stop.at("wavRingOverflows"));
    CHECK(stopOverflows > 0);
    CHECK(stopOverflows >= statsOverflows);

    const std::uint64_t blocks = asU64(stop.at("blocks"));
    REQUIRE(stopOverflows <= blocks);
    CHECK(asU64(stop.at("wavFrames")) == (blocks - stopOverflows) * kBlockSize);
    CHECK(readWav(wav).frames == asU64(stop.at("wavFrames")));
}
