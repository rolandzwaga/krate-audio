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
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/processors/harmonic_oscillator_bank.h>
#include <krate/dsp/primitives/streaming_resampler.h>

#include "dsp/analysis_decimator.h"
#include "test_helpers/block_rate_probe.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <numbers>
#include <sstream>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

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

// ==============================================================================
// T9.29 (RULE-1210-OPEN-INNEXUS-SIDECHAIN-FEEDBACK-HOP): where the sidechain feedback level and the sidechain release
// first diverge from 44.1 kHz, stage by stage.
// ==============================================================================
namespace {

namespace BRD = Krate::TestSupport::BlockRateProbeDetail;

/// A sidechain scenario of the block-rate hook file (block_rate_test.cpp: sc-low, sc-high, sc-feedback, sc-gap).
struct ScScenario {
    std::vector<std::pair<double, double>> input{{0.0, 2.2}};  // the probe tone's segments (s)
    double feedback0 = 0.0;          // kAnalysisFeedbackId from the start
    double feedback1 = -1.0;         // and from feedbackAt on (< 0: no step)
    double feedbackAt = 1.2001;
    double latencyMode = 0.0;        // kLatencyModeId
    double responsivenessAt = -1.0;  // kResponsivenessId 0.9 from then on (< 0: none)
    double noteOn = 0.05;
    double noteOff = 2.35;
    double length = 2.8;
    double harmonicLevel = -1.0;      // kHarmonicLevelId / kResidualLevelId (normalized) when >= 0
    double residualLevel = -1.0;
    bool captureFrames = false;       // keep the frame the voice was given after every call (StageRender::frames)
    std::vector<float> inputSamples;  // when set: this mono signal at the render rate on both channels, not the tone
};

struct StageRender {
    double sampleRate = 44100.0;
    std::size_t feedbackDelay = 0;
    std::vector<float> left, right, scMono, fbAmount;  // fbAmount: the feedback amount in force at each sample
    std::vector<double> callEnd;                       // s, after each call
    std::vector<double> frameGlobal, framePartialRms;  // the live frame after each call
    std::vector<double> frozen, morphedPartialRms;     // the confidence gate and the frame the bank was given
    std::vector<double> morphedHighRms;                // its partials above 1 kHz (relative frequency x 196 Hz)
    std::vector<Krate::DSP::HarmonicFrame> frames;     // captureFrames: that frame after every call
};

float scenarioInput(const ScScenario& sc, int channel, double t) {
    float v = 0.0f;
    for (const auto& [t0, t1] : sc.input) v += sidechainTone(channel, t, t0, t1);
    return v;
}

/// The scenario at one rate, 512-sample calls cut at every event so each event sits at offset 0 of its call.
StageRender renderStages(double sr, const ScScenario& sc) {
    constexpr int32 kBlock = 512;
    Innexus::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.maxSamplesPerBlock = kBlock;
    setup.sampleRate = sr;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(true) == Steinberg::kResultOk);

    const auto at = [sr](double t) { return t < 0.0 ? int32{-1} : static_cast<int32>(std::llround(t * sr)); };
    const int32 total = at(sc.length);
    const int32 onAt = at(sc.noteOn);
    const int32 offAt = at(sc.noteOff);
    const int32 fbAt = sc.feedback1 >= 0.0 ? at(sc.feedbackAt) : -1;
    const int32 respAt = at(sc.responsivenessAt);

    StageRender out;
    out.sampleRate = sr;
    out.feedbackDelay = proc.testFeedbackDelaySamples();
    out.left.assign(static_cast<std::size_t>(total), 0.0f);
    out.right.assign(static_cast<std::size_t>(total), 0.0f);
    out.scMono.assign(static_cast<std::size_t>(total), 0.0f);
    out.fbAmount.assign(static_cast<std::size_t>(total), static_cast<float>(sc.feedback0));
    std::vector<float> scL(static_cast<std::size_t>(kBlock), 0.0f);
    std::vector<float> scR(static_cast<std::size_t>(kBlock), 0.0f);

    int32 rendered = 0;
    float fb = static_cast<float>(sc.feedback0);
    while (rendered < total) {
        int32 end = std::min(rendered + kBlock, total);
        for (const int32 e : {onAt, offAt, fbAt, respAt})
            if (e > rendered && e < end) end = e;
        const int32 n = end - rendered;

        Krate::Test::EventList events;
        Krate::Test::ParameterChanges params;
        if (rendered == 0) {
            params.addChange(Innexus::kInputSourceId, 1.0);
            params.addChange(Innexus::kLatencyModeId, sc.latencyMode);
            params.addChange(Innexus::kAnalysisFeedbackId, sc.feedback0);
            if (sc.harmonicLevel >= 0.0) params.addChange(Innexus::kHarmonicLevelId, sc.harmonicLevel);
            if (sc.residualLevel >= 0.0) params.addChange(Innexus::kResidualLevelId, sc.residualLevel);
        }
        if (rendered == onAt) events.addNoteOn(55, 0.8f, 0);
        if (rendered == offAt) events.addNoteOff(55, 0);
        if (rendered == fbAt) {
            params.addChange(Innexus::kAnalysisFeedbackId, sc.feedback1);
            fb = static_cast<float>(sc.feedback1);
        }
        if (rendered == respAt) params.addChange(Innexus::kResponsivenessId, 0.9);

        for (int32 s = 0; s < n; ++s) {
            const double t = static_cast<double>(rendered + s) / sr;
            const auto at0 = static_cast<std::size_t>(rendered + s);
            const bool recorded = !sc.inputSamples.empty();
            const float rec = recorded && at0 < sc.inputSamples.size() ? sc.inputSamples[at0] : 0.0f;
            scL[static_cast<std::size_t>(s)] = recorded ? rec : scenarioInput(sc, 0, t);
            scR[static_cast<std::size_t>(s)] = recorded ? rec : scenarioInput(sc, 1, t);
            const auto i = static_cast<std::size_t>(rendered + s);
            out.scMono[i] = (scL[static_cast<std::size_t>(s)] + scR[static_cast<std::size_t>(s)]) * 0.5f;
            out.fbAmount[i] = fb;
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
        data.inputEvents = &events;
        data.inputParameterChanges = &params;
        REQUIRE(proc.process(data) == Steinberg::kResultOk);
        rendered = end;

        const Krate::DSP::HarmonicFrame& f = proc.currentLiveFrameForTest();
        double e = 0.0;
        for (int p = 0; p < f.numPartials; ++p) {
            const double a = f.partials[static_cast<std::size_t>(p)].amplitude;
            e += a * a;
        }
        out.callEnd.push_back(static_cast<double>(rendered) / sr);
        out.frameGlobal.push_back(f.globalAmplitude);
        out.framePartialRms.push_back(std::sqrt(0.5 * e));
        const Krate::DSP::HarmonicFrame& mf = proc.getMorphedFrame();
        double em = 0.0, eh = 0.0;
        for (int p = 0; p < mf.numPartials; ++p) {
            const auto& pp = mf.partials[static_cast<std::size_t>(p)];
            em += static_cast<double>(pp.amplitude) * pp.amplitude;
            if ((static_cast<double>(pp.harmonicIndex) + pp.inharmonicDeviation) * 196.0 > 1000.0)
                eh += static_cast<double>(pp.amplitude) * pp.amplitude;
        }
        out.morphedHighRms.push_back(std::sqrt(0.5 * eh));
        out.morphedPartialRms.push_back(std::sqrt(0.5 * em));
        out.frozen.push_back(proc.getAutoFreezeActive() ? 1.0 : 0.0);
        if (sc.captureFrames) out.frames.push_back(mf);
    }
    proc.setActive(false);
    proc.terminate();
    return out;
}

double toDb(double lin) { return 20.0 * std::log10(std::max(lin, 1e-12)); }

/// RMS of x over [t0, t1) s at rate fs.
double rmsOver(const std::vector<float>& x, double fs, double t0, double t1) {
    const auto i0 = static_cast<std::size_t>(t0 * fs);
    const auto i1 = std::min(x.size(), static_cast<std::size_t>(t1 * fs));
    double e = 0.0;
    for (std::size_t i = i0; i < i1; ++i) e += static_cast<double>(x[i]) * x[i];
    return i1 > i0 ? std::sqrt(e / static_cast<double>(i1 - i0)) : 0.0;
}

/// The mean of a per-call value over the calls that end in [t0, t1) (each weighted by its length).
double perCallMean(const StageRender& r, const std::vector<double>& v, double t0, double t1) {
    double acc = 0.0, w = 0.0, prev = 0.0;
    for (std::size_t k = 0; k < r.callEnd.size(); ++k) {
        if (r.callEnd[k] > t0 && r.callEnd[k] <= t1) {
            acc += v[k] * (r.callEnd[k] - prev);
            w += r.callEnd[k] - prev;
        }
        prev = r.callEnd[k];
    }
    return w > 0.0 ? acc / w : 0.0;
}

struct FeedbackStages {
    double outPeakDb = 0.0;
    double outRmsAllDb = 0.0;  // the output RMS over [0.3, 2.2) s, both feedback windows
    // per window: [0] fb 0.5 in [0.3, 1.2) s, [1] fb 0.8 in [1.3, 2.2) s
    std::array<double, 2> outRmsDb{}, ringRmsDb{}, tanhRmsDb{}, analysisInRmsDb{}, decimatedRmsDb{},
        decimatedSlopeDb{}, frameGlobalDb{}, framePartialDb{}, tanhAt44RmsDb{}, tanhAt44SlopeDb{};
    std::vector<float> analysisInput;  // the analysis input at 44.1 kHz (after the front end)
};

/// The feedback path rebuilt from the output: ring input = the mono output, ring read = the mono output one reference
/// cell earlier, after the tanh = tanh(read x onePassGain x fb x 2) x 0.5, analysis input = sidechain x (1 - fb) + that,
/// then the processor's own front end to 44.1 kHz (AnalysisDecimator, or StreamingResampler for the 48 kHz family).
FeedbackStages feedbackStages(const StageRender& r) {
    const double sr = r.sampleRate;
    const std::size_t n = r.left.size();
    const std::size_t d = r.feedbackDelay;
    const float onePassGain = std::exp(-0.2f * static_cast<float>(d) / static_cast<float>(sr));  // decay default 0.2
    std::vector<float> mono(n), ringRead(n), afterTanh(n), analysisIn(n);
    for (std::size_t i = 0; i < n; ++i) mono[i] = (r.left[i] + r.right[i]) * 0.5f;
    for (std::size_t i = 0; i < n; ++i) {
        ringRead[i] = i >= d ? mono[i - d] : 0.0f;
        const float fb = r.fbAmount[i];
        afterTanh[i] = fb > 0.0f ? std::tanh(ringRead[i] * onePassGain * fb * 2.0f) * 0.5f : 0.0f;
        analysisIn[i] = fb > 0.0f ? r.scMono[i] * (1.0f - fb) + afterTanh[i] : r.scMono[i];
    }

    const auto toAnalysisRate = [sr, n](const std::vector<float>& x) {
        constexpr std::size_t kChunk = 4096;
        const auto factor = std::min(Krate::DSP::rateScaledPow2(1, sr), Innexus::AnalysisDecimator::kMaxFactor);
        const bool resampled = sr / static_cast<double>(factor) != Krate::DSP::kVoicingReferenceRateHz;
        Innexus::AnalysisDecimator dec;
        Krate::DSP::StreamingResampler rs;
        if (resampled)
            rs.prepare(sr, Krate::DSP::kVoicingReferenceRateHz, kChunk);
        else
            dec.prepare(sr);
        std::vector<float> y;
        std::vector<float> buf(resampled ? rs.maxOutputSamples(kChunk) : kChunk);
        for (std::size_t i = 0; i < n; i += kChunk) {
            const std::size_t m = std::min(kChunk, n - i);
            const std::size_t w = resampled ? rs.process(x.data() + i, m, buf.data(), buf.size())
                                            : dec.process(x.data() + i, m, buf.data(), buf.size());
            y.insert(y.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(w));
        }
        return y;
    };
    const auto slopeOf = [](const std::vector<float>& x) {
        std::vector<float> y(x.size(), 0.0f);
        for (std::size_t i = 1; i < x.size(); ++i) y[i] = x[i] - x[i - 1];
        return y;
    };
    const std::vector<float> decimated = toAnalysisRate(analysisIn);
    const std::vector<float> slope = slopeOf(decimated);

    // Open loop, the same ring signal: the tanh and the mix at 44.1 kHz (after the front end) instead of at the host
    // rate. At 44.1 kHz both are the same signal.
    const std::vector<float> ring44 = toAnalysisRate(ringRead);
    const std::vector<float> sc44 = toAnalysisRate(r.scMono);
    std::vector<float> tanhAt44(std::min(ring44.size(), sc44.size()));
    for (std::size_t j = 0; j < tanhAt44.size(); ++j) {
        const auto i = std::min(n - 1, static_cast<std::size_t>(static_cast<double>(j) / 44100.0 * sr));
        const float fb = r.fbAmount[i];
        tanhAt44[j] = fb > 0.0f ? sc44[j] * (1.0f - fb) + std::tanh(ring44[j] * onePassGain * fb * 2.0f) * 0.5f
                                : sc44[j];
    }
    const std::vector<float> slope44 = slopeOf(tanhAt44);

    FeedbackStages s;
    s.analysisInput = decimated;
    s.outPeakDb = toDb(std::max(BRD::truePeak(r.left, 0, n), BRD::truePeak(r.right, 0, n)));
    s.outRmsAllDb = toDb(std::sqrt(0.5 * (std::pow(rmsOver(r.left, sr, 0.3, 2.2), 2.0) +
                                          std::pow(rmsOver(r.right, sr, 0.3, 2.2), 2.0))));
    constexpr std::array<std::pair<double, double>, 2> kWindows{{{0.3, 1.2}, {1.3, 2.2}}};
    for (std::size_t w = 0; w < 2; ++w) {
        const auto [t0, t1] = kWindows[w];
        s.outRmsDb[w] = toDb(std::sqrt(0.5 * (std::pow(rmsOver(r.left, sr, t0, t1), 2.0) +
                                              std::pow(rmsOver(r.right, sr, t0, t1), 2.0))));
        s.ringRmsDb[w] = toDb(rmsOver(ringRead, sr, t0, t1));
        s.tanhRmsDb[w] = toDb(rmsOver(afterTanh, sr, t0, t1));
        s.analysisInRmsDb[w] = toDb(rmsOver(analysisIn, sr, t0, t1));
        const double decRms = rmsOver(decimated, Krate::DSP::kVoicingReferenceRateHz, t0, t1);
        s.decimatedRmsDb[w] = toDb(decRms);
        s.decimatedSlopeDb[w] = toDb(rmsOver(slope, Krate::DSP::kVoicingReferenceRateHz, t0, t1)) - toDb(decRms);
        s.frameGlobalDb[w] = toDb(perCallMean(r, r.frameGlobal, t0, t1));
        s.framePartialDb[w] = toDb(perCallMean(r, r.framePartialRms, t0, t1));
        // the open-loop difference, tanh at 44.1 kHz minus tanh at the host rate (both after the front end)
        const double rms44 = rmsOver(tanhAt44, Krate::DSP::kVoicingReferenceRateHz, t0, t1);
        s.tanhAt44RmsDb[w] = toDb(rms44) - toDb(decRms);
        s.tanhAt44SlopeDb[w] =
            toDb(rmsOver(slope44, Krate::DSP::kVoicingReferenceRateHz, t0, t1)) - toDb(rms44) - s.decimatedSlopeDb[w];
    }
    return s;
}

/// Band levels (dB, mean power of Hann-windowed 8192-sample frames at the render rate) of x over [t0, t1) s in
/// 0-1, 1-2, 2-4, 4-8, 8-16, 16-22.05 kHz.
std::array<double, 6> bandLevels(const std::vector<float>& x, double fs, double t0, double t1) {
    constexpr std::size_t kN = 8192;
    constexpr std::array<double, 7> kEdges{0.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0, 22050.0};
    Krate::DSP::FFT fft;
    fft.prepare(kN);
    std::vector<float> frame(kN);
    std::vector<Krate::DSP::Complex> spec(kN / 2 + 1);
    std::array<double, 6> power{};
    double norm = 0.0;  // frames x N x sum(w^2): the band powers as mean powers, whatever the rate
    for (auto i = static_cast<std::size_t>(t0 * fs); i + kN <= std::min(x.size(), static_cast<std::size_t>(t1 * fs));
         i += kN / 2) {
        for (std::size_t k = 0; k < kN; ++k)
            frame[k] = x[i + k] * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * k / kN));
        fft.forward(frame.data(), spec.data());
        for (std::size_t k = 0; k < kN; ++k) norm += kN * std::pow(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * k / kN), 2.0);
        for (std::size_t k = 0; k <= kN / 2; ++k) {
            const double hz = static_cast<double>(k) * fs / kN;
            for (std::size_t b = 0; b < 6; ++b)
                if (hz >= kEdges[b] && hz < kEdges[b + 1])
                    power[b] += static_cast<double>(spec[k].real) * spec[k].real + static_cast<double>(spec[k].imag) * spec[k].imag;
        }
    }
    std::array<double, 6> db{};
    for (std::size_t b = 0; b < 6; ++b) db[b] = 10.0 * std::log10(std::max(power[b] / std::max(norm, 1.0), 1e-30));
    return db;
}

/// Innexus's banks keep each partial's level across a frequency change (InnexusVoice::prepare).
constexpr bool kInnexusContinuousUpdates = Innexus::InnexusVoice::kContinuousFrequencyUpdates;

/// The oscillator bank alone: the frames a 44.1 kHz render gave its voice, each loaded where its call began, into a
/// HarmonicOscillatorBank prepared as Innexus prepares it at sr (pitch 196 Hz); its left output over [0, seconds).
/// offset44 (samples at 44.1 kHz) delays every load after the first: another realisation of the re-roll walk.
std::vector<float> bankReplayOutput(const StageRender& r44, double sr, bool continuousFrequencyUpdates, double seconds,
                                    int offset44 = 0, bool zeroBandwidth = false) {
    auto bank = std::make_unique<Krate::DSP::HarmonicOscillatorBank>();
    bank->prepare(sr);
    bank->setDetuneReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
    bank->setReferenceRateRetune(Krate::DSP::kVoicingReferenceRateHz);
    bank->setNoiseReferenceRate(Krate::DSP::kVoicingReferenceRateHz);   // T9.66
    bank->setInharmonicityAmount(1.0f);
    bank->setContinuousFrequencyUpdates(continuousFrequencyUpdates);
    std::vector<float> out(static_cast<std::size_t>(std::llround(seconds * sr)), 0.0f);
    std::size_t written = 0;
    const Krate::DSP::HarmonicFrame* last = nullptr;
    const auto renderTo = [&](std::size_t end) {
        for (; written < std::min(end, out.size()); ++written) {
            float l = 0.0f, r = 0.0f;
            bank->processStereo(l, r);
            out[written] = l;
        }
    };
    for (std::size_t k = 0; k < r44.frames.size(); ++k) {
        const Krate::DSP::HarmonicFrame& f = r44.frames[k];
        const bool same = last != nullptr && last->numPartials == f.numPartials && last->f0 == f.f0 &&
                          std::equal(f.partials.begin(), f.partials.begin() + f.numPartials, last->partials.begin(),
                                     [](const auto& a, const auto& b) {
                                         return a.amplitude == b.amplitude && a.harmonicIndex == b.harmonicIndex &&
                                                a.inharmonicDeviation == b.inharmonicDeviation;
                                     });
        if (f.numPartials == 0 || same) continue;
        const double delay = last == nullptr ? 0.0 : offset44 / Krate::DSP::kVoicingReferenceRateHz;
        const double due = ((k == 0 ? 0.0 : r44.callEnd[k - 1]) + delay) * sr;   // the 44.1 kHz instant
        const auto at = static_cast<std::size_t>(std::llround(due));
        renderTo(at);
        bank->setReferenceLoadOffset(static_cast<double>(at) - due);   // as Innexus passes it (T9.65)
        Krate::DSP::HarmonicFrame g = f;
        if (zeroBandwidth) for (auto& p : g.partials) p.bandwidth = 0.0f;
        bank->loadFrame(g, 196.0f, r44.frozen[k] > 0.5);  // the processor skips normalization while frozen
        last = &f;
    }
    renderTo(out.size());
    return out;
}

/// bankReplayOutput's RMS (dB) and band levels over [0.3, 2.2) s (both feedback windows).
std::array<double, 7> bankReplay(const StageRender& r44, double sr, bool continuousFrequencyUpdates, int offset44 = 0) {
    const std::vector<float> out = bankReplayOutput(r44, sr, continuousFrequencyUpdates, 2.3, offset44);
    std::array<double, 7> v{};
    v[0] = toDb(rmsOver(out, sr, 0.3, 2.2));
    const std::array<double, 6> bands = bandLevels(out, sr, 0.3, 2.2);
    for (std::size_t b = 0; b < 6; ++b) v[1 + b] = bands[b];
    return v;
}

constexpr std::array<double, 6> kLocalisationRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

}  // namespace

// sc-feedback (output -> analysis input, amount 0.5 then 0.8 at 1.2 s): every stage of the loop at each rate, against
// 44.1 kHz. Ruling (T9.29, 2026-12-11): the 44.1 kHz level is the target.
TEST_CASE("Innexus_SidechainFeedbackLevelLocalisation", "[innexus][block-rate][sidechain]") {
    ScScenario sc;
    sc.feedback0 = 0.5;
    sc.feedback1 = 0.8;

    std::vector<FeedbackStages> stages;
    for (const double sr : kLocalisationRates) stages.push_back(feedbackStages(renderStages(sr, sc)));

    const FeedbackStages& ref = stages.front();
    std::ostringstream table;
    table << "sc-feedback, dB re 44.1 kHz (window fb 0.5 | window fb 0.8); 44.1 kHz absolute: out peak "
          << ref.outPeakDb << " dBFS\n"
          << "rate     outPeak | outRms        | ringIn        | afterTanh     | analysisIn    | decimated     | "
             "decSlope      | frameGlobal   | framePartials | open loop, tanh at 44.1k - at host: rms | slope\n";
    const auto pair = [&table](const std::array<double, 2>& v, const std::array<double, 2>& r0) {
        table << " | " << (v[0] - r0[0]) << " " << (v[1] - r0[1]);
    };
    for (std::size_t k = 0; k < stages.size(); ++k) {
        const FeedbackStages& s = stages[k];
        table << kLocalisationRates[k] << " " << (s.outPeakDb - ref.outPeakDb);
        pair(s.outRmsDb, ref.outRmsDb);
        pair(s.ringRmsDb, ref.ringRmsDb);
        pair(s.tanhRmsDb, ref.tanhRmsDb);
        pair(s.analysisInRmsDb, ref.analysisInRmsDb);
        pair(s.decimatedRmsDb, ref.decimatedRmsDb);
        pair(s.decimatedSlopeDb, ref.decimatedSlopeDb);
        pair(s.frameGlobalDb, ref.frameGlobalDb);
        pair(s.framePartialDb, ref.framePartialDb);
        table << " | " << s.tanhAt44RmsDb[0] << " " << s.tanhAt44RmsDb[1] << " | " << s.tanhAt44SlopeDb[0] << " "
              << s.tanhAt44SlopeDb[1];
        table << "\n";
    }
    // The oscillator bank alone, fed the 44.1 kHz open-loop render's frames.
    std::array<double, kLocalisationRates.size()> bankRmsDb{};
    {
        ScScenario capture;
        capture.inputSamples = ref.analysisInput;
        capture.captureFrames = true;
        const StageRender r44 = renderStages(Krate::DSP::kVoicingReferenceRateHz, capture);
        table << "the bank alone (the 44.1 kHz frames replayed), dB re 44.1 kHz: rms | bands 0-1 1-2 2-4 4-8 8-16 "
                 "16-22 kHz; then with continuous frequency updates\n";
        std::array<double, 7> b0{}, c0{};
        for (std::size_t k = 0; k < kLocalisationRates.size(); ++k) {
            const std::array<double, 7> b = bankReplay(r44, kLocalisationRates[k], kInnexusContinuousUpdates);
            const std::array<double, 7> c = bankReplay(r44, kLocalisationRates[k], true);
            if (k == 0) {
                b0 = b;
                c0 = c;
                table << "(44.1 kHz absolute: " << b[0] << " dBFS, continuous " << c[0] << " dBFS)\n";
            }
            // the level is the power mean over 32 realisations (load offsets): without continuous updates the re-roll
            // walk was chaotic too (one realisation scattered by about 0.7 dB)
            double power = std::pow(10.0, b[0] / 10.0);
            for (int m = 1; m < 32; ++m) {
                const std::vector<float> o =
                    bankReplayOutput(r44, kLocalisationRates[k], kInnexusContinuousUpdates, 2.3, m);
                power += std::pow(rmsOver(o, kLocalisationRates[k], 0.3, 2.2), 2.0);
            }
            bankRmsDb[k] = 10.0 * std::log10(power / 32.0);
            table << kLocalisationRates[k] << " |";
            for (std::size_t m = 0; m < 7; ++m) table << " " << (b[m] - b0[m]);
            table << " | continuous";
            for (std::size_t m = 0; m < 7; ++m) table << " " << (c[m] - c0[m]);
            table << "\n";
        }
        table << "the bank alone, power mean over 32 load offsets, RMS dB re 44.1 kHz:";
        for (std::size_t k = 1; k < kLocalisationRates.size(); ++k) table << " " << (bankRmsDb[k] - bankRmsDb[0]);
        table << "\n";
    }
    // The closed loop is chaotic: each rate is one realisation that scatters around the 44.1 kHz level (ruling
    // run25-T9.65-r1). What the bank's reference-rate retune fixes is the bias, so the bias across the rates is the bar.
    // Each rate's level is the power mean over 8 realisations (note-on onset offsets of m samples at 44.1 kHz, as (a)
    // offsets the loads; ruling run26-T9.66-r2), 44.1 kHz taken the same way.
    constexpr int kLoopRealisations = 8;
    std::array<double, kLocalisationRates.size()> loopRmsDb{};
    for (std::size_t k = 0; k < kLocalisationRates.size(); ++k) {
        double power = std::pow(10.0, stages[k].outRmsAllDb / 10.0);
        for (int m = 1; m < kLoopRealisations; ++m) {
            ScScenario shifted = sc;
            shifted.noteOn += m / Krate::DSP::kVoicingReferenceRateHz;
            const StageRender r = renderStages(kLocalisationRates[k], shifted);
            power += 0.5 * (std::pow(rmsOver(r.left, kLocalisationRates[k], 0.3, 2.2), 2.0) +
                            std::pow(rmsOver(r.right, kLocalisationRates[k], 0.3, 2.2), 2.0));
        }
        loopRmsDb[k] = 10.0 * std::log10(power / kLoopRealisations);
    }
    double bias = 0.0;
    for (std::size_t k = 1; k < stages.size(); ++k) bias += loopRmsDb[k] - loopRmsDb[0];
    bias /= static_cast<double>(stages.size() - 1);
    table << "closed loop, output RMS over [0.3, 2.2) s re 44.1 kHz (one realisation):";
    for (std::size_t k = 1; k < stages.size(); ++k) table << " " << (stages[k].outRmsAllDb - ref.outRmsAllDb);
    table << "\nclosed loop, power mean over " << kLoopRealisations << " onset offsets, re 44.1 kHz:";
    for (std::size_t k = 1; k < stages.size(); ++k) table << " " << (loopRmsDb[k] - loopRmsDb[0]);
    table << "; mean over 48 to 192 kHz " << bias << " dB\n";
    WARN(table.str());
    REQUIRE(ref.outPeakDb > -40.0);  // the loop sounds
    // (a) the bank alone, replaying the 44.1 kHz frames, plays the 44.1 kHz level at every rate
    for (std::size_t k = 1; k < kLocalisationRates.size(); ++k) {
        INFO("bank alone at " << kLocalisationRates[k] << " Hz");
        CHECK(std::abs(bankRmsDb[k] - bankRmsDb[0]) <= 0.5);
    }
    // (b) the closed loop's level bias across 48 / 88.2 / 96 / 176.4 / 192 kHz
    CHECK(std::abs(bias) <= 0.5);
}

// sc-low / sc-high / sc-gap: the release after the playing ends, at the analysis (the live frame) and at the output,
// against 44.1 kHz (analysis at 44.1 kHz at every rate since T9.47).
TEST_CASE("Innexus_SidechainReleaseLocalisation", "[innexus][block-rate][sidechain]") {
    struct Named {
        const char* name;
        ScScenario sc;
    };
    std::vector<Named> scenarios(3);
    scenarios[0].name = "sc-low";
    scenarios[0].sc.responsivenessAt = 1.2003;
    scenarios[1].name = "sc-high";
    scenarios[1].sc.responsivenessAt = 1.2003;
    scenarios[1].sc.latencyMode = 1.0;
    scenarios[2].name = "sc-gap";
    scenarios[2].sc.input = {{0.0, 0.8}, {1.4, 2.0}};
    scenarios[2].sc.noteOff = 2.45;
    scenarios[2].sc.length = 3.0;

    std::ostringstream table;
    table << "scenario rate: frameFall (frame global amplitude to -20 dB after the input ends, ms) | release (output "
             "to -20 dB after the playing ends, ms) | level at the end (dB), each re 44.1 kHz | the bank alone fed the 44.1 kHz "
             "frames: level at the input end (dB) and its fall to -20 dB (ms), re 44.1 kHz, as given | with every "
             "partial's bandwidth zeroed\n";
    std::ostringstream probeTable;
    probeTable << "the probe's own features (block_rate_test.cpp's scenario: envelope window two periods of 196 Hz): "
                  "release_ms (judged, bar) | level at the playing end (dB) | onset_ms, each re 44.1 kHz\n";
    struct ProbeRow {
        std::string what;
        double judged = 0.0, bar = 0.0;
    };
    std::vector<ProbeRow> probeRows;
    for (const Named& nm : scenarios) {
        const double inputEnd = nm.sc.input.back().second;
        const double end = std::max(nm.sc.noteOff, inputEnd);
        double refFall = 0.0, refRelease = 0.0, refOff = 0.0;
        StageRender r44;
        std::array<double, 4> bank0{};
        std::array<double, 2> bankEnd0{};
        // The hook file's scenario, for the probe's feature extraction and release judgement.
        Krate::TestSupport::ProbeScenario ps;
        ps.named(nm.name).lasting(nm.sc.length).note(nm.sc.noteOn, 55, 0.8f, nm.sc.noteOff - nm.sc.noteOn);
        ps.inputEnd = inputEnd;
        if (nm.sc.input.size() > 1) ps.onsetAt(nm.sc.input.back().first);
        else ps.pitchedAt(0.0);
        BRD::Features f44;
        for (std::size_t ri = 0; ri < kLocalisationRates.size(); ++ri) {
            const double sr = kLocalisationRates[ri];
            ScScenario capture = nm.sc;
            capture.captureFrames = ri == 0;
            const StageRender r = renderStages(sr, capture);
            if (ri == 0) r44 = r;
            std::array<double, 4> bank{};
            std::array<double, 2> bankEndDb{};
            for (std::size_t c = 0; c < 2; ++c) {
                BRD::Render br;
                br.sampleRate = sr;
                br.channels = {bankReplayOutput(r44, sr, kInnexusContinuousUpdates, nm.sc.length, 0, c == 1)};
                br.mainChannels = 1;
                const std::vector<double> btr = BRD::envelopeTrace(br, 0);
                const auto kIn = static_cast<std::size_t>(inputEnd * BRD::kTraceRate);
                const double atIn = kIn < btr.size() ? btr[kIn] : 0.0;
                const double fall = BRD::firstFall(btr, inputEnd, nm.sc.length, 0.1 * atIn);
                bank[2 * c] = toDb(atIn);
                bank[2 * c + 1] = fall >= 0.0 ? 1000.0 * (fall - inputEnd) : -1.0;
                const std::vector<double> b10 = BRD::envelopeTrace(br, 0, 2.0 / 196.0);
                const auto kE = static_cast<std::size_t>(end * BRD::kTraceRate);
                bankEndDb[c] = toDb(kE < b10.size() ? b10[kE] : 0.0);
            }
            if (ri == 0) bankEnd0 = bankEndDb;
            if (ri == 0) bank0 = bank;

            // The analysis stage: the live frame's global amplitude after the input ends.
            double frameAtEnd = 0.0, frameFall = -1.0;
            for (std::size_t k = 0; k < r.callEnd.size(); ++k) {
                if (r.callEnd[k] <= inputEnd) frameAtEnd = r.frameGlobal[k];
                else if (frameFall < 0.0 && r.frameGlobal[k] <= 0.1 * frameAtEnd) frameFall = r.callEnd[k] - inputEnd;
            }
            // The output stage: the probe's own envelope trace and its -20 dB release.
            BRD::Render pr;
            pr.sampleRate = sr;
            pr.channels = {r.left, r.right};
            pr.mainChannels = 2;
            const std::vector<double> tr = BRD::envelopeTrace(pr, 0);
            const auto kEnd = static_cast<std::size_t>(end * BRD::kTraceRate);
            const double eOff = kEnd < tr.size() ? tr[kEnd] : 0.0;
            const double rel = BRD::firstFall(tr, end, nm.sc.length, 0.1 * eOff);
            REQUIRE(eOff > BRD::kReleaseFloor);
            REQUIRE(frameAtEnd > 0.0);

            const double fallMs = 1000.0 * frameFall;
            const double relMs = rel >= 0.0 ? 1000.0 * (rel - end) : -1.0;
            if (ri == 0) {
                refFall = fallMs;
                refRelease = relMs;
                refOff = toDb(eOff);
            }
            table << nm.name << " " << sr << ": " << fallMs << " (" << (fallMs - refFall) << ") | " << relMs << " ("
                  << (relMs - refRelease) << ") | " << toDb(eOff) << " (" << (toDb(eOff) - refOff) << ") | peak "
                  << toDb(std::max(BRD::truePeak(r.left, 0, r.left.size()), BRD::truePeak(r.right, 0, r.right.size())))
                  << " rms " << toDb(rmsOver(r.left, sr, 0.0, nm.sc.length)) << " | bank " << (bank[0] - bank0[0]) << " "
                  << (bank[1] - bank0[1]) << " | " << (bank[2] - bank0[2]) << " " << (bank[3] - bank0[3]) << "\n";

            // The probe's features of the same render and its judgement of release_ms against 44.1 kHz.
            const BRD::Features f = BRD::extractFeatures(pr, ps);
            if (ri == 0) f44 = f;
            const double relBar = std::max(0.02 * f44.releaseMs, 1.0);
            const double relJudged = BRD::judgeCrossing(f44, f, "release_ms", f.releaseMs - f44.releaseMs).value;
            const double offDb = BRD::toDb(f.offLevel) - BRD::toDb(f44.offLevel);
            probeTable << nm.name << " " << sr << ": release " << f.releaseMs << " ms (" << relJudged << ", bar " << relBar
                       << ") | level at the end " << BRD::toDb(f.offLevel) << " dBFS (" << offDb << ") | onsets";
            for (std::size_t o = 0; o < f.onsetsMs.size() && o < f44.onsetsMs.size(); ++o)
                probeTable << " " << (f.onsetsMs[o] - f44.onsetsMs[o]);
            {
                double freezeAt = -1.0, morphAtEnd = 0.0, morphAtFreeze = 0.0, lastLiveAt = -1.0;
                for (std::size_t k = 0; k < r.callEnd.size(); ++k) {
                    if (r.callEnd[k] > inputEnd - 0.05 && freezeAt < 0.0 && r.frozen[k] > 0.5) {
                        freezeAt = r.callEnd[k];
                        morphAtFreeze = r.morphedPartialRms[k];
                    }
                    if (r.callEnd[k] > inputEnd - 0.05 && r.frozen[k] < 0.5) lastLiveAt = r.callEnd[k];
                    if (r.callEnd[k] <= end) morphAtEnd = r.morphedPartialRms[k];
                }
                // T9.66 localisation: the frame the bank is given (frozen at the input end, then the spectral decay)
                // is the same at every rate; the bank alone, replaying the 44.1 kHz frames, played a different level at
                // the playing end, and the same one once every partial's bandwidth is zeroed: the bandwidth noise, which
                // the bank now generates on the 44.1 kHz grid (setNoiseReferenceRate).
                probeTable << " | after the input end (re its end, ms): freeze " << (freezeAt - inputEnd) * 1000.0
                           << ", last live call " << (lastLiveAt - inputEnd) * 1000.0 << "; frozen frame "
                           << toDb(morphAtFreeze) << " dB, frame at the end " << toDb(morphAtEnd)
                           << " dB; the bank alone at the end, re 44.1 kHz " << (bankEndDb[0] - bankEnd0[0])
                           << " dB, bandwidth zeroed " << (bankEndDb[1] - bankEnd0[1]) << " dB";
                if (ri == 0) {
                    double bwSum = 0.0, bwMax = 0.0;
                    int np = 0;
                    for (std::size_t k = 0; k < r.callEnd.size(); ++k) {
                        if (r.callEnd[k] > end) break;
                        bwSum = 0.0;
                        bwMax = 0.0;
                        np = r.frames[k].numPartials;
                        for (int p = 0; p < np; ++p) {
                            bwSum += r.frames[k].partials[static_cast<std::size_t>(p)].bandwidth;
                            bwMax = std::max(bwMax, static_cast<double>(r.frames[k].partials[static_cast<std::size_t>(p)].bandwidth));
                        }
                    }
                    probeTable << ", frame at end: " << np << " partials, mean bw " << (np > 0 ? bwSum / np : 0.0)
                               << " max " << bwMax;
                }
            }
            probeTable << "\n";
            // sc-high (High Precision) at the 48 kHz family analyses frames with another partial count than 44.1 kHz
            // (29 against 28 at 0.06 s), so its bandwidth noise draws another sequence: those rows stay in the baseline.
            const bool resampledHigh = std::string(nm.name) == "sc-high" && std::fmod(sr, 44100.0) != 0.0;
            if (ri > 0 && !resampledHigh) {
                probeRows.push_back({std::string(nm.name) + " " + std::to_string(sr) + " release_ms", relJudged, relBar});
                probeRows.push_back({std::string(nm.name) + " " + std::to_string(sr) + " level at the end (dB)", offDb, 0.5});
            }
        }
    }
    WARN(table.str());
    WARN(probeTable.str());
    // The release (-20 dB re the level at the end of the playing) and that level match 44.1 kHz at every rate, with
    // the probe's bars: release 2 % of the 44.1 kHz value (at least 1 ms), level 0.5 dB.
    for (const ProbeRow& row : probeRows) {
        INFO(row.what << ": " << row.judged << " against " << row.bar);
        CHECK(std::abs(row.judged) <= row.bar);
    }
}

}} // namespace KRATE_UNITY_ID
