// ==============================================================================
// Transition crossfade tests (block-rate audit BR-191, rulings R19 (a), T4.11 (2))
// ==============================================================================
// Freeze release, source switch, memory recall, confidence recovery and
// steal / retrigger crossfade two signals (the outgoing oscillator bank, copied
// at the trigger, and the live bank) with linear gains. Before the fix the
// fade started from one captured sample value (a DC level whose size followed
// the trigger phase), and the capture advanced voice 0's live bank by a sample.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"

#include <krate/dsp/processors/harmonic_types.h>

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr double kSr = 44100.0;
constexpr int32 kMaxBlock = 512;
constexpr int kVoiceSlots = 8;

// A steady harmonic analysis at f0 (every frame identical, so a freeze release
// lands on the frame the freeze held).
Innexus::SampleAnalysis* makeSteadyAnalysis(float f0, int numFrames)
{
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->sampleRate = static_cast<float>(kSr);
    analysis->hopTimeSec = 512.0f / static_cast<float>(kSr);
    for (int f = 0; f < numFrames; ++f)
    {
        Krate::DSP::HarmonicFrame frame{};
        frame.f0 = f0;
        frame.f0Confidence = 0.9f;
        frame.numPartials = 4;
        frame.globalAmplitude = 0.5f;
        frame.spectralCentroid = 1000.0f;
        frame.brightness = 0.5f;
        frame.noisiness = 0.1f;
        for (int p = 0; p < 4; ++p)
        {
            auto& partial = frame.partials[static_cast<size_t>(p)];
            partial.harmonicIndex = p + 1;
            partial.frequency = f0 * static_cast<float>(p + 1);
            partial.amplitude = 0.5f / static_cast<float>(p + 1);
            partial.relativeFrequency = static_cast<float>(p + 1);
            partial.inharmonicDeviation = 0.0f;
            partial.stability = 1.0f;
            partial.age = 10;
            partial.phase = 0.0f;
        }
        analysis->frames.push_back(frame);
    }
    analysis->totalFrames = analysis->frames.size();
    analysis->filePath = "transition_crossfade.wav";
    return analysis;
}

struct TransitionFixture
{
    Innexus::Processor processor;
    Krate::Test::EventListNoteIdEqPitch events;
    Krate::Test::ParameterChanges params;
    std::vector<float> outL;
    std::vector<float> outR;
    float* channels[2]{};
    AudioBusBuffers bus{};
    ProcessData data{};
    std::vector<float> rendered; ///< every sample of the left channel so far

    TransitionFixture()
        : outL(static_cast<size_t>(kMaxBlock), 0.0f)
        , outR(static_cast<size_t>(kMaxBlock), 0.0f)
    {
        channels[0] = outL.data();
        channels[1] = outR.data();
        bus.numChannels = 2;
        bus.channelBuffers32 = channels;
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numOutputs = 1;
        data.outputs = &bus;
        data.inputEvents = &events;

        processor.initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kMaxBlock;
        setup.sampleRate = kSr;
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~TransitionFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    /// Render `n` samples (n <= kMaxBlock) with whatever events / parameter
    /// changes are queued, then clear them.
    void render(int32 n)
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.numSamples = n;
        data.inputParameterChanges = &params;
        processor.process(data);
        rendered.insert(rendered.end(), outL.begin(), outL.begin() + n);
        params.clear();
        events.clear();
    }

    void renderSamples(int total)
    {
        while (total > 0)
        {
            const int32 n = std::min(total, static_cast<int>(kMaxBlock));
            render(n);
            total -= n;
        }
    }
};

// Eighth-order Butterworth lowpass (four RBJ sections, double precision).
std::vector<double> lowpass8(const std::vector<float>& x, double cutoffHz, double fs)
{
    std::vector<double> y(x.begin(), x.end());
    constexpr int kStages = 4;
    for (int s = 0; s < kStages; ++s)
    {
        const double q = 1.0 / (2.0 * std::cos((2.0 * s + 1.0) * std::numbers::pi / 16.0));
        const double w0 = 2.0 * std::numbers::pi * cutoffHz / fs;
        const double alpha = std::sin(w0) / (2.0 * q);
        const double c = std::cos(w0);
        const double a0 = 1.0 + alpha;
        const double b0 = (1.0 - c) / 2.0 / a0;
        const double b1 = (1.0 - c) / a0;
        const double b2 = b0;
        const double a1 = -2.0 * c / a0;
        const double a2 = (1.0 - alpha) / a0;
        double z1 = 0.0;
        double z2 = 0.0;
        for (double& v : y)
        {
            const double in = v;
            const double out = b0 * in + z1;
            z1 = b1 * in - a1 * out + z2;
            z2 = b2 * in - a2 * out;
            v = out;
        }
    }
    return y;
}

double rmsOf(const double* x, std::size_t n)
{
    double acc = 0.0;
    for (std::size_t i = 0; i < n; ++i)
        acc += x[i] * x[i];
    return std::sqrt(acc / static_cast<double>(n));
}

int countActive(const Innexus::Processor& p)
{
    int n = 0;
    for (int i = 0; i < kVoiceSlots; ++i)
        n += p.getVoiceForTest(i).active ? 1 : 0;
    return n;
}

int countActiveInTransition(const Innexus::Processor& p)
{
    int n = 0;
    for (int i = 0; i < kVoiceSlots; ++i)
    {
        const auto& v = p.getVoiceForTest(i);
        n += (v.active && v.transitionSamplesRemaining > 0) ? 1 : 0;
    }
    return n;
}

} // namespace

TEST_CASE("Freeze release crossfades two signals: no low-frequency step at any trigger phase",
          "[innexus][freeze][crossfade][block-size]")
{
    constexpr float kF0 = 220.0f;
    constexpr int kNote = 57; // A3 = 220 Hz
    constexpr int kOffsets = 16;
    const double period = kSr / static_cast<double>(kF0);
    const int settle = static_cast<int>(0.4 * kSr);      // note settles, filter runway
    const int frozen = static_cast<int>(0.2 * kSr);      // freeze held
    const auto window = static_cast<std::size_t>(0.030 * kSr);
    const int after = static_cast<int>(0.060 * kSr);

    std::vector<double> lowDb;
    for (int i = 0; i < kOffsets; ++i)
    {
        const int k = static_cast<int>(std::lround(period * i / kOffsets));
        TransitionFixture fix;
        fix.processor.testInjectAnalysis(makeSteadyAnalysis(kF0, 600));
        fix.events.addNoteOn(static_cast<int16>(kNote), 1.0f);
        fix.render(kMaxBlock);
        fix.renderSamples(settle);
        fix.params.addChange(Innexus::kFreezeId, 1.0);
        fix.render(kMaxBlock);
        fix.renderSamples(frozen);
        if (k > 0)
            fix.render(k); // the disengage block is split at offset k
        const std::size_t trigger = fix.rendered.size();
        fix.params.addChange(Innexus::kFreezeId, 0.0);
        fix.render(kMaxBlock - k);
        fix.renderSamples(after);

        const auto low = lowpass8(fix.rendered, 60.0, kSr);
        const std::vector<double> plain(fix.rendered.begin(), fix.rendered.end());
        const double steady = rmsOf(plain.data() + trigger - 2 * window, 2 * window);
        REQUIRE(steady > 1e-3);
        const double lowRms = rmsOf(low.data() + trigger, window);
        const double db = 20.0 * std::log10(std::max(lowRms, 1e-12) / steady);
        INFO("offset " << k << ": energy below 60 Hz " << db << " dB re steady RMS");
        CHECK(db <= -40.0);
        lowDb.push_back(db);
        if (i == 0)
        {
            // Coherence note (R19 (a)): a freeze released onto an unchanged
            // frame sums two in-phase signals; report the level over one
            // period around the 10 ms transition's midpoint.
            const auto mid = trigger + static_cast<std::size_t>(0.005 * kSr);
            const auto half = static_cast<std::size_t>(period / 2.0);
            const double midRms = rmsOf(plain.data() + mid - half, 2 * half);
            std::printf("freeze-off midpoint level: %+.2f dB re steady RMS\n",
                        20.0 * std::log10(midRms / steady));
        }
    }
    const auto [mn, mx] = std::minmax_element(lowDb.begin(), lowDb.end());
    INFO("below-60 Hz level spread over the trigger phases: " << (*mx - *mn) << " dB (max "
         << *mx << ", min " << *mn << ")");
    REQUIRE(*mx <= -40.0);
    REQUIRE(*mx - *mn < 6.0);
}

TEST_CASE("Transitions start on every active voice and never advance the live bank",
          "[innexus][crossfade][poly]")
{
    constexpr int kNotes[3] = {57, 60, 64};
    const int settle = static_cast<int>(0.3 * kSr);
    constexpr int32 kTriggerBlock = 128;

    auto startPoly = [&](TransitionFixture& fix) {
        fix.processor.testInjectAnalysis(makeSteadyAnalysis(220.0f, 600));
        fix.params.addChange(Innexus::kVoiceModeId, 0.5); // 4 voices
        fix.render(kMaxBlock);
        for (int n : kNotes)
            fix.events.addNoteOn(static_cast<int16>(n), 1.0f);
        fix.render(kMaxBlock);
        fix.renderSamples(settle);
        REQUIRE(countActive(fix.processor) == 3);
    };

    SECTION("source switch")
    {
        TransitionFixture fix;
        startPoly(fix);
        fix.params.addChange(Innexus::kInputSourceId, 1.0);
        fix.render(kTriggerBlock);
        REQUIRE(fix.processor.getSourceCrossfadeSamplesRemaining() > 0);
        CHECK(countActiveInTransition(fix.processor) == 3);
    }

    SECTION("freeze release: every voice crossfades, the live banks stay sample-aligned")
    {
        TransitionFixture withFreeze;
        TransitionFixture plain; // same frames, never frozen: no transition at all
        startPoly(withFreeze);
        startPoly(plain);

        withFreeze.params.addChange(Innexus::kFreezeId, 1.0);
        withFreeze.render(kTriggerBlock);
        plain.render(kTriggerBlock);
        withFreeze.renderSamples(static_cast<int>(0.1 * kSr));
        plain.renderSamples(static_cast<int>(0.1 * kSr));

        withFreeze.params.addChange(Innexus::kFreezeId, 0.0);
        withFreeze.render(kTriggerBlock);
        plain.render(kTriggerBlock);
        REQUIRE(withFreeze.processor.getManualFreezeRecoverySamplesRemaining() > 0);
        CHECK(countActiveInTransition(withFreeze.processor) == 3);

        // Past the 10 ms transition, then compare.
        withFreeze.renderSamples(static_cast<int>(0.05 * kSr));
        plain.renderSamples(static_cast<int>(0.05 * kSr));
        REQUIRE(withFreeze.processor.getManualFreezeRecoverySamplesRemaining() == 0);
        const std::size_t from = withFreeze.rendered.size();
        withFreeze.renderSamples(4096);
        plain.renderSamples(4096);
        REQUIRE(withFreeze.rendered.size() == plain.rendered.size());
        double maxDiff = 0.0;
        double peak = 0.0;
        for (std::size_t s = from; s < withFreeze.rendered.size(); ++s)
        {
            maxDiff = std::max(maxDiff, static_cast<double>(
                std::abs(withFreeze.rendered[s] - plain.rendered[s])));
            peak = std::max(peak, static_cast<double>(std::abs(plain.rendered[s])));
        }
        INFO("max |freeze-released - never-frozen| after the transition: " << maxDiff
             << " (peak " << peak << ")");
        REQUIRE(peak > 1e-3);
        REQUIRE(maxDiff <= 1e-6);
    }
}

}} // namespace KRATE_UNITY_ID
