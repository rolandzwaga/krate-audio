// ==============================================================================
// A voice retires relative to its own tail (fix plan T8.7, retirement ruling
// "T8.5 -> T8.7", user 2026-11-28, option (A))
// ==============================================================================
// Lane B's factory-tail rule (b) (T8.5: a pad whose decay is at least 0.5 s
// reaches its -60 dB point no earlier than 0.9 x tNatural, the -60 dB time a
// line fitted to its first 6-20 dB of decay predicts) failed on 122 of 177
// long pads, by two retirement mechanisms:
//   1. the auto-release (T1.13) fired at an absolute level scaled by velocity
//      only (T4.38 Q5), -60 dBFS at full velocity, so a quiet pad's tail was
//      cut 30-50 dB below its own loudest level (a cliff at -73 to -80 dBFS
//      RMS whatever the pad's Level);
//   2. the safety net (1.365 s of body silence) retired a held pad's voice
//      while its released Mode Inject series or bow tail still sounded
//      (Glass Bell Garden 55 stopped dead at -81 dBFS 2.05 s after its
//      note-off).
// The ruling: the auto-release fires no higher than 60 dB below the tail's
// own loudest level (for a held note, measured from its note-off); the safety
// net does not count a sounding Mode Inject or bow tail as silence.
//
// Harness: a VoicePool at 48 kHz, block 256, one factory pad (its kit's voice
// settings), velocity 100/127, hits 0-7 (hit replay). A pad that sustains
// until its note-off (Friction, modeInject > 0; T6.11) gets a note-off at
// 0.5 s (the pool takes it at the next block start, 0.501 s) and its tail is
// read from frame 50 (0.5 s), as lane B's test reads it. From the
// mono output in 10 ms RMS frames, from the start frame (the hit or the
// note-off):
//   decay    = the end of the last frame above the loudest frame - 60 dB;
//   tNatural = the -60 dB time of a line fitted in dB to the frames after the
//              loudest one that lie 6-40 dB below it (lane B's R5 window:
//              the 6-20 dB window over-predicts a concave tail, and a cut
//              still ends the tail before its own line reaches -60 dB).
// Asserted per hit:
//   (1) "auto-release": decay >= 0.9 x tNatural, with the pad at its stored
//       Level and 30 dB below it (an absolute threshold cuts the quieter
//       render earlier; one relative to the tail cuts neither);
//   (2) "safety net": decay >= 0.9 x tNatural, and the last 10 ms frame
//       before the voice retires is at least 60 dB below the tail's loudest
//       frame (no voice retires while its tail still sounds).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_config.h"
#include "state/state_codec.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;

namespace {

constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 256;
constexpr float kVelocity100 = 100.0f / 127.0f;
constexpr int kCapSamples = static_cast<int>(kSampleRate * 12.0);
constexpr int kFrame = static_cast<int>(kSampleRate * 0.01); // 10 ms
constexpr double kFrameS = 0.01;
constexpr int kHeldNoteOffSamples = static_cast<int>(kSampleRate * 0.5);
constexpr double kNotCutRatio = 0.9;
constexpr double kNoFit = 1.0e9;
constexpr std::uint32_t kHits = 8;
constexpr float kQuietLevelFactor = 0.0316228f; // -30 dB

struct PadRef
{
    int kitIndex; // into TestRig::kFactoryKits
    int note;
};

// As the voice plays the pad: the macros move modeInjectAmount (a stored 0.045
// under a low Brightness plays 0, and that pad holds nothing).
bool sustainsUntilNoteOff(const PadConfig& stored)
{
    const PadConfig played = applyMacroOffsets(stored);
    return played.exciterType == ExciterType::Friction || played.modeInjectAmount > 0.0f;
}

struct TailRender
{
    std::vector<double> frames; // 10 ms RMS of the mono output
    int retiredFrame = -1;      // first frame after the voice retired (-1: still active at the cap)
    bool held = false;
};

// One hit of the pad on a fresh pool, rendered until no voice is active, plus
// 100 ms, or to the 12 s cap.
TailRender renderHit(const State::KitSnapshot& kit, int pad, std::uint32_t hit, float levelFactor)
{
    auto pool = std::make_unique<VoicePool>();
    State::applyPadSnapshot(kit.pads[static_cast<std::size_t>(pad)], pool->padConfigMut(pad));
    pool->setPadChokeGroup(pad, pool->padConfig(pad).chokeGroup);
    pool->setMaxPolyphony(kit.maxPolyphony);
    pool->setVoiceStealingPolicy(static_cast<VoiceStealingPolicy>(kit.voiceStealingPolicy));
    pool->padConfigMut(pad).level *= levelFactor;
    pool->prepare(kSampleRate, kBlock);

    TailRender t;
    t.held = sustainsUntilNoteOff(pool->padConfig(pad));
    const auto note = static_cast<std::uint8_t>(36 + pad);
    pool->setPadHitCountForTest(pad, hit);
    pool->noteOn(note, kVelocity100);

    std::vector<float> l(kBlock);
    std::vector<float> r(kBlock);
    std::vector<double> mono;
    mono.reserve(static_cast<std::size_t>(kCapSamples));
    int retiredAt = -1;
    for (int done = 0; done < kCapSamples; done += kBlock)
    {
        // The pool takes events at block starts: the note-off goes in the
        // first block that starts at or after 0.5 s (0.501 s).
        if (t.held && done >= kHeldNoteOffSamples && done < kHeldNoteOffSamples + kBlock)
            pool->noteOff(note);
        pool->processBlock(l.data(), r.data(), kBlock);
        for (int i = 0; i < kBlock; ++i)
            mono.push_back(0.5 * (static_cast<double>(l[static_cast<std::size_t>(i)])
                                  + static_cast<double>(r[static_cast<std::size_t>(i)])));
        if (retiredAt < 0 && !pool->isAnyVoiceActive())
            retiredAt = done + kBlock;
        if (retiredAt >= 0 && done + kBlock >= retiredAt + kFrame * 10)
            break;
    }
    const std::size_t n = mono.size() / static_cast<std::size_t>(kFrame);
    t.frames.assign(n, 0.0);
    for (std::size_t k = 0; k < n; ++k)
    {
        double e = 0.0;
        for (int i = 0; i < kFrame; ++i)
        {
            const double v = mono[k * static_cast<std::size_t>(kFrame) + static_cast<std::size_t>(i)];
            e += v * v;
        }
        t.frames[k] = std::sqrt(e / static_cast<double>(kFrame));
    }
    // retiredAt is the end of the block after which no voice was active: frame
    // retiredFrame - 1 is the last one rendered wholly before it.
    if (retiredAt >= 0)
        t.retiredFrame = retiredAt / kFrame;
    return t;
}

struct TailReading
{
    double loudest = 0.0;     // the loudest frame at or after the start frame
    double decay = 0.0;       // s, from the start frame
    double tNatural = kNoFit; // s, from the start frame
    int fitFrames = 0;
    double lastBeforeRetireDb = -200.0; // the frame before the retirement, dB re the loudest
};

TailReading readTail(const TailRender& t)
{
    TailReading out;
    const auto& fr = t.frames;
    const std::size_t start = t.held ? static_cast<std::size_t>(kHeldNoteOffSamples / kFrame) : 0u;
    std::size_t k0 = start;
    for (std::size_t k = start; k < fr.size(); ++k)
        if (fr[k] > out.loudest)
        {
            out.loudest = fr[k];
            k0 = k;
        }
    if (!(out.loudest > 0.0))
        return out;
    const double th = out.loudest * 1.0e-3;
    std::size_t last = start;
    for (std::size_t k = start; k < fr.size(); ++k)
        if (fr[k] > th)
            last = k;
    out.decay = static_cast<double>(last + 1 - start) * kFrameS;

    const double refDb = 20.0 * std::log10(out.loudest);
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
        if (db > refDb - 6.0 || db < refDb - 40.0)
            continue;
        const double x = static_cast<double>(k) * kFrameS;
        sx += x;
        sy += db;
        sxx += x * x;
        sxy += x * db;
        ++n;
    }
    out.fitFrames = n;
    if (n >= 2)
    {
        const double den = n * sxx - sx * sx;
        if (den > 0.0)
        {
            const double slope = (n * sxy - sx * sy) / den;
            const double icpt = (sy - slope * sx) / n;
            if (slope < 0.0)
                out.tNatural = ((refDb - 60.0) - icpt) / slope - static_cast<double>(start) * kFrameS;
        }
    }
    if (t.retiredFrame > 0 && static_cast<std::size_t>(t.retiredFrame) <= fr.size())
    {
        const double lastFrame = fr[static_cast<std::size_t>(t.retiredFrame - 1)];
        out.lastBeforeRetireDb = lastFrame > 0.0 ? 20.0 * std::log10(lastFrame / out.loudest) : -200.0;
    }
    return out;
}

// Renders hits 0..kHits-1 of the pad at `levelFactor` x its Level and checks
// rule (b) per hit (and, with `checkRetireLevel`, that the voice does not
// retire within 60 dB of the tail's loudest frame). Returns the hits' lowest
// decay / tNatural.
double checkPad(const PadRef& ref, float levelFactor, bool checkRetireLevel)
{
    const TestRig::FactoryKit factory = TestRig::loadFactoryKit(ref.kitIndex);
    REQUIRE(factory.ok);
    const int pad = ref.note - 36;
    REQUIRE(factory.snap.pads[static_cast<std::size_t>(pad)].sound[kSlotEnabled] >= 0.5);

    double lo = 1.0e9;
    double hi = 0.0;
    double worstRetireDb = -200.0;
    for (std::uint32_t h = 0; h < kHits; ++h)
    {
        const TailRender t = renderHit(factory.snap, pad, h, levelFactor);
        const TailReading a = readTail(t);
        const double ratio = a.decay / a.tNatural;
        lo = std::min(lo, ratio);
        hi = std::max(hi, ratio);
        worstRetireDb = std::max(worstRetireDb, a.lastBeforeRetireDb);
        INFO(factory.name << " note " << ref.note << " level x" << levelFactor << " hit " << h
                          << (t.held ? " (held, note-off 0.5 s)" : "") << ": loudest "
                          << 20.0 * std::log10(std::max(a.loudest, 1e-12)) << " dBFS, decay " << a.decay
                          << " s, tNatural " << a.tNatural << " s (" << a.fitFrames
                          << " fit frames), decay / tNatural " << ratio << ", retired at frame "
                          << t.retiredFrame << ", last frame before it " << a.lastBeforeRetireDb
                          << " dB re the loudest");
        REQUIRE(t.retiredFrame >= 0); // retires within 12 s
        REQUIRE(a.loudest >= 1.0e-5); // a tail to read (-100 dBFS RMS)
        REQUIRE(a.fitFrames >= 3);
        REQUIRE(a.tNatural >= 0.5); // a long tail (rule (b) applies from 0.5 s)
        CHECK(a.decay >= kNotCutRatio * a.tNatural);
        if (checkRetireLevel)
            CHECK(a.lastBeforeRetireDb <= -60.0);
    }
    UNSCOPED_INFO(factory.name << " note " << ref.note << " level x" << levelFactor << ": decay / tNatural "
                               << lo << " .. " << hi << " over " << kHits
                               << " hits; worst last frame before the retirement " << worstRetireDb
                               << " dB re the loudest");
    return lo;
}

} // namespace

// TestRig::kFactoryKits: 2 Orchestral, 13 Tabla, 14 World Metal, 16 Drone and
// Sustain, 19 Glass Bell Garden. Before the fix (lane B, hit 0, block 64):
// Orchestral 45 0.844, Orchestral 52 0.702, World Metal 54 0.875 and Tabla 49
// (held) 0.655 were cut by the auto-release; Glass Bell Garden 55 0.586,
// Drone and Sustain 37 (held bow and Mode Inject) 0.486 and Tabla 63 0.825 by
// the safety net.
TEST_CASE("Retirement: the auto-release waits until a tail is 60 dB below its own loudest level",
          "[voice_pool][release][retirement]")
{
    constexpr std::array<PadRef, 4> kPads{{{.kitIndex = 2, .note = 45},
                                           {.kitIndex = 2, .note = 52},
                                           {.kitIndex = 14, .note = 54},
                                           {.kitIndex = 13, .note = 49}}};
    for (const auto& ref : kPads)
    {
        (void)checkPad(ref, 1.0f, false);
        (void)checkPad(ref, kQuietLevelFactor, false);
    }
    SUCCEED("per-pad readings above");
}

TEST_CASE("Retirement: the safety net does not retire a voice whose Mode Inject or bow tail still sounds",
          "[voice_pool][release][retirement]")
{
    constexpr std::array<PadRef, 3> kPads{{{.kitIndex = 19, .note = 55},
                                           {.kitIndex = 16, .note = 37},
                                           {.kitIndex = 13, .note = 63}}};
    for (const auto& ref : kPads)
        (void)checkPad(ref, 1.0f, true);
    SUCCEED("per-pad readings above");
}

}} // namespace KRATE_UNITY_ID
