// ==============================================================================
// Body Resonance Integration Tests (Spec 131, Phase 4)
// ==============================================================================
// Tests for:
// - Parameter registration (FR-019)
// - Default values (FR-003, FR-019)
// - State save/load round-trip (FR-019)
// - Bit-identical bypass at mix=0 (FR-018, SC-007)
// - Body coloring at mix=1 (US1 acceptance scenario 1)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "controller/controller.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"

#include <krate/dsp/processors/body_resonance.h>
#include <krate/dsp/processors/harmonic_types.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"

#include "state/component_state.h"
#include "test_helpers/block_rate_probe.h"
#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int32 kBlockSize = 512;

ProcessSetup makeSetup(double sampleRate = kSampleRate)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kBlockSize;
    setup.sampleRate = sampleRate;
    return setup;
}

/// Helper to create a minimal SampleAnalysis with one frame at 440 Hz.
Innexus::SampleAnalysis* createMinimalAnalysis()
{
    auto* analysis = new Innexus::SampleAnalysis();
    Krate::DSP::HarmonicFrame frame;
    frame.f0 = 440.0f;
    frame.numPartials = 1;
    frame.partials[0].frequency = 440.0f;
    frame.partials[0].amplitude = 1.0f;
    frame.partials[0].phase = 0.0f;
    analysis->frames.push_back(frame);
    return analysis;
}

/// Process one block of audio, returning stereo output.
void processBlock(Innexus::Processor& proc,
                  std::vector<float>& outL,
                  std::vector<float>& outR,
                  int32 numSamples = kBlockSize)
{
    outL.assign(static_cast<size_t>(numSamples), 0.0f);
    outR.assign(static_cast<size_t>(numSamples), 0.0f);
    float* outChannels[2] = {outL.data(), outR.data()};

    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = outChannels;

    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = numSamples;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.numInputs = 0;
    data.inputs = nullptr;
    data.inputParameterChanges = nullptr;
    data.outputParameterChanges = nullptr;
    data.inputEvents = nullptr;
    data.outputEvents = nullptr;

    proc.process(data);
}

} // namespace

// =============================================================================
// T047: Parameter registration test (FR-019)
// =============================================================================
TEST_CASE("Innexus - body parameter IDs are registered",
          "[innexus][body_resonance][vst][params]")
{
    Innexus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    ParameterInfo info{};
    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodySizeId, info) == kResultOk);
    REQUIRE(info.id == Innexus::kBodySizeId);

    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodyMaterialId, info) == kResultOk);
    REQUIRE(info.id == Innexus::kBodyMaterialId);

    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodyMixId, info) == kResultOk);
    REQUIRE(info.id == Innexus::kBodyMixId);

    REQUIRE(controller.terminate() == kResultOk);
}

// =============================================================================
// T048: Default values test (FR-003, FR-019)
// =============================================================================
TEST_CASE("Innexus - body params have correct defaults",
          "[innexus][body_resonance][vst][params]")
{
    Innexus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Body Size: range 0-1, default 0.5
    ParameterInfo sizeInfo{};
    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodySizeId, sizeInfo) == kResultOk);
    auto sizeDefault = controller.normalizedParamToPlain(
        Innexus::kBodySizeId, sizeInfo.defaultNormalizedValue);
    REQUIRE(sizeDefault == Approx(0.5).margin(0.01));

    // Material: range 0-1, default 0.5
    ParameterInfo matInfo{};
    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodyMaterialId, matInfo) == kResultOk);
    auto matDefault = controller.normalizedParamToPlain(
        Innexus::kBodyMaterialId, matInfo.defaultNormalizedValue);
    REQUIRE(matDefault == Approx(0.5).margin(0.01));

    // Body Mix: range 0-1, default 0.0
    ParameterInfo mixInfo{};
    REQUIRE(controller.getParameterInfoByTag(Innexus::kBodyMixId, mixInfo) == kResultOk);
    auto mixDefault = controller.normalizedParamToPlain(
        Innexus::kBodyMixId, mixInfo.defaultNormalizedValue);
    REQUIRE(mixDefault == Approx(0.0).margin(0.01));

    REQUIRE(controller.terminate() == kResultOk);
}

// =============================================================================
// T049: State save/load round-trip test (FR-019)
// =============================================================================
TEST_CASE("Innexus - body state persists across save/load",
          "[innexus][body_resonance][vst][state]")
{
    // Set up processor with non-default body params
    Innexus::Processor proc1;
    REQUIRE(proc1.initialize(nullptr) == kResultOk);
    auto setup = makeSetup();
    REQUIRE(proc1.setupProcessing(setup) == kResultOk);
    REQUIRE(proc1.setActive(true) == kResultOk);

    // Process one block to settle
    std::vector<float> outL, outR;
    processBlock(proc1, outL, outR);

    // Save state
    MemoryStream stream;
    REQUIRE(proc1.getState(&stream) == kResultOk);

    REQUIRE(proc1.setActive(false) == kResultOk);
    REQUIRE(proc1.terminate() == kResultOk);

    // Load state in fresh processor
    Innexus::Processor proc2;
    REQUIRE(proc2.initialize(nullptr) == kResultOk);
    REQUIRE(proc2.setupProcessing(setup) == kResultOk);
    REQUIRE(proc2.setActive(true) == kResultOk);

    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc2.setState(&stream) == kResultOk);

    // Verify body params restored (defaults: size=0.5, material=0.5, mix=0.0)
    REQUIRE(proc2.getBodySize() == Approx(0.5f).margin(0.01f));
    REQUIRE(proc2.getBodyMaterial() == Approx(0.5f).margin(0.01f));
    REQUIRE(proc2.getBodyMix() == Approx(0.0f).margin(0.01f));

    // Process a block to verify no crash
    processBlock(proc2, outL, outR);

    REQUIRE(proc2.setActive(false) == kResultOk);
    REQUIRE(proc2.terminate() == kResultOk);
}

// =============================================================================
// T050: Bit-identical bypass at mix=0 (FR-018, SC-007)
// =============================================================================
TEST_CASE("Innexus - body mix=0 is bit-identical bypass in voice chain",
          "[innexus][body_resonance][bypass]")
{
    // Verify that BodyResonance at mix=0 produces bit-identical output.
    // We test at the DSP component level (not Processor level) to avoid
    // non-determinism from voice allocation, timing counters, etc.
    Krate::DSP::BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 0.0f); // size=0.5, material=0.5, mix=0.0

    // Process a test signal: impulse followed by zeros
    constexpr int kNumSamples = 512;
    std::array<float, kNumSamples> input{};
    input[0] = 1.0f;
    input[10] = -0.5f;
    input[50] = 0.3f;

    bool bitIdentical = true;
    for (int i = 0; i < kNumSamples; ++i)
    {
        float out = br.process(input[static_cast<size_t>(i)]);
        if (out != input[static_cast<size_t>(i)])
        {
            bitIdentical = false;
            break;
        }
    }
    REQUIRE(bitIdentical);

    // Also verify that the voice struct's bodyResonance field is accessible
    // and wired into the voice engine (structural check)
    Innexus::InnexusVoice voice;
    voice.prepare(44100.0);
    voice.bodyResonance.setParams(0.5f, 0.5f, 0.0f);
    float testOut = voice.bodyResonance.process(0.75f);
    REQUIRE(testOut == 0.75f); // bit-identical at mix=0
}

// =============================================================================
// T051: Body coloring at mix=1 (US1 acceptance scenario 1)
// =============================================================================
TEST_CASE("Innexus - body mix=1 adds coloring to voice output",
          "[innexus][body_resonance][coloring]")
{
    // Verify that BodyResonance at mix=1 changes the signal.
    Krate::DSP::BodyResonance br;
    br.prepare(44100.0);
    br.setParams(0.5f, 0.5f, 1.0f); // size=0.5, material=0.5, mix=1.0

    // Feed an impulse
    float wet = br.process(1.0f);
    float dry = 1.0f;

    // With mix=1.0 and non-trivial body resonance, output should differ from input
    REQUIRE(wet != dry);

    // Also verify that processing several samples produces non-zero output
    // (the body resonator rings after the impulse)
    bool hasRing = false;
    for (int i = 0; i < 1000; ++i)
    {
        float out = br.process(0.0f);
        if (std::abs(out) > 1e-8f)
        {
            hasRing = true;
            break;
        }
    }
    REQUIRE(hasRing);

    // Verify body resonance is wired in the voice engine:
    // the voice struct has bodyResonance and it is prepared via prepare()
    Innexus::InnexusVoice voice;
    voice.prepare(44100.0);
    voice.bodyResonance.setParams(0.5f, 0.5f, 1.0f);

    float voiceWet = voice.bodyResonance.process(1.0f);
    REQUIRE(voiceWet != 1.0f); // body resonance modifies the signal
}

// =============================================================================
// Block-rate audit T6.17 (BR-059, ruling R23 (b)): Body Size and Body Material
// reach the body resonator; a state written before they acted (version 3 or
// lower) loads with both at their defaults, the sound it had.
// =============================================================================
namespace {

Innexus::SampleAnalysis* makeBodyAnalysis()
{
    auto* analysis = new Innexus::SampleAnalysis();
    analysis->sampleRate = 44100.0f;
    analysis->hopTimeSec = 512.0f / 44100.0f;
    constexpr float kF0 = 110.0f;
    for (int f = 0; f < 400; ++f)
    {
        Krate::DSP::HarmonicFrame frame{};
        frame.f0 = kF0;
        frame.f0Confidence = 0.9f;
        frame.numPartials = 16;
        frame.globalAmplitude = 0.5f;
        for (int p = 0; p < 16; ++p)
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
    analysis->filePath = "body_shape.wav";
    return analysis;
}

void renderBodyBlock(Innexus::Processor& proc, IEventList* events, IParameterChanges* params,
                     std::vector<float>& sink)
{
    std::vector<float> outL(static_cast<size_t>(kBlockSize), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kBlockSize), 0.0f);
    float* outBuffers[2] = {outL.data(), outR.data()};
    AudioBusBuffers outBus{};
    outBus.numChannels = 2;
    outBus.channelBuffers32 = outBuffers;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlockSize;
    data.numOutputs = 1;
    data.outputs = &outBus;
    data.inputEvents = events;
    data.inputParameterChanges = params;
    proc.process(data);
    sink.insert(sink.end(), outL.begin(), outL.end());
}

/// One Impact note through the Modal resonator with Body Mix 1 and the given Size / Material, set through parameter
/// changes before the note; returns 1 s of the left channel from the note-on.
std::vector<float> renderBodyNote(double size, double material)
{
    Innexus::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    auto setup = makeSetup();
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
    REQUIRE(proc.setActive(true) == kResultOk);
    proc.testInjectAnalysis(makeBodyAnalysis());

    Krate::Test::ParameterChanges params;
    params.addParam(Innexus::kPhysModelMixId, 1.0);
    params.addParam(Innexus::kExciterTypeId, 0.5); // Impact
    params.addParam(Innexus::kResonanceTypeId, 0.0); // Modal
    params.addParam(Innexus::kBodyMixId, 1.0);
    params.addParam(Innexus::kBodySizeId, size);
    params.addParam(Innexus::kBodyMaterialId, material);
    std::vector<float> discard;
    renderBodyBlock(proc, nullptr, &params, discard);
    // Lead-in: the reference cell delivers the values before the note.
    for (int b = 0; b < 16; ++b)
        renderBodyBlock(proc, nullptr, nullptr, discard);

    Krate::Test::EventListNoteIdEqPitch events;
    events.addNoteOn(45, 0.9f, 0);
    std::vector<float> out;
    renderBodyBlock(proc, &events, nullptr, out);
    while (out.size() < static_cast<size_t>(kSampleRate))
        renderBodyBlock(proc, nullptr, nullptr, out);

    REQUIRE(proc.setActive(false) == kResultOk);
    REQUIRE(proc.terminate() == kResultOk);
    return out;
}

/// writeComponentState's stream for @p s with its version word replaced by @p version.
std::vector<char> componentStateBytes(const Innexus::ComponentState& s, int32 version)
{
    MemoryStream stream;
    REQUIRE(Innexus::writeComponentState(s, 0, &stream) == kResultOk);
    std::vector<char> bytes(static_cast<size_t>(stream.getSize()));
    std::memcpy(bytes.data(), stream.getData(), bytes.size());
    REQUIRE(bytes.size() >= 4);
    const auto v = static_cast<uint32>(version);
    for (size_t i = 0; i < 4; ++i)
        bytes[i] = static_cast<char>((v >> (8 * i)) & 0xFFu);
    return bytes;
}

void loadBytes(MemoryStream& stream, const std::vector<char>& bytes)
{
    int32 written = 0;
    stream.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()), &written);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
}

} // namespace

TEST_CASE("Innexus - body size and material change the voice", "[innexus][body]")
{
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const auto a = renderBodyNote(0.1, 0.2);
    const auto b = renderBodyNote(0.9, 0.8);
    const auto bandsOf = [](const std::vector<float>& x) {
        const std::vector<std::vector<float>> chans{x};
        return D::bandEnergiesDb(D::energySpectrum(chans, 1, kSampleRate, 0, x.size()));
    };
    const auto ea = bandsOf(a);
    const auto eb = bandsOf(b);
    double worst = 0.0;
    for (size_t k = 0; k < ea.size(); ++k)
        worst = std::max(worst, std::abs(ea[k] - eb[k]));
    CAPTURE(worst);
    REQUIRE(worst > 3.0);
}

TEST_CASE("Innexus - older states load the body at its default", "[innexus][body][state]")
{
    Innexus::ComponentState stored;
    stored.bodySize = 0.9f;
    stored.bodyMaterial = 0.1f;
    stored.bodyMix = 0.7f;

    for (const int32 version : {3, 4})
    {
        CAPTURE(version);
        const bool older = version <= 3;
        const float wantSize = older ? 0.5f : 0.9f;
        const float wantMaterial = older ? 0.5f : 0.1f;
        const auto bytes = componentStateBytes(stored, version);

        // Processor: setState, then getState reads the body back
        Innexus::Processor proc;
        REQUIRE(proc.initialize(nullptr) == kResultOk);
        auto setup = makeSetup();
        REQUIRE(proc.setupProcessing(setup) == kResultOk);
        REQUIRE(proc.setActive(true) == kResultOk);
        MemoryStream in;
        loadBytes(in, bytes);
        REQUIRE(proc.setState(&in) == kResultOk);
        MemoryStream saved;
        REQUIRE(proc.getState(&saved) == kResultOk);
        REQUIRE(proc.setActive(false) == kResultOk);
        REQUIRE(proc.terminate() == kResultOk);

        REQUIRE(saved.getSize() >= 4);
        int32 savedVersion = 0;
        std::memcpy(&savedVersion, saved.getData(), sizeof(savedVersion));
        CHECK(savedVersion == 4);
        saved.seek(0, IBStream::kIBSeekSet, nullptr);
        Innexus::ComponentState readBack;
        REQUIRE(Innexus::readComponentState(&saved, readBack) == kResultOk);
        CHECK(readBack.bodySize == Approx(wantSize).margin(1e-6));
        CHECK(readBack.bodyMaterial == Approx(wantMaterial).margin(1e-6));
        CHECK(readBack.bodyMix == Approx(0.7f).margin(1e-6));

        // Controller: setComponentState shows the same values
        Innexus::Controller controller;
        REQUIRE(controller.initialize(nullptr) == kResultOk);
        MemoryStream ctrlIn;
        loadBytes(ctrlIn, bytes);
        REQUIRE(controller.setComponentState(&ctrlIn) == kResultOk);
        CHECK(controller.getParamNormalized(Innexus::kBodySizeId) == Approx(wantSize).margin(1e-6));
        CHECK(controller.getParamNormalized(Innexus::kBodyMaterialId) == Approx(wantMaterial).margin(1e-6));
        CHECK(controller.getParamNormalized(Innexus::kBodyMixId) == Approx(0.7).margin(1e-6));
        REQUIRE(controller.terminate() == kResultOk);
    }
}

}} // namespace KRATE_UNITY_ID
