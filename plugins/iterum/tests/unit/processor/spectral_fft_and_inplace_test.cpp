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
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <catch2/catch_test_macros.hpp>

#include <allocation_detector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <numbers>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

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

// ==============================================================================
// Activation after an inactive mode change (block-rate audit BR-132, T6.9): setActive(true) re-syncs the mode and the
// Spectral engine selection with what is loaded, as setupProcessing does, so an activation never starts or resumes a
// mode or FFT-size crossfade. A re-activated instance renders what a fresh instance with the same state renders (B4).
// ==============================================================================

namespace {

constexpr double kActivationRate = 44100.0;
constexpr Steinberg::int32 kActivationBlock = 512;
constexpr size_t kActivationRender = 4410;  // 100 ms at 44.1 kHz

using StateBytes = std::vector<char>;

/// The real Processor at 44.1 kHz, blocks of up to 512 samples, each host call made by the test in its own order.
class ActivationHost {
public:
    ActivationHost() : proc_(Steinberg::owned(new Iterum::Processor())) {
        REQUIRE(proc_->initialize(nullptr) == Steinberg::kResultOk);
        REQUIRE(data_.prepare(*proc_, kActivationBlock, Steinberg::Vst::kSample32));
        data_.processContext = &context_;
        data_.inputParameterChanges = &input_;
        context_.sampleRate = kActivationRate;
        context_.tempo = 120.0;
        context_.state = Steinberg::Vst::ProcessContext::kTempoValid | Steinberg::Vst::ProcessContext::kPlaying;
    }

    ~ActivationHost() {
        data_.unprepare();
        if (active_) {
            proc_->setActive(static_cast<Steinberg::TBool>(false));
        }
        proc_->terminate();
    }

    ActivationHost(const ActivationHost&) = delete;
    ActivationHost& operator=(const ActivationHost&) = delete;

    void setup() {
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = kActivationBlock,
                                           .sampleRate = kActivationRate};
        REQUIRE(proc_->setupProcessing(setup) == Steinberg::kResultOk);
    }

    void activate(bool on) {
        REQUIRE(proc_->setActive(static_cast<Steinberg::TBool>(on)) == Steinberg::kResultOk);
        active_ = on;
    }

    void load(const StateBytes& bytes) {
        StateBytes copy(bytes);
        Steinberg::MemoryStream stream(copy.data(), static_cast<Steinberg::TSize>(copy.size()));
        REQUIRE(proc_->setState(&stream) == Steinberg::kResultOk);
    }

    [[nodiscard]] StateBytes save() {
        Steinberg::MemoryStream stream;
        REQUIRE(proc_->getState(&stream) == Steinberg::kResultOk);
        return {stream.getData(), stream.getData() + stream.getSize()};
    }

    void queue(ParamID id, ParamValue value) {
        Steinberg::int32 index = 0;
        if (auto* q = input_.addParameterData(id, index)) {
            Steinberg::int32 pointIndex = 0;
            q->addPoint(0, value, pointIndex);
        }
    }

    /// Renders @p in (left; the right input is 0.8 x it) in blocks of up to 512 samples, appending both outputs.
    void render(const std::vector<float>& in, std::vector<float>& outL, std::vector<float>& outR) {
        for (size_t pos = 0; pos < in.size(); pos += static_cast<size_t>(kActivationBlock)) {
            const auto n = static_cast<Steinberg::int32>(std::min<size_t>(kActivationBlock, in.size() - pos));
            data_.numSamples = n;
            for (Steinberg::int32 i = 0; i < n; ++i) {
                data_.inputs[0].channelBuffers32[0][i] = in[pos + static_cast<size_t>(i)];
                data_.inputs[0].channelBuffers32[1][i] = 0.8f * in[pos + static_cast<size_t>(i)];
            }
            REQUIRE(proc_->process(data_) == Steinberg::kResultOk);
            input_.clearQueue();
            outL.insert(outL.end(), data_.outputs[0].channelBuffers32[0], data_.outputs[0].channelBuffers32[0] + n);
            outR.insert(outR.end(), data_.outputs[0].channelBuffers32[1], data_.outputs[0].channelBuffers32[1] + n);
        }
    }

private:
    Steinberg::IPtr<Iterum::Processor> proc_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ProcessContext context_{};
    Steinberg::Vst::ParameterChanges input_{64};
    bool active_ = false;
};

/// Seeded pink-ish noise (white noise through Paul Kellet's three-pole economy filter), RMS about 0.1.
[[nodiscard]] std::vector<float> pinkishNoise(size_t length, std::uint32_t seed) {
    std::vector<float> out(length);
    std::uint32_t state = seed;
    float b0 = 0.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    for (float& sample : out) {
        state = state * 1664525u + 1013904223u;
        const float white = static_cast<float>(state >> 8) / 8388608.0f - 1.0f;
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        sample = 0.08f * (b0 + b1 + b2 + white * 0.1848f);
    }
    return out;
}

/// The state a processor saves after the host sends it @p values (four blocks of silence after the points).
[[nodiscard]] StateBytes stateWith(const std::vector<std::pair<ParamID, ParamValue>>& values) {
    ActivationHost host;
    host.setup();
    host.activate(true);
    for (const auto& [id, value] : values) {
        host.queue(id, value);
    }
    std::vector<float> l;
    std::vector<float> r;
    host.render(std::vector<float>(4 * static_cast<size_t>(kActivationBlock), 0.0f), l, r);
    return host.save();
}

/// Requires the re-activated render (@p aL, @p aR) to match the fresh one (@p fL, @p fR): max |A - F| <= 1e-4 x
/// peak(F) over the 100 ms.
void requireMatchesFresh(const std::vector<float>& aL, const std::vector<float>& aR, const std::vector<float>& fL,
                         const std::vector<float>& fR) {
    REQUIRE(aL.size() == kActivationRender);
    REQUIRE(fL.size() == kActivationRender);
    float peak = 0.0f;
    float worst = 0.0f;
    size_t worstAt = 0;
    for (size_t i = 0; i < kActivationRender; ++i) {
        peak = std::max({peak, std::abs(fL[i]), std::abs(fR[i])});
        const float diff = std::max(std::abs(aL[i] - fL[i]), std::abs(aR[i] - fR[i]));
        if (diff > worst) {
            worst = diff;
            worstAt = i;
        }
    }
    INFO("fresh peak " << peak << ", largest |A - F| " << worst << " at sample " << worstAt << " ("
                       << (peak > 0.0f ? worst / peak : 0.0f) << " x peak)");
    REQUIRE(peak > 1e-3f);
    CHECK(worst <= 1e-4f * peak);
}

}  // namespace

TEST_CASE("Activation after an inactive mode change starts no crossfade (BR-132)",
          "[iterum][processor][crossfade][BR-132]") {
    const std::vector<float> input = pinkishNoise(kActivationRender, 0x1234567u);
    const std::vector<float> before = pinkishNoise(static_cast<size_t>(0.2 * kActivationRate), 0x89abcdeu);

    // F: initialize, setState, setupProcessing, setActive(true), render
    const auto fresh = [&input](const StateBytes& state, std::vector<float>& outL, std::vector<float>& outR) {
        ActivationHost f;
        f.load(state);
        f.setup();
        f.activate(true);
        f.render(input, outL, outR);
    };

    std::vector<float> aL;
    std::vector<float> aR;
    std::vector<float> fL;
    std::vector<float> fR;

    SECTION("setupProcessing -> setState -> setActive") {
        const StateBytes tape = stateWith({{Iterum::kModeId, modeNorm(Iterum::DelayMode::Tape)}});
        {
            ActivationHost a;
            a.setup();
            a.load(tape);
            a.activate(true);
            a.render(input, aL, aR);
        }
        fresh(tape, fL, fR);
        requireMatchesFresh(aL, aR, fL, fR);
    }

    SECTION("deactivate -> setState -> activate") {
        const StateBytes tape = stateWith({{Iterum::kModeId, modeNorm(Iterum::DelayMode::Tape)}});
        {
            ActivationHost a;
            a.setup();
            a.activate(true);
            std::vector<float> l;
            std::vector<float> r;
            a.render(before, l, r);  // 200 ms in the default mode (Digital)
            a.activate(false);
            a.load(tape);
            a.activate(true);
            a.render(input, aL, aR);
        }
        fresh(tape, fL, fR);
        requireMatchesFresh(aL, aR, fL, fR);
    }

    SECTION("fade cut by deactivation") {
        // PingPong, not Tape: Tape's engine keeps the values its setters wrote across reset(), so a re-activated Tape
        // that has played differs from a fresh one in its first 20 ms whatever the crossfade does (reported apart)
        const StateBytes pingPong = stateWith({{Iterum::kModeId, modeNorm(Iterum::DelayMode::PingPong)}});
        {
            ActivationHost a;
            a.setup();
            a.activate(true);
            a.queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::PingPong));
            std::vector<float> l;
            std::vector<float> r;
            a.render(std::vector<float>(before.begin(), before.begin() + 882), l, r);  // 20 ms of the 50 ms fade
            a.activate(false);
            a.activate(true);
            a.render(input, aL, aR);
        }
        fresh(pingPong, fL, fR);
        requireMatchesFresh(aL, aR, fL, fR);
    }

    SECTION("fade cut by deactivation, Tape") {
        // TapeDelay::reset() returns the values its setters wrote to construction values, so a re-activated Tape
        // glides to its parameters as a fresh one does (block-rate T6.21, RULE-1210)
        const StateBytes tape = stateWith({{Iterum::kModeId, modeNorm(Iterum::DelayMode::Tape)}});
        {
            ActivationHost a;
            a.setup();
            a.activate(true);
            a.queue(Iterum::kModeId, modeNorm(Iterum::DelayMode::Tape));
            std::vector<float> l;
            std::vector<float> r;
            a.render(std::vector<float>(before.begin(), before.begin() + 882), l, r);  // 20 ms of the 50 ms fade
            a.activate(false);
            a.activate(true);
            a.render(input, aL, aR);
        }
        fresh(tape, fL, fR);
        requireMatchesFresh(aL, aR, fL, fR);
    }

    SECTION("spectral engine") {
        const StateBytes spectral1024 = stateWith(
            {{Iterum::kModeId, modeNorm(Iterum::DelayMode::Spectral)}, {Iterum::kSpectralFFTSizeId, 1.0 / 3.0}});
        const StateBytes spectral4096 = stateWith(
            {{Iterum::kModeId, modeNorm(Iterum::DelayMode::Spectral)}, {Iterum::kSpectralFFTSizeId, 1.0}});
        {
            ActivationHost a;
            a.load(spectral1024);
            a.setup();
            a.activate(true);
            std::vector<float> l;
            std::vector<float> r;
            a.render(before, l, r);
            a.activate(false);
            a.load(spectral4096);
            a.activate(true);
            a.render(input, aL, aR);
        }
        fresh(spectral4096, fL, fR);
        requireMatchesFresh(aL, aR, fL, fR);
    }
}

}} // namespace KRATE_UNITY_ID
