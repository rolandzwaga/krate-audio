// Krate Demo host tests: the exact-capacity rings and the synchronisation wrapper's seam counters
// (specs/krate-demo-phase5 tasks.md T022, plan §3.2, §3.11, PD8, PD10; FR-029, FR-124).

#include "host_test_support.h"
#include "audio_ring.h"
#include "host_clock.h"
#include "host_sync.h"
#include "spsc_ring.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

namespace Krate::DemoHost::Test {
namespace {

// Runs `fn` on a new thread whose role is `role`, then joins it (the joining thread is the test's own, role Other).
void runWithRole(sync::ThreadRole role, const std::function<void()>& fn)
{
    std::thread worker([&] {
        sync::setThisThreadRole(role, L"krate-demo-host-sync-test");
        fn();
    });
    worker.join();
}

// The value of channel `channel`, frame `frame` of the `block`-th block pushed.
float sampleOf(std::uint32_t block, std::uint32_t channel, std::uint32_t frame)
{
    return static_cast<float>(block * 100u + channel * 10u + frame);
}

} // namespace

// ------------------------------------------------------------------------------
// KrateDemoHost_RingsHoldExactCapacity (plan §3.11; green from T050)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_RingsHoldExactCapacity", "[krate-demo][host][sync]")
{
    SECTION("SpscRing of 1, 64 and 100 holds exactly that many, in order, across a wrap")
    {
        for (const std::size_t capacity : {std::size_t{1}, std::size_t{64}, std::size_t{100}}) {
            INFO("capacity " << capacity);
            SpscRing<int> ring(capacity);
            CHECK(ring.capacity() == capacity);

            for (int round = 0; round < 2; ++round) {
                INFO("round " << round);
                const int base = round * 1000;
                std::size_t accepted = 0;
                for (std::size_t i = 0; i < capacity; ++i)
                    if (ring.tryPush(base + static_cast<int>(i)))
                        ++accepted;
                CHECK(accepted == capacity);
                CHECK_FALSE(ring.tryPush(-1)); // the next push is refused
                CHECK(ring.sizeApprox() == capacity);

                std::vector<int> expected;
                std::vector<int> popped;
                for (std::size_t i = 0; i < capacity; ++i) {
                    expected.push_back(base + static_cast<int>(i));
                    int value = -1;
                    if (ring.tryPop(value))
                        popped.push_back(value);
                }
                CHECK(popped == expected);
                int none = -7;
                CHECK_FALSE(ring.tryPop(none));
                CHECK(none == -7);
                CHECK(ring.sizeApprox() == 0);
            }
        }
    }

    SECTION("AudioRing of 1 and 3 blocks holds exactly that many blocks, in order, across a wrap")
    {
        constexpr std::uint32_t kBlockSize = 4;
        constexpr std::uint32_t kChannels = 2;
        for (const std::uint32_t blocks : {std::uint32_t{1}, std::uint32_t{3}}) {
            INFO("blocks " << blocks);
            AudioRing ring(blocks, kBlockSize, kChannels);

            std::uint32_t pushedBlocks = 0;
            for (int round = 0; round < 2; ++round) {
                INFO("round " << round);
                const std::uint32_t firstBlock = pushedBlocks;
                std::uint32_t accepted = 0;
                for (std::uint32_t b = 0; b < blocks; ++b) {
                    std::array<std::array<float, kBlockSize>, kChannels> data{};
                    for (std::uint32_t c = 0; c < kChannels; ++c)
                        for (std::uint32_t f = 0; f < kBlockSize; ++f)
                            data[c][f] = sampleOf(pushedBlocks, c, f);
                    const std::array<const float*, kChannels> channels = {data[0].data(), data[1].data()};
                    if (ring.tryPushBlock(channels.data(), kBlockSize))
                        ++accepted;
                    ++pushedBlocks;
                }
                CHECK(accepted == blocks);

                std::array<std::array<float, kBlockSize>, kChannels> extra{};
                const std::array<const float*, kChannels> extraChannels = {extra[0].data(), extra[1].data()};
                CHECK_FALSE(ring.tryPushBlock(extraChannels.data(), kBlockSize)); // the next block is refused
                CHECK(ring.overflows() == static_cast<std::uint64_t>(round + 1));

                std::uint32_t poppedBlocks = 0;
                std::uint32_t wrongSamples = 0;
                for (std::uint32_t b = 0; b < blocks; ++b) {
                    std::vector<float> interleaved(static_cast<std::size_t>(kBlockSize) * kChannels, -1.0f);
                    std::uint32_t frames = 0;
                    if (!ring.tryPopBlock(interleaved, frames))
                        continue;
                    ++poppedBlocks;
                    CHECK(frames == kBlockSize);
                    REQUIRE(interleaved.size() >= static_cast<std::size_t>(kBlockSize) * kChannels);
                    for (std::uint32_t f = 0; f < kBlockSize; ++f)
                        for (std::uint32_t c = 0; c < kChannels; ++c)
                            if (interleaved[static_cast<std::size_t>(f) * kChannels + c] !=
                                sampleOf(firstBlock + b, c, f))
                                ++wrongSamples;
                }
                CHECK(poppedBlocks == blocks);
                CHECK(wrongSamples == 0);

                std::vector<float> none;
                std::uint32_t noneFrames = 0;
                CHECK_FALSE(ring.tryPopBlock(none, noneFrames));
            }
        }
    }
}

// ------------------------------------------------------------------------------
// KrateDemoHost_SyncWrappersCountByRole (plan §3.2; green from T050)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_SyncWrappersCountByRole", "[krate-demo][host][sync]")
{
    sync::resetSeamCounts();

    SECTION("audio role: Mutex::lock is one audio wait; PacingTimer::waitUntil is none")
    {
        sync::Mutex mutex;
        runWithRole(sync::ThreadRole::Audio, [&] {
            mutex.lock();
            mutex.unlock();
        });
        CHECK(sync::seamCounts().audioWaits == 1);
        CHECK(sync::seamCounts().ipcWaits == 0);

        runWithRole(sync::ThreadRole::Audio, [] {
            sync::PacingTimer timer;
            timer.waitUntil(steadyNowNs() + 1'000'000); // 1 ms ahead
        });
        CHECK(sync::seamCounts().audioWaits == 1); // unchanged
    }

    SECTION("ipc role: Event::waitFor is one ipc wait; Mutex::lock is none")
    {
        sync::Event event;
        runWithRole(sync::ThreadRole::Ipc, [&] { (void)event.waitFor(std::chrono::milliseconds{1}); });
        CHECK(sync::seamCounts().ipcWaits == 1);
        CHECK(sync::seamCounts().audioWaits == 0);

        sync::Mutex mutex;
        runWithRole(sync::ThreadRole::Ipc, [&] {
            mutex.lock();
            mutex.unlock();
        });
        CHECK(sync::seamCounts().ipcWaits == 1); // unchanged
    }

    SECTION("resetSeamCounts zeroes every counter")
    {
        sync::Mutex mutex;
        runWithRole(sync::ThreadRole::Audio, [&] {
            mutex.lock();
            mutex.unlock();
        });
        sync::Event event;
        runWithRole(sync::ThreadRole::Ipc, [&] { (void)event.waitFor(std::chrono::milliseconds{1}); });
        sync::noteOffUiCall("sync_test");
        sync::noteHandlerCallOnAudio();
        sync::noteHandlerCallOffUi();

        const sync::SeamCounts before = sync::seamCounts();
        CHECK(before.audioWaits == 1);
        CHECK(before.ipcWaits == 1);
        CHECK(before.offUiCalls == 1);
        CHECK(before.handlerCallsOnAudio == 1);
        CHECK(before.handlerCallsOffUi == 1);

        sync::resetSeamCounts();
        const sync::SeamCounts after = sync::seamCounts();
        CHECK(after.offUiCalls == 0);
        CHECK(after.audioWaits == 0);
        CHECK(after.ipcWaits == 0);
        CHECK(after.handlerCallsOnAudio == 0);
        CHECK(after.handlerCallsOffUi == 0);
    }

    sync::resetSeamCounts(); // leave the process-wide counters as a fresh process has them
}

} // namespace Krate::DemoHost::Test
