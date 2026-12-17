// ==============================================================================
// Seraphis: one state through both load paths (state-path audit Phase 5, T9.5)
// ==============================================================================
// Every historical layout of the component state, loaded through the processor path (Processor::setState) and
// through the controller path (Controller::setComponentState, whose normalized parameters a host would send back to
// the processor), must give the same state; getState(setState(x)) is a fixed point; and the one reader, written
// back by the one writer, gives the processor's state.
//
// The controller path is measured where it matters: the controller's normalized values go into a fresh Processor as
// parameter changes, and that processor's getState is compared with the processor path's. The parameter blocks
// ([global] .. [morph] scalars, [life] .. [effects]) are 4-byte words, and a float word may differ by the
// normalize / denormalize round trip (a relative 2e-5); every other byte must be equal. The seeded states keep the
// factory payloads and no partial override, which is all a parameter can carry.
//
// Historical layouts (plugin_ids.h, processor.cpp's write order): version 1 ends after [macro] (36 B), version 2
// after [aether] (2532 B), Phase 10's version 3 after [effects] (2596 B), Phase 11 appends [partials] (2868 B).

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "seraphis_test_fixture.h"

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
using SeraphisTest::ProcessorFixture;
using Values = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;

constexpr int32 kBlock = 256;
constexpr size_t kV1Bytes = 36;
constexpr size_t kV2Bytes = 2532;
constexpr size_t kPhase10Bytes = 2596;
constexpr size_t kCurrentBytes = 2868;
// The [morph] payloads and the [partials] block are not parameter words.
constexpr size_t kPayloadBegin = 136;
constexpr size_t kPayloadEnd = 2300;

Bytes stateOf(Seraphis::Processor& proc) {
    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// The state a fresh processor saves after the host sends it @p values.
Bytes stateFromValues(const Values& values) {
    ProcessorFixture fx;
    REQUIRE(fx.prepare(48000.0, kBlock) == kResultOk);
    for (const auto& [id, value] : values) fx.setParam(id, value);
    REQUIRE(fx.processBlock(kBlock) == kResultOk);
    return stateOf(*fx.proc);
}

/// The processor path: setState, one block, getState.
Bytes processorPath(const Bytes& stream) {
    ProcessorFixture fx;
    REQUIRE(fx.prepare(48000.0, kBlock) == kResultOk);
    Bytes in(stream);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(fx.proc->setState(&load) == kResultOk);
    REQUIRE(fx.processBlock(kBlock) == kResultOk);
    return stateOf(*fx.proc);
}

/// Every writable parameter the controller registers, with its value from @p value(info).
template <typename ValueOf>
Values controllerValues(Seraphis::Controller& ctrl, ValueOf value) {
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
    auto ctrl = Steinberg::owned(new Seraphis::Controller());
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
    auto ctrl = Steinberg::owned(new Seraphis::Controller());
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

/// The first @p bytes of @p full, with the version word set to @p version.
Bytes prefix(const Bytes& full, size_t bytes, int32 version) {
    REQUIRE(full.size() >= bytes);
    Bytes out(full.begin(), full.begin() + static_cast<std::ptrdiff_t>(bytes));
    std::memcpy(out.data(), &version, 4);
    return out;
}

std::vector<std::pair<const char*, Bytes>> layoutsOf(const Bytes& full) {
    REQUIRE(full.size() == kCurrentBytes);
    return {
        {"current (Phase 11)", full},
        {"Phase 10 (version 3, no [partials])", prefix(full, kPhase10Bytes, 3)},
        {"version 2", prefix(full, kV2Bytes, 2)},
        {"version 1", prefix(full, kV1Bytes, 1)},
    };
}

bool isNormalFloat(std::uint32_t w) {
    const std::uint32_t exponent = (w >> 23) & 0xFFu;
    return exponent != 0 && exponent != 0xFFu;
}

/// "" when @p a and @p b hold the same state, else what differs.
std::string stateDifference(const Bytes& a, const Bytes& b) {
    std::ostringstream out;
    if (a.size() != b.size()) {
        out << "sizes " << a.size() << " vs " << b.size();
        return out.str();
    }
    int shown = 0;
    const auto inParameterWords = [&](size_t offset) {
        return offset < kPayloadBegin || (offset >= kPayloadEnd && offset < kPhase10Bytes);
    };
    for (size_t i = 0; i + 4 <= a.size(); i += 4) {
        if (!inParameterWords(i)) continue;
        std::uint32_t wa = 0;
        std::uint32_t wb = 0;
        std::memcpy(&wa, a.data() + i, 4);
        std::memcpy(&wb, b.data() + i, 4);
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
            out << "offset " << i << ": " << static_cast<std::int32_t>(wa) << " / " << fa << " vs "
                << static_cast<std::int32_t>(wb) << " / " << fb << "; ";
        }
    }
    for (size_t i = 0; i < a.size(); ++i) {
        const bool word = inParameterWords(i - i % 4);
        if (!word && a[i] != b[i]) {
            out << "first non-parameter byte difference at " << i;
            break;
        }
    }
    return out.str();
}

}  // namespace

TEST_CASE("Seraphis: every historical state layout gives one state through the processor and the controller",
          "[seraphis][state][preset]") {
    for (const unsigned seed : {1u, 2u}) {
        for (const auto& [name, stream] : layoutsOf(seededState(seed))) {
            INFO("seed " << seed << ", layout " << name);
            const Bytes viaProcessor = processorPath(stream);
            const Bytes viaController = controllerPath(stream);
            const std::string difference = stateDifference(viaProcessor, viaController);
            INFO(difference);
            CHECK(difference.empty());
            // getState(setState(x)) is a fixed point, byte for byte.
            CHECK(processorPath(viaProcessor) == viaProcessor);
        }
    }
}

TEST_CASE("Seraphis: readComponentState gives the processor's state for every layout that carries the payloads",
          "[seraphis][state][preset]") {
    for (const unsigned seed : {1u, 2u}) {
        for (const auto& [name, stream] : layoutsOf(seededState(seed))) {
            if (stream.size() < kV2Bytes) continue;  // version 1 has no payloads: the processor's factory table fills them
            INFO("seed " << seed << ", layout " << name);
            Bytes in(stream);
            Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
            Seraphis::ComponentState state;
            REQUIRE(Seraphis::readComponentState(&load, state) == Steinberg::kResultTrue);
            Steinberg::MemoryStream written;
            REQUIRE(Seraphis::writeComponentState(state, &written) == Steinberg::kResultTrue);
            const Bytes bytes(written.getData(), written.getData() + written.getSize());
            CHECK(bytes == processorPath(stream));
        }
    }
}

}} // namespace KRATE_UNITY_ID
