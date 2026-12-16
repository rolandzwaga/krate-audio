// ==============================================================================
// Integration Test: arp destinations of the global modulation are block-size invariant
// ==============================================================================
// BR-175 (specs/block-rate-audit/, task T3.21): the arp's rate and gate offsets
// from the global mod matrix were read once per host block (later once per
// reference cell) and pushed to the arp before it rendered, so the modulated
// step rate and gate stepped where the host cut its blocks. They are read at
// every engine modulation cell now (the 64-sample controller tick).
//
// Arp MIDI mode with MIDI out, free rate 8 Hz, gate 80 %, LFO1 3.3 Hz -> Arp
// Rate 0.5 and LFO2 0.7 Hz -> Arp Gate 0.4, a held C-E-G at sample 1000, 3 s at
// 44.1 kHz. Every block size renders the same MIDI out (count, pitch, absolute
// sample) and the same audio (within 1e-4 x peak) as the 512-sample render.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "parameters/dropdown_mappings.h"
#include "parameters/lfo_params.h"
#include "parameters/arp_params_common.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <krate/dsp/core/modulation_types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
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
constexpr Steinberg::int32 kMaxBlock = 8192;
constexpr int64_t kTotal = 3 * 44100;
constexpr int64_t kChordAt = 1000;

struct OutNote {
    bool on = false;
    int pitch = 0;
    int64_t at = 0;
    bool operator==(const OutNote&) const = default;
};

struct Render {
    std::vector<float> l, r;
    std::vector<OutNote> notes;
};

double sourceNorm(Krate::DSP::ModSource s) {
    return static_cast<double>(static_cast<int>(s)) / static_cast<double>(Ruinae::kModSourceCount - 1);
}
double destNorm(int index) { return static_cast<double>(index) / static_cast<double>(Ruinae::kModDestCount - 1); }
double amountNorm(double amount) { return (amount + 1.0) * 0.5; }

void setUp(Ruinae::Processor& p) {
    p.initialize(nullptr);
    Steinberg::Vst::ProcessSetup s{};
    s.processMode = Steinberg::Vst::kRealtime;
    s.symbolicSampleSize = Steinberg::Vst::kSample32;
    s.sampleRate = kRate;
    s.maxSamplesPerBlock = kMaxBlock;
    p.setupProcessing(s);
    p.setActive(static_cast<Steinberg::TBool>(true));
}

void tearDown(Ruinae::Processor& p) {
    p.setActive(static_cast<Steinberg::TBool>(false));
    p.terminate();
}

/// One process() call of `n` samples into `l` / `r`; the MIDI out it produced is
/// appended to `notes` at absolute samples (`start` + offset).
void processOnce(Ruinae::Processor& p, float* l, float* r, Steinberg::int32 n, int64_t start,
                 Krate::Test::ParameterChanges& params, Krate::Test::EventList& events,
                 std::vector<OutNote>& notes) {
    float* ch[2] = {l, r};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = ch;
    Krate::Test::EventList outEvents;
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
    d.processContext = nullptr;
    p.process(d);
    for (Steinberg::int32 i = 0; i < outEvents.getEventCount(); ++i) {
        Steinberg::Vst::Event e{};
        outEvents.getEvent(i, e);
        if (e.type == Steinberg::Vst::Event::kNoteOnEvent) {
            notes.push_back({.on = true, .pitch = e.noteOn.pitch, .at = start + e.sampleOffset});
        } else if (e.type == Steinberg::Vst::Event::kNoteOffEvent) {
            notes.push_back({.on = false, .pitch = e.noteOff.pitch, .at = start + e.sampleOffset});
        }
    }
}

Render render(Steinberg::int32 blockSize) {
    Render out;
    out.l.assign(static_cast<size_t>(kTotal), 0.0f);
    out.r.assign(static_cast<size_t>(kTotal), 0.0f);
    auto proc = std::make_unique<Ruinae::Processor>();
    setUp(*proc);
    Krate::Test::ParameterChanges params;
    Krate::Test::EventList events;
    // 16 voices and a 10 s amp release: no voice falls idle inside the 3 s, so
    // no note lands on a reused idle voice, whose start depends on the call cut
    // where its previous note died out (BR-246, T4.1; not this test's subject).
    params.addChange(Ruinae::kPolyphonyId, 1.0);
    params.addChange(Ruinae::kAmpEnvReleaseId, 1.0);
    params.addChange(Ruinae::kArpOperatingModeId, static_cast<double>(Ruinae::kArpMIDI) / 3.0);
    params.addChange(Ruinae::kArpMidiOutId, 1.0);
    params.addChange(Ruinae::kArpTempoSyncId, 0.0);
    params.addChange(Ruinae::kArpFreeRateId,
                     Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpFreeRateRange, 8.0));
    params.addChange(Ruinae::kArpGateLengthId,
                     Krate::Shared::arpContinuousToNormalized(Krate::Shared::kArpGateLengthRange, 80.0));
    params.addChange(Ruinae::kLFO1SyncId, 0.0);
    params.addChange(Ruinae::kLFO1RateId, Ruinae::lfoRateToNormalized(3.3f));
    params.addChange(Ruinae::kLFO2SyncId, 0.0);
    params.addChange(Ruinae::kLFO2RateId, Ruinae::lfoRateToNormalized(0.7f));
    // Global destination indices: Arp Rate 10, Arp Gate Length 11 (mod_matrix_types.h).
    params.addChange(Ruinae::kModMatrixSlot0SourceId, sourceNorm(Krate::DSP::ModSource::LFO1));
    params.addChange(Ruinae::kModMatrixSlot0DestId, destNorm(10));
    params.addChange(Ruinae::kModMatrixSlot0AmountId, amountNorm(0.5));
    params.addChange(Ruinae::kModMatrixSlot1SourceId, sourceNorm(Krate::DSP::ModSource::LFO2));
    params.addChange(Ruinae::kModMatrixSlot1DestId, destNorm(11));
    params.addChange(Ruinae::kModMatrixSlot1AmountId, amountNorm(0.4));

    for (int64_t start = 0; start < kTotal;) {
        const auto n = static_cast<Steinberg::int32>(std::min<int64_t>(blockSize, kTotal - start));
        if (kChordAt >= start && kChordAt < start + n) {
            const auto offset = static_cast<Steinberg::int32>(kChordAt - start);
            events.addNoteOn(60, 0.8f, offset);
            events.addNoteOn(64, 0.8f, offset);
            events.addNoteOn(67, 0.8f, offset);
        }
        processOnce(*proc, out.l.data() + start, out.r.data() + start, n, start, params, events, out.notes);
        params.clear();
        events.clear();
        start += n;
    }
    tearDown(*proc);
    return out;
}

float peakOf(const std::vector<float>& v) {
    float peak = 0.0f;
    for (const float s : v) peak = std::max(peak, std::abs(s));
    return peak;
}

}  // namespace

TEST_CASE("Ruinae_ArpDestinationModulation_IsBlockSizeInvariant", "[ruinae][integration][arp][block-rate]") {
    const Render reference = render(512);
    const float peak = std::max(peakOf(reference.l), peakOf(reference.r));
    INFO("512 render: peak " << peak << ", MIDI out events " << reference.notes.size());
    REQUIRE(peak > 1e-3f);                  // not vacuous: the arp played the engine
    REQUIRE(reference.notes.size() > 20u);  // and the MIDI output

    for (const Steinberg::int32 blockSize : {1, 100, 441, 2048, 8192}) {
        const Render other = render(blockSize);
        INFO("block size " << blockSize);

        // MIDI out: the same notes at the same absolute samples (B1's event bar is exact).
        size_t firstMismatch = std::min(reference.notes.size(), other.notes.size());
        for (size_t i = 0; i < firstMismatch; ++i) {
            if (!(reference.notes[i] == other.notes[i])) {
                firstMismatch = i;
                break;
            }
        }
        if (firstMismatch < std::min(reference.notes.size(), other.notes.size())) {
            const OutNote& a = reference.notes[firstMismatch];
            const OutNote& b = other.notes[firstMismatch];
            INFO("first mismatched MIDI out event #" << firstMismatch << ": 512 " << (a.on ? "on " : "off ") << a.pitch
                                                     << " @" << a.at << ", other " << (b.on ? "on " : "off ")
                                                     << b.pitch << " @" << b.at);
            CHECK(firstMismatch == std::min(reference.notes.size(), other.notes.size()));
        }
        CHECK(other.notes.size() == reference.notes.size());

        // Audio within 1e-4 x peak of the 512 render.
        float worst = 0.0f;
        size_t worstAt = 0;
        for (size_t i = 0; i < reference.l.size(); ++i) {
            const float d = std::max(std::abs(reference.l[i] - other.l[i]), std::abs(reference.r[i] - other.r[i]));
            if (d > worst) {
                worst = d;
                worstAt = i;
            }
        }
        INFO("audio: max |512 - other| " << worst << " at sample " << worstAt << " (bar " << 1e-4f * peak << ")");
        CHECK(worst <= 1e-4f * peak);
    }
}

}} // namespace KRATE_UNITY_ID
