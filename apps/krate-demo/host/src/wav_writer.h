// Krate Demo host: the run's WAV file (plan §3.11; FR-025, FR-026). RIFF/WAVE, format tag 3 (IEEE float), 32-bit,
// interleaved. open / finalize run on the writer thread (open may run on the UI thread before the writer starts);
// write on the writer thread.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

namespace Krate::DemoHost {

class WavWriter {
public:
    WavWriter();
    ~WavWriter();   // closes an open file without patching it
    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    bool open(const std::filesystem::path& file, std::uint32_t sampleRate, std::uint16_t channels);
    bool write(const float* interleaved, std::uint32_t frames);
    bool finalize();                                  // patches the RIFF and data sizes, closes
    [[nodiscard]] std::uint64_t frames() const noexcept;

private:
    struct State; // the file and the counts (wav_writer.cpp)
    std::unique_ptr<State> state_;
};

} // namespace Krate::DemoHost
