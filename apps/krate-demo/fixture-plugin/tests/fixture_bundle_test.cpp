// Krate Demo fixture tests: the bundle cases (specs/krate-demo-phase3 tasks.md T062; plan §7.1 rows
// DiscoverAndNegotiateThroughBundle, BundleLocatorRefusesSystemRoots; PD7; FR-007, FR-017, FR-019, SC-002; and
// ProfundumThroughBundle, specs/krate-demo-phase11 tasks.md T083, FR-048, SC-026).
//
// Every bundle is loaded from the build tree by explicit path, through findFixtureBundle / checkBundlePath (PD7), never
// from a system VST3 folder. KrateDemoFixture_ProfundumThroughBundle is hidden ([.]) and runs only in lane B11
// (specs/krate-demo-phase11/evidence/lane-b11-build.mjs), by its case name; an agent never runs it.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_host_adapter.h"
#include "presentation/vst3/presentation_transport.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace Krate::DemoFixture::Test {

namespace {

namespace fs = std::filesystem;

using Steinberg::tresult;
using Steinberg::uint32;

constexpr std::string_view kFixtureBundleName = "KrateDemoFixture";
constexpr std::string_view kConfig = KRATE_DEMO_FIXTURE_CONFIG;

std::string utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::string resultText(tresult result) {
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), "0x%08X", static_cast<unsigned>(result));
    return text.data();
}

// An environment variable as a path; empty when unset. _wgetenv_s, not std::getenv (C4996); the size it reports counts
// the terminating null (https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/getenv-s-wgetenv-s).
fs::path environmentPath(const wchar_t* name) {
    std::size_t needed = 0;
    if (_wgetenv_s(&needed, nullptr, 0, name) != 0 || needed == 0)
        return {};
    std::wstring value(needed, L'\0');
    if (_wgetenv_s(&needed, value.data(), value.size(), name) != 0 || needed == 0)
        return {};
    value.resize(needed - 1);
    return {value};
}

// The FR-019 reference count, read without changing it: addRef() and release() return the new count
// (fobject.cpp:101-123), so release()'s return value is the count before the pair.
uint32 referenceCount(Steinberg::FUnknown* object) {
    object->addRef();
    return object->release();
}

// One edit controller created from a module's factory. The destructor terminates an initialized controller, releases
// it, and only then unloads the module, so a failed REQUIRE never leaves a controller of an unloaded DLL.
struct LoadedController {
    VST3::Hosting::Module::Ptr module;
    Steinberg::IPtr<Steinberg::Vst::IEditController> controller;
    bool initialized = false;

    LoadedController() = default;
    LoadedController(const LoadedController&) = delete;
    LoadedController& operator=(const LoadedController&) = delete;
    LoadedController(LoadedController&&) = delete;
    LoadedController& operator=(LoadedController&&) = delete;
    ~LoadedController() {
        if (controller && initialized)
            controller->terminate();
        controller = nullptr;
        module.reset();
    }
};

// Module::create (module.h:160) on an allowed bundle path, the first kVstComponentControllerClass of the factory
// (module.h:124, :127), initialize with the host context (ipluginbase.h:45).
void loadController(const fs::path& bundle, Steinberg::Vst::HostApplication& hostContext, LoadedController& loaded) {
    std::string error;
    loaded.module = VST3::Hosting::Module::create(utf8(bundle), error);
    INFO("Module::create: " << error);
    REQUIRE(loaded.module != nullptr);

    std::optional<VST3::UID> controllerClass;
    for (const auto& classInfo : loaded.module->getFactory().classInfos()) {
        if (classInfo.category() == kVstComponentControllerClass) {
            controllerClass = classInfo.ID();
            break;
        }
    }
    REQUIRE(controllerClass.has_value());
    loaded.controller = loaded.module->getFactory().createInstance<Steinberg::Vst::IEditController>(*controllerClass);
    REQUIRE(loaded.controller != nullptr);
    REQUIRE(loaded.controller->initialize(&hostContext) == Steinberg::kResultOk);
    loaded.initialized = true;
}

void terminateController(LoadedController& loaded) {
    REQUIRE(loaded.controller->terminate() == Steinberg::kResultOk);
    loaded.initialized = false;
}

// The build tree of a bundle found by PD7: <root>/VST3/<config>/<name>.vst3, the root being the directory that holds
// bin/.
fs::path treeRootOf(const fs::path& bundle) {
    return bundle.parent_path().parent_path().parent_path();
}

} // namespace

// FR-007, SC-002, FR-019: the host discovers the interface on the fixture through the real module boundary and reads
// the API version; the controller's reference count returns to its pre-query value (a P3-13 row).
TEST_CASE("KrateDemoFixture_DiscoverAndNegotiateThroughBundle", "[krate-demo][fixture][bundle]") {
    const FixtureBundleLocation located = findFixtureBundle(kFixtureBundleName);
    INFO("refusal: " << located.refusal);
    REQUIRE(located.refusal.empty());
    REQUIRE(fs::exists(located.path));

    Steinberg::Vst::HostApplication hostContext;   // outlives the controller (declared first, destroyed last)
    LoadedController loaded;
    loadController(located.path, hostContext, loaded);

    const uint32 countBeforeQuery = referenceCount(loaded.controller);

    void* transport = nullptr;
    const tresult queryResult =
        loaded.controller->queryInterface(Plugins::Presentation::IPresentationTransport::iid, &transport);
    REQUIRE(queryResult == Steinberg::kResultOk);
    REQUIRE(transport != nullptr);

    std::optional<Plugins::Presentation::ApiVersion> agreed;
    {
        Plugins::Presentation::PresentationHostAdapter adapter(loaded.controller);
        REQUIRE(adapter.supported());
        const auto negotiated = adapter.negotiatePresentationVersion(
            Plugins::Presentation::VersionRange{.min = {.major = 0, .minor = 0}, .max = {.major = 9, .minor = 9}});
        REQUIRE_FALSE(negotiated.failure.has_value());
        REQUIRE(negotiated.response.has_value());
        REQUIRE_FALSE(requireValue(negotiated.response).error.has_value());
        REQUIRE(requireValue(negotiated.response).result.has_value());
        agreed = *requireValue(negotiated.response).result;
        // Symbolic: 0.1 until T151 moves the contract to 1.0, then 1.0 (FR-007's {1, 0}).
        REQUIRE(*agreed == Plugins::Presentation::kApiVersion);
    }   // the adapter releases what it holds here

    static_cast<Plugins::Presentation::IPresentationTransport*>(transport)->release();
    transport = nullptr;
    const uint32 countAfterRelease = referenceCount(loaded.controller);

    const nlohmann::json row = {
        {"entry", "P3-13"},
        {"case", "KrateDemoFixture_DiscoverAndNegotiateThroughBundle"},
        {"bundle", utf8(located.path)},
        {"queryInterface", resultText(queryResult)},
        {"agreedVersion", {{"major", agreed->major}, {"minor", agreed->minor}}},
        {"controllerRefCountBeforeQuery", countBeforeQuery},
        {"controllerRefCountAfterRelease", countAfterRelease},
    };
    std::cout << "P3-13-ROW " << row.dump() << '\n' << std::flush;
    REQUIRE(countAfterRelease == countBeforeQuery);

    terminateController(loaded);
}

// FR-007, PD7: the locator refuses, before any load, a bundle under each system VST3 root, one outside the build tree
// and one of another configuration, and accepts the real one. No path is loaded in this case: nothing here calls
// Module::create.
TEST_CASE("KrateDemoFixture_BundleLocatorRefusesSystemRoots", "[krate-demo][fixture][bundle]") {
    const FixtureBundleLocation located = findFixtureBundle(kFixtureBundleName);
    INFO("refusal: " << located.refusal);
    REQUIRE(located.refusal.empty());
    REQUIRE(located.path.filename() == fs::path(std::string(kFixtureBundleName) + ".vst3"));
    REQUIRE(located.path.parent_path().filename() == fs::path(std::string(kConfig)));
    REQUIRE(located.path.parent_path().parent_path().filename() == fs::path("VST3"));
    const fs::path treeRoot = treeRootOf(located.path);
    REQUIRE(fs::is_directory(treeRoot / "bin"));

    const std::string bundleFile = std::string(kFixtureBundleName) + ".vst3";

    // The three system roots of launch-env.mjs:169-178. Each candidate has the PD7 layout (VST3/<config>/<bundle>), and
    // is refused twice: with the build tree as the allowed root, and with an allowed root that contains the system
    // folder, so that only the system-root rule can refuse it.
    struct SystemRoot {
        const wchar_t* variable;
        fs::path relative;
    };
    const std::array<SystemRoot, 3> systemRoots{{
        {.variable = L"LOCALAPPDATA", .relative = fs::path("Programs") / "Common" / "VST3"},
        {.variable = L"CommonProgramFiles", .relative = fs::path("VST3")},
        {.variable = L"CommonProgramFiles(x86)", .relative = fs::path("VST3")},
    }};
    for (const SystemRoot& systemRoot : systemRoots) {
        const fs::path base = environmentPath(systemRoot.variable);
        REQUIRE_FALSE(base.empty());
        const fs::path vst3Root = base / systemRoot.relative;
        const fs::path candidate = vst3Root / std::string(kConfig) / bundleFile;
        CAPTURE(utf8(candidate));

        const FixtureBundleLocation inTree = checkBundlePath(candidate, treeRoot);
        CHECK_FALSE(inTree.refusal.empty());
        CHECK(inTree.path.empty());

        const FixtureBundleLocation containing = checkBundlePath(candidate, vst3Root.parent_path());
        CHECK_FALSE(containing.refusal.empty());
        CHECK(containing.path.empty());
    }

    // Outside the directory that holds bin/.
    const fs::path outside =
        treeRoot.parent_path() / "krate-demo-outside-tree" / "VST3" / std::string(kConfig) / bundleFile;
    CAPTURE(utf8(outside));
    const FixtureBundleLocation outsideResult = checkBundlePath(outside, treeRoot);
    CHECK_FALSE(outsideResult.refusal.empty());
    CHECK(outsideResult.path.empty());

    // A bundle of another configuration inside the tree (the ASan run never loads a stale VST3/Release bundle).
    const std::string otherConfig = kConfig == "Release" ? "Debug" : "Release";
    const fs::path otherConfigBundle = treeRoot / "VST3" / otherConfig / bundleFile;
    CAPTURE(utf8(otherConfigBundle));
    const FixtureBundleLocation otherResult = checkBundlePath(otherConfigBundle, treeRoot);
    CHECK_FALSE(otherResult.refusal.empty());
    CHECK(otherResult.path.empty());

    // The real one is accepted, canonical and unchanged.
    const FixtureBundleLocation accepted = checkBundlePath(located.path, treeRoot);
    INFO("refusal: " << accepted.refusal);
    REQUIRE(accepted.refusal.empty());
    REQUIRE(accepted.path == located.path);
}

// Phase 11 FR-048, SC-026: Profundum, built by lane B11 in the phase tree with KRATE_PRESENTATION_API ON and installs
// OFF, answers through the real module boundary: the interface is found, version 1.0 is agreed, the schema is read, and
// the controller's reference count returns to its pre-query value. One allowed root only: <repo>/build/krate-demo-probes.
// Hidden; lane B11 runs it by name (specs/krate-demo-phase11/evidence/lane-b11-build.mjs). Never run by an agent.
TEST_CASE("KrateDemoFixture_ProfundumThroughBundle", "[.][krate-demo-profundum]") {
    const fs::path repoRoot(KRATE_DEMO_REPO_ROOT);
    const fs::path allowedRoot = repoRoot / "build" / "krate-demo-probes";

    // The one-root guard refuses the same bundle in another tree, before any load.
    const fs::path otherTree = repoRoot / "build" / "windows-x64-release" / "VST3" / "Release" / "Profundum.vst3";
    const FixtureBundleLocation otherTreeResult = checkBundlePath(otherTree, allowedRoot);
    CAPTURE(utf8(otherTree));
    REQUIRE_FALSE(otherTreeResult.refusal.empty());
    REQUIRE(otherTreeResult.path.empty());

    const FixtureBundleLocation located =
        checkBundlePath(allowedRoot / "VST3" / "Release" / "Profundum.vst3", allowedRoot);
    INFO("refusal: " << located.refusal);
    REQUIRE(located.refusal.empty());
    REQUIRE(fs::exists(located.path));
    std::cout << "FIXTURE-BUNDLE " << utf8(located.path) << '\n' << std::flush;   // PD7: every load prints one line

    Steinberg::Vst::HostApplication hostContext;
    LoadedController loaded;
    loadController(located.path, hostContext, loaded);

    const uint32 countBeforeQuery = referenceCount(loaded.controller);
    void* transport = nullptr;
    const tresult queryResult =
        loaded.controller->queryInterface(Plugins::Presentation::IPresentationTransport::iid, &transport);
    REQUIRE(queryResult == Steinberg::kResultOk);
    REQUIRE(transport != nullptr);

    bool supported = false;
    Plugins::Presentation::ApiVersion agreed;
    Plugins::Presentation::PresentationSchema schema;
    {
        Plugins::Presentation::PresentationHostAdapter adapter(loaded.controller);
        supported = adapter.supported();
        REQUIRE(supported);

        const auto negotiated = adapter.negotiatePresentationVersion(
            Plugins::Presentation::VersionRange{.min = {.major = 0, .minor = 0}, .max = {.major = 9, .minor = 9}});
        REQUIRE_FALSE(negotiated.failure.has_value());
        REQUIRE_FALSE(requireValue(negotiated.response).error.has_value());
        agreed = requireValue(requireValue(negotiated.response).result);
        REQUIRE(agreed.major == 1);
        REQUIRE(agreed.minor == 0);

        const auto read = adapter.getPresentationSchema();
        REQUIRE_FALSE(read.failure.has_value());
        REQUIRE_FALSE(requireValue(read.response).error.has_value());
        schema = requireValue(requireValue(read.response).result);
        REQUIRE(schema.pluginId == "profundum");
        REQUIRE(schema.schemaRevision == 1);
        REQUIRE(schema.elements.size() == 275);
    }   // the adapter releases what it holds here

    static_cast<Plugins::Presentation::IPresentationTransport*>(transport)->release();
    transport = nullptr;
    const uint32 countAfterRelease = referenceCount(loaded.controller);

    const nlohmann::json row = {
        {"entry", "P3-15"},
        {"case", "KrateDemoFixture_ProfundumThroughBundle"},
        {"bundle", utf8(located.path)},
        {"queryInterface", resultText(queryResult)},
        {"adapterSupported", supported},
        {"agreedVersion", {{"major", agreed.major}, {"minor", agreed.minor}}},
        {"schema",
         {{"pluginId", schema.pluginId},
          {"schemaRevision", schema.schemaRevision},
          {"elements", schema.elements.size()}}},
        {"controllerRefCountBeforeQuery", countBeforeQuery},
        {"controllerRefCountAfterRelease", countAfterRelease},
        {"callThread", "test main thread (the UI thread of this process)"},
    };
    std::cout << "P3-15-ROW " << row.dump() << '\n' << std::flush;
    REQUIRE(countAfterRelease == countBeforeQuery);

    terminateController(loaded);
}

} // namespace Krate::DemoFixture::Test
