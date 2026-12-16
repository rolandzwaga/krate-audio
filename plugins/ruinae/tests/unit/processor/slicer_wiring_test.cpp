// ==============================================================================
// Unit Test: Ruinae on the shared HostBlockSlicer, adoption step 1 (T3.15)
// ==============================================================================
// Block-rate audit, specs/block-rate-audit/tasks/T3.15.md. Step 1 moves
// process() onto Krate::Plugins::HostBlockSlicer and must render what the code
// before it rendered. These cases pin what the wiring touches:
// - an output bus whose channelBuffers32 is null is guarded (resolveMainOut),
//   and the call's notes still reach the engine;
// - the slice cap is a constant: the render does not follow the host's
//   declared maximum block size;
// - pitch bend from the MIDI mapping still reaches the engine at the first
//   64-sample modulation cell at or after its point, the Dice pulse
//   {1.0 @ 10, 0.0 @ 20} fires once, and arp keys of a zero-length call play
//   as keys at offset 0 of the next call.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "controller/controller.h"
#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include "vst_event_list.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kRate = 44100.0;

class WiringProcessor : public Ruinae::Processor {
public:
    using Ruinae::Processor::engine;
};

/// One parameter queue whose points keep their own sample offsets.
class WiringPointQueue final : public Steinberg::Vst::IParamValueQueue {
public:
    explicit WiringPointQueue(Steinberg::Vst::ParamID id) : id_(id) {}

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        if (obj != nullptr) *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id_; }
    Steinberg::int32 PLUGIN_API getPointCount() override { return static_cast<Steinberg::int32>(points_.size()); }
    Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32 index, Steinberg::int32& sampleOffset,
                                           Steinberg::Vst::ParamValue& value) override {
        if (index < 0 || index >= getPointCount()) return Steinberg::kResultFalse;
        sampleOffset = points_[static_cast<std::size_t>(index)].first;
        value = points_[static_cast<std::size_t>(index)].second;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32 sampleOffset, Steinberg::Vst::ParamValue value,
                                           Steinberg::int32& index) override {
        index = getPointCount();
        points_.emplace_back(sampleOffset, value);
        return Steinberg::kResultTrue;
    }

private:
    Steinberg::Vst::ParamID id_;
    std::vector<std::pair<Steinberg::int32, double>> points_;
};

/// The parameter changes of one call: one queue per ID, points in the order added.
class WiringPointChanges final : public Steinberg::Vst::IParameterChanges {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        if (obj != nullptr) *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    Steinberg::int32 PLUGIN_API getParameterCount() override { return static_cast<Steinberg::int32>(queues_.size()); }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32 index) override {
        if (index < 0 || index >= getParameterCount()) return nullptr;
        return queues_[static_cast<std::size_t>(index)].get();
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID& /*id*/,
                                                                  Steinberg::int32& /*index*/) override {
        return nullptr;
    }

    void add(Steinberg::Vst::ParamID id, Steinberg::int32 offset, double value) {
        WiringPointQueue* queue = nullptr;
        for (auto& q : queues_) {
            if (q->getParameterId() == id) queue = q.get();
        }
        if (queue == nullptr) {
            queues_.push_back(std::make_unique<WiringPointQueue>(id));
            queue = queues_.back().get();
        }
        Steinberg::int32 index = 0;
        queue->addPoint(offset, value, index);
    }

private:
    std::vector<std::unique_ptr<WiringPointQueue>> queues_;
};

std::unique_ptr<WiringProcessor> makeProcessor(Steinberg::int32 maxBlock) {
    auto p = std::make_unique<WiringProcessor>();
    p->initialize(nullptr);
    Steinberg::Vst::ProcessSetup setup{};
    setup.processMode = Steinberg::Vst::kRealtime;
    setup.symbolicSampleSize = Steinberg::Vst::kSample32;
    setup.sampleRate = kRate;
    setup.maxSamplesPerBlock = maxBlock;
    p->setupProcessing(setup);
    p->setActive(static_cast<Steinberg::TBool>(true));
    return p;
}

void tearDown(Ruinae::Processor& p) {
    p.setActive(static_cast<Steinberg::TBool>(false));
    p.terminate();
}

/// One process() call of n samples appended to `left` / `right` (n == 0: a zero-length call, nothing appended).
Steinberg::tresult processCall(Ruinae::Processor& p, Steinberg::int32 n, std::vector<float>& left,
                               std::vector<float>& right, Steinberg::Vst::IParameterChanges* params = nullptr,
                               Steinberg::Vst::IEventList* events = nullptr,
                               Steinberg::Vst::IEventList* outEvents = nullptr) {
    std::vector<float> l(static_cast<std::size_t>(std::max<Steinberg::int32>(n, 1)), 0.0f);
    std::vector<float> r(l.size(), 0.0f);
    float* channels[2] = {l.data(), r.data()};
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = channels;
    Steinberg::Vst::ProcessData d{};
    d.processMode = Steinberg::Vst::kRealtime;
    d.symbolicSampleSize = Steinberg::Vst::kSample32;
    d.numSamples = n;
    d.numOutputs = 1;
    d.outputs = &out;
    d.inputParameterChanges = params;
    d.inputEvents = events;
    d.outputEvents = outEvents;
    const Steinberg::tresult result = p.process(d);
    left.insert(left.end(), l.begin(), l.begin() + n);
    right.insert(right.end(), r.begin(), r.begin() + n);
    return result;
}

float peakOf(const std::vector<float>& a, const std::vector<float>& b) {
    float peak = 0.0f;
    for (const float s : a) peak = std::max(peak, std::fabs(s));
    for (const float s : b) peak = std::max(peak, std::fabs(s));
    return peak;
}

float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    REQUIRE(a.size() == b.size());
    float worst = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::fabs(a[i] - b[i]));
    return worst;
}

/// (pitch, velocity) of every NoteOn with a positive velocity in `out`, appended to `seq`; `out` is emptied.
void collectNoteOns(Krate::Test::EventList& out, std::vector<std::pair<int, float>>& seq) {
    for (Steinberg::int32 i = 0; i < out.getEventCount(); ++i) {
        Steinberg::Vst::Event e{};
        if (out.getEvent(i, e) != Steinberg::kResultTrue) continue;
        if (e.type == Steinberg::Vst::Event::kNoteOnEvent && e.noteOn.velocity > 0.0f)
            seq.emplace_back(e.noteOn.pitch, e.noteOn.velocity);
    }
    out.clear();
}

constexpr double kArpMidiNorm = static_cast<double>(Ruinae::kArpMIDI) / 3.0;
constexpr double kArpModNorm = static_cast<double>(Ruinae::kArpMod) / 3.0;

}  // namespace

// A host may hand an output bus that has two channels but no channel pointer array. process() must not read
// through it; the notes of that call still reach the engine (the next valid call renders them).
TEST_CASE("Ruinae_NullChannelBuffersAreGuarded", "[ruinae][block-rate][contract]") {
    auto p = makeProcessor(512);
    std::vector<float> l;
    std::vector<float> r;
    {
        // Arp in Mod mode: a key goes to the arp core and the note straight to the engine.
        WiringPointChanges params;
        params.add(Ruinae::kArpOperatingModeId, 0, kArpModNorm);
        processCall(*p, 512, l, r, &params);
    }
    REQUIRE(p->engineActiveVoiceCountForTest() == 0u);

    Krate::Test::EventList events;
    events.addNoteOn(60, 0.8f, 100);
    Steinberg::Vst::AudioBusBuffers out{};
    out.numChannels = 2;
    out.channelBuffers32 = nullptr;
    Steinberg::Vst::ProcessData d{};
    d.processMode = Steinberg::Vst::kRealtime;
    d.symbolicSampleSize = Steinberg::Vst::kSample32;
    d.numSamples = 512;
    d.numOutputs = 1;
    d.outputs = &out;
    d.inputEvents = &events;
    CHECK(p->process(d) == Steinberg::kResultTrue);
    CHECK(out.silenceFlags == 3u);
    CHECK(p->engineActiveVoiceCountForTest() > 0u);

    l.clear();
    r.clear();
    processCall(*p, 512, l, r);
    INFO("peak of the valid call after the guarded one: " << peakOf(l, r));
    CHECK(peakOf(l, r) > 1e-4f);
    tearDown(*p);
}

// Design section 1 point 5 (BR-135): the engine, the arp and the slice cap use the constant 2048, never the
// maximum the host declared, so the same 64-sample blocks render the same whatever maximum was declared.
TEST_CASE("Ruinae_RenderIsIndependentOfDeclaredMaximum", "[ruinae][block-rate][slice-cap]") {
    const auto render = [](Steinberg::int32 declaredMax, std::vector<float>& l, std::vector<float>& r) {
        auto p = makeProcessor(declaredMax);
        WiringPointChanges params;
        params.add(Ruinae::kMixerModeId, 0, 1.0);  // Spectral Morph
        params.add(Ruinae::kDelayEnabledId, 0, 1.0);
        Krate::Test::EventList events;
        events.addNoteOn(60, 0.8f, 0);
        events.addNoteOn(64, 0.8f, 0);
        events.addNoteOn(67, 0.8f, 0);
        constexpr Steinberg::int32 kBlock = 64;
        constexpr int kBlocks = 690;  // about 1 s at 44.1 kHz
        processCall(*p, kBlock, l, r, &params, &events);
        for (int b = 1; b < kBlocks; ++b) processCall(*p, kBlock, l, r);
        tearDown(*p);
    };
    std::vector<float> l512;
    std::vector<float> r512;
    std::vector<float> l8192;
    std::vector<float> r8192;
    render(512, l512, r512);
    render(8192, l8192, r8192);
    const float peak = peakOf(l512, r512);
    const float diff = std::max(maxAbsDiff(l512, l8192), maxAbsDiff(r512, r8192));
    INFO("peak " << peak << ", largest difference between declared maxima 512 and 8192: " << diff);
    REQUIRE(peak > 1e-3f);
    CHECK(diff <= 1e-4f * peak);
}

// The slicer's queue table holds one queue per registered parameter (design 2.3, capacity): a host that sends every
// parameter in one call never pushes a BlockStart value out to a step.
TEST_CASE("Ruinae_SlicerHoldsEveryParameterQueue", "[ruinae][block-rate][params]") {
    auto* ctrl = new Ruinae::Controller();
    REQUIRE(ctrl->initialize(nullptr) == Steinberg::kResultTrue);
    const Steinberg::int32 count = ctrl->getParameterCount();
    INFO("registered parameters " << count << ", queue table " << Ruinae::Processor::kMaxParamQueues);
    CHECK(count > 0);
    CHECK(static_cast<std::size_t>(count) <= Ruinae::Processor::kMaxParamQueues);
    ctrl->terminate();
    ctrl->release();
}

// A regression guard, green before and after the adoption: the controller IDs of the MIDI mapping take effect at
// the first 64-sample modulation cell at or after their point (R-006, R-030), the Dice pulse fires once (R-142),
// and arp keys of a zero-length call play as keys at offset 0 of the next audio call.
TEST_CASE("Ruinae_ControllerAndDicePointsKeepTheirTiming", "[ruinae][block-rate][params]") {
    SECTION("pitch-bend points reach the engine at the first modulation cell at or after each point") {
        struct Render {
            std::vector<float> l;
            std::vector<float> r;
            std::uint64_t bendBlockCalls = 0;
        };
        const auto render = [](const std::vector<std::pair<Steinberg::int32, double>>& bends) {
            Render out;
            auto p = makeProcessor(512);
            Krate::Test::EventList events;
            events.addNoteOn(60, 0.8f, 0);
            processCall(*p, 512, out.l, out.r, nullptr, &events);
            for (int b = 0; b < 3; ++b) processCall(*p, 512, out.l, out.r);
            WiringPointChanges params;
            for (const auto& [offset, value] : bends) params.add(Ruinae::kMidiPitchBendId, offset, value);
            const std::uint64_t before = p->engineRenderCallsForTest();
            processCall(*p, 512, out.l, out.r, &params);
            out.bendBlockCalls = p->engineRenderCallsForTest() - before;
            for (int b = 0; b < 4; ++b) processCall(*p, 512, out.l, out.r);
            tearDown(*p);
            return out;
        };
        // The block starts on a cell (four 512-sample blocks since activation): its cells start at 0, 64, ...
        const Render atPoints = render({{10, 0.75}, {70, 0.25}, {300, 1.0}});
        const Render atCells = render({{64, 0.75}, {128, 0.25}, {320, 1.0}});
        const Render cellLate = render({{128, 0.75}, {192, 0.25}, {384, 1.0}});
        const float peak = peakOf(atPoints.l, atPoints.r);
        const float sameDiff = std::max(maxAbsDiff(atPoints.l, atCells.l), maxAbsDiff(atPoints.r, atCells.r));
        const float lateDiff = std::max(maxAbsDiff(atPoints.l, cellLate.l), maxAbsDiff(atPoints.r, cellLate.r));
        INFO("peak " << peak << "; points 10/70/300 vs cells 64/128/320: " << sameDiff
                     << "; vs one cell late: " << lateDiff << "; engine calls in the bend block " << atPoints.bendBlockCalls
                     << " (at the cell starts " << atCells.bendBlockCalls << ")");
        REQUIRE(peak > 1e-3f);
        CHECK(sameDiff <= 1e-6f * peak);
        CHECK(lateDiff > 1e-3f * peak);  // not vacuous: a cell later is audible
        CHECK(atPoints.bendBlockCalls == atCells.bendBlockCalls);
        CHECK(atPoints.bendBlockCalls <= 512u / 64u + 1u);  // R-006: at most one engine call per cell
    }

    SECTION("the Dice pulse {1.0 @ 10, 0.0 @ 20} in one block fires once") {
        const auto render = [](const std::vector<std::pair<Steinberg::int32, double>>& dice) {
            auto p = makeProcessor(512);
            std::vector<float> l;
            std::vector<float> r;
            Krate::Test::EventList out;
            {
                WiringPointChanges params;
                params.add(Ruinae::kArpOperatingModeId, 0, kArpMidiNorm);
                params.add(Ruinae::kArpMidiOutId, 0, 1.0);
                params.add(Ruinae::kArpSpiceId, 0, 1.0);
                processCall(*p, 512, l, r, &params, nullptr, &out);
            }
            {
                WiringPointChanges params;
                for (const auto& [offset, value] : dice) params.add(Ruinae::kArpDiceTriggerId, offset, value);
                processCall(*p, 512, l, r, &params, nullptr, &out);
            }
            out.clear();
            std::vector<std::pair<int, float>> seq;
            Krate::Test::EventList events;
            events.addNoteOn(60, 0.8f, 0);
            events.addNoteOn(64, 0.8f, 0);
            events.addNoteOn(67, 0.8f, 0);
            processCall(*p, 512, l, r, nullptr, &events, &out);
            collectNoteOns(out, seq);
            for (int b = 0; b < 180; ++b) {
                processCall(*p, 512, l, r, nullptr, nullptr, &out);
                collectNoteOns(out, seq);
            }
            tearDown(*p);
            return seq;
        };
        const auto none = render({});
        const auto single = render({{10, 1.0}});
        const auto pulse = render({{10, 1.0}, {20, 0.0}});
        REQUIRE(none.size() >= 4u);
        REQUIRE(single != none);  // not vacuous: a lone 1.0 dices
        CHECK(pulse == single);
    }

    SECTION("arp keys of a zero-length call play as keys at offset 0 of the next call") {
        struct Render {
            std::vector<float> l;
            std::vector<float> r;
            std::vector<std::pair<int, float>> notes;
        };
        const auto render = [](bool keysInZeroLengthCall) {
            Render res;
            auto p = makeProcessor(512);
            Krate::Test::EventList out;
            {
                WiringPointChanges params;
                params.add(Ruinae::kArpOperatingModeId, 0, kArpMidiNorm);
                params.add(Ruinae::kArpMidiOutId, 0, 1.0);
                processCall(*p, 512, res.l, res.r, &params, nullptr, &out);
            }
            out.clear();
            Krate::Test::EventList keys;
            keys.addNoteOn(60, 0.8f, 0);
            keys.addNoteOn(67, 0.8f, 0);
            if (keysInZeroLengthCall) {
                processCall(*p, 0, res.l, res.r, nullptr, &keys, &out);
                processCall(*p, 512, res.l, res.r, nullptr, nullptr, &out);
            } else {
                processCall(*p, 512, res.l, res.r, nullptr, &keys, &out);
            }
            collectNoteOns(out, res.notes);
            for (int b = 0; b < 180; ++b) {  // about 2 s: one bar at 120 BPM
                processCall(*p, 512, res.l, res.r, nullptr, nullptr, &out);
                collectNoteOns(out, res.notes);
            }
            tearDown(*p);
            return res;
        };
        const Render zeroLength = render(true);
        const Render atOffset0 = render(false);
        const float peak = peakOf(atOffset0.l, atOffset0.r);
        const float diff = std::max(maxAbsDiff(zeroLength.l, atOffset0.l), maxAbsDiff(zeroLength.r, atOffset0.r));
        INFO("peak " << peak << ", difference " << diff << ", arp notes " << atOffset0.notes.size());
        REQUIRE(atOffset0.notes.size() >= 4u);
        REQUIRE(peak > 1e-3f);
        CHECK(zeroLength.notes == atOffset0.notes);
        CHECK(diff <= 1e-6f * peak);
    }
}

}} // namespace KRATE_UNITY_ID
