// Krate Demo Phase 1 host spike: single-producer single-consumer queue of fixed capacity (plan §3.2.5). Never shipped.
// Header-only and lock-free (atomics with acquire / release); it allocates nothing after construction.
#pragma once

#include <atomic>
#include <cstddef>
#include <memory>

namespace KrateDemo::Probe {

// A ring of N slots. head_ (next slot to read, written by the consumer only) and tail_ (next slot to write, written
// by the producer only) are monotonic counters, each on its own 64-byte line. The slots live on the heap, allocated
// once in the constructor, so a ring of 2^20 frames never sits on a stack. The explicit padding fills every line, so
// the compiler inserts no padding of its own (no MSVC C4324).
template <class T, std::size_t N>
class SpscQueue {
    static_assert(N >= 2 && (N & (N - 1)) == 0, "SpscQueue capacity must be a power of two");

public:
    SpscQueue() : slots_(std::make_unique<T[]>(N)) {}
    SpscQueue(const SpscQueue&) = delete;
    SpscQueue& operator=(const SpscQueue&) = delete;

    // Producer side only. false = full (the value is not stored).
    bool push(const T& value) noexcept
    {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (tail - head >= N)
            return false;
        slots_[tail & kMask] = value;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Consumer side only. false = empty (out is unchanged).
    bool pop(T& out) noexcept
    {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head == tail)
            return false;
        out = slots_[head & kMask];
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Either side; a snapshot that may be stale by the time it is read.
    [[nodiscard]] std::size_t sizeApprox() const noexcept
    {
        // head first: tail never falls behind a head read earlier, so the difference never wraps.
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return tail - head;
    }

private:
    static constexpr std::size_t kMask = N - 1;
    static constexpr std::size_t kLine = 64;

    std::unique_ptr<T[]> slots_;
    [[maybe_unused]] char slotsPad_[kLine - sizeof(std::unique_ptr<T[]>)] {};
    alignas(kLine) std::atomic<std::size_t> head_ {0};
    [[maybe_unused]] char headPad_[kLine - sizeof(std::atomic<std::size_t>)] {};
    alignas(kLine) std::atomic<std::size_t> tail_ {0};
    [[maybe_unused]] char tailPad_[kLine - sizeof(std::atomic<std::size_t>)] {};
};

} // namespace KrateDemo::Probe
