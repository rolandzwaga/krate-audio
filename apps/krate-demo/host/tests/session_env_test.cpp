// Krate Demo host tests: the settings-directory marker check (specs/krate-demo-phase5 tasks.md T023; plan §3.9, PD16,
// §7.1 row FR-148; FR-148). Drives checkSessionMarker and the testable core checkSessionDirectories(appData,
// userProfile, tempRoots) on directories under a case-owned stand-in temp root; the process environment is never
// changed. The marker fixtures are the session-marker v1 contract's own (apps/krate-demo/contracts/host-session/
// fixtures/{valid,invalid}/marker-*, T012's names), read through KRATE_DEMO_REPO_ROOT.

#include "host_test_support.h"

#include "session_env.h"

#include <catch2/catch_test_macros.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Krate::DemoHost::Test {
// The one SC-002 junction helper, defined in path_guard_test.cpp (plan §7.1 row SC-002, §3.9).
bool makeTestJunction(const std::filesystem::path& link, const std::filesystem::path& target);
} // namespace Krate::DemoHost::Test

namespace {

namespace fs = std::filesystem;
using Krate::DemoHost::checkSessionDirectories;
using Krate::DemoHost::checkSessionMarker;
using Krate::DemoHost::kSessionMarkerName;
using Krate::DemoHost::Test::makeTestJunction;

fs::path markerFixtureDir(std::string_view kind)
{
    return fs::path(KRATE_DEMO_REPO_ROOT) / "apps" / "krate-demo" / "contracts" / "host-session" / "fixtures" /
           std::string(kind);
}

// Every marker-*.json fixture of valid/ or invalid/, sorted.
std::vector<fs::path> markerFixtures(std::string_view kind)
{
    std::vector<fs::path> out;
    for (const auto& entry : fs::directory_iterator(markerFixtureDir(kind))) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && name.starts_with("marker-") && entry.path().extension() == ".json")
            out.push_back(entry.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::set<std::string> fileNames(const std::vector<fs::path>& files)
{
    std::set<std::string> names;
    for (const auto& file : files)
        names.insert(file.filename().string());
    return names;
}

// A case-owned stand-in temp root (plan §3.9: the core takes the temp roots as an argument), removed after every
// junction the case registered.
struct CaseTempRoot {
    explicit CaseTempRoot(std::string_view caseTag)
    {
        root = fs::temp_directory_path() /
               ("krate-demo-host-sessionenv-" + std::to_string(GetCurrentProcessId()) + "-" + std::string(caseTag));
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root);
    }
    ~CaseTempRoot()
    {
        for (const auto& link : junctions)
            RemoveDirectoryW(link.c_str());
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    CaseTempRoot(const CaseTempRoot&) = delete;
    CaseTempRoot& operator=(const CaseTempRoot&) = delete;
    CaseTempRoot(CaseTempRoot&&) = delete;
    CaseTempRoot& operator=(CaseTempRoot&&) = delete;

    fs::path root;
    std::vector<fs::path> junctions; // removed (as links) before the tree
};

// A directory `dir` holding a marker copied from `markerSource` (none when empty).
fs::path makeSessionDir(const fs::path& dir, const fs::path& markerSource)
{
    fs::create_directories(dir);
    if (!markerSource.empty())
        fs::copy_file(markerSource, dir / kSessionMarkerName, fs::copy_options::overwrite_existing);
    return dir;
}

bool accepted(const fs::path& appData, const fs::path& userProfile, const std::vector<std::wstring>& tempRoots)
{
    return checkSessionDirectories(appData.wstring(), userProfile.wstring(),
                                   std::span<const std::wstring>(tempRoots.data(), tempRoots.size()))
        .ok();
}

std::wstring shortPathName(const fs::path& path)
{
    const DWORD size = GetShortPathNameW(path.c_str(), nullptr, 0);
    if (size == 0)
        return {};
    std::wstring out(size, L'\0');
    const DWORD written = GetShortPathNameW(path.c_str(), out.data(), size);
    out.resize(written);
    return out;
}

std::wstring longPathName(const fs::path& path)
{
    const DWORD size = GetLongPathNameW(path.c_str(), nullptr, 0);
    if (size == 0)
        return {};
    std::wstring out(size, L'\0');
    const DWORD written = GetLongPathNameW(path.c_str(), out.data(), size);
    out.resize(written);
    return out;
}

bool sameIgnoringCase(std::wstring_view a, std::wstring_view b)
{
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

} // namespace

TEST_CASE("KrateDemoHost_RefusesInvalidSessionMarker", "[krate-demo][host][session]")
{
    const auto valid = markerFixtures("valid");
    const auto invalid = markerFixtures("invalid");
    // T012's names (tasks.md T012): the iteration below also covers any marker fixture added later.
    const auto validNames = fileNames(valid);
    const auto invalidNames = fileNames(invalid);
    REQUIRE(validNames.count("marker-valid.json") == 1);
    for (const char* name : {"marker-v2.json", "marker-missing-pid.json", "marker-extra-key.json",
                             "marker-string-pid.json"})
        REQUIRE(invalidNames.count(name) == 1);

    for (const auto& file : valid) {
        INFO("valid fixture " << file.filename().string());
        CHECK(checkSessionMarker(file).ok());
    }
    for (const auto& file : invalid) {
        INFO("invalid fixture " << file.filename().string());
        CHECK_FALSE(checkSessionMarker(file).ok());
    }
    CHECK_FALSE(checkSessionMarker(markerFixtureDir("valid") / "no-such-marker.json").ok());

    // The directory check (PD16) on a stand-in temp root T.
    const CaseTempRoot temp("refuse");
    const std::vector<std::wstring> tempRoots{temp.root.wstring()};
    const fs::path& validMarker = valid.front();
    const fs::path appData = makeSessionDir(temp.root / "krate-demo-session-appdata", validMarker);
    const fs::path userProfile = makeSessionDir(temp.root / "krate-demo-session-profile", validMarker);
    // Non-vacuity: the well-formed pair is accepted, so each refusal below is the one change it makes.
    REQUIRE(accepted(appData, userProfile, tempRoots));

    // APPDATA marked and USERPROFILE not, and the reverse.
    const fs::path unmarked = makeSessionDir(temp.root / "krate-demo-session-unmarked", {});
    CHECK_FALSE(accepted(appData, unmarked, tempRoots));
    CHECK_FALSE(accepted(unmarked, userProfile, tempRoots));

    // A marker that fails the v1 contract, on either side.
    int index = 0;
    for (const auto& file : invalid) {
        INFO("invalid marker " << file.filename().string());
        const fs::path bad = makeSessionDir(temp.root / ("krate-demo-session-bad" + std::to_string(index++)), file);
        CHECK_FALSE(accepted(bad, userProfile, tempRoots));
        CHECK_FALSE(accepted(appData, bad, tempRoots));
    }

    // A base name without the krate-demo-session- prefix.
    const fs::path unprefixed = makeSessionDir(temp.root / "other-session", validMarker);
    CHECK_FALSE(accepted(unprefixed, userProfile, tempRoots));
    CHECK_FALSE(accepted(appData, unprefixed, tempRoots));

    // A parent that is not a temp root: nested one level deeper under T, and directly under a directory not listed.
    const fs::path nested = makeSessionDir(temp.root / "nested" / "krate-demo-session-nested", validMarker);
    CHECK_FALSE(accepted(nested, userProfile, tempRoots));
    CHECK_FALSE(accepted(appData, nested, tempRoots));
    const fs::path notRoot = temp.root / "not-a-temp-root";
    const fs::path outside = makeSessionDir(notRoot / "krate-demo-session-outside", validMarker);
    CHECK_FALSE(accepted(outside, userProfile, tempRoots));
    CHECK_FALSE(accepted(appData, outside, tempRoots));
    // ... and accepted once its parent is listed, so the refusal above was the parent's.
    CHECK(accepted(outside, makeSessionDir(notRoot / "krate-demo-session-outside2", validMarker),
                   std::vector<std::wstring>{notRoot.wstring()}));
}

TEST_CASE("KrateDemoHost_SessionDirThroughShortNameAndJunction", "[krate-demo][host][session]")
{
    const auto valid = markerFixtures("valid");
    REQUIRE_FALSE(valid.empty());
    const fs::path& validMarker = valid.front();

    // A long name for T, so the volume gives it an 8.3 name that differs where 8.3 names are enabled.
    CaseTempRoot temp("shortname-and-junction");
    const fs::path appData = makeSessionDir(temp.root / "krate-demo-session-appdata-long", validMarker);
    const fs::path userProfile = makeSessionDir(temp.root / "krate-demo-session-profile-long", validMarker);
    REQUIRE(accepted(appData, userProfile, {temp.root.wstring()}));

    // The temp root given by its 8.3 short name (CI's runner TEMP is one, PD16), and the candidate by its own.
    const std::wstring shortRoot = shortPathName(temp.root);
    const std::wstring longRoot = longPathName(temp.root);
    REQUIRE_FALSE(shortRoot.empty());
    REQUIRE_FALSE(longRoot.empty());
    if (sameIgnoringCase(shortRoot, longRoot)) {
        WARN("8.3 names are disabled on this volume (GetShortPathNameW returned the long name): the short-name half "
             "did not run; the junction half still runs");
    } else {
        CHECK(accepted(appData, userProfile, {shortRoot}));
        const std::wstring shortAppData = shortPathName(appData);
        REQUIRE_FALSE(shortAppData.empty());
        CHECK(accepted(fs::path(shortAppData), userProfile, {longRoot}));
    }

    // Reached through a junction J -> T: the candidate given as J\<session dir>, and the temp root given as J.
    const fs::path junction = fs::temp_directory_path() / ("krate-demo-host-sessionenv-" +
                                                          std::to_string(GetCurrentProcessId()) + "-junction");
    std::error_code ec;
    RemoveDirectoryW(junction.c_str());
    fs::remove_all(junction, ec);
    REQUIRE(makeTestJunction(junction, temp.root));
    temp.junctions.push_back(junction);
    CHECK(accepted(junction / "krate-demo-session-appdata-long", userProfile, {temp.root.wstring()}));
    CHECK(accepted(appData, userProfile, {junction.wstring()}));
}
