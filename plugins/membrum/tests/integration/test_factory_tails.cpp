// ==============================================================================
// Factory pad tails are lower-bound tested (fix plan T8.5, MB-144)
// ==============================================================================
// The infinite-ring sweeps bound a tail only from above. Nothing asserted that a tail
// is not cut early (the per-block auto note-off, the voice force-retire), and the
// retirement's length used to depend on the host block size. Harness: a real Processor
// behind 16 output buses (Membrum::TestRig, T8.1), 48 kHz, velocity 100/127, every
// enabled pad of every factory kit, NOTE-ON ONLY, rendered until no voice is active plus
// 16 quiet blocks, capped at 12 s (a pad still sounding at the cap is an infinite ring).
//
//   Per kit, per enabled pad, block 64 and block 1024, from the mono signal in 10 ms RMS frames:
//     decay    = the probe's -60 dB-below-maximum time;
//     tNatural = a line fitted in dB to the frames after the loudest frame that lie 6..40 dB
//                below it, extrapolated to the time it reaches -60 dB (R5, pre-authorized:
//                the plan's 6..20 dB window read a concave natural tail, one that steepens as it
//                falls, as cut: Trap Modern 36, Hand Drums 51, Latin Perc 60, Experimental FX 53
//                and Orchestral 40 read 0.73-0.89 with both retirements off and 0.98-1.01 on
//                6..40 dB; a cut still ends the tail before its own line reaches -60 dB).
//   (a) block-size invariance: |d64 - d1024| <= max(10 % of the longer, 10 ms);
//   (b) a pad whose longer decay is >= 0.5 s is not cut early: decay >= 0.9 * tNatural at
//       both block sizes, with at least three frames in the fit window.
//   A pad that sustains until a note-off (Friction, modeInject > 0 in the config it PLAYS, its
//   macro offsets applied; fix plan T6.11) never ends on a note-on-only hit, so both renders
//   send a note-off at 0.5 s and decay / tNatural / the fit window are measured from it (lane B
//   recommendation R1, pre-authorized). Where nothing sounds at that note-off (no frame reaches
//   -100 dBFS: the hit rang out while the note was held), the pad is read from its hit.
//   A Feedback pad holds its loop for Amount x 0.8 s and lets it fall 60 dB in 0.15 + Amount x
//   0.45 s by design (FeedbackExciter), so its tail is read from the end of that loop drive
//   (R4, pre-authorized). Where nothing sounds there, it is read from its hit for (a) only. A
//   Feedback note is not held, so the engine retires it 60 dB under its HIT's peak sample (user
//   ruling 8a482d9d): its post-drive tail ends there, not 60 dB under its own quieter reference
//   (Drone and Sustain 48: -76 dBFS after the drive, 32 dB under the hit), and decay, tNatural
//   and the fit window stop at that floor. Bar unchanged.
//   Two decays are compared in whole 10 ms frames, so a bound met exactly never depends on
//   floating-point rounding.
//
//   Step 3 (T2.9 ruled FR-114: a note-off releases only a sustaining exciter), block 256: a
//   note-off 100 ms after the note-on must not shorten a pad's tail, decayWithOff >=
//   0.9 * decayWithout. Pads that sustain until note-off are excluded (their release is
//   T6.11's own test); the number excluded is printed (R3).
//
// Every CHECK carries an INFO with kit, note, exciter, body and the readings. Thresholds
// are the plan's; none is moved to get green.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"

#include "dsp/exciters/feedback_exciter.h"
#include "dsp/macro_offsets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Membrum::TestRig::FactoryKit;
using Membrum::TestRig::ProcessorRig;

constexpr double kSampleRate = 48000.0;
constexpr float kVelocity100 = 100.0f / 127.0f;
constexpr int kCapSamples = static_cast<int>(kSampleRate * 12.0);
constexpr int kFrame = static_cast<int>(kSampleRate * 0.01); // 10 ms
constexpr double kFrameS = 0.01;
constexpr int kHeldNoteOffSamples = static_cast<int>(kSampleRate * 0.5);
constexpr int kStep3NoteOffSamples = static_cast<int>(kSampleRate * 0.1);
constexpr int kLongPadFrames = 50; // 0.5 s
constexpr double kNotCutRatio = 0.9;
constexpr double kFitTopDb = 6.0;     // fit window: 6 dB ...
constexpr double kFitBottomDb = 40.0; // ... to 40 dB below the loudest frame (R5)
constexpr double kNoFit = 1.0e9; // tNatural when the window holds no falling line
// A tail whose loudest 10 ms frame is below -100 dBFS RMS is silence (the rig's floor,
// HitFeatures::silent()). Its -60 dB point would lie under the 1e-8 that the rig's early stop
// calls quiet, where how much is rendered depends on the block size (16 quiet blocks end it).
constexpr double kSilentRms = 1.0e-5;

// A decay is a whole number of 10 ms frames. The bounds that compare two decays are checked
// on the frame counts, so a difference of exactly one frame, exactly 10 % or exactly 0.9
// never depends on how n * 0.01 rounds (0.07 - 0.06 > 0.01 in double).
struct TailReading
{
    double refDb = -200.0;    // the loudest frame at or after the start frame, dBFS RMS
    double targetDb = -260.0; // where the tail ends: refDb - 60, or the engine's floor if higher
    int decayFrames = 0;      // from the start frame
    double decay = 0.0;       // decayFrames in seconds
    double tNatural = kNoFit; // from the start frame, seconds
    int fitFrames = 0;
    bool capped = false;      // a voice was still active at the 12 s cap
    bool silent = false;      // no frame at or after the start frame reaches kSilentRms
    bool fromHit = false;     // silent at its note-off / drive end: read from the hit
};

// Does the pad sustain until a note-off (Friction bows, modeInject > 0 holds its plateau)?
// `cfg` is the config the voice plays (macro offsets applied): 14 factory pads store an inject
// amount their macros take to 0 (Jazz Brushes 36, 40, 41, 43, 45, 47, 48, 50; Rock Big Room 36;
// Vintage Wood 36, 40, 43, 45, 47) and hold nothing.
bool sustainsUntilNoteOff(const Membrum::PadConfig& cfg)
{
    return cfg.exciterType == Membrum::ExciterType::Friction || cfg.modeInjectAmount > 0.0f;
}

// R4: the frame at which a Feedback pad's loop drive has ended (hold, then its -60 dB fall).
std::size_t feedbackDriveEndFrame(const Membrum::PadConfig& cfg)
{
    using FB = Membrum::FeedbackExciter;
    const double a = std::clamp(static_cast<double>(cfg.feedbackAmount), 0.0, 1.0);
    const double s = a * FB::kMaxLoopHoldSec + FB::kMinLoopDecaySec + a * (FB::kMaxLoopDecaySec - FB::kMinLoopDecaySec);
    return static_cast<std::size_t>(std::ceil(s / kFrameS));
}

std::vector<double> rmsFrames(const std::vector<float>& L, const std::vector<float>& R)
{
    const std::size_t n = L.size() / static_cast<std::size_t>(kFrame);
    std::vector<double> fr(n, 0.0);
    for (std::size_t k = 0; k < n; ++k)
    {
        double e = 0.0;
        for (int i = 0; i < kFrame; ++i)
        {
            const std::size_t s = k * static_cast<std::size_t>(kFrame) + static_cast<std::size_t>(i);
            const double v = 0.5 * (static_cast<double>(L[s]) + static_cast<double>(R[s]));
            e += v * v;
        }
        fr[k] = std::sqrt(e / static_cast<double>(kFrame));
    }
    return fr;
}

// decay and tNatural of the tail that starts at `startFrame` (0: the hit; 50: a 0.5 s note-off).
// The tail's end is 60 dB under its loudest frame, but never under `floorDb` (dBFS): the engine
// retires a note that is not held 60 dB under its hit's peak sample (user ruling 8a482d9d), so a
// Feedback pad's post-drive tail (R4) cannot ring 60 dB under its own, quieter reference. Its
// decay, its line's tNatural and its fit window then end at that floor.
TailReading readTail(const std::vector<double>& fr, std::size_t startFrame, double floorDb = -1.0e9)
{
    TailReading t;
    std::size_t k0 = startFrame;
    double maxR = 0.0;
    for (std::size_t k = startFrame; k < fr.size(); ++k)
        if (fr[k] > maxR)
        {
            maxR = fr[k];
            k0 = k;
        }
    if (maxR > 0.0)
        t.refDb = 20.0 * std::log10(maxR);
    if (!(maxR >= kSilentRms))
    {
        t.silent = true;
        return t;
    }
    t.targetDb = std::max(t.refDb - 60.0, floorDb);
    const double th = std::pow(10.0, t.targetDb / 20.0);
    std::size_t last = startFrame;
    for (std::size_t k = startFrame; k < fr.size(); ++k)
        if (fr[k] > th)
            last = k;
    t.decayFrames = static_cast<int>(last + 1 - startFrame);
    t.decay = static_cast<double>(t.decayFrames) * kFrameS;

    const double refDb = t.refDb;
    double sx = 0.0;
    double sy = 0.0;
    double sxx = 0.0;
    double sxy = 0.0;
    int n = 0;
    for (std::size_t k = k0 + 1; k < fr.size(); ++k)
    {
        if (!(fr[k] > 0.0))
            continue;
        const double db = 20.0 * std::log10(fr[k]);
        if (db > refDb - kFitTopDb || db < std::max(refDb - kFitBottomDb, floorDb))
            continue;
        const double x = static_cast<double>(k) * kFrameS;
        sx += x;
        sy += db;
        sxx += x * x;
        sxy += x * db;
        ++n;
    }
    t.fitFrames = n;
    if (n >= 2)
    {
        const double den = n * sxx - sx * sx;
        if (den > 0.0)
        {
            const double slope = (n * sxy - sx * sy) / den; // dB per second
            const double icpt = (sy - slope * sx) / n;
            if (slope < 0.0)
                t.tNatural = (t.targetDb - icpt) / slope - static_cast<double>(startFrame) * kFrameS;
        }
    }
    return t;
}

// Load the kit, hit `note`, optionally release at noteOffAt (< 0: none), and read the tail from
// `start` (0: the hit; a held pad's note-off frame; a Feedback pad's drive-end frame, R4).
// Nothing sounding at a later start (a modeInject plateau far under the hit, a hit that rang
// out while the note was held, a loop that died with its drive) leaves no tail there: the hit
// is read instead.
TailReading renderTail(ProcessorRig& rig, const FactoryKit& kit, int note, int noteOffAt, std::size_t start,
                       bool hitPeakFloor = false)
{
    const auto r = Membrum::TestRig::hitPad(rig, kit, note, kVelocity100, kCapSamples, noteOffAt);
    const bool capped = rig.proc->voicePoolForTest().isAnyVoiceActive();
    const auto fr = rmsFrames(r.L, r.R);
    // R4: 60 dB under the hit's peak sample, the engine's window for a note that is not held.
    double floorDb = -1.0e9;
    if (hitPeakFloor)
    {
        double peak = 0.0;
        for (std::size_t s = 0; s < r.L.size(); ++s)
            peak = std::max(peak, std::abs(0.5 * (static_cast<double>(r.L[s]) + static_cast<double>(r.R[s]))));
        if (peak > 0.0)
            floorDb = 20.0 * std::log10(peak) - 60.0;
    }
    TailReading t = readTail(fr, start, floorDb);
    if (start > 0u && t.silent)
    {
        t = readTail(fr, 0);
        t.fromHit = true;
    }
    t.capped = capped;
    return t;
}

void runNaturalDecay(int index)
{
    const FactoryKit kit = Membrum::TestRig::loadFactoryKit(index);
    INFO("kit " << kit.category << "/" << kit.name);
    REQUIRE(kit.ok);

    ProcessorRig rig64(kSampleRate, 64);
    ProcessorRig rig1024(kSampleRate, 1024);
    Membrum::TestRig::loadKitInto(rig64, kit);
    Membrum::TestRig::loadKitInto(rig1024, kit);

    int pads = 0;
    int held = 0;
    int heldReadFromHit = 0;
    int feedback = 0;
    int feedbackReadFromHit = 0;
    int longPads = 0;
    double worstA = 0.0;
    int worstANote = 0;
    double worstB64 = 1.0e9;
    int worstB64Note = 0;
    double worstB1024 = 1.0e9;
    int worstB1024Note = 0;
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        const auto& stored = rig64.proc->voicePoolForTest().padConfig(p);
        if (stored.enabled < 0.5f)
            continue;
        const Membrum::PadConfig cfg = Membrum::applyMacroOffsets(stored); // what the voice plays
        const int note = 36 + p;
        const bool holds = sustainsUntilNoteOff(cfg);
        const bool loopDrive = !holds && cfg.exciterType == Membrum::ExciterType::Feedback;
        const int noteOffAt = holds ? kHeldNoteOffSamples : -1;
        const std::size_t start = holds ? static_cast<std::size_t>(kHeldNoteOffSamples / kFrame)
                                        : (loopDrive ? feedbackDriveEndFrame(cfg) : 0u);
        const TailReading a = renderTail(rig64, kit, note, noteOffAt, start, loopDrive);
        const TailReading b = renderTail(rig1024, kit, note, noteOffAt, start, loopDrive);
        ++pads;
        if (holds)
            ++held;
        if (loopDrive)
            ++feedback;
        if (holds && (a.fromHit || b.fromHit))
            ++heldReadFromHit;
        if (loopDrive && (a.fromHit || b.fromHit))
            ++feedbackReadFromHit;

        INFO("kit " << kit.name << " note " << note << " exciter " << static_cast<int>(cfg.exciterType)
                    << " body " << static_cast<int>(cfg.bodyModel) << (holds ? " (held, note-off 0.5 s)" : "")
                    << (loopDrive ? " (Feedback, read from the drive end)" : "")
                    << (a.fromHit || b.fromHit ? " (silent there: read from the hit)" : "")
                    << " d64 " << a.decay << " d1024 " << b.decay << " tNatural64 " << a.tNatural
                    << " tNatural1024 " << b.tNatural << " fit64 " << a.fitFrames << " fit1024 "
                    << b.fitFrames << " ref64 " << a.refDb << " ref1024 " << b.refDb << " dBFS, tail end64 "
                    << a.targetDb << " end1024 " << b.targetDb << " dBFS");
        // A pad still sounding at 12 s is an infinite ring (the sweeps in
        // test_kit_switch_infinite_ring.cpp name it).
        REQUIRE_FALSE(a.capped);
        REQUIRE_FALSE(b.capped);
        // Both block sizes agree on whether anything sounds at the note-off, and on silence.
        CHECK(a.fromHit == b.fromHit);
        if (a.silent || b.silent)
        {
            CHECK(a.silent == b.silent);
            continue;
        }

        // (a) |d64 - d1024| <= max(10 % of the longer, one 10 ms frame), times ten in frames.
        const int longerFrames = std::max(a.decayFrames, b.decayFrames);
        const int diffTimes10 = 10 * std::abs(a.decayFrames - b.decayFrames);
        const int allowedTimes10 = std::max(longerFrames, 10);
        CHECK(diffTimes10 <= allowedTimes10);
        const double ratioA = static_cast<double>(diffTimes10) / static_cast<double>(allowedTimes10);
        if (ratioA > worstA)
        {
            worstA = ratioA;
            worstANote = note;
        }

        // R4: a Feedback pad with nothing sounding after its loop drive gets (a) only.
        const bool feedbackFromHit = loopDrive && (a.fromHit || b.fromHit);
        if (longerFrames >= kLongPadFrames && !feedbackFromHit)
        {
            ++longPads;
            CHECK(a.fitFrames >= 3);
            CHECK(b.fitFrames >= 3);
            CHECK(a.decay >= kNotCutRatio * a.tNatural);
            CHECK(b.decay >= kNotCutRatio * b.tNatural);
            const double r64 = a.decay / a.tNatural;
            const double r1024 = b.decay / b.tNatural;
            if (r64 < worstB64)
            {
                worstB64 = r64;
                worstB64Note = note;
            }
            if (r1024 < worstB1024)
            {
                worstB1024 = r1024;
                worstB1024Note = note;
            }
        }
    }
    std::printf("TAIL %s | pads %d | held %d (silent at the note-off, read from the hit: %d) | Feedback %d (silent "
                "after the drive, (a) only: %d) | long %d | worst (a) |d64-d1024| / allowed %.3f (note %d) | worst (b) "
                "decay/tNatural at 64 %.3f (note %d), at 1024 %.3f (note %d)\n",
                kit.name.c_str(), pads, held, heldReadFromHit, feedback, feedbackReadFromHit, longPads, worstA,
                worstANote, worstB64, worstB64Note, worstB1024, worstB1024Note);
}

void runNoteOffKeepsTail(int index)
{
    const FactoryKit kit = Membrum::TestRig::loadFactoryKit(index);
    INFO("kit " << kit.category << "/" << kit.name);
    REQUIRE(kit.ok);

    ProcessorRig rig(kSampleRate, 256);
    Membrum::TestRig::loadKitInto(rig, kit);

    int pads = 0;
    int excluded = 0;
    double worst = 1.0e9;
    int worstNote = 0;
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        const auto& stored = rig.proc->voicePoolForTest().padConfig(p);
        if (stored.enabled < 0.5f)
            continue;
        const Membrum::PadConfig cfg = Membrum::applyMacroOffsets(stored); // what the voice plays
        if (sustainsUntilNoteOff(cfg))
        {
            ++excluded;
            continue;
        }
        const int note = 36 + p;
        const TailReading without = renderTail(rig, kit, note, -1, 0u);
        const TailReading withOff = renderTail(rig, kit, note, kStep3NoteOffSamples, 0u);
        ++pads;
        INFO("kit " << kit.name << " note " << note << " exciter " << static_cast<int>(cfg.exciterType)
                    << " body " << static_cast<int>(cfg.bodyModel) << " decayWithout " << without.decay
                    << " decayWithOff " << withOff.decay);
        REQUIRE_FALSE(without.capped);
        REQUIRE_FALSE(withOff.capped);
        if (without.silent)
            continue;
        // decayWithOff >= 0.9 * decayWithout, times ten in frames.
        CHECK(10 * withOff.decayFrames >= 9 * without.decayFrames);
        if (without.decayFrames > 0)
        {
            const double ratio = withOff.decay / without.decay;
            if (ratio < worst)
            {
                worst = ratio;
                worstNote = note;
            }
        }
    }
    std::printf("TAILOFF %s | pads %d | excluded (sustain until note-off) %d | worst decayWithOff/decayWithout "
                "%.3f (note %d)\n",
                kit.name.c_str(), pads, excluded, worst, worstNote);
}

#define MEMBRUM_FACTORY_TAIL(N)                                                                                \
    TEST_CASE("Factory pads are not cut before their natural decay: kit " #N,                                  \
              "[membrum][processor][factory][tail][long]")                                                     \
    {                                                                                                          \
        runNaturalDecay(N);                                                                                    \
    }                                                                                                          \
    TEST_CASE("A short MIDI note does not cut a factory pad's tail: kit " #N,                                  \
              "[membrum][processor][factory][tail][long]")                                                     \
    {                                                                                                          \
        runNoteOffKeepsTail(N);                                                                                \
    }

static_assert(Membrum::TestRig::kFactoryKits.size() == 20, "the macros below name every factory kit");

} // namespace

MEMBRUM_FACTORY_TAIL(0)
MEMBRUM_FACTORY_TAIL(1)
MEMBRUM_FACTORY_TAIL(2)
MEMBRUM_FACTORY_TAIL(3)
MEMBRUM_FACTORY_TAIL(4)
MEMBRUM_FACTORY_TAIL(5)
MEMBRUM_FACTORY_TAIL(6)
MEMBRUM_FACTORY_TAIL(7)
MEMBRUM_FACTORY_TAIL(8)
MEMBRUM_FACTORY_TAIL(9)
MEMBRUM_FACTORY_TAIL(10)
MEMBRUM_FACTORY_TAIL(11)
MEMBRUM_FACTORY_TAIL(12)
MEMBRUM_FACTORY_TAIL(13)
MEMBRUM_FACTORY_TAIL(14)
MEMBRUM_FACTORY_TAIL(15)
MEMBRUM_FACTORY_TAIL(16)
MEMBRUM_FACTORY_TAIL(17)
MEMBRUM_FACTORY_TAIL(18)
MEMBRUM_FACTORY_TAIL(19)

}} // namespace KRATE_UNITY_ID
#undef MEMBRUM_FACTORY_TAIL
