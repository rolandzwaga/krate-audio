// ==============================================================================
// Processor: Spectral FFT Size takes effect while running; a mode switch is the same with in-place buffers
// ==============================================================================
// FFT Size: the processor passed the value to SpectralDelay::setFFTSize, which only stores it for the next prepare();
// prepare ran in setupProcessing alone, so a new FFT Size did nothing until the host re-prepared the plugin (2026-11).
// In place: during the 50 ms mode crossfade the processor ran the new mode into the output buffers and then the old
// mode from the input buffers; a host processing in place (input == output) gave the old mode the new mode's output as
// its input (2026-11).
//
// Every case heap-allocates the processor: it holds every mode's DSP, and a stack instance risks a stack overflow.

#include "processor/processor.h"
#include "delay_mode.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <catch2/catch_test_macros.hpp>

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <numbers>
#include <vector>

using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr Steinberg::int32 kBlock = 64;

/// A processor brought up as a host does (48 kHz, 64-sample blocks), optionally processing in place.
class Rig {
public:
    explicit Rig(bool inPlace) : proc_(Steinberg::owned(new Iterum::Processor())) {
        REQUIRE(proc_->initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = kBlock,
                                           .sampleRate = kSampleRate};
        REQUIRE(proc_->setupProcessing(setup) == Steinberg::kResultOk);
        REQUIRE(proc_->setActive(true) == Steinberg::kResultOk);
        REQUIRE(data_.prepare(*proc_, kBlock, Steinberg::Vst::kSample32));
        data_.numSamples = kBlock;
        data_.processContext = &context_;
        data_.inputParameterChanges = &input_;
        context_.sampleRate = kSampleRate;
        context_.tempo = 120.0;
        context_.state = Steinberg::Vst::ProcessContext::kTempoValid | Steinberg::Vst::ProcessContext::kPlaying;
        if (inPlace) {
            for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
                ownOutputs_[ch] = data_.outputs[0].channelBuffers32[ch];
                data_.outputs[0].channelBuffers32[ch] = data_.inputs[0].channelBuffers32[ch];
            }
        }
    }

    ~Rig() {
        if (ownOutputs_[0] != nullptr) {
            for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
                data_.outputs[0].channelBuffers32[ch] = ownOutputs_[ch];
            }
        }
        data_.unprepare();
        proc_->setActive(static_cast<Steinberg::TBool>(false));
        proc_->terminate();
    }

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;

    void queue(ParamID id, ParamValue value) {
        Steinberg::int32 index = 0;
        if (auto* q = input_.addParameterData(id, index)) {
            Steinberg::int32 pointIndex = 0;
            q->addPoint(0, value, pointIndex);
        }
    }

    /// One block whose input sample n (n counted from the first block) is @p signal(n); appends the left output.
    void block(const std::function<float(size_t)>& signal, std::vector<float>& outL) {
        for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
            float* in = data_.inputs[0].channelBuffers32[ch];
            for (Steinberg::int32 i = 0; i < kBlock; ++i) {
                in[i] = signal(position_ + static_cast<size_t>(i)) * (ch == 0 ? 1.0f : 0.8f);
            }
        }
        REQUIRE(proc_->process(data_) == Steinberg::kResultOk);
        input_.clearQueue();
        const float* out = data_.outputs[0].channelBuffers32[0];
        outL.insert(outL.end(), out, out + kBlock);
        position_ += kBlock;
    }

private:
    Steinberg::IPtr<Iterum::Processor> proc_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ProcessContext context_{};
    Steinberg::Vst::ParameterChanges input_{64};
    float* ownOutputs_[2] = {nullptr, nullptr};
    size_t position_ = 0;
};

[[nodiscard]] ParamValue modeNorm(Iterum::DelayMode mode) {
    return static_cast<double>(static_cast<int>(mode)) / (static_cast<int>(Iterum::DelayMode::NumModes) - 1);
}

/// The sample, counted from the impulse, where Spectral's wet output first exceeds 1e-3, at FFT Size @p sizeNorm
/// (0 = 512 ... 1 = 4096) set while running: Base Delay 0, Spread 0, Feedback 0, Mix 100 %.
[[nodiscard]] size_t spectralOnset(ParamValue sizeNorm) {
    Rig rig(false);
    std::vector<float> out;
    const auto silence = [](size_t) { return 0.0f; };
    rig.queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::Spectral));
    rig.queue(Iterum::kSpectralTimeModeId, 0.0);
    rig.queue(Iterum::kSpectralBaseDelayId, 0.0);
    rig.queue(Iterum::kSpectralSpreadId, 0.0);
    rig.queue(Iterum::kSpectralFeedbackId, 0.0);
    rig.queue(Iterum::kSpectralMixId, 1.0);
    rig.block(silence, out);
    rig.queue(Iterum::kSpectralFFTSizeId, sizeNorm);
    for (int b = 0; b < 300; ++b) {  // 400 ms: the mode and FFT-size crossfades are long over
        rig.block(silence, out);
    }
    const size_t impulseAt = out.size();
    for (int b = 0; b < 300; ++b) {
        rig.block([impulseAt](size_t n) { return n == impulseAt ? 1.0f : 0.0f; }, out);
    }
    for (size_t i = impulseAt; i < out.size(); ++i) {
        if (std::abs(out[i]) > 1e-3f) {
            return i - impulseAt;
        }
    }
    return SIZE_MAX;
}

}  // namespace

TEST_CASE("Spectral FFT Size changes the analysis while the plugin runs", "[iterum][spectral][processor]") {
    const size_t small = spectralOnset(0.0);  // 512
    const size_t large = spectralOnset(1.0);  // 4096
    INFO("onset at 512: " << small << " samples, at 4096: " << large << " samples");
    REQUIRE(small != SIZE_MAX);
    REQUIRE(large != SIZE_MAX);
    // The STFT latency grows with the frame: 3584 samples more at 4096 than at 512 (half that with 50 % overlap)
    CHECK(large > small + 1500);
}

TEST_CASE("A mode switch sounds the same when the host processes in place", "[iterum][processor][crossfade]") {
    const auto render = [](bool inPlace) {
        Rig rig(inPlace);
        std::vector<float> out;
        const auto sine = [](size_t n) { return 0.4f * std::sin(0.031f * static_cast<float>(n)); };
        rig.queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::Digital));
        for (int b = 0; b < 100; ++b) {
            rig.block(sine, out);
        }
        rig.queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::PingPong));  // 50 ms = 37.5 blocks of crossfade
        for (int b = 0; b < 100; ++b) {
            rig.block(sine, out);
        }
        return out;
    };
    const std::vector<float> separate = render(false);
    const std::vector<float> inPlace = render(true);
    REQUIRE(separate.size() == inPlace.size());
    float worst = 0.0f;
    for (size_t i = 0; i < separate.size(); ++i) {
        worst = std::max(worst, std::abs(separate[i] - inPlace[i]));
    }
    INFO("largest in-place difference " << worst);
    CHECK(worst < 1e-6f);
}

// ==============================================================================
// Spectral at every rate (block-rate audit BR-165, T5.3): the four engines' configured sizes are the 44.1 kHz frame,
// SpectralDelay scales each one's active size with the rate and keeps the first echo's lateness in ms, and each engine
// reserves storage for its own configured size only.
// ==============================================================================

namespace {

/// The configured size of each Spectral engine, the FFT Size parameter's list (Processor::kSpectralFftSizes)
constexpr std::array<size_t, 4> kEngineFftSizes{512, 1024, 2048, 4096};
constexpr Steinberg::int32 kRateBlock = 512;

/// The real Processor at @p sampleRate, 512-sample blocks, Spectral mode at Delay 250 ms, Spread 0, Feedback 0, Mix
/// 100 %. The FFT Size (index @p sizeIndex) is set in the second block, while processing. Returns the first echo's
/// onset in ms after the start of a 20 ms Hann-windowed 1 kHz burst at 0.1 s (the first sample above -20 dB of the
/// echo's peak); @p allocations receives the allocations inside every process() call after the first.
[[nodiscard]] double spectralEchoOnsetMs(double sampleRate, size_t sizeIndex, size_t& allocations) {
    Steinberg::IPtr<Iterum::Processor> proc(Steinberg::owned(new Iterum::Processor()));
    REQUIRE(proc->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                       .symbolicSampleSize = Steinberg::Vst::kSample32,
                                       .maxSamplesPerBlock = kRateBlock,
                                       .sampleRate = sampleRate};
    REQUIRE(proc->setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc->setActive(true) == Steinberg::kResultOk);
    Steinberg::Vst::HostProcessData data;
    REQUIRE(data.prepare(*proc, kRateBlock, Steinberg::Vst::kSample32));
    Steinberg::Vst::ProcessContext context{};
    Steinberg::Vst::ParameterChanges input{64};
    data.numSamples = kRateBlock;
    data.processContext = &context;
    data.inputParameterChanges = &input;
    context.sampleRate = sampleRate;
    context.tempo = 120.0;
    context.state = Steinberg::Vst::ProcessContext::kTempoValid | Steinberg::Vst::ProcessContext::kPlaying;
    const auto queue = [&input](ParamID id, ParamValue value) {
        Steinberg::int32 index = 0;
        if (auto* q = input.addParameterData(id, index)) {
            Steinberg::int32 pointIndex = 0;
            q->addPoint(0, value, pointIndex);
        }
    };

    const auto total = static_cast<size_t>(std::llround(1.2 * sampleRate));
    const auto burstAt = static_cast<size_t>(std::llround(0.1 * sampleRate));
    const auto burstLength = static_cast<size_t>(std::llround(0.02 * sampleRate));
    std::vector<float> in(total, 0.0f);
    for (size_t i = 0; i < burstLength; ++i) {
        const double phase = static_cast<double>(i) / static_cast<double>(burstLength);
        const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * phase);
        in[burstAt + i] = static_cast<float>(
            0.5 * window * std::sin(2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / sampleRate));
    }
    std::vector<float> out(total, 0.0f);

    allocations = 0;
    bool processedOk = true;
    for (size_t pos = 0, block = 0; pos < total; pos += kRateBlock, ++block) {
        const auto n = static_cast<Steinberg::int32>(std::min<size_t>(kRateBlock, total - pos));
        data.numSamples = n;
        for (Steinberg::int32 ch = 0; ch < 2; ++ch) {
            std::copy_n(in.begin() + static_cast<std::ptrdiff_t>(pos), n, data.inputs[0].channelBuffers32[ch]);
        }
        if (block == 0) {
            queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::Spectral));
            queue(Iterum::kSpectralTimeModeId, 0.0);
            queue(Iterum::kSpectralBaseDelayId, 250.0 / 2000.0);
            queue(Iterum::kSpectralSpreadId, 0.0);
            queue(Iterum::kSpectralFeedbackId, 0.0);
            queue(Iterum::kSpectralMixId, 1.0);
            processedOk = processedOk && proc->process(data) == Steinberg::kResultOk;
        } else {
            if (block == 1) {
                queue(Iterum::kSpectralFFTSizeId, static_cast<double>(sizeIndex) / 3.0);
            }
            TestHelpers::AllocationScope scope;
            processedOk = processedOk && proc->process(data) == Steinberg::kResultOk;
            allocations += scope.getAllocationCount();
        }
        input.clearQueue();
        std::copy_n(data.outputs[0].channelBuffers32[0], n, out.begin() + static_cast<std::ptrdiff_t>(pos));
    }
    REQUIRE(processedOk);
    data.unprepare();
    proc->setActive(static_cast<Steinberg::TBool>(false));
    proc->terminate();

    float peak = 0.0f;
    for (size_t i = burstAt; i < total; ++i) {
        peak = std::max(peak, std::abs(out[i]));
    }
    REQUIRE(peak > 1e-3f);
    size_t onset = burstAt;
    while (std::abs(out[onset]) <= 0.1f * peak) {
        ++onset;
    }
    return 1000.0 * static_cast<double>(onset - burstAt) / sampleRate;
}

}  // namespace

TEST_CASE("Spectral mode keeps its 44.1 kHz timing at every rate", "[iterum][spectral][processor][rate]") {
    {
        TestHelpers::AllocationScope probe;  // non-vacuity: the detector counts in this binary
        TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0);
    }
    for (size_t s = 0; s < kEngineFftSizes.size(); ++s) {
        size_t allocations = 0;
        const double reference = spectralEchoOnsetMs(44100.0, s, allocations);
        REQUIRE(reference > 0.0);
        for (const double rate : {48000.0, 96000.0, 192000.0}) {
            const double onset = spectralEchoOnsetMs(rate, s, allocations);
            INFO("FFT Size " << kEngineFftSizes[s] << " at " << rate << " Hz: first echo at " << onset
                             << " ms, at 44.1 kHz " << reference << " ms");
            // T5.2's frame-grid bar: an echo's onset is a transient and lands on the frame grid, up to half a hop
            // (FFT / 2) of the 44.1 kHz frame and of this rate's active frame (rate / 48 kHz x the configured size at
            // 48, 96 and 192 kHz) from the nominal time
            CHECK(std::abs(onset - reference) <=
                  std::max(0.02 * reference, 1.0) +
                      0.5 * 1000.0 *
                          (0.5 * static_cast<double>(kEngineFftSizes[s]) / 44100.0 +
                           0.5 * static_cast<double>(kEngineFftSizes[s]) * (rate / 48000.0) / rate));
            if (rate == 192000.0) {
                INFO("allocations inside process() across the FFT Size switch: " << allocations);
                CHECK(allocations == 0);
            }
        }
    }
}

TEST_CASE("Each Spectral engine reserves only its own FFT size", "[iterum][spectral][processor][memory]") {
    Steinberg::IPtr<Iterum::Processor> proc(Steinberg::owned(new Iterum::Processor()));
    REQUIRE(proc->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                       .symbolicSampleSize = Steinberg::Vst::kSample32,
                                       .maxSamplesPerBlock = kRateBlock,
                                       .sampleRate = 192000.0};
    REQUIRE(proc->setupProcessing(setup) == Steinberg::kResultOk);
    for (size_t i = 0; i < kEngineFftSizes.size(); ++i) {
        const Krate::DSP::SpectralDelay& engine = proc->spectralEngineForTest(i);
        INFO("engine " << i << ": reserved " << engine.getMinReservedFFTSize() << " to "
                       << engine.getMaxReservedFFTSize() << ", active size " << engine.getFFTSize());
        CHECK(engine.getMinReservedFFTSize() == kEngineFftSizes[i]);
        CHECK(engine.getMaxReservedFFTSize() == kEngineFftSizes[i]);
        CHECK(engine.getFFTSize() == 4 * kEngineFftSizes[i]);
    }
    proc->terminate();
}
