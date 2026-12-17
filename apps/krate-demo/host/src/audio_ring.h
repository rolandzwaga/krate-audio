// Krate Demo host: the audio-to-writer ring of output blocks (plan §3.11, PD10; FR-025, FR-026). Blocks of interleaved
// float, capacity wavRingBlocks blocks, exact usable count as SpscRing's (wavRingBlocks 1 holds one block, SC-023).
// Header-only; it allocates in its constructor only. Producer: the audio thread. Consumer: the writer thread.
#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Krate::DemoHost {

class AudioRing {
public:
    AudioRing(std::uint32_t blocks, std::uint32_t blockSize, std::uint32_t channels)
    {
        const std::size_t slots = std::bit_ceil(static_cast<std::size_t>(blocks)); // storage: next power of two
        cold_.mask = slots - 1;
        cold_.blocks = blocks;
        cold_.blockSize = blockSize;
        cold_.channels = channels;
        cold_.samples.assign(slots * blockSize * channels, 0.0f);
        cold_.frames.assign(slots, 0u);
    }
    AudioRing(const AudioRing&) = delete;
    AudioRing& operator=(const AudioRing&) = delete;

    // Audio thread: one block of `frames` frames from per-channel pointers. false = overflow (counted, block dropped).
    // A block longer than blockSize cannot be stored and is refused the same way (configure sizes it, so never hit).
    bool tryPushBlock(const float* const* channels, std::uint32_t frames) noexcept
    {
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        const std::uint64_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail >= cold_.blocks || frames > cold_.blockSize) {
            overflows_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        const std::size_t slot = static_cast<std::size_t>(head) & cold_.mask;
        float* dst = cold_.samples.data() + slot * cold_.blockSize * cold_.channels;
        for (std::uint32_t f = 0; f < frames; ++f)
            for (std::uint32_t c = 0; c < cold_.channels; ++c)
                dst[static_cast<std::size_t>(f) * cold_.channels + c] = channels[c][f];
        cold_.frames[slot] = frames;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Writer thread: the oldest block, interleaved, into `interleaved` (resized by the caller's thread). false = empty.
    bool tryPopBlock(std::vector<float>& interleaved, std::uint32_t& frames)
    {
        const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
        const std::uint64_t head = head_.load(std::memory_order_acquire);
        if (head == tail)
            return false;
        const std::size_t slot = static_cast<std::size_t>(tail) & cold_.mask;
        const float* src = cold_.samples.data() + slot * cold_.blockSize * cold_.channels;
        frames = cold_.frames[slot];
        interleaved.assign(src, src + static_cast<std::size_t>(frames) * cold_.channels);
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::uint64_t overflows() const noexcept
    {
        return overflows_.load(std::memory_order_relaxed);
    }

private:
    static constexpr std::size_t kLine = 64;

    // Read-only after construction, except one frames entry per pushed slot (published by the head's release).
    struct Cold {
        std::vector<float> samples; // slots x blockSize x channels, interleaved per slot
        std::vector<std::uint32_t> frames; // frames held by each slot
        std::size_t mask = 0;
        std::uint32_t blocks = 0; // the exact usable count
        std::uint32_t blockSize = 0;
        std::uint32_t channels = 0;
    };

    // The explicit padding fills every line, so the compiler inserts none (no C4324).
    Cold cold_;
    [[maybe_unused]] char coldPad_[kLine - sizeof(Cold) % kLine]{};
    alignas(kLine) std::atomic<std::uint64_t> head_{0};      // written by the producer only
    std::atomic<std::uint64_t> overflows_{0};                // written by the producer only
    [[maybe_unused]] char headPad_[kLine - 2 * sizeof(std::atomic<std::uint64_t>)]{};
    alignas(kLine) std::atomic<std::uint64_t> tail_{0};      // written by the consumer only
    [[maybe_unused]] char tailPad_[kLine - sizeof(std::atomic<std::uint64_t>)]{};
};

} // namespace Krate::DemoHost
