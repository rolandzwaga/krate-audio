// ==============================================================================
// Integration Test: the Arp Pitch source returns to zero when the arp leaves a Mod mode
// ==============================================================================
// R-052: External0 (Arp Pitch) was written only while the arp ran in a Mod
// mode, so a route from it kept the last arp note's offset after the arp was
// switched Off or to MIDI only.
//
// Moved unchanged from integration/block_size_invariance_test.cpp (T1.6 of the
// block-rate audit, specs/block-rate-audit/), whose block-size sections are now
// scenarios of unit/block_rate_test.cpp. This case was never a block-size test.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/dropdown_mappings.h"

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <krate/dsp/core/modulation_types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "vst_event_list.h"
#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kRate = 48000.0;
constexpr Steinberg::int32 kMaxBlock = 2048;

class InvarianceProcessor : public Ruinae::Processor {
public:
    using Ruinae::Processor::engine;
};

double sourceNorm(Krate::DSP::ModSource s) {
    return static_cast<double>(static_cast<int>(s)) / static_cast<double>(Ruinae::kModSourceCount - 1);
}
double destNorm(int index) { return static_cast<double>(index) / static_cast<double>(Ruinae::kModDestCount - 1); }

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

/// One process() call of `n` samples into `l` / `r`.
void processOnce(Ruinae::Processor& p, float* l, float* r, Steinberg::int32 n, Krate::Test::ParameterChanges& params,
                 Krate::Test::EventList& events) {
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
}

}  // namespace

// R-052: External0 (Arp Pitch) was written only while the arp ran in a Mod
// mode, so a route from it kept the last arp note's offset after the arp was
// switched Off or to MIDI only.
TEST_CASE("Arp Pitch source returns to zero when the arp leaves a Mod mode", "[integration][arp][modmatrix]") {
    const int targetMode = GENERATE(int{Ruinae::kArpOff}, int{Ruinae::kArpMIDI});
    InvarianceProcessor proc;
    setUp(proc);
    std::vector<float> l(512), r(512);
    Krate::Test::EventList events;
    Krate::Test::ParameterChanges params;
    params.addChange(Ruinae::kArpOperatingModeId, static_cast<double>(Ruinae::kArpMod) / 3.0);
    params.addChange(Ruinae::kArpTempoSyncId, 0.0);
    params.addChange(Ruinae::kModMatrixSlot0SourceId, sourceNorm(Krate::DSP::ModSource::External0));
    params.addChange(Ruinae::kModMatrixSlot0DestId, destNorm(0));
    params.addChange(Ruinae::kModMatrixSlot0AmountId, 1.0);
    events.addNoteOn(72, 0.8f, 0);
    processOnce(proc, l.data(), r.data(), 512, params, events);
    params.clear();
    events.clear();
    for (int b = 0; b < 40; ++b) processOnce(proc, l.data(), r.data(), 512, params, events);

    const auto cutoff = Krate::DSP::RuinaeModDest::GlobalFilterCutoff;
    const float whileMod = proc.engine().getGlobalModOffset(cutoff);
    INFO("Global Filter Cutoff offset from Arp Pitch while the arp runs in Mod mode: " << whileMod);
    REQUIRE(whileMod > 0.1f);  // not vacuous: the arp played and the route carries its pitch

    params.addChange(Ruinae::kArpOperatingModeId, static_cast<double>(targetMode) / 3.0);
    processOnce(proc, l.data(), r.data(), 512, params, events);
    const float after = proc.engine().getGlobalModOffset(cutoff);
    INFO("arp mode " << targetMode << ": offset one block after leaving Mod mode " << after);
    CHECK(std::abs(after) <= 1e-6f);
    tearDown(proc);
}

}} // namespace KRATE_UNITY_ID
