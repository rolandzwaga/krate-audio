#pragma once
// Krate Demo fixture: the audio processor (specs/krate-demo-phase3 plan §3.3 "Sources", FR-003). Two parameters, gain
// and bypass, applied to the audio only. Includes no presentation header, no transport library and no mutex header
// (FR-003, checked by fixture-isolation.test.mjs).

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <cstdint>

namespace Krate::DemoFixture {

class FixtureProcessor : public Steinberg::Vst::AudioEffect {
public:
    FixtureProcessor();

    static Steinberg::FUnknown* createInstance(void* context);

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs,
                                                     Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs,
                                                     Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

private:
    friend struct FixtureTestAccess;   // defined only in apps/krate-demo/fixture-plugin/tests (FR-090)

    std::atomic<float> appliedGain_{1.0f};            // relaxed stores in process(); read only by FixtureTestAccess
    std::atomic<std::uint64_t> processCalls_{0};
    float gain_ = 1.0f;
    bool bypass_ = false;
};

} // namespace Krate::DemoFixture
