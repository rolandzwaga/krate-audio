#if defined(_WIN32)

#include "wav_writer.h"

#include <array>
#include <bit>
#include <stdexcept>

// RIFF/WAVE, 32-bit IEEE float, the chunk layout plan §3.2.5 "WAV" names and probes/analysis/wav.mjs reads:
//   offset  0  "RIFF" <riff size> "WAVE"
//   offset 12  "fmt " 18  WAVEFORMATEX {format tag 3, channels, rate, bytes/s, block align, 32 bits, cbSize 0}
//   offset 38  "fact" 4   <frame count>
//   offset 50  "data" <data size>
//   offset 58  interleaved float frames
// The RIFF, fact and data sizes are written as 0 and patched by finalize(); a killed spike leaves them 0, which
// wav.mjs reports as truncated (FR-015). WAVE_FORMAT_IEEE_FLOAT = 0x0003: SDK 10.0.26100.0 shared/mmreg.h:2110.

namespace KrateDemo::Probe {

namespace {

static_assert(std::endian::native == std::endian::little, "the WAV body is written as native floats");

constexpr uint16_t kFormatIeeeFloat = 3;
constexpr uint16_t kBitsPerSample = 32;
constexpr uint32_t kFmtSize = 18; // WAVEFORMATEX with cbSize 0, the non-PCM form
constexpr std::size_t kRiffSizeOffset = 4;
constexpr std::size_t kFactValueOffset = 46;
constexpr std::size_t kDataSizeOffset = 54;
constexpr std::size_t kHeaderBytes = 58;

void putU16(std::array<char, kHeaderBytes>& b, std::size_t at, uint16_t v)
{
    b[at] = static_cast<char>(v & 0xFFu);
    b[at + 1] = static_cast<char>((v >> 8) & 0xFFu);
}

void putU32(std::array<char, kHeaderBytes>& b, std::size_t at, uint32_t v)
{
    for (std::size_t i = 0; i < 4; ++i)
        b[at + i] = static_cast<char>((v >> (8 * i)) & 0xFFu);
}

void putId(std::array<char, kHeaderBytes>& b, std::size_t at, const char (&id)[5])
{
    for (std::size_t i = 0; i < 4; ++i)
        b[at + i] = id[i];
}

void patchU32(std::ofstream& out, std::size_t at, uint32_t v)
{
    std::array<char, 4> bytes {};
    for (std::size_t i = 0; i < 4; ++i)
        bytes[i] = static_cast<char>((v >> (8 * i)) & 0xFFu);
    out.seekp(static_cast<std::streamoff>(at));
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

WavWriter::WavWriter(const std::filesystem::path& path, uint32_t sampleRate, uint16_t channels)
    : out_(path, std::ios::binary | std::ios::trunc), channels_(channels)
{
    if (channels != 2)
        throw std::invalid_argument("WavWriter: append interleaves left and right, so channels must be 2");
    if (!out_)
        throw std::runtime_error("WavWriter: cannot open " + path.string());

    const auto blockAlign = static_cast<uint16_t>(channels * (kBitsPerSample / 8));
    std::array<char, kHeaderBytes> h {};
    putId(h, 0, "RIFF");
    putU32(h, kRiffSizeOffset, 0); // patched in finalize()
    putId(h, 8, "WAVE");
    putId(h, 12, "fmt ");
    putU32(h, 16, kFmtSize);
    putU16(h, 20, kFormatIeeeFloat);
    putU16(h, 22, channels);
    putU32(h, 24, sampleRate);
    putU32(h, 28, sampleRate * blockAlign);
    putU16(h, 32, blockAlign);
    putU16(h, 34, kBitsPerSample);
    putU16(h, 36, 0); // cbSize
    putId(h, 38, "fact");
    putU32(h, 42, 4);
    putU32(h, kFactValueOffset, 0); // patched in finalize()
    putId(h, 50, "data");
    putU32(h, kDataSizeOffset, 0); // patched in finalize()
    out_.write(h.data(), static_cast<std::streamsize>(h.size()));
    if (!out_)
        throw std::runtime_error("WavWriter: cannot write the header of " + path.string());
}

void WavWriter::append(const float* left, const float* right, std::size_t frames)
{
    if (frames == 0)
        return;
    interleaved_.resize(frames * channels_);
    for (std::size_t i = 0; i < frames; ++i) {
        interleaved_[2 * i] = left[i];
        interleaved_[2 * i + 1] = right[i];
    }
    out_.write(reinterpret_cast<const char*>(interleaved_.data()),
               static_cast<std::streamsize>(interleaved_.size() * sizeof(float)));
    if (!out_)
        throw std::runtime_error("WavWriter: write failed");
    frames_ += frames;
}

void WavWriter::finalize()
{
    if (!out_.is_open())
        return;
    // 32-bit RIFF sizes hold about 3.1 hours of 48 kHz stereo float, far beyond any probe run.
    const uint64_t dataBytes = frames_ * channels_ * sizeof(float);
    patchU32(out_, kRiffSizeOffset, static_cast<uint32_t>(kHeaderBytes - 8 + dataBytes));
    patchU32(out_, kFactValueOffset, static_cast<uint32_t>(frames_));
    patchU32(out_, kDataSizeOffset, static_cast<uint32_t>(dataBytes));
    out_.close();
    if (out_.fail())
        throw std::runtime_error("WavWriter: patching the sizes failed");
}

uint64_t WavWriter::frames() const noexcept
{
    return frames_;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
