#pragma once
// Krate Demo fixture: the audio processor (specs/krate-demo-phase3 plan §3.3 "Sources", FR-003). Two parameters, gain
// and bypass, applied to the audio only; a program sets the gain (specs/krate-demo-phase25 FR-051). Includes no
// presentation header, no transport library and no mutex header (FR-003, checked by fixture-isolation.test.mjs).

#include "fixture_received_record.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <array>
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

    // DS5 (specs/krate-demo-phase5 plan §3.23): what process() received, and the 16-voice sine bank it renders.
    struct FixtureVoice {
        std::int16_t channel = -1;
        std::int16_t pitch = -1;
        double phase = 0.0;
        float velocity = 0.0f;
    };
    FixtureReceivedRecord received_;
    std::array<FixtureVoice, 16> voices_{};
    double sampleRate_ = 48000.0;
};

} // namespace Krate::DemoFixture
