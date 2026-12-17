// ==============================================================================
// Integration Test: a free-rate arp walks its pattern while the host is stopped
// ==============================================================================
// BR-139 (specs/block-rate-audit/, task T3.19): with the transport stopped the
// host still reports a valid, stationary PPQ. Ruinae fed it to the arp as a
// position, so Retrigger Beat found a bar line at the start of every host block
// and restarted the pattern there: at 512 samples (shorter than a step) every
// step played pattern step 0, and how far the pattern got depended on the host
// block length. The shared HostTransport gives no position while stopped; the
// arp then runs on its own free-running clock and finds one bar per bar of it.
//
// The second case is the THREADING obligation of the same task: a voice route
// sent from the message thread reaches the engine in the next process() call,
// although no parameter changed (the parameters are pushed where delivered, so
// the message raises its own push request).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "parameters/arpeggiator_params.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "vst_event_list.h"
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kRate = 44100.0;
constexpr Steinberg::int32 kMaxBlock = 4096;

std::unique_ptr<Ruinae::Processor> makeProcessor() {
    auto p = std::make_unique<Ruinae::Processor>();
    p->initialize(nullptr);
    Steinberg::Vst::ProcessSetup s{};
    s.processMode = Steinberg::Vst::kRealtime;
    s.symbolicSampleSize = Steinberg::Vst::kSample32;
    s.sampleRate = kRate;
    s.maxSamplesPerBlock = kMaxBlock;
    p->setupProcessing(s);
    p->setActive(static_cast<Steinberg::TBool>(true));
    return p;
}

void destroyProcessor(Ruinae::Processor& p) {
    p.setActive(static_cast<Steinberg::TBool>(false));
    p.terminate();
}

/// One process() call of `n` samples; the output events go into `outEvents`.
void processOnce(Ruinae::Processor& p, float* l, float* r, Steinberg::int32 n, Krate::Test::ParameterChanges& params,
                 Krate::Test::EventList& events, Krate::Test::EventList& outEvents,
                 Steinberg::Vst::ProcessContext* context) {
    float* ch[2] = {l, r};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = ch;
    Steinberg::Vst::ProcessData d{};
    d.processMode = Steinberg::Vst::kRealtime;
    d.symbolicSampleSize = Steinberg::Vst::kSample32;
    d.numSamples = n;
    d.numInputs = 0;
    d.numOutputs = 1;
    d.outputs = &out;
    d.inputParameterChanges = &params;
    d.inputEvents = &events;
    d.outputEvents = &outEvents;
    d.processContext = context;
    p.process(d);
}

struct NoteOnAt {
    int64_t sample = 0;
    int pitch = 0;
    bool operator==(const NoteOnAt&) const = default;
};

/// Hold C4, E4, G4 from sample 0 with a free-rate (4 Hz) Up arp on Retrigger Beat and MIDI Out on, the host
/// stopped at ppq 0; render `totalSamples` in blocks of `blockSize` and return every MIDI-out NoteOn at its
/// absolute sample.
std::vector<NoteOnAt> renderStoppedArp(Steinberg::int32 blockSize, int64_t totalSamples) {
    auto proc = makeProcessor();

    Steinberg::Vst::ProcessContext ctx{};
    ctx.state = Steinberg::Vst::ProcessContext::kTempoValid | Steinberg::Vst::ProcessContext::kTimeSigValid
              | Steinberg::Vst::ProcessContext::kProjectTimeMusicValid;  // no kPlaying: the host is stopped
    ctx.sampleRate = kRate;
    ctx.tempo = 120.0;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;
    ctx.projectTimeMusic = 0.0;  // a stopped host at the start: the same ppq in every block

    Krate::Test::ParameterChanges params;
    params.addChange(Ruinae::kArpOperatingModeId, static_cast<double>(Ruinae::kArpMIDI) / 3.0);
    params.addChange(Ruinae::kArpModeId, 0.0);  // Up
    params.addChange(Ruinae::kArpTempoSyncId, 0.0);
    params.addChange(Ruinae::kArpFreeRateId,
                     Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpFreeRateRange, 4.0));
    params.addChange(Ruinae::kArpRetriggerId, 1.0);  // index 2 of Off / Note / Beat
    params.addChange(Ruinae::kArpMidiOutId, 1.0);
    Krate::Test::EventList events;
    events.addNoteOn(60, 0.8f, 0);
    events.addNoteOn(64, 0.8f, 0);
    events.addNoteOn(67, 0.8f, 0);

    std::vector<float> l(static_cast<size_t>(blockSize)), r(static_cast<size_t>(blockSize));
    std::vector<NoteOnAt> noteOns;
    for (int64_t start = 0; start < totalSamples; start += blockSize) {
        Krate::Test::EventList outEvents;
        processOnce(*proc, l.data(), r.data(), blockSize, params, events, outEvents, &ctx);
        params.clear();
        events.clear();
        for (Steinberg::int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Steinberg::Vst::Event e{};
            outEvents.getEvent(i, e);
            if (e.type != Steinberg::Vst::Event::kNoteOnEvent) continue;
            const int64_t at = start + e.sampleOffset;
            if (at < totalSamples) noteOns.push_back({.sample = at, .pitch = e.noteOn.pitch});
        }
    }
    destroyProcessor(*proc);
    return noteOns;
}

void sendVoiceRoute(Ruinae::Processor& proc, int slot, int source, int destination, double amount) {
    auto msg = Steinberg::owned(new Steinberg::Vst::HostMessage());
    msg->setMessageID("VoiceModRouteUpdate");
    auto* attrs = msg->getAttributes();
    attrs->setInt("slotIndex", slot);
    attrs->setInt("source", source);
    attrs->setInt("destination", destination);
    attrs->setFloat("amount", amount);
    attrs->setInt("curve", 0);
    attrs->setFloat("smoothMs", 0.0);
    attrs->setInt("scale", 2);
    attrs->setInt("bypass", 0);
    attrs->setInt("active", 1);
    proc.notify(msg);
}

}  // namespace

TEST_CASE("Ruinae_FreeRateArp_RetriggerBeat_StoppedTransport_WalksPattern",
          "[ruinae][integration][arp][transport][block-rate]") {
    const auto total = static_cast<int64_t>(3.0 * kRate);
    const auto at64 = renderStoppedArp(64, total);
    const auto at512 = renderStoppedArp(512, total);
    const auto at4096 = renderStoppedArp(4096, total);

    const auto firstEight = [](const std::vector<NoteOnAt>& v) {
        std::string s;
        for (size_t i = 0; i < std::min<size_t>(v.size(), 8); ++i)
            s += std::to_string(v[i].pitch) + "@" + std::to_string(v[i].sample) + " ";
        return s;
    };
    INFO("NoteOns: " << at64.size() << " at 64, " << at512.size() << " at 512, " << at4096.size() << " at 4096");
    INFO("first NoteOns at 64:   " << firstEight(at64));
    INFO("first NoteOns at 512:  " << firstEight(at512));
    INFO("first NoteOns at 4096: " << firstEight(at4096));
    REQUIRE(at512.size() >= 4);

    // (1) The pattern does not depend on the host block length.
    CHECK(at64 == at512);
    CHECK(at4096 == at512);

    // (2) The pattern walks: the first four NoteOns hold every held key.
    bool has60 = false;
    bool has64 = false;
    bool has67 = false;
    for (size_t i = 0; i < 4; ++i) {
        has60 = has60 || at512[i].pitch == 60;
        has64 = has64 || at512[i].pitch == 64;
        has67 = has67 || at512[i].pitch == 67;
    }
    CHECK(has60);
    CHECK(has64);
    CHECK(has67);
}

TEST_CASE("Ruinae_VoiceRouteMessage_ReachesEngineWithoutParameterChange", "[ruinae][integration][threading]") {
    // Env3 -> Filter Cutoff, full amount, with the cutoff low: the route opens the filter audibly.
    constexpr int kEnv3 = 2;
    constexpr int kFilterCutoffDest = 0;
    constexpr Steinberg::int32 kBlock = 512;
    constexpr int kBlocks = 12;
    constexpr int kMessageAfter = 5;  // the message arrives between call 5 and call 6

    enum class Route { Never, BeforeFirstBlock, BetweenCalls };
    const auto render = [&](Route route) {
        auto proc = makeProcessor();
        if (route == Route::BeforeFirstBlock) sendVoiceRoute(*proc, 0, kEnv3, kFilterCutoffDest, 1.0);
        Krate::Test::ParameterChanges params;
        params.addChange(Ruinae::kFilterCutoffId, 0.1);
        Krate::Test::EventList events;
        events.addNoteOn(60, 0.8f, 0);
        std::vector<std::vector<float>> blocks;
        std::vector<float> l(kBlock), r(kBlock);
        for (int b = 0; b < kBlocks; ++b) {
            // Message thread, stepped between two process() calls that carry no parameter change.
            if (route == Route::BetweenCalls && b == kMessageAfter + 1) sendVoiceRoute(*proc, 0, kEnv3, kFilterCutoffDest, 1.0);
            Krate::Test::EventList outEvents;
            processOnce(*proc, l.data(), r.data(), kBlock, params, events, outEvents, nullptr);
            params.clear();
            events.clear();
            blocks.push_back(l);
        }
        destroyProcessor(*proc);
        return blocks;
    };
    const auto maxDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        float d = 0.0f;
        for (size_t i = 0; i < a.size(); ++i) d = std::max(d, std::abs(a[i] - b[i]));
        return d;
    };

    const auto never = render(Route::Never);
    const auto before = render(Route::BeforeFirstBlock);
    const auto between = render(Route::BetweenCalls);

    // Not vacuous: the route set before the first block changes the call after the message.
    const float routeEffect = maxDiff(before[kMessageAfter + 1], never[kMessageAfter + 1]);
    INFO("route set before the first block vs no route, call " << (kMessageAfter + 1) << ": max diff " << routeEffect);
    REQUIRE(routeEffect > 1e-3f);

    // Up to the message the render is the one without the route.
    for (int b = 0; b <= kMessageAfter; ++b) {
        INFO("call " << b);
        REQUIRE(maxDiff(between[static_cast<size_t>(b)], never[static_cast<size_t>(b)]) == 0.0f);
    }
    // The call after the message carries the route, although it delivered no parameter.
    const float acted = maxDiff(between[kMessageAfter + 1], never[kMessageAfter + 1]);
    INFO("route sent between calls " << kMessageAfter << " and " << (kMessageAfter + 1) << ": max diff in the next call "
                                     << acted);
    CHECK(acted > 1e-3f);
}

}} // namespace KRATE_UNITY_ID
