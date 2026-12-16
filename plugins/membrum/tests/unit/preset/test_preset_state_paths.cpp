// ==============================================================================
// One state writer, one apply path (specs/state-path-audit, T8 probe)
// ==============================================================================
// The shared probe on Membrum's real Controller and Processor, through the kit
// preset manager, under a host component handler that does not answer
// IComponent. A kit preset is the processor's own kit (state-path-audit T3)
// plus the session fields getState leaves out, so the probe compares a saved
// kit with those fields cleared. The selected pad, the UI mode and the
// selected-pad proxies stay at their defaults: a kit preset load keeps the
// selected pad (FR-052), a host load takes the stream's. The pad preset has its
// own cases (test_body_trim.cpp, T3).
// ==============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/state_codec.h"

#include "public.sdk/source/common/memorystream.h"

#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

/// A kit preset's bytes with the session fields cleared: the bytes getState writes for the same kit.
void kitPresetAsState(std::string& chunk)
{
    Steinberg::MemoryStream in;
    Steinberg::int32 written = 0;
    in.write(chunk.data(), static_cast<Steinberg::int32>(chunk.size()), &written);
    in.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    Membrum::State::KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(&in, kit) == Steinberg::kResultOk);
    kit.hasSession = false;
    kit.uiMode = 0;
    Steinberg::MemoryStream out;
    REQUIRE(Membrum::State::writeKitBlob(&out, kit) == Steinberg::kResultOk);
    chunk.assign(out.getData(), static_cast<std::size_t>(out.getSize()));
}

} // namespace

TEST_CASE("Membrum_PresetStatePaths", "[membrum][presets][state][state-paths]")
{
    Krate::TestSupport::PresetStatePathsHooks<Membrum::Controller, Membrum::Processor> hooks;
    hooks.presetManager = [](Membrum::Controller& c, const std::filesystem::path& user,
                             const std::filesystem::path& factory) { return c.kitPresetManagerForTest(user, factory); };
    hooks.skipParam = [](Steinberg::Vst::ParamID id) {
        return id == Membrum::kSelectedPadId || id == Membrum::kUiModeId ||
               Membrum::Controller::selectedPadProxyOffset(id) >= 0;
    };
    hooks.normalizePresetChunk = kitPresetAsState;
    // Block-rate T3.14: Membrum delivers through BlockAutomation with real policies.
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

}} // namespace KRATE_UNITY_ID
