// Krate Demo Phase 1 host spike: 32-bit float stereo WAV writer, writer thread only (plan §3.2.5 "WAV", FR-024).
// Never shipped.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace KrateDemo::Probe {

class WavWriter {
public:
    WavWriter(const std::filesystem::path& path, uint32_t sampleRate, uint16_t channels);
    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    // Interleaves left and right and appends `frames` frames.
    void append(const float* left, const float* right, std::size_t frames);
    // Patches the RIFF, fact and data sizes and closes the file.
    void finalize();
    [[nodiscard]] uint64_t frames() const noexcept;

private:
    std::ofstream out_;
    uint16_t channels_;
    uint64_t frames_ = 0;
    std::vector<float> interleaved_; // grows to the largest append; writer thread only
};

} // namespace KrateDemo::Probe
