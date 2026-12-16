// ==============================================================================
// Processor: a host block longer than the declared maximum stays inside every buffer (block-rate audit T3.25)
// ==============================================================================
// BR-135 / BR-008: the mode-crossfade buffers, the spectral FFT-size fade buffers and the engines' own work buffers
// (ReverseDelay's and SpectralDelay's dry stores, DigitalDelay's wavefold buffers) were sized to the host's
// ProcessSetup::maxSamplesPerBlock, and process() wrote numSamples samples into them with no bound. The shared slicer
// (plugins/shared/src/processor/block_slicer.h) now cuts every call on absolute multiples of the constant
// Processor::kMaxSlice, and every buffer a slice renders into is prepared to that constant, so a block above the
// declared maximum renders as several slices and never overruns. The VST3 contract forbids such a block; the bars
// (B4: no crash at any rate x block) do not rely on the host keeping it.
//
// The processor is heap-allocated: it holds every mode's DSP, and a stack instance risks a stack overflow.

#include "controller/controller.h"
#include "delay_mode.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include <krate/dsp/core/db_utils.h>

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr Steinberg::int32 kDeclaredMax = 256;
constexpr Steinberg::int32 kHostBlock = 4096;
constexpr std::size_t kSliceCap = 2048;

double modeNormalized(Iterum::DelayMode mode) {
    return static_cast<double>(static_cast<int>(mode)) / 9.0;
}

/// A processor set up for blocks of at most 256 samples at 44.1 kHz, and a host buffer of 4096.
class Rig {
public:
    Rig() : proc_(Steinberg::owned(new Iterum::Processor())) {
        REQUIRE(proc_->initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = kDeclaredMax,
                                           .sampleRate = kSampleRate};
        REQUIRE(proc_->setupProcessing(setup) == Steinberg::kResultOk);
        REQUIRE(proc_->setActive(true) == Steinberg::kResultOk);
        REQUIRE(data_.prepare(*proc_, kHostBlock, Steinberg::Vst::kSample32));
        data_.inputParameterChanges = &input_;
    }

    ~Rig() {
        data_.unprepare();
        proc_->setActive(static_cast<Steinberg::TBool>(false));
        proc_->terminate();
    }

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;

    [[nodiscard]] Iterum::Processor& processor() { return *proc_; }

    void queue(ParamID id, ParamValue value) {
        Steinberg::int32 index = 0;
        if (auto* q = input_.addParameterData(id, index)) {
            Steinberg::int32 pointIndex = 0;
            q->addPoint(0, value, pointIndex);
        }
    }

    /// One call of n samples of white noise; the parameter queue is cleared after it.
    Steinberg::tresult processNoise(Steinberg::int32 n) {
        data_.numSamples = n;
        for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
            float* in = data_.inputs[0].channelBuffers32[ch];
            for (Steinberg::int32 i = 0; i < n; ++i) {
                seed_ = seed_ * 1664525u + 1013904223u;
                in[i] = 0.5f * (static_cast<float>(seed_ >> 8) / 8388608.0f - 1.0f);
            }
        }
        const Steinberg::tresult result = proc_->process(data_);
        input_.clearQueue();
        return result;
    }

    /// Calls within the declared maximum until the 50 ms mode crossfade of a mode set before them is over.
    void settle() {
        for (int i = 0; i < 12; ++i) {
            REQUIRE(processNoise(kDeclaredMax) == Steinberg::kResultTrue);
        }
    }

    /// Every output sample of the last call is finite; returns the largest magnitude.
    [[nodiscard]] float checkFiniteAndPeak(Steinberg::int32 n) const {
        float peak = 0.0f;
        std::size_t nonFinite = 0;
        for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
            const float* out = data_.outputs[0].channelBuffers32[ch];
            for (Steinberg::int32 i = 0; i < n; ++i) {
                if (!Krate::DSP::detail::isFinite(out[i])) {
                    ++nonFinite;
                } else {
                    peak = std::max(peak, std::abs(out[i]));
                }
            }
        }
        CHECK(nonFinite == 0u);
        return peak;
    }

private:
    Steinberg::IPtr<Iterum::Processor> proc_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges input_{16};
    std::uint32_t seed_ = 12345u;
};

}  // namespace

TEST_CASE("Iterum_BlockAboveDeclaredMaximumStaysInBounds", "[iterum][block-rate][host-contract]") {
    {
        Rig rig;
        const std::size_t capacity = rig.processor().renderCapacityForTest();
        std::printf("declared maximum %d, render buffers hold %zu samples, slice cap %zu\n", kDeclaredMax, capacity,
                    kSliceCap);
        // Checked before any oversized call: on the unfixed processor the call below would overrun the heap.
        REQUIRE(capacity >= kSliceCap);
    }

    SECTION("a mode switch Digital -> PingPong in the call: the 50 ms crossfade runs across the oversized block") {
        Rig rig;
        rig.queue(Iterum::kModeId, modeNormalized(Iterum::DelayMode::Digital));
        rig.settle();
        rig.queue(Iterum::kModeId, modeNormalized(Iterum::DelayMode::PingPong));
        REQUIRE(rig.processNoise(kHostBlock) == Steinberg::kResultTrue);
        const float peak = rig.checkFiniteAndPeak(kHostBlock);
        std::printf("Digital -> PingPong, %d samples: peak %.4f\n", kHostBlock, static_cast<double>(peak));
    }

    SECTION("Spectral with an FFT Size change 1024 -> 4096 in the call: the spectral fade runs") {
        Rig rig;
        rig.queue(Iterum::kModeId, modeNormalized(Iterum::DelayMode::Spectral));
        rig.queue(Iterum::kSpectralFFTSizeId, 1.0 / 3.0);  // 1024
        rig.settle();
        rig.queue(Iterum::kSpectralFFTSizeId, 1.0);  // 4096
        REQUIRE(rig.processNoise(kHostBlock) == Steinberg::kResultTrue);
        const float peak = rig.checkFiniteAndPeak(kHostBlock);
        std::printf("Spectral 1024 -> 4096, %d samples: peak %.4f\n", kHostBlock, static_cast<double>(peak));
    }

    SECTION("Reverse: every block passes through its dry store") {
        Rig rig;
        rig.queue(Iterum::kModeId, modeNormalized(Iterum::DelayMode::Reverse));
        rig.settle();
        REQUIRE(rig.processNoise(kHostBlock) == Steinberg::kResultTrue);
        const float peak = rig.checkFiniteAndPeak(kHostBlock);
        std::printf("Reverse, %d samples: peak %.4f\n", kHostBlock, static_cast<double>(peak));
        CHECK(peak > 1.0e-3f);
    }
}

TEST_CASE("Iterum_SlicerQueuesHoldEveryRegisteredParameter", "[iterum][block-rate][host-contract]") {
    Steinberg::Vst::HostApplication host;
    auto controller = Steinberg::owned(new Iterum::Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    const auto registered = static_cast<std::size_t>(controller->getParameterCount());
    std::printf("registered parameters %zu, slicer queue capacity %zu\n", registered, Iterum::Processor::kMaxQueues);
    CHECK(registered > 0u);
    CHECK(registered <= Iterum::Processor::kMaxQueues);
    controller->terminate();
}

}} // namespace KRATE_UNITY_ID
