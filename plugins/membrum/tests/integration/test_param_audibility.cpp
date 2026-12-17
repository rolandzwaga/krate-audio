// ==============================================================================
// Parameter audibility on a warm hit (T8.3, MB-266)
// ==============================================================================
// The audit's parameter sweep built a fresh Processor per step and scored the
// first hit. On a never-used slot the tone-shaper SVF glided down from 20 kHz,
// so Filter Cutoff, Env Amount and the filter-envelope ADSR read "ok" while dead
// in the measured context. T1.15 made the first hit independent of the slot's
// history; this file pins that (fresh == warm) and turns the sweep into a
// regression test scored on a warm hit: every slot the allocator can pick has
// already played the configuration being scored.
//
// Ported from specs/membrum-audit/probes/audit_quality_probes.cpp.txt
// (kOffsetNames, Ctx, contextFor, couplingPartner, stepsFor, keyName, runParam).
// Metrics are the report's section 4.1 "Parameter sweep" metrics.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "processor/processor.h"

#include "membrum_processor_rig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using namespace Membrum::TestRig;
using Steinberg::Vst::ParamID;

constexpr double kSR = 48000.0;
constexpr int kBS = 256;
constexpr float kVel100 = 100.0f / 127.0f;

// Per-pad offsets swept: 0 .. kPadActiveParamCountV16 - 1 (STATE-COMPAT tasks
// append offsets; a new offset needs a name here and a context only if it needs one).
constexpr int kNumPadOffsets = static_cast<int>(Membrum::kPadActiveParamCountV16);

const char* const kOffsetNames[kNumPadOffsets] = {
    "exciterType", "bodyModel", "material", "size", "decay", "strikePosition", "level", "tsFilterType",
    "tsFilterCutoff", "tsFilterResonance", "tsFilterEnvAmount", "tsDriveAmount", "tsFoldAmount", "tsPitchEnvStart",
    "tsPitchEnvEnd", "tsPitchEnvTime", "tsPitchEnvCurve", "tsFilterEnvAttack", "tsFilterEnvDecay", "tsFilterEnvSustain",
    "tsFilterEnvRelease", "modeStretch", "decaySkew", "modeInjectAmount", "nonlinearCoupling", "morphEnabled",
    "morphStart", "morphEnd", "morphDuration", "morphCurve", "chokeGroup", "outputBus", "fmRatio", "feedbackAmount",
    "noiseBurstDuration", "frictionPressure", "couplingAmount", "macroTightness", "macroBrightness", "macroBodySize",
    "macroPunch", "macroComplexity", "noiseLayerMix", "noiseLayerCutoff", "noiseLayerResonance", "noiseLayerDecay",
    "noiseLayerColor", "clickLayerMix", "clickLayerContactMs", "clickLayerBrightness", "bodyDampingB1", "bodyDampingB3",
    "airLoading", "modeScatter", "couplingStrength", "secondaryEnabled", "secondarySize", "secondaryMaterial",
    "tensionModAmt", "enabled", "tsPitchEnvKneeEnabled", "tsPitchEnvMidPitch", "tsPitchEnvMidFraction",
    "tsPitchEnvCurve2", "pan", "wireCoupling", "kettle", "bodyTrim", "noiseCloud", "headCoupling"};

// A parameter the user ruled "relabel / document" in T5.1-T5.5 instead of making
// it audible goes here with the ruling's commit hash; exempt from rule (b) only.
// Empty: no such ruling.
constexpr std::array<int, 0> kWeakExempt{};

// Rule (c) exemptions (user ruling 2026-11-26): rule (c) stays at 12 dB, and these
// two offsets are exempt from it because their adjacent-step jump is by design.
//  - 8 tsFilterCutoff: 21.08 dB measured between 0.25 steps. The filter is audible
//    on a warm hit (the point of MB-266), so a quarter of the cutoff range is a
//    large level change, not a discontinuity.
//  - 67 bodyTrim: 14.38 dB measured. A 0.25 step is 15 dB over the -30..+30 dB
//    range, by design.
constexpr std::array<int, 2> kJumpExempt{Membrum::kPadTSFilterCutoff, 67};

// Continuous offsets whose 0.25 step is already above 12 dB without a
// discontinuity (measured: 2 material 14.92 dB, 40 macroPunch 14.01 dB,
// 4 decay 12.17 dB on T4.11's Dense hat, 8.60 dB on 9 points, 5.72 dB on 17, user
// ruling 2026-11-26, third stop). They get a 9-point grid (0.125 steps) so rule (c)
// measures a discontinuity, not a coarse step.
// Offset 16 (tsPitchEnvCurve) joins them (T8.6, margin rule): on the 8-hit mean its
// first 0.25 step reads 11.75 dB (the kick falling from -35.5 to -47.2 dB as the curve
// bends), inside 0.5 dB of the 12 dB limit; 6.88 dB on 9 points.
constexpr std::array<int, 4> kFineGrid{2, 4, 16, 40};

// Offsets 13 (tsPitchEnvStart, 16.09 dB on 9 points) and 14 (tsPitchEnvEnd,
// 15.85 dB on 5 points) get a 17-point grid (user ruling 2026-11-26, second stop):
// 8.06 / 5.46 dB there, 5.62 / 2.77 dB on 33 points. The kick's body fades smoothly
// under the click/noise floor (about -56.5 dB) as its pitch rises, so the jumps are
// coarse steps, not discontinuities. Offset 61 (tsPitchEnvMidPitch) joins them on
// T4.13's C-amp strike law (user ruling 2026-11-26, fourth stop): 13.93 dB on 9
// points, 7.09 on 17, 4.17 on 33, the kick falling smoothly from -33.6 dB.
constexpr std::array<int, 3> kFinerGrid{13, 14, 61};

// Priming cap (seconds) for the hits that bring every slot to a warm state.
// Offset 50 (bodyDampingB1) at value 0 rings longest; T1.7 retires a voice
// within 20 s, so this one parameter gets 20 s. Every other parameter keeps 10 s.
// Fix plan T4.38 third ruling (QD, user 2026-11-27): the v100 priming hit now
// retires after 22 s (the same context at v127, which T4.38 leaves unchanged,
// also takes 22 s), so offset 50's cap is 30 s. Test context only; every
// audibility bar is unchanged.
constexpr int kBodyDampingB1Offset = 50;
constexpr double kPrimeCapSeconds = 10.0;
constexpr double kPrimeCapSecondsB1 = 30.0;
// The warm render primes with this many hits of the base note, so its scored hit
// is the pad's hit number kPrimeHits (T2.23 seeds each hit's noise by it).
constexpr int kPrimeHits = 4;
// Fix plan T6.11: a priming hit whose context sends no note-off is released after
// 200 ms (a Friction bow, a modeInject > 0 plateau hold until the note-off).
constexpr int kPrimeNoteOffSamples = static_cast<int>(kSR * 0.2);
// The sweep scores each step on the mean of this many warm hits (pad hit numbers
// kPrimeHits .. kPrimeHits + 7), each played after the previous one has fallen
// silent (T8.6, the user's margin rule 2026-11-26). One hit sits inside the per-hit
// spread: over hit numbers 4-11 the Dense hat's rms500 moves 5 to 21 dB from hit to
// hit, so offset 10's adjacent-step jump read 7.8 to 13.7 dB and offset 63's
// strongest metric 0.68 to 12.7 dB of band distance.
constexpr int kScoredHits = 8;

struct Ctx
{
    std::vector<std::pair<int, double>> pad;       // per-pad offsets on the base pad
    std::vector<std::pair<ParamID, double>> glob;  // global ids
    int secondNote = -1;
    int secondAt = 0;
    int noteOffAt = -1;
    float velocity = kVel100;                      // the base note's velocity (priming and scored hit)
    bool useL = false;
    bool aux = false;
    std::string desc = "none";
};

// Coupling contexts follow T4.1's receiver model (9984a548): a coupling parameter
// is heard as the answer of pads that were NOT struck (Kick -> idle Snare carries
// Snare Buzz, Tom -> idle Tom carries Tom Resonance; coupling_matrix.h). The
// audit probe hit a partner note together with the base pad because the old
// engine only rang struck voices. Ported as it was, the kick's partner was its
// own receiver (snare 38), whose direct sound masks its sympathetic answer, and
// the hat's partner (38) had no route at all: Snare Buzz 0 -> 1 read 0.04 dB,
// centroid 0.3 %, band distance 0.07 dB on the kick, weak on all three pads.
// So a coupling context strikes sources only and leaves their receivers idle:
//  - base 36 (Kick): struck alone; the idle snares answer (Snare Buzz 0 -> 1:
//    centroid +550 %, band distance 12.6 dB).
//  - base 38 (Snare, a receiver only): tom 45 drives the idle toms (the probe's
//    partner).
//  - base 42 (hat, no route): the high tom 50 drives the idle toms, the least
//    masked Tom -> Tom context of the default kit. Tom Resonance 0 -> 1 reads
//    0.93 dB / band distance 1.10 dB with tom 50 (47: 0.80 / 0.89, 45: 0.65 /
//    0.80, 41: 0.13 / 0.34), so it passes the weak rule by 0.10 dB of band
//    distance; Coupling Delay 0.5 -> 2 ms reads 1.25 dB / 1.52 dB there.
int couplingPartner(int baseNote)
{
    switch (baseNote)
    {
    case 36: return -1;
    case 38: return 45;
    default: return 50;
    }
}

std::string couplingPartnerDesc(int partner)
{
    return partner < 0 ? std::string("struck alone") : "note " + std::to_string(partner) + " hit together";
}

// key: per-pad offset (0..kNumPadOffsets-1) or global ParamID (>= 100)
Ctx contextFor(int key, int baseNote)
{
    using namespace Membrum;
    Ctx c;
    const double exNorm = 1.0 / 6.0;
    // A coupling context: the globals given, every pad's Coupling Amount at 1 (T4.1's
    // test convention: a route's gain is knob x amount[src] x amount[dst], and the
    // default 0.5 at both ends is -12 dB) except `sweptPad`, whose amount is the
    // swept parameter, and the partner of couplingPartner().
    auto couplingContext = [&c, baseNote](std::vector<std::pair<ParamID, double>> globals, int sweptPad,
                                          const std::string& what) {
        c.glob = std::move(globals);
        for (int p = 0; p < kNumPads; ++p)
            if (p != sweptPad)
                c.glob.push_back({static_cast<ParamID>(padParamId(p, kPadCouplingAmount)), 1.0});
        c.secondNote = couplingPartner(baseNote);
        c.desc = what + (sweptPad < 0 ? ", every pad's coupling amount 1, " : ", every other pad's coupling amount 1, ")
                 + couplingPartnerDesc(c.secondNote);
    };
    switch (key)
    {
    case kPadTSFilterType:
        c.pad = {{kPadTSFilterCutoff, 0.5}};
        c.desc = "cutoff 0.5 (632 Hz)";
        break;
    case kPadTSFilterCutoff:
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterEnvAmount, 0.5}};
        c.desc = "LP, env amount 0";
        break;
    case kPadTSFilterResonance:
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.5}};
        c.desc = "LP cutoff 0.5";
        break;
    case kPadTSFilterEnvAmount:
        // Cutoff 0.5, not 0.4 (T8.6, margin rule): at 0.4 the Dense hat with the
        // envelope at 0 is closed to -70 to -84 dB rms500 depending on its noise, so
        // the worst adjacent step read 2.7 to 11.0 dB across eight 8-hit means (on 9
        // points); at 0.5, 5.0 to 6.8 dB on these 5 points.
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.5}, {kPadTSFilterEnvDecay, 0.5}, {kPadTSFilterEnvSustain, 0.0}};
        c.desc = "LP cutoff 0.5, env decay 0.5";
        break;
    case kPadTSFilterEnvAttack:
        // Cutoff 0.4, not 0.3 (user ruling 2026-11-26, third stop): at 0.3 T4.11's Dense
        // hat sits at -70 to -85 dB rms500 and the T1.13 auto-release ends the hit while
        // a 268 ms attack is still opening the filter (14.44 dB step on 17 points).
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.4}, {kPadTSFilterEnvAmount, 1.0},
                 {kPadTSFilterEnvSustain, 0.0}, {kPadTSFilterEnvDecay, 0.5}};
        c.desc = "LP cutoff 0.4, env amount +1";
        break;
    case kPadTSFilterEnvDecay:
        // Cutoff 0.5, not 0.3 (T8.6, margin rule): at 0.3 the closed Dense hat's worst
        // adjacent step read 4.9 to 8.3 dB across eight 8-hit means; at 0.5, 6.0 to 7.5 dB.
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.5}, {kPadTSFilterEnvAmount, 1.0}, {kPadTSFilterEnvSustain, 0.0}};
        c.desc = "LP cutoff 0.5, env amount +1";
        break;
    case kPadTSFilterEnvSustain:
        c.pad = {{kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.3}, {kPadTSFilterEnvAmount, 1.0}, {kPadTSFilterEnvDecay, 0.4}};
        c.noteOffAt = static_cast<int>(kSR * 0.5);
        c.desc = "LP cutoff 0.3, env amount +1, env decay 0.4, note-off 500 ms";
        break;
    case kPadTSFilterEnvRelease:
        // Friction exciter (T4.37): since FR-114 (T2.9) a MIDI note-off reaches the
        // filter envelope only on a sustaining exciter (Friction, Feedback).
        c.pad = {{kPadExciterType, 3.0 * exNorm}, {kPadTSFilterType, 0.0}, {kPadTSFilterCutoff, 0.3},
                 {kPadTSFilterEnvAmount, 1.0}, {kPadTSFilterEnvDecay, 0.4}, {kPadTSFilterEnvSustain, 0.6}};
        c.noteOffAt = static_cast<int>(kSR * 0.1);
        c.desc = "Friction exciter, LP cutoff 0.3, env amount +1, sustain 0.6, note-off 100 ms";
        break;
    case kPadTSPitchEnvStart:
        c.pad = {{kPadTSPitchEnvTime, 0.3}, {kPadTSPitchEnvEnd, 0.3}};
        c.desc = "pitch env time 150 ms, end 0.3";
        break;
    case kPadTSPitchEnvEnd:
        c.pad = {{kPadTSPitchEnvTime, 0.3}, {kPadTSPitchEnvStart, 0.7}};
        c.desc = "pitch env time 150 ms, start 0.7";
        break;
    case kPadTSPitchEnvTime:
        c.pad = {{kPadTSPitchEnvStart, 0.7}, {kPadTSPitchEnvEnd, 0.3}};
        c.desc = "pitch env start 0.7 end 0.3";
        break;
    case kPadTSPitchEnvCurve:
        c.pad = {{kPadTSPitchEnvTime, 0.3}, {kPadTSPitchEnvStart, 0.7}, {kPadTSPitchEnvEnd, 0.2}};
        c.desc = "pitch env 150 ms, start 0.7 end 0.2";
        break;
    case kPadMorphEnabled:
        c.pad = {{kPadMorphStart, 1.0}, {kPadMorphEnd, 0.0}, {kPadMorphDuration, 0.3}};
        c.desc = "morph 1->0 over 607 ms";
        break;
    case kPadMorphStart:
        c.pad = {{kPadMorphEnabled, 1.0}, {kPadMorphEnd, 0.5}, {kPadMorphDuration, 0.3}};
        c.desc = "morph on, end 0.5, 607 ms";
        break;
    case kPadMorphEnd:
        c.pad = {{kPadMorphEnabled, 1.0}, {kPadMorphStart, 0.5}, {kPadMorphDuration, 0.3}};
        c.desc = "morph on, start 0.5, 607 ms";
        break;
    case kPadMorphDuration:
    case kPadMorphCurve:
        c.pad = {{kPadMorphEnabled, 1.0}, {kPadMorphStart, 1.0}, {kPadMorphEnd, 0.0}};
        if (key == kPadMorphCurve)
            c.pad.push_back({kPadMorphDuration, 0.3});
        c.desc = "morph on, 1->0";
        break;
    case kPadChokeGroup:
        c.secondNote = 46;
        c.secondAt = static_cast<int>(kSR * 0.15);
        // Pad 10 (note 46) group re-sent as a parameter, as in the probe.
        c.glob = {{static_cast<ParamID>(Membrum::padParamId(10, kPadChokeGroup)), 1.0 / 8.0}};
        c.desc = "note 46 (choke group 1, re-sent as param) hit at 150 ms";
        break;
    case kPadOutputBus:
        c.aux = true;
        c.desc = "aux buses 1-15 active; features on main, routing checked per step";
        break;
    case kPadFMRatio:
        c.pad = {{kPadExciterType, 4.0 * exNorm}};
        c.desc = "FMImpulse exciter";
        break;
    case kPadFeedbackAmount:
        c.pad = {{kPadExciterType, 5.0 * exNorm}};
        c.desc = "Feedback exciter";
        break;
    case kPadNoiseBurstDuration:
        c.pad = {{kPadExciterType, 2.0 * exNorm}};
        c.desc = "NoiseBurst exciter";
        break;
    case kPadFrictionPressure:
        c.pad = {{kPadExciterType, 3.0 * exNorm}};
        c.noteOffAt = static_cast<int>(kSR * 0.5);
        c.desc = "Friction exciter, note-off 500 ms";
        break;
    case kPadCouplingAmount:
        couplingContext({{Membrum::kGlobalCouplingId, 1.0}, {Membrum::kSnareBuzzId, 1.0}, {Membrum::kTomResonanceId, 1.0}},
                        baseNote - 36, "global coupling 1, snare buzz 1, tom res 1");
        break;
    case kPadNoiseLayerCutoff:
    case kPadNoiseLayerResonance:
    case kPadNoiseLayerDecay:
    case kPadNoiseLayerColor:
    case kPadWireCoupling:
        c.pad = {{kPadNoiseLayerMix, 0.8}};
        c.desc = "noise mix 0.8";
        break;
    case kPadClickLayerContactMs:
    case kPadClickLayerBrightness:
        c.pad = {{kPadClickLayerMix, 0.8}};
        c.desc = "click mix 0.8";
        break;
    case kPadCouplingStrength:
        c.pad = {{kPadSecondaryEnabled, 1.0}};
        c.desc = "secondary shell on";
        break;
    case kPadSecondaryEnabled:
        c.pad = {{kPadCouplingStrength, 0.5}};
        c.desc = "coupling strength 0.5";
        break;
    case kPadSecondarySize:
        c.pad = {{kPadSecondaryEnabled, 1.0}, {kPadCouplingStrength, 0.5}};
        c.desc = "secondary on, strength 0.5";
        break;
    case kPadSecondaryMaterial:
        // Noise Cloud Sparse (user ruling 2026-11-26, third stop): T4.11's Dense hat masks
        // the secondary shell (0.15 dB level change; Sparse 6.08 dB). Other bodies ignore it.
        c.pad = {{kPadSecondaryEnabled, 1.0}, {kPadCouplingStrength, 0.5}, {kPadNoiseCloud, 0.0}};
        c.desc = "secondary on, strength 0.5, noise cloud Sparse";
        break;
    case kPadNonlinearCoupling:
        // Velocity 127 and Decay 0.8 (user ruling 2026-11-26, fourth stop): the drive is
        // 1 + 6 x velocity x amount x envelope, and on T4.13's C-amp strike law a velocity-100
        // hit reads weak on all three pads (kick band distance 0.97 dB). T4.15's own test
        // uses Decay 0.8.
        c.pad = {{kPadDecay, 0.8}};
        c.velocity = 1.0f;
        c.desc = "velocity 127, decay 0.8";
        break;
    case kPadTensionModAmt:
    case kPadHeadCoupling:  // fix plan T4.20: the Membrane's head pairs
        c.pad = {{kPadBodyModel, 0.0}};
        c.desc = "Membrane body forced";
        break;
    case kPadTSPitchEnvKneeEnabled:
        c.pad = {{kPadTSPitchEnvTime, 0.4}, {kPadTSPitchEnvStart, 0.7}, {kPadTSPitchEnvEnd, 0.2}, {kPadTSPitchEnvMidPitch, 0.9}};
        c.desc = "pitch env 200 ms 0.7->0.2, mid pitch 0.9";
        break;
    case kPadTSPitchEnvMidPitch:
        c.pad = {{kPadTSPitchEnvKneeEnabled, 1.0}, {kPadTSPitchEnvTime, 0.4}, {kPadTSPitchEnvStart, 0.7}, {kPadTSPitchEnvEnd, 0.2}};
        c.desc = "knee on, pitch env 200 ms 0.7->0.2";
        break;
    case kPadTSPitchEnvMidFraction:
    case kPadTSPitchEnvCurve2:
        c.pad = {{kPadTSPitchEnvKneeEnabled, 1.0}, {kPadTSPitchEnvTime, 0.4}, {kPadTSPitchEnvStart, 0.7},
                 {kPadTSPitchEnvEnd, 0.2}, {kPadTSPitchEnvMidPitch, 0.9}};
        c.desc = "knee on, pitch env 200 ms 0.7->0.9->0.2";
        break;
    case kPadPan:
        c.useL = true;
        c.desc = "features on L channel";
        break;
    case static_cast<int>(Membrum::kGlobalCouplingId):
        couplingContext({{Membrum::kSnareBuzzId, 1.0}, {Membrum::kTomResonanceId, 1.0}}, -1, "snare buzz 1, tom res 1");
        break;
    case static_cast<int>(Membrum::kSnareBuzzId):
        couplingContext({{Membrum::kGlobalCouplingId, 1.0}, {Membrum::kTomResonanceId, 0.5}}, -1,
                        "global coupling 1, tom res 0.5");
        break;
    case static_cast<int>(Membrum::kTomResonanceId):
        couplingContext({{Membrum::kGlobalCouplingId, 1.0}, {Membrum::kSnareBuzzId, 0.5}}, -1,
                        "global coupling 1, snare buzz 0.5");
        // The struck base pad at velocity 40 (T8.6, margin rule): it masks the idle toms'
        // answer. At velocity 100 the hat context reads band distance 1.08 dB and centroid
        // 4.2 % (0.08 dB above the 1 dB bar); at 40, centroid 5.73-5.89 % over eight
        // 8-hit means (20 and 10 read 5.1 and 3.6 %).
        c.velocity = 40.0f / 127.0f;
        c.desc += ", base note at velocity 40";
        break;
    case static_cast<int>(Membrum::kCouplingDelayId):
        couplingContext({{Membrum::kGlobalCouplingId, 1.0}, {Membrum::kSnareBuzzId, 1.0}, {Membrum::kTomResonanceId, 1.0}},
                        -1, "global coupling 1, buzz 1, tom res 1");
        break;
    default:
        break;
    }
    return c;
}

std::vector<double> stepsFor(int key, bool& discrete)
{
    using namespace Membrum;
    discrete = true;
    std::vector<double> s;
    auto lin = [&](int n) {
        for (int i = 0; i < n; ++i)
            s.push_back(static_cast<double>(i) / (n - 1));
    };
    switch (key)
    {
    case kPadExciterType: lin(7); break;
    case kPadBodyModel: lin(6); break;
    case kPadTSFilterType: lin(3); break;
    case kPadMorphEnabled:
    case kPadMorphCurve:
    case kPadSecondaryEnabled:
    case kPadEnabled:
    case kPadTSPitchEnvKneeEnabled:
    case kPadNoiseCloud: lin(2); break;
    case kPadChokeGroup: lin(9); break;
    case kPadOutputBus: lin(16); break;
    default:
        discrete = false;
        if (std::find(kFinerGrid.begin(), kFinerGrid.end(), key) != kFinerGrid.end())
            lin(17);
        else if (std::find(kFineGrid.begin(), kFineGrid.end(), key) != kFineGrid.end())
            lin(9);
        else
            s = {0.0, 0.25, 0.5, 0.75, 1.0};
        break;
    }
    return s;
}

std::string keyName(int key)
{
    if (key < 100)
        return "offset=" + std::to_string(key) + ":" + kOffsetNames[key];
    switch (key)
    {
    case Membrum::kGlobalCouplingId: return "global=270:globalCoupling";
    case Membrum::kSnareBuzzId: return "global=271:snareBuzz";
    case Membrum::kTomResonanceId: return "global=272:tomResonance";
    case Membrum::kCouplingDelayId: return "global=273:couplingDelay";
    case Membrum::kMasterGainId: return "global=320:masterGain";
    default: return "global=" + std::to_string(key);
    }
}

ParamID paramIdFor(int key, int baseNote)
{
    const int pad = baseNote - 36;
    return key < 100 ? static_cast<ParamID>(Membrum::padParamId(pad, key)) : static_cast<ParamID>(key);
}

// The context and the swept value as parameter changes at sample 0.
std::vector<RigEvent> contextEvents(int key, int baseNote, const Ctx& c, double value)
{
    const int pad = baseNote - 36;
    std::vector<RigEvent> evs;
    for (const auto& pv : c.pad)
        evs.push_back(paramAt(0, static_cast<ParamID>(Membrum::padParamId(pad, pv.first)), pv.second));
    for (const auto& gv : c.glob)
        evs.push_back(paramAt(0, gv.first, gv.second));
    evs.push_back(paramAt(0, paramIdFor(key, baseNote), value));
    return evs;
}

// The scored hit's notes, relative to `origin`.
void appendHit(std::vector<RigEvent>& evs, int baseNote, const Ctx& c, int origin)
{
    evs.push_back(onAt(origin, baseNote, c.velocity));
    if (c.secondNote >= 0)
        evs.push_back(onAt(origin + c.secondAt, c.secondNote, kVel100));
    if (c.noteOffAt >= 0)
        evs.push_back(offAt(origin + c.noteOffAt, baseNote));
}

// The audit's renderParam: a fresh processor, context + value + note-on in block 0.
// Its hit takes the warm scored hit's number, so both draw the same noise (T2.23).
RigRender renderFresh(int key, int baseNote, const Ctx& c, double value, int samples)
{
    ProcessorRig rig(kSR, kBS, Membrum::kMaxOutputBuses, c.aux);
    rig.proc->voicePoolForTest().setPadHitCountForTest(baseNote - 36, static_cast<std::uint32_t>(kPrimeHits));
    auto evs = contextEvents(key, baseNote, c, value);
    appendHit(evs, baseNote, c, 0);
    return render(rig, evs, samples, true);
}

int primeCapSamples(int key)
{
    return static_cast<int>(kSR * (key == kBodyDampingB1Offset ? kPrimeCapSecondsB1 : kPrimeCapSeconds));
}

// The warm hit: 4 voices (kMaxPolyphonyId = 0.0), then the base note is played
// four times, each hit rendered until the pool is silent (cap 10 s), so every
// slot the allocator can pick has lived through a whole hit of this
// configuration; then the scored hit. The hits are sequential on purpose: four
// note-ons in four consecutive blocks fast-release each other after 5 ms, which
// is shorter than the SVF's 20-55 ms glide, so those slots would stay as cold
// as a fresh one.
void primeWarm(ProcessorRig& rig, int key, int baseNote, const Ctx& c, double value)
{
    const int cap = primeCapSamples(key);
    for (int h = 0; h < kPrimeHits; ++h)
    {
        std::vector<RigEvent> prime;
        if (h == 0)
        {
            prime = contextEvents(key, baseNote, c, value);
            prime.push_back(paramAt(0, Membrum::kMaxPolyphonyId, 0.0));
        }
        // A sustaining exciter has no end of its own: release it as the probe's context does.
        // Fix plan T6.11: a Friction bow and a modeInject > 0 plateau hold until the
        // note-off, so a priming hit whose context sends none is released after
        // kPrimeNoteOffSamples (200 ms), or it would never fall silent.
        const int primeOff = c.noteOffAt >= 0 ? c.noteOffAt : kPrimeNoteOffSamples;
        appendHit(prime, baseNote, Ctx{.pad = {}, .glob = {}, .noteOffAt = primeOff, .velocity = c.velocity}, 0);
        const auto primed = render(rig, prime, cap, true);
        REQUIRE(primed.nonFinite == 0);
        INFO("priming hit " << h << " of " << keyName(key) << " = " << value << " on note " << baseNote
                            << " is still sounding after the priming cap");
        REQUIRE_FALSE(rig.proc->voicePoolForTest().isAnyVoiceActive());
    }
}

RigRender renderWarm(int key, int baseNote, const Ctx& c, double value, int samples)
{
    ProcessorRig rig(kSR, kBS, Membrum::kMaxOutputBuses, c.aux);
    primeWarm(rig, key, baseNote, c, value);
    std::vector<RigEvent> hit;
    appendHit(hit, baseNote, c, 0);
    return render(rig, hit, samples, true);
}

// The mean of several hits' features: rms500 as a power mean, the relative band
// levels, centroid and decay as plain means over the hits that sound, the loudest peak.
HitFeatures meanFeatures(const std::vector<HitFeatures>& hits)
{
    HitFeatures m;
    m.bands.fill(0.0);
    double power = 0.0, centroid = 0.0, decay = 0.0;
    int sounding = 0, withCentroid = 0, withDecay = 0;
    for (const auto& h : hits)
    {
        m.nonFinite += h.nonFinite;
        m.peakDb = std::max(m.peakDb, h.peakDb);
        power += std::pow(10.0, h.rms500Db / 10.0);
        if (h.silent())
            continue;
        ++sounding;
        for (std::size_t b = 0; b < m.bands.size(); ++b)
            m.bands[b] += h.bands[b];
        if (h.centroidHz > 0.0)
        {
            centroid += h.centroidHz;
            ++withCentroid;
        }
        if (h.decayS > 0.0)
        {
            decay += h.decayS;
            ++withDecay;
        }
    }
    m.rms500Db = 10.0 * std::log10(std::max(power / static_cast<double>(std::max<std::size_t>(1, hits.size())), 1e-32));
    for (auto& b : m.bands)
        b = sounding > 0 ? b / sounding : -80.0;
    m.centroidHz = withCentroid > 0 ? centroid / withCentroid : 0.0;
    m.decayS = withDecay > 0 ? decay / withDecay : 0.0;
    return m;
}

// One sweep step on a warm pool: kScoredHits scored hits, each rendered for `samples`
// and then drained until the pool is silent, so every hit starts like the first.
struct WarmScore
{
    HitFeatures features;                    // meanFeatures of the scored hits
    bool sameAsRef = true;                   // rule (a): every scored sample equals the reference step's
    bool routedOnly = true;                  // kPadOutputBus: aux energy on exactly bus `routeTo`
};

// Rule (a) compares the scored samples of one process with the reference step's, sample by
// sample (no digest: a hash over float bits is what tools/lint-float-bit-goldens.js bans).
// `keep` collects the reference step's samples; `ref` is compared against.
void keepOrCompare(const RigRender& r, std::vector<float>* keep, const std::vector<float>* ref, std::size_t& pos,
                   bool& same)
{
    for (const auto* ch : {&r.L, &r.R})
        for (float x : *ch)
        {
            if (keep != nullptr)
                keep->push_back(x);
            if (ref != nullptr)
            {
                if (pos >= ref->size() || (*ref)[pos] != x)
                    same = false;
                ++pos;
            }
        }
}

WarmScore scoreWarm(int key, int baseNote, const Ctx& c, double value, int samples, int routeTo,
                    std::vector<float>* keep, const std::vector<float>* ref)
{
    ProcessorRig rig(kSR, kBS, Membrum::kMaxOutputBuses, c.aux);
    primeWarm(rig, key, baseNote, c, value);
    WarmScore s;
    std::size_t pos = 0;
    std::vector<HitFeatures> hits;
    for (int h = 0; h < kScoredHits; ++h)
    {
        std::vector<RigEvent> hit;
        appendHit(hit, baseNote, c, 0);
        const auto r = render(rig, hit, samples, true);
        hits.push_back(analyseHit(r.L, r.R, kSR, c.useL, r.nonFinite));
        keepOrCompare(r, keep, ref, pos, s.sameAsRef);
        for (int b = 1; b < Membrum::kMaxOutputBuses; ++b)
            if ((r.auxEnergy[static_cast<std::size_t>(b)] > 1e-12) != (b == routeTo))
                s.routedOnly = false;
        // Fix plan T6.11: a held Friction bow or modeInject > 0 plateau ends at
        // its note-off; a context that sends none releases the note once the
        // scored window is rendered.
        std::vector<RigEvent> release;
        if (c.noteOffAt < 0)
            release.push_back(offAt(0, baseNote));
        (void)render(rig, release, primeCapSamples(key), true);
        INFO("scored hit " << h << " of " << keyName(key) << " = " << value << " on note " << baseNote
                           << " is still sounding after the priming cap");
        REQUIRE_FALSE(rig.proc->voicePoolForTest().isAnyVoiceActive());
    }
    if (ref != nullptr && pos != ref->size())
        s.sameAsRef = false;
    s.features = meanFeatures(hits);
    return s;
}

struct PadRes
{
    double level = 0.0, centroidPct = 0.0, decayPct = 0.0, bandDist = 0.0, jump = 0.0;
    bool ident = true;
    // Rule (b): weak on every metric.
    [[nodiscard]] bool weak() const { return level < 1.0 && centroidPct < 5.0 && decayPct < 5.0 && bandDist < 1.0; }
    // Rule (d): the decay metric moves by one 10 ms frame on short pads, so it is left out.
    [[nodiscard]] bool weakNoDecay() const { return level < 1.0 && centroidPct < 5.0 && bandDist < 1.0; }
};

bool isExempt(int key)
{
    return std::find(kWeakExempt.begin(), kWeakExempt.end(), key) != kWeakExempt.end();
}

bool isFilterOffset(int key)
{
    using namespace Membrum;
    return key == kPadTSFilterType || key == kPadTSFilterCutoff || key == kPadTSFilterResonance
           || key == kPadTSFilterEnvAmount || key == kPadTSFilterEnvAttack || key == kPadTSFilterEnvDecay
           || key == kPadTSFilterEnvSustain;
}

void runParam(int key)
{
    bool discrete = false;
    const auto steps = stepsFor(key, discrete);
    const int n3 = static_cast<int>(kSR * 3.0);
    const std::array<int, 3> bases{36, 38, 42};
    int totalNonFinite = 0;
    int routingOk = 0, routingTotal = 0;
    std::vector<PadRes> res;
    std::string report;

    for (int base : bases)
    {
        const Ctx c = contextFor(key, base);
        std::vector<float> refSamples;
        PadRes pr;
        std::vector<HitFeatures> fs;
        for (std::size_t si = 0; si < steps.size(); ++si)
        {
            const double v = steps[si];
            const int busIdx = key == Membrum::kPadOutputBus ? static_cast<int>(std::lround(v * 15.0)) : 0;
            const WarmScore s = si == 0 ? scoreWarm(key, base, c, v, n3, busIdx, &refSamples, nullptr)
                                        : scoreWarm(key, base, c, v, n3, busIdx, nullptr, &refSamples);
            totalNonFinite += s.features.nonFinite;
            fs.push_back(s.features);
            if (si > 0 && !s.sameAsRef)
                pr.ident = false;
            if (key == Membrum::kPadOutputBus)
            {
                ++routingTotal;
                if (s.routedOnly)
                    ++routingOk;
            }
        }
        double lmin = 1e9, lmax = -1e9, cmin = 1e12, cmax = 0.0, dmin = 1e9, dmax = 0.0;
        for (std::size_t i = 0; i < fs.size(); ++i)
        {
            const double l = std::max(fs[i].rms500Db, -100.0);
            lmin = std::min(lmin, l);
            lmax = std::max(lmax, l);
            if (!fs[i].silent())
            {
                if (fs[i].centroidHz > 0.0)
                {
                    cmin = std::min(cmin, fs[i].centroidHz);
                    cmax = std::max(cmax, fs[i].centroidHz);
                }
                if (fs[i].decayS > 0.0)
                {
                    dmin = std::min(dmin, fs[i].decayS);
                    dmax = std::max(dmax, fs[i].decayS);
                }
                for (std::size_t j = i + 1; j < fs.size(); ++j)
                    if (!fs[j].silent())
                        pr.bandDist = std::max(pr.bandDist, bandDistanceDb(fs[i], fs[j]));
            }
            if (!discrete && i > 0 && fs[i].rms500Db > -100.0 && fs[i - 1].rms500Db > -100.0)
                pr.jump = std::max(pr.jump, std::abs(fs[i].rms500Db - fs[i - 1].rms500Db));
        }
        pr.level = lmax - lmin;
        pr.centroidPct = cmax > 0.0 && cmin < 1e11 ? (cmax / cmin - 1.0) * 100.0 : 0.0;
        pr.decayPct = dmax > 0.0 && dmin < 1e8 ? (dmax / dmin - 1.0) * 100.0 : 0.0;
        res.push_back(pr);
        report += "  base " + std::to_string(base) + " [" + c.desc + "]: level " + std::to_string(pr.level)
                  + " dB, centroid " + std::to_string(pr.centroidPct) + " %, decay " + std::to_string(pr.decayPct)
                  + " %, bandDist " + std::to_string(pr.bandDist) + " dB, jump " + std::to_string(pr.jump)
                  + (pr.ident ? ", BIT-IDENTICAL" : "") + "\n";
    }
    INFO(keyName(key) << "\n" << report);
    CHECK(totalNonFinite == 0);

    if (key == Membrum::kPadOutputBus)
    {
        // Main is unchanged by design: the aux energy must land on exactly the selected bus.
        INFO("aux routing " << routingOk << "/" << routingTotal);
        CHECK(routingOk == routingTotal);
        return;
    }

    const bool allIdentical = res[0].ident && res[1].ident && res[2].ident;
    const bool allWeak = res[0].weak() && res[1].weak() && res[2].weak();
    double worstJump = 0.0;
    for (const auto& r : res)
        worstJump = std::max(worstJump, r.jump);

    // (a) bit-identical on all three base pads
    CHECK_FALSE(allIdentical);
    // (b) weak on all three base pads (a ruled "relabel / document" parameter is exempt)
    if (!isExempt(key))
        CHECK_FALSE(allWeak);
    // (c) no adjacent-step jump in a continuous parameter
    if (!discrete && std::find(kJumpExempt.begin(), kJumpExempt.end(), key) == kJumpExempt.end())
        CHECK(worstJump <= 12.0);
    // (d) MB-266: a tone-shaper filter parameter is audible on EACH base pad, so one pad
    // cannot carry a dead filter. The release segment (offset 20) gets (a)-(c) only:
    // since FR-114 (T2.9, 188f3e6a) a MIDI note-off reaches the filter envelope only on
    // a sustaining exciter (T4.37, user ruling 2026-11-26, third stop), so its context
    // plays the Friction exciter.
    if (isFilterOffset(key))
        for (std::size_t i = 0; i < res.size(); ++i)
        {
            INFO("rule (d): base pad " << bases[i]);
            CHECK_FALSE(res[i].weakNoDecay());
        }
}

} // namespace

// ------------------------------------------------------------------------------
// A fresh slot's first hit matches a warm slot (MB-042, MB-265)
// ------------------------------------------------------------------------------
TEST_CASE("Tone-shaper filter: a fresh slot's first hit matches a warm slot within 1 dB",
          "[membrum][processor][tone_shaper]")
{
    constexpr int kHat = 42;
    const int n3 = static_cast<int>(kSR * 3.0);
    struct Step
    {
        int key;
        double value;
    };
    const std::array<Step, 6> steps{{
        {Membrum::kPadTSFilterEnvAmount, 0.0},
        {Membrum::kPadTSFilterEnvAmount, 0.5},
        {Membrum::kPadTSFilterEnvAmount, 1.0},
        {Membrum::kPadTSFilterCutoff, 0.0},
        {Membrum::kPadTSFilterCutoff, 0.25},
        {Membrum::kPadTSFilterCutoff, 0.5},
    }};
    double worst = 0.0;
    for (const auto& s : steps)
    {
        Ctx c = contextFor(s.key, kHat);
        // The sweep's Env Amount context opened to cutoff 0.5 (T8.6); this case keeps the
        // closed filter (0.4), where a cold slot's glide from 20 kHz shows most.
        if (s.key == Membrum::kPadTSFilterEnvAmount)
            for (auto& pv : c.pad)
                if (pv.first == Membrum::kPadTSFilterCutoff)
                    pv.second = 0.4;
        c.pad.push_back({Membrum::kPadNoiseLayerMix, 0.0});
        c.pad.push_back({Membrum::kPadClickLayerMix, 0.0});
        const auto fresh = renderFresh(s.key, kHat, c, s.value, n3);
        const auto warm = renderWarm(s.key, kHat, c, s.value, n3);
        const auto ff = analyseHit(fresh.L, fresh.R, kSR, false, fresh.nonFinite);
        const auto wf = analyseHit(warm.L, warm.R, kSR, false, warm.nonFinite);
        const double d = std::abs(ff.rms500Db - wf.rms500Db);
        worst = std::max(worst, d);
        INFO(keyName(s.key) << " = " << s.value << ": fresh " << ff.rms500Db << " dB, warm " << wf.rms500Db << " dB");
        CHECK(d <= 1.0);
    }
    INFO("largest fresh/warm difference " << worst << " dB");
    CHECK(worst <= 1.0);
}

// ------------------------------------------------------------------------------
// The parameter sweep, scored on a warm hit
// ------------------------------------------------------------------------------
#define MB_PARAM_CASE(N)                                                                                        \
    TEST_CASE("Parameter audibility on a warm hit: " #N, "[membrum][processor][param_audibility][long]")        \
    {                                                                                                           \
        runParam(N);                                                                                            \
    }
MB_PARAM_CASE(0) MB_PARAM_CASE(1) MB_PARAM_CASE(2) MB_PARAM_CASE(3) MB_PARAM_CASE(4) MB_PARAM_CASE(5)
MB_PARAM_CASE(6) MB_PARAM_CASE(7) MB_PARAM_CASE(8) MB_PARAM_CASE(9) MB_PARAM_CASE(10) MB_PARAM_CASE(11)
MB_PARAM_CASE(12) MB_PARAM_CASE(13) MB_PARAM_CASE(14) MB_PARAM_CASE(15) MB_PARAM_CASE(16) MB_PARAM_CASE(17)
MB_PARAM_CASE(18) MB_PARAM_CASE(19) MB_PARAM_CASE(20) MB_PARAM_CASE(21) MB_PARAM_CASE(22) MB_PARAM_CASE(23)
MB_PARAM_CASE(24) MB_PARAM_CASE(25) MB_PARAM_CASE(26) MB_PARAM_CASE(27) MB_PARAM_CASE(28) MB_PARAM_CASE(29)
MB_PARAM_CASE(30) MB_PARAM_CASE(31) MB_PARAM_CASE(32) MB_PARAM_CASE(33) MB_PARAM_CASE(34) MB_PARAM_CASE(35)
MB_PARAM_CASE(36) MB_PARAM_CASE(37) MB_PARAM_CASE(38) MB_PARAM_CASE(39) MB_PARAM_CASE(40) MB_PARAM_CASE(41)
MB_PARAM_CASE(42) MB_PARAM_CASE(43) MB_PARAM_CASE(44) MB_PARAM_CASE(45) MB_PARAM_CASE(46) MB_PARAM_CASE(47)
MB_PARAM_CASE(48) MB_PARAM_CASE(49) MB_PARAM_CASE(50) MB_PARAM_CASE(51) MB_PARAM_CASE(52) MB_PARAM_CASE(53)
MB_PARAM_CASE(54) MB_PARAM_CASE(55) MB_PARAM_CASE(56) MB_PARAM_CASE(57) MB_PARAM_CASE(58) MB_PARAM_CASE(59)
MB_PARAM_CASE(60) MB_PARAM_CASE(61) MB_PARAM_CASE(62) MB_PARAM_CASE(63) MB_PARAM_CASE(64) MB_PARAM_CASE(65)
MB_PARAM_CASE(66) MB_PARAM_CASE(67) MB_PARAM_CASE(68) MB_PARAM_CASE(69)
MB_PARAM_CASE(270) MB_PARAM_CASE(271) MB_PARAM_CASE(272) MB_PARAM_CASE(273) MB_PARAM_CASE(320)

}} // namespace KRATE_UNITY_ID
#undef MB_PARAM_CASE
