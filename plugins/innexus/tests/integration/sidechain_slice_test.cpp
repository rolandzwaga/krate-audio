// ==============================================================================
// Innexus: the live sidechain path per slice (block-rate audit T3.33, landing 3b)
// ==============================================================================
// BR-050 / BR-051: a live analysis frame is loaded where the pipeline emits it, once per analysis hop, whatever the
// host block. BR-058: a block longer than the sidechain arrays (8192) is cut by the slicer's cap, never read past them.
// BR-054: the analysis feedback runs through a ring one reference cell long (ControlClock::referenceTime(512, fs)),
// never through the previous host block.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <utility>
#include <vector>

namespace {

using Steinberg::int32;

/// The probe's sc-feedback tone: 6 partials of 196 Hz at 1/k, amplitude 0.2, 5 ms fades, sounding in [t0, t1).
float sidechainTone(int channel, double t, double t0, double t1) {
    if (t < t0 || t >= t1) return 0.0f;
    const double fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
    double v = 0.0;
    for (int k = 1; k <= 6; ++k)
        v += std::sin(2.0 * std::numbers::pi * 196.0 * k * t + 0.3 * k * channel) / k;
    return static_cast<float>(0.2 * fade * v);
}

struct SidechainRender {
    std::vector<float> left;
    std::vector<float> right;
};

struct RenderSpec {
    double sampleRate = 44100.0;
    int32 maxBlock = 512;
    std::function<int32(int32 rendered)> nextBlock;  // the length of the next call
    int32 totalSamples = 44100;
    double feedbackAmount = 0.0;
    double toneStart = 0.0;
    double toneEnd = 1e9;
    /// Called after every process() call, with the samples rendered so far.
    std::function<void(Innexus::Processor&, int32 rendered, const SidechainRender&)> afterCall;
};

/// Drives a real Innexus::Processor in Sidechain mode with a stereo sidechain bus; one note (55) held from sample 0.
SidechainRender renderSidechain(const RenderSpec& spec) {
    Innexus::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.maxSamplesPerBlock = spec.maxBlock;
    setup.sampleRate = spec.sampleRate;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(true) == Steinberg::kResultOk);

    SidechainRender out;
    out.left.assign(static_cast<std::size_t>(spec.totalSamples), 0.0f);
    out.right.assign(static_cast<std::size_t>(spec.totalSamples), 0.0f);
    std::vector<float> scL(static_cast<std::size_t>(spec.maxBlock), 0.0f);
    std::vector<float> scR(static_cast<std::size_t>(spec.maxBlock), 0.0f);

    Krate::Test::EventList events;
    Krate::Test::ParameterChanges params;
    events.addNoteOn(55, 0.8f, 0);
    params.addChange(Innexus::kInputSourceId, 1.0);
    params.addChange(Innexus::kAnalysisFeedbackId, spec.feedbackAmount);

    int32 rendered = 0;
    bool first = true;
    while (rendered < spec.totalSamples) {
        const int32 n = std::min(spec.nextBlock(rendered), spec.totalSamples - rendered);
        REQUIRE(n > 0);
        REQUIRE(n <= spec.maxBlock);
        for (int32 s = 0; s < n; ++s) {
            const double t = static_cast<double>(rendered + s) / spec.sampleRate;
            scL[static_cast<std::size_t>(s)] = sidechainTone(0, t, spec.toneStart, spec.toneEnd);
            scR[static_cast<std::size_t>(s)] = sidechainTone(1, t, spec.toneStart, spec.toneEnd);
        }
        float* outChannels[2] = {out.left.data() + rendered, out.right.data() + rendered};
        float* scChannels[2] = {scL.data(), scR.data()};
        Steinberg::Vst::AudioBusBuffers outBus{};
        outBus.numChannels = 2;
        outBus.channelBuffers32 = outChannels;
        Steinberg::Vst::AudioBusBuffers inBus{};
        inBus.numChannels = 2;
        inBus.channelBuffers32 = scChannels;

        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = n;
        data.numInputs = 1;
        data.inputs = &inBus;
        data.numOutputs = 1;
        data.outputs = &outBus;
        data.inputEvents = first ? &events : nullptr;
        data.inputParameterChanges = first ? &params : nullptr;
        REQUIRE(proc.process(data) == Steinberg::kResultOk);
        first = false;
        rendered += n;
        if (spec.afterCall) spec.afterCall(proc, rendered, out);
    }

    proc.setActive(false);
    proc.terminate();
    return out;
}

constexpr int32 kShortFft = 1024;  // kShortWindowConfig: the live pipeline's first frame after 1024 samples
constexpr int32 kShortHop = 512;   // then one frame every 512

}  // namespace

// BR-050, BR-051: the residual synthesizer loads once per emitted analysis frame, never once per process() call.
TEST_CASE("Innexus_SidechainResidualLoadsAtHopRate", "[innexus][block-rate][sidechain]") {
    constexpr int32 kTotal = 44100;  // 1 s
    constexpr int32 kWindowStart = 2048;

    // The frames the pipeline emits at samples 1024 + k x 512 and the render loads at that sample, in the window.
    int32 expected = 0;
    for (int32 e = kShortFft; e < kTotal; e += kShortHop) {
        if (e >= kWindowStart) ++expected;
    }

    std::vector<std::size_t> counts;
    for (const int32 block : {64, 512, 4096}) {
        std::size_t loads = 0;
        RenderSpec spec;
        spec.maxBlock = block;
        spec.totalSamples = kTotal;
        // The first 2048 samples in calls that end on sample 2048, so the counters are reset there at every block.
        spec.nextBlock = [block](int32 rendered) {
            return rendered < kWindowStart ? std::min(block, kWindowStart - rendered) : block;
        };
        spec.afterCall = [&loads](Innexus::Processor& proc, int32 rendered, const SidechainRender&) {
            if (rendered == kWindowStart) proc.testResetResidualLoadFrameCounts();
            loads = proc.testResidualLoadFrameCount(0);
        };
        const SidechainRender r = renderSidechain(spec);

        float peak = 0.0f;
        for (std::size_t i = 0; i < r.left.size(); ++i) peak = std::max(peak, std::abs(r.left[i]));
        INFO("block " << block << ": peak " << peak << ", residual loads in the window " << loads
                      << ", frames emitted in the window " << expected);
        REQUIRE(peak > 1e-3f);  // the tone is analysed and the note sounds
        CHECK(std::abs(static_cast<long long>(loads) - static_cast<long long>(expected)) <= 1);
        counts.push_back(loads);
    }
    INFO("residual loads at blocks 64, 512, 4096: " << counts[0] << ", " << counts[1] << ", " << counts[2]);
    REQUIRE(counts[0] == counts[1]);
    REQUIRE(counts[1] == counts[2]);
}

// BR-058: a 16384-sample call is cut at the 8192-sample cap; it renders what 32 calls of 512 render.
TEST_CASE("Innexus_SidechainBlockAbove8192", "[innexus][block-rate][sidechain]") {
    const auto renderWith = [](int32 block) {
        RenderSpec spec;
        spec.maxBlock = block;
        spec.totalSamples = 16384;
        spec.feedbackAmount = 0.5;
        spec.nextBlock = [block](int32) { return block; };
        return renderSidechain(spec);
    };
    const SidechainRender big = renderWith(16384);
    const SidechainRender ref = renderWith(512);

    float peak = 0.0f;
    float maxDiff = 0.0f;
    std::size_t nonFinite = 0;
    for (std::size_t i = 0; i < ref.left.size(); ++i) {
        for (const auto& [a, b] : {std::pair{big.left[i], ref.left[i]}, std::pair{big.right[i], ref.right[i]}}) {
            if (!Krate::DSP::detail::isFinite(a)) {
                ++nonFinite;
                continue;
            }
            peak = std::max(peak, std::abs(b));
            maxDiff = std::max(maxDiff, std::abs(a - b));
        }
    }
    INFO("non-finite samples " << nonFinite << ", peak " << peak << ", max |16384 - 512| " << maxDiff);
    REQUIRE(nonFinite == 0);
    REQUIRE(peak > 1e-3f);
    REQUIRE(maxDiff <= 1e-4f * peak);
}

// BR-054: the output reaches the analysis input through a ring one reference cell long, at every host block.
TEST_CASE("Innexus_FeedbackRingDelayIsOneCell", "[innexus][sidechain]") {
    for (const double sr : {44100.0, 48000.0}) {
        const std::size_t cell = Krate::DSP::ControlClock::referenceTime(512, sr);
        std::vector<int32> onsets;
        for (const int32 block : {64, 512, 2048}) {
            std::size_t delay = 0;
            std::size_t mismatches = 0;
            std::size_t compared = 0;
            RenderSpec spec;
            spec.sampleRate = sr;
            spec.maxBlock = block;
            spec.totalSamples = static_cast<int32>(0.5 * sr);
            spec.feedbackAmount = 0.5;  // the output goes back into the analysis input; the tone still reaches it
            spec.toneStart = 0.05;       // a burst at a known sample
            spec.toneEnd = 0.25;
            spec.nextBlock = [block](int32) { return block; };
            spec.afterCall = [&](Innexus::Processor& proc, int32 rendered, const SidechainRender& r) {
                delay = proc.testFeedbackDelaySamples();
                // The ring holds the mono output: read(d) is the sample written d samples before the last one.
                for (std::size_t d = 0; d <= delay; ++d) {
                    const auto idx = static_cast<std::ptrdiff_t>(rendered) - 1 - static_cast<std::ptrdiff_t>(d);
                    const float expectedMono =
                        idx >= 0 ? (r.left[static_cast<std::size_t>(idx)] + r.right[static_cast<std::size_t>(idx)]) * 0.5f
                                 : 0.0f;
                    ++compared;
                    if (std::abs(proc.testFeedbackRingRead(d) - expectedMono) > 1e-6f) ++mismatches;
                }
            };
            const SidechainRender r = renderSidechain(spec);

            int32 onset = -1;
            for (std::size_t i = 0; i < r.left.size(); ++i) {
                if ((r.left[i] + r.right[i]) * 0.5f != 0.0f) {
                    onset = static_cast<int32>(i);
                    break;
                }
            }
            INFO("rate " << sr << ", block " << block << ": ring delay " << delay << " (cell " << cell
                         << "), ring reads off the output history " << mismatches << " of " << compared
                         << ", output onset " << onset << ", first echo in the analysis input "
                         << (onset + static_cast<int32>(delay)));
            REQUIRE(onset > 0);
            REQUIRE(delay == cell);
            REQUIRE(mismatches == 0);
            onsets.push_back(onset);
        }
        INFO("rate " << sr << ": output onsets at blocks 64, 512, 2048: " << onsets[0] << ", " << onsets[1] << ", "
                     << onsets[2]);
        REQUIRE(onsets[0] == onsets[1]);
        REQUIRE(onsets[1] == onsets[2]);
    }
}
