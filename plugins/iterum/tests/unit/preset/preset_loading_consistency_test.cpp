// =============================================================================
// Preset Loading Consistency Test
// =============================================================================
// Verifies that preset serialization/deserialization is consistent:
// 1. save*Params() and sync*ParamsToController() use the same field order
// 2. All modes have matching field counts between save and load
//
// This test catches bugs where save and load get out of sync (e.g., missing
// field reads that corrupt all subsequent mode data).
// =============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include "parameters/granular_params.h"
#include "parameters/spectral_params.h"
#include "parameters/freeze_params.h"
#include "parameters/reverse_params.h"
#include "parameters/shimmer_params.h"
#include "parameters/tape_params.h"
#include "parameters/bbd_params.h"
#include "parameters/digital_params.h"
#include "parameters/pingpong_params.h"
#include "parameters/multitap_params.h"
#include "parameters/note_value_ui.h"  // For kNoteValueDropdownCount

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using Catch::Approx;

namespace {

// =============================================================================
// Test helper: Mock controller that just stores parameter values
// =============================================================================
class MockController : public Vst::EditControllerEx1 {
public:
    std::map<Vst::ParamID, double> paramValues;

    tresult PLUGIN_API setParamNormalized(Vst::ParamID id, Vst::ParamValue value) override {
        paramValues[id] = value;
        return kResultOk;
    }

    Vst::ParamValue PLUGIN_API getParamNormalized(Vst::ParamID id) override {
        auto it = paramValues.find(id);
        return (it != paramValues.end()) ? it->second : 0.0;
    }
};

} // anonymous namespace

// =============================================================================
// Verify stream position after each mode's read matches write size
// This catches missing or extra field reads
// =============================================================================

TEST_CASE("All modes consume exact bytes written", "[preset][consistency]") {
    // This test verifies that save*Params writes exactly as many bytes
    // as sync*ParamsToController reads - catching missing/extra fields

    SECTION("Digital") {
        Iterum::DigitalParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeDigitalState(Iterum::toDigitalState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::DigitalState state30; Iterum::readDigitalState(state30, reader); Iterum::digitalStateToController(state30, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("BBD") {
        Iterum::BBDParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeBBDState(Iterum::toBBDState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::BBDState state31; Iterum::readBBDState(state31, reader); Iterum::bbdStateToController(state31, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Shimmer") {
        Iterum::ShimmerParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeShimmerState(Iterum::toShimmerState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::ShimmerState state32; Iterum::readShimmerState(state32, reader); Iterum::shimmerStateToController(state32, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Reverse") {
        Iterum::ReverseParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeReverseState(Iterum::toReverseState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::ReverseState state33; Iterum::readReverseState(state33, reader); Iterum::reverseStateToController(state33, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Freeze") {
        Iterum::FreezeParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeFreezeState(Iterum::toFreezeState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::FreezeState state34; Iterum::readFreezeState(state34, reader); Iterum::freezeStateToController(state34, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("MultiTap") {
        Iterum::MultiTapParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeMultiTapState(Iterum::toMultiTapState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::MultiTapState state35; Iterum::readMultiTapState(state35, reader); Iterum::multiTapStateToController(state35, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Granular") {
        Iterum::GranularParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeGranularState(Iterum::toGranularState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::GranularState state36; Iterum::readGranularState(state36, reader); Iterum::granularStateToController(state36, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Spectral") {
        Iterum::SpectralParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeSpectralState(Iterum::toSpectralState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::SpectralState state37; Iterum::readSpectralState(state37, reader); Iterum::spectralStateToController(state37, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("Tape") {
        Iterum::TapeParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writeTapeState(Iterum::toTapeState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::TapeState state38; Iterum::readTapeState(state38, reader); Iterum::tapeStateToController(state38, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }

    SECTION("PingPong") {
        Iterum::PingPongParams params;
        MemoryStream stream;
        IBStreamer writer(&stream, kLittleEndian);
        Iterum::writePingPongState(Iterum::toPingPongState(params), writer);
        int64 written = 0;
        stream.tell(&written);

        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        IBStreamer reader(&stream, kLittleEndian);
        MockController controller;
        { Iterum::PingPongState state39; Iterum::readPingPongState(state39, reader); Iterum::pingPongStateToController(state39, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
        int64 read = 0;
        stream.tell(&read);

        REQUIRE(read == written);
    }
}

// =============================================================================
// Roundtrip value tests - verify specific values survive save/load
// =============================================================================

TEST_CASE("Digital params roundtrip preserves values", "[preset][digital][roundtrip]") {
    Iterum::DigitalParams params;
    params.delayTime.store(750.0f);
    params.timeMode.store(1);
    params.noteValue.store(5);
    params.feedback.store(0.6f);
    params.limiterCharacter.store(2);
    params.era.store(1);
    params.age.store(0.3f);
    params.modulationDepth.store(0.25f);
    params.modulationRate.store(2.5f);
    params.modulationWaveform.store(3);
    params.mix.store(0.7f);
    params.width.store(150.0f);

    // Save to stream
    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeDigitalState(Iterum::toDigitalState(params), writer);

    // Read back via sync function
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::DigitalState state40; Iterum::readDigitalState(state40, reader); Iterum::digitalStateToController(state40, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    // Verify key values
    // Note value normalization: index / (kNoteValueDropdownCount - 1) = index / 20
    constexpr double noteValDivisor = Iterum::Parameters::kNoteValueDropdownCount - 1;
    REQUIRE(controller.paramValues[Iterum::kDigitalTimeModeId] == Approx(1.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kDigitalNoteValueId] == Approx(5.0 / noteValDivisor).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kDigitalFeedbackId] == Approx(0.6 / 1.2).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kDigitalMixId] == Approx(0.7).margin(0.001));
}

TEST_CASE("BBD params roundtrip preserves values", "[preset][bbd][roundtrip]") {
    Iterum::BBDParams params;
    params.delayTime.store(200.0f);
    params.timeMode.store(1);
    params.noteValue.store(4);
    params.feedback.store(0.5f);
    params.modulationDepth.store(0.4f);
    params.modulationRate.store(1.5f);
    params.age.store(0.2f);
    params.era.store(1);
    params.mix.store(0.6f);

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeBBDState(Iterum::toBBDState(params), writer);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::BBDState state41; Iterum::readBBDState(state41, reader); Iterum::bbdStateToController(state41, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    constexpr double noteValDivisor = Iterum::Parameters::kNoteValueDropdownCount - 1;
    REQUIRE(controller.paramValues[Iterum::kBBDTimeModeId] == Approx(1.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kBBDNoteValueId] == Approx(4.0 / noteValDivisor).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kBBDMixId] == Approx(0.6).margin(0.001));
}

TEST_CASE("Shimmer params roundtrip preserves values", "[preset][shimmer][roundtrip]") {
    Iterum::ShimmerParams params;
    params.delayTime.store(300.0f);
    params.timeMode.store(1);
    params.noteValue.store(6);
    params.pitchSemitones.store(12.0f);
    params.pitchCents.store(5.0f);
    params.shimmerMix.store(0.6f);
    params.feedback.store(0.4f);
    // Note: diffusionAmount removed - diffusion is always 100%
    params.diffusionSize.store(50.0f);
    params.filterEnabled.store(true);
    params.filterCutoff.store(5000.0f);
    params.dryWet.store(0.55f);

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeShimmerState(Iterum::toShimmerState(params), writer);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::ShimmerState state42; Iterum::readShimmerState(state42, reader); Iterum::shimmerStateToController(state42, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    constexpr double noteValDivisor = Iterum::Parameters::kNoteValueDropdownCount - 1;
    REQUIRE(controller.paramValues[Iterum::kShimmerTimeModeId] == Approx(1.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kShimmerNoteValueId] == Approx(6.0 / noteValDivisor).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kShimmerMixId] == Approx(0.55).margin(0.001));
}

TEST_CASE("MultiTap params roundtrip preserves values", "[preset][multitap][roundtrip]") {
    // Simplified design: No TimeMode, BaseTime, or Tempo parameters
    Iterum::MultiTapParams params;
    params.noteValue.store(4);        // Note value for mathematical patterns
    params.noteModifier.store(1);     // Triplet
    params.timingPattern.store(3);
    params.spatialPattern.store(2);
    params.tapCount.store(6);
    params.feedback.store(0.5f);
    params.feedbackLPCutoff.store(10000.0f);
    params.feedbackHPCutoff.store(100.0f);
    params.morphTime.store(300.0f);
    params.dryWet.store(0.6f);

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeMultiTapState(Iterum::toMultiTapState(params), writer);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::MultiTapState state43; Iterum::readMultiTapState(state43, reader); Iterum::multiTapStateToController(state43, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    // Note Value: 0-9 -> normalized = val/9
    REQUIRE(controller.paramValues[Iterum::kMultiTapNoteValueId] == Approx(4.0 / 9.0).margin(0.001));
    // Note Modifier: 0-2 -> normalized = val/2
    REQUIRE(controller.paramValues[Iterum::kMultiTapNoteModifierId] == Approx(1.0 / 2.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kMultiTapMixId] == Approx(0.6).margin(0.001));
}

TEST_CASE("Reverse params roundtrip preserves values", "[preset][reverse][roundtrip]") {
    Iterum::ReverseParams params;
    params.chunkSize.store(400.0f);
    params.timeMode.store(1);
    params.noteValue.store(3);
    params.crossfade.store(0.15f);
    params.playbackMode.store(1);
    params.feedback.store(0.3f);
    params.filterEnabled.store(true);
    params.filterCutoff.store(3000.0f);
    params.filterType.store(1);
    params.dryWet.store(0.65f);

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeReverseState(Iterum::toReverseState(params), writer);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::ReverseState state44; Iterum::readReverseState(state44, reader); Iterum::reverseStateToController(state44, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    constexpr double noteValDivisor = Iterum::Parameters::kNoteValueDropdownCount - 1;
    REQUIRE(controller.paramValues[Iterum::kReverseTimeModeId] == Approx(1.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kReverseNoteValueId] == Approx(3.0 / noteValDivisor).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kReverseMixId] == Approx(0.65).margin(0.001));
}

TEST_CASE("Freeze params roundtrip preserves values", "[preset][freeze][roundtrip]") {
    Iterum::FreezeParams params;
    // Legacy shimmer/diffusion parameters removed in v0.12
    // Only dryWet remains as a non-pattern-freeze parameter
    params.dryWet.store(0.8f);

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeFreezeState(Iterum::toFreezeState(params), writer);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::FreezeState state45; Iterum::readFreezeState(state45, reader); Iterum::freezeStateToController(state45, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }

    REQUIRE(controller.paramValues[Iterum::kFreezeMixId] == Approx(0.8).margin(0.001));
}

TEST_CASE("Tape sync params roundtrip preserves values", "[preset][tape][roundtrip]") {
    // Tempo sync is stored after every mode's block (see writeTapeSyncState)
    Iterum::TapeParams params;
    params.timeMode.store(1);
    params.noteValue.store(13);  // 1/4

    MemoryStream stream;
    IBStreamer writer(&stream, kLittleEndian);
    Iterum::writeTapeSyncState(Iterum::toTapeState(params), writer);
    int64 written = 0;
    stream.tell(&written);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer processorReader(&stream, kLittleEndian);
    Iterum::TapeParams loaded;
    loaded.timeMode.store(0);
    { auto loaded46 = Iterum::toTapeState(loaded); Iterum::readTapeSyncState(loaded46, processorReader); Iterum::applyTapeState(loaded46, loaded); }
    REQUIRE(loaded.timeMode.load() == 1);
    REQUIRE(loaded.noteValue.load() == 13);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer controllerReader(&stream, kLittleEndian);
    MockController controller;
    { Iterum::TapeState state47; Iterum::readTapeSyncState(state47, controllerReader); Iterum::tapeSyncStateToController(state47, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
    int64 read = 0;
    stream.tell(&read);

    constexpr double noteValDivisor = Iterum::Parameters::kNoteValueDropdownCount - 1;
    REQUIRE(read == written);
    REQUIRE(controller.paramValues[Iterum::kTapeTimeModeId] == Approx(1.0).margin(0.001));
    REQUIRE(controller.paramValues[Iterum::kTapeNoteValueId] == Approx(13.0 / noteValDivisor).margin(0.001));
}

TEST_CASE("A state saved before Tape had sync loads Tape on free time", "[preset][tape][legacy]") {
    // Projects and presets from before tempo sync end after the MultiTap block:
    // their Tape delay ran on Motor Speed, so it must not come back synced.
    MemoryStream stream;

    IBStreamer processorReader(&stream, kLittleEndian);
    Iterum::TapeParams loaded;
    REQUIRE(loaded.timeMode.load() == 1);  // a fresh instance is synced
    { auto loaded48 = Iterum::toTapeState(loaded); Iterum::readTapeSyncState(loaded48, processorReader); Iterum::applyTapeState(loaded48, loaded); }
    REQUIRE(loaded.timeMode.load() == 0);

    IBStreamer controllerReader(&stream, kLittleEndian);
    MockController controller;
    controller.paramValues[Iterum::kTapeTimeModeId] = 1.0;
    { Iterum::TapeState state49; Iterum::readTapeSyncState(state49, controllerReader); Iterum::tapeSyncStateToController(state49, [&](Steinberg::Vst::ParamID id, double value) { controller.setParamNormalized(id, value); }); }
    REQUIRE(controller.paramValues[Iterum::kTapeTimeModeId] == Approx(0.0));
}

}} // namespace KRATE_UNITY_ID
