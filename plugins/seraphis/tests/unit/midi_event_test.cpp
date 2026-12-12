// ==============================================================================
// Seraphis - MIDI event dispatch + block-size invariance tests (T021)
// ==============================================================================
// TEST_CASE("Seraphis_MidiEventTranslation") covers FR-025, FR-026, FR-027,
// FR-031 and FR-034 through the two criteria they answer to:
//
//   SC-022 - MIDI translation, asserted on the ENGINE'S OWN observable surface
//            (getActiveVoiceCount(), dsp/.../seraphis_engine.h:668, and
//            getVoiceState(i), :693) rather than on a wrapper-side counter that
//            could agree with a broken dispatch.
//   SC-008 - block-size invariance, in the SECTION named
//            Seraphis_ProcessorBlockSizeInvariance.
//
// The case deliberately carries NO NaN/Inf injection, which is why this TU is
// absent from the -fno-fast-math list in ../CMakeLists.txt:63-70.
// ==============================================================================

#include "processor/processor.h"
#include "seraphis_test_fixture.h"

#include <render_fingerprint.h>

#include <pluginterfaces/vst/ivstevents.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <span>
#include <string>
#include <vector>

namespace Seraphis {

// -----------------------------------------------------------------------------
// Defined in src/processor/processor.cpp at NAMESPACE scope (deliberately not in
// an anonymous namespace), declared here because SC-022 clause 6's upper clamp
// has NO behavioural proxy: SeraphisEngine::dispatch computes
// `static_cast<float>(e.velocity) / 127.0f` (seraphis_engine.h:1137) and
// SeraphisVoice::noteOn then clamps that to [0, 1] (seraphis_voice.h:527), so a
// mapped 128 and a mapped 127 render BIT-IDENTICAL audio and produce identical
// voice states. The only way to assert "127, not 128" is to call the mapping.
// -----------------------------------------------------------------------------
[[nodiscard]] std::uint8_t mapNoteOnVelocity(float velocity) noexcept;

}  // namespace Seraphis

namespace {

using Steinberg::Vst::Event;

constexpr double kSampleRate = 48000.0;
constexpr Steinberg::int32 kBlock = 512;

/// A note-on velocity comfortably inside (0, 1] that no clamp can move.
constexpr float kNormalVelocity = 0.8f;

[[nodiscard]] Krate::DSP::SeraphisEngine& engineOf(SeraphisTest::ProcessorFixture& fx) {
    Krate::DSP::SeraphisEngine* engine = fx.proc->engineForTest();
    REQUIRE(engine != nullptr);
    return *engine;
}

/// Every slot's allocator state, so two dispatch paths can be compared as a
/// whole rather than through a single aggregate count that could coincide.
[[nodiscard]] std::vector<Krate::DSP::VoiceState> voiceStates(
    const Krate::DSP::SeraphisEngine& engine) {
    std::vector<Krate::DSP::VoiceState> states;
    states.reserve(Krate::DSP::SeraphisEngine::kMaxVoices);
    for (std::size_t v = 0; v < Krate::DSP::SeraphisEngine::kMaxVoices; ++v) {
        states.push_back(engine.getVoiceState(v));
    }
    return states;
}

[[nodiscard]] float maxAbs(const std::vector<float>& v) {
    float peak = 0.0f;
    for (const float s : v) {
        peak = std::max(peak, std::abs(s));
    }
    return peak;
}

struct DiffResult {
    float worst = 0.0f;
    std::size_t index = 0;
};

[[nodiscard]] DiffResult maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    DiffResult out;
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        const float d = std::abs(a[i] - b[i]);
        if (d > out.worst) {
            out.worst = d;
            out.index = i;
        }
    }
    return out;
}

// -----------------------------------------------------------------------------
// SC-008 script
// -----------------------------------------------------------------------------

struct ScriptEvent {
    std::size_t position;  ///< ABSOLUTE sample index within the 4 s render
    bool noteOn;
    Steinberg::int16 pitch;
    float velocity;
};

/// 4 s at 48 kHz. Long enough for the atmosphere tap and the 1024-sample
/// spectral-diffusion latency to be fully inside the compared region.
constexpr std::size_t kTotalSamples = 192000;

/// The reference partition. It is NOT compared with itself - that comparison
/// carries no information.
constexpr std::size_t kReferenceBlock = 512;

/// {1, 7, 64, 65, 512, 2048, 4096, 8192}. 65 puts a partition boundary strictly
/// INSIDE a 64-sample control chunk (SeraphisEngine::kControlChunkSamples = 64,
/// seraphis_engine.h:132) and 4096 and 8192 are the partitions above
/// kMaxBlockSamples = 2048 (:134), i.e. the ones that enter FR-026's
/// sub-division branch. Both facts are ASSERTED below, not assumed.
constexpr std::size_t kPartitions[] = {1, 7, 64, 65, 512, 2048, 4096, 8192};

/// Every position is a non-multiple of every partition above 1, so no event
/// ever lands on a block boundary in any partition (asserted below).
///
/// B1 (block-rate audit): a host delivers the SAME automation curve to every
/// partition, cut into the blocks it happens to use, and a correct plugin
/// renders the same samples. The note script below carries no automation; the
/// automation leg (Seraphis_ProcessorBlockSizeInvarianceAutomation) adds it
/// through the host model of design 7 (BlockEdgeKnots).
constexpr ScriptEvent kScript[] = {
    {.position = 1000, .noteOn = true, .pitch = 60, .velocity = 0.80f},
    {.position = 13337, .noteOn = true, .pitch = 64, .velocity = 0.60f},
    {.position = 40001, .noteOn = true, .pitch = 67, .velocity = 0.90f},
    {.position = 71111, .noteOn = false, .pitch = 60, .velocity = 0.0f},
    {.position = 99999, .noteOn = true, .pitch = 72, .velocity = 0.50f},
    {.position = 133333, .noteOn = false, .pitch = 64, .velocity = 0.0f},
    {.position = 160007, .noteOn = false, .pitch = 67, .velocity = 0.0f},
};

struct Render {
    std::vector<float> left;
    std::vector<float> right;
};

/// One segment of an automation lane in ABSOLUTE sample time: a ramp from `v0`
/// at `p0` to `v1` at `p1`, or (p0 == p1) a single point / step at `p0`.
struct Seg {
    std::size_t p0;
    std::size_t p1;
    double v0;
    double v1;
    Seg(std::size_t from, std::size_t to, double a, double b) : p0(from), p1(to), v0(a), v1(b) {}
};

/// All segments of one parameter, ascending and non-overlapping.
struct Lane {
    Steinberg::Vst::ParamID id;
    std::vector<Seg> segs;
    Lane(Steinberg::Vst::ParamID paramId, std::vector<Seg> segments)
        : id(paramId), segs(std::move(segments)) {}
};

/// A zero-length process() call at an absolute position, with the points it
/// carries (all at offset 0).
struct ZeroCall {
    std::size_t position;
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> points;
    explicit ZeroCall(std::size_t at) : position(at) {}
};

struct Automation {
    std::vector<Lane> lanes;
    std::vector<ZeroCall> zeroCalls;  ///< ascending
};

struct PlanSpec {
    std::vector<std::size_t> pattern;  ///< block sizes, repeated to the end
    std::size_t maxBlock;              ///< the setupProcessing maximum
    PlanSpec(std::vector<std::size_t> blocks, std::size_t maximum)
        : pattern(std::move(blocks)), maxBlock(maximum) {}
};

/// The host model for a ramp (design 7, BlockEdgeKnots): for every host block a
/// segment covers, a point at max(blockStart, p0) and one at
/// min(blockEnd - 1, p1), on the line between the ramp's end values.
void addLanePoints(SeraphisTest::ParameterChanges& params, const Lane& lane, std::size_t blockStart,
                   std::size_t blockEnd) {
    const auto point = [&](std::size_t at, double v, SeraphisTest::MultiPointParamValueQueue*& q) {
        if (q == nullptr) {
            q = &params.addQueue(lane.id);
        }
        q->addTestPoint(static_cast<Steinberg::int32>(at - blockStart), v);
    };
    SeraphisTest::MultiPointParamValueQueue* q = nullptr;
    for (const Seg& s : lane.segs) {
        if (s.p0 > blockEnd - 1u || s.p1 < blockStart) {
            continue;
        }
        const std::size_t a = std::max(blockStart, s.p0);
        const std::size_t b = std::min(blockEnd - 1u, s.p1);
        const auto at = [&](std::size_t x) {
            if (s.p1 == s.p0) {
                return s.v1;
            }
            return s.v0 + (s.v1 - s.v0) * static_cast<double>(x - s.p0) /
                              static_cast<double>(s.p1 - s.p0);
        };
        point(a, at(a), q);
        if (b != a) {
            point(b, at(b), q);
        }
    }
}

/// One complete 4 s render through Processor::process(). `plan.pattern` is the
/// host's block sizes (repeated), `plan.maxBlock` the declared maximum. Every
/// block is cut at a zero-length call position, where the call is made.
///
/// The fixture (and with it the ~33 MB of per-voice capture rings the engine
/// allocates at prepare) is destroyed when this returns, so at most one engine
/// is alive at a time.
[[nodiscard]] Render renderPlan(const PlanSpec& plan, const Automation* automation,
                                bool tempoSynced) {
    SeraphisTest::ProcessorFixture fx;
    REQUIRE(fx.prepare(kSampleRate, static_cast<Steinberg::int32>(plan.maxBlock)) ==
            Steinberg::kResultOk);
    if (tempoSynced) {
        fx.setTempo(120.0, 4, 4, true, true);
    }

    Render out;
    out.left.reserve(kTotalSamples + 8192u);
    out.right.reserve(kTotalSamples + 8192u);

    std::size_t pos = 0;
    std::size_t patternIndex = 0;
    std::size_t zeroIndex = 0;
    while (pos < kTotalSamples) {
        if (automation != nullptr && zeroIndex < automation->zeroCalls.size() &&
            automation->zeroCalls[zeroIndex].position == pos) {
            for (const auto& [id, value] : automation->zeroCalls[zeroIndex].points) {
                fx.params.addQueue(id).addTestPoint(0, value);
            }
            REQUIRE(fx.processBlock(0) == Steinberg::kResultOk);
            ++zeroIndex;
        }
        std::size_t n = plan.pattern[patternIndex % plan.pattern.size()];
        ++patternIndex;
        if (automation != nullptr && zeroIndex < automation->zeroCalls.size() &&
            pos + n > automation->zeroCalls[zeroIndex].position) {
            n = automation->zeroCalls[zeroIndex].position - pos;
        }
        for (const ScriptEvent& e : kScript) {
            if (e.position < pos || e.position >= pos + n) {
                continue;
            }
            const auto offset = static_cast<Steinberg::int32>(e.position - pos);
            if (e.noteOn) {
                fx.events.addNoteOn(e.pitch, e.velocity, offset);
            } else {
                fx.events.addNoteOff(e.pitch, offset);
            }
        }
        if (automation != nullptr) {
            for (const Lane& lane : automation->lanes) {
                addLanePoints(fx.params, lane, pos, pos + n);
            }
        }
        REQUIRE(fx.processBlock(static_cast<Steinberg::int32>(n)) == Steinberg::kResultOk);
        out.left.insert(out.left.end(), fx.audioL(), fx.audioL() + n);
        out.right.insert(out.right.end(), fx.audioR(), fx.audioR() + n);
        pos += n;
    }

    REQUIRE(out.left.size() >= kTotalSamples);
    REQUIRE(fx.checkCanaries());
    out.left.resize(kTotalSamples);
    out.right.resize(kTotalSamples);
    return out;
}

/// One complete 4 s render at a fixed `blockSize` (declared maximum = blockSize).
[[nodiscard]] Render renderAtBlockSize(std::size_t blockSize) {
    return renderPlan(PlanSpec{{blockSize}, blockSize}, nullptr, false);
}

/// 64 sizes in [1, 8192], log-uniform, from the raw engine output only
/// (std::uniform_*_distribution differs between MSVC and libc++).
[[nodiscard]] std::vector<std::size_t> varyingPattern() {
    std::mt19937 rng(0x5EEDu);
    std::vector<std::size_t> sizes;
    sizes.reserve(64);
    for (int i = 0; i < 64; ++i) {
        const double u = static_cast<double>(rng() >> 8) * 0x1.0p-24;
        const double n = std::floor(std::exp(u * std::log(8193.0)));
        sizes.push_back(static_cast<std::size_t>(std::clamp(n, 1.0, 8192.0)));
    }
    return sizes;
}

}  // namespace

TEST_CASE("Seraphis_MidiEventTranslation", "[seraphis][midi]") {

    // -------------------------------------------------------------------------
    // SC-022 clause 1
    // -------------------------------------------------------------------------
    SECTION("clause 1: a NoteOn with velocity > 0 allocates EXACTLY one voice") {
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
        Krate::DSP::SeraphisEngine& engine = engineOf(fx);
        REQUIRE(engine.getActiveVoiceCount() == std::size_t{0});

        fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, 0);
        REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);

        REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});
        REQUIRE(fx.checkCanaries());
    }

    // -------------------------------------------------------------------------
    // SC-022 clause 2 - the WRAPPER's velocity-0 path, not the engine's own
    // guard: FR-031 writes the branch explicitly so this comparison tests
    // Processor::process()'s translation table.
    // -------------------------------------------------------------------------
    SECTION("clause 2: a velocity-0 NoteOn releases IDENTICALLY to a NoteOff") {
        const auto play = [](bool releaseViaVelocityZeroNoteOn) {
            SeraphisTest::ProcessorFixture fx;
            REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
            Krate::DSP::SeraphisEngine& engine = engineOf(fx);

            fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, 0);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);
            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});

            if (releaseViaVelocityZeroNoteOn) {
                fx.pushEvent(Event::kNoteOnEvent, 60, 0.0f, 0);
            } else {
                fx.pushEvent(Event::kNoteOffEvent, 60, 0.0f, 0);
            }
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);
            return voiceStates(engine);
        };

        const std::vector<Krate::DSP::VoiceState> viaVelocityZero = play(true);
        const std::vector<Krate::DSP::VoiceState> viaNoteOff = play(false);

        // Non-vacuity: the release must actually have moved slot 0 off Active,
        // or "identical" would just be "both untouched".
        REQUIRE(viaNoteOff[0] == Krate::DSP::VoiceState::Releasing);
        REQUIRE(viaVelocityZero == viaNoteOff);
    }

    // -------------------------------------------------------------------------
    // SC-022 clause 3
    // -------------------------------------------------------------------------
    SECTION("clause 3: a NoteOff for a note never played is a no-op") {
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
        Krate::DSP::SeraphisEngine& engine = engineOf(fx);

        const std::vector<Krate::DSP::VoiceState> before = voiceStates(engine);

        fx.pushEvent(Event::kNoteOffEvent, 42, 0.0f, 0);
        REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);  // and does not crash

        const std::vector<Krate::DSP::VoiceState> after = voiceStates(engine);
        REQUIRE(after == before);
        REQUIRE(engine.getActiveVoiceCount() == std::size_t{0});
        REQUIRE(fx.checkCanaries());
    }

    // -------------------------------------------------------------------------
    // SC-022 clause 4 - clampOffset (plan 3.2). Both directions are legal
    // inputs from a malformed host and neither may produce a negative slice.
    // -------------------------------------------------------------------------
    SECTION("clause 4: out-of-range sampleOffsets clamp into [0, numSamples]") {
        SECTION("a negative offset clamps to 0 and the note is dispatched") {
            SeraphisTest::ProcessorFixture fx;
            REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
            Krate::DSP::SeraphisEngine& engine = engineOf(fx);

            fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, -5);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);

            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});
            // A negative slice length would have wrapped std::size_t and
            // written far outside the buffer; the guard words prove it did not.
            REQUIRE(fx.checkCanaries());
        }

        SECTION("a past-the-end offset clamps to the last sample and renders cleanly") {
            SeraphisTest::ProcessorFixture fx;
            REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
            Krate::DSP::SeraphisEngine& engine = engineOf(fx);

            fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, kBlock + 10);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);
            REQUIRE(fx.checkCanaries());

            // DOCUMENTED CONSEQUENCE, asserted rather than left ambiguous: the
            // shared BlockEventCursor (plugins/shared/src/processor/
            // block_event_cursor.h, block-rate design 2.2) clamps an offset
            // into [0, numSamples - 1] and drops nothing, so the note is
            // dispatched at the block's LAST sample. VST3 requires
            // sampleOffset < numSamples, so no conforming host can reach this;
            // what the clause guarantees is that the malformed offset is
            // absorbed safely (no negative slice, canaries intact).
            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});

            // ...and the processor is not wedged by it: the next block works.
            fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, 0);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);
            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});
        }
    }

    // -------------------------------------------------------------------------
    // SC-022 clause 5 - the dispatch loop is a WHILE, not an IF.
    //
    // With an `if`, the first pass over the loop breaks on `at > cursor`, the
    // slice ends at 100, and on the next pass only ONE of the two events at
    // offset 100 is dispatched: the second resolves sliceEnd back to the cursor
    // and is stranded, so exactly one voice is allocated. == 2 is the detector.
    // -------------------------------------------------------------------------
    SECTION("clause 5: two events at the SAME offset are both dispatched") {
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
        Krate::DSP::SeraphisEngine& engine = engineOf(fx);

        fx.pushEvent(Event::kNoteOnEvent, 60, kNormalVelocity, 100);
        fx.pushEvent(Event::kNoteOnEvent, 64, kNormalVelocity, 100);
        REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);

        REQUIRE(engine.getActiveVoiceCount() == std::size_t{2});
        REQUIRE(fx.checkCanaries());
    }

    // -------------------------------------------------------------------------
    // SC-022 clause 6 - the velocity floor (plan 1.3 C-3).
    // -------------------------------------------------------------------------
    SECTION("clause 6: the velocity floor of 1 - a tiny NoteOn allocates, never releases") {
        SECTION("velocity strictly inside (0, 1/127) allocates a voice") {
            SeraphisTest::ProcessorFixture fx;
            REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
            Krate::DSP::SeraphisEngine& engine = engineOf(fx);

            // 0.003f * 127 = 0.381: a TRUNCATING uint8(velocity * 127) yields 0,
            // and SeraphisEngine::noteOn maps velocity 0 to noteOff
            // (seraphis_engine.h:374-377) - a note-on that RELEASES. The
            // rounding + floor of 1 is what this assertion detects.
            fx.pushEvent(Event::kNoteOnEvent, 60, 0.003f, 0);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);

            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});
        }

        SECTION("velocity 1/127 allocates a voice") {
            SeraphisTest::ProcessorFixture fx;
            REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
            Krate::DSP::SeraphisEngine& engine = engineOf(fx);

            fx.pushEvent(Event::kNoteOnEvent, 60, 1.0f / 127.0f, 0);
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);

            REQUIRE(engine.getActiveVoiceCount() == std::size_t{1});
        }

        SECTION("the mapping itself: 1/127 -> 1, 1.0 -> 127 (not 128), (0,1/127) -> 1") {
            REQUIRE(Seraphis::mapNoteOnVelocity(0.003f) == std::uint8_t{1});
            REQUIRE(Seraphis::mapNoteOnVelocity(1.0f / 127.0f) == std::uint8_t{1});
            // The UPPER clamp. Without it the mapping yields 128
            // (1.0 * 127 + 0.5 = 127.5), which is out of MIDI range.
            REQUIRE(Seraphis::mapNoteOnVelocity(1.0f) == std::uint8_t{127});
            // Sanity anchors either side of the midpoint.
            REQUIRE(Seraphis::mapNoteOnVelocity(100.0f / 127.0f) == std::uint8_t{100});
            REQUIRE(Seraphis::mapNoteOnVelocity(0.5f) == std::uint8_t{64});
        }
    }

    // -------------------------------------------------------------------------
    // SC-008 - block-size invariance.
    // -------------------------------------------------------------------------
    SECTION("Seraphis_ProcessorBlockSizeInvariance") {
        // REQUIRED COVERAGE, ASSERTED NOT ASSUMED.
        REQUIRE(65u % Krate::DSP::SeraphisEngine::kControlChunkSamples != 0u);
        REQUIRE(std::find(std::begin(kPartitions), std::end(kPartitions), std::size_t{65}) !=
                std::end(kPartitions));
        // 4096 and 8192 are the partitions above kMaxBlockSamples, i.e. the ones
        // that exercise FR-026's sub-division branch.
        REQUIRE(4096u > Krate::DSP::SeraphisEngine::kMaxBlockSamples);
        REQUIRE(std::find(std::begin(kPartitions), std::end(kPartitions), std::size_t{4096}) !=
                std::end(kPartitions));
        REQUIRE(std::find(std::begin(kPartitions), std::end(kPartitions), std::size_t{8192}) !=
                std::end(kPartitions));
        REQUIRE(std::find(std::begin(kPartitions), std::end(kPartitions), kReferenceBlock) !=
                std::end(kPartitions));

        // Events must never coincide with a block boundary in ANY partition, or
        // the sub-division path would go unexercised for that partition.
        for (const ScriptEvent& e : kScript) {
            for (const std::size_t block : kPartitions) {
                if (block == 1u) {
                    continue;  // every index is a multiple of 1
                }
                CAPTURE(e.position, block);
                REQUIRE(e.position % block != 0u);
            }
        }

        const Render reference = renderAtBlockSize(kReferenceBlock);
        REQUIRE(reference.left.size() == kTotalSamples);
        REQUIRE(reference.right.size() == kTotalSamples);

        // Non-vacuity: two silences are trivially invariant.
        const float referencePeak = std::max(maxAbs(reference.left), maxAbs(reference.right));
        CAPTURE(referencePeak);
        REQUIRE(referencePeak > 1.0e-4f);

        // The fixed partitions, then a varying sequence (prepared at 8192) and
        // blocks of 512 under a declared maximum of 8192.
        std::vector<PlanSpec> plans;
        plans.reserve(std::size(kPartitions) + 1u);
        for (const std::size_t block : kPartitions) {
            if (block != kReferenceBlock) {
                plans.emplace_back(std::vector<std::size_t>{block}, block);
            }
        }
        plans.emplace_back(varyingPattern(), 8192);
        plans.emplace_back(std::vector<std::size_t>{kReferenceBlock}, 8192);

        for (std::size_t planIndex = 0; planIndex < plans.size(); ++planIndex) {
            CAPTURE(planIndex, plans[planIndex].pattern.front(), plans[planIndex].maxBlock);
            const Render got = renderPlan(plans[planIndex], nullptr, false);
            REQUIRE(got.left.size() == kTotalSamples);

            // PRIMARY GATE: max absolute per-sample difference over ALL samples,
            // per channel. This is the shape Phase 7 shipped
            // (specs/seraphis-phase7-voice-engine/compliance.md:180).
            const DiffResult dl = maxAbsDiff(got.left, reference.left);
            const DiffResult dr = maxAbsDiff(got.right, reference.right);
            CAPTURE(dl.worst, dl.index, dr.worst, dr.index);
            REQUIRE(dl.worst <= 1.0e-5f);
            REQUIRE(dr.worst <= 1.0e-5f);

            // SECONDARY, WARN-ONLY - it MUST NOT gate. compareFingerprints
            // samples only 32 checkpoints (tests/test_helpers/
            // render_fingerprint.h:46) so it can miss a localised divergence,
            // and its kMetricTolerance = 1e-5 relative bound (:52) was measured
            // for the cross-toolchain spread of the SAME computation, not of a
            // re-partitioned one.
            const auto aggregate = Krate::DSP::TestUtils::compareFingerprints(
                Krate::DSP::TestUtils::fingerprintRender(std::span<const float>(got.left)),
                Krate::DSP::TestUtils::fingerprintRender(std::span<const float>(reference.left)));
            if (!aggregate.withinTolerance()) {
                WARN("SC-008 secondary (non-gating) fingerprint drift at block "
                     << plans[planIndex].pattern.front() << " (plan " << planIndex
                     << "): worstMetricRelativeError="
                     << aggregate.worstMetricRelativeError
                     << " worstSampleError=" << aggregate.worstSampleError << " "
                     << aggregate.detail);
            }
        }
    }
}

// -----------------------------------------------------------------------------
// Block-rate T3.11 (design 2.4, bar B4, BR-126 adopted here): a call with no
// samples still applies the events it carries. A note-off sent in a
// numSamples = 0 call must release the voice exactly as the same note-off at
// offset 0 of the next rendered block does. Before the zero-length rule the
// call's events were dropped and the voice held.
// -----------------------------------------------------------------------------
TEST_CASE("Seraphis_ZeroLengthCallAppliesNotes", "[seraphis][midi][block-rate]") {
    // 0.5 s held, then 2 s after the release (48 kHz, 512-sample blocks).
    constexpr std::size_t kHeldBlocks = 48;
    constexpr std::size_t kTailBlocks = 188;
    constexpr std::size_t kHeldSamples = kHeldBlocks * static_cast<std::size_t>(kBlock);
    constexpr std::size_t kTotal = (kHeldBlocks + kTailBlocks) * static_cast<std::size_t>(kBlock);

    // Fast envelope stages and no reverb, body, body-cloud or atmosphere tail
    // (the body keeps ringing after a note-off by design, seraphis_voice.h
    // noteOff()), so the release is measurable within 2 s. The same setup in
    // both renders.
    const auto setup = [](SeraphisTest::ParameterChanges& params) {
        params.addQueue(Seraphis::kEnvStage0MsId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kEnvStage1MsId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kEnvReleaseMsId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kAetherMixId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kAtmosLevelId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kBodyCloudMixId).addTestPoint(0, 0.0);
        params.addQueue(Seraphis::kBodyMixId).addTestPoint(0, 0.0);
    };

    const auto play = [&](bool noteOffInZeroLengthCall) {
        SeraphisTest::ProcessorFixture fx;
        REQUIRE(fx.prepare(kSampleRate, kBlock) == Steinberg::kResultOk);
        fx.renderBlocks(kHeldBlocks, static_cast<std::size_t>(kBlock),
                        [&](std::size_t b, Krate::Test::EventList& events,
                            SeraphisTest::ParameterChanges& params) {
                            if (b == 0) {
                                setup(params);
                                Event e{};
                                e.type = Event::kNoteOnEvent;
                                e.noteOn.pitch = 60;
                                e.noteOn.velocity = kNormalVelocity;
                                e.noteOn.noteId = -1;
                                events.addEvent(e);
                            }
                        });
        if (noteOffInZeroLengthCall) {
            fx.pushEvent(Event::kNoteOffEvent, 60, 0.0f, 0);
            REQUIRE(fx.processBlock(0) == Steinberg::kResultOk);
        }
        fx.renderBlocks(kTailBlocks, static_cast<std::size_t>(kBlock),
                        [&](std::size_t b, Krate::Test::EventList& events,
                            SeraphisTest::ParameterChanges& /*params*/) {
                            if (b == 0 && !noteOffInZeroLengthCall) {
                                Event e{};
                                e.type = Event::kNoteOffEvent;
                                e.noteOff.pitch = 60;
                                e.noteOff.noteId = -1;
                                events.addEvent(e);
                            }
                        });
        REQUIRE(fx.capturedL.size() == kTotal);
        REQUIRE(fx.checkCanaries());
        Render out;
        out.left = fx.capturedL;
        out.right = fx.capturedR;
        return out;
    };

    const Render zeroLength = play(true);
    const Render nextBlock = play(false);

    const auto peakOf = [](const Render& r, std::size_t from, std::size_t to) {
        float peak = 0.0f;
        for (std::size_t i = from; i < to; ++i) {
            peak = std::max({peak, std::abs(r.left[i]), std::abs(r.right[i])});
        }
        return peak;
    };

    // The held level: the last block before the note-off. Non-vacuity.
    const float held = peakOf(nextBlock, kHeldSamples - static_cast<std::size_t>(kBlock), kHeldSamples);
    CAPTURE(held);
    REQUIRE(held > 1.0e-3f);

    // The reference releases: the last 0.5 s (kHeldSamples long) is below
    // -100 dB of the held level.
    const std::size_t lastHalfSecond = kTotal - kHeldSamples;
    const float tailRef = peakOf(nextBlock, lastHalfSecond, kTotal);
    CAPTURE(tailRef);
    REQUIRE(tailRef <= held * 1.0e-5f);

    // The zero-length call released the voice too ...
    const float tailZero = peakOf(zeroLength, lastHalfSecond, kTotal);
    CAPTURE(tailZero);
    REQUIRE(tailZero <= held * 1.0e-5f);

    // ... exactly as the note-off at offset 0 of the next block did.
    const float peak = std::max(peakOf(nextBlock, 0, kTotal), peakOf(zeroLength, 0, kTotal));
    const DiffResult dl = maxAbsDiff(zeroLength.left, nextBlock.left);
    const DiffResult dr = maxAbsDiff(zeroLength.right, nextBlock.right);
    CAPTURE(peak, dl.worst, dl.index, dr.worst, dr.index);
    REQUIRE(dl.worst <= 1.0e-4f * peak);
    REQUIRE(dr.worst <= 1.0e-4f * peak);
}

// -----------------------------------------------------------------------------
// Block-rate T6.15 (BR-151, bar B1): the same automation curve, cut into the
// blocks a host happens to use, renders the same samples. Automation is placed
// in absolute sample time and delivered through the host model of design 7
// (addLanePoints): ramps as knots at every block they cover, a step on a list
// parameter as one point at its offset, and a zero-length call carrying a point.
// -----------------------------------------------------------------------------
namespace {

constexpr double kDiscreteStepNext = 1.0;  ///< Morph Travel Mode: External (0) -> Spline (1)

/// The note script plus automation on a master gain ramp, two macros, a Cloud
/// parameter, a list step and one zero-length call. `withZeroCallPoint` = false
/// leaves the zero-length call in place (every plan is cut there) but drops the
/// point it carries.
[[nodiscard]] Automation makeAutomation(bool withZeroCallPoint, bool tempoSynced) {
    Automation a;
    a.lanes.push_back({Seraphis::kMasterGainId, {{0, 0, 0.8, 0.8}, {150011, 185001, 0.8, 0.55}}});
    a.lanes.push_back({Seraphis::kMacroDreamId, {{0, 0, 0.3, 0.3}, {20011, 90007, 0.3, 0.9}}});
    a.lanes.push_back({Seraphis::kMacroDissolveId,
                       {{0, 0, 0.2, 0.2}, {50021, 120011, 0.2, 0.85}, {125003, 140009, 0.85, 0.1}}});
    a.lanes.push_back({Seraphis::kCloudTiltId, {{0, 0, 0.5, 0.5}, {30011, 70001, 0.5, 0.8}}});
    a.lanes.push_back({Seraphis::kMorphTravelModeId, {{61001, 61001, kDiscreteStepNext, kDiscreteStepNext}}});
    if (tempoSynced) {
        a.lanes.push_back({Seraphis::kMorphSyncId, {{0, 0, 1.0, 1.0}}});
    }
    ZeroCall z(188003);
    if (withZeroCallPoint) {
        z.points.emplace_back(Seraphis::kMacroDreamId, 0.5);
    }
    a.zeroCalls.push_back(z);
    return a;
}

/// Every position of the automation (ramp ends, steps, the zero-length call) is
/// a non-multiple of every partition above 1.
void requireAutomationOffBoundaries(const Automation& a) {
    std::vector<std::size_t> positions;
    for (const Lane& lane : a.lanes) {
        for (const Seg& s : lane.segs) {
            if (s.p0 != 0) {
                positions.push_back(s.p0);
            }
            if (s.p1 != 0) {
                positions.push_back(s.p1);
            }
        }
    }
    for (const ZeroCall& z : a.zeroCalls) {
        positions.push_back(z.position);
    }
    for (const std::size_t p : positions) {
        for (const std::size_t block : kPartitions) {
            if (block == 1u) {
                continue;
            }
            CAPTURE(p, block);
            REQUIRE(p % block != 0u);
        }
    }
}

[[nodiscard]] float peakOfRender(const Render& r) {
    return std::max(maxAbs(r.left), maxAbs(r.right));
}

/// B1 bar: per channel, max |a - b| <= 1e-4 * refPeak.
void requireNullsAgainst(const Render& reference, const Render& got, float refPeak) {
    const DiffResult dl = maxAbsDiff(got.left, reference.left);
    const DiffResult dr = maxAbsDiff(got.right, reference.right);
    CAPTURE(refPeak, dl.worst, dl.index, dr.worst, dr.index);
    REQUIRE(dl.worst <= 1.0e-4f * refPeak);
    REQUIRE(dr.worst <= 1.0e-4f * refPeak);
}

[[nodiscard]] std::vector<PlanSpec> automationPlans(const std::vector<std::size_t>& sizes) {
    std::vector<PlanSpec> plans;
    plans.reserve(sizes.size() + 2u);
    for (const std::size_t block : sizes) {
        plans.emplace_back(std::vector<std::size_t>{block}, block);
    }
    plans.emplace_back(varyingPattern(), 8192);
    plans.emplace_back(std::vector<std::size_t>{kReferenceBlock}, 8192);
    return plans;
}

}  // namespace

TEST_CASE("Seraphis_ProcessorBlockSizeInvarianceAutomation", "[seraphis][midi][block-rate]") {
    const Automation automation = makeAutomation(true, false);
    requireAutomationOffBoundaries(automation);

    // The class-(a)-lane list step must really be a list parameter, or the
    // single-point step below would be a Continuous jump.
    REQUIRE(Seraphis::kMorphTravelModeId == 403u);

    const PlanSpec reference512{{kReferenceBlock}, kReferenceBlock};
    const Render reference = renderPlan(reference512, &automation, false);
    const float refPeak = peakOfRender(reference);
    CAPTURE(refPeak);
    REQUIRE(refPeak > 1.0e-4f);

    SECTION("non-vacuity") {
        // The automation changes the render ...
        const Render notesOnly = renderPlan(reference512, nullptr, false);
        const DiffResult dl = maxAbsDiff(reference.left, notesOnly.left);
        const DiffResult dr = maxAbsDiff(reference.right, notesOnly.right);
        CAPTURE(dl.worst, dr.worst);
        REQUIRE(std::max(dl.worst, dr.worst) > 1.0e-2f * refPeak);

        // ... and so does the point of the zero-length call.
        const Automation without = makeAutomation(false, false);
        const Render noPoint = renderPlan(reference512, &without, false);
        const DiffResult zl = maxAbsDiff(reference.left, noPoint.left);
        const DiffResult zr = maxAbsDiff(reference.right, noPoint.right);
        CAPTURE(zl.worst, zr.worst);
        REQUIRE(std::max(zl.worst, zr.worst) > 0.0f);
        REQUIRE(std::max(zl.index, zr.index) >= 188003u);
    }

    SECTION("partitions") {
        const std::vector<PlanSpec> plans = automationPlans({1, 7, 64, 65, 2048, 4096, 8192});
        for (std::size_t planIndex = 0; planIndex < plans.size(); ++planIndex) {
            CAPTURE(planIndex, plans[planIndex].pattern.front(), plans[planIndex].maxBlock);
            const Render got = renderPlan(plans[planIndex], &automation, false);
            requireNullsAgainst(reference, got, refPeak);
        }
    }
}

TEST_CASE("Seraphis_ProcessorBlockSizeInvarianceAutomationSynced", "[seraphis][midi][block-rate]") {
    // Tempo-synced travel: a constant 120 bpm with no musical position is what
    // the fixture can deliver.
    const Automation automation = makeAutomation(true, true);
    const PlanSpec reference512{{kReferenceBlock}, kReferenceBlock};
    const Render reference = renderPlan(reference512, &automation, true);
    const float refPeak = peakOfRender(reference);
    CAPTURE(refPeak);
    REQUIRE(refPeak > 1.0e-4f);

    const std::vector<PlanSpec> plans = {PlanSpec{{7}, 7}, PlanSpec{{4096}, 4096},
                                         PlanSpec{varyingPattern(), 8192}};
    for (std::size_t planIndex = 0; planIndex < plans.size(); ++planIndex) {
        CAPTURE(planIndex, plans[planIndex].pattern.front(), plans[planIndex].maxBlock);
        const Render got = renderPlan(plans[planIndex], &automation, true);
        requireNullsAgainst(reference, got, refPeak);
    }
}
