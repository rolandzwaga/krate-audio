// ==============================================================================
// Ruinae: one reader for processor and controller (specs/state-path-audit Phase 5, T9.3)
// ==============================================================================
// A state reaches the controller the same way whether the controller reads the stream itself (setComponentState)
// or reads what the processor saves after loading it (setState -> getState): one reader (readComponentState) holds
// every version gate and migration for both components. Covered: a randomized current state as the current version
// and as version 8 (the same layout, read with the pre-v9 migrations), and the same state cut at offsets past the
// required prefix (older states end early; every pack starts at its default, R-212). The voice routes, which the
// controller caches beside its parameters, are compared too.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/state_prefix_validator.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include <vst_param_changes.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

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

struct ControllerView {
    ParamValues params;
    std::vector<std::string> routes;  ///< the cached voice routes, field by field
};

ControllerView controllerLoad(const std::vector<char>& bytes) {
    auto controller = std::make_unique<Ruinae::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<char> in(bytes);
    Steinberg::MemoryStream stream(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(controller->setComponentState(&stream) == Steinberg::kResultTrue);
    ControllerView view;
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        view.params.emplace_back(info.id, controller->getParamNormalized(info.id));
    }
    for (int r = 0; r < 16; ++r) {
        const auto& route = controller->cachedVoiceRouteForTest(r);
        view.routes.push_back(std::to_string(static_cast<int>(route.source)) + "/" +
                              std::to_string(static_cast<int>(route.destination)) + "/" +
                              std::to_string(route.amount) + "/" + std::to_string(static_cast<int>(route.curve)) +
                              "/" + std::to_string(route.smoothMs) + "/" + std::to_string(static_cast<int>(route.scale)) +
                              "/" + std::to_string(route.bypass) + "/" + std::to_string(route.active));
    }
    controller->terminate();
    return view;
}

std::unique_ptr<Ruinae::Processor> makeProcessor() {
    auto p = std::make_unique<Ruinae::Processor>();
    REQUIRE(p->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = 44100.0;
    setup.maxSamplesPerBlock = 512;
    REQUIRE(p->setupProcessing(setup) == Steinberg::kResultOk);
    return p;
}

std::vector<char> processorResave(const std::vector<char>& bytes) {
    auto processor = makeProcessor();
    std::vector<char> in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(processor->setState(&load) == Steinberg::kResultTrue);
    Steinberg::MemoryStream saved;
    REQUIRE(processor->getState(&saved) == Steinberg::kResultTrue);
    processor->terminate();
    return {saved.getData(), saved.getData() + saved.getSize()};
}

/// A current-version state with every registered parameter at a seeded random value, applied by the processor's own
/// parameter handling in one block, as getState then writes it.
std::vector<char> randomCurrentState(std::uint32_t seed) {
    auto controller = std::make_unique<Ruinae::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    Krate::Test::ParameterChanges changes;
    std::mt19937 rng(seed);
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        double norm = static_cast<double>(rng()) / 4294967295.0;
        if (info.stepCount > 0) {
            norm = static_cast<double>(static_cast<int>(norm * info.stepCount + 0.5)) / info.stepCount;
        }
        changes.addChange(info.id, norm);
    }
    controller->terminate();
    auto processor = makeProcessor();
    Steinberg::Vst::ProcessData data{};
    data.numSamples = 0;
    data.inputParameterChanges = &changes;
    processor->process(data);
    // Voice routes reach the processor by message; fill every other slot with seeded values.
    for (int slot = 0; slot < Krate::Plugins::kMaxVoiceRoutes; slot += 2) {
        auto msg = Steinberg::owned(new Steinberg::Vst::HostMessage());
        msg->setMessageID("VoiceModRouteUpdate");
        auto* attrs = msg->getAttributes();
        attrs->setInt("slotIndex", slot);
        attrs->setInt("source", static_cast<Steinberg::int64>(rng() % 8));
        attrs->setInt("destination", static_cast<Steinberg::int64>(rng() % 8));
        attrs->setFloat("amount", static_cast<double>(rng()) / 4294967295.0 * 2.0 - 1.0);
        attrs->setInt("curve", static_cast<Steinberg::int64>(rng() % 4));
        attrs->setFloat("smoothMs", static_cast<double>(rng() % 100));
        attrs->setInt("scale", static_cast<Steinberg::int64>(rng() % 5));
        attrs->setInt("bypass", static_cast<Steinberg::int64>(rng() % 2));
        attrs->setInt("active", 1);
        REQUIRE(processor->notify(msg) == Steinberg::kResultOk);
    }
    Steinberg::MemoryStream out;
    REQUIRE(processor->getState(&out) == Steinberg::kResultTrue);
    processor->terminate();
    return {out.getData(), out.getData() + out.getSize()};
}

void checkSame(const ControllerView& direct, const ControllerView& viaProcessor) {
    REQUIRE(direct.params.size() == viaProcessor.params.size());
    int differing = 0;
    std::string first;
    for (std::size_t i = 0; i < direct.params.size(); ++i) {
        if (direct.params[i] != viaProcessor.params[i] && differing++ < 8) {
            first += "\n  param " + std::to_string(direct.params[i].first) + ": controller read " +
                     std::to_string(direct.params[i].second) + ", processor's re-save " +
                     std::to_string(viaProcessor.params[i].second);
        }
    }
    INFO(differing << " parameter(s) differ" << first);
    CHECK(differing == 0);
    CHECK(direct.routes == viaProcessor.routes);
}

}  // namespace

TEST_CASE("Ruinae every state reaches the controller as the processor reads it", "[ruinae][state][state-paths]") {
    const std::vector<char> current = randomCurrentState(0x7A93u);
    SECTION("the current version") { checkSame(controllerLoad(current), controllerLoad(processorResave(current))); }
    SECTION("version 8: the same layout, read with the pre-v9 migrations") {
        std::vector<char> v8 = current;
        const std::int32_t version8 = 8;
        std::memcpy(v8.data(), &version8, sizeof(version8));
        checkSame(controllerLoad(v8), controllerLoad(processorResave(v8)));
    }
    SECTION("a stream that ends past the required prefix") {
        std::size_t prefixEnd = 4;
        while (prefixEnd < current.size() &&
               !Ruinae::isRequiredStatePrefixComplete(current.data(), prefixEnd, Ruinae::kCurrentStateVersion)) {
            ++prefixEnd;
        }
        REQUIRE(prefixEnd < current.size());
        for (std::size_t end = prefixEnd; end < current.size(); end += (current.size() - prefixEnd) / 23 + 1) {
            INFO("ends at byte " << end << " of " << current.size());
            const std::vector<char> cut(current.begin(), current.begin() + static_cast<std::ptrdiff_t>(end));
            checkSame(controllerLoad(cut), controllerLoad(processorResave(cut)));
        }
    }
}

}} // namespace KRATE_UNITY_ID
