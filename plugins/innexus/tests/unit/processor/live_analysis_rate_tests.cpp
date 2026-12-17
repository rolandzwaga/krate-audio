// ==============================================================================
// LiveAnalysisPipeline across host sample rates (block-rate audit T5.33, BR-063, BR-066)
// ==============================================================================
// The live analysis runs at a fixed internal rate: 44.1 / 48 kHz as they are, 88.2 / 96 kHz decimated by 2,
// 176.4 / 192 kHz by 4, so its windows, hop and F0 floor are the same in Hz and seconds at every host rate (B2, B3).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/live_analysis_pipeline.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "vst_param_changes.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/processors/harmonic_types.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr float kVoicedConfidence = 0.3f; // YIN's voicing threshold, the processor's kConfidenceThreshold

/// A band-limited sawtooth: harmonics 1..10 at 1/k.
std::vector<float> sawtooth(double f0, double seconds, double fs)
{
    const auto total = static_cast<std::size_t>(seconds * fs);
    std::vector<float> x(total, 0.0f);
    const double twoPi = 2.0 * 3.14159265358979323846;
    for (std::size_t i = 0; i < total; ++i)
    {
        const double t = static_cast<double>(i) / fs;
        double v = 0.0;
        for (int k = 1; k <= 10; ++k)
            v += std::sin(twoPi * f0 * k * t) / k;
        x[i] = static_cast<float>(0.3 * v);
    }
    return x;
}

struct Emission
{
    std::size_t position = 0; ///< host samples pushed when the frame was emitted
    Krate::DSP::HarmonicFrame frame{};
};

/// Pushes `x` in host spans from `nextSpan`, each cut where samplesToNextFrame() says the next frame is due (the
/// processor's nextCut), and records every emitted frame with its host-sample position.
std::vector<Emission> runPipeline(const std::vector<float>& x, double fs, Innexus::LatencyMode mode,
                                  Krate::DSP::AnalysisMode analysisMode,
                                  const std::function<std::size_t()>& nextSpan)
{
    auto pipeline = std::make_unique<Innexus::LiveAnalysisPipeline>();
    pipeline->prepare(fs, mode);
    pipeline->setAnalysisMode(analysisMode);
    std::vector<Emission> out;
    std::size_t pos = 0;
    while (pos < x.size())
    {
        std::size_t span = std::min(nextSpan(), x.size() - pos);
        while (span > 0)
        {
            const std::size_t n = std::min(span, pipeline->samplesToNextFrame());
            pipeline->pushSamples(x.data() + pos, n);
            pos += n;
            span -= n;
            if (pipeline->hasNewFrame())
                out.push_back({pos, pipeline->consumeFrame()});
        }
    }
    return out;
}

std::vector<Emission> runIn512(const std::vector<float>& x, double fs, Innexus::LatencyMode mode,
                               Krate::DSP::AnalysisMode analysisMode = Krate::DSP::AnalysisMode::Auto)
{
    return runPipeline(x, fs, mode, analysisMode, [] { return std::size_t{512}; });
}

bool isVoiced(const Krate::DSP::HarmonicFrame& f)
{
    return f.f0 > 0.0f && f.f0Confidence >= kVoicedConfidence;
}

struct Verdict
{
    bool voiced = false;
    std::size_t frames = 0;
    std::size_t voicedFrames = 0;
    double f0Cents = 0.0;    ///< the verdict's F0 (median of the voiced frames) against the true F0
    double f0Hz = 0.0;       ///< that median F0
    double worstCents = 0.0; ///< the worst single voiced frame (reported only: 44.1 kHz has isolated octave errors)
};

/// The verdict of the last 0.5 s of a 1.5 s render: voiced when more than half its frames are voiced; its F0 is the
/// median F0 of the voiced frames.
Verdict lastHalfSecond(const std::vector<Emission>& e, double fs, double trueF0)
{
    Verdict v;
    const auto from = static_cast<std::size_t>(1.0 * fs);
    std::vector<double> voicedF0;
    for (const auto& em : e)
    {
        if (em.position < from)
            continue;
        ++v.frames;
        if (!isVoiced(em.frame))
            continue;
        ++v.voicedFrames;
        voicedF0.push_back(static_cast<double>(em.frame.f0));
        const double cents = 1200.0 * std::log2(static_cast<double>(em.frame.f0) / trueF0);
        v.worstCents = std::max(v.worstCents, std::abs(cents));
    }
    v.voiced = v.frames > 0 && 2 * v.voicedFrames > v.frames;
    if (!voicedF0.empty())
    {
        const auto mid = voicedF0.begin() + static_cast<std::ptrdiff_t>(voicedF0.size() / 2);
        std::nth_element(voicedF0.begin(), mid, voicedF0.end());
        v.f0Hz = *mid;
        v.f0Cents = std::abs(1200.0 * std::log2(*mid / trueF0));
    }
    return v;
}

const char* modeName(Innexus::LatencyMode m)
{
    return m == Innexus::LatencyMode::HighPrecision ? "High Precision" : "Low Latency";
}

} // namespace

// =============================================================================
// BR-063: the F0 floor is a frequency, the same at every host rate
// =============================================================================
TEST_CASE("LiveAnalysisPipeline tracks the same F0 floor at every rate", "[innexus][block-rate]")
{
    for (const auto mode : {Innexus::LatencyMode::LowLatency, Innexus::LatencyMode::HighPrecision})
    {
        for (const double f0 : {60.0, 100.0, 200.0})
        {
            Verdict reference;
            Verdict twin44; // the D = 1 twins (ruling 2026-12-07, fix-plan row T5.33): 88.2 / 176.4 kHz analyse as
            Verdict twin48; // 44.1 kHz does, 96 / 192 kHz as 48 kHz does; their absolute accuracy is T5.50's
            for (const double fs : kRates)
            {
                const auto x = sawtooth(f0, 1.5, fs);
                const auto v = lastHalfSecond(runIn512(x, fs, mode, Krate::DSP::AnalysisMode::Mono), fs, f0);
                if (fs == 44100.0)
                    reference = v;
                const bool family44 = std::fmod(fs, 44100.0) == 0.0;
                if (fs == 44100.0)
                    twin44 = v;
                else if (fs == 48000.0)
                    twin48 = v;
                const Verdict& twin = family44 ? twin44 : twin48;
                const double twinCents =
                    (v.f0Hz > 0.0 && twin.f0Hz > 0.0) ? std::abs(1200.0 * std::log2(v.f0Hz / twin.f0Hz)) : 0.0;
                INFO(modeName(mode) << ", " << f0 << " Hz at " << fs << " Hz: " << v.voicedFrames << " of "
                                    << v.frames << " frames voiced (44.1 kHz: " << reference.voicedFrames << " of "
                                    << reference.frames << "), voiced F0 " << v.f0Hz << " Hz, " << v.f0Cents
                                    << " cents off (worst frame " << v.worstCents << " cents), D = 1 twin "
                                    << twin.f0Hz << " Hz, " << twinCents << " cents from it");
                REQUIRE(v.frames > 0);
                CHECK(v.voiced == reference.voiced);
                if (v.voiced && fs != 44100.0 && fs != 48000.0)
                {
                    CHECK(twin.voiced);
                    CHECK(twinCents <= 3.0);
                }
            }
        }
    }
}

// =============================================================================
// T5.50 (RULE-1207-PITCH-OCTAVE): the D = 1 paths track the true F0, not a sub-octave and not YIN's bias
// =============================================================================
TEST_CASE("LiveAnalysisPipeline voiced F0 is within 3 cents of the true F0 at 44.1 and 48 kHz",
          "[innexus][block-rate]")
{
    for (const auto mode : {Innexus::LatencyMode::LowLatency, Innexus::LatencyMode::HighPrecision})
    {
        for (const double f0 : {60.0, 100.0, 200.0})
        {
            for (const double fs : {44100.0, 48000.0})
            {
                const auto x = sawtooth(f0, 1.5, fs);
                const auto v = lastHalfSecond(runIn512(x, fs, mode, Krate::DSP::AnalysisMode::Mono), fs, f0);
                INFO(modeName(mode) << ", " << f0 << " Hz at " << fs << " Hz: " << v.voicedFrames << " of "
                                    << v.frames << " frames voiced, voiced F0 " << v.f0Hz << " Hz, " << v.f0Cents
                                    << " cents off (worst frame " << v.worstCents << " cents)");
                REQUIRE(v.frames > 0);
                if (v.voiced)
                    CHECK(v.f0Cents <= 3.0);
            }
        }
    }
}

// =============================================================================
// BR-063 / BR-066: frames every 512 analysis samples, 512 x D host samples
// =============================================================================
TEST_CASE("LiveAnalysisPipeline emits frames every 512 analysis samples", "[innexus][block-rate]")
{
    for (const double fs : kRates)
    {
        const std::size_t d = std::min<std::size_t>(Krate::DSP::rateScaledPow2(1, fs), 4);
        const double analysisRate = fs / static_cast<double>(d);
        {
            auto pipeline = std::make_unique<Innexus::LiveAnalysisPipeline>();
            pipeline->prepare(fs, Innexus::LatencyMode::LowLatency);
            INFO("host rate " << fs << " Hz");
            CHECK(pipeline->hopSizeInHostSamples() == 512 * d);
            CHECK(pipeline->decimationFactor() == d);
            CHECK(pipeline->analysisSampleRate() == analysisRate);
        }
        const auto x = sawtooth(220.0, 3.0, fs);
        const auto e = runIn512(x, fs, Innexus::LatencyMode::LowLatency);
        INFO("host rate " << fs << " Hz, decimation " << d << ", " << e.size() << " frames");
        REQUIRE(e.size() > 2);

        bool everyHopEqual = true;
        for (std::size_t i = 1; i < e.size(); ++i)
            everyHopEqual = everyHopEqual && (e[i].position - e[i - 1].position == 512 * d);
        CHECK(everyHopEqual);

        const double framesPerSecond = static_cast<double>(e.size() - 1) * fs /
                                       static_cast<double>(e.back().position - e.front().position);
        const double expected = analysisRate / 512.0;
        INFO("frames per second " << framesPerSecond << ", expected " << expected);
        CHECK(std::abs(framesPerSecond / expected - 1.0) <= 0.001);
    }
}

// =============================================================================
// B1: the decimated analysis does not depend on how the host cuts its input
// =============================================================================
TEST_CASE("LiveAnalysisPipeline output does not depend on how the host cuts its input", "[innexus][block-rate]")
{
    for (const double fs : {96000.0, 192000.0})
    {
        const auto x = sawtooth(150.0, 1.0, fs);
        const auto reference = runIn512(x, fs, Innexus::LatencyMode::LowLatency);
        REQUIRE(reference.size() > 10);

        struct Partition
        {
            std::string name;
            std::function<std::size_t()> next;
        };
        std::size_t varyingIndex = 0;
        const std::array<std::size_t, 6> varying{3, 129, 1000, 64, 4097, 17};
        const std::vector<Partition> partitions{
            {"1", [] { return std::size_t{1}; }},
            {"7", [] { return std::size_t{7}; }},
            {"8192", [] { return std::size_t{8192}; }},
            {"varying", [&] { return varying[varyingIndex++ % varying.size()]; }},
        };
        for (const auto& p : partitions)
        {
            const auto got = runPipeline(x, fs, Innexus::LatencyMode::LowLatency, Krate::DSP::AnalysisMode::Auto,
                                         p.next);
            INFO("host rate " << fs << " Hz, blocks " << p.name << ": " << got.size() << " frames against "
                              << reference.size());
            REQUIRE(got.size() == reference.size());
            std::size_t mismatches = 0;
            for (std::size_t i = 0; i < got.size(); ++i)
            {
                const auto& a = got[i].frame;
                const auto& b = reference[i].frame;
                bool same = got[i].position == reference[i].position && a.numPartials == b.numPartials &&
                            std::abs(a.f0 - b.f0) <= 1e-6f;
                for (int k = 0; same && k < a.numPartials; ++k)
                    same = std::abs(a.partials[static_cast<std::size_t>(k)].amplitude -
                                    b.partials[static_cast<std::size_t>(k)].amplitude) <= 1e-6f;
                mismatches += same ? 0 : 1;
            }
            CHECK(mismatches == 0);
        }
    }
}

// =============================================================================
// T9.47 (BR-063, BR-066): the processor analyses its sidechain at 44.1 kHz at every host rate
// =============================================================================
namespace {

struct ProcessorAnalysis
{
    double analysisRate = 0.0;
    std::vector<double> frameMs;                   ///< the time of the host sample that completed each frame, in ms
    std::vector<Krate::DSP::HarmonicFrame> frames; ///< the same frames, as the next render loaded them
};

/// Drives a real Innexus::Processor in Sidechain mode with `x` on a stereo sidechain bus (both channels x, so the
/// downmix is x). Every call ends where the processor says the next live frame is due (nextCut's distance): a frame
/// emitted there waits at the end of the call, and the next call's first render loads it.
ProcessorAnalysis runProcessorSidechain(const std::vector<float>& x, double fs)
{
    constexpr std::size_t kMaxBlock = 8192;
    auto proc = std::make_unique<Innexus::Processor>();
    REQUIRE(proc->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(kMaxBlock);
    setup.sampleRate = fs;
    REQUIRE(proc->setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc->setActive(true) == Steinberg::kResultOk);

    ProcessorAnalysis out;
    out.analysisRate = proc->liveAnalysisForTest().analysisSampleRate();
    std::vector<float> sc(kMaxBlock, 0.0f);
    std::vector<float> outL(kMaxBlock, 0.0f);
    std::vector<float> outR(kMaxBlock, 0.0f);
    Krate::Test::ParameterChanges params;
    params.addChange(Innexus::kInputSourceId, 1.0);

    std::size_t pos = 0;
    bool first = true;
    bool frameWaiting = false;
    while (pos < x.size())
    {
        const std::size_t n = std::min({proc->liveHostSamplesToNextFrameForTest(), x.size() - pos, kMaxBlock});
        REQUIRE(n > 0);
        std::copy_n(x.begin() + static_cast<std::ptrdiff_t>(pos), n, sc.begin());
        float* scChannels[2] = {sc.data(), sc.data()};
        float* outChannels[2] = {outL.data(), outR.data()};
        Steinberg::Vst::AudioBusBuffers inBus{};
        inBus.numChannels = 2;
        inBus.channelBuffers32 = scChannels;
        Steinberg::Vst::AudioBusBuffers outBus{};
        outBus.numChannels = 2;
        outBus.channelBuffers32 = outChannels;
        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(n);
        data.numInputs = 1;
        data.inputs = &inBus;
        data.numOutputs = 1;
        data.outputs = &outBus;
        data.inputParameterChanges = first ? &params : nullptr;
        REQUIRE(proc->process(data) == Steinberg::kResultOk);
        first = false;
        if (frameWaiting)
            out.frames.push_back(proc->currentLiveFrameForTest());
        pos += n;
        frameWaiting = proc->liveAnalysisForTest().hasNewFrame();
        if (frameWaiting)
            out.frameMs.push_back(1000.0 * static_cast<double>(pos - 1) / fs);
    }
    proc->setActive(false);
    proc->terminate();
    return out;
}

/// The median F0 of the voiced frames completed at or after 1 s (0 when fewer than half of them are voiced).
double voicedMedianF0From1s(const ProcessorAnalysis& a)
{
    std::vector<double> f0;
    std::size_t frames = 0;
    for (std::size_t i = 0; i < a.frames.size(); ++i)
    {
        if (a.frameMs[i] < 1000.0)
            continue;
        ++frames;
        if (isVoiced(a.frames[i]))
            f0.push_back(static_cast<double>(a.frames[i].f0));
    }
    if (f0.empty() || 2 * f0.size() <= frames)
        return 0.0;
    const auto mid = f0.begin() + static_cast<std::ptrdiff_t>(f0.size() / 2);
    std::nth_element(f0.begin(), mid, f0.end());
    return *mid;
}

} // namespace

TEST_CASE("Innexus processor analyses its sidechain at 44.1 kHz at every host rate", "[innexus][block-rate][sidechain]")
{
    constexpr double kF0 = 196.0;
    constexpr double kSeconds = 3.0;
    const auto reference = runProcessorSidechain(sawtooth(kF0, kSeconds, 44100.0), 44100.0);
    const double referenceF0 = voicedMedianF0From1s(reference);
    REQUIRE(reference.frameMs.size() > 200);
    REQUIRE(referenceF0 > 0.0);

    for (const double fs : {48000.0, 96000.0, 192000.0})
    {
        const auto got = runProcessorSidechain(sawtooth(kF0, kSeconds, fs), fs);
        const double f0 = voicedMedianF0From1s(got);
        const std::size_t common = std::min(got.frameMs.size(), reference.frameMs.size());
        double worstMs = 0.0;
        for (std::size_t i = 0; i < common; ++i)
            worstMs = std::max(worstMs, std::abs(got.frameMs[i] - reference.frameMs[i]));
        const double cents = (f0 > 0.0) ? std::abs(1200.0 * std::log2(f0 / referenceF0)) : 0.0;
        INFO("host rate " << fs << " Hz: analysis rate " << got.analysisRate << " Hz, " << got.frameMs.size()
                          << " frames in " << kSeconds << " s (44.1 kHz: " << reference.frameMs.size()
                          << "), worst frame time " << worstMs << " ms from 44.1 kHz's (one host sample "
                          << 1000.0 / fs << " ms), voiced F0 " << f0 << " Hz (44.1 kHz: " << referenceF0 << " Hz), "
                          << cents << " cents");
        CHECK(got.analysisRate == 44100.0);
        CHECK(std::abs(static_cast<long long>(got.frameMs.size()) -
                       static_cast<long long>(reference.frameMs.size())) <= 1);
        CHECK(worstMs <= 1000.0 / fs + 1e-9);
        REQUIRE(f0 > 0.0);
        CHECK(cents <= 1.0);
    }
}

}} // namespace KRATE_UNITY_ID
