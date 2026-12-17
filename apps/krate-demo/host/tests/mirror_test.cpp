// Krate Demo host tests: the UI mirror coalesces into latest-value slots when its queue is full (specs/krate-demo-phase5
// tasks.md T029 correction 6; plan §3.14; FR-035, FR-039; spec SC-016's unit half). Green from T057.
//
// The Mirror is driven directly: pushes from a thread with role Audio, drains on a thread with role Ui over a
// PluginUiCalls double that records setParamNormalized (plugin_ui_calls.h declares the methods virtual for this). The
// drain's per-entry log lines go to a HostLog opened on a file in the OS temp directory, removed at the end.

#include "host_test_support.h"

#include "host_log.h"
#include "host_sync.h"
#include "mirror.h"
#include "plugin_ui_calls.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace Krate::DemoHost::Test {

namespace {

constexpr Steinberg::Vst::ParamID kIdA = 100; // dump index 0
constexpr Steinberg::Vst::ParamID kIdB = 200; // dump index 1
constexpr int kConcurrentPushes = 100000;
constexpr Steinberg::Vst::ParamID kEncodedIdBase = 1000000;
constexpr double kEncodedScale = 1048576.0; // 2^20 > kConcurrentPushes, so k / 2^20 is exact

// Runs `fn` on a new thread that has taken `role`, and joins it.
void runAs(sync::ThreadRole role, const wchar_t* name, const std::function<void()>& fn)
{
    std::thread thread([role, name, &fn] {
        sync::setThisThreadRole(role, name);
        fn();
    });
    thread.join();
}

// A HostLog on <temp>/krate-demo-host-mirror-<pid>-<case>.log, closed and removed on destruction.
class TempLog {
public:
    explicit TempLog(const std::string& caseName)
        : path_(std::filesystem::temp_directory_path() /
                ("krate-demo-host-mirror-" + std::to_string(GetCurrentProcessId()) + "-" + caseName + ".log")),
          opened_(log_.open(path_))
    {
    }
    ~TempLog()
    {
        log_.close();
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
    TempLog(const TempLog&) = delete;
    TempLog& operator=(const TempLog&) = delete;

    HostLog& log() { return log_; }
    [[nodiscard]] bool opened() const { return opened_; }

private:
    std::filesystem::path path_;
    HostLog log_;
    bool opened_ = false;
};

struct UiCall {
    Steinberg::Vst::ParamID id;
    double value;
    sync::ThreadRole role;
};

// Records every setParamNormalized the drain makes, with the calling thread's role.
class RecordingUiCalls final : public PluginUiCalls {
public:
    RecordingUiCalls() : PluginUiCalls(nullptr) {}

    Steinberg::tresult setParamNormalized(Steinberg::Vst::ParamID id, double value) override
    {
        calls.push_back({.id = id, .value = value, .role = sync::thisThreadRole()});
        return Steinberg::kResultOk;
    }

    std::vector<UiCall> calls;
};

// Checks every applied (id, value) pair against the encoding of entryFor: an id from one push with a value from
// another is a torn read.
class TornCheckingUiCalls final : public PluginUiCalls {
public:
    TornCheckingUiCalls() : PluginUiCalls(nullptr) {}

    Steinberg::tresult setParamNormalized(Steinberg::Vst::ParamID id, double value) override
    {
        ++applied;
        if (id < kEncodedIdBase || value != static_cast<double>(id - kEncodedIdBase) / kEncodedScale)
            ++torn;
        return Steinberg::kResultOk;
    }

    std::uint64_t applied = 0;
    std::uint64_t torn = 0;
};

// Entry i of the deterministic part: dump index i % 2 (A, B, A, B, ...), rising samples, value (i + 1) / 16.
MirrorEntry alternatingEntry(int i)
{
    const bool onA = (i % 2) == 0;
    const std::int64_t sample = 1000 + static_cast<std::int64_t>(i) * 64;
    return MirrorEntry{.sample = sample,
                       .block = sample / 256,
                       .dumpIndex = onA ? 0 : 1,
                       .id = onA ? kIdA : kIdB,
                       .value = static_cast<double>(i + 1) / 16.0,
                       .uploadId = 1,
                       .transition = static_cast<std::uint32_t>(i)};
}

// Push k of the concurrent part: the id encodes k and the value is k / 2^20.
MirrorEntry encodedEntry(int k)
{
    const std::int64_t sample = static_cast<std::int64_t>(k) * 8;
    return MirrorEntry{.sample = sample,
                       .block = sample / 256,
                       .dumpIndex = k % 2,
                       .id = kEncodedIdBase + static_cast<Steinberg::Vst::ParamID>(k),
                       .value = static_cast<double>(k) / kEncodedScale,
                       .uploadId = 0,
                       .transition = 0};
}

bool sameCall(const UiCall& call, const MirrorEntry& entry)
{
    return call.id == entry.id && call.value == entry.value;
}

} // namespace

TEST_CASE("KrateDemoHost_MirrorCoalescesWhenFull", "[krate-demo][host][mirror]")
{
    TempLog tempLog("KrateDemoHost_MirrorCoalescesWhenFull");
    REQUIRE(tempLog.opened());

    // Capacity 4, 2 parameters, 10 pushes alternating the two: 4 fit the queue, 6 go to the latest-value slots.
    Mirror mirror;
    runAs(sync::ThreadRole::Ui, L"krate-demo-test-ui", [&mirror] { mirror.configure(4, 2); });
    std::vector<MirrorEntry> pushed;
    pushed.reserve(10);
    for (int i = 0; i < 10; ++i)
        pushed.push_back(alternatingEntry(i));
    runAs(sync::ThreadRole::Audio, L"krate-demo-test-audio", [&mirror, &pushed] {
        for (const MirrorEntry& entry : pushed)
            mirror.pushFromAudio(entry);
    });
    CHECK(mirror.overflows() == 6);
    CHECK(mirror.hasWork());

    RecordingUiCalls ui;
    std::uint32_t applied = 0;
    runAs(sync::ThreadRole::Ui, L"krate-demo-test-ui",
          [&mirror, &ui, &tempLog, &applied] { applied = mirror.drainOnUi(ui, tempLog.log()); });
    CHECK(applied == 6);
    REQUIRE(ui.calls.size() == 6);
    // The queue first, in sample order ...
    for (std::size_t i = 0; i < 4; ++i) {
        INFO("queued entry " << i);
        CHECK(sameCall(ui.calls[i], pushed[i]));
    }
    // ... then each parameter's last pushed value (A: push 8, B: push 9), one call each.
    const std::vector<UiCall> finals(std::next(ui.calls.begin(), 4), ui.calls.end());
    const auto has = [&finals](const MirrorEntry& entry) {
        return std::count_if(finals.begin(), finals.end(),
                             [&entry](const UiCall& call) { return sameCall(call, entry); }) == 1;
    };
    CHECK(has(pushed[8]));
    CHECK(has(pushed[9]));
    for (const UiCall& call : ui.calls)
        CHECK(call.role == sync::ThreadRole::Ui);
    CHECK_FALSE(mirror.hasWork());
    CHECK(mirror.overflows() == 6);

    // The seqlock: a UI-role reader draining while an Audio-role writer pushes 100000 entries never applies a torn one.
    Mirror concurrent;
    runAs(sync::ThreadRole::Ui, L"krate-demo-test-ui", [&concurrent] { concurrent.configure(4, 2); });
    TornCheckingUiCalls checker;
    std::atomic<bool> pushing{true};
    std::thread drainer([&concurrent, &checker, &tempLog, &pushing] {
        sync::setThisThreadRole(sync::ThreadRole::Ui, L"krate-demo-test-ui");
        while (pushing.load(std::memory_order_acquire) || concurrent.hasWork()) {
            if (concurrent.drainOnUi(checker, tempLog.log()) == 0)
                std::this_thread::yield();
        }
    });
    std::thread pusher([&concurrent, &pushing] {
        sync::setThisThreadRole(sync::ThreadRole::Audio, L"krate-demo-test-audio");
        for (int k = 0; k < kConcurrentPushes; ++k)
            concurrent.pushFromAudio(encodedEntry(k));
        pushing.store(false, std::memory_order_release);
    });
    pusher.join();
    drainer.join();

    CHECK(checker.torn == 0);
    CHECK(checker.applied > 0);
    CHECK(concurrent.overflows() > 0); // non-vacuity: the slots were written while the reader read them
    CHECK_FALSE(concurrent.hasWork());
}

} // namespace Krate::DemoHost::Test
