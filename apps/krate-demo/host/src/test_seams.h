// Krate Demo host: the test seams (plan §3.20 `TestSeams`, PD12; tasks T002 item 3). Every field defaults to off. They
// are set only through HostTestAccess, which the core declares a friend of and only tests/ defines: no parameter,
// environment variable, command-line argument or protocol field reaches a seam.
#pragma once

#include <atomic>
#include <cstdint>

namespace Krate::DemoHost {

struct TestSeams {
    std::atomic<void (*)()> onAudioBlock{nullptr};       // SC-017 positive control: one new on the audio thread
    std::atomic<bool> holdWriter{false};                 // SC-023: WAV ring overflow
    std::atomic<bool> holdUi{false};                     // SC-016: the UI thread is held from the dispatcher's pump
    std::atomic<std::int64_t> releaseUiAtBlock{-1};      // SC-016: holdUi ends once the audio block counter reaches it
    std::atomic<bool> audioThreadOptedIn{false};         // FR-125: the audio thread's tAllocationTrackThisThread readback
    std::atomic<void (*)()> onAudioThreadStart{nullptr}; // tests opt the audio thread into the allocation detector here
    std::atomic<void (*)()> onUiTick{nullptr};           // the holdUi hook: run from the dispatcher's 50 ms pump tick
    std::atomic<void (*)()> onAfterLiveFold{nullptr};    // FR-031: between a block's live-point fold and its publish
};

// The process's one TestSeams (a function-local static: one instance across the core library, the exe and the tests).
[[nodiscard]] inline TestSeams& testSeams() noexcept
{
    static TestSeams seams;
    return seams;
}

} // namespace Krate::DemoHost
