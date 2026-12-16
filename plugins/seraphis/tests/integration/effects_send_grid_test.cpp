// ==============================================================================
// Seraphis - the effects send on the reference cell and the absolute chunk grid
// ==============================================================================
// Block-rate audit, task T3.9 (specs/block-rate-audit/tasks/T3.9.md): BR-092,
// BR-093, BR-212.
//
// The send's Bypassed / Active / Draining machine and the macro-composed effects
// targets ran once per process() CALL, so every send transition, the drain exit
// and the macro-composed engage landed on a HOST block start, and the send's
// 512-sample chunk grid kept whatever phase the active and draining spans left
// it at. Both cases below render one absolute script cut several ways and gate
// the renders against the 512-sample one at max |a - b| <= 1e-4 x peak(512):
//
//   Seraphis_SendCycleIsPartitionInvariant (BR-093): engage, drain to Bypassed
//     by energy, re-engage less than 2 s after the bypass (no reset due). Every
//     plan puts a block boundary on each of the three Delay Mix points, so the
//     points arrive at the same sample in every plan; what differed was where
//     the machine took them and where the chunk grid sat after the re-engage.
//   Seraphis_MacroComposedSendEngagesOnTheCellGrid (BR-212, BR-092): a state
//     whose only send level is the Dissolve row (Delay Mix 0), no automation.
//     The composition reads the macros pushed one reference cell earlier (ruling
//     R13 (a)), so a fresh instance engages the send on the SECOND reference-cell
//     tick (sample 512 at 44.1 kHz) in every plan - not at the end of the first
//     host block.
//
// The send state is a private member; it is read through the explicit-
// instantiation access idiom of unit/lifecycle_test.cpp ([temp.spec]: access
// checking does not apply to the names in an explicit instantiation), with the
// member type deduced so the private enum is never named here. Read-only.
//
// NO std::isnan / std::isinf ANYWHERE (the macOS leg builds with -ffast-math).
// ==============================================================================

#include "processor/processor.h"
#include "seraphis_test_fixture.h"

#include "parameters/component_state.h"
#include "parameters/effects_params.h"
#include "plugin_ids.h"

#include "public.sdk/source/common/memorystream.h"

#include <krate/dsp/core/control_clock.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Fixture = SeraphisTest::ProcessorFixture;

// -----------------------------------------------------------------------------
// The access shim (read-only): Processor::fxSendState_.
// -----------------------------------------------------------------------------
struct SendStateTag {
    friend int seraphisSendStateRead(const Seraphis::Processor& processor, SendStateTag);
};

template <auto Member>
struct SendStateBinder {
    friend int seraphisSendStateRead(const Seraphis::Processor& processor, SendStateTag) {
        return static_cast<int>(processor.*Member);
    }
};

template struct SendStateBinder<&Seraphis::Processor::fxSendState_>;

// FxSendState's enumerators in declaration order (processor.h: Bypassed, Active, Draining).
constexpr int kBypassed = 0;
constexpr int kActive = 1;
constexpr int kDraining = 2;

[[nodiscard]] int sendStateOf(const Seraphis::Processor& processor) {
    return seraphisSendStateRead(processor, SendStateTag{});
}

// -----------------------------------------------------------------------------
// One render of an absolute script, cut into the given host blocks.
// -----------------------------------------------------------------------------
constexpr double kSampleRate = 44100.0;
constexpr Steinberg::int32 kMaxBlock = 8192;

struct NoteAt {
    std::size_t position;
    Steinberg::int16 pitch;
};

struct ParamAt {
    std::size_t position;  // a block start in every plan (every ID is BlockStart until T3.11)
    Steinberg::Vst::ParamID id;
    double normalized;
};

struct Render {
    std::vector<float> left, right;
    std::vector<std::size_t> blockEnds;  // absolute end of each host block
    std::vector<int> stateAtEnd;         // fxSendState_ after each host block
    std::size_t chunks = 0;
};

[[nodiscard]] Render renderPlan(const std::vector<std::size_t>& blocks, const std::vector<NoteAt>& notes,
                                const std::vector<ParamAt>& params, const std::string* stateChunk) {
    Fixture fx;
    REQUIRE(fx.prepare(kSampleRate, kMaxBlock) == Steinberg::kResultOk);
    if (stateChunk != nullptr) {
        std::vector<char> bytes(stateChunk->begin(), stateChunk->end());
        Steinberg::MemoryStream in(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
        REQUIRE(fx.proc->setState(&in) == Steinberg::kResultOk);
    }

    Render r;
    std::size_t total = 0;
    for (const std::size_t n : blocks) {
        total += n;
    }
    r.left.reserve(total);
    r.right.reserve(total);
    r.blockEnds.reserve(blocks.size());
    r.stateAtEnd.reserve(blocks.size());

    bool ok = true;
    bool paramsOnBlockStarts = true;
    std::size_t pos = 0;
    for (const std::size_t n : blocks) {
        for (const ParamAt& p : params) {
            if (p.position == pos) {
                fx.setParam(p.id, p.normalized);
            } else if (p.position > pos && p.position < pos + n) {
                paramsOnBlockStarts = false;
            }
        }
        for (const NoteAt& note : notes) {
            if (note.position >= pos && note.position < pos + n) {
                fx.pushEvent(Steinberg::Vst::Event::kNoteOnEvent, note.pitch, 0.8f,
                             static_cast<Steinberg::int32>(note.position - pos));
            }
        }
        ok = ok && (fx.processBlock(static_cast<Steinberg::int32>(n)) == Steinberg::kResultOk);
        r.left.insert(r.left.end(), fx.audioL(), fx.audioL() + n);
        r.right.insert(r.right.end(), fx.audioR(), fx.audioR() + n);
        pos += n;
        r.blockEnds.push_back(pos);
        r.stateAtEnd.push_back(sendStateOf(*fx.proc));
    }
    REQUIRE(ok);
    REQUIRE(paramsOnBlockStarts);
    REQUIRE(fx.checkCanaries());
    r.chunks = fx.proc->sendChunkCountForTest();
    return r;
}

/// Blocks of `size` up to `total`, cut so a block boundary falls on every position in `cuts`.
[[nodiscard]] std::vector<std::size_t> planOf(std::size_t size, std::size_t total, const std::vector<std::size_t>& cuts) {
    std::vector<std::size_t> blocks;
    std::size_t pos = 0;
    while (pos < total) {
        std::size_t boundary = total;
        for (const std::size_t c : cuts) {
            if (c > pos && c < boundary) {
                boundary = c;
            }
        }
        const std::size_t n = std::min(size, boundary - pos);
        blocks.push_back(n);
        pos += n;
    }
    return blocks;
}

/// A repeating irregular sequence up to `total`.
[[nodiscard]] std::vector<std::size_t> varyingPlan(std::size_t total) {
    static constexpr std::size_t kSeq[] = {1, 17, 300, 2048, 64, 999, 7, 4096, 129, 511, 8192, 33};
    std::vector<std::size_t> blocks;
    std::size_t pos = 0;
    std::size_t i = 0;
    while (pos < total) {
        const std::size_t n = std::min(kSeq[i % std::size(kSeq)], total - pos);
        blocks.push_back(n);
        pos += n;
        ++i;
    }
    return blocks;
}

[[nodiscard]] float peakOf(const std::vector<float>& v) {
    float peak = 0.0f;
    for (const float x : v) {
        peak = std::max(peak, std::fabs(x));
    }
    return peak;
}

[[nodiscard]] float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    const std::size_t n = std::min(a.size(), b.size());
    float worst = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        worst = std::max(worst, std::fabs(a[i] - b[i]));
    }
    return worst;
}

/// The bar of both cases: max |a - b| <= 1e-4 x peak(512 render), on both channels.
void requireNulls(const Render& reference, const Render& got) {
    REQUIRE(got.left.size() == reference.left.size());
    REQUIRE(got.right.size() == reference.right.size());
    const float bar = 1.0e-4f * std::max(peakOf(reference.left), peakOf(reference.right));
    const float diffL = maxAbsDiff(reference.left, got.left);
    const float diffR = maxAbsDiff(reference.right, got.right);
    std::size_t firstOver = reference.left.size();
    for (std::size_t i = 0; i < reference.left.size(); ++i) {
        if (std::fabs(reference.left[i] - got.left[i]) > bar || std::fabs(reference.right[i] - got.right[i]) > bar) {
            firstOver = i;
            break;
        }
    }
    INFO("max |a - b|: L " << diffL << ", R " << diffR << " (bar " << bar << "), first over the bar at sample "
                           << firstOver);
    CHECK(diffL <= bar);
    CHECK(diffR <= bar);
}

}  // namespace

// =============================================================================
// BR-093: engage, drain to Bypassed, re-engage - the same render in every plan
// =============================================================================
TEST_CASE("Seraphis_SendCycleIsPartitionInvariant", "[seraphis][block-rate][effects]") {
    // The drain is fed silence and ends on kFxSendDrainFloor. At feedback 0.1 with a 50 ms delay it ends about
    // 0.8 s in (effects_chain_test.cpp, "the drain's energy floor ends the window early"); at the default 250 ms delay
    // it does not end inside 30 000 samples, and a send re-engaged from Draining never shows the chunk-grid phase. So
    // the delay is 50 ms and the re-engage comes 1.5 s after the bypass: the drain has ended by energy, and the
    // Bypassed span is well under kFxSendDrainMs (2 s), so no reset is due at the re-engage.
    constexpr std::size_t kS1 = 4096;           // Delay Mix 1: the send engages
    constexpr std::size_t kS2 = 26146;          // Delay Mix 0: the send drains (fed silence)
    constexpr std::size_t kS3 = kS2 + 66150;    // Delay Mix 1: re-engage from Bypassed, no reset due
    constexpr std::size_t kTotal = kS3 + 44100;
    const std::vector<std::size_t> cuts{kS1, kS2, kS3};
    constexpr double kDelay50msNormalized =
        (50.0 - static_cast<double>(Seraphis::kFxDelayTimeMinMs))
        / static_cast<double>(Seraphis::kFxDelayTimeMaxMs - Seraphis::kFxDelayTimeMinMs);

    const std::vector<NoteAt> notes{{.position = 0, .pitch = 60}, {.position = 0, .pitch = 67}};
    const std::vector<ParamAt> params{
        {.position = 0, .id = Seraphis::kFxDelayFeedbackId, .normalized = 0.1},  // low: the drain ends by energy
        {.position = 0, .id = Seraphis::kFxDelayTimeId, .normalized = kDelay50msNormalized},
        {.position = kS1, .id = Seraphis::kFxDelayMixId, .normalized = 1.0},
        {.position = kS2, .id = Seraphis::kFxDelayMixId, .normalized = 0.0},
        {.position = kS3, .id = Seraphis::kFxDelayMixId, .normalized = 1.0},
    };

    const Render reference = renderPlan(planOf(512, kTotal, cuts), notes, params, nullptr);

    // Non-vacuity: the send ran chunks, and it went Active -> Draining -> Bypassed -> Active
    // between S2 and the end (read after each 512-sample block).
    REQUIRE(reference.chunks > std::size_t{0});
    bool drained = false;
    bool bypassedAfterDrain = false;
    bool reengaged = false;
    for (std::size_t b = 0; b < reference.blockEnds.size(); ++b) {
        const std::size_t end = reference.blockEnds[b];
        const int state = reference.stateAtEnd[b];
        if (end > kS2 && end <= kS3) {
            drained = drained || state == kDraining;
            bypassedAfterDrain = bypassedAfterDrain || (drained && state == kBypassed);
        }
        if (end > kS3 + 1024u) {
            reengaged = reengaged || state == kActive;
        }
    }
    CHECK(drained);
    CHECK(bypassedAfterDrain);
    CHECK(reengaged);
    REQUIRE(peakOf(reference.left) > 1.0e-3f);

    for (const std::size_t size : {std::size_t{7}, std::size_t{100}, std::size_t{441}, std::size_t{1021}}) {
        CAPTURE(size);
        const Render got = renderPlan(planOf(size, kTotal, cuts), notes, params, nullptr);
        requireNulls(reference, got);
    }
}

// =============================================================================
// BR-212 / BR-092: the macro-composed send engages on the second cell tick
// =============================================================================
TEST_CASE("Seraphis_MacroComposedSendEngagesOnTheCellGrid", "[seraphis][block-rate][effects]") {
    // The evolve-life send setup (specs/block-rate-audit/probes): Dream 0, Dissolve 0.4, Delay Mix 0 - the send level
    // is the Dissolve -> FxDelaySend row alone. Built through the plugin's own codec from the default state.
    std::string chunk;
    {
        Fixture fx;
        REQUIRE(fx.prepare(kSampleRate, kMaxBlock) == Steinberg::kResultOk);
        Steinberg::MemoryStream saved;
        REQUIRE(fx.proc->getState(&saved) == Steinberg::kResultOk);
        std::vector<char> bytes(saved.getData(), saved.getData() + saved.getSize());
        Steinberg::MemoryStream in(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
        Seraphis::ComponentState cs;
        REQUIRE(Seraphis::readComponentState(&in, cs) == Steinberg::kResultTrue);
        cs.macro.dream = 0.0f;
        cs.macro.dissolve = 0.4f;
        cs.effects.delayMix = 0.0f;
        Steinberg::MemoryStream out;
        REQUIRE(Seraphis::writeComponentState(cs, &out) == Steinberg::kResultTrue);
        chunk.assign(out.getData(), static_cast<std::size_t>(out.getSize()));
    }

    constexpr std::size_t kTotal = 66150;  // 1.5 s
    const std::vector<NoteAt> notes{{.position = 4410, .pitch = 55}};
    const std::vector<ParamAt> params{};

    // The second reference-cell tick: the first tick composes from the matrix defaults (R13 (a)).
    const std::size_t engageAt = Krate::DSP::ControlClock::referenceTime(512, kSampleRate);

    const auto checkEngage = [engageAt](const Render& r) {
        for (std::size_t b = 0; b < r.blockEnds.size(); ++b) {
            const std::size_t end = r.blockEnds[b];
            CAPTURE(end);
            // The tick at engageAt runs at a slice start, i.e. only once a block covers that sample.
            CHECK(r.stateAtEnd[b] == (end > engageAt ? kActive : kBypassed));
            if (end > 8u * engageAt) {
                break;
            }
        }
    };

    const Render reference = renderPlan(planOf(512, kTotal, {}), notes, params, &chunk);
    REQUIRE(reference.chunks > std::size_t{0});
    REQUIRE(peakOf(reference.left) > 1.0e-3f);
    checkEngage(reference);

    SECTION("32") {
        const Render got = renderPlan(planOf(32, kTotal, {}), notes, params, &chunk);
        checkEngage(got);
        requireNulls(reference, got);
    }
    SECTION("2048") {
        const Render got = renderPlan(planOf(2048, kTotal, {}), notes, params, &chunk);
        checkEngage(got);
        requireNulls(reference, got);
    }
    SECTION("varying") {
        const Render got = renderPlan(varyingPlan(kTotal), notes, params, &chunk);
        checkEngage(got);
        requireNulls(reference, got);
    }
}

}} // namespace KRATE_UNITY_ID
