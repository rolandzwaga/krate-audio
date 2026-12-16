// ==============================================================================
// Bow exciter: the ADSR runs at its displayed time (block-rate audit T4.4, BR-060)
// ==============================================================================
// With the Bow exciter and ADSR Amount above 0 the voice loop advanced the ADSR
// twice per sample (once to feed the bow, once for the gain stage), so every
// segment ran at double speed. The attack must leave its stage after the
// displayed time, within max(2 %, 1 ms), at 44.1 and 96 kHz. The Residual
// exciter (one advance per sample) is the control.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"

#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/processors/harmonic_types.h>

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "vst_event_list.h"
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32 kBowAdsrBlock = 32;

Innexus::SampleAnalysis* makeBowAdsrAnalysis()
{
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->sampleRate = 44100.0f;
    analysis->hopTimeSec = 512.0f / 44100.0f;
    constexpr float kF0 = 220.0f;
    for (int f = 0; f < 400; ++f)
    {
        Krate::DSP::HarmonicFrame frame{};
        frame.f0 = kF0;
        frame.f0Confidence = 0.9f;
        frame.numPartials = 4;
        frame.globalAmplitude = 0.5f;
        for (int p = 0; p < 4; ++p)
        {
            auto& partial = frame.partials[static_cast<size_t>(p)];
            partial.harmonicIndex = p + 1;
            partial.frequency = kF0 * static_cast<float>(p + 1);
            partial.amplitude = 0.5f / static_cast<float>(p + 1);
            partial.relativeFrequency = static_cast<float>(p + 1);
            partial.stability = 1.0f;
            partial.age = 10;
        }
        analysis->frames.push_back(frame);
    }
    analysis->totalFrames = analysis->frames.size();
    analysis->filePath = "bow_adsr_time.wav";
    return analysis;
}

void renderBlock(Innexus::Processor& proc, IEventList* events,
                 IParameterChanges* params)
{
    std::vector<float> outL(static_cast<size_t>(kBowAdsrBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBowAdsrBlock), 0.0f);
    float* outBuffers[2] = {outL.data(), outR.data()};
    AudioBusBuffers outBus{};
    outBus.numChannels = 2;
    outBus.channelBuffers32 = outBuffers;
    ProcessData data{};
    data.numSamples = kBowAdsrBlock;
    data.numOutputs = 1;
    data.outputs = &outBus;
    data.inputEvents = events;
    data.inputParameterChanges = params;
    proc.process(data);
}

/// Plays one note with Attack 200 ms and returns the number of samples after the
/// note-on at which the ADSR stage has left Attack (measured at block ends), or -1.
long long measureAttackSamples(double sampleRate, double exciterNorm)
{
    Innexus::Processor proc;
    proc.initialize(nullptr);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = 512;
    setup.sampleRate = sampleRate;
    proc.setupProcessing(setup);
    proc.setActive(true);
    proc.testInjectAnalysis(makeBowAdsrAnalysis());

    Krate::Test::ParameterChanges params;
    params.addParam(Innexus::kPhysModelMixId, 1.0);
    params.addParam(Innexus::kExciterTypeId, exciterNorm);
    params.addParam(Innexus::kResonanceTypeId, 0.0); // Modal
    params.addParam(Innexus::kAdsrAmountId, 1.0);
    params.addParam(Innexus::kAdsrAttackId,
                    std::log(200.0) / std::log(5000.0)); // 200 ms
    params.addParam(Innexus::kAdsrDecayId, 1.0);         // 5000 ms
    params.addParam(Innexus::kAdsrSustainId, 1.0);
    params.addParam(Innexus::kAdsrTimeScaleId,
                    (1.0 - 0.25) / (4.0 - 0.25)); // 1.0
    params.addParam(Innexus::kAdsrAttackCurveId, 0.5);  // curve 0
    params.addParam(Innexus::kAdsrDecayCurveId, 0.5);   // curve 0
    params.addParam(Innexus::kAdsrReleaseCurveId, 0.5); // curve 0
    renderBlock(proc, nullptr, &params);

    // Lead-in: let the reference-cell tick apply the ADSR times before the note.
    for (int b = 0; b < 8192 / kBowAdsrBlock; ++b)
        renderBlock(proc, nullptr, nullptr);

    Krate::Test::EventListNoteIdEqPitch events;
    events.addNoteOn(57, 0.8f, 0);
    renderBlock(proc, &events, nullptr);
    REQUIRE(proc.getAdsrStage() == static_cast<int>(Krate::DSP::ADSRStage::Attack));

    const auto expected = static_cast<long long>(std::llround(0.2 * sampleRate));
    long long rendered = kBowAdsrBlock;
    while (rendered < 2 * expected)
    {
        renderBlock(proc, nullptr, nullptr);
        rendered += kBowAdsrBlock;
        if (proc.getAdsrStage() != static_cast<int>(Krate::DSP::ADSRStage::Attack))
        {
            // Attack peaks at 1.0 and the decay (5000 ms toward sustain 1.0) holds it.
            CHECK(proc.getAdsrEnvelopeOutput() > 0.99f);
            return rendered;
        }
    }
    return -1;
}

void checkAttackTime(double sampleRate, double exciterNorm)
{
    const double expected = 0.2 * sampleRate;
    const double tolerance = std::max(0.02 * expected, 0.001 * sampleRate);
    const long long measured = measureAttackSamples(sampleRate, exciterNorm);
    INFO("sampleRate " << sampleRate << " exciter " << exciterNorm
         << ": attack left after " << measured << " samples, expected "
         << expected << " +/- " << tolerance << " (block " << kBowAdsrBlock << ")");
    REQUIRE(measured > 0);
    // The stage change is read at block ends: allow one block of read latency.
    CHECK(static_cast<double>(measured) >= expected - tolerance);
    CHECK(static_cast<double>(measured) <= expected + tolerance + kBowAdsrBlock);
}

} // namespace

TEST_CASE("Innexus_BowAdsrAttackMatchesDisplayedTime", "[innexus][adsr][bow]")
{
    SECTION("Bow exciter")
    {
        checkAttackTime(44100.0, 1.0);
        checkAttackTime(96000.0, 1.0);
    }
    SECTION("Residual exciter (control)")
    {
        checkAttackTime(44100.0, 0.0);
        checkAttackTime(96000.0, 0.0);
    }
}

}} // namespace KRATE_UNITY_ID
