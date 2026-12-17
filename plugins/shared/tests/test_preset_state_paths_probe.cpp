// ==============================================================================
// Self-test of tests/test_helpers/preset_state_paths_probe.h (specs/state-path-audit T8 part A)
// ==============================================================================
// A small fake plugin wired the way every plugin must be (shared state request, shared single-path load) passes the
// probe. The same plugin with a performEdit replay on load (report F5) must fail it: that case is [!shouldfail].
// ==============================================================================

#include "preset/preset_manager.h"
#include "preset/preset_manager_config.h"
#include "preset/preset_state_transport.h"
#include "processor/block_automation.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Steinberg::kResultFalse;
using Steinberg::kResultOk;
using Steinberg::tresult;

constexpr std::array<Steinberg::Vst::ParamID, 3> kParamIds{10, 11, 12};

Krate::Plugins::PresetManagerConfig probeFakeConfig() {
    return Krate::Plugins::PresetManagerConfig{
        .processorUID = Steinberg::FUID(0x9B0BE001, 0x9B0BE002, 0x9B0BE003, 0x9B0BE004),
        .pluginName = "ProbeFake",
        .pluginCategoryDesc = "Fx",
        .subcategoryNames = {"Alpha"}};
}

/// Three parameters, set by process() from the host's queue, written and read by getState / setState.
class ProbeFakeProcessor final : public Steinberg::Vst::AudioEffect {
public:
    std::array<double, 3> values{0.25, 0.5, 0.75};

    tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override {
        if (data.inputParameterChanges != nullptr) {
            for (Steinberg::int32 i = 0; i < data.inputParameterChanges->getParameterCount(); ++i) {
                auto* queue = data.inputParameterChanges->getParameterData(i);
                Steinberg::int32 offset = 0;
                Steinberg::Vst::ParamValue value = 0.0;
                if (queue == nullptr || queue->getPoint(queue->getPointCount() - 1, offset, value) != kResultTrue) {
                    continue;
                }
                for (std::size_t p = 0; p < kParamIds.size(); ++p) {
                    if (queue->getParameterId() == kParamIds[p]) {
                        values[p] = value;
                    }
                }
            }
        }
        return kResultOk;
    }
    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (const double v : values) {
            s.writeDouble(v);
        }
        return kResultOk;
    }
    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (double& v : values) {
            if (!s.readDouble(v)) {
                return kResultFalse;
            }
        }
        return kResultOk;
    }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        tresult result = kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
            return result;
        }
        return AudioEffect::notify(message);
    }

private:
    static constexpr tresult kResultTrue = Steinberg::kResultTrue;
};

/// The controller half. ReplayOnLoad = true adds the per-parameter performEdit replay the audit removes (F5).
template <bool ReplayOnLoad>
class ProbeFakeController final : public Steinberg::Vst::EditControllerEx1 {
public:
    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override {
        const tresult r = EditControllerEx1::initialize(context);
        for (const auto id : kParamIds) {
            parameters.addParameter(STR16("P"), nullptr, 0, 0.0, Steinberg::Vst::ParameterInfo::kCanAutomate, id);
        }
        return r;
    }
    tresult PLUGIN_API setComponentState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (const auto id : kParamIds) {
            double v = 0.0;
            if (!s.readDouble(v)) {
                return kResultFalse;
            }
            setParamNormalized(id, v);
        }
        return kResultOk;
    }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        if (manager_ && Krate::Plugins::forwardStateBytes(message, *manager_)) {
            return kResultOk;
        }
        return EditControllerEx1::notify(message);
    }

    Krate::Plugins::PresetManager* presetManagerForTest(const std::filesystem::path& user,
                                                        const std::filesystem::path& factory) {
        manager_ = std::make_unique<Krate::Plugins::PresetManager>(probeFakeConfig(), user, factory);
        manager_->setStateRequester(
            [this](std::uint32_t id) { return Krate::Plugins::requestProcessorState(*this, id); });
        manager_->setLoadProvider([this](Steinberg::IBStream* stream, const Krate::Plugins::PresetInfo&) {
            return Krate::Plugins::loadPresetStateSinglePath(*this, stream, [this](Steinberg::IBStream* s) {
                const tresult r = setComponentState(s);
                if constexpr (ReplayOnLoad) {
                    for (const auto id : kParamIds) {
                        beginEdit(id);
                        performEdit(id, getParamNormalized(id));
                        endEdit(id);
                    }
                }
                return r;
            });
        });
        return manager_.get();
    }

private:
    std::unique_ptr<Krate::Plugins::PresetManager> manager_;
};

template <bool ReplayOnLoad>
void runProbeOnFake() {
    using Controller = ProbeFakeController<ReplayOnLoad>;
    Krate::TestSupport::PresetStatePathsHooks<Controller, ProbeFakeProcessor> hooks;
    hooks.presetManager = [](Controller& c, const std::filesystem::path& user, const std::filesystem::path& factory) {
        return c.presetManagerForTest(user, factory);
    };
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

/// The three parameters delivered through Krate::Plugins::BlockAutomation (block-rate design 2.3): Continuous, a
/// reference-cell tick every 557 samples. OverlayPending: getState lays readPending over its values (a flush with no
/// audio is saved). DropOnLoad: setState raises a request that process() turns into dropPending() at its top (a
/// host point waiting for its tick never overwrites a state loaded after it).
template <bool OverlayPending, bool DropOnLoad>
class ProbeBlockAutomationProcessor final : public Steinberg::Vst::AudioEffect {
public:
    std::array<double, 3> values{0.25, 0.5, 0.75};

    tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override {
        if (stateLoaded_.exchange(false, std::memory_order_acq_rel)) {
            automation_.dropPending();
        }
        const auto n = static_cast<std::size_t>(std::max<Steinberg::int32>(data.numSamples, 0));
        automation_.begin(data.inputParameterChanges, n,
                          [](Steinberg::Vst::ParamID) { return Krate::Plugins::AutomationPolicy::Continuous; });
        const auto apply = [this](Steinberg::Vst::ParamID id, double v, Krate::Plugins::AutomationPolicy) {
            for (std::size_t p = 0; p < kParamIds.size(); ++p) {
                if (id == kParamIds[p]) {
                    values[p] = v;
                }
            }
        };
        for (std::size_t p = (kCell - position_ % kCell) % kCell; p < n; p += kCell) {
            automation_.deliverCurves(Krate::Plugins::AutomationPolicy::Continuous, p, apply);
        }
        automation_.end();
        position_ += n;
        return kResultOk;
    }
    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override {
        std::array<double, 3> image = values;
        // A load not yet taken by process() wins over the pending values, as HostBlockSlicer::readPending (T3.42).
        if constexpr (OverlayPending) {
            if (!stateLoaded_.load(std::memory_order_acquire)) {
                automation_.readPending([&](Steinberg::Vst::ParamID id, double v) {
                    for (std::size_t p = 0; p < kParamIds.size(); ++p) {
                        if (id == kParamIds[p]) {
                            image[p] = v;
                        }
                    }
                });
            }
        }
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (const double v : image) {
            s.writeDouble(v);
        }
        return kResultOk;
    }
    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (double& v : values) {
            if (!s.readDouble(v)) {
                return kResultFalse;
            }
        }
        if constexpr (DropOnLoad) {
            stateLoaded_.store(true, std::memory_order_release);
        }
        return kResultOk;
    }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        tresult result = kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
            return result;
        }
        return AudioEffect::notify(message);
    }

private:
    static constexpr std::size_t kCell = 557;
    Krate::Plugins::BlockAutomation<4> automation_;
    std::atomic<bool> stateLoaded_{false};
    std::size_t position_ = 0;
};

template <bool OverlayPending, bool DropOnLoad>
void runProbeOnBlockAutomationFake() {
    using Controller = ProbeFakeController<false>;
    using Processor = ProbeBlockAutomationProcessor<OverlayPending, DropOnLoad>;
    Krate::TestSupport::PresetStatePathsHooks<Controller, Processor> hooks;
    hooks.presetManager = [](Controller& c, const std::filesystem::path& user, const std::filesystem::path& factory) {
        return c.presetManagerForTest(user, factory);
    };
    hooks.blockAutomationMoves = true;
    Krate::TestSupport::checkPresetStatePaths(hooks);
}

/// The VST3 SDK's sample-accurate pattern (again_sampleaccurate agsa_processor.cpp): setState parks the loaded values
/// and the next process() applies them, so a getState before that call saves the OLD state (block-rate T4.12).
class ProbeDeferredLoadProcessor final : public Steinberg::Vst::AudioEffect {
public:
    std::array<double, 3> values{0.25, 0.5, 0.75};

    tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override {
        if (loadPending_.exchange(false, std::memory_order_acq_rel)) {
            values = loaded_;
        }
        if (data.inputParameterChanges != nullptr) {
            for (Steinberg::int32 i = 0; i < data.inputParameterChanges->getParameterCount(); ++i) {
                auto* queue = data.inputParameterChanges->getParameterData(i);
                Steinberg::int32 offset = 0;
                Steinberg::Vst::ParamValue value = 0.0;
                if (queue == nullptr ||
                    queue->getPoint(queue->getPointCount() - 1, offset, value) != Steinberg::kResultTrue) {
                    continue;
                }
                for (std::size_t p = 0; p < kParamIds.size(); ++p) {
                    if (queue->getParameterId() == kParamIds[p]) {
                        values[p] = value;
                    }
                }
            }
        }
        return kResultOk;
    }
    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (const double v : values) {
            s.writeDouble(v);
        }
        return kResultOk;
    }
    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override {
        Steinberg::IBStreamer s(stream, kLittleEndian);
        for (double& v : loaded_) {
            if (!s.readDouble(v)) {
                return kResultFalse;
            }
        }
        loadPending_.store(true, std::memory_order_release);
        return kResultOk;
    }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        tresult result = kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
            return result;
        }
        return AudioEffect::notify(message);
    }

private:
    std::array<double, 3> loaded_{};
    std::atomic<bool> loadPending_{false};
};

}  // namespace

TEST_CASE("Krate_PresetStatePathsProbePassesOnOneWriterOneApply", "[preset][shared][state-paths]") {
    runProbeOnFake<false>();
}

TEST_CASE("Krate_PresetStatePathsProbeCatchesPerformEditReplay", "[preset][shared][state-paths][!shouldfail]") {
    runProbeOnFake<true>();
}

TEST_CASE("Krate_PresetStatePathsProbeBlockAutomationMovesPass", "[preset][shared][state-paths]") {
    runProbeOnBlockAutomationFake</*OverlayPending*/ true, /*DropOnLoad*/ true>();
}

TEST_CASE("Krate_PresetStatePathsProbeCatchesLostZeroLengthFlush", "[preset][shared][state-paths][!shouldfail]") {
    runProbeOnBlockAutomationFake</*OverlayPending*/ false, /*DropOnLoad*/ true>();  // move A fails
}

TEST_CASE("Krate_PresetStatePathsProbeCatchesStalePointAfterLoad", "[preset][shared][state-paths][!shouldfail]") {
    runProbeOnBlockAutomationFake</*OverlayPending*/ true, /*DropOnLoad*/ false>();  // move B fails
}

TEST_CASE("Krate_PresetStatePathsProbeCatchesLoadAppliedOnlyInProcess",
          "[preset][shared][state-paths][!shouldfail]") {
    using Controller = ProbeFakeController<false>;
    Krate::TestSupport::PresetStatePathsHooks<Controller, ProbeDeferredLoadProcessor> hooks;
    hooks.presetManager = [](Controller& c, const std::filesystem::path& user, const std::filesystem::path& factory) {
        return c.presetManagerForTest(user, factory);
    };
    Krate::TestSupport::checkPresetStatePaths(hooks);  // move C fails: getState before process() saves the old state
}

}} // namespace KRATE_UNITY_ID
