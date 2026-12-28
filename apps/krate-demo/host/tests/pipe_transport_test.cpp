// Krate Demo host tests: the production line transport over anonymous pipes (specs/krate-demo-phase5 tasks.md T022,
// plan §3.6, PD9, §7.1 row PD9; FR-083, FR-087; tasks.md correction 4: the stdin-is-a-pipe startup check).
//
// Every tryReadLine call runs on a helper thread under a hang guard, so an implementation that blocks fails the case by
// assertion instead of hanging the shard: the guard expiring is a FAIL_CHECK, after which the case writes a newline to
// the pipe (or closes it) to release the read and joins. The guard is a hang guard, not a timing bar.

#include "host_test_support.h"
#include "pipe_transport.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace Krate::DemoHost::Test {
using Krate::DemoFixture::Test::requireValue;

namespace {

using Read = LineTransport::Read;

constexpr std::chrono::seconds kHangGuard{10};

// One anonymous pipe; closes what it still holds.
struct PipePair {
    HANDLE read = nullptr;
    HANDLE write = nullptr;

    PipePair()
    {
        if (CreatePipe(&read, &write, nullptr, 0) == FALSE) {
            read = nullptr;
            write = nullptr;
        }
    }
    ~PipePair()
    {
        closeRead();
        closeWrite();
    }
    PipePair(const PipePair&) = delete;
    PipePair& operator=(const PipePair&) = delete;

    [[nodiscard]] bool ok() const noexcept { return read != nullptr && write != nullptr; }
    void closeRead() noexcept
    {
        if (read != nullptr) {
            CloseHandle(read);
            read = nullptr;
        }
    }
    void closeWrite() noexcept
    {
        if (write != nullptr) {
            CloseHandle(write);
            write = nullptr;
        }
    }
};

// The input pipe the transport reads and the output pipe it would write; the transport owns neither handle.
struct PipeRig {
    PipePair input;
    PipePair output;
};

bool writeAllToPipe(HANDLE handle, std::string_view bytes)
{
    while (!bytes.empty()) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), std::size_t{64} * 1024));
        if (WriteFile(handle, bytes.data(), chunk, &written, nullptr) == FALSE || written == 0)
            return false;
        bytes.remove_prefix(written);
    }
    return true;
}

struct ReadResult {
    Read read = Read::NoData;
    std::string line;
};

// tryReadLine on a helper thread. nullopt = it did not return within the guard (a block): the case fails, and the
// read is released by a newline written to the pipe while its write end is open.
std::optional<ReadResult> guardedRead(PipeTransport& transport, PipePair& pipe)
{
    std::atomic<bool> done{false};
    ReadResult result;
    std::thread reader([&] {
        std::string line;
        result.read = transport.tryReadLine(line);
        result.line = std::move(line);
        done.store(true, std::memory_order_release);
    });

    const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
    while (!done.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});

    const bool returned = done.load(std::memory_order_acquire);
    if (!returned) {
        FAIL_CHECK("PipeTransport::tryReadLine blocked for " << kHangGuard.count() << " s");
        if (pipe.write != nullptr)
            (void)writeAllToPipe(pipe.write, "\n");
    }
    reader.join();
    if (!returned)
        return std::nullopt;
    return result;
}

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(std::string_view name)
        : path(std::filesystem::temp_directory_path() /
               ("krate-demo-host-" + std::to_string(GetCurrentProcessId()) + "-" + std::string(name)))
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

} // namespace

TEST_CASE("KrateDemoHost_PipeTransportReadsLines", "[krate-demo][host][ipc]")
{
    SECTION("NoData while the pipe is empty, never a block")
    {
        PipeRig rig;
        REQUIRE(rig.input.ok());
        REQUIRE(rig.output.ok());
        PipeTransport transport(rig.input.read, rig.output.write);

        for (int i = 0; i < 3; ++i) {
            const auto result = guardedRead(transport, rig.input);
            const auto& resultValue = requireValue(result);
            CHECK(resultValue.read == Read::NoData);
            CHECK(resultValue.line.empty());
        }
    }

    SECTION("a line written in two halves 5 ms apart is read once, whole")
    {
        PipeRig rig;
        REQUIRE(rig.input.ok());
        REQUIRE(rig.output.ok());
        PipeTransport transport(rig.input.read, rig.output.write);

        const std::string first = R"({"jsonrpc":"2.0","protocol":1,)";
        const std::string second = R"("id":1,"method":"host.ping","params":{}})";

        REQUIRE(writeAllToPipe(rig.input.write, first));
        const auto afterFirst = guardedRead(transport, rig.input);
        const auto& afterFirstValue = requireValue(afterFirst);
        CHECK(afterFirstValue.read == Read::NoData); // half a line is never returned

        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        REQUIRE(writeAllToPipe(rig.input.write, second + "\n"));

        int lines = 0;
        std::string whole;
        for (int i = 0; i < 3; ++i) {
            const auto result = guardedRead(transport, rig.input);
            const auto& resultValue = requireValue(result);
            if (resultValue.read == Read::Line) {
                ++lines;
                whole = resultValue.line;
            } else {
                CHECK(resultValue.read == Read::NoData);
            }
        }
        CHECK(lines == 1);
        CHECK(whole == first + second);
    }

    SECTION("a 1 MiB line is read whole")
    {
        PipeRig rig;
        REQUIRE(rig.input.ok());
        REQUIRE(rig.output.ok());
        PipeTransport transport(rig.input.read, rig.output.write);

        const std::string big(std::size_t{1024} * 1024, 'x');
        std::atomic<bool> writeOk{false};
        // The pipe buffer is far smaller than 1 MiB: the writer blocks until the transport drains it.
        std::thread writer([&] { writeOk.store(writeAllToPipe(rig.input.write, big + "\n")); });

        std::optional<ReadResult> got;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{30};
        while (std::chrono::steady_clock::now() < deadline) {
            const auto result = guardedRead(transport, rig.input);
            if (!result.has_value() || result->read != Read::NoData) {
                got = result;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }

        // Release a writer still blocked on a full pipe (a transport that stopped reading), then join it. No REQUIRE
        // runs between the writer's start and this join.
        if (!got.has_value() || got->read != Read::Line)
            rig.input.closeRead();
        writer.join();

        const auto& gotValue = requireValue(got);
        CHECK(gotValue.read == Read::Line);
        CHECK(gotValue.line.size() == big.size());
        CHECK(gotValue.line == big);
        CHECK(writeOk.load());
    }

    SECTION("closing the write end gives Eof (ERROR_BROKEN_PIPE)")
    {
        PipeRig rig;
        REQUIRE(rig.input.ok());
        REQUIRE(rig.output.ok());
        PipeTransport transport(rig.input.read, rig.output.write);

        rig.input.closeWrite();

        const auto eof = guardedRead(transport, rig.input);
        const auto& eofValue = requireValue(eof);
        CHECK(eofValue.read == Read::Eof);
    }

    SECTION("a file handle is refused as not a pipe (exit-2 path)")
    {
        TempDir dir{"pipe-transport"};
        const std::filesystem::path filePath = dir.path / "not-a-pipe.txt";
        HANDLE file = CreateFileW(filePath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(file != INVALID_HANDLE_VALUE);

        PipePair pipe;
        REQUIRE(pipe.ok());
        CHECK(PipeTransport::isPipe(pipe.read));
        CHECK_FALSE(PipeTransport::isPipe(file));

        // HostApp::checkStartup refuses a non-pipe stdin with exit 2 (plan §3.20: `--log <abs path>` is parsed first,
        // then stdin is checked, then the session directories). stdin is swapped for the case and restored.
        HANDLE previousStdin = GetStdHandle(STD_INPUT_HANDLE);
        REQUIRE(SetStdHandle(STD_INPUT_HANDLE, file) != FALSE);
        int code = -1;
        {
            StartOptions options;
            code = HostApp::checkStartup({"--log", (dir.path / "host.log").string()}, options);
        }
        SetStdHandle(STD_INPUT_HANDLE, previousStdin);
        CloseHandle(file);
        CHECK(code == kExitUsage);
    }
}

} // namespace Krate::DemoHost::Test
