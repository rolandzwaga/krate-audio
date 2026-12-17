// Krate Demo host tests: the system VST3 folder guard (specs/krate-demo-phase5 tasks.md T023; plan §3.8, §7.1 row
// SC-002; FR-002, SC-002). The seven refusal cases are P1-01's (specs/krate-demo/probes/results.md:20-26, :35): each of
// the three roots, upper case, forward slashes, `..`, and a junction into a root. The roots are stub directories under
// the case's temp dir, put in front of the guard through LOCALAPPDATA, CommonProgramFiles and CommonProgramFiles(x86)
// for the case only (restored at its end); no case reads or writes a real system folder.
//
// makeTestJunction is the one SC-002 junction helper (plan §7.1 row SC-002, §3.9): session_env_test.cpp declares and
// uses it too.

#include "host_test_support.h"

#include "module_path_guard.h"
#include "fixture_test_optional.h"

#include "scoped_settings_dir.h" // readEnv / writeEnv (tests/test_helpers)

#include <catch2/catch_test_macros.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Krate::DemoHost::Test {

// A directory junction at `link` (created here; it must not exist) pointing at the existing directory `target`, made
// with DeviceIoControl(FSCTL_SET_REPARSE_POINT), which needs no privilege for a mount point
// (https://learn.microsoft.com/en-us/windows/win32/api/winioctl/ni-winioctl-fsctl_set_reparse_point). The buffer is
// REPARSE_DATA_BUFFER's MountPointReparseBuffer (ntifs.h, not in the user-mode SDK headers;
// https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/ns-ntifs-_reparse_data_buffer, updated
// 2025-10-08): ULONG tag, USHORT ReparseDataLength, USHORT Reserved, then four USHORT offsets / byte lengths (lengths
// without the null) and PathBuffer holding the substitute name `\??\<target>` and the print name `<target>`, each
// null-terminated. Remove the link with RemoveDirectoryW (removes the link, never the target). False on failure, with
// nothing left behind.
bool makeTestJunction(const std::filesystem::path& link, const std::filesystem::path& target) // NOLINT(misc-use-internal-linkage): declared and used by session_env_test.cpp, the one SC-002 junction helper
{
    std::error_code ec;
    if (!std::filesystem::create_directory(link, ec) || ec)
        return false;

    const std::wstring printName = std::filesystem::absolute(target).wstring();
    const std::wstring substituteName = L"\\??\\" + printName;
    const std::size_t substituteBytes = substituteName.size() * sizeof(wchar_t);
    const std::size_t printBytes = printName.size() * sizeof(wchar_t);

    constexpr std::size_t kReparseHeader = sizeof(std::uint32_t) + 2 * sizeof(std::uint16_t); // tag, length, reserved
    constexpr std::size_t kMountPointHeader = 4 * sizeof(std::uint16_t);                       // offsets and lengths
    const std::size_t pathBufferBytes = substituteBytes + sizeof(wchar_t) + printBytes + sizeof(wchar_t);
    const std::size_t reparseDataLength = kMountPointHeader + pathBufferBytes;
    if (kReparseHeader + reparseDataLength > static_cast<std::size_t>(MAXIMUM_REPARSE_DATA_BUFFER_SIZE)) {
        RemoveDirectoryW(link.c_str());
        return false;
    }

    std::vector<std::byte> buffer(kReparseHeader + reparseDataLength);
    std::size_t at = 0;
    const auto put16 = [&](std::size_t value) {
        const auto v = static_cast<std::uint16_t>(value);
        std::memcpy(buffer.data() + at, &v, sizeof v);
        at += sizeof v;
    };
    const auto tag = static_cast<std::uint32_t>(IO_REPARSE_TAG_MOUNT_POINT);
    std::memcpy(buffer.data() + at, &tag, sizeof tag);
    at += sizeof tag;
    put16(reparseDataLength);
    put16(0);                                // Reserved
    put16(0);                                // SubstituteNameOffset
    put16(substituteBytes);                  // SubstituteNameLength
    put16(substituteBytes + sizeof(wchar_t)); // PrintNameOffset
    put16(printBytes);                       // PrintNameLength
    std::memcpy(buffer.data() + at, substituteName.c_str(), substituteBytes + sizeof(wchar_t));
    at += substituteBytes + sizeof(wchar_t);
    std::memcpy(buffer.data() + at, printName.c_str(), printBytes + sizeof(wchar_t));

    HANDLE handle = CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        RemoveDirectoryW(link.c_str());
        return false;
    }
    DWORD returned = 0;
    const BOOL set = DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, buffer.data(),
                                     static_cast<DWORD>(buffer.size()), nullptr, 0, &returned, nullptr);
    CloseHandle(handle);
    if (set == FALSE) {
        RemoveDirectoryW(link.c_str());
        return false;
    }
    return true;
}

} // namespace Krate::DemoHost::Test

using Krate::DemoFixture::Test::requireValue;

namespace {

namespace fs = std::filesystem;
using Krate::DemoHost::checkModulePath;
using Krate::DemoHost::HostErrorName;
using Krate::DemoHost::SystemRoots;
using Krate::DemoHost::systemRootsFromEnvironment;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::makeTestJunction;

// Sets one environment variable (through the CRT, so getenv and GetEnvironmentVariableW both see it) for its lifetime;
// std::nullopt removes it. The previous value is restored by the destructor.
class ScopedEnvVar {
public:
    ScopedEnvVar(const char* name, const std::optional<std::string>& value)
        : name_(name), previous_(Krate::TestSupport::readEnv(name))
    {
        Krate::TestSupport::writeEnv(name_, value);
    }
    ~ScopedEnvVar() { Krate::TestSupport::writeEnv(name_, previous_); }
    ScopedEnvVar(const ScopedEnvVar&) = delete;
    ScopedEnvVar& operator=(const ScopedEnvVar&) = delete;
    ScopedEnvVar(ScopedEnvVar&&) = delete;
    ScopedEnvVar& operator=(ScopedEnvVar&&) = delete;

private:
    const char* name_;
    std::optional<std::string> previous_;
};

std::string toUtf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr,
                                         nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// ASCII lower case with '/' as '\', for the suffix test of a root name (the temp paths are ASCII).
std::string foldForCompare(std::string text)
{
    for (char& c : text) {
        if (c == '/')
            c = '\\';
        else if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

bool endsWithFolded(const std::string& text, std::string_view suffix)
{
    const std::string folded = foldForCompare(text);
    return folded.size() >= suffix.size() && folded.ends_with(suffix);
}

// The three stub roots and the seven P1-01 paths, under one temp dir that the destructor removes (junction first).
struct StubRootTree {
    explicit StubRootTree(std::string_view caseTag)
    {
        root = fs::temp_directory_path() /
               ("krate-demo-host-pathguard-" + std::to_string(GetCurrentProcessId()) + "-" + std::string(caseTag));
        std::error_code ec;
        fs::remove_all(root, ec);
        localAppData = root / "localappdata";
        commonProgramFiles = root / "commonprogramfiles";
        commonProgramFilesX86 = root / "commonprogramfiles-x86";
        fs::create_directories(localAppData / "Programs" / "Common" / "VST3" / "Stub.vst3");
        fs::create_directories(commonProgramFiles / "VST3" / "Stub.vst3");
        fs::create_directories(commonProgramFilesX86 / "VST3" / "Stub.vst3");
        fs::create_directories(root / "elsewhere" / "Accepted.vst3");
        fs::create_directories(root / "commonprogramfiles" / "VST3x" / "Sibling.vst3");
        junction = root / "junction-to-vst3";
        junctionMade = makeTestJunction(junction, commonProgramFiles / "VST3");
    }
    ~StubRootTree()
    {
        if (junctionMade)
            RemoveDirectoryW(junction.c_str());
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    StubRootTree(const StubRootTree&) = delete;
    StubRootTree& operator=(const StubRootTree&) = delete;
    StubRootTree(StubRootTree&&) = delete;
    StubRootTree& operator=(StubRootTree&&) = delete;

    fs::path root;
    fs::path localAppData;
    fs::path commonProgramFiles;
    fs::path commonProgramFilesX86;
    fs::path junction;
    bool junctionMade = false;
};

// The environment pointing the three system roots at the stubs, for the case's lifetime.
struct StubRootEnvironment {
    explicit StubRootEnvironment(const StubRootTree& tree)
        : localAppData("LOCALAPPDATA", tree.localAppData.string()),
          commonProgramFiles("CommonProgramFiles", tree.commonProgramFiles.string()),
          commonProgramFilesX86("CommonProgramFiles(x86)", tree.commonProgramFilesX86.string())
    {
    }
    ScopedEnvVar localAppData;
    ScopedEnvVar commonProgramFiles;
    ScopedEnvVar commonProgramFilesX86;
};

constexpr std::string_view kRootLocalAppData = R"(\localappdata\programs\common\vst3)";
constexpr std::string_view kRootCommon = "\\commonprogramfiles\\vst3";
constexpr std::string_view kRootCommonX86 = "\\commonprogramfiles-x86\\vst3";

struct RefusalCase {
    std::string name;
    std::wstring path;
    std::string_view rootSuffix; // the root the refusal names
};

// P1-01's seven cases (results.md:20-26), in its order.
std::vector<RefusalCase> sevenCases(const StubRootTree& tree)
{
    const std::wstring local = (tree.localAppData / "Programs" / "Common" / "VST3" / "Stub.vst3").wstring();
    const std::wstring common = (tree.commonProgramFiles / "VST3" / "Stub.vst3").wstring();
    const std::wstring commonX86 = (tree.commonProgramFilesX86 / "VST3" / "Stub.vst3").wstring();

    std::wstring upper = common;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
    std::wstring forward = local;
    std::replace(forward.begin(), forward.end(), L'\\', L'/');
    const std::wstring dotDot = tree.root.wstring() + L"\\elsewhere\\..\\commonprogramfiles-x86\\VST3\\Stub.vst3";
    const std::wstring throughJunction = (tree.junction / "Stub.vst3").wstring();

    return {
        {.name = "root-localappdata", .path = local, .rootSuffix = kRootLocalAppData},
        {.name = "root-commonprogramfiles", .path = common, .rootSuffix = kRootCommon},
        {.name = "root-commonprogramfiles-x86", .path = commonX86, .rootSuffix = kRootCommonX86},
        {.name = "upper-case", .path = upper, .rootSuffix = kRootCommon},
        {.name = "forward-slashes", .path = forward, .rootSuffix = kRootLocalAppData},
        {.name = "dot-dot", .path = dotDot, .rootSuffix = kRootCommonX86},
        {.name = "junction", .path = throughJunction, .rootSuffix = kRootCommon},
    };
}

} // namespace

TEST_CASE("KrateDemoHost_PathGuardResolvesSevenCases", "[krate-demo][host][load]")
{
    const StubRootTree tree("seven");
    REQUIRE(tree.junctionMade);

    SystemRoots roots;
    {
        const StubRootEnvironment environment(tree);
        auto read = systemRootsFromEnvironment();
        REQUIRE(read.ok());
        roots = read.take();
    }
    REQUIRE(roots.roots.size() == 3);

    for (const auto& refusal : sevenCases(tree)) {
        INFO("case " << refusal.name << ": " << toUtf8(refusal.path));
        const auto outcome = checkModulePath(refusal.path, roots);
        REQUIRE_FALSE(outcome.ok());
        const auto& outcomeError = requireValue(outcome.error);
        CHECK(outcomeError.name == HostErrorName::ModulePathRefused);
        REQUIRE(outcomeError.data.contains("root"));
        REQUIRE(outcomeError.data["root"].is_string());
        const auto root = outcomeError.data["root"].get<std::string>();
        INFO("data.root " << root);
        CHECK(endsWithFolded(root, refusal.rootSuffix));
    }

    // A bundle under the temp dir outside the roots is accepted, as its resolved path (no \\?\ prefix).
    {
        const auto outcome = checkModulePath((tree.root / "elsewhere" / "Accepted.vst3").wstring(), roots);
        REQUIRE(outcome.ok());
        const std::string resolved = toUtf8(*outcome.value);
        INFO("resolved " << resolved);
        CHECK(endsWithFolded(resolved, "\\elsewhere\\accepted.vst3"));
        CHECK(resolved.rfind("\\\\?\\", 0) == std::string::npos);
    }

    // The prefix test stops at a separator boundary (plan §3.8): commonprogramfiles\VST3x is not under ...\VST3.
    {
        const auto outcome =
            checkModulePath((tree.commonProgramFiles / "VST3x" / "Sibling.vst3").wstring(), roots);
        CHECK(outcome.ok());
    }

    // A relative path is refused.
    {
        const auto outcome = checkModulePath(L"relative\\Stub.vst3", roots);
        REQUIRE_FALSE(outcome.ok());
        const auto& outcomeError = requireValue(outcome.error);
        CHECK(outcomeError.name == HostErrorName::ModulePathRefused);
    }

    // A missing variable fails closed, each of the three in turn (set and restored by the case).
    for (const char* missing : {"LOCALAPPDATA", "CommonProgramFiles", "CommonProgramFiles(x86)"}) {
        INFO("missing " << missing);
        const StubRootEnvironment environment(tree);
        const ScopedEnvVar unset(missing, std::nullopt);
        CHECK_FALSE(systemRootsFromEnvironment().ok());
    }
}

TEST_CASE("KrateDemoHost_RefusesSystemVst3Folders", "[krate-demo][host][load]")
{
    // Declared before the fixture: the environment is in place before the host starts and restored after it ends.
    const StubRootTree tree("sc002");
    REQUIRE(tree.junctionMade);
    const StubRootEnvironment environment(tree);

    HostSessionFixture fixture("KrateDemoHost_RefusesSystemVst3Folders");

    for (const auto& refusal : sevenCases(tree)) {
        INFO("case " << refusal.name << ": " << toUtf8(refusal.path));
        const auto reply = fixture.request("plugin.load", nlohmann::json{{"path", toUtf8(refusal.path)}});
        REQUIRE_FALSE(reply.result.has_value());
        REQUIRE(reply.error.has_value());
        const auto& error = *reply.error;
        CHECK(error.value("code", 0) == -32002); // module_path_refused (plan §3.3)
        REQUIRE(error.contains("data"));
        CHECK(error["data"].value("name", std::string{}) == "module_path_refused");
        REQUIRE(error["data"].contains("root"));
        REQUIRE(error["data"]["root"].is_string());
        const auto root = error["data"]["root"].get<std::string>();
        INFO("data.root " << root);
        CHECK(endsWithFolded(root, refusal.rootSuffix));
    }

    CHECK(fixture.hostLogEvents("Module::create").empty());
}
