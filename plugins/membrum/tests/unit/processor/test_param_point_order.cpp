// ==============================================================================
// Membrum: real automation policies; a parameter point at the offset of a
// note-on applies before the note (block-rate fix plan T3.14, BR-080)
// ==============================================================================
// Step 3 of design section 4: every parameter with stepCount > 0 is Discrete (a
// step at its own sample offset), every other one Continuous (the host's curve,
// delivered at the reference-cell ticks). At one sample the slicer delivers the
// Discrete points and the Continuous values of a tick before the events of that
// sample (ruling R16 (a)), so a note-on takes the patch change that arrives with
// it, and every partition of the host stream renders the same samples.
// - Membrum_PointAtNoteOnOffsetAppliesFirst: a Discrete selector and a
//   Continuous strike-latched field, rendered with host blocks of 1, 64 and 512.
// - Membrum_PolicyFollowsStepCount: policyOf against the controller's list.
// - Membrum_PendingValueSavedThenDroppedByLoad (THREADING): a value waiting for
//   its tick is in getState; a setState after it wins over it.
// ==============================================================================

#include "membrum_processor_rig.h"

#include "controller/controller.h"
#include "dsp/default_kit.h"
#include "dsp/exciter_type.h"
#include "plugin_ids.h"
#include "state/state_codec.h"

#include "test_helpers/process_allocation_probe.h"

#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;
using namespace Membrum::TestRig;

namespace {

using Steinberg::Vst::ParamID;
using Krate::Plugins::AutomationPolicy;

constexpr int kKickNote = 36;  // pad 0

struct PpoPoint
{
    long at = 0;  // absolute sample
    ParamID id = 0;
    double value = 0.0;
};

struct PpoNote
{
    long at = 0;  // absolute sample
    int pitch = 0;
    float velocity = 0.0f;
};

struct PpoStereo
{
    std::vector<float> L, R;
};

/// Renders `total` samples at `rate` in host blocks of `block`, every point and note-on at its sample offset.
PpoStereo ppoRender(double rate, int block, long total, const std::vector<PpoPoint>& points,
                    const std::vector<PpoNote>& notes)
{
    ProcessorRig rig(rate, block);
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(8);
    rig.data.inputParameterChanges = &changes;
    PpoStereo out;
    for (long start = 0; start < total; start += block)
    {
        const int n = static_cast<int>(std::min<long>(block, total - start));
        changes.clear();
        rig.events.clear();
        for (const auto& p : points)
        {
            if (p.at >= start && p.at < start + n)
                changes.add(p.id, static_cast<Steinberg::int32>(p.at - start), p.value);
        }
        for (const auto& e : notes)
        {
            if (e.at >= start && e.at < start + n)
                rig.events.addNoteOn(static_cast<Steinberg::int16>(e.pitch), e.velocity,
                                     static_cast<Steinberg::int32>(e.at - start));
        }
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(n);
        rig.data.numSamples = n;
        REQUIRE(rig.proc->process(rig.data) == Steinberg::kResultOk);
        out.L.insert(out.L.end(), rig.mainL(), rig.mainL() + n);
        out.R.insert(out.R.end(), rig.mainR(), rig.mainR() + n);
    }
    return out;
}

double ppoPeak(const PpoStereo& s)
{
    double p = 0.0;
    for (std::size_t i = 0; i < s.L.size(); ++i)
        p = std::max({p, std::abs(static_cast<double>(s.L[i])), std::abs(static_cast<double>(s.R[i]))});
    return p;
}

double ppoMaxDiff(const PpoStereo& a, const PpoStereo& b)
{
    REQUIRE(a.L.size() == b.L.size());
    double d = 0.0;
    for (std::size_t i = 0; i < a.L.size(); ++i)
    {
        d = std::max(d, std::abs(static_cast<double>(a.L[i]) - static_cast<double>(b.L[i])));
        d = std::max(d, std::abs(static_cast<double>(a.R[i]) - static_cast<double>(b.R[i])));
    }
    return d;
}

/// The B1 null: |a - b| <= 1e-4 x the reference peak, on a reference that sounds.
void ppoRequireNull(const PpoStereo& got, const PpoStereo& ref, const char* what)
{
    const double peak = ppoPeak(ref);
    const double diff = ppoMaxDiff(got, ref);
    long firstOver = -1;
    for (std::size_t i = 0; i < ref.L.size() && firstOver < 0; ++i)
    {
        if (std::abs(static_cast<double>(got.L[i]) - static_cast<double>(ref.L[i])) > 1e-4 * peak
            || std::abs(static_cast<double>(got.R[i]) - static_cast<double>(ref.R[i])) > 1e-4 * peak)
            firstOver = static_cast<long>(i);
    }
    INFO(what << ": max |difference| " << diff << ", reference peak " << peak << ", first over the bar at sample "
              << firstOver);
    REQUIRE(peak > 1e-3);
    CHECK(diff <= 1e-4 * peak);
}

double ppoExciterNorm(ExciterType t)
{
    return (static_cast<int>(t) + 0.5) / static_cast<int>(ExciterType::kCount);
}

ParamID ppoPadParam(int pad, int offset) { return static_cast<ParamID>(padParamId(pad, offset)); }

/// The default kit with pad 0's Size set, as component state.
std::vector<char> ppoKitWithKickSize(float size)
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);
    pads[0].size = size;
    State::KitSnapshot kit;
    for (std::size_t p = 0; p < pads.size(); ++p)
        kit.pads[p] = State::toPadSnapshot(pads[p]);
    Steinberg::MemoryStream stream;
    REQUIRE(State::writeKitBlob(&stream, kit) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

State::KitSnapshot ppoSavedKit(Processor& proc)
{
    Steinberg::MemoryStream stream;
    REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    State::KitSnapshot kit;
    REQUIRE(State::readComponentState(&stream, kit) == Steinberg::kResultOk);
    return kit;
}

} // namespace

TEST_CASE("Membrum_PointAtNoteOnOffsetAppliesFirst", "[membrum][block-rate][params]")
{
    constexpr double kRate = 44100.0;
    constexpr long kTotal = 4 * 512 + 8192;  // the hits ring out over several blocks

    SECTION("a Discrete selector: the note at the point's offset plays the new exciter, one before it the old")
    {
        // Pad 0's exciter Impulse -> Mallet at offset 200 of the block that starts at 512.
        const ParamID exciterId = ppoPadParam(0, kPadExciterType);
        const PpoPoint toMallet{.at = 712, .id = exciterId, .value = ppoExciterNorm(ExciterType::Mallet)};

        // The note at the point's offset against the same note with the selector set in the previous block.
        const auto ref = ppoRender(kRate, 512, kTotal, {{.at = 0, .id = exciterId, .value = toMallet.value}},
                                   {{.at = 712, .pitch = kKickNote, .velocity = 0.9f}});
        for (const int block : {64, 512})
        {
            INFO("host block " << block);
            ppoRequireNull(ppoRender(kRate, block, kTotal, {toMallet}, {{.at = 712, .pitch = kKickNote, .velocity = 0.9f}}),
                           ref, "note at the point's offset vs the selector set a block earlier");
        }

        // A second note-on of pad 0 at offset 100 of the same block keeps the old exciter: the 1-sample render,
        // where every point and note is a call of its own, is the reference.
        const std::vector<PpoNote> twoNotes{{.at = 612, .pitch = kKickNote, .velocity = 0.7f},
                                            {.at = 712, .pitch = kKickNote, .velocity = 0.9f}};
        const auto ref1 = ppoRender(kRate, 1, kTotal, {toMallet}, twoNotes);
        const auto oldOnly = ppoRender(kRate, 1, 712, {}, {{.at = 612, .pitch = kKickNote, .velocity = 0.7f}});
        {
            // The first note, up to the second, is the old exciter's (no point at all).
            PpoStereo head{.L = {ref1.L.begin(), ref1.L.begin() + 712}, .R = {ref1.R.begin(), ref1.R.begin() + 712}};
            ppoRequireNull(head, oldOnly, "the note before the point plays the old exciter (1-sample plan)");
        }
        for (const int block : {64, 512})
        {
            INFO("host block " << block);
            ppoRequireNull(ppoRender(kRate, block, kTotal, {toMallet}, twoNotes), ref1,
                           "notes at offsets 100 and 200, the point at 200, vs the 1-sample plan");
        }
    }

    SECTION("a Continuous strike-latched field: each hit takes the value of the last cell tick before it")
    {
        // The Hi Bongo's Size (pad 24; the kick's pitch envelope hides its Size: 6e-5 between the two values)
        // stepped as the probe sends a step (the held value one sample earlier, then the new value) at offsets
        // 399 / 400 of the block that starts at 512; hits at offsets 100 and 450.
        constexpr int kBongoPad = 24;
        constexpr int kBongoNote = kKickNote + kBongoPad;
        const ParamID sizeId = ppoPadParam(kBongoPad, kPadSize);
        std::array<PadConfig, kNumPads> pads{};
        DefaultKit::apply(pads);
        const double held = static_cast<double>(pads[kBongoPad].size);
        const double next = held > 0.5 ? 0.2 : 0.8;
        const std::vector<PpoPoint> step{{.at = 911, .id = sizeId, .value = held}, {.at = 912, .id = sizeId, .value = next}};
        const std::vector<PpoNote> hits{{.at = 612, .pitch = kBongoNote, .velocity = 0.8f},
                                        {.at = 962, .pitch = kBongoNote, .velocity = 0.9f}};

        // The two Size values sound far apart (the null below can only pass where every hit takes one value).
        const auto heldOnly = ppoRender(kRate, 512, kTotal, {}, hits);
        const auto nextOnly = ppoRender(kRate, 512, kTotal, {{.at = 0, .id = sizeId, .value = next}}, hits);
        REQUIRE(ppoMaxDiff(heldOnly, nextOnly) > 0.1 * ppoPeak(heldOnly));

        // Both hits in one render: host block 64 against 512. At host block 1 a retrigger of the same pad differs
        // without any automation (BR-206, voice retirement is call-granular; phase 4), so the 1-sample plan takes
        // each hit in its own render below.
        const auto ref = ppoRender(kRate, 512, kTotal, step, hits);
        ppoRequireNull(ppoRender(kRate, 64, kTotal, step, hits), ref, "Size step, hits at 100 and 450, 64 vs 512");

        for (const auto& hit : hits)
        {
            const std::vector<PpoNote> one{hit};
            const auto oneRef = ppoRender(kRate, 512, kTotal, step, one);
            for (const int block : {1, 64})
            {
                INFO("hit at " << hit.at << ", host block " << block);
                ppoRequireNull(ppoRender(kRate, block, kTotal, step, one), oneRef, "Size step, one hit, vs 512");
            }
        }
    }
}

TEST_CASE("Membrum_PolicyFollowsStepCount", "[membrum][block-rate][params]")
{
    // Design section 3: a parameter with stepCount > 0 is Discrete, one with stepCount 0 Continuous (Membrum has
    // no MIDI-mapped controller, no trigger and no pedal); no ID keeps the migration policy BlockStart.
    Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const Steinberg::int32 count = controller.getParameterCount();
    REQUIRE(count > 0);
    int discrete = 0;
    int continuous = 0;
    for (Steinberg::int32 i = 0; i < count; ++i)
    {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        const AutomationPolicy policy = Processor::policyOf(info.id);
        INFO("parameter " << info.id << ", stepCount " << info.stepCount);
        if (info.stepCount > 0)
        {
            CHECK(policy == AutomationPolicy::Discrete);
            ++discrete;
        }
        else
        {
            CHECK(policy == AutomationPolicy::Continuous);
            ++continuous;
        }
    }
    CHECK(discrete > 0);
    CHECK(continuous > 0);
    controller.terminate();
}

TEST_CASE("Membrum_PendingValueSavedThenDroppedByLoad", "[membrum][block-rate][params][state][threading]")
{
    // THREADING (deterministic interleaving): at 48 kHz the reference cell is 557 samples, so a Size point at
    // offset 300 of the first 512-sample block waits for the tick at 557, in the next call. The test thread is the
    // message thread between the calls.
    constexpr double kRate = 48000.0;
    constexpr int kBlock = 512;
    ProcessorRig rig(kRate, kBlock);
    Krate::TestSupport::ProcessAllocationDetail::Changes changes(4);
    rig.data.inputParameterChanges = &changes;
    const auto call = [&rig, &changes]() {
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(kBlock);
        rig.data.numSamples = kBlock;
        REQUIRE(rig.proc->process(rig.data) == Steinberg::kResultOk);
        changes.clear();
        rig.events.clear();
    };

    const ParamID sizeId = ppoPadParam(0, kPadSize);
    const float before = rig.proc->voicePoolForTest().padConfig(0).size;
    const float pointValue = before > 0.5f ? 0.2f : 0.9f;
    const float loadedValue = before > 0.5f ? 0.4f : 0.6f;

    changes.add(sizeId, 300, static_cast<double>(pointValue));
    call();
    INFO("Size " << before << ", point " << pointValue << ", loaded " << loadedValue);
    // Pending: the engine has not taken it yet, getState has.
    CHECK(rig.proc->voicePoolForTest().padConfig(0).size == before);
    CHECK(static_cast<float>(ppoSavedKit(*rig.proc).pads[0].sound[kSlotSize]) == pointValue);

    // A state loaded after the point wins over it.
    const auto kit = ppoKitWithKickSize(loadedValue);
    Steinberg::MemoryStream stream(const_cast<char*>(kit.data()), static_cast<Steinberg::TSize>(kit.size()));
    REQUIRE(rig.proc->setState(&stream) == Steinberg::kResultOk);
    CHECK(static_cast<float>(ppoSavedKit(*rig.proc).pads[0].sound[kSlotSize]) == loadedValue);
    for (int i = 0; i < 4; ++i)
        call();
    CHECK(rig.proc->voicePoolForTest().padConfig(0).size == loadedValue);
    CHECK(static_cast<float>(ppoSavedKit(*rig.proc).pads[0].sound[kSlotSize]) == loadedValue);
}

}} // namespace KRATE_UNITY_ID
