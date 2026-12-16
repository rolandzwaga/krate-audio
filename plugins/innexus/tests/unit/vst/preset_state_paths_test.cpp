// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe and T7.2)
// =============================================================================
// The shared probe on Innexus's real Controller and Processor, under a host
// component handler that does not answer IComponent (as real hosts build it),
// with every parameter at a seeded random value. T7.2: the processor, the
// controller and the preset load accept exactly the versions
// isLoadableStateVersion names, from one definition.
// =============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "preset/preset_state_transport.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <system_error>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Innexus_PresetStatePaths", "[innexus][presets][state][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<Innexus::Controller, Innexus::Processor> hooks;
    hooks.presetManager = [](Innexus::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) {
        c.replacePresetManagerForTest(user, factory);
        return c.getPresetManager();
    };
    // Block-rate adoption step 3 (T3.32): Innexus delivers through BlockAutomation, so the two automation moves run.
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

TEST_CASE("Innexus: one state version gate for processor and controller (T7.2)",
          "[innexus][state][state-paths]") {
    // The loadable versions, from the one definition in plugin_ids.h.
    CHECK(Innexus::isLoadableStateVersion(1));
    CHECK(Innexus::isLoadableStateVersion(2));
    CHECK(Innexus::isLoadableStateVersion(3));  // T9.8: one unit per field
    CHECK(Innexus::isLoadableStateVersion(4));  // block-rate T6.17: Body Size and Body Material act
    for (const Steinberg::int32 version : {-1, 0, 5, 99}) {
        INFO("version " << version);
        CHECK_FALSE(Innexus::isLoadableStateVersion(version));

        // A stream of any other version is refused by both components.
        auto versionOnly = [version]() {
            auto stream = Steinberg::owned(new Steinberg::MemoryStream());
            Steinberg::int32 v = version;
            Steinberg::int32 written = 0;
            stream->write(&v, static_cast<Steinberg::int32>(sizeof(v)), &written);
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            return stream;
        };
        auto processor = std::make_unique<Innexus::Processor>();
        REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
        CHECK(processor->setState(versionOnly()) == Steinberg::kResultFalse);
        processor->terminate();

        auto controller = std::make_unique<Innexus::Controller>();
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        CHECK(controller->setComponentState(versionOnly()) == Steinberg::kResultFalse);
        controller->terminate();
    }
}

// =============================================================================
// The preset state cap (kMaxPresetStateBytes, orchestrator ruling 2026-11-30)
// =============================================================================
// Innexus is the one plugin whose state has no fixed size: getState writes every
// residual frame of the analysed sample, 69 B per frame. A synthetic analysis
// (no audio is analysed) puts the state just under the cap: it saves and loads
// through the browser byte for byte. One frame more puts it over: the browser
// refuses to save it and writes no file.
namespace {

/// A processor and a controller connected both ways, the controller's preset manager on temporary directories.
struct InnexusBrowserPair {
    explicit InnexusBrowserPair(const std::filesystem::path& root) {
        REQUIRE(processor.initialize(&host) == Steinberg::kResultOk);
        REQUIRE(controller.initialize(&host) == Steinberg::kResultOk);
        controller.replacePresetManagerForTest(root / "user", root / "factory");
        REQUIRE(controller.connect(&processor) == Steinberg::kResultOk);
        REQUIRE(processor.connect(&controller) == Steinberg::kResultOk);
    }
    ~InnexusBrowserPair() {
        controller.disconnect(&processor);
        processor.disconnect(&controller);
        controller.terminate();
        processor.terminate();
    }
    InnexusBrowserPair(const InnexusBrowserPair&) = delete;
    InnexusBrowserPair& operator=(const InnexusBrowserPair&) = delete;
    InnexusBrowserPair(InnexusBrowserPair&&) = delete;
    InnexusBrowserPair& operator=(InnexusBrowserPair&&) = delete;

    [[nodiscard]] std::string state() {
        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        // Allocate the block once (MemoryStream grows by 4 KB per realloc, which costs seconds at 16 MB), write from
        // position 0, then cut the stream at the cursor: its size is what getState wrote.
        stream->setSize(static_cast<Steinberg::TSize>(Krate::Plugins::kMaxPresetStateBytes) + 4096);
        REQUIRE(processor.getState(stream) == Steinberg::kResultOk);
        stream->truncateToCursor();
        return {stream->getData(), static_cast<std::size_t>(stream->getSize())};
    }

    Steinberg::Vst::HostApplication host;
    Innexus::Processor processor;
    Innexus::Controller controller;
};

/// An analysis of @p frames distinct residual frames (no harmonic frames are needed for getState's residual block).
[[nodiscard]] Innexus::SampleAnalysis* syntheticAnalysis(std::size_t frames) {
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->analysisFFTSize = 1024;
    analysis->analysisHopSize = 512;
    analysis->residualFrames.resize(frames);
    for (std::size_t f = 0; f < frames; ++f) {
        auto& frame = analysis->residualFrames[f];
        for (std::size_t b = 0; b < frame.bandEnergies.size(); ++b) {
            frame.bandEnergies[b] = static_cast<float>((f * 16 + b) % 1000) * 0.001f;
        }
        frame.totalEnergy = static_cast<float>(f % 977) * 0.001f;
        frame.transientFlag = (f % 7) == 0;
    }
    return analysis;
}

class TempPresetRoot {
public:
    TempPresetRoot() {
        std::random_device rd;
        root_ = std::filesystem::temp_directory_path() /
                ("innexus_preset_cap_" + std::to_string(std::uniform_int_distribution<>(100000, 999999)(rd)));
        std::filesystem::create_directories(root_ / "user");
        std::filesystem::create_directories(root_ / "factory");
    }
    ~TempPresetRoot() {
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }
    TempPresetRoot(const TempPresetRoot&) = delete;
    TempPresetRoot& operator=(const TempPresetRoot&) = delete;
    TempPresetRoot(TempPresetRoot&&) = delete;
    TempPresetRoot& operator=(TempPresetRoot&&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return root_; }

private:
    std::filesystem::path root_;
};

}  // namespace

TEST_CASE("Innexus: a state just under the preset cap round-trips through the browser; one frame more is refused",
          "[innexus][presets][state][state-paths]") {
    constexpr std::size_t kBytesPerResidualFrame = 16 * 4 + 4 + 1;  // bands, total energy, transient flag
    const TempPresetRoot root;
    InnexusBrowserPair source(root.path());
    const std::size_t baseSize = source.state().size();  // no analysis: the residual block is its 12-byte header
    REQUIRE(baseSize < Krate::Plugins::kMaxPresetStateBytes);
    const std::size_t frames = (Krate::Plugins::kMaxPresetStateBytes - baseSize) / kBytesPerResidualFrame;

    Krate::Plugins::PresetManager* manager = source.controller.getPresetManager();
    REQUIRE(manager != nullptr);
    const std::string category = manager->getConfig().subcategoryNames.front();

    SECTION("just under the cap: saved and loaded byte for byte") {
        source.processor.testInjectAnalysis(syntheticAnalysis(frames));
        const std::string saved = source.state();
        REQUIRE(saved.size() == baseSize + frames * kBytesPerResidualFrame);
        REQUIRE(saved.size() <= Krate::Plugins::kMaxPresetStateBytes);
        REQUIRE(saved.size() > Krate::Plugins::kMaxPresetStateBytes - kBytesPerResidualFrame);

        const bool savedOk = manager->savePreset("Long Analysis", category);
        INFO(manager->getLastError());
        REQUIRE(savedOk);

        InnexusBrowserPair target(root.path());
        Krate::Plugins::PresetManager* targetManager = target.controller.getPresetManager();
        const auto list = targetManager->scanPresets();
        REQUIRE(list.size() == 1U);
        const bool loaded = targetManager->loadPreset(list.front());
        INFO(targetManager->getLastError());
        REQUIRE(loaded);
        const std::string restored = target.state();
        REQUIRE(restored.size() == saved.size());
        CHECK(std::memcmp(restored.data(), saved.data(), saved.size()) == 0);
    }
    SECTION("one frame over the cap: the save is refused and writes no file") {
        source.processor.testInjectAnalysis(syntheticAnalysis(frames + 1));
        REQUIRE(source.state().size() > Krate::Plugins::kMaxPresetStateBytes);
        CHECK_FALSE(manager->savePreset("Too Long Analysis", category));
        const std::string error = manager->getLastError();
        INFO(error);
        CHECK(error.find("too large") != std::string::npos);
        CHECK(manager->scanPresets().empty());
    }
}

}} // namespace KRATE_UNITY_ID
