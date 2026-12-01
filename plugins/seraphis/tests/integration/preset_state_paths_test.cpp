// =============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe and T7.1)
// =============================================================================
// The shared probe on Seraphis's real Controller and Processor, under a host
// component handler that does not answer IComponent (as real hosts build it),
// with every parameter at a seeded random value. The audio-side spectral slots
// are compared too: getState writes the message-thread authoring mirror, so it
// cannot see a browser load that leaves the audio side on factory states (F6).
// T7.1: the processor, the controller and the preset load accept exactly the
// versions isLoadableStateVersion names, from one definition.
// =============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include <krate/dsp/processors/spectral_state.h>

#include "public.sdk/source/common/memorystream.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>

TEST_CASE("Seraphis_PresetStatePaths", "[seraphis][preset][state-paths]") {
    Krate::TestSupport::PresetStatePathsHooks<Seraphis::Controller, Seraphis::Processor> hooks;
    hooks.presetManager = [](Seraphis::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) {
        c.replacePresetManagerForTest(user, factory);
        return c.presetManagerForTest();
    };
    hooks.checkAudioSideEqual = [](Seraphis::Processor& browserLoaded, Seraphis::Processor& hostLoaded) {
        for (int s = 0; s < 4; ++s) {
            INFO("spectral slot " << s);
            const Krate::DSP::SpectralState& a = browserLoaded.spectralSlotForTest(s);
            const Krate::DSP::SpectralState& b = hostLoaded.spectralSlotForTest(s);
            CHECK(a.ratios == b.ratios);
            CHECK(a.amplitudes == b.amplitudes);
            CHECK(a.numPartials == b.numPartials);
            CHECK(a.tiltDbPerOct == b.tiltDbPerOct);
            CHECK(a.inharmonicity == b.inharmonicity);
        }
    };
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

TEST_CASE("Seraphis: one state version gate for processor and controller (T7.1)",
          "[seraphis][state][state-paths]") {
    // The loadable versions, from the one definition in plugin_ids.h.
    for (Steinberg::int32 version = Seraphis::kStateVersion1; version <= Seraphis::kCurrentStateVersion;
         ++version) {
        INFO("version " << version);
        CHECK(Seraphis::isLoadableStateVersion(version));
    }
    for (const Steinberg::int32 version : {-1, 0, Seraphis::kCurrentStateVersion + 1, 99}) {
        INFO("version " << version);
        CHECK_FALSE(Seraphis::isLoadableStateVersion(version));

        // A stream of any other version is refused by both components. Before
        // T7.1 a version-0 stream loaded through setState and setComponentState
        // (a project) but not through the preset browser.
        auto versionOnly = [version]() {
            auto stream = Steinberg::owned(new Steinberg::MemoryStream());
            Steinberg::int32 v = version;
            Steinberg::int32 written = 0;
            stream->write(&v, static_cast<Steinberg::int32>(sizeof(v)), &written);
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            return stream;
        };
        auto processor = std::make_unique<Seraphis::Processor>();
        REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
        CHECK(processor->setState(versionOnly()) == Steinberg::kResultFalse);
        processor->terminate();

        auto controller = std::make_unique<Seraphis::Controller>();
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        CHECK(controller->setComponentState(versionOnly()) == Steinberg::kResultFalse);
        controller->terminate();
    }
}
