// Krate Demo host: the run's WAV file (plan §3.11).
//
// The chunk layout of the Phase 1 spike's writer (apps/krate-demo/probes/host-spike/src/wav_writer.cpp:9-16, read, not
// compiled in), which probes/analysis/wav.mjs reads:
//   offset  0  "RIFF" <riff size> "WAVE"
//   offset 12  "fmt " 18  WAVEFORMATEX {format tag 3, channels, rate, bytes/s, block align, 32 bits, cbSize 0}
//   offset 38  "fact" 4   <frame count>
//   offset 50  "data" <data size>
//   offset 58  interleaved float frames
// The RIFF, fact and data sizes are written as 0 and patched by finalize(); a killed host leaves them 0.
// WAVE_FORMAT_IEEE_FLOAT = 0x0003 (Windows SDK shared/mmreg.h).
#include "wav_writer.h"

#include <array>
#include <bit>
#include <cstddef>
#include <fstream>
#include <ios>
#include <limits>

namespace Krate::DemoHost {

namespace {

static_assert(std::endian::native == std::endian::little, "the WAV body is written as native floats");

constexpr std::uint16_t kFormatIeeeFloat = 3;
constexpr std::uint16_t kBitsPerSample = 32;
constexpr std::uint32_t kFmtSize = 18; // WAVEFORMATEX with cbSize 0, the non-PCM form
constexpr std::size_t kRiffSizeOffset = 4;
constexpr std::size_t kFactValueOffset = 46;
constexpr std::size_t kDataSizeOffset = 54;
constexpr std::size_t kHeaderBytes = 58;
// The largest data chunk whose RIFF size (header - 8 + data) still fits the 32-bit field.
constexpr std::uint64_t kMaxDataBytes = std::numeric_limits<std::uint32_t>::max() - (kHeaderBytes - 8);

using Header = std::array<char, kHeaderBytes>;

void putU16(Header& b, std::size_t at, std::uint16_t v)
{
    b[at] = static_cast<char>(v & 0xFFu);
    b[at + 1] = static_cast<char>((v >> 8) & 0xFFu);
}

void putU32(Header& b, std::size_t at, std::uint32_t v)
{
    for (std::size_t i = 0; i < 4; ++i)
        b[at + i] = static_cast<char>((v >> (8 * i)) & 0xFFu);
}

void putId(Header& b, std::size_t at, const char (&id)[5])
{
    for (std::size_t i = 0; i < 4; ++i)
        b[at + i] = id[i];
}

void patchU32(std::ofstream& out, std::size_t at, std::uint32_t v)
{
    std::array<char, 4> bytes{};
    for (std::size_t i = 0; i < 4; ++i)
        bytes[i] = static_cast<char>((v >> (8 * i)) & 0xFFu);
    out.seekp(static_cast<std::streamoff>(at));
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

struct WavWriter::State {
    std::ofstream out;
    std::uint16_t channels = 0;
    std::uint64_t frames = 0;
};

WavWriter::WavWriter() : state_(std::make_unique<State>()) {}

WavWriter::~WavWriter() = default;

bool WavWriter::open(const std::filesystem::path& file, std::uint32_t sampleRate, std::uint16_t channels)
{
    State& s = *state_;
    if (s.out.is_open() || channels == 0 || sampleRate == 0)
        return false;
    const std::uint32_t blockAlign = std::uint32_t{channels} * (kBitsPerSample / 8);
    if (blockAlign > std::numeric_limits<std::uint16_t>::max() ||
        std::uint64_t{sampleRate} * blockAlign > std::numeric_limits<std::uint32_t>::max())
        return false;

    s.out.clear();
    s.out.open(file, std::ios::binary | std::ios::out | std::ios::trunc);
    if (!s.out.is_open())
        return false;
    s.channels = channels;
    s.frames = 0;

    Header h{};
    putId(h, 0, "RIFF");
    putU32(h, kRiffSizeOffset, 0); // patched in finalize()
    putId(h, 8, "WAVE");
    putId(h, 12, "fmt ");
    putU32(h, 16, kFmtSize);
    putU16(h, 20, kFormatIeeeFloat);
    putU16(h, 22, channels);
    putU32(h, 24, sampleRate);
    putU32(h, 28, sampleRate * blockAlign);
    putU16(h, 32, static_cast<std::uint16_t>(blockAlign));
    putU16(h, 34, kBitsPerSample);
    putU16(h, 36, 0); // cbSize
    putId(h, 38, "fact");
    putU32(h, 42, 4);
    putU32(h, kFactValueOffset, 0); // patched in finalize()
    putId(h, 50, "data");
    putU32(h, kDataSizeOffset, 0); // patched in finalize()
    s.out.write(h.data(), static_cast<std::streamsize>(h.size()));
    if (!s.out.good()) {
        s.out.close();
        return false;
    }
    return true;
}

bool WavWriter::write(const float* interleaved, std::uint32_t frames)
{
    State& s = *state_;
    if (!s.out.is_open() || !s.out.good())
        return false;
    if (frames == 0)
        return true;
    const std::uint64_t frameBytes = std::uint64_t{s.channels} * sizeof(float);
    if ((s.frames + frames) * frameBytes > kMaxDataBytes)
        return false; // the 32-bit RIFF sizes would overflow
    s.out.write(reinterpret_cast<const char*>(interleaved), static_cast<std::streamsize>(frames * frameBytes));
    if (!s.out.good())
        return false;
    s.frames += frames;
    return true;
}

bool WavWriter::finalize()
{
    State& s = *state_;
    if (!s.out.is_open())
        return false;
    const std::uint64_t dataBytes = s.frames * s.channels * sizeof(float); // <= kMaxDataBytes (write)
    patchU32(s.out, kRiffSizeOffset, static_cast<std::uint32_t>(kHeaderBytes - 8 + dataBytes));
    patchU32(s.out, kFactValueOffset, static_cast<std::uint32_t>(s.frames));
    patchU32(s.out, kDataSizeOffset, static_cast<std::uint32_t>(dataBytes));
    const bool patched = s.out.good();
    s.out.close();
    return patched && !s.out.fail();
}

std::uint64_t WavWriter::frames() const noexcept
{
    return state_->frames;
}

} // namespace Krate::DemoHost
