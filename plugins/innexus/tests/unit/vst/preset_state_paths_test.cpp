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

#include "public.sdk/source/common/memorystream.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>

TEST_CASE("Innexus_PresetStatePaths", "[innexus][presets][state][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<Innexus::Controller, Innexus::Processor> hooks;
    hooks.presetManager = [](Innexus::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) {
        c.replacePresetManagerForTest(user, factory);
        return c.getPresetManager();
    };
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

TEST_CASE("Innexus: one state version gate for processor and controller (T7.2)",
          "[innexus][state][state-paths]") {
    // The loadable versions, from the one definition in plugin_ids.h.
    CHECK(Innexus::isLoadableStateVersion(1));
    CHECK(Innexus::isLoadableStateVersion(2));
    for (const Steinberg::int32 version : {-1, 0, 3, 99}) {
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
