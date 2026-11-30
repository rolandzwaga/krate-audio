// ==============================================================================
// Self-test of tests/test_helpers/preset_state_paths_probe.h (specs/state-path-audit T8 part A)
// ==============================================================================
// A small fake plugin wired the way every plugin must be (shared state request, shared single-path load) passes the
// probe. The same plugin with a performEdit replay on load (report F5) must fail it: that case is [!shouldfail].
// ==============================================================================

#include "preset/preset_manager.h"
#include "preset/preset_manager_config.h"
#include "preset/preset_state_transport.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "test_helpers/preset_state_paths_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <memory>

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

}  // namespace

TEST_CASE("Krate_PresetStatePathsProbePassesOnOneWriterOneApply", "[preset][shared][state-paths]") {
    runProbeOnFake<false>();
}

TEST_CASE("Krate_PresetStatePathsProbeCatchesPerformEditReplay", "[preset][shared][state-paths][!shouldfail]") {
    runProbeOnFake<true>();
}
