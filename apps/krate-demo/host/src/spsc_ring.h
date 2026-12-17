// Krate Demo host: single-producer single-consumer ring of an exact configured capacity (plan §3.11, PD10). Header-only;
// it allocates in its constructor only, never later. The configured capacity is the exact usable count: storage is the
// next power of two at or above it, head and tail are monotonic 64-bit counters on their own 64-byte lines, and tryPush
// refuses when head - tail == capacity (no slot is sacrificed, no capacity is rounded up).
#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace Krate::DemoHost {

template <class T>
class SpscRing {
public:
    explicit SpscRing(std::size_t capacity) // allocates here (configure), never later; capacity >= 1
        : capacity_(capacity), mask_(std::bit_ceil(capacity) - 1),
          slots_(std::make_unique<T[]>(mask_ + 1))
    {
    }
    SpscRing(const SpscRing&) = delete;
    SpscRing& operator=(const SpscRing&) = delete;

    bool tryPush(const T& value) noexcept // producer only; false = full (the value is not stored)
    {
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        const std::uint64_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail >= capacity_)
            return false;
        slots_[static_cast<std::size_t>(head) & mask_] = value;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool tryPop(T& out) noexcept // consumer only; false = empty (out unchanged)
    {
        const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
        const std::uint64_t head = head_.load(std::memory_order_acquire);
        if (head == tail)
            return false;
        out = slots_[static_cast<std::size_t>(tail) & mask_];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t sizeApprox() const noexcept
    {
        // tail first: the head never falls behind a tail read earlier, so the difference never wraps.
        const std::uint64_t tail = tail_.load(std::memory_order_acquire);
        const std::uint64_t head = head_.load(std::memory_order_acquire);
        return static_cast<std::size_t>(head - tail);
    }

    [[nodiscard]] std::size_t capacity() const noexcept // exactly the configured count
    {
        return capacity_;
    }

private:
    static constexpr std::size_t kLine = 64;
    static constexpr std::size_t kColdBytes = 2 * sizeof(std::size_t) + sizeof(std::unique_ptr<T[]>);

    // Read-only after construction. The explicit padding fills every line, so the compiler inserts none (no C4324).
    std::size_t capacity_;
    std::size_t mask_;
    std::unique_ptr<T[]> slots_;
    [[maybe_unused]] char coldPad_[kLine - kColdBytes % kLine]{};
    alignas(kLine) std::atomic<std::uint64_t> head_{0}; // written by the producer only
    [[maybe_unused]] char headPad_[kLine - sizeof(std::atomic<std::uint64_t>)]{};
    alignas(kLine) std::atomic<std::uint64_t> tail_{0}; // written by the consumer only
    [[maybe_unused]] char tailPad_[kLine - sizeof(std::atomic<std::uint64_t>)]{};
};

} // namespace Krate::DemoHost
