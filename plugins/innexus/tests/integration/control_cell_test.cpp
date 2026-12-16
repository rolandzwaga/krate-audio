// ==============================================================================
// Innexus block-rate landing 2 (T3.31): the per-call control work on the reference cell
// ==============================================================================
// specs/block-rate-audit/tasks/T3.31.md. The control work Innexus did once per process() call (the harmonic-physics
// and morph smoother advances, the frozen-frame morph load, the spectral decay step) runs once per reference cell
// (ControlClock::referenceTime(512, fs)), and master gain is smoothed per sample. Every event and parameter point of
// these cases sits at an absolute sample that is a multiple of 2048, so the call-start delivery of landing 1 lands on
// the same sample in every partition: only the defects of this task can make two partitions differ.
//
//   Innexus_SpectralDecayIsTimeBased          BR-052: the decay was keyed to maxSamplesPerBlock, stepped per call
//   Innexus_FrozenMorphIsBlockInvariant       BR-186: morph smoother and frozen-frame load once per call
//   Innexus_PhysicsSmoothersAreBlockInvariant BR-186: physics smoothers advanced once per call by its length
//   Innexus_MasterGainStepIsSmoothed          BR-056: master gain read once per call, applied raw
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"

#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Steinberg::int32;
using Steinberg::Vst::ParamID;

struct CellParamPoint {
    std::int64_t sample = 0;  ///< absolute sample (a multiple of 2048: a call start in every partition used here)
    ParamID id = 0;
    double value = 0.0;
};

struct CellRenderSpec {
    double fs = 44100.0;
    int32 maxBlock = 512;
    int32 block = 512;
    std::int64_t total = 0;
    Steinberg::int16 note = 69;
    bool sampleAnalysis = true;                         ///< inject the synthetic analysis (sample mode)
    int hopSamples = 512;                               ///< the analysis hop: a frame load every hopSamples
    std::function<float(std::int64_t)> sidechain;       ///< mono sidechain input per absolute sample (empty: none)
    std::vector<CellParamPoint> points;
};

struct CellRender {
    std::vector<float> left;
    std::vector<float> right;
};

/// A harmonic analysis with residual frames: 4 partials of 440 Hz whose levels move from frame to frame, so a frame
/// load at another sample is audible; one frame per hopSamples, enough frames for one second.
Innexus::SampleAnalysis* makeCellTestAnalysis(int hopSamples) {
    const int kFrames = 44100 / hopSamples + 16;
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->sampleRate = 44100.0f;
    analysis->hopTimeSec = static_cast<float>(hopSamples) / 44100.0f;
    analysis->analysisFFTSize = 1024;
    analysis->analysisHopSize = 256;
    for (int f = 0; f < kFrames; ++f) {
        Krate::DSP::HarmonicFrame frame{};
        frame.f0 = 440.0f;
        frame.f0Confidence = 0.9f;
        frame.numPartials = 4;
        frame.globalAmplitude = 0.5f;
        for (int p = 0; p < 4; ++p) {
            auto& partial = frame.partials[static_cast<std::size_t>(p)];
            const double move = 1.0 + 0.3 * std::sin(0.07 * f + 0.9 * p);
            partial.harmonicIndex = p + 1;
            partial.frequency = 440.0f * static_cast<float>(p + 1);
            partial.amplitude = static_cast<float>(0.5 / (p + 1) * move);
            partial.relativeFrequency = static_cast<float>(p + 1);
            partial.stability = 1.0f;
            partial.age = 10;
        }
        analysis->frames.push_back(frame);

        Krate::DSP::ResidualFrame residual{};
        residual.totalEnergy = 0.05f;
        for (std::size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            residual.bandEnergies[b] = 0.003f * (1.0f + 0.5f * static_cast<float>(std::sin(0.05 * f + 0.3 * b)));
        residual.transientFlag = f % 40 == 0;
        analysis->residualFrames.push_back(residual);
    }
    analysis->totalFrames = analysis->frames.size();
    analysis->filePath = "control_cell_test.wav";
    return analysis;
}

/// Renders spec.total samples in calls of spec.block (the last one shorter): the note at sample 0, each parameter
/// point at the start of the call that holds it.
CellRender renderCells(const CellRenderSpec& spec) {
    auto proc = std::make_unique<Innexus::Processor>();
    REQUIRE(proc->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{Steinberg::Vst::kRealtime, Steinberg::Vst::kSample32, spec.maxBlock, spec.fs};
    REQUIRE(proc->setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc->setActive(true) == Steinberg::kResultOk);
    if (spec.sampleAnalysis)
        proc->testInjectAnalysis(makeCellTestAnalysis(spec.hopSamples));

    CellRender out;
    out.left.assign(static_cast<std::size_t>(spec.total), 0.0f);
    out.right.assign(static_cast<std::size_t>(spec.total), 0.0f);
    std::vector<float> sc(static_cast<std::size_t>(std::max(spec.block, 1)), 0.0f);

    Krate::Test::EventListNoteIdEqPitch events;
    Krate::Test::ParameterChanges params;
    std::int64_t pos = 0;
    while (pos < spec.total) {
        const auto n = static_cast<int32>(std::min<std::int64_t>(spec.block, spec.total - pos));
        events.clear();
        params.clear();
        if (pos == 0)
            events.addNoteOn(spec.note, 0.8f);
        for (const auto& p : spec.points) {
            if (p.sample >= pos && p.sample < pos + n) {
                INFO("a point lands on a call start in every partition of these cases");
                REQUIRE(p.sample == pos);
                params.addChange(p.id, p.value);
            }
        }

        float* outs[2] = {out.left.data() + pos, out.right.data() + pos};
        Steinberg::Vst::AudioBusBuffers outBus{};
        outBus.numChannels = 2;
        outBus.channelBuffers32 = outs;

        Steinberg::Vst::AudioBusBuffers inBus{};
        float* ins[2] = {sc.data(), sc.data()};
        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = n;
        data.numOutputs = 1;
        data.outputs = &outBus;
        if (spec.sidechain) {
            for (int32 s = 0; s < n; ++s)
                sc[static_cast<std::size_t>(s)] = spec.sidechain(pos + s);
            inBus.numChannels = 2;
            inBus.channelBuffers32 = ins;
            data.numInputs = 1;
            data.inputs = &inBus;
        }
        data.inputEvents = &events;
        data.inputParameterChanges = &params;
        REQUIRE(proc->process(data) == Steinberg::kResultOk);
        pos += n;
    }

    proc->setActive(false);
    proc->terminate();
    return out;
}

float peakOf(const CellRender& r) {
    float peak = 0.0f;
    for (std::size_t i = 0; i < r.left.size(); ++i)
        peak = std::max({peak, std::abs(r.left[i]), std::abs(r.right[i])});
    return peak;
}

float maxDifference(const CellRender& a, const CellRender& b) {
    REQUIRE(a.left.size() == b.left.size());
    float diff = 0.0f;
    for (std::size_t i = 0; i < a.left.size(); ++i)
        diff = std::max({diff, std::abs(a.left[i] - b.left[i]), std::abs(a.right[i] - b.right[i])});
    return diff;
}

double rmsDb(const std::vector<float>& x, std::int64_t from, std::int64_t to) {
    double sum = 0.0;
    for (std::int64_t i = from; i < to; ++i)
        sum += static_cast<double>(x[static_cast<std::size_t>(i)]) * x[static_cast<std::size_t>(i)];
    const double rms = std::sqrt(sum / static_cast<double>(to - from));
    return 20.0 * std::log10(std::max(rms, 1e-12));
}

/// The level of one frequency over a Hann window [from, from + len): a single DFT bin, in dB.
double toneLevelDb(const std::vector<float>& x, std::int64_t from, std::int64_t len, double hz, double fs) {
    double re = 0.0;
    double im = 0.0;
    double wsum = 0.0;
    for (std::int64_t i = 0; i < len; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(len));
        const double ph = 2.0 * std::numbers::pi * hz * static_cast<double>(from + i) / fs;
        const double v = w * x[static_cast<std::size_t>(from + i)];
        re += v * std::cos(ph);
        im -= v * std::sin(ph);
        wsum += w;
    }
    const double amp = 2.0 * std::sqrt(re * re + im * im) / wsum;
    return 20.0 * std::log10(std::max(amp, 1e-12));
}

/// Null of each render against the 512-sample one at 1e-4 x its peak.
void requireNullsAgainst512(const CellRenderSpec& base) {
    CellRenderSpec ref = base;
    ref.block = 512;
    const CellRender r512 = renderCells(ref);
    const float peak = peakOf(r512);
    REQUIRE(peak > 0.01f);
    for (const int32 block : {64, 2048}) {
        CellRenderSpec spec = base;
        spec.block = block;
        const CellRender r = renderCells(spec);
        const float diff = maxDifference(r, r512);
        INFO("blocks of " << block << ": max |diff| " << diff << " vs peak " << peak << " ("
                          << 20.0 * std::log10(std::max(diff, 1e-20f) / peak) << " dB re peak)");
        CHECK(diff <= 1e-4f * peak);
    }
}

}  // namespace

// BR-052: the spectral decay fades with its documented time constant whatever the host block and declared maximum.
TEST_CASE("Innexus_SpectralDecayIsTimeBased", "[innexus][block-rate][cell]") {
    constexpr double fs = 44100.0;
    const auto toneEnd = static_cast<std::int64_t>(0.8 * fs);
    CellRenderSpec spec;
    spec.fs = fs;
    spec.total = static_cast<std::int64_t>(2.0 * fs);
    spec.note = 55;  // G3: the output fundamental is 196 Hz
    spec.sampleAnalysis = false;
    spec.points = {{0, Innexus::kInputSourceId, 1.0}};  // Sidechain
    spec.sidechain = [toneEnd](std::int64_t i) {
        if (i >= toneEnd) return 0.0f;
        const double t = static_cast<double>(i) / fs;
        const double fade = std::min({1.0, t / 0.005, (static_cast<double>(toneEnd - i) / fs) / 0.005});
        double v = 0.0;
        for (int k = 1; k <= 6; ++k)
            v += std::sin(2.0 * std::numbers::pi * 196.0 * k * t) / k;
        return static_cast<float>(0.2 * fade * v);
    };

    struct Plan {
        int32 maxBlock;
        int32 block;
    };
    const Plan plans[] = {{512, 512}, {8192, 512}, {1024, 128}, {8192, 64}};
    std::vector<CellRender> renders;
    for (const Plan& p : plans) {
        CellRenderSpec s = spec;
        s.maxBlock = p.maxBlock;
        s.block = p.block;
        renders.push_back(renderCells(s));
    }

    // The reference render decays with the documented fundamental tau of 0.6 s: -8.69 dB from 1.0 s to 1.6 s.
    const auto win = static_cast<std::int64_t>(0.05 * fs);
    const double at10 = toneLevelDb(renders[0].left, static_cast<std::int64_t>(1.0 * fs), win, 196.0, fs);
    const double at16 = toneLevelDb(renders[0].left, static_cast<std::int64_t>(1.6 * fs), win, 196.0, fs);
    const double expectedDrop = 20.0 * std::log10(std::exp(-0.6 / 0.6));
    INFO("fundamental at 1.0 s " << at10 << " dB, at 1.6 s " << at16 << " dB, expected drop " << expectedDrop);
    REQUIRE(at10 > -80.0);
    CHECK(std::abs((at16 - at10) - expectedDrop) <= 1.5);

    // About 1 s into the decay every partition and declared maximum sounds as loud as the reference.
    const auto from = static_cast<std::int64_t>(1.75 * fs);
    const auto to = static_cast<std::int64_t>(1.85 * fs);
    const double ref = rmsDb(renders[0].left, from, to);
    REQUIRE(ref > -90.0);
    for (std::size_t k = 1; k < renders.size(); ++k) {
        const double level = rmsDb(renders[k].left, from, to);
        INFO("max " << plans[k].maxBlock << " / blocks " << plans[k].block << ": " << level << " dB vs " << ref
                    << " dB (max 512 / blocks 512)");
        CHECK(std::abs(level - ref) <= 0.5);
    }
}

// BR-186: the morph smoother and the frozen-frame load run on the cell, so the glide is the same at every block size.
TEST_CASE("Innexus_FrozenMorphIsBlockInvariant", "[innexus][block-rate][cell]") {
    CellRenderSpec spec;
    spec.total = 44100;
    spec.points = {{4096, Innexus::kFreezeId, 1.0}, {8192, Innexus::kMorphPositionId, 1.0}};
    requireNullsAgainst512(spec);
}

// BR-186: the harmonic-physics smoothers run on the cell; a frame built mid-block reads the cell's value.
TEST_CASE("Innexus_PhysicsSmoothersAreBlockInvariant", "[innexus][block-rate][cell]") {
    CellRenderSpec spec;
    spec.total = 44100;
    spec.hopSamples = 64;  // frames load inside the glide, in every partition
    spec.points = {{8192, Innexus::kWarmthId, 0.8}, {8192, Innexus::kStabilityId, 0.7}};
    requireNullsAgainst512(spec);
}

// BR-056: a master-gain step glides (OnePoleSmoother, 20 ms) instead of stepping at the block start.
TEST_CASE("Innexus_MasterGainStepIsSmoothed", "[innexus][block-rate][cell]") {
    constexpr double fs = 44100.0;
    constexpr std::int64_t kStep = 8192;
    CellRenderSpec steady;
    steady.total = static_cast<std::int64_t>(0.5 * fs);
    CellRenderSpec stepped = steady;
    stepped.points = {{kStep, Innexus::kMasterGainId, 0.2}};

    const CellRender ref = renderCells(steady);
    const CellRender r = renderCells(stepped);
    REQUIRE(peakOf(ref) < 0.85f);  // below the safety limiter's knee: the gain is all that differs

    const auto maxJump = [&r](std::int64_t from, std::int64_t to) {
        float jump = 0.0f;
        for (std::int64_t i = from; i < to; ++i) {
            const auto k = static_cast<std::size_t>(i);
            jump = std::max({jump, std::abs(r.left[k] - r.left[k - 1]), std::abs(r.right[k] - r.right[k - 1])});
        }
        return jump;
    };
    const float steadyJump = maxJump(4096, kStep);
    const float stepJump = maxJump(kStep, kStep + static_cast<std::int64_t>(0.005 * fs));
    INFO("largest jump in the 5 ms after the step " << stepJump << ", of the steady note before it " << steadyJump);
    REQUIRE(steadyJump > 0.0f);
    CHECK(stepJump < 1.1f * steadyJump);

    // 150 ms after the step the gain is 0.2 within 1 %: the output is 0.2 x the unchanged render.
    const auto from = kStep + static_cast<std::int64_t>(0.15 * fs);
    const auto to = from + static_cast<std::int64_t>(0.05 * fs);
    double num = 0.0;
    double den = 0.0;
    for (std::int64_t i = from; i < to; ++i) {
        const auto k = static_cast<std::size_t>(i);
        num += static_cast<double>(r.left[k]) * ref.left[k];
        den += static_cast<double>(ref.left[k]) * ref.left[k];
    }
    REQUIRE(den > 0.0);
    const double gain = num / den;
    INFO("gain 150 ms after the step: " << gain);
    CHECK(std::abs(gain - 0.2) <= 0.002);
}

}} // namespace KRATE_UNITY_ID
