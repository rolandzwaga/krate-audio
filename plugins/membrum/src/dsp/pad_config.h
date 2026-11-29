#pragma once

// ==============================================================================
// PadConfig -- Per-pad configuration for Membrum Phase 4
// Contract: specs/139-membrum-phase4-pads/contracts/pad-config.h
// ==============================================================================

#include "exciter_type.h"
#include "body_model_type.h"
#include "voice_common_params.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Membrum {

/// Number of pads in the kit (GM drum map MIDI 36-67).
constexpr int kNumPads = 32;

/// Base parameter ID for per-pad parameters.
constexpr int kPadBaseId = 1000;

/// Stride between consecutive pads' parameter ID ranges.
/// Offsets 0-64 are active (through M-9 per-pad pan); 65-127 reserved for
/// future phases. M-9 widened this 64 -> 128 because Phase 10 filled the
/// original 64-wide stride exactly, leaving no room for the pan offset.
constexpr int kPadParamStride = 128;

/// Maximum number of output buses (1 main + 15 aux).
constexpr int kMaxOutputBuses = 16;

/// First MIDI note in the GM drum map range.
constexpr std::uint8_t kFirstDrumNote = 36;

/// Last MIDI note in the GM drum map range (inclusive).
constexpr std::uint8_t kLastDrumNote = 67;

/// Per-pad parameter offsets within each pad's stride.
// Unscoped on purpose: the offsets (0-66) are added to each pad's base ParamID.
enum PadParamOffset : std::uint8_t  // NOLINT(cppcoreguidelines-use-enum-class)
{
    kPadExciterType          = 0,
    kPadBodyModel            = 1,
    kPadMaterial             = 2,
    kPadSize                 = 3,
    kPadDecay                = 4,
    kPadStrikePosition       = 5,
    kPadLevel                = 6,
    kPadTSFilterType         = 7,
    kPadTSFilterCutoff       = 8,
    kPadTSFilterResonance    = 9,
    kPadTSFilterEnvAmount    = 10,
    kPadTSDriveAmount        = 11,
    kPadTSFoldAmount         = 12,
    kPadTSPitchEnvStart      = 13,
    kPadTSPitchEnvEnd        = 14,
    kPadTSPitchEnvTime       = 15,
    kPadTSPitchEnvCurve      = 16,
    kPadTSFilterEnvAttack    = 17,
    kPadTSFilterEnvDecay     = 18,
    kPadTSFilterEnvSustain   = 19,
    kPadTSFilterEnvRelease   = 20,
    kPadModeStretch          = 21,
    kPadDecaySkew            = 22,
    kPadModeInjectAmount     = 23,
    kPadNonlinearCoupling    = 24,
    kPadMorphEnabled         = 25,
    kPadMorphStart           = 26,
    kPadMorphEnd             = 27,
    kPadMorphDuration        = 28,
    kPadMorphCurve           = 29,
    kPadChokeGroup           = 30,
    kPadOutputBus            = 31,

    // Exciter secondary params (per-pad, Phase 4)
    kPadFMRatio              = 32,
    kPadFeedbackAmount       = 33,
    kPadNoiseBurstDuration   = 34,
    kPadFrictionPressure     = 35,

    kPadActiveParamCount     = 36,  // offsets 0-35 are active (Phase 4)

    // Phase 5: per-pad coupling participation
    kPadCouplingAmount       = 36,
    kPadActiveParamCountV5   = 37,  // offsets 0-36 are active in Phase 5

    // Phase 6: five per-pad macro controls (Tightness, Brightness, Body Size,
    // Punch, Complexity). Each macro is a normalised [0, 1] offset on the
    // pad's stored base fields, applied where the engine reads the pad
    // (dsp/macro_offsets.h, fix plan T1.22). See spec 141 FR-070 / FR-072.
    kPadMacroTightness       = 37,
    kPadMacroBrightness      = 38,
    kPadMacroBodySize        = 39,
    kPadMacroPunch           = 40,
    kPadMacroComplexity      = 41,
    kPadActiveParamCountV6   = 42,  // offsets 0-41 are active in Phase 6

    // Phase 7: parallel always-on noise layer (every voice renders a filtered
    // noise path alongside the modal body -- see noise_layer.h) plus always-on
    // attack "click" transient (2-5 ms raised-cosine filtered-noise burst --
    // see click_layer.h). Both are research-backed realism ingredients (Cook
    // SNT, Serra/Smith SMS, Chromaphone/Microtonic).
    kPadNoiseLayerMix        = 42,
    kPadNoiseLayerCutoff     = 43,
    kPadNoiseLayerResonance  = 44,
    kPadNoiseLayerDecay      = 45,
    kPadNoiseLayerColor      = 46,
    kPadClickLayerMix        = 47,
    kPadClickLayerContactMs  = 48,
    kPadClickLayerBrightness = 49,
    kPadActiveParamCountV7   = 50,  // offsets 0-49 are active in Phase 7

    // Phase 8A: per-mode damping law exposed as first-class params.
    // b1 controls flat damping (s^-1 floor for low-f modes), b3 controls
    // frequency-squared damping (perceived "material": metal vs wood vs
    // plastic -- see Aramaki/KM 2011). The b1 + b3 f^2 form is Rayleigh-type
    // damping, the standard modal-synthesis convention (Chaigne & Askenfelt,
    // JASA 95(2), 1994, piano strings); for solid shells and plates internal
    // friction gives a loss rate linear in f (Fletcher & Rossing, Eq. 2.42),
    // which this law does not model.
    // Defaults preserve current behaviour: b1 is derived from the existing
    // decay knob via 1/decayTime, b3 from brightness via (1-brightness)*kMaxB3.
    kPadBodyDampingB1        = 50,
    kPadBodyDampingB3        = 51,
    kPadActiveParamCountV8A  = 52,  // offsets 0-51 are active after Phase 8A

    // Phase 8C: air-loading + per-mode scatter. airLoading morphs the
    // Membrane mode ratios from pure Bessel (0) toward the kettledrum ratios
    // with air and kettle (1): the (m,1) family on Rossing's
    // 1 : 1.5 : 2 : 2.44 : 2.9 series, the n >= 2 modes on Fletcher & Rossing
    // Tables 18.1 / 18.2, the fundamental anchored, so brighter, not deeper
    // (kAirLoadingTargetScale, membrane_modes.h). modeScatter drives the
    // bank's artistic inharmonicity dither of up to +/-10 % per mode,
    // which leaves mode 0 fixed. Real head asymmetry splits m >= 1 modes into
    // doublets (Woodhouse, Euphonics 3.6 "Tuned drums"); this does not model that.
    kPadAirLoading           = 52,
    kPadModeScatter          = 53,
    kPadActiveParamCountV8C  = 54,  // offsets 0-53 are active after Phase 8C

    // Phase 8D: primary <-> secondary body coupling. A second, smaller
    // ModalResonatorBank runs in parallel and exchanges energy with the
    // head via a scalar coupling coefficient. Matches Chromaphone 3's
    // bidirectional-coupling idiom; closes the "no body weight" gap that
    // kicks / shells have without it.
    kPadCouplingStrength     = 54,
    kPadSecondaryEnabled     = 55,
    kPadSecondarySize        = 56,
    kPadSecondaryMaterial    = 57,
    kPadActiveParamCountV8D  = 58,  // offsets 0-57 are active after Phase 8D

    // Phase 8E: nonlinear tension modulation. Energy-dependent pitch glide
    // reproduces the tom-tom "kerthump" (law: Marogna, Avanzini & Bank,
    // DAFx-10). Velocity enters through the modal energy, not a depth term;
    // see tensionModAmt below and DrumVoice::kTensionRatioAtFullStrike.
    kPadTensionModAmt        = 58,
    kPadActiveParamCountV8E  = 59,  // offsets 0-58 are active after Phase 8E

    // Phase 8F: per-pad enable toggle. Defaults to ON for backward
    // compatibility (existing kits / presets keep all 32 pads sounding).
    // When OFF the voice trigger early-returns in VoicePool::noteOn, so
    // disabled pads neither audition, allocate voices, nor consume CPU.
    kPadEnabled              = 59,
    kPadActiveParamCountV8F  = 60,  // offsets 0-59 are active after Phase 8F

    // Phase 10: three-point pitch envelope. Adds an optional middle breakpoint
    // with its own pitch level + time fraction, plus a per-segment continuous
    // curve amount. Knee defaults to OFF so existing 1-segment presets keep
    // their exact shape; tsPitchEnvCurve (offset 16) is the curve amount for
    // segment 1 (Start -> Mid when knee enabled, Start -> End when disabled).
    kPadTSPitchEnvKneeEnabled = 60,  // float-as-bool, default 0 (OFF)
    kPadTSPitchEnvMidPitch    = 61,  // 0..1 -> 20..2000 Hz log (Start/End mapping)
    kPadTSPitchEnvMidFraction = 62,  // 0..1 fraction of total time, default 0.5
    kPadTSPitchEnvCurve2      = 63,  // 0..1 -> -1..+1 power, default 0.5 (linear)
    kPadActiveParamCountV10   = 64,  // offsets 0-63 are active after Phase 10

    // M-9: per-pad pan. Equal-power pan law applied in VoicePool's mix stage
    // (the voice itself is mono); 0.5 = center (bit-identical to the legacy
    // mono-dup mix), 0 = hard left, 1 = hard right. This is the first param to
    // overflow the original 64-wide stride, so kPadParamStride was widened to
    // 128. Restores the stereo image (audit M-9).
    kPadPan                   = 64,
    kPadActiveParamCountV11   = 65,  // offsets 0-64 are active after M-9

    // Wire coupling: the noise-layer buzz tracks the body's modal-energy
    // envelope. Default 0 (independent buzz) preserves current behaviour.
    kPadWireCoupling          = 65,
    kPadActiveParamCountV12   = 66,  // offsets 0-65 are active after wire-coupling

    // Fix plan T4.7 (MB-252): Kettle, the amount of the Membrane's radiation
    // damping keyed by mode order (membrane_modes.h kMembraneRadiationWeight).
    // Default 0 keeps every existing pad's damping law unchanged.
    kPadKettle                = 66,
    kPadActiveParamCountV13   = 67,  // offsets 0-66 are active after Kettle

    // Fix plan T4.36 (MB-284): Body Trim, a dB gain on the body path after
    // the strike ceiling (T4.25). Default 0 dB (norm 0.5) changes nothing.
    kPadBodyTrim              = 67,
    kPadActiveParamCountV14   = 68,  // offsets 0-67 are active after Body Trim

    // Fix plan T4.11 (MB-213): NoiseBody's mode cloud, float-as-bool. 0
    // (Sparse, the default) keeps the 1500 Hz law; >= 0.5 (Dense) selects the
    // 250 Hz law (bodies/noise_body_mapper.h). Other bodies ignore it.
    kPadNoiseCloud            = 68,
    kPadActiveParamCountV15   = 69,  // offsets 0-68 are active after Noise Cloud

    // Fix plan T4.20 (MB-231): Head Coupling [0, 1], the Membrane's two-mass
    // head pairs (bodies/membrane_mapper.h applyHeadPairs). 0 (the default)
    // adds no pair. Other bodies ignore it.
    kPadHeadCoupling          = 69,
    kPadActiveParamCountV16   = 70,  // offsets 0-69 are active after Head Coupling
};

/// Fix plan T4.36 (MB-284): Body Trim range, linear in dB on the normalised
/// [0, 1] value: -30 dB at 0, 0 dB at kBodyTrimNeutralNorm, +30 dB at 1. The
/// top is the make-up over the strike ceiling's level drop: the user's third
/// T4.36 ruling (2026-11-26) widened it from +24 dB because Latin Perc pad 22
/// (= World Metal 21) needs +24.86 dB at 96 kHz. The range stays symmetric so
/// the neutral norm stays 0.5 and no stored value changes meaning; the bottom
/// lets a pad the ceiling made louder (level factor up to kStrikeCeiling,
/// +4.1 dB) keep its old level too.
constexpr float kBodyTrimMinDb       = -30.0f;
constexpr float kBodyTrimMaxDb       = 30.0f;
constexpr float kBodyTrimNeutralNorm = 0.5f;

/// Body Trim norm -> dB. Exactly 0 dB at the neutral norm by a branch, not by
/// arithmetic that cancels (macOS fast-math rule, root CLAUDE.md).
[[nodiscard]] inline float bodyTrimDbFromNorm(float norm) noexcept
{
    const float n = std::clamp(norm, 0.0f, 1.0f);
    if (n == kBodyTrimNeutralNorm)
        return 0.0f;
    return kBodyTrimMinDb + n * (kBodyTrimMaxDb - kBodyTrimMinDb);
}

/// Body Trim dB -> norm, clamped to the range. Exactly the neutral norm at
/// 0 dB by a branch.
[[nodiscard]] inline float bodyTrimNormFromDb(float db) noexcept
{
    if (db == 0.0f)
        return kBodyTrimNeutralNorm;
    const float d = std::clamp(db, kBodyTrimMinDb, kBodyTrimMaxDb);
    return (d - kBodyTrimMinDb) / (kBodyTrimMaxDb - kBodyTrimMinDb);
}

/// Normalised Mode Stretch at the physical (neutral) stretch of 1.0 on the
/// [0.5, 2.0] range. The stored default literal (PadConfig::modeStretch,
/// 0.333333f) is a truncation of it and stays as it is: every saved state
/// holds it.
constexpr float kModeStretchUnityNorm = 1.0f / 3.0f;

/// Window around kModeStretchUnityNorm, in normalised units (0.0015 % of the
/// range, about 1.5e-5 of stretch: below any host knob step), that decodes to
/// exactly 1.0.
constexpr float kModeStretchUnityTolerance = 1.0e-5f;

/// Denormalise Mode Stretch to [0.5, 2.0]. The neutral point is exact by a
/// branch, not by arithmetic that cancels: 0.5f + 0.333333f * 1.5f is
/// 0.99999946, and fast-math contraction moves that residual per platform
/// (root CLAUDE.md, macOS fast-math rules; MB-133).
[[nodiscard]] inline float modeStretchFromNorm(float norm) noexcept
{
    const float n = std::clamp(norm, 0.0f, 1.0f);
    if (std::abs(n - kModeStretchUnityNorm) <= kModeStretchUnityTolerance)
        return 1.0f;
    return 0.5f + n * 1.5f;
}

/// Complete configuration for one drum pad. Pre-allocated, no dynamic memory.
/// All float values are NORMALIZED [0.0, 1.0] -- denormalization happens
/// at the point of use (voice noteOn, tone shaper configuration, etc.).
struct PadConfig
{
    // Selectors (discrete)
    ExciterType   exciterType = ExciterType::Impulse;
    BodyModelType bodyModel   = BodyModelType::Membrane;

    // Core sound params (normalized)
    float material       = 0.5f;
    float size           = 0.5f;
    float decay          = 0.3f;
    float strikePosition = 0.3f;
    float level          = 0.8f;

    // Tone Shaper (normalized)
    float tsFilterType       = 0.0f;  // discrete: 0=LP, 0.5=HP, 1.0=BP
    float tsFilterCutoff     = 1.0f;  // normalized (log scale in denorm)
    float tsFilterResonance  = 0.0f;
    float tsFilterEnvAmount  = 0.5f;  // normalized (bipolar in denorm)
    float tsDriveAmount      = 0.0f;
    float tsFoldAmount       = 0.0f;
    // normalized (log scale, 20 * 100^n Hz). MB-083 (fix plan T5.4): the spec's
    // 160 Hz and 50 Hz (specs/137-membrum-phase2-exciters-bodies/spec.md
    // :274-275), log(160/20)/log(100) and log(50/20)/log(100); 0 = 20 Hz once
    // dropped a pad on which only Time was raised to 20 Hz.
    float tsPitchEnvStart    = 0.451545f;
    float tsPitchEnvEnd      = 0.198970f;
    float tsPitchEnvTime     = 0.0f;
    float tsPitchEnvCurve    = 0.0f;  // discrete: 0=Exp, 1=Lin
    float tsFilterEnvAttack  = 0.0f;
    float tsFilterEnvDecay   = 0.1f;
    float tsFilterEnvSustain = 0.0f;
    float tsFilterEnvRelease = 0.1f;

    // Unnatural Zone (normalized)
    float modeStretch       = 0.333333f;  // norm of [0.5, 2.0], default 1.0
    float decaySkew         = 0.5f;       // norm of [-1, +1], default 0.0
    float modeInjectAmount  = 0.0f;
    float nonlinearCoupling = 0.0f;

    // Material Morph (normalized)
    float morphEnabled  = 0.0f;  // discrete: 0=off, 1=on
    float morphStart    = 1.0f;
    float morphEnd      = 0.0f;
    float morphDuration = 0.095477f;  // norm of [10, 2000] ms, default 200
    float morphCurve    = 0.0f;       // discrete: 0=Lin, 1=Exp

    // Kit-level per-pad settings
    std::uint8_t chokeGroup = 0;  // [0, 8], 0 = no choke
    std::uint8_t outputBus  = 0;  // [0, 15], 0 = main only

    // M-9: per-pad pan (normalized). 0.5 = center (equal-power law referenced
    // to unity-at-center, so the default is bit-identical to the legacy mono
    // duplication), 0 = hard left, 1 = hard right.
    float pan = 0.5f;

    // Exciter secondary params (per-pad, Phase 4)
    float fmRatio            = 0.133333f; // norm of [1.0,4.0]; default -> 1.4 bell
    float feedbackAmount     = 0.0f;   // FM feedback amount
    float noiseBurstDuration = 0.5f;   // normalized burst duration
    float frictionPressure   = 0.0f;   // friction exciter pressure

    // Phase 5: per-pad coupling participation [0.0, 1.0]
    float couplingAmount     = 0.5f;

    // Phase 6: per-pad macros (normalised [0.0, 1.0]). 0.5 is neutral (no
    // offset); the fields above are base values (dsp/macro_offsets.h).
    float macroTightness     = 0.5f;
    float macroBrightness    = 0.5f;
    float macroBodySize      = 0.5f;
    float macroPunch         = 0.5f;
    float macroComplexity    = 0.5f;

    // Phase 7: parallel noise layer (always-on, independent of body choice).
    float noiseLayerMix        = 0.35f;
    float noiseLayerCutoff     = 0.5f;
    float noiseLayerResonance  = 0.2f;
    float noiseLayerDecay      = 0.3f;
    float noiseLayerColor      = 0.5f;
    // Snare-body fix: per-pad multiplier on the standalone noise-layer gain.
    // Default 1.0 = the calibrated ~-18 dBFS accent ceiling. Bodies whose
    // identity IS the wire buzz (snare) push this above 1 so the wire can reach
    // near-body level -- the noiseLayerMix + global ceiling alone cap it as a
    // quiet accent, which leaves a snare sounding like a hollow woodblock.
    float noiseLayerGain       = 1.0f;
    // Wire coupling: 0 = independent buzz envelope (legacy, bit-exact), 1 = buzz
    // amplitude tracks the body's modal-energy envelope (snare wires driven by
    // head motion -- Bilbao 2012). Lets the buzz die with the head and choke on
    // note-off instead of running its full fixed ADSR tail.
    float wireCoupling         = 0.0f;

    // Phase 7: always-on attack "click" transient (2-5 ms raised-cosine
    // filtered-noise burst, fires at noteOn alongside the selected exciter).
    float clickLayerMix        = 0.5f;
    float clickLayerContactMs  = 0.3f;  // normalised: 0 = 2 ms, 1 = 5 ms
    float clickLayerBrightness = 0.6f;

    // Phase 8A: per-mode damping law, normalised [0, 1] and RELATIVE to the
    // law the body derives from Decay / Material / Size: b1 a factor, b3 an
    // offset (fix plan T1.23; ranges and units in one place, next to
    // Bodies::dampingLawFromParams in bodies/membrane_mapper.h).
    // kBodyDampingDerived (0.5) plays the derived law exactly.
    float bodyDampingB1        = kBodyDampingDerived;
    float bodyDampingB3        = kBodyDampingDerived;

    // Phase 8C: air-loading ratio morph + per-mode scatter.
    //   airLoading:  0 -> pure Bessel ratios; 1 -> the (m,1) family on
    //                Rossing's 1 : 1.5 : 2 : 2.44 : 2.9 series and the n >= 2
    //                modes on Fletcher & Rossing Tables 18.1 / 18.2, with
    //                (0,1) and (1,1) anchored: the overtones rise relative to
    //                the fundamental (brighter and more pitched, not deeper).
    //   modeScatter: 0 -> pure ratios, 1 -> 10 % sinusoidal dither on f_k
    //                (ModalResonatorBank, C = scatter * 0.10).
    // Default airLoading = 0.6. Scatter default 0 keeps Phase 1
    // bit-identity until the user dials it in.
    float airLoading           = 0.6f;
    float modeScatter          = 0.0f;

    // Fix plan T4.7 (MB-252): Kettle amount [0, 1] of the Membrane's radiation
    // damping keyed by mode order: the (0,n) modes damp fastest, the (m,1)
    // family rings longer (Fletcher & Rossing 1998, §18.7, Table 18.4). 0 (the
    // default) leaves the b1 + b3 f^2 law alone; Membrane bodies only.
    float kettle               = 0.0f;

    // Fix plan T4.36 (MB-284): Body Trim (norm; bodyTrimDbFromNorm), the dB
    // gain on the body path after the strike ceiling. kBodyTrimNeutralNorm
    // (0 dB) leaves the body at its ceiling level.
    float bodyTrim             = kBodyTrimNeutralNorm;

    // Fix plan T4.11 (MB-213, user ruling 2026-11-25 (C)): NoiseBody's mode
    // cloud (float-as-bool). 0 = Sparse: f0 = 1500 x 0.1^size, the cloud every
    // state saved before this field plays (claps and the other NoiseBody
    // pads); >= 0.5 = Dense: f0 = 250 x 0.1^size, 64 modes in band at the
    // default hat and cymbal settings. Both are band-limited to the same
    // installed set at every rate (noise_body_mapper.h).
    float noiseCloud           = 0.0f;

    // Fix plan T4.20 (MB-231, user ruling 2026-11-27 Q2 (ii)): Head Coupling,
    // the Membrane's (0,1) and (1,1) head pairs. 0 = no pair, the head every
    // state saved before this field plays.
    float headCoupling         = 0.0f;

    // Phase 8D: head <-> shell coupling. Secondary bank is disabled by
    // default so sentinel-rendered audio stays unchanged until a preset
    // or user turns it on.
    //   couplingStrength: 0 -> 0.25 stable range; clamped below an
    //                     eigenvalue-safety ceiling in DrumVoice.
    //   secondaryEnabled: 0 = off, >=0.5 = on (float-as-bool).
    //   secondarySize:    shell pitch relative to the head (fix plan T4.19):
    //                     0.5 puts the shell's beam mode 1 at 2.27 x head f0
    //                     (Rossing 1992 snare shell/head), each 0.5 step
    //                     moves it an octave (0 = 4.5 x, 1.0 = 1.13 x; beam
    //                     mode 0 then at 0.41 x head f0).
    //   secondaryMaterial: shell material, same direction as the head's
    //                     Material: toward 1 the shell's b1 and b3 both fall
    //                     (longer, brighter).
    float couplingStrength     = 0.0f;
    float secondaryEnabled     = 0.0f;
    float secondarySize        = 0.5f;
    float secondaryMaterial    = 0.4f;

    // Phase 8E: nonlinear tension modulation depth (norm; Membrane, and since
    // fix plan T4.24 Plate and NoiseBody at a 0.4142 depth, a 3-semitone
    // downward gong glide: DrumVoice::kGongGlideRatioAtFullStrike).
    // Pitch factor = min(sqrt(1 + knob x 0.1892 x E_norm), 1.19), E_norm the
    // modal amplitude^2 relative to a full-velocity strike of the same pad,
    // so velocity enters through the energy (E_norm ~ v^2) and knob 1 glides
    // about +1.5 semitones at the energy peak of a full-velocity hit; the
    // Feedback exciter uses min(1 + knob x 3.3e-5 x modal energy, 1.19). The
    // law is Marogna, Avanzini & Bank (DAFx-10, eq. 20, f ~ sqrt(T)); 1.19
    // (+3 st) is a safety rail, not a saturation. Measured magnitudes for
    // comparison: about +10 % ("nearly a whole tone") for a full blow on a
    // bass drum (Rossing, Physics Today 1992); a fundamental chirp spanning
    // 100-200 Hz on a hard-hit 7x12" tom (Kirby & Sandler, DAFx-20, Fig. 7).
    float tensionModAmt        = 0.0f;

    // Phase 8F: per-pad enable toggle (float-as-bool: >= 0.5 = on,
    // < 0.5 = off). Default 1.0 = ON so legacy kits that don't carry
    // the slot keep all 32 pads sounding after migration.
    float enabled              = 1.0f;

    // Phase 10: three-point pitch envelope extension. Knee disabled by
    // default reproduces the existing single-segment Start -> End sweep.
    // When enabled the envelope hits midHz at totalTime * midFraction.
    // Defaults chosen so toggling knee on with neutral mid (0.5 fraction,
    // mid pitch between Start/End) and linear curve2 gives a shape close to
    // the legacy linear interpolation.
    float tsPitchEnvKneeEnabled = 0.0f;  // float-as-bool, default OFF
    float tsPitchEnvMidPitch    = 0.5f;  // norm -> 20..2000 Hz log (~141 Hz)
    float tsPitchEnvMidFraction = 0.5f;  // norm fraction of total time
    float tsPitchEnvCurve2      = 0.5f;  // norm -> 0 curveAmount (linear)

    /// Member-wise comparison (the per-pad strike-norm table keys on the whole
    /// config). The uint8_t members leave padding, so never memcmp a PadConfig.
    [[nodiscard]] bool operator==(const PadConfig&) const = default;
};

/// Compute the VST3 parameter ID for a specific pad and offset.
[[nodiscard]] constexpr int padParamId(int padIndex, int offset) noexcept
{
    return kPadBaseId + padIndex * kPadParamStride + offset;
}

/// Extract pad index from a per-pad parameter ID. Returns -1 if not a pad param.
[[nodiscard]] constexpr int padIndexFromParamId(int paramId) noexcept
{
    if (paramId < kPadBaseId)
        return -1;
    const int relative = paramId - kPadBaseId;
    const int padIdx = relative / kPadParamStride;
    if (padIdx >= kNumPads)
        return -1;
    return padIdx;
}

/// Extract parameter offset from a per-pad parameter ID. Returns -1 if invalid.
[[nodiscard]] constexpr int padOffsetFromParamId(int paramId) noexcept
{
    if (paramId < kPadBaseId)
        return -1;
    const int relative = paramId - kPadBaseId;
    const int padIdx = relative / kPadParamStride;
    if (padIdx >= kNumPads)
        return -1;
    const int offset = relative % kPadParamStride;
    if (offset >= kPadActiveParamCountV16)
        return -1;  // reserved range
    return offset;
}

} // namespace Membrum
