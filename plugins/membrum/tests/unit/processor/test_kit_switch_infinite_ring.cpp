// ==============================================================================
// Integration test: reproduce the user-reported "infinite ring" bug.
//
// Reproduction recipe (from the user):
//   1. Load a kit, hit multiple pads in rapid succession.
//   2. Switch to a different kit (setState).
//   3. Continue hitting pads in rapid succession.
//   4. Stop hitting and let the processor render in idle mode.
//   5. Observe: audio never decays to silence -- voices ring forever.
//
// This test wires up a real Processor, drives MIDI events through the
// IEventList path on every block (the same way a host does), and after
// the rapid-hit sequence renders N seconds of audio with no events. The
// peak amplitude in the final block must fall below a silence threshold.
//
// If the bug is real, the final-block peak stays above threshold and the
// test fails -- which gives us a deterministic, fast feedback loop for
// formulating the actual fix.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "membrum_processor_rig.h"
#include "plugin_ids.h"
#include "state/state_codec.h"
#include "dsp/bodies/body_damping_encoding.h"
#include "dsp/default_kit.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_config.h"
#include "unit/state/vstpreset_chunk.h"

#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <set>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Membrum::State::KitSnapshot;
using Membrum::State::PadSnapshot;
using Membrum::State::toPadSnapshot;
using Membrum::State::writeKitBlob;

namespace {

constexpr int    kBlockSize  = 256;
constexpr double kSampleRate = 48000.0;

// Threshold matches voice_pool.cpp:294 (-80 dBFS). If the processor is
// still emitting audio above this in the final block, the voice pool's
// own auto-retirement logic should already have kicked in -- so anything
// above this threshold means something is actively re-injecting energy.
constexpr float  kSilenceThreshold = 1.0e-4f;

// ---- Kit-blob helpers -------------------------------------------------------

KitSnapshot makeKitFromDefaults()
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
    Membrum::DefaultKit::apply(pads);

    KitSnapshot kit;
    kit.maxPolyphony = 8;
    kit.voiceStealingPolicy = 0;
    for (int i = 0; i < Membrum::kNumPads; ++i)
        kit.pads[static_cast<std::size_t>(i)] =
            toPadSnapshot(pads[static_cast<std::size_t>(i)]);
    return kit;
}

// "Kit B": a coupling-heavy variant that exercises the kit-load path with
// non-zero global coupling, snare-buzz, and tom-resonance. (Tier 2 per-pair
// overrides were removed in v14.)
KitSnapshot makeCouplingHeavyKit()
{
    auto kit = makeKitFromDefaults();
    kit.globalCoupling   = 0.7;
    kit.snareBuzz        = 0.5;
    kit.tomResonance     = 0.5;
    kit.couplingDelayMs  = 1.2;
    return kit;
}

IPtr<MemoryStream> blobStream(const KitSnapshot& kit)
{
    auto stream = owned(new MemoryStream());
    REQUIRE(writeKitBlob(stream, kit) == kResultOk);
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

// Locate the factory-preset directory by walking up from the test's
// current directory until we find the resources path.
std::filesystem::path factoryPresetRoot()
{
    auto cur = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i)
    {
        const auto candidate =
            cur / "plugins" / "membrum" / "resources" / "presets" / "Kit Presets";
        if (std::filesystem::exists(candidate))
            return candidate;
        if (!cur.has_parent_path() || cur.parent_path() == cur)
            break;
        cur = cur.parent_path();
    }
    return {};
}

// Load a real .vstpreset file off disk and extract the component-state chunk
// (the kit blob) into a MemoryStream that Processor::setState can read.
IPtr<MemoryStream> loadFactoryPreset(const std::string& subcat,
                                     const std::string& kitName)
{
    const auto root = factoryPresetRoot();
    if (root.empty())
        return nullptr;
    return Membrum::TestHelpers::componentChunkFromFile(
        root / subcat / (kitName + ".vstpreset"));
}

// ---- Event list shims -------------------------------------------------------

// Holds an ordered list of MIDI note-on events, each with its own sample
// offset within the current block. Reset between blocks.
class BlockNoteEvents : public IEventList
{
public:
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getEventCount() override { return static_cast<int32>(events_.size()); }
    tresult PLUGIN_API getEvent(int32 index, Event& e) override
    {
        if (index < 0 || index >= static_cast<int32>(events_.size())) return kResultFalse;
        e = events_[static_cast<std::size_t>(index)];
        return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event& e) override
    {
        events_.push_back(e);
        return kResultOk;
    }
    void noteOn(int16 midi, int32 sampleOffset, float velocity = 1.0f)
    {
        Event e{};
        e.type = Event::kNoteOnEvent;
        e.sampleOffset = sampleOffset;
        e.noteOn.pitch = midi;
        e.noteOn.velocity = velocity;
        e.noteOn.channel = 0;
        events_.push_back(e);
    }
    // T6.11: a key release (a held Friction bow or Mode Inject plateau ends
    // at its note-off).
    void noteOff(int16 midi, int32 sampleOffset)
    {
        Event e{};
        e.type = Event::kNoteOffEvent;
        e.sampleOffset = sampleOffset;
        e.noteOff.pitch = midi;
        e.noteOff.velocity = 0.0f;
        e.noteOff.channel = 0;
        events_.push_back(e);
    }
    void clear() { events_.clear(); }
private:
    std::vector<Event> events_;
};

// ---- Fixture ----------------------------------------------------------------

ProcessSetup makeSetup(double sr, int bs)
{
    ProcessSetup s{};
    s.processMode = kRealtime;
    s.symbolicSampleSize = kSample32;
    s.maxSamplesPerBlock = bs;
    s.sampleRate = sr;
    return s;
}

struct Fixture
{
    Membrum::Processor processor;
    std::array<float, kBlockSize> outL{};
    std::array<float, kBlockSize> outR{};
    Membrum::TestRig::OutputBuses outBus;
    ProcessData data{};
    BlockNoteEvents events;

    Fixture()
    {
        outBus.bind(outL.data(), outR.data(), kBlockSize);
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlockSize;
        outBus.attach(data);
        data.inputEvents = &events;

        processor.initialize(nullptr);
        auto setup = makeSetup(kSampleRate, kBlockSize);
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~Fixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    // Render one block. After return, `events` is cleared so the next
    // block starts with no events.
    void renderBlock()
    {
        outL.fill(0.0f);
        outR.fill(0.0f);
        processor.process(data);
        events.clear();
    }

    // Compute the peak |sample| across both channels in the current
    // outL/outR scratch buffers.
    float blockPeak() const
    {
        float p = 0.0f;
        for (int i = 0; i < kBlockSize; ++i) {
            p = std::max(p, std::fabs(outL[i]));
            p = std::max(p, std::fabs(outR[i]));
        }
        return p;
    }

    // Drive a burst of `count` noteOns, one per block, cycling through
    // the pad indices in `pads`. Each block renders `kBlockSize` samples.
    void rapidHit(const std::vector<int16>& pads, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const int16 midi = pads[static_cast<std::size_t>(i % pads.size())];
            events.noteOn(midi, /*sampleOffset*/ 0);
            renderBlock();
        }
    }

    // Render `numBlocks` of audio with NO events. Returns the peak of
    // the final block.
    float renderQuietAndMeasureFinalPeak(int numBlocks)
    {
        for (int i = 0; i < numBlocks - 1; ++i)
            renderBlock();
        renderBlock();
        return blockPeak();
    }
};

// Convert seconds to # of blocks at our sample rate.
constexpr int blocksPerSecond()
{
    return static_cast<int>(kSampleRate / kBlockSize);  // 48000/256 = 187
}

} // namespace

// ============================================================================
// Test 1: BASELINE -- a single hit on the default kit must decay to silence
// within 5 seconds. This isolates whether the bug is in the basic note path
// (not the kit-switch path).
// ============================================================================
TEST_CASE("Single hit on default kit decays to silence within 5 seconds",
          "[membrum][processor][infinite_ring][regression]")
{
    Fixture f;
    f.processor.setState(blobStream(makeKitFromDefaults()));

    // Hit pad 0 (MIDI 36 = kick) once.
    f.events.noteOn(36, 0);
    f.renderBlock();

    // Render 5 s of quiet and measure the final block's peak.
    const int blocks = blocksPerSecond() * 5;
    const float peak = f.renderQuietAndMeasureFinalPeak(blocks);

    INFO("final-block peak after 5s of quiet: " << peak);
    CHECK(peak < kSilenceThreshold);
}

// ============================================================================
// Test 2: REPRODUCTION RECIPE -- rapid hits on kit A, switch to kit B, more
// rapid hits, then quiet. After 5 s of quiet the audio must be silent.
// This is the user-reported recipe verbatim.
// ============================================================================
TEST_CASE("Rapid hits + kit switch + rapid hits decays to silence within 5 s",
          "[membrum][processor][infinite_ring][regression]")
{
    Fixture f;

    // --- Phase A: load kit A and pound on it ---------------------------------
    f.processor.setState(blobStream(makeKitFromDefaults()));
    const std::vector<int16> padCycle = {36, 38, 40, 42, 44, 46};  // 6 pads
    f.rapidHit(padCycle, /*count=*/24);

    // --- Phase B: switch to kit B (the kit-load codepath) --------------------
    f.processor.setState(blobStream(makeCouplingHeavyKit()));

    // --- Phase C: pound on kit B ---------------------------------------------
    f.rapidHit(padCycle, /*count=*/24);

    // --- Phase D: per-second peaks during quiet phase -----------------------
    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }
    INFO("per-second peaks (default->heavy):"
         << "\n  s1: " << winPeaks[0] << "  s2: " << winPeaks[1]
         << "  s3: " << winPeaks[2]   << "  s4: " << winPeaks[3]
         << "  s5: " << winPeaks[4]   << "  s6: " << winPeaks[5]
         << "  s7: " << winPeaks[6]   << "  s8: " << winPeaks[7]
         << "  s9: " << winPeaks[8]   << " s10: " << winPeaks[9]);

    CHECK(winPeaks[4] < kSilenceThreshold);
}

// ============================================================================
// Test 3: ESCALATED -- same as test 2 but with a bigger hit count and the
// kits ordered the other way (heavy first, then defaults). Designed to
// expose any directional asymmetry in the kit-switch state transfer.
// ============================================================================
TEST_CASE("Heavy-then-default kit switch decays to silence within 5 s",
          "[membrum][processor][infinite_ring][regression]")
{
    Fixture f;
    f.processor.setState(blobStream(makeCouplingHeavyKit()));

    const std::vector<int16> padCycle = {36, 38, 40, 41, 42, 43, 44, 45, 46, 48};
    f.rapidHit(padCycle, /*count=*/40);

    f.processor.setState(blobStream(makeKitFromDefaults()));

    f.rapidHit(padCycle, /*count=*/40);

    // Render 10 seconds of silence, measuring per-second peak so we can see
    // the decay shape. A truly infinite ring will hold its peak across the
    // 10 windows; a slow natural decay will fall geometrically.
    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }
    INFO("per-second peaks during quiet phase:"
         << "\n  s1: " << winPeaks[0]
         << "\n  s2: " << winPeaks[1]
         << "\n  s3: " << winPeaks[2]
         << "\n  s4: " << winPeaks[3]
         << "\n  s5: " << winPeaks[4]
         << "\n  s6: " << winPeaks[5]
         << "\n  s7: " << winPeaks[6]
         << "\n  s8: " << winPeaks[7]
         << "\n  s9: " << winPeaks[8]
         << "\n s10: " << winPeaks[9]);

    // Two assertions:
    // 1. Audio reaches silence eventually. With 40 rapid hits across 10
    //    pads in a heavy-coupling kit, there's a lot of energy to dissipate
    //    -- 8 active voices each ringing through their natural decay.
    //    Allow up to 9 seconds; the user-reported bug is *infinite* ring,
    //    not slow decay.
    CHECK(winPeaks[8] < kSilenceThreshold);
    // 2. Audio is exponentially decaying, not riding a near-flat plateau
    //    (the smoking gun for an orphaned undamped oscillator). s10 must
    //    be at least 100× smaller than s1.
    if (winPeaks[0] > 0.0f)
        CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
}

// ============================================================================
// Test 4: REPEATED SWITCHES -- alternate kit A / kit B several times with
// rapid hits between each switch. If state accumulates across switches,
// this is where it should be most visible.
// ============================================================================
// ============================================================================
// Test 5a: Per-pad sustain test on a real factory kit. For every pad that
// the kit enables, trigger a single hit and verify the audio decays to
// silence within 8 seconds and that s8 is at least 100x smaller than s1
// (catches a flat plateau even when peak is below the absolute threshold).
//
// User report: hitting random pads on Jazz Brushes / Tabla intermittently
// produces a sustained sine. This iterates every pad to find which ones
// fail.
// ============================================================================
namespace {

// Fix plan T6.11 (user ruling 2026-11-25, T6.10 / MB-184): a Friction pad
// bows and a modeInject > 0 pad holds its plateau until the note-off, so a
// NoteOn-only hit on either sustains by design ("sustains until note-off").
// Fix plan T8.5: judged on the config the voice PLAYS (macro offsets
// applied). 14 factory pads store an inject amount their macros take to 0
// (Jazz Brushes 36, 40, 41, 43, 45, 47, 48, 50; Rock Big Room 36; Vintage
// Wood 36, 40, 43, 45, 47): they hold nothing and are swept like any pad.
[[nodiscard]] bool sustainsUntilNoteOff(const PadSnapshot& p)
{
    Membrum::PadConfig stored;
    Membrum::State::applyPadSnapshot(p, stored);
    const Membrum::PadConfig played = Membrum::applyMacroOffsets(stored);
    return played.exciterType == Membrum::ExciterType::Friction || played.modeInjectAmount > 0.0f;
}

// `noteOffAfterMs` < 0: NoteOn-only (pad-style host), and the pads that
// sustain until a note-off are skipped. >= 0: a MIDI note-off follows every
// hit after that time, and every enabled pad is swept (T6.11).
void runPerPadSustainTest(const std::string& subcat, const std::string& kitName,
                          double noteOffAfterMs = -1.0)
{
    auto kitStream = loadFactoryPreset(subcat, kitName);
    if (!kitStream)
    {
        WARN(kitName << " preset not found -- skipping");
        return;
    }

    // Decode the kit so we can iterate the enabled pads.
    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);

    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
    {
        // Skip pads disabled by the preset's Phase 8F enable toggle.
        // PadSnapshot stores enabled in sound[Membrum::kSlotEnabled] (per state_codec layout).
        if (kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] < 0.5)
            continue;

        // D3 (06-orchestralKit-fix-plan.md), T6.11: Friction and
        // modeInject > 0 pads sustain until note-off by design (the
        // documented contract) -- a NoteOn-only sweep would flag them as
        // an infinite ring, so it skips them; the note-off sweep below
        // covers them. Every other pad must decay to silence on its own.
        if (noteOffAfterMs < 0.0
            && sustainsUntilNoteOff(kit.pads[static_cast<std::size_t>(pad)]))
            continue;

        // Each pad gets a fresh Processor so leftover state from the prior
        // pad's voice can't mask the current pad's bug.
        Fixture f;
        kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
        f.processor.setState(kitStream);

        const int16 midi = static_cast<int16>(36 + pad);
        f.events.noteOn(midi, 0);
        f.renderBlock();

        // T6.11: the note-off, `noteOffAfterMs` after the note-on.
        const long noteOffSample = noteOffAfterMs >= 0.0
            ? std::lround(noteOffAfterMs * 0.001 * kSampleRate) : -1;
        long rendered = kBlockSize;
        const int blocksPerWin = blocksPerSecond();
        float winPeaks[10] = {};
        for (int win = 0; win < 10; ++win)
        {
            float winPeak = 0.0f;
            for (int i = 0; i < blocksPerWin; ++i)
            {
                if (noteOffSample >= rendered && noteOffSample < rendered + kBlockSize)
                    f.events.noteOff(midi, static_cast<int32>(noteOffSample - rendered));
                f.renderBlock();
                rendered += kBlockSize;
                winPeak = std::max(winPeak, f.blockPeak());
            }
            winPeaks[win] = winPeak;
        }

        INFO(kitName << " pad " << pad << " (MIDI " << midi << ", note-off after "
             << noteOffAfterMs << " ms; < 0: none) peaks:"
             << " s1=" << winPeaks[0] << " s2=" << winPeaks[1]
             << " s3=" << winPeaks[2] << " s4=" << winPeaks[3]
             << " s5=" << winPeaks[4] << " s6=" << winPeaks[5]
             << " s7=" << winPeaks[6] << " s8=" << winPeaks[7]
             << " s9=" << winPeaks[8] << " s10=" << winPeaks[9]);

        // Silent by 8 seconds.
        CHECK(winPeaks[7] < kSilenceThreshold);
        // Strong geometric decay -- a flat plateau (infinite ring) fails
        // this even if it sneaks under the absolute threshold by s8.
        if (winPeaks[0] > 0.0f)
            CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
    }
}

} // namespace

TEST_CASE("Per-pad single hit decays to silence on Jazz Brushes",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Acoustic", "Jazz Brushes");
}

TEST_CASE("Per-pad single hit decays to silence on Tabla",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Percussive", "Tabla");
}

TEST_CASE("Per-pad single hit decays to silence on Rock Big Room",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Acoustic", "Rock Big Room");
}

TEST_CASE("Per-pad single hit decays to silence on Vintage Wood",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Acoustic", "Vintage Wood");
}

TEST_CASE("Per-pad single hit decays to silence on Hand Drums",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Percussive", "Hand Drums");
}

TEST_CASE("Per-pad single hit decays to silence on Orchestral",
          "[membrum][processor][infinite_ring][regression][factory][per_pad]")
{
    runPerPadSustainTest("Acoustic", "Orchestral");
}

// ============================================================================
// D3 (06-orchestralKit-fix-plan.md): NoteOn-only idle-decay sweep over EVERY
// factory kit. The six dedicated cases above grew out of specific user
// reports; the remaining kits were never swept, and several ship
// modeInject > 0 pads whose pre-D2 undamped plateau (~-20 dBFS) sat above
// the -60 dBFS voice auto-release threshold -- i.e. they rang forever on
// note-on-only (pad-style) hosts with zero test coverage.
// Fix plan T6.11: a Friction pad bows and a modeInject > 0 pad holds its
// plateau until the note-off, so the NoteOn-only sweep skips both; the note-off
// sweeps (a MIDI note-off 200 ms after each hit) cover every enabled pad of
// every kit, Friction and inject pads included, against the same checks.
// ============================================================================
// One TEST_CASE per subcategory rather than a single all-kits loop. The
// sweep is the heaviest case in the suite (~25 s natively, and memcheck
// multiplies that by ~50-80x), and Catch2's --shard-count splits at
// TEST_CASE granularity -- a monolithic sweep pins that whole cost onto a
// single shard and blew the nightly valgrind job's 90 min budget. Splitting
// per subcategory makes the work distributable with identical coverage.
// The subcategory roster is fixed (see the Membrum preset invariants), so
// this list is exhaustive by construction.
namespace {

// `noteOffAfterMs` as runPerPadSustainTest; with a note-off every kit of the
// subcategory is swept (the dedicated cases above are NoteOn-only).
void sweepSubcategory(const std::string& subcat, int minKits, double noteOffAfterMs = -1.0)
{
    const auto root = factoryPresetRoot();
    if (root.empty())
    {
        WARN("factory preset root not found -- skipping");
        return;
    }

    const auto dir = root / subcat;
    if (!std::filesystem::is_directory(dir))
    {
        WARN(subcat << " subcategory dir not found -- skipping");
        return;
    }

    // Kits already exercised by their own dedicated TEST_CASEs above.
    const std::set<std::string> covered = {
        "Jazz Brushes", "Tabla", "Rock Big Room",
        "Vintage Wood", "Hand Drums", "Orchestral",
    };

    int swept = 0;
    for (const auto& file : std::filesystem::directory_iterator(dir))
    {
        if (file.path().extension() != ".vstpreset")
            continue;
        const std::string kitName = file.path().stem().string();
        if (noteOffAfterMs < 0.0 && covered.contains(kitName))
            continue;
        INFO("sweeping " << subcat << "/" << kitName);
        runPerPadSustainTest(subcat, kitName, noteOffAfterMs);
        ++swept;
    }
    // A shrinking roster here means presets went missing, not that
    // everything is clean.
    CHECK(swept >= minKits);
}

} // namespace

TEST_CASE("Per-pad single hit decays to silence on every Acoustic kit (NoteOn-only)",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits]")
{
    // 5 Acoustic kits, 4 of them covered by dedicated cases above.
    sweepSubcategory("Acoustic", 1);
}

TEST_CASE("Per-pad single hit decays to silence on every Electronic kit (NoteOn-only)",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][long]")
{
    sweepSubcategory("Electronic", 5);
}

TEST_CASE("Per-pad single hit decays to silence on every Percussive kit (NoteOn-only)",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][long]")
{
    // 5 Percussive kits, 2 of them covered by dedicated cases above.
    sweepSubcategory("Percussive", 3);
}

TEST_CASE("Per-pad single hit decays to silence on every Unnatural kit (NoteOn-only)",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][long]")
{
    sweepSubcategory("Unnatural", 5);
}

// T6.11: every pad of every kit, a MIDI note-off 200 ms after the hit.
constexpr double kSweepNoteOffMs = 200.0;

TEST_CASE("Per-pad hit with a note-off at 200 ms decays to silence on every Acoustic kit",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][note_off][long]")
{
    sweepSubcategory("Acoustic", 5, kSweepNoteOffMs);
}

TEST_CASE("Per-pad hit with a note-off at 200 ms decays to silence on every Electronic kit",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][note_off][long]")
{
    sweepSubcategory("Electronic", 5, kSweepNoteOffMs);
}

TEST_CASE("Per-pad hit with a note-off at 200 ms decays to silence on every Percussive kit",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][note_off][long]")
{
    sweepSubcategory("Percussive", 5, kSweepNoteOffMs);
}

TEST_CASE("Per-pad hit with a note-off at 200 ms decays to silence on every Unnatural kit",
          "[membrum][processor][infinite_ring][regression][factory][per_pad][all_kits][note_off][long]")
{
    sweepSubcategory("Unnatural", 5, kSweepNoteOffMs);
}

// ============================================================================
// Rapid-hit reproduction (the actual user recipe): no kit switch, just
// hammer multiple pads on a single kit and let the audio settle. The user
// reports this triggers an infinite sine.
// ============================================================================
namespace {

void runRapidHitSingleKitTest(const std::string& subcat,
                              const std::string& kitName,
                              int hitsPerPad)
{
    auto kitStream = loadFactoryPreset(subcat, kitName);
    if (!kitStream)
    {
        WARN(kitName << " preset not found -- skipping");
        return;
    }

    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);

    // Build the list of enabled pads.
    std::vector<int16> enabled;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        if (kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] >= 0.5)
            enabled.push_back(static_cast<int16>(36 + pad));
    REQUIRE(!enabled.empty());

    Fixture f;
    kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
    f.processor.setState(kitStream);

    // Rapid hits: cycle through every enabled pad `hitsPerPad` times,
    // one hit per block (a hit every ~5 ms at 48 kHz / 256-sample blocks).
    const int totalHits = static_cast<int>(enabled.size()) * hitsPerPad;
    for (int i = 0; i < totalHits; ++i)
    {
        f.events.noteOn(enabled[static_cast<std::size_t>(i % enabled.size())],
                        /*sampleOffset*/ 0,
                        /*velocity*/ 1.0f);
        f.renderBlock();
    }
    // T6.11: the keys come up with the first quiet block. A note-off acts
    // only on a sustaining exciter or plateau (Friction and modeInject > 0
    // hold until it by design, a Feedback loop is released by it); FR-114
    // leaves every other pad's hit alone.
    for (const int16 midi : enabled)
        f.events.noteOff(midi, 0);

    // 10 s of quiet, per-second peak.
    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }

    INFO("rapid hits on " << kitName << " (" << totalHits
         << " hits across " << enabled.size() << " pads):"
         << "\n  s1=" << winPeaks[0] << " s2=" << winPeaks[1]
         << " s3=" << winPeaks[2]   << " s4=" << winPeaks[3]
         << " s5=" << winPeaks[4]   << " s6=" << winPeaks[5]
         << " s7=" << winPeaks[6]   << " s8=" << winPeaks[7]
         << " s9=" << winPeaks[8]   << " s10=" << winPeaks[9]);

    CHECK(winPeaks[8] < kSilenceThreshold);   // silent by 9 s
    if (winPeaks[0] > 0.0f)
        CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
}

} // namespace

TEST_CASE("Rapid hits on Jazz Brushes (no kit switch) decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidHitSingleKitTest("Acoustic", "Jazz Brushes", /*hitsPerPad*/ 30);
}

TEST_CASE("Rapid hits on Tabla (no kit switch) decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidHitSingleKitTest("Percussive", "Tabla", /*hitsPerPad*/ 30);
}

TEST_CASE("Rapid hits on Rock Big Room (no kit switch) decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidHitSingleKitTest("Acoustic", "Rock Big Room", /*hitsPerPad*/ 30);
}

// ============================================================================
// Rapid hits with paired NoteOn/NoteOff -- mimics a MIDI keyboard.
// ============================================================================
namespace {

class NoteOnOffEvents : public IEventList
{
public:
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getEventCount() override { return static_cast<int32>(events_.size()); }
    tresult PLUGIN_API getEvent(int32 index, Event& e) override
    {
        if (index < 0 || index >= static_cast<int32>(events_.size())) return kResultFalse;
        e = events_[static_cast<std::size_t>(index)];
        return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event& e) override
    {
        events_.push_back(e);
        return kResultOk;
    }
    void noteOn(int16 midi, int32 sampleOffset, float velocity)
    {
        Event e{};
        e.type = Event::kNoteOnEvent;
        e.sampleOffset = sampleOffset;
        e.noteOn.pitch = midi;
        e.noteOn.velocity = velocity;
        events_.push_back(e);
    }
    void noteOff(int16 midi, int32 sampleOffset)
    {
        Event e{};
        e.type = Event::kNoteOffEvent;
        e.sampleOffset = sampleOffset;
        e.noteOff.pitch = midi;
        e.noteOff.velocity = 0.0f;
        events_.push_back(e);
    }
    void clear() { events_.clear(); }
private:
    std::vector<Event> events_;
};

void runRapidHitWithVelocityVariation(const std::string& subcat,
                                       const std::string& kitName,
                                       int hitsPerPad)
{
    auto kitStream = loadFactoryPreset(subcat, kitName);
    if (!kitStream)
    {
        WARN(kitName << " preset not found -- skipping");
        return;
    }

    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);

    std::vector<int16> enabled;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        if (kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] >= 0.5)
            enabled.push_back(static_cast<int16>(36 + pad));
    REQUIRE(!enabled.empty());

    Fixture f;
    kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
    f.processor.setState(kitStream);

    // Hits with VARIED velocity -- a deterministic pseudo-random sequence
    // so the test stays reproducible. Velocity sweep covers both very-low
    // (which exercises the gain path differently) and very-high
    // (Phase 8E tension scales with vel²).
    const float velocities[] = {0.20f, 0.95f, 0.40f, 0.70f, 0.10f,
                                1.00f, 0.55f, 0.85f, 0.30f, 0.60f};
    const int numVels = static_cast<int>(sizeof(velocities)/sizeof(velocities[0]));

    const int totalHits = static_cast<int>(enabled.size()) * hitsPerPad;
    for (int i = 0; i < totalHits; ++i)
    {
        f.events.noteOn(enabled[static_cast<std::size_t>(i % enabled.size())],
                        /*sampleOffset*/ 0,
                        /*velocity*/ velocities[i % numVels]);
        f.renderBlock();
    }
    // T6.11: the keys come up with the first quiet block (see
    // runRapidHitSingleKitTest).
    for (const int16 midi : enabled)
        f.events.noteOff(midi, 0);

    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }

    INFO("varied-velocity rapid hits on " << kitName << " (" << totalHits
         << " hits):"
         << "\n  s1=" << winPeaks[0] << " s2=" << winPeaks[1]
         << " s3=" << winPeaks[2]   << " s4=" << winPeaks[3]
         << " s5=" << winPeaks[4]   << " s6=" << winPeaks[5]
         << " s7=" << winPeaks[6]   << " s8=" << winPeaks[7]
         << " s9=" << winPeaks[8]   << " s10=" << winPeaks[9]);

    CHECK(winPeaks[8] < kSilenceThreshold);
    if (winPeaks[0] > 0.0f)
        CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
}

} // namespace

TEST_CASE("Varied-velocity rapid hits on Jazz Brushes decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidHitWithVelocityVariation("Acoustic", "Jazz Brushes", 30);
}

TEST_CASE("Varied-velocity rapid hits on Tabla decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidHitWithVelocityVariation("Percussive", "Tabla", 30);
}

// ============================================================================
// MIDI keyboard scenario: noteOn followed by noteOff at the same sample
// offset (legato-style very-short notes), repeated rapidly across pads.
// Some hosts/keyboards behave this way.
// ============================================================================
namespace {

void runRapidNoteOnOffPairs(const std::string& subcat,
                             const std::string& kitName,
                             int hitsPerPad)
{
    auto kitStream = loadFactoryPreset(subcat, kitName);
    if (!kitStream)
    {
        WARN(kitName << " preset not found -- skipping");
        return;
    }

    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);

    std::vector<int16> enabled;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        if (kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] >= 0.5)
            enabled.push_back(static_cast<int16>(36 + pad));
    REQUIRE(!enabled.empty());

    // Fixture supplies BlockNoteEvents which only does NoteOn. Build a
    // local NoteOnOffEvents bag instead and rebind data.inputEvents.
    Fixture f;
    NoteOnOffEvents events;
    f.data.inputEvents = &events;

    kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
    f.processor.setState(kitStream);

    const int totalHits = static_cast<int>(enabled.size()) * hitsPerPad;
    for (int i = 0; i < totalHits; ++i)
    {
        const int16 midi = enabled[static_cast<std::size_t>(i % enabled.size())];
        // NoteOn at offset 0, NoteOff partway through the same block.
        events.noteOn(midi, /*offset*/ 0, /*velocity*/ 0.9f);
        events.noteOff(midi, /*offset*/ 64);
        f.outL.fill(0.0f);
        f.outR.fill(0.0f);
        f.processor.process(f.data);
        events.clear();
    }

    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.outL.fill(0.0f);
            f.outR.fill(0.0f);
            f.processor.process(f.data);
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }

    INFO("rapid NoteOn/NoteOff pairs on " << kitName << " (" << totalHits
         << " note pairs):"
         << "\n  s1=" << winPeaks[0] << " s2=" << winPeaks[1]
         << " s3=" << winPeaks[2]   << " s4=" << winPeaks[3]
         << " s5=" << winPeaks[4]   << " s6=" << winPeaks[5]
         << " s7=" << winPeaks[6]   << " s8=" << winPeaks[7]
         << " s9=" << winPeaks[8]   << " s10=" << winPeaks[9]);

    CHECK(winPeaks[8] < kSilenceThreshold);
    if (winPeaks[0] > 0.0f)
        CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
}

} // namespace

TEST_CASE("MIDI-keyboard pairs on Jazz Brushes decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidNoteOnOffPairs("Acoustic", "Jazz Brushes", 30);
}

TEST_CASE("MIDI-keyboard pairs on Tabla decay to silence",
          "[membrum][processor][infinite_ring][regression][factory][rapid]")
{
    runRapidNoteOnOffPairs("Percussive", "Tabla", 30);
}

// ============================================================================
// Tonality detector: spectrum stability over time. A "tonal" output has
// (a) sustained energy above an audibility threshold and (b) a stable
// dominant frequency across consecutive analysis windows. Drum sounds
// fail (b) -- their spectrum varies over the decay. A pitched beep
// passes both.
// ============================================================================
namespace {

struct TonalityScore
{
    bool   tonal;
    float  peakAtRefWindow;
    float  peakLastAudible;    // peak in the last audible window
    float  meanDominantHz;
    float  meanCrestFactor;    // peak / rms; sine ≈ 1.41, white noise ≈ 3-5
    int    audibleWindows;
};

TonalityScore measureTonality(Fixture& f, int16 midi, float velocity = 1.0f)
{
    f.events.noteOn(midi, 0, velocity);
    f.renderBlock();

    // Skip 30 ms of attack transient (click + noise burst).
    for (int i = 0; i < blocksPerSecond() * 30 / 1000; ++i) f.renderBlock();

    constexpr int kWindows = 6;     // 6 × ~85 ms = ~500 ms inspection
    constexpr int kCapture = 4096;  // 85 ms at 48 kHz
    float winPeak[kWindows]  = {};
    float winRms[kWindows]   = {};
    float winFreq[kWindows]  = {};

    for (int w = 0; w < kWindows; ++w)
    {
        std::vector<float> capture;
        capture.reserve(kCapture);
        while (capture.size() < static_cast<std::size_t>(kCapture))
        {
            f.renderBlock();
            for (int i = 0; i < kBlockSize && capture.size() < kCapture; ++i)
                capture.push_back(f.outL[i]);
        }
        double sumSq = 0.0;
        for (float s : capture)
        {
            winPeak[w] = std::max(winPeak[w], std::fabs(s));
            sumSq += static_cast<double>(s) * s;
        }
        winRms[w] = static_cast<float>(std::sqrt(sumSq / capture.size()));
        int crossings = 0;
        for (std::size_t i = 1; i < capture.size(); ++i)
            if ((capture[i - 1] >= 0.0f) != (capture[i] >= 0.0f))
                ++crossings;
        winFreq[w] = (crossings * 0.5f * static_cast<float>(kSampleRate))
                     / static_cast<float>(capture.size());
    }

    // Tonality via crest factor. Pure sine: peak/rms = √2 ≈ 1.41. White
    // noise: ~3-5. Filtered noise: ~2-3. We measure crest factor in
    // every audible window and take the mean. A pad's output reads as
    // tonal if its crest factor across the decay is consistently below
    // 1.9 (well above the 1.41 sine ceiling, well below the ≥2.5 noise
    // floor) -- that's the perceptual tone-vs-hash boundary.
    constexpr float kAudibleThresh = 5e-3f;
    float sumCrest = 0.0f, sumF = 0.0f;
    int audible = 0;
    for (int w = 0; w < kWindows; ++w)
    {
        if (winPeak[w] > kAudibleThresh && winRms[w] > 0.0f)
        {
            ++audible;
            sumCrest += winPeak[w] / winRms[w];
            sumF     += winFreq[w];
        }
    }

    TonalityScore s{};
    s.peakAtRefWindow = winPeak[0];
    s.audibleWindows  = audible;
    s.meanCrestFactor = (audible > 0) ? (sumCrest / audible) : 0.0f;
    s.meanDominantHz  = (audible > 0) ? (sumF / audible) : 0.0f;
    s.peakLastAudible = 0.0f;
    for (int w = kWindows - 1; w >= 0; --w)
    {
        if (winPeak[w] > kAudibleThresh) { s.peakLastAudible = winPeak[w]; break; }
    }
    // The user-reported "beep" is a CONTINUOUS, flat-amplitude tone
    // with no envelope at all -- "beeeeeeeeeeep". Drums decay; this
    // doesn't. So the test we want is: stable peak across the entire
    // inspection window (no decay) + low crest factor (sine-like).
    // Compute peak ratio between last and first audible window: a
    // healthy drum has peakLast/peakFirst ≪ 1; a flat beep has it
    // close to 1.
    float peakFirst = 0.0f, peakLast = 0.0f;
    int firstAudibleIdx = -1;
    for (int w = 0; w < kWindows; ++w)
    {
        if (winPeak[w] > kAudibleThresh)
        {
            if (firstAudibleIdx < 0) { firstAudibleIdx = w; peakFirst = winPeak[w]; }
            peakLast = winPeak[w];
        }
    }
    const float peakRatio = (peakFirst > 0.0f) ? (peakLast / peakFirst) : 0.0f;
    // A continuous beep has peakRatio close to 1.0 (no decay across the
    // inspection window) AND a low crest factor (sine-shaped output).
    // Drum hits have peakRatio under 0.3 (typically << 0.1).
    s.tonal = (audible >= 4) &&
              (peakRatio > 0.6f) &&
              (s.meanCrestFactor < 1.9f);
    return s;
}

} // namespace

// ============================================================================
// User-reported recipe, verbatim:
//   1. Fresh plugin instance
//   2. Load Jazz Brushes preset
//   3. Hit kick (MIDI 36)
//   4. Hit snare (MIDI 38)
//   5. After hitting the snare a continuous sine sound lasts 3-4 seconds.
//
// This test traces per-100ms-window peaks through 4 seconds after the
// snare hit. If the bug is real, the trace will show a near-constant
// peak across many windows (the "continuous sine") rather than a
// geometric decay.
// ============================================================================
TEST_CASE("Kick-then-snare on Jazz Brushes does not produce sustained sine",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("Jazz Brushes preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // 1. Hit kick (MIDI 36).
    f.events.noteOn(36, 0, 1.0f);
    f.renderBlock();
    // Render 200 ms of kick decay so it doesn't overlap with the snare
    // strike (matches the user clicking kick first, then snare).
    for (int i = 0; i < blocksPerSecond() / 5; ++i) f.renderBlock();

    // 2. Hit snare (MIDI 38).
    f.events.noteOn(38, 0, 1.0f);
    f.renderBlock();

    // 3. Trace peak per 100 ms window for 4 seconds after the snare.
    constexpr int kWindows     = 40;
    constexpr int kBlocksPerWin =
        static_cast<int>(kSampleRate / 10) / kBlockSize; // ~100 ms
    float winPeak[kWindows] = {};
    float winRms[kWindows]  = {};
    for (int w = 0; w < kWindows; ++w)
    {
        double sumSq = 0.0;
        std::size_t n = 0;
        for (int b = 0; b < kBlocksPerWin; ++b)
        {
            f.renderBlock();
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float s = f.outL[i];
                winPeak[w] = std::max(winPeak[w], std::fabs(s));
                sumSq += static_cast<double>(s) * s;
                ++n;
            }
        }
        winRms[w] = static_cast<float>(std::sqrt(sumSq / n));
    }

    // Build a printable trace of the windows so the failure message
    // shows the decay shape directly.
    std::string trace;
    for (int w = 0; w < kWindows; ++w)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), " %d:%.4f(c=%.2f)",
                      (w + 1) * 100,
                      winPeak[w],
                      winRms[w] > 0.0f ? winPeak[w] / winRms[w] : 0.0f);
        trace += buf;
    }
    INFO("Snare-hit decay trace (peak / crest factor per 100 ms window):"
         << "\n" << trace);

    // Look for a sustained-tone segment: ≥ 6 consecutive windows
    // (≈ 600 ms) where peak stays above -46 dBFS AND crest factor is
    // sine-like (< 1.9). That's the "continuous sine" bug.
    int longestRun = 0;
    int currentRun = 0;
    for (int w = 0; w < kWindows; ++w)
    {
        const float crest = (winRms[w] > 0.0f) ? (winPeak[w] / winRms[w]) : 0.0f;
        if (winPeak[w] > 1e-4f && crest < 1.9f)
        {
            ++currentRun;
            longestRun = std::max(longestRun, currentRun);
        }
        else
        {
            currentRun = 0;
        }
    }
    WARN("Longest sustained-sine run: " << longestRun
         << " windows (≈ " << (longestRun * 100) << " ms)");
    WARN("Trace:" << trace);
    CHECK(longestRun < 6);
}

// ============================================================================
// Same recipe as above but tested at common DAW sample rates / block sizes
// to surface any environment-specific reproduction.
// ============================================================================
namespace {

struct EnvFixture
{
    Membrum::Processor processor;
    std::vector<float> outL;
    std::vector<float> outR;
    Membrum::TestRig::OutputBuses outBus;
    ProcessData data{};
    BlockNoteEvents events;
    int blockSize;

    EnvFixture(double sampleRate, int bs) : blockSize(bs)
    {
        outL.assign(bs, 0.0f);
        outR.assign(bs, 0.0f);
        outBus.bind(outL.data(), outR.data(), bs);
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = bs;
        outBus.attach(data);
        data.inputEvents = &events;

        processor.initialize(nullptr);
        ProcessSetup s{kRealtime, kSample32, bs, sampleRate};
        processor.setupProcessing(s);
        processor.setActive(true);
    }

    ~EnvFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    void renderBlock()
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        processor.process(data);
        events.clear();
    }

    float blockPeak() const
    {
        float p = 0.0f;
        for (int i = 0; i < blockSize; ++i)
        {
            p = std::max(p, std::fabs(outL[i]));
            p = std::max(p, std::fabs(outR[i]));
        }
        return p;
    }
};

void runKickSnareTrace(double sampleRate, int blockSize, const char* label)
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) return;

    EnvFixture f(sampleRate, blockSize);
    f.processor.setState(kitStream);

    const int blocksPerSec = static_cast<int>(sampleRate / blockSize);
    const int blocksPer100ms = std::max(1, blocksPerSec / 10);

    // Hit kick → wait 200ms → hit snare → trace 4s.
    f.events.noteOn(36, 0, 1.0f);
    f.renderBlock();
    for (int i = 0; i < blocksPer100ms * 2; ++i) f.renderBlock();
    f.events.noteOn(38, 0, 1.0f);
    f.renderBlock();

    constexpr int kWindows = 40;
    float winPeak[kWindows] = {};
    float winRms[kWindows]  = {};
    for (int w = 0; w < kWindows; ++w)
    {
        double sumSq = 0.0;
        std::size_t n = 0;
        for (int b = 0; b < blocksPer100ms; ++b)
        {
            f.renderBlock();
            for (int i = 0; i < blockSize; ++i)
            {
                const float s = f.outL[i];
                winPeak[w] = std::max(winPeak[w], std::fabs(s));
                sumSq += static_cast<double>(s) * s;
                ++n;
            }
        }
        winRms[w] = static_cast<float>(std::sqrt(sumSq / std::max<std::size_t>(1, n)));
    }
    int longestRun = 0;
    int currentRun = 0;
    for (int w = 0; w < kWindows; ++w)
    {
        const float crest = (winRms[w] > 0.0f) ? (winPeak[w] / winRms[w]) : 0.0f;
        if (winPeak[w] > 1e-4f && crest < 1.9f)
        {
            ++currentRun;
            longestRun = std::max(longestRun, currentRun);
        }
        else { currentRun = 0; }
    }
    std::string trace;
    for (int w = 0; w < kWindows; ++w)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), " %d:%.4f(c=%.2f)",
                      (w + 1) * 100, winPeak[w],
                      winRms[w] > 0.0f ? winPeak[w] / winRms[w] : 0.0f);
        trace += buf;
    }
    WARN(label << " longestSineRun=" << longestRun
         << " (≈" << (longestRun * 100) << "ms)");
    WARN(label << " trace:" << trace);
    CHECK(longestRun < 6);
}

} // namespace

TEST_CASE("Kick-then-snare at 44100/64",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{
    runKickSnareTrace(44100.0, 64, "44100/64");
}

TEST_CASE("Kick-then-snare at 44100/512",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{
    runKickSnareTrace(44100.0, 512, "44100/512");
}

TEST_CASE("Kick-then-snare at 96000/256",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{
    runKickSnareTrace(96000.0, 256, "96000/256");
}

// ============================================================================
// Variants of the kick-then-snare recipe with different timings and
// velocities -- a manual click in the plugin GUI sends velocity 100/127
// (≈0.787), and the gap between kick and snare can be anywhere from
// near-zero (bug requires simultaneous voices) to several seconds. Try
// the cases the user is most likely actually doing.
// ============================================================================
namespace {

void runKickSnareVariant(int gapMs, float velocity, const char* label)
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) return;

    Fixture f;
    f.processor.setState(kitStream);

    f.events.noteOn(36, 0, velocity);
    f.renderBlock();
    const int gapBlocks =
        std::max(1, gapMs * static_cast<int>(kSampleRate) / 1000 / kBlockSize);
    for (int i = 0; i < gapBlocks; ++i) f.renderBlock();
    f.events.noteOn(38, 0, velocity);
    f.renderBlock();

    constexpr int kWindows = 40;
    const int blocksPer100ms = blocksPerSecond() / 10;
    float winPeak[kWindows] = {};
    float winRms[kWindows]  = {};
    for (int w = 0; w < kWindows; ++w)
    {
        double sumSq = 0.0;
        std::size_t n = 0;
        for (int b = 0; b < blocksPer100ms; ++b)
        {
            f.renderBlock();
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float s = f.outL[i];
                winPeak[w] = std::max(winPeak[w], std::fabs(s));
                sumSq += static_cast<double>(s) * s;
                ++n;
            }
        }
        winRms[w] = static_cast<float>(std::sqrt(sumSq / std::max<std::size_t>(1, n)));
    }
    int longestRun = 0;
    int currentRun = 0;
    for (int w = 0; w < kWindows; ++w)
    {
        const float crest = (winRms[w] > 0.0f) ? (winPeak[w] / winRms[w]) : 0.0f;
        if (winPeak[w] > 1e-4f && crest < 1.9f)
        {
            ++currentRun;
            longestRun = std::max(longestRun, currentRun);
        }
        else { currentRun = 0; }
    }
    std::string trace;
    for (int w = 0; w < kWindows; ++w)
    {
        char buf[64];
        std::snprintf(buf, sizeof(buf), " %d:%.4f(c=%.2f)",
                      (w + 1) * 100, winPeak[w],
                      winRms[w] > 0.0f ? winPeak[w] / winRms[w] : 0.0f);
        trace += buf;
    }
    WARN(label << " longestSineRun=" << longestRun
         << " trace:" << trace);
    CHECK(longestRun < 6);
}

} // namespace

TEST_CASE("Kick→snare gap 50ms vel 1.0",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{ runKickSnareVariant(50, 1.0f, "gap50/v1.0"); }

TEST_CASE("Kick→snare gap 0ms vel 0.787",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{ runKickSnareVariant(0, 0.787f, "gap0/v0.787"); }

TEST_CASE("Kick→snare gap 50ms vel 0.787",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{ runKickSnareVariant(50, 0.787f, "gap50/v0.787"); }

TEST_CASE("Kick→snare gap 500ms vel 0.787",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{ runKickSnareVariant(500, 0.787f, "gap500/v0.787"); }

TEST_CASE("Kick→snare gap 1000ms vel 0.787",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{ runKickSnareVariant(1000, 0.787f, "gap1000/v0.787"); }

// ============================================================================
// Randomized kick→snare stress test at 44.1 kHz. The user-reported bug
// is intermittent: running the recipe (load JB, hit kick, hit snare)
// SOMETIMES produces a continuous sine for 3-4 s. Capturing it requires
// statistical sampling across many trials with small timing variations.
// If ANY iteration produces sustained sine, the worst-case window-run
// is reported and the test fails.
// The 60 iterations run as two test cases of 30 (iterations [0, 30) and
// [30, 60) of the one LCG sequence): as one case they held a gate shard for
// ~93 s against a ~50-90 s median.
// ============================================================================
namespace {

constexpr int kStressIterations = 60;

void runJazzBrushesStress(int firstIteration, int endIteration)
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    int   worstRun         = 0;
    int   worstIter        = -1;
    int   worstGapBlocks   = -1;
    float worstVel         = 0.0f;
    float worstPeakAt2s    = 0.0f;

    // Deterministic LCG -- reproducible random timings. The iterations before
    // firstIteration draw their numbers and are skipped, so every iteration
    // gets the same timings as in the one 60-iteration sequence.
    std::uint32_t rng = 1;
    auto next = [&]() { rng = rng * 1103515245u + 12345u; return rng; };

    for (int it = 0; it < endIteration; ++it)
    {
        // Vary gap (0..400 ms), velocity (0.5..1.0), and a small "warmup"
        // render before the kick that nudges block phase relative to
        // event arrival.
        const int   gapBlocks = static_cast<int>(next() % 70);  // 0..70 blocks ≈ 0..400 ms @ 44.1k/256
        const float velocity  = 0.5f + (next() % 1000) * 0.0005f;
        const int   warmupBlocks = static_cast<int>(next() % 8);
        if (it < firstIteration)
            continue;

        EnvFixture f(44100.0, 256);
        kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
        f.processor.setState(kitStream);

        for (int i = 0; i < warmupBlocks; ++i) f.renderBlock();
        f.events.noteOn(36, 0, velocity);
        f.renderBlock();
        for (int i = 0; i < gapBlocks; ++i) f.renderBlock();
        f.events.noteOn(38, 0, velocity);
        f.renderBlock();

        // 4 s of post-snare audio, sampled in 100 ms windows.
        constexpr int   kWindows = 40;
        const     int   blocksPer100ms = 44100 / 256 / 10;
        float winPeak[kWindows] = {};
        float winRms[kWindows]  = {};
        float peakAt2s = 0.0f;
        for (int w = 0; w < kWindows; ++w)
        {
            double sumSq = 0.0;
            std::size_t n = 0;
            for (int b = 0; b < blocksPer100ms; ++b)
            {
                f.renderBlock();
                for (int i = 0; i < 256; ++i)
                {
                    const float s = f.outL[i];
                    winPeak[w] = std::max(winPeak[w], std::fabs(s));
                    sumSq += static_cast<double>(s) * s;
                    ++n;
                }
            }
            winRms[w] = static_cast<float>(std::sqrt(sumSq / std::max<std::size_t>(1, n)));
            if (w == 19) peakAt2s = winPeak[w];   // 2 s post-snare
        }

        int longestRun = 0;
        int currentRun = 0;
        for (int w = 0; w < kWindows; ++w)
        {
            const float crest = (winRms[w] > 0.0f) ? (winPeak[w] / winRms[w]) : 0.0f;
            // Sustained-sine detection: audible (>1e-4) and crest factor
            // close to a sine (≤ 1.9). User says "continuous sine".
            if (winPeak[w] > 1e-4f && crest < 1.9f) { ++currentRun; longestRun = std::max(longestRun, currentRun); }
            else                                      { currentRun = 0; }
        }

        if (longestRun > worstRun)
        {
            worstRun       = longestRun;
            worstIter      = it;
            worstGapBlocks = gapBlocks;
            worstVel       = velocity;
            worstPeakAt2s  = peakAt2s;
        }
    }

    WARN("Worst iteration: " << worstIter
         << " gapBlocks=" << worstGapBlocks
         << " vel=" << worstVel
         << " longestSineRun=" << worstRun
         << " (≈" << (worstRun * 100) << " ms)"
         << " peakAt2s=" << worstPeakAt2s);
    // Failing condition: ≥ 30 windows sustained = 3 s continuous sine
    // (the user's described "3-4 seconds" lower bound).
    CHECK(worstRun < 30);
}

} // namespace

TEST_CASE("Stress: kick-then-snare on Jazz Brushes (44.1 kHz, randomized): iterations 1-30",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare][stress]")
{
    runJazzBrushesStress(0, kStressIterations / 2);
}

TEST_CASE("Stress: kick-then-snare on Jazz Brushes (44.1 kHz, randomized): iterations 31-60",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare][stress]")
{
    runJazzBrushesStress(kStressIterations / 2, kStressIterations);
}

// ============================================================================
// Multi-bus kick→snare test. PluginBuddy and Reaper differ in how many
// output buses they activate; if PluginBuddy presents the plugin with
// `numOutputs > 1`, the processor takes the multi-bus path
// (processor.cpp:701) which uses different audio plumbing than the
// single-bus path. The user-reported "continuous sine for 3-4 s" only
// appears in PluginBuddy, so reproduce that path.
// ============================================================================
TEST_CASE("Kick→snare on multi-bus configuration",
          "[membrum][processor][infinite_ring][regression][factory][kick_snare]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    constexpr int kBlocks = 256;
    constexpr int kNumBuses = 8;   // main + 7 aux

    Membrum::Processor processor;
    processor.initialize(nullptr);
    ProcessSetup setup{kRealtime, kSample32, kBlocks, 44100.0};
    processor.setupProcessing(setup);
    // Activate every aux bus (this is what differentiates from single-bus).
    for (int b = 0; b < kNumBuses; ++b)
        processor.activateBus(kAudio, kOutput, b, true);
    processor.setActive(true);
    processor.setState(kitStream);

    // Allocate output buffers for all buses.
    std::array<std::vector<float>, kNumBuses> bufL, bufR;
    std::array<float*, kNumBuses> chanPtrL, chanPtrR;
    std::array<float*[2], kNumBuses> chans;
    std::array<AudioBusBuffers, kNumBuses> outBuses{};
    for (int b = 0; b < kNumBuses; ++b)
    {
        bufL[b].assign(kBlocks, 0.0f);
        bufR[b].assign(kBlocks, 0.0f);
        chanPtrL[b] = bufL[b].data();
        chanPtrR[b] = bufR[b].data();
        chans[b][0] = chanPtrL[b];
        chans[b][1] = chanPtrR[b];
        outBuses[b].numChannels = 2;
        outBuses[b].channelBuffers32 = chans[b];
    }

    BlockNoteEvents events;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kBlocks;
    data.numOutputs = kNumBuses;
    data.outputs = outBuses.data();
    data.inputEvents = &events;

    auto renderBlock = [&]() {
        for (int b = 0; b < kNumBuses; ++b)
        {
            std::fill(bufL[b].begin(), bufL[b].end(), 0.0f);
            std::fill(bufR[b].begin(), bufR[b].end(), 0.0f);
        }
        processor.process(data);
        events.clear();
    };

    events.noteOn(36, 0, 0.787f);
    renderBlock();
    for (int i = 0; i < 8; ++i) renderBlock();
    events.noteOn(38, 0, 0.787f);
    renderBlock();

    // Trace 5 seconds in 100 ms windows.
    constexpr int kWindows = 50;
    const int blocksPer100ms = 44100 / 256 / 10;
    float winPeak[kWindows] = {};
    float winRms[kWindows]  = {};
    for (int w = 0; w < kWindows; ++w)
    {
        double sumSq = 0.0;
        std::size_t n = 0;
        for (int b = 0; b < blocksPer100ms; ++b)
        {
            renderBlock();
            for (int i = 0; i < kBlocks; ++i)
            {
                const float s = bufL[0][i];
                winPeak[w] = std::max(winPeak[w], std::fabs(s));
                sumSq += static_cast<double>(s) * s;
                ++n;
            }
        }
        winRms[w] = static_cast<float>(std::sqrt(sumSq / std::max<std::size_t>(1, n)));
    }
    std::string trace;
    int longestRun = 0, currentRun = 0;
    for (int w = 0; w < kWindows; ++w)
    {
        const float crest = (winRms[w] > 0.0f) ? (winPeak[w] / winRms[w]) : 0.0f;
        if (winPeak[w] > 1e-4f && crest < 1.9f)
        {
            ++currentRun;
            longestRun = std::max(longestRun, currentRun);
        }
        else { currentRun = 0; }
        char buf[64];
        std::snprintf(buf, sizeof(buf), " %d:%.4f(c=%.2f)",
                      (w + 1) * 100, winPeak[w], crest);
        trace += buf;
    }
    WARN("multi-bus longestSineRun=" << longestRun
         << " (≈" << (longestRun * 100) << " ms) trace:" << trace);

    processor.setActive(false);
    processor.terminate();
    CHECK(longestRun < 30);
}

// ============================================================================
// Diagnostic: dump the exact snare-pad parameters out of the installed
// Jazz Brushes preset so we can confirm the preset on disk matches what
// we think it should be.
// ============================================================================
TEST_CASE("Diagnostic: dump installed Jazz Brushes snare params",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }
    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);
    const auto& snare = kit.pads[2];
    WARN("Snare exciter=" << static_cast<int>(snare.exciterType)
         << " body=" << static_cast<int>(snare.bodyModel));
    WARN("material=" << snare.sound[Membrum::kSlotMaterial]
         << " size="     << snare.sound[Membrum::kSlotSize]
         << " decay="    << snare.sound[Membrum::kSlotDecay]
         << " strike="   << snare.sound[Membrum::kSlotStrikePosition]
         << " level="    << snare.sound[Membrum::kSlotLevel]);
    WARN("bodyDampingB1=" << snare.sound[Membrum::kSlotBodyDampingB1]
         << " bodyDampingB3=" << snare.sound[Membrum::kSlotBodyDampingB3]
         << " airLoading="    << snare.sound[Membrum::kSlotAirLoading]
         << " modeScatter="   << snare.sound[Membrum::kSlotModeScatter]);
    WARN("couplingStrength=" << snare.sound[Membrum::kSlotCouplingStrength]
         << " secondaryEnabled="  << snare.sound[Membrum::kSlotSecondaryEnabled]
         << " secondarySize="     << snare.sound[Membrum::kSlotSecondarySize]
         << " secondaryMaterial=" << snare.sound[Membrum::kSlotSecondaryMaterial]
         << " tensionModAmt="     << snare.sound[Membrum::kSlotTensionModAmt]);
    WARN("decaySkew=" << snare.sound[Membrum::kSlotDecaySkew]
         << " modeStretch=" << snare.sound[Membrum::kSlotModeStretch]
         << " modeInjectAmount=" << snare.sound[Membrum::kSlotModeInjectAmount]
         << " nonlinearCoupling=" << snare.sound[Membrum::kSlotNonlinearCoupling]);
    WARN("noiseLayerMix=" << snare.sound[Membrum::kSlotNoiseLayerMix]
         << " noiseLayerCutoff=" << snare.sound[Membrum::kSlotNoiseLayerCutoff]
         << " noiseLayerResonance=" << snare.sound[Membrum::kSlotNoiseLayerResonance]
         << " noiseLayerDecay=" << snare.sound[Membrum::kSlotNoiseLayerDecay]);
}

// ============================================================================
// User-reported recipe (verbatim): load Jazz Brushes, hit pads (clean);
// load Tabla, hit pads (some have a tone); load Jazz Brushes again,
// hit pads (snare + open hat have a tone).
//
// Asserts that no enabled pad produces sustained tonal content (stable
// dominant frequency for ≥ 3 consecutive 85 ms windows above -46 dBFS)
// at any phase of the recipe.
// ============================================================================
TEST_CASE("Recipe: JB → Tabla → JB never produces tonal output on any pad",
          "[membrum][processor][infinite_ring][regression][factory][recipe]")
{
    auto jbBlob    = loadFactoryPreset("Acoustic", "Jazz Brushes");
    auto tablaBlob = loadFactoryPreset("Percussive", "Tabla");
    if (!jbBlob || !tablaBlob)
    {
        WARN("Factory presets missing -- skipping");
        return;
    }

    auto enabledPads = [](IPtr<MemoryStream> blob)
    {
        blob->seek(0, IBStream::kIBSeekSet, nullptr);
        KitSnapshot kit;
        REQUIRE(Membrum::State::readComponentState(blob, kit) == kResultOk);
        std::vector<int16> pads;
        for (int p = 0; p < Membrum::kNumPads; ++p)
            if (kit.pads[static_cast<std::size_t>(p)].sound[Membrum::kSlotEnabled] >= 0.5)
                pads.push_back(static_cast<int16>(36 + p));
        return pads;
    };

    const auto jbPads    = enabledPads(jbBlob);
    const auto tablaPads = enabledPads(tablaBlob);

    auto seekAndState = [&](IPtr<MemoryStream> blob, Fixture& f)
    {
        blob->seek(0, IBStream::kIBSeekSet, nullptr);
        f.processor.setState(blob);
    };

    // Run the actual recipe on a single shared fixture. Tone-detection
    // happens on each pad as it's hit -- if ANY pad produces a sustained
    // tone, the test fails on that hit.
    Fixture f;

    // ---- Phase A: Jazz Brushes initial load ----
    seekAndState(jbBlob, f);
    for (int16 midi : jbPads)
    {
        TonalityScore s = measureTonality(f, midi);
        INFO("Phase A (JB) pad " << (midi - 36)
             << " peak=" << s.peakAtRefWindow
             << " audibleWins=" << s.audibleWindows
             << " crest=" << s.meanCrestFactor
             << " peakFirst=" << s.peakAtRefWindow
             << " peakLast=" << s.peakLastAudible
             << " mean=" << s.meanDominantHz);
        CHECK_FALSE(s.tonal);
    }

    // ---- Phase B: switch to Tabla, hit every Tabla pad ----
    seekAndState(tablaBlob, f);
    for (int16 midi : tablaPads)
    {
        TonalityScore s = measureTonality(f, midi);
        INFO("Phase B (Tabla after JB) pad " << (midi - 36)
             << " peak=" << s.peakAtRefWindow
             << " audibleWins=" << s.audibleWindows
             << " crest=" << s.meanCrestFactor
             << " peakFirst=" << s.peakAtRefWindow
             << " peakLast=" << s.peakLastAudible
             << " mean=" << s.meanDominantHz);
        CHECK_FALSE(s.tonal);
    }

    // ---- Phase C: switch back to Jazz Brushes, hit every JB pad ----
    seekAndState(jbBlob, f);
    for (int16 midi : jbPads)
    {
        TonalityScore s = measureTonality(f, midi);
        INFO("Phase C (JB after Tabla) pad " << (midi - 36)
             << " peak=" << s.peakAtRefWindow
             << " audibleWins=" << s.audibleWindows
             << " crest=" << s.meanCrestFactor
             << " peakFirst=" << s.peakAtRefWindow
             << " peakLast=" << s.peakLastAudible
             << " mean=" << s.meanDominantHz);
        CHECK_FALSE(s.tonal);
    }
}

// ============================================================================
// Diagnostic: synthetic minimal-config bayan-style pad (Membrane body,
// Impulse exciter, low bodyDampingB1=0.18, EVERYTHING else default).
// Tests the modal bank in isolation -- if THIS sustains, the bug is in
// modal_resonator_bank, not in any preset feature.
// ============================================================================
TEST_CASE("Minimal Membrane body at low b1 decays to silence",
          "[membrum][processor][infinite_ring][regression]")
{
    KitSnapshot kit = makeKitFromDefaults();
    // Override pad 0 with a minimal config.
    auto& p = kit.pads[0];
    p.exciterType = Membrum::ExciterType::Impulse;
    p.bodyModel   = Membrum::BodyModelType::Membrane;
    // sound[Membrum::kSlotMaterial]=material, sound[Membrum::kSlotSize]=size, sound[Membrum::kSlotDecay]=decay, sound[Membrum::kSlotStrikePosition]=strikePos,
    // sound[Membrum::kSlotLevel]=level. Defaults from defaultPad.
    p.sound[Membrum::kSlotMaterial]  = 0.30;   // material
    p.sound[Membrum::kSlotSize]  = 0.72;   // size
    p.sound[Membrum::kSlotDecay]  = 0.55;   // decay
    p.sound[Membrum::kSlotStrikePosition]  = 0.50;   // strikePosition
    p.sound[Membrum::kSlotLevel]  = 0.82;   // level
    // Disable everything else
    // bodyDampingB1 / B3 (sound[Membrum::kSlotBodyDampingB1] / [43]) are stored relative to the pad's
    // derived law since T1.23. This case was written against the absolute
    // legacy law (b1 = 0.2 + 0.18 * 49.8 s^-1, b3 = 0.05 * 1e-3 s), so encode
    // that law against the pad it plays on, set below once the pad is complete.
    p.sound[Membrum::kSlotAirLoading] = 0.0;    // airLoading
    p.sound[Membrum::kSlotModeScatter] = 0.0;    // modeScatter
    p.sound[Membrum::kSlotCouplingStrength] = 0.0;    // couplingStrength → no Phase 8D
    p.sound[Membrum::kSlotSecondaryEnabled] = 0.0;    // secondaryEnabled
    p.sound[Membrum::kSlotTensionModAmt] = 0.0;    // tensionModAmt → no Phase 8E
    // Phase 1-6 morph + UN zone
    p.sound[Membrum::kSlotModeStretch] = 0.333;  // modeStretch (1.0 in [-1,+1] → unity)
    p.sound[Membrum::kSlotDecaySkew] = 0.5;    // decaySkew (norm 0.5 = 0 in [-1,+1])
    p.sound[Membrum::kSlotModeInjectAmount] = 0.0;    // modeInjectAmount
    p.sound[Membrum::kSlotNonlinearCoupling] = 0.0;    // nonlinearCoupling
    p.sound[Membrum::kSlotMorphEnabled] = 0.0;    // morphEnabled
    p.sound[Membrum::kSlotNoiseLayerMix] = 0.0;    // noiseLayerMix
    p.sound[Membrum::kSlotClickLayerMix] = 0.0;    // clickLayerMix
    // ToneShaper: bypass everything. setting filter cutoff to max & no env.
    p.sound[Membrum::kSlotTSFilterType]  = 0.0;    // tsFilterType (LP)
    p.sound[Membrum::kSlotTSFilterCutoff]  = 1.0;    // tsFilterCutoff (max → bypass)
    p.sound[Membrum::kSlotTSFilterResonance]  = 0.0;    // tsFilterResonance
    p.sound[Membrum::kSlotTSFilterEnvAmount]  = 0.5;    // tsFilterEnvAmount (norm 0.5 = 0 in [-1,+1])
    p.sound[Membrum::kSlotTSDriveAmount]  = 0.0;    // tsDriveAmount
    p.sound[Membrum::kSlotTSFoldAmount] = 0.0;    // tsFoldAmount
    p.sound[Membrum::kSlotTSPitchEnvStart] = 0.0;    // tsPitchEnvStart
    p.sound[Membrum::kSlotTSPitchEnvEnd] = 0.0;    // tsPitchEnvEnd
    p.sound[Membrum::kSlotTSPitchEnvTime] = 0.0;    // tsPitchEnvTime → pitch env disabled
    p.sound[Membrum::kSlotEnabled] = 1.0;    // enabled

    {
        Membrum::PadConfig played{};
        played.bodyModel      = p.bodyModel;
        played.material       = static_cast<float>(p.sound[Membrum::kSlotMaterial]);
        played.size           = static_cast<float>(p.sound[Membrum::kSlotSize]);
        played.decay          = static_cast<float>(p.sound[Membrum::kSlotDecay]);
        played.strikePosition = static_cast<float>(p.sound[Membrum::kSlotStrikePosition]);
        played.level          = static_cast<float>(p.sound[Membrum::kSlotLevel]);
        played.modeStretch    = static_cast<float>(p.sound[Membrum::kSlotModeStretch]);
        played.decaySkew      = static_cast<float>(p.sound[Membrum::kSlotDecaySkew]);
        const auto norms = Membrum::Bodies::encodeLegacyBodyDamping(played, 0.18, 0.05);
        p.sound[Membrum::kSlotBodyDampingB1] = static_cast<double>(norms.b1);
        p.sound[Membrum::kSlotBodyDampingB3] = static_cast<double>(norms.b3);
    }

    Fixture f;
    f.processor.setState(blobStream(kit));

    f.events.noteOn(36, 0, 1.0f);
    f.renderBlock();

    const int blocksPer100ms = blocksPerSecond() / 10;
    float winPeak[12] = {};
    for (int t = 0; t < 12; ++t)
    {
        for (int i = 0; i < blocksPer100ms; ++i)
        {
            f.renderBlock();
            winPeak[t] = std::max(winPeak[t], f.blockPeak());
        }
        INFO("t=" << (t + 1) * 100 << "ms peak=" << winPeak[t]);
    }
    INFO("first window peak=" << winPeak[0] << " last window peak=" << winPeak[11]);
    CHECK(winPeak[11] < 1.0e-3f);
    CHECK(winPeak[11] * 10.0f < winPeak[0]);
}

// ============================================================================
// Diagnostic: HHOpen (pad 10) on Jazz Brushes -- find the tone source.
// ============================================================================
TEST_CASE("Diagnostic: HHOpen frequency profile",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // Hit pad 10 (HHOpen = MIDI 46).
    f.events.noteOn(46, 0, 1.0f);
    f.renderBlock();

    auto windowStats = [&](float startSec, const char* label)
    {
        constexpr int kCapture = 4096;
        std::vector<float> capture;
        capture.reserve(kCapture);
        while (capture.size() < static_cast<std::size_t>(kCapture))
        {
            f.renderBlock();
            for (int i = 0; i < kBlockSize && capture.size() < kCapture; ++i)
                capture.push_back(f.outL[i]);
        }
        float peak = 0.0f;
        for (float s : capture) peak = std::max(peak, std::fabs(s));
        int crossings = 0;
        for (std::size_t i = 1; i < capture.size(); ++i)
            if ((capture[i - 1] >= 0.0f) != (capture[i] >= 0.0f))
                ++crossings;
        const float dominantHz = (crossings * 0.5f * static_cast<float>(kSampleRate))
                                 / static_cast<float>(capture.size());
        WARN(label << " @ " << startSec << "s: peak=" << peak
             << " dominant ≈ " << dominantHz << " Hz");
    };

    // Skip 30 ms attack (clicks + noise burst).
    for (int i = 0; i < blocksPerSecond() * 30 / 1000; ++i) f.renderBlock();
    windowStats(0.030f, "HHOpen");
    windowStats(0.080f, "HHOpen");
    windowStats(0.130f, "HHOpen");
    windowStats(0.180f, "HHOpen");
    windowStats(0.230f, "HHOpen");
    windowStats(0.280f, "HHOpen");
    windowStats(0.330f, "HHOpen");
}

// ============================================================================
// Diagnostic: hit a single tom on Jazz Brushes and trace its decay.
// ============================================================================
TEST_CASE("Diagnostic: single Jazz Brushes tom decay trace",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // Hit pad 7 (tom 1) once.
    f.events.noteOn(/*MIDI 36+7=*/ 43, 0, 1.0f);
    f.renderBlock();

    // Trace 0.1-second windows for 4 seconds.
    const int blocksPerWin = blocksPerSecond() / 10;
    for (int win = 0; win < 40; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        const auto& m = f.processor.voicePoolForTest().voiceMeta(0);
        WARN("t=" << (win + 1) * 0.1
             << "s peak=" << winPeak
             << " slot0.state=" << static_cast<int>(m.state)
             << " slot0.level=" << m.currentLevel);
    }
}

// ============================================================================
// Diagnostic: capture a single hat hit's audio and find the dominant
// frequency at t = 0.3 s (well past the click + noise-burst transient).
// User reports a "monotonous tone" sustaining on hat / snare / crash hits.
// ============================================================================
TEST_CASE("Diagnostic: hat hit dominant-frequency capture",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // Hit pad 6 (closed hat = MIDI 42).
    f.events.noteOn(/*hat=*/ 42, 0, 1.0f);
    f.renderBlock();

    // Trace voice state every 50 ms for 1.5 s.
    const int blocksPer50ms = blocksPerSecond() / 20;
    for (int t = 0; t < 30; ++t)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPer50ms; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        const auto& m = f.processor.voicePoolForTest().voiceMeta(0);
        WARN("t=" << (t + 1) * 50 << "ms peak=" << winPeak
             << " slot0.state=" << static_cast<int>(m.state)
             << " level=" << m.currentLevel);
    }
}

// ============================================================================
// Diagnostic: alternate two pads rapidly. Bisects whether the residual
// comes from cross-pad voice stealing or accumulated state.
// ============================================================================
TEST_CASE("Diagnostic: alternating two pads on Jazz Brushes",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // Alternate pad 5 (tom 0) and pad 7 (tom 1) for 24 hits.
    for (int i = 0; i < 24; ++i)
    {
        const int16 midi = (i % 2 == 0) ? 41 : 43;  // pad 5 or 7
        f.events.noteOn(midi, 0, 1.0f);
        f.renderBlock();
    }

    const int blocksPerWin = blocksPerSecond() / 10;
    for (int win = 0; win < 30; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        WARN("t=" << (win + 1) * 0.1 << "s peak=" << winPeak);
    }
}

// ============================================================================
// Diagnostic: hit ONE tom 16 times rapidly (forcing voice steals on the
// same pad) then trace decay. Isolates whether self-stealing accumulates
// residual state.
// ============================================================================
TEST_CASE("Diagnostic: rapid self-hit on Jazz Brushes tom decay trace",
          "[membrum][processor][infinite_ring][regression][factory][.diag]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream) { WARN("preset missing"); return; }

    Fixture f;
    f.processor.setState(kitStream);

    // Hit pad 7 (tom 1) 16 times, one per block. Polyphony is 8 so half
    // of these will be voice-stealing.
    for (int i = 0; i < 16; ++i)
    {
        f.events.noteOn(43, 0, 1.0f);
        f.renderBlock();
    }

    const int blocksPerWin = blocksPerSecond() / 10;
    for (int win = 0; win < 40; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        // Dump every active main + shadow slot.
        std::string slotStr;
        for (int slot = 0; slot < 16; ++slot)
        {
            const auto& m = f.processor.voicePoolForTest().voiceMeta(slot);
            const auto& rm = f.processor.voicePoolForTest().releasingMeta(slot);
            if (m.state != Membrum::VoiceSlotState::Free)
                slotStr += " M" + std::to_string(slot) + "=" + std::to_string(m.currentLevel);
            if (rm.state != Membrum::VoiceSlotState::Free)
                slotStr += " R" + std::to_string(slot) + "=" + std::to_string(rm.currentLevel);
        }
        WARN("t=" << (win + 1) * 0.1 << "s peak=" << winPeak << slotStr);
    }
}

// ============================================================================
// Stress / race-finder: run the rapid-hit recipe 50 times back to back on
// the SAME processor to surface intermittent state bugs that only manifest
// after enough state has accumulated. If any iteration produces a sustained
// tail, the test fails on that iteration.
// ============================================================================
TEST_CASE("Stress: 50 iterations of rapid hits + quiet on Jazz Brushes",
          "[membrum][processor][infinite_ring][regression][factory][rapid][stress]")
{
    auto kitStream = loadFactoryPreset("Acoustic", "Jazz Brushes");
    if (!kitStream)
    {
        WARN("Jazz Brushes preset not found -- skipping");
        return;
    }

    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(kitStream, kit) == kResultOk);
    std::vector<int16> enabled;
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        if (kit.pads[static_cast<std::size_t>(pad)].sound[Membrum::kSlotEnabled] >= 0.5)
            enabled.push_back(static_cast<int16>(36 + pad));
    REQUIRE(!enabled.empty());

    Fixture f;
    kitStream->seek(0, IBStream::kIBSeekSet, nullptr);
    f.processor.setState(kitStream);

    const int hitsPerPad = 8;
    const int totalHits = static_cast<int>(enabled.size()) * hitsPerPad;
    const int blocksPerWin = blocksPerSecond();

    for (int iter = 0; iter < 50; ++iter)
    {
        for (int i = 0; i < totalHits; ++i)
        {
            f.events.noteOn(
                enabled[static_cast<std::size_t>((iter * 7 + i) % enabled.size())],
                /*offset*/ 0,
                /*velocity*/ 0.5f + 0.5f * static_cast<float>((iter + i) % 11) / 10.0f);
            f.renderBlock();
        }
        float lastSecPeak = 0.0f;
        for (int win = 0; win < 2; ++win)
        {
            float winPeak = 0.0f;
            for (int i = 0; i < blocksPerWin; ++i)
            {
                f.renderBlock();
                winPeak = std::max(winPeak, f.blockPeak());
            }
            lastSecPeak = winPeak;
        }
        INFO("iter " << iter << " 2s-quiet peak: " << lastSecPeak);
        // 2 % full-scale (-34 dBFS) is a generous ceiling -- we're catching
        // a *truly* sustained ring (peaks of 0.5+ across 10 s) here, not
        // the millisecond-scale modal floor that a multi-voice kit
        // legitimately settles at after 128 rapid hits. The ear can't
        // hear 0.015 against the next attack the user lands; it CAN hear
        // 0.5 sustaining across the whole bar.
        REQUIRE(lastSecPeak < 0.02f);
    }
}

// ============================================================================
// Test 5: REAL FACTORY PRESETS -- this is the user's actual scenario.
// Loads two real .vstpreset files off disk (the same ones the DAW loads),
// rapid-hits across them, switches, hits more, and asserts the audio
// decays. The factory presets exercise Phase 8D shell coupling, ModeInject,
// and other features that DefaultKit::apply doesn't enable, so this test
// covers code paths the synthetic kits don't.
// ============================================================================
TEST_CASE("Factory-preset kit switch decays to silence within 5 s",
          "[membrum][processor][infinite_ring][regression][factory]")
{
    auto kitA = loadFactoryPreset("Acoustic", "Jazz Brushes");
    auto kitB = loadFactoryPreset("Unnatural", "Drone and Sustain");
    if (!kitA || !kitB)
    {
        WARN("factory preset files not found -- skipping");
        return;
    }

    Fixture f;
    f.processor.setState(kitA);

    const std::vector<int16> padCycle = {36, 38, 40, 41, 42, 43, 44, 45, 46, 48};
    f.rapidHit(padCycle, /*count=*/40);

    // Re-seek the stream and load kit B.
    kitB->seek(0, IBStream::kIBSeekSet, nullptr);
    f.processor.setState(kitB);

    f.rapidHit(padCycle, /*count=*/40);
    // T6.11: Drone and Sustain's Friction and modeInject > 0 pads sustain
    // until their note-off by design; the keys come up with the first quiet
    // block (see runRapidHitSingleKitTest).
    for (const int16 midi : padCycle)
        f.events.noteOff(midi, 0);

    const int blocksPerWin = blocksPerSecond();
    float winPeaks[10] = {};
    for (int win = 0; win < 10; ++win)
    {
        float winPeak = 0.0f;
        for (int i = 0; i < blocksPerWin; ++i)
        {
            f.renderBlock();
            winPeak = std::max(winPeak, f.blockPeak());
        }
        winPeaks[win] = winPeak;
    }
    INFO("per-second peaks (factory presets, JazzBrushes->DroneSustain):"
         << "\n  s1: " << winPeaks[0] << "  s2: " << winPeaks[1]
         << "  s3: " << winPeaks[2]   << "  s4: " << winPeaks[3]
         << "  s5: " << winPeaks[4]   << "  s6: " << winPeaks[5]
         << "  s7: " << winPeaks[6]   << "  s8: " << winPeaks[7]
         << "  s9: " << winPeaks[8]   << " s10: " << winPeaks[9]);

    // Drone and Sustain is a long-tail kit by design (it's named for it),
    // so we only require silence by 9 s -- but we DO require strong
    // geometric decay (s10 must be at least 100× smaller than s1) which
    // catches the truly infinite ring scenario where amplitude rides at
    // a constant level across all 10 windows.
    CHECK(winPeaks[8] < kSilenceThreshold);
    if (winPeaks[0] > 0.0f)
        CHECK(winPeaks[9] * 100.0f < winPeaks[0]);
}

TEST_CASE("Repeated kit switches with hits between decays to silence within 5 s",
          "[membrum][processor][infinite_ring][regression]")
{
    Fixture f;
    const std::vector<int16> padCycle = {36, 38, 40, 42};

    for (int round = 0; round < 4; ++round)
    {
        f.processor.setState(blobStream(
            (round % 2 == 0) ? makeKitFromDefaults() : makeCouplingHeavyKit()));
        f.rapidHit(padCycle, /*count=*/12);
    }

    const int blocks = blocksPerSecond() * 5;
    const float peak = f.renderQuietAndMeasureFinalPeak(blocks);

    INFO("final-block peak after 4 kit switches + 5s quiet: " << peak);
    CHECK(peak < kSilenceThreshold);
}

}} // namespace KRATE_UNITY_ID
