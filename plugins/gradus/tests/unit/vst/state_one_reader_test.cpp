// ==============================================================================
// Gradus: one reader for processor and controller (specs/state-path-audit Phase 5, T9.2)
// ==============================================================================
// Every Gradus state version, and an arp block that ends early at each of its optional sections (older presets),
// reaches the controller the same way whether the controller reads the stream itself (setComponentState) or reads
// what the processor saves after loading it (setState -> getState). One reader (readComponentState) holds every
// version gate and migration for both components.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using ParamValues = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;

/// Every registered parameter's normalized value, in registration order.
ParamValues parameterValues(Gradus::Controller& c) {
    ParamValues out;
    for (Steinberg::int32 i = 0; i < c.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(c.getParameterInfo(i, info) == Steinberg::kResultOk);
        out.emplace_back(info.id, c.getParamNormalized(info.id));
    }
    return out;
}

ParamValues controllerLoad(const std::vector<char>& bytes) {
    auto controller = std::make_unique<Gradus::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<char> in(bytes);
    Steinberg::MemoryStream stream(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(controller->setComponentState(&stream) == Steinberg::kResultOk);
    auto values = parameterValues(*controller);
    controller->terminate();
    return values;
}

std::vector<char> processorResave(const std::vector<char>& bytes) {
    auto processor = std::make_unique<Gradus::Processor>();
    REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<char> in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(processor->setState(&load) == Steinberg::kResultOk);
    Steinberg::MemoryStream saved;
    REQUIRE(processor->getState(&saved) == Steinberg::kResultOk);
    processor->terminate();
    return {saved.getData(), saved.getData() + saved.getSize()};
}

/// A current-version state with every registered parameter at a seeded random value, as the processor's own
/// parameter handler sets it, written by the one writer.
std::vector<char> randomCurrentState(std::uint32_t seed) {
    auto controller = std::make_unique<Gradus::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    auto params = std::make_unique<Gradus::ArpeggiatorParams>();
    std::mt19937 rng(seed);
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        double norm = static_cast<double>(rng()) / 4294967295.0;
        if (info.stepCount > 0) {
            norm = static_cast<double>(static_cast<int>(norm * info.stepCount + 0.5)) / info.stepCount;
        }
        Gradus::handleArpParamChange(*params, info.id, norm);
    }
    controller->terminate();
    Steinberg::MemoryStream stream;
    REQUIRE(Gradus::writeComponentState(*params, &stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

void setVersion(std::vector<char>& bytes, std::int32_t version) {
    std::memcpy(bytes.data(), &version, sizeof(version));
}

/// The arp block's optional sections start at these byte offsets of a current state (version word included):
/// after the base parameters, then after each lane / feature an older preset ends at.
std::vector<std::size_t> earlyEnds() {
    constexpr std::size_t kBase = 4 + 4 * 6 + 4 * 3 + 4 * 2;  // version, 6 ints, 3 floats, latch + retrigger
    constexpr std::size_t kLane = 4 + 32 * 4;                  // length + 32 steps
    return {kBase, kBase + kLane, kBase + 2 * kLane, kBase + 3 * kLane};
}

void checkSame(const ParamValues& direct, const ParamValues& viaProcessor) {
    REQUIRE(direct.size() == viaProcessor.size());
    int differing = 0;
    std::string first;
    for (std::size_t i = 0; i < direct.size(); ++i) {
        if (direct[i] != viaProcessor[i] && differing++ < 8) {
            first += "\n  param " + std::to_string(direct[i].first) + ": controller read " +
                     std::to_string(direct[i].second) + ", processor's re-save " + std::to_string(viaProcessor[i].second);
        }
    }
    INFO(differing << " parameter(s) differ" << first);
    CHECK(differing == 0);
}

}  // namespace

TEST_CASE("Gradus every state version reaches the controller as the processor reads it",
          "[gradus][state][state-paths]") {
    const std::vector<char> current = randomCurrentState(0x7A92u);
    const std::vector<char> v3 = current;
    std::vector<char> v2 = processorResave(current);  // the processor's re-save, appendix and all
    // v1 / v2: the arp block without the Sequencer Note lane appendix (cut at the appendix: re-saving a v3 state
    // whose appendix is at the end, the appendix starts where saveArpParams ended)
    {
        Steinberg::MemoryStream arpOnly;
        auto params = std::make_unique<Gradus::ArpeggiatorParams>();
        std::vector<char> in(current);
        Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
        Steinberg::IBStreamer reader(&load, kLittleEndian);
        std::int32_t version = 0;
        REQUIRE(reader.readInt32(version));
        REQUIRE(Gradus::loadArpParams(*params, reader));
        Steinberg::int64 arpEnd = 0;
        REQUIRE(load.tell(&arpEnd) == Steinberg::kResultOk);
        v2.assign(current.begin(), current.begin() + static_cast<std::ptrdiff_t>(arpEnd));
        setVersion(v2, 2);
    }
    std::vector<char> v1 = v2;
    setVersion(v1, 1);

    SECTION("version 1") { checkSame(controllerLoad(v1), controllerLoad(processorResave(v1))); }
    SECTION("version 2") { checkSame(controllerLoad(v2), controllerLoad(processorResave(v2))); }
    SECTION("version 3") { checkSame(controllerLoad(v3), controllerLoad(processorResave(v3))); }
    SECTION("an arp block that ends at an optional section (older presets)") {
        for (const std::size_t end : earlyEnds()) {
            INFO("ends at byte " << end);
            std::vector<char> early(v2.begin(), v2.begin() + static_cast<std::ptrdiff_t>(end));
            checkSame(controllerLoad(early), controllerLoad(processorResave(early)));
        }
    }
}

}} // namespace KRATE_UNITY_ID
