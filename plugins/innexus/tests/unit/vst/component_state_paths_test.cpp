// ==============================================================================
// Innexus: one state through both load paths (state-path audit Phase 5, T9.8)
// ==============================================================================
// Every historical version of the component state, loaded through the processor path (Processor::setState) and
// through the controller path (Controller::setComponentState, whose normalized parameters a host would send back to
// the processor), must give the same state; getState(setState(x)) is a byte fixed point; and the one reader, written
// back by the one writer, gives the processor's state.
//
// Versions: a processor saves version 3 (one unit per field), as do the shipped factory presets; the factory presets
// as they shipped before (version 2, plain M2 levels) are frozen under tests/fixtures/v2_factory_presets. The states are compared as decoded ComponentStates, field by field: a float may differ by the
// normalize / denormalize round trip of the controller path (a relative 2e-5). The instance-ID trailer is each
// processor's own and is not compared.

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"

#include "factory_preset_round_trip.h"
#include <vst_param_changes.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Steinberg::int32;
using Steinberg::kResultOk;
using Bytes = std::vector<char>;
using Values = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;

constexpr int32 kBlock = 256;
constexpr std::size_t kInstanceIdTrailerBytes = 12;

Bytes stateOf(Innexus::Processor& proc) {
    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// The state a fresh processor saves after the host sends it @p values.
Bytes stateFromValues(const Values& values) {
    auto proc = std::make_unique<Innexus::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(static_cast<Steinberg::TBool>(true)) == kResultOk);
    Krate::Test::ParameterChanges changes;
    for (const auto& [id, value] : values) changes.addChange(id, value);
    std::vector<float> outL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlock), 0.0f);
    float* outChannels[2] = {outL.data(), outR.data()};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outChannels;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = &changes;
    REQUIRE(proc->process(data) == kResultOk);
    Bytes bytes = stateOf(*proc);
    proc->setActive(static_cast<Steinberg::TBool>(false));
    proc->terminate();
    return bytes;
}

/// The processor path: setState, getState.
Bytes processorPath(const Bytes& stream) {
    bool loaded = false;
    Bytes bytes = Krate::TestSupport::roundTripThroughProcessor<Innexus::Processor>(stream, loaded);
    REQUIRE(loaded);
    return bytes;
}

/// Every writable parameter the controller registers, with its value from @p value(info).
template <typename ValueOf>
Values controllerValues(Innexus::Controller& ctrl, ValueOf value) {
    Values values;
    for (int32 i = 0; i < ctrl.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(ctrl.getParameterInfo(i, info) == kResultOk);
        if ((info.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0) continue;
        values.emplace_back(info.id, value(info));
    }
    return values;
}

/// The controller path: setComponentState, then the controller's normalized values sent to a fresh processor.
Bytes controllerPath(const Bytes& stream) {
    Steinberg::Vst::HostApplication host;
    auto ctrl = Steinberg::owned(new Innexus::Controller());
    REQUIRE(ctrl->initialize(&host) == kResultOk);
    Bytes in(stream);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(ctrl->setComponentState(&load) == kResultOk);
    const Values values = controllerValues(*ctrl, [&](const Steinberg::Vst::ParameterInfo& info) {
        return ctrl->getParamNormalized(info.id);
    });
    ctrl->terminate();
    return stateFromValues(values);
}

/// A state saved by a processor with every writable parameter at a value derived from its id and @p seed (the
/// momentary capture / recall triggers stay at 0).
Bytes seededState(unsigned seed) {
    Steinberg::Vst::HostApplication host;
    auto ctrl = Steinberg::owned(new Innexus::Controller());
    REQUIRE(ctrl->initialize(&host) == kResultOk);
    Values values = controllerValues(*ctrl, [seed](const Steinberg::Vst::ParameterInfo& info) {
        const unsigned h = (info.id * 2654435761u) ^ (seed * 40503u);
        if (info.stepCount > 0) {
            const auto steps = static_cast<unsigned>(info.stepCount);
            return static_cast<double>(h % (steps + 1)) / static_cast<double>(steps);
        }
        return 0.05 + 0.9 * static_cast<double>(h % 1000u) / 1000.0;
    });
    std::erase_if(values, [](const auto& v) {
        return v.first == Innexus::kMemoryCaptureId || v.first == Innexus::kMemoryRecallId;
    });
    ctrl->terminate();
    return stateFromValues(values);
}

Innexus::ComponentState decode(const Bytes& bytes) {
    Bytes in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    Innexus::ComponentState state;
    REQUIRE(Innexus::readComponentState(&load, state) == kResultOk);
    return state;
}

/// "" when @p a and @p b hold the same state, else the fields that differ.
std::string stateDifference(const Innexus::ComponentState& a, const Innexus::ComponentState& b) {
    std::ostringstream out;
    const auto same = [&out](auto x, auto y, const char* name) {
        const auto dx = static_cast<double>(x);
        const auto dy = static_cast<double>(y);
        if (dx == dy) return;
        if (std::fabs(dx - dy) <= 2e-5 * std::max(std::fabs(dx), std::fabs(dy)) + 1e-6) return;
        out << name << ": " << dx << " vs " << dy << "; ";
    };
    same(a.releaseTimeMs, b.releaseTimeMs, "releaseTimeMs");
    same(a.inharmonicityAmount, b.inharmonicityAmount, "inharmonicityAmount");
    same(a.masterGain, b.masterGain, "masterGain");
    same(a.bypass, b.bypass, "bypass");
    same(a.harmonicLevel, b.harmonicLevel, "harmonicLevel");
    same(a.residualLevel, b.residualLevel, "residualLevel");
    same(a.residualBrightness, b.residualBrightness, "residualBrightness");
    same(a.transientEmphasis, b.transientEmphasis, "transientEmphasis");
    same(a.analysisFFTSize, b.analysisFFTSize, "analysisFFTSize");
    same(a.analysisHopSize, b.analysisHopSize, "analysisHopSize");
    same(a.inputSource, b.inputSource, "inputSource");
    same(a.latencyMode, b.latencyMode, "latencyMode");
    same(a.freeze, b.freeze, "freeze");
    same(a.morphPosition, b.morphPosition, "morphPosition");
    same(a.harmonicFilterType, b.harmonicFilterType, "harmonicFilterType");
    same(a.responsiveness, b.responsiveness, "responsiveness");
    same(a.selectedSlot, b.selectedSlot, "selectedSlot");
    same(a.stereoSpread, b.stereoSpread, "stereoSpread");
    same(a.evolutionEnable, b.evolutionEnable, "evolutionEnable");
    same(a.evolutionSpeed, b.evolutionSpeed, "evolutionSpeed");
    same(a.evolutionDepth, b.evolutionDepth, "evolutionDepth");
    same(a.evolutionMode, b.evolutionMode, "evolutionMode");
    same(a.mod1Enable, b.mod1Enable, "mod1Enable");
    same(a.mod1Waveform, b.mod1Waveform, "mod1Waveform");
    same(a.mod1Rate, b.mod1Rate, "mod1Rate");
    same(a.mod1Depth, b.mod1Depth, "mod1Depth");
    same(a.mod1RangeStart, b.mod1RangeStart, "mod1RangeStart");
    same(a.mod1RangeEnd, b.mod1RangeEnd, "mod1RangeEnd");
    same(a.mod1Target, b.mod1Target, "mod1Target");
    same(a.mod2Enable, b.mod2Enable, "mod2Enable");
    same(a.mod2Waveform, b.mod2Waveform, "mod2Waveform");
    same(a.mod2Rate, b.mod2Rate, "mod2Rate");
    same(a.mod2Depth, b.mod2Depth, "mod2Depth");
    same(a.mod2RangeStart, b.mod2RangeStart, "mod2RangeStart");
    same(a.mod2RangeEnd, b.mod2RangeEnd, "mod2RangeEnd");
    same(a.mod2Target, b.mod2Target, "mod2Target");
    same(a.detuneSpread, b.detuneSpread, "detuneSpread");
    same(a.blendEnable, b.blendEnable, "blendEnable");
    same(a.blendLiveWeight, b.blendLiveWeight, "blendLiveWeight");
    same(a.warmth, b.warmth, "warmth");
    same(a.coupling, b.coupling, "coupling");
    same(a.stability, b.stability, "stability");
    same(a.entropy, b.entropy, "entropy");
    same(a.feedbackAmount, b.feedbackAmount, "feedbackAmount");
    same(a.feedbackDecay, b.feedbackDecay, "feedbackDecay");
    same(a.adsrAttackMs, b.adsrAttackMs, "adsrAttackMs");
    same(a.adsrDecayMs, b.adsrDecayMs, "adsrDecayMs");
    same(a.adsrSustainLevel, b.adsrSustainLevel, "adsrSustainLevel");
    same(a.adsrReleaseMs, b.adsrReleaseMs, "adsrReleaseMs");
    same(a.adsrAmount, b.adsrAmount, "adsrAmount");
    same(a.adsrTimeScale, b.adsrTimeScale, "adsrTimeScale");
    same(a.adsrAttackCurve, b.adsrAttackCurve, "adsrAttackCurve");
    same(a.adsrDecayCurve, b.adsrDecayCurve, "adsrDecayCurve");
    same(a.adsrReleaseCurve, b.adsrReleaseCurve, "adsrReleaseCurve");
    same(a.partialCount, b.partialCount, "partialCount");
    same(a.mod1RateSync, b.mod1RateSync, "mod1RateSync");
    same(a.mod1NoteValue, b.mod1NoteValue, "mod1NoteValue");
    same(a.mod2RateSync, b.mod2RateSync, "mod2RateSync");
    same(a.mod2NoteValue, b.mod2NoteValue, "mod2NoteValue");
    same(a.voiceMode, b.voiceMode, "voiceMode");
    same(a.physModelMix, b.physModelMix, "physModelMix");
    same(a.resonanceDecay, b.resonanceDecay, "resonanceDecay");
    same(a.resonanceBrightness, b.resonanceBrightness, "resonanceBrightness");
    same(a.resonanceStretch, b.resonanceStretch, "resonanceStretch");
    same(a.resonanceScatter, b.resonanceScatter, "resonanceScatter");
    same(a.exciterType, b.exciterType, "exciterType");
    same(a.impactHardness, b.impactHardness, "impactHardness");
    same(a.impactMass, b.impactMass, "impactMass");
    same(a.impactBrightness, b.impactBrightness, "impactBrightness");
    same(a.impactPosition, b.impactPosition, "impactPosition");
    same(a.resonanceType, b.resonanceType, "resonanceType");
    same(a.waveguideStiffness, b.waveguideStiffness, "waveguideStiffness");
    same(a.waveguidePickPosition, b.waveguidePickPosition, "waveguidePickPosition");
    same(a.bowPressure, b.bowPressure, "bowPressure");
    same(a.bowSpeed, b.bowSpeed, "bowSpeed");
    same(a.bowPosition, b.bowPosition, "bowPosition");
    same(a.bowOversampling, b.bowOversampling, "bowOversampling");
    same(a.bodySize, b.bodySize, "bodySize");
    same(a.bodyMaterial, b.bodyMaterial, "bodyMaterial");
    same(a.bodyMix, b.bodyMix, "bodyMix");
    same(a.sympatheticAmount, b.sympatheticAmount, "sympatheticAmount");
    same(a.sympatheticDecay, b.sympatheticDecay, "sympatheticDecay");
    for (size_t i = 0; i < a.blendSlotWeights.size(); ++i) {
        same(a.blendSlotWeights[i], b.blendSlotWeights[i], "blendSlotWeights");
    }
    if (a.filePath != b.filePath) out << "filePath; ";
    if (a.residualFrames.size() != b.residualFrames.size()) out << "residualFrames; ";
    for (size_t i = 0; i < a.memorySlots.size(); ++i) {
        if (a.memorySlots[i].occupied != b.memorySlots[i].occupied) out << "memorySlots[" << i << "].occupied; ";
        same(a.memorySlots[i].adsrAttackMs, b.memorySlots[i].adsrAttackMs, "slot adsrAttackMs");
        same(a.memorySlots[i].adsrReleaseMs, b.memorySlots[i].adsrReleaseMs, "slot adsrReleaseMs");
    }
    return out.str();
}

Bytes withoutTrailer(const Bytes& bytes) {
    REQUIRE(bytes.size() > kInstanceIdTrailerBytes);
    return {bytes.begin(), bytes.end() - static_cast<std::ptrdiff_t>(kInstanceIdTrailerBytes)};
}

/// Version 3 (two seeded states, every shipped factory preset) and version 2 (the factory presets as they shipped
/// before the format step, frozen under tests/fixtures).
std::vector<std::pair<std::string, Bytes>> streams() {
    std::vector<std::pair<std::string, Bytes>> out{{"seeded 1 (v3)", seededState(1)},
                                                   {"seeded 2 (v3)", seededState(2)}};
    const auto add = [&out](const std::filesystem::path& root, const char* label) {
        const auto files = Krate::TestSupport::findFactoryPresets(root);
        REQUIRE(files.size() == 54u);
        for (const auto& file : files) {
            out.emplace_back(file.lexically_relative(root).generic_string() + label,
                             Krate::TestSupport::readComponentChunk(file));
        }
    };
    add(std::filesystem::path(INNEXUS_RESOURCES_DIR) / "presets", " (shipped, v3)");
    add(std::filesystem::path(INNEXUS_FIXTURES_DIR) / "v2_factory_presets", " (fixture, v2)");
    return out;
}

}  // namespace

TEST_CASE("Innexus: every state version gives one state through the processor and the controller",
          "[innexus][state][preset]") {
    for (const auto& [name, stream] : streams()) {
        INFO(name);
        const Bytes viaProcessor = processorPath(stream);
        const Bytes viaController = controllerPath(stream);
        CHECK(stateDifference(decode(viaProcessor), decode(viaController)) == "");
        // getState(setState(x)) is a fixed point, byte for byte.
        CHECK(processorPath(viaProcessor) == viaProcessor);
    }
}

TEST_CASE("Innexus: readComponentState gives the processor's state for every version", "[innexus][state][preset]") {
    for (const auto& [name, stream] : streams()) {
        INFO(name);
        const Innexus::ComponentState state = decode(stream);
        Steinberg::MemoryStream written;
        REQUIRE(Innexus::writeComponentState(state, state.instanceId, &written) == kResultOk);
        const Bytes bytes(written.getData(), written.getData() + written.getSize());
        CHECK(withoutTrailer(bytes) == withoutTrailer(processorPath(stream)));
    }
}

TEST_CASE("Innexus: a version-2 factory preset migrates to the version-3 file it became", "[innexus][state][preset]") {
    const std::filesystem::path v2Root = std::filesystem::path(INNEXUS_FIXTURES_DIR) / "v2_factory_presets";
    const std::filesystem::path v3Root = std::filesystem::path(INNEXUS_RESOURCES_DIR) / "presets";
    const auto files = Krate::TestSupport::findFactoryPresets(v2Root);
    REQUIRE(files.size() == 54u);
    for (const auto& v2File : files) {
        const auto rel = v2File.lexically_relative(v2Root);
        INFO(rel.generic_string());
        const Innexus::ComponentState migrated = decode(Krate::TestSupport::readComponentChunk(v2File));
        const Innexus::ComponentState current = decode(Krate::TestSupport::readComponentChunk(v3Root / rel));
        CHECK(stateDifference(migrated, current) == "");
        // The four M2 levels, exactly (the migration's arithmetic is the generator's).
        CHECK(migrated.harmonicLevel == current.harmonicLevel);
        CHECK(migrated.residualLevel == current.residualLevel);
        CHECK(migrated.residualBrightness == current.residualBrightness);
        CHECK(migrated.transientEmphasis == current.transientEmphasis);
    }
}

}} // namespace KRATE_UNITY_ID
