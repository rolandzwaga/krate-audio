// =============================================================================
// Exciter Type Switching Test (Spec 130, Phase 10 T109)
// =============================================================================
// Verifies that switching from ExciterType::Impact to ExciterType::Bow
// mid-note does not crash and the voice remains in a valid state.

#include "processor/innexus_voice.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "vst_param_changes.h"

#include <krate/dsp/processors/bow_exciter.h>
#include <krate/dsp/processors/impact_exciter.h>

#include <catch2/catch_test_macros.hpp>

#include "public.sdk/source/common/memorystream.h"

#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Switching Impact to Bow mid-note does not crash",
          "[innexus][voice][bow][exciter_switch]")
{
    Innexus::InnexusVoice voice;
    voice.prepare(44100.0, 0);

    // Start with Impact exciter active
    voice.active = true;
    voice.midiNote = 57; // A3
    voice.velocityGain = 0.8f;
    voice.impactExciter.trigger(0.8f, 0.5f, 0.3f, 0.0f, 0.13f, 220.0f);

    // Process a few samples with Impact exciter (transient burst -- may finish quickly)
    for (int i = 0; i < 100; ++i) {
        float fbVel = voice.waveguideString.getFeedbackVelocity();
        float excitation = voice.impactExciter.process(fbVel);
        (void)excitation; // We're just checking it doesn't crash
    }

    // Now switch to Bow exciter mid-note (simulating parameter change)
    voice.bowExciter.setPressure(0.3f);
    voice.bowExciter.setSpeed(0.5f);
    voice.bowExciter.setPosition(0.13f);
    voice.bowExciter.trigger(0.8f);

    // Process a few samples with Bow exciter
    // The voice should remain valid - no crash, no undefined state
    bool hasOutput = false;
    for (int i = 0; i < 500; ++i) {
        float fbVel = voice.waveguideString.getFeedbackVelocity();
        voice.bowExciter.setEnvelopeValue(1.0f);
        float excitation = voice.bowExciter.process(fbVel);
        if (excitation != 0.0f)
            hasOutput = true;
    }

    // Bow exciter should be active and producing output
    REQUIRE(voice.bowExciter.isActive());
    REQUIRE(hasOutput);

    // Voice should still be valid
    REQUIRE(voice.active);
    REQUIRE(voice.midiNote == 57);
}

TEST_CASE("Switching Bow to Impact mid-note does not crash",
          "[innexus][voice][bow][exciter_switch]")
{
    Innexus::InnexusVoice voice;
    voice.prepare(44100.0, 0);

    // Start with Bow exciter active
    voice.active = true;
    voice.midiNote = 57;
    voice.velocityGain = 0.8f;
    voice.bowExciter.setPressure(0.3f);
    voice.bowExciter.setSpeed(0.5f);
    voice.bowExciter.setPosition(0.13f);
    voice.bowExciter.trigger(0.8f);

    // Process a few samples with Bow exciter
    for (int i = 0; i < 100; ++i) {
        voice.bowExciter.setEnvelopeValue(1.0f);
        float excitation = voice.bowExciter.process(0.0f);
        (void)excitation;
    }

    REQUIRE(voice.bowExciter.isActive());

    // Switch to Impact exciter mid-note
    voice.impactExciter.trigger(0.8f, 0.5f, 0.3f, 0.0f, 0.13f, 220.0f);

    // Process samples with Impact exciter - should not crash
    for (int i = 0; i < 500; ++i) {
        float fbVel = voice.waveguideString.getFeedbackVelocity();
        float excitation = voice.impactExciter.process(fbVel);
        (void)excitation;
    }

    // Voice should remain valid
    REQUIRE(voice.active);
    REQUIRE(voice.midiNote == 57);
}

// =============================================================================
// Bow Oversampling from saved state (block-rate audit T9.28)
// =============================================================================
// The parameter path applies the switch to every voice's bow; the state path
// (host load, preset load) used to store only the atomic, so a saved
// Bow Oversampling = on played the 1x bow after every load.

namespace {

std::unique_ptr<Innexus::Processor> makeBowOsProcessor()
{
    auto proc = std::make_unique<Innexus::Processor>();
    proc->initialize(nullptr);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.maxSamplesPerBlock = 128;
    setup.sampleRate = 44100.0;
    proc->setupProcessing(setup);
    proc->setActive(true);
    return proc;
}

void sendBowOsParam(Innexus::Processor& proc, double value)
{
    std::vector<float> outL(128, 0.0f);
    std::vector<float> outR(128, 0.0f);
    Krate::Test::ParameterChanges changes;
    changes.addChange(Innexus::kBowOversamplingId, value);
    Steinberg::Vst::ProcessData data{};
    data.numSamples = 128;
    data.numOutputs = 1;
    data.inputParameterChanges = &changes;
    Steinberg::Vst::AudioBusBuffers outBus{};
    outBus.numChannels = 2;
    float* channels[2] = {outL.data(), outR.data()};
    outBus.channelBuffers32 = channels;
    data.outputs = &outBus;
    proc.process(data);
}

} // namespace

TEST_CASE("Bow Oversampling saved in state reaches every voice's bow exciter",
          "[innexus][voice][bow][oversampling][state][block-rate]")
{
    auto saver = makeBowOsProcessor();
    sendBowOsParam(*saver, 1.0);
    REQUIRE(saver->testVoiceBowOversampling(0));

    Steinberg::MemoryStream saved;
    REQUIRE(saver->getState(&saved) == Steinberg::kResultOk);

    SECTION("state with the switch on enables the 2x bow on all voices")
    {
        auto loader = makeBowOsProcessor();
        REQUIRE_FALSE(loader->testVoiceBowOversampling(0));

        saved.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        REQUIRE(loader->setState(&saved) == Steinberg::kResultOk);
        // The processor is active: the audio thread applies the switch at its next process call (BR-129); a flush is one
        Steinberg::Vst::ProcessData flush{};
        REQUIRE(loader->process(flush) == Steinberg::kResultOk);

        for (size_t v = 0; v < 8; ++v)
            REQUIRE(loader->testVoiceBowOversampling(v));
    }

    SECTION("state with the switch off clears a 2x bow")
    {
        auto off = makeBowOsProcessor();
        Steinberg::MemoryStream offState;
        REQUIRE(off->getState(&offState) == Steinberg::kResultOk);

        auto loader = makeBowOsProcessor();
        sendBowOsParam(*loader, 1.0);
        REQUIRE(loader->testVoiceBowOversampling(0));

        offState.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        REQUIRE(loader->setState(&offState) == Steinberg::kResultOk);
        // The processor is active: the audio thread applies the switch at its next process call (BR-129); a flush is one
        Steinberg::Vst::ProcessData flush{};
        REQUIRE(loader->process(flush) == Steinberg::kResultOk);
        for (size_t v = 0; v < 8; ++v)
            REQUIRE_FALSE(loader->testVoiceBowOversampling(v));
    }
}

}} // namespace KRATE_UNITY_ID
