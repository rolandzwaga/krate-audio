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

#include <cmath>
#include <filesystem>
#include <memory>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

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
    // Block-rate T3.11: Seraphis delivers through the shared BlockAutomation.
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

// Block-rate T3.11 THREADING (design 2.3): requestStateLoaded() and readPending()
// are the slicer's atomics. One deterministic interleaving on the test thread: a
// Continuous point at offset 300 of a block that ends before its reference-cell
// tick is pending; getState() lays it onto the image; setState() of another
// state drops it; the audio after that keeps the loaded value.
TEST_CASE("Seraphis_PendingCurveValue_GetStateThenSetState", "[seraphis][state-paths][block-rate]") {
    using Inst = Krate::TestSupport::PresetStatePathsDetail::Instance<Seraphis::Controller, Seraphis::Processor>;
    Krate::TestSupport::PresetStatePathsHooks<Seraphis::Controller, Seraphis::Processor> hooks;
    hooks.sampleRate = 48000.0;
    hooks.blockSize = 512;  // the 557-sample cell: ticks at 0, 557, 1114, ...
    constexpr Steinberg::Vst::ParamID kP = Seraphis::kAetherMixId;

    Inst inst(hooks, /*lateReplies*/ false);
    const Steinberg::Vst::Parameter* param = inst.ctrl->getParameterObject(kP);
    REQUIRE(param != nullptr);
    REQUIRE(param->getInfo().stepCount == 0);  // Continuous

    const auto controllerReads = [&](const std::string& state) {
        Inst reader(hooks, /*lateReplies*/ false);
        REQUIRE(reader.ctrl->setComponentState(Krate::TestSupport::PresetStatePathsDetail::streamOf(state)) ==
                Steinberg::kResultOk);
        return reader.ctrl->getParamNormalized(kP);
    };

    inst.processBlock();  // samples 0..511: the activation tick at 0
    const std::string loaded = inst.getState();
    const double d = controllerReads(loaded);
    const double v1 = d < 0.5 ? 0.75 : 0.25;

    // Samples 512..1023: the point lands at 812, after the 557 tick and before 1114.
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(1);
    changes.add(kP, 300, v1);
    inst.processBlock(changes, hooks.blockSize);

    const double pendingSaved = controllerReads(inst.getState());
    INFO("loaded " << d << ", point " << v1 << ", saved while pending " << pendingSaved);
    CHECK(std::abs(pendingSaved - v1) <= 1e-4);

    REQUIRE(inst.proc->setState(Krate::TestSupport::PresetStatePathsDetail::streamOf(loaded)) ==
            Steinberg::kResultOk);
    for (int b = 0; b < 4; ++b) {  // 2048 samples: past the 1114, 1671 and 2228 ticks
        inst.processBlock();
    }
    const double after = controllerReads(inst.getState());
    INFO("saved after setState and audio " << after);
    CHECK(std::abs(after - d) <= 1e-4);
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

}} // namespace KRATE_UNITY_ID
