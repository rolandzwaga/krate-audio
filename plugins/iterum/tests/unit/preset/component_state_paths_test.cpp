// ==============================================================================
// Iterum: one state through both load paths (state-path audit Phase 5, T9.4)
// ==============================================================================
// Every historical layout of the component state, loaded through the processor path (Processor::setState) and
// through the controller path (Controller::setComponentState, whose normalized parameters a host would send back to
// the processor), must give the same state; and getState(setState(x)) is a fixed point.
//
// The controller path is measured where it matters: the controller's normalized values go into a fresh Processor as
// parameter changes, and that processor's getState is compared with the processor path's, word by word (Iterum's
// stream is 4-byte words only: float and int32). A float word may differ by the normalize / denormalize round trip
// (a relative 2e-5); every other word must be equal.
//
// Historical layouts: Iterum's state has no version field; it grew by tails appended after every mode pack. A state
// from before the Freeze redesign lacks the capture tail (3 words), one from before Pattern Length: Free also lacks
// the MultiTap length (1 word), one from before Tape sync also lacks the Tape sync tail (2 words).

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include <vst_param_changes.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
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
constexpr size_t kFreezeCaptureWords = 3;
constexpr size_t kMultiTapLengthWords = 1;
constexpr size_t kTapeSyncWords = 2;

/// A Processor ready to process, as a host prepares it.
std::unique_ptr<Iterum::Processor> activeProcessor() {
    auto proc = std::make_unique<Iterum::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(static_cast<Steinberg::TBool>(true)) == kResultOk);
    return proc;
}

/// One block of silence through @p proc, with @p changes as its parameter input.
void runBlock(Iterum::Processor& proc, Steinberg::Vst::IParameterChanges* changes) {
    std::vector<float> inL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> inR(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outL(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlock), 0.0f);
    float* inChannels[2] = {inL.data(), inR.data()};
    float* outChannels[2] = {outL.data(), outR.data()};
    Steinberg::Vst::AudioBusBuffers in{};
    in.numChannels = 2;
    in.channelBuffers32 = inChannels;
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = outChannels;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    data.numInputs = 1;
    data.inputs = &in;
    data.numOutputs = 1;
    data.outputs = &out;
    data.inputParameterChanges = changes;
    REQUIRE(proc.process(data) == kResultOk);
}

Bytes stateOf(Iterum::Processor& proc) {
    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// The state a fresh processor saves after the host sends it @p values.
Bytes stateFromValues(const Values& values) {
    auto proc = activeProcessor();
    Krate::Test::ParameterChanges changes;
    for (const auto& [id, value] : values) changes.addChange(id, value);
    runBlock(*proc, &changes);
    Bytes bytes = stateOf(*proc);
    proc->setActive(static_cast<Steinberg::TBool>(false));
    proc->terminate();
    return bytes;
}

/// The processor path: setState, one block, getState.
Bytes processorPath(const Bytes& stream) {
    auto proc = activeProcessor();
    Bytes in(stream);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(proc->setState(&load) == kResultOk);
    runBlock(*proc, nullptr);
    Bytes bytes = stateOf(*proc);
    proc->setActive(static_cast<Steinberg::TBool>(false));
    proc->terminate();
    return bytes;
}

/// Every writable parameter the controller registers, with its value from @p value(info).
template <typename ValueOf>
Values controllerValues(Iterum::Controller& ctrl, ValueOf value) {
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
    auto ctrl = Steinberg::owned(new Iterum::Controller());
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

/// A state saved by a processor with every writable parameter at a value derived from its id and @p seed.
Bytes seededState(unsigned seed) {
    Steinberg::Vst::HostApplication host;
    auto ctrl = Steinberg::owned(new Iterum::Controller());
    REQUIRE(ctrl->initialize(&host) == kResultOk);
    const Values values = controllerValues(*ctrl, [seed](const Steinberg::Vst::ParameterInfo& info) {
        const unsigned h = (info.id * 2654435761u) ^ (seed * 40503u);
        if (info.stepCount > 0) {
            const auto steps = static_cast<unsigned>(info.stepCount);
            return static_cast<double>(h % (steps + 1)) / static_cast<double>(steps);
        }
        return 0.05 + 0.9 * static_cast<double>(h % 1000u) / 1000.0;
    });
    ctrl->terminate();
    return stateFromValues(values);
}

Bytes withoutLastWords(const Bytes& bytes, size_t words) {
    REQUIRE(bytes.size() >= words * 4);
    return {bytes.begin(), bytes.end() - static_cast<std::ptrdiff_t>(words * 4)};
}

std::uint32_t wordAt(const Bytes& bytes, size_t index) {
    std::uint32_t w = 0;
    std::memcpy(&w, bytes.data() + index * 4, 4);
    return w;
}

bool isNormalFloat(std::uint32_t w) {
    const std::uint32_t exponent = (w >> 23) & 0xFFu;
    return exponent != 0 && exponent != 0xFFu;
}

/// "" when @p a and @p b hold the same state, else the differing words (index, both as int32 and as float).
std::string stateDifference(const Bytes& a, const Bytes& b) {
    std::ostringstream out;
    if (a.size() != b.size()) out << "sizes " << a.size() << " vs " << b.size() << "; ";
    const size_t words = std::min(a.size(), b.size()) / 4;
    int shown = 0;
    for (size_t i = 0; i < words; ++i) {
        const std::uint32_t wa = wordAt(a, i);
        const std::uint32_t wb = wordAt(b, i);
        if (wa == wb) continue;
        float fa = 0.0f;
        float fb = 0.0f;
        std::memcpy(&fa, &wa, 4);
        std::memcpy(&fb, &wb, 4);
        if (isNormalFloat(wa) && isNormalFloat(wb) &&
            std::fabs(fa - fb) <= 2e-5f * std::max(std::fabs(fa), std::fabs(fb)) + 1e-6f) {
            continue;
        }
        if (shown++ < 12) {
            out << "word " << i << ": " << static_cast<std::int32_t>(wa) << " / " << fa << " vs "
                << static_cast<std::int32_t>(wb) << " / " << fb << "; ";
        }
    }
    if (shown > 12) out << "... (" << shown << " words)";
    return out.str();
}

}  // namespace

/// The historical layouts of a seeded state.
static std::vector<std::pair<const char*, Bytes>> layoutsOf(const Bytes& full) {
    return {
        {"current", full},
        {"before the Freeze capture tail", withoutLastWords(full, kFreezeCaptureWords)},
        {"before Pattern Length: Free", withoutLastWords(full, kFreezeCaptureWords + kMultiTapLengthWords)},
        {"before Tape sync", withoutLastWords(full, kFreezeCaptureWords + kMultiTapLengthWords + kTapeSyncWords)},
    };
}

TEST_CASE("Iterum: every historical state layout gives one state through the processor and the controller",
          "[iterum][state][preset]") {
    for (const unsigned seed : {1u, 2u}) {
        for (const auto& [name, stream] : layoutsOf(seededState(seed))) {
            INFO("seed " << seed << ", layout " << name);
            const Bytes viaProcessor = processorPath(stream);
            const Bytes viaController = controllerPath(stream);
            CHECK(stateDifference(viaProcessor, viaController) == "");
            // getState(setState(x)) is a fixed point, byte for byte.
            CHECK(processorPath(viaProcessor) == viaProcessor);
        }
    }
}

TEST_CASE("Iterum: readComponentState gives the processor's state for every historical layout",
          "[iterum][state][preset]") {
    for (const unsigned seed : {1u, 2u}) {
        for (const auto& [name, stream] : layoutsOf(seededState(seed))) {
            INFO("seed " << seed << ", layout " << name);
            Bytes in(stream);
            Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
            Iterum::ComponentState state;
            REQUIRE(Iterum::readComponentState(&load, state) == kResultOk);
            Steinberg::MemoryStream written;
            REQUIRE(Iterum::writeComponentState(state, &written) == kResultOk);
            const Bytes bytes(written.getData(), written.getData() + written.getSize());
            CHECK(bytes == processorPath(stream));
        }
    }
}

}} // namespace KRATE_UNITY_ID
