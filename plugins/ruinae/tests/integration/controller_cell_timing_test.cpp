// ==============================================================================
// Ruinae: controller data at the same 64-sample cell at every block size (BR-034)
// ==============================================================================
// Block-rate audit T3.20 (specs/block-rate-audit/tasks/T3.20.md). Note expression,
// poly pressure and legacy pitch bend never cut the render by themselves (R-006):
// they are stored and applied at the engine's next 64-sample modulation cell, or
// before the next note event, whichever comes first. Before T3.20 a value whose
// cell lay past the end of its host block was applied at the block end instead,
// so where it took effect depended on how the host cut its blocks.
//
// Also here: Processor::policyOf against the controller's parameter list (design
// 2.7 and 5.1): no ID keeps the migration policy BlockStart, and the class of an
// ID follows its registration (stepCount > 0 Discrete, Dice Trigger, the three
// MIDI-mapped controllers Controller, every other ID Continuous).
// ==============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "test_helpers/vst_event_list.h"
#include "test_helpers/vst_param_changes.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstnoteexpression.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSampleRate = 48000.0;
constexpr Steinberg::int32 kMaxBlock = 2048;
constexpr std::size_t kLength = 48000;  // 1 s at 48 kHz

/// One event at an absolute sample of the render.
struct TimedHostEvent {
    std::size_t at = 0;
    Steinberg::Vst::Event event{};
};

Steinberg::Vst::Event noteOnEvent(Steinberg::int16 pitch, float velocity, Steinberg::int32 noteId) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kNoteOnEvent;
    e.noteOn.pitch = pitch;
    e.noteOn.velocity = velocity;
    e.noteOn.noteId = noteId;
    return e;
}

Steinberg::Vst::Event expressionEvent(Steinberg::int32 noteId, Steinberg::Vst::NoteExpressionTypeID type,
                                      double value) {
    Steinberg::Vst::Event e{};
    e.type = Steinberg::Vst::Event::kNoteExpressionValueEvent;
    e.noteExpressionValue.noteId = noteId;
    e.noteExpressionValue.typeId = type;
    e.noteExpressionValue.value = value;
    return e;
}

/// Renders kLength samples of `events` through a fresh Processor in host blocks of `block` samples. The first call
/// carries a small base patch (a saw on OSC A, half master gain, a sustained amp envelope) at offset 0.
std::vector<float> render(const std::vector<TimedHostEvent>& events, std::size_t block) {
    Ruinae::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultTrue);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = kSampleRate;
    setup.maxSamplesPerBlock = kMaxBlock;
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultTrue);
    REQUIRE(proc.setActive(true) == Steinberg::kResultTrue);

    std::vector<float> left(static_cast<std::size_t>(kMaxBlock));
    std::vector<float> right(static_cast<std::size_t>(kMaxBlock));
    float* channels[2] = {left.data(), right.data()};
    Steinberg::Vst::AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;

    std::vector<float> out(kLength * 2, 0.0f);  // interleaved L, R
    for (std::size_t pos = 0; pos < kLength; pos += block) {
        const std::size_t n = std::min(block, kLength - pos);
        Krate::Test::ParameterChanges params;
        if (pos == 0) {
            params.addChange(Ruinae::kMasterGainId, 0.5);
            params.addChange(Ruinae::kOscAWaveformId, 0.25);  // Saw (index 1 of 5)
            params.addChange(Ruinae::kAmpEnvSustainId, 1.0);
        }
        Krate::Test::EventList list;
        for (const auto& te : events) {
            if (te.at >= pos && te.at < pos + n) {
                Steinberg::Vst::Event e = te.event;
                e.sampleOffset = static_cast<Steinberg::int32>(te.at - pos);
                list.addEvent(e);
            }
        }
        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(n);
        data.numOutputs = 1;
        data.outputs = &bus;
        data.inputParameterChanges = &params;
        data.inputEvents = &list;
        REQUIRE(proc.process(data) == Steinberg::kResultTrue);
        for (std::size_t i = 0; i < n; ++i) {
            out[2 * (pos + i)] = left[i];
            out[2 * (pos + i) + 1] = right[i];
        }
    }
    proc.setActive(false);
    proc.terminate();
    return out;
}

}  // namespace

TEST_CASE("Ruinae_NoteExpression_AppliesAtTheSameCellAtEveryBlockSize", "[ruinae][integration][mpe][block-rate]") {
    using Steinberg::Vst::NoteExpressionTypeIDs;
    // Each expression sits in a 100-sample host block [k x 100, k x 100 + 100) whose next 64-sample cell start lies
    // past the block end: Volume 0.2 at 3080 (cell 3136), Volume 0.9 at 6490 (cell 6528), Tuning +0.6 semitone at
    // 12190 (cell 12224).
    const std::vector<TimedHostEvent> events = {
        {.at = 1000, .event = noteOnEvent(60, 0.8f, 7)},
        {.at = 3080, .event = expressionEvent(7, NoteExpressionTypeIDs::kVolumeTypeID, 0.2)},
        {.at = 6490, .event = expressionEvent(7, NoteExpressionTypeIDs::kVolumeTypeID, 0.9)},
        {.at = 12190, .event = expressionEvent(7, NoteExpressionTypeIDs::kTuningTypeID, 0.5 + 0.6 / 240.0)},
    };
    const std::vector<float> ref = render(events, 512);
    float peak = 0.0f;
    for (const float s : ref) peak = std::max(peak, std::abs(s));
    REQUIRE(peak > 1e-3f);

    for (const std::size_t block : {std::size_t{100}, std::size_t{441}, std::size_t{32}}) {
        const std::vector<float> got = render(events, block);
        float worst = 0.0f;
        std::size_t worstAt = 0;
        for (std::size_t i = 0; i < ref.size(); ++i) {
            const float d = std::abs(got[i] - ref[i]);
            if (d > worst) {
                worst = d;
                worstAt = i / 2;
            }
        }
        INFO("block " << block << ": max |x - ref| " << worst << " at sample " << worstAt << ", peak(ref) " << peak);
        CHECK(worst <= 1e-4f * peak);
    }
}

TEST_CASE("Ruinae_BlockRate_PolicyFollowsStepCount", "[ruinae][block-rate][params]") {
    using Krate::Plugins::AutomationPolicy;
    Ruinae::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const Steinberg::int32 count = controller.getParameterCount();
    REQUIRE(count > 0);
    int discrete = 0;
    int continuous = 0;
    int trigger = 0;
    int midiController = 0;
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        // Read-only output parameters (playheads, display data) are written by the processor, never sent by a host.
        if ((info.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0) continue;
        const AutomationPolicy policy = Ruinae::Processor::policyOf(info.id);
        INFO("parameter " << info.id << ", stepCount " << info.stepCount << ", policy " << static_cast<int>(policy));
        if (info.id == Ruinae::kArpDiceTriggerId) {
            CHECK(policy == AutomationPolicy::Trigger);
            ++trigger;
        } else if (info.id == Ruinae::kMidiPitchBendId || info.id == Ruinae::kMidiAftertouchId ||
                   info.id == Ruinae::kMidiModWheelId) {
            CHECK(policy == AutomationPolicy::Controller);
            ++midiController;
        } else if (info.id == Ruinae::kFilterCutoffId) {
            // The fine tick, an exception to R1 (a) (user rulings 2026-12-05, "T3.20 (2)" and "(3)"): the comb
            // filter's 2 ms delay glide needs the cutoff sooner than a reference cell, as a curve.
            CHECK(policy == AutomationPolicy::ContinuousFine);
        } else if (info.stepCount > 0) {
            CHECK(policy == AutomationPolicy::Discrete);
            ++discrete;
        } else {
            CHECK(policy == AutomationPolicy::Continuous);
            ++continuous;
        }
    }
    CHECK(discrete > 0);
    CHECK(continuous > 0);
    CHECK(trigger == 1);
    controller.terminate();
}

}} // namespace KRATE_UNITY_ID
