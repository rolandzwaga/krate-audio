// ==============================================================================
// Profundum_RestoreHandOffBeforeAutomation - block-rate audit T3.2 (BR-244)
// ==============================================================================
// setState of an instance's own, unchanged state must not change its render (bar B4; B1's -80 dB null). Two fresh
// processors driven as a host drives them:
//   A: initialize, setupProcessing, setActive(true), render;
//   B: initialize, getState -> setState (its own state), setupProcessing, setActive(true), the same render.
// The render carries parameter points at offset 0 of the first block for a quantity the engine slews (MassLaw /
// MassDynamics, the stereo field), and a note at 0.05 s. The restore hand-off (FR-042) must be consumed BEFORE the
// block's parameter points, so its re-snap (ProfundumEngine::restoreMorphRuntime -> resetDependents) lands on the
// loaded state and the t = 0 automation then slews exactly as in A. Consumed after them, B snaps onto the automation
// and steps where A glides (about -10.9 dB re peak for mass, -17.9 dB for the stereo field, measured by the audit).
//
// The test is the deterministic interleaving of the THREADING flag: the message-thread setState runs before the first
// audio call, on the test thread. Profundum_RestoreHandOffNoTear (state_v2_test.cpp) is the two-thread stress case.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "profundum_test_fixture.h"

#include "parameters/sound_param_table.h"
#include "plugin_ids.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace ProfundumPluginTest;

namespace {

using ScriptedEvent = ProcessorFixture::ScriptedEvent;

constexpr Steinberg::int16 kA1Pitch = 33;
constexpr double kRenderSeconds = 0.5;
constexpr double kNoteSeconds = 0.05;
constexpr double kBarRelativeToPeak = 1e-4;  // -80 dB re peak (B1 / B4)

/// A list parameter: index / stepCount, stepCount = labelCount - 1 (registerSoundRow, sound_param_row.h).
double listNorm(Steinberg::Vst::ParamID id, int index) {
    const ::Profundum::SoundParamRow* row = ::Profundum::soundRowOf(id);
    REQUIRE(row != nullptr);
    REQUIRE(row->labelCount > 1u);
    return static_cast<double>(index) / static_cast<double>(row->labelCount - 1u);
}

ScriptedEvent paramAt0(Steinberg::Vst::ParamID id, double value) {
    ScriptedEvent e{};
    e.sample = 0;
    e.kind = ScriptedEvent::Kind::Param;
    e.id = id;
    e.value = value;
    return e;
}

ScriptedEvent noteOnAt(Steinberg::int64 sample, Steinberg::int16 pitch, float velocity) {
    ScriptedEvent e{};
    e.sample = sample;
    e.kind = ScriptedEvent::Kind::NoteOn;
    e.pitch = pitch;
    e.velocity = velocity;
    return e;
}

std::vector<ScriptedEvent> massScript(double fs) {
    return {paramAt0(::Profundum::kMacroCleanViolentId, 0.8),
            paramAt0(::Profundum::kDynamicsTransientAttackId, 0.9),
            paramAt0(::Profundum::kDynamicsTransientSustainId, 0.2),
            noteOnAt(static_cast<Steinberg::int64>(std::llround(kNoteSeconds * fs)), kE1, 1.0f)};
}

std::vector<ScriptedEvent> stereoFieldScript(double fs) {
    return {paramAt0(::Profundum::kFieldImageModeId, listNorm(::Profundum::kFieldImageModeId, 2)),
            paramAt0(::Profundum::kFieldSpreadId, 1.0),
            paramAt0(::Profundum::kFieldMotionDepthId, 1.0),
            paramAt0(::Profundum::kFieldMotionSourceId, listNorm(::Profundum::kFieldMotionSourceId, 1)),
            paramAt0(::Profundum::kFieldMotionRateId, 0.5),
            noteOnAt(static_cast<Steinberg::int64>(std::llround(kNoteSeconds * fs)), kA1Pitch, 0.8f)};
}

/// Renders the script into a fresh instance; with `ownStateFirst` the instance first loads its own getState bytes
/// (setState before setupProcessing / setActive(true), the host order of a project load).
void renderInstance(ProcessorFixture& fx, bool ownStateFirst, const std::vector<ScriptedEvent>& script, double fs,
                    std::size_t block) {
    if (ownStateFirst) {
        const StateBytes own = writeV2Stream(*fx.proc);
        REQUIRE(loadStateBytes(*fx.proc, own) == Steinberg::kResultOk);
    }
    REQUIRE(fx.prepare(fs, static_cast<Steinberg::int32>(block)) == Steinberg::kResultOk);
    const auto total = static_cast<std::size_t>(std::llround(kRenderSeconds * fs));
    fx.renderScript(std::span<const ScriptedEvent>(script), total, block);
    REQUIRE(fx.capturedL.size() == total);
}

void requireNull(const std::vector<ScriptedEvent>& script, double fs, std::size_t block) {
    ProcessorFixture a;
    ProcessorFixture b;
    renderInstance(a, false, script, fs, block);
    renderInstance(b, true, script, fs, block);

    const float peak = std::max(peakOf(std::span<const float>(a.capturedL)), peakOf(std::span<const float>(a.capturedR)));
    REQUIRE(peak > 0.0f);  // non-vacuity: the reference sounds
    const double limit = kBarRelativeToPeak * static_cast<double>(peak);
    double worst = 0.0;
    std::ptrdiff_t firstOver = -1;
    for (std::size_t i = 0; i < a.capturedL.size(); ++i) {
        const double d = std::max(std::abs(static_cast<double>(a.capturedL[i]) - static_cast<double>(b.capturedL[i])),
                                  std::abs(static_cast<double>(a.capturedR[i]) - static_cast<double>(b.capturedR[i])));
        // !(d <= x): a NaN on either side is over the bar.
        if (!(d <= worst)) {
            worst = d;
        }
        if (firstOver < 0 && !(d <= limit)) {
            firstOver = static_cast<std::ptrdiff_t>(i);
        }
    }
    const double residualDb = worst > 0.0 ? 20.0 * std::log10(worst / static_cast<double>(peak)) : -400.0;
    INFO("fs " << fs << " Hz, block " << block << ": worst |A - B| " << residualDb << " dB re peak " << peak
               << ", first sample over the -80 dB bar: " << firstOver << " (note-on at "
               << std::llround(kNoteSeconds * fs) << ")");
    CHECK(b.proc->restoreApplyCountForTest() == 1u);  // the hand-off was taken (the case is not vacuous)
    CHECK(firstOver == -1);
}

}  // namespace

TEST_CASE("Profundum_RestoreHandOffBeforeAutomation", "[profundum][state][block-rate]") {
    SECTION("mass") {
        requireNull(massScript(44100.0), 44100.0, 512);
    }
    SECTION("stereo-field") {
        requireNull(stereoFieldScript(44100.0), 44100.0, 512);
    }
    SECTION("mass at 48 kHz / 557") {
        requireNull(massScript(48000.0), 48000.0, 557);
    }
}

}} // namespace KRATE_UNITY_ID
