// ==============================================================================
// Membrum factory-kit generator: the authored pad (fix plan T5.6, MB-156)
// ==============================================================================
// The generator's Pad struct, its exciter / body enums and the filter-type
// norms, in a header so membrum_tests can compare Pad{} with PadConfig{}
// (tests/unit/preset/test_generator_pad_defaults.cpp).
//
// Every Pad default is PadConfig's default (kPadDefaults), so the two cannot
// drift again (MB-156: the generator kept FM Ratio 2.5x after PadConfig moved
// to 1.4x). Only the authoring exceptions keep a literal, each with its reason;
// the test lists the same fields.
// ==============================================================================
#pragma once

#include "dsp/pad_config.h"

namespace MembrumPresetGen {

/// PadConfig's defaults: the one source of every Pad default below.
inline constexpr Membrum::PadConfig kPadDefaults{};

/// The double a kit writes for a PadConfig float default: the shortest decimal
/// that rounds to the same float (0.333333f -> 0.333333, 0.1f -> 0.1), i.e.
/// the literal the generator wrote by hand before. A default unchanged from
/// that literal therefore writes the same bytes into every .vstpreset.
/// Double arithmetic only: a candidate rounds to `v` when it lies within half
/// a float spacing of it (MSVC's constant evaluator converted 0.3 to the float
/// below 0.3f, so a float round-trip test never matched).
consteval double authoredDefault(float v)
{
    const double x = static_cast<double>(v);
    const double mag = x < 0.0 ? -x : x;
    if (mag == 0.0)
        return x;
    double binade = 1.0;  // 2^e with 2^e <= mag < 2^(e+1)
    while (binade > mag)
        binade *= 0.5;
    while (binade * 2.0 <= mag)
        binade *= 2.0;
    const double halfSpacing = binade * 0x1p-24;  // half of float's 2^(e-23)
    double scale = 1.0;
    for (int digits = 0; digits <= 9; ++digits)
    {
        const double scaled = x * scale;
        const auto n = static_cast<long long>(scaled + (scaled >= 0.0 ? 0.5 : -0.5));
        const double candidate = static_cast<double>(n) / scale;
        const double error = candidate > x ? candidate - x : x - candidate;
        if (error < halfSpacing)
            return candidate;
        scale *= 10.0;
    }
    return x;
}

enum ExciterType : int {
    Impulse    = 0,
    Mallet     = 1,
    NoiseBurst = 2,
    Friction   = 3,
    FMImpulse  = 4,
    Feedback   = 5,
    Clap       = 6,  // multi-burst hand-clap flam (HAND-CLAP-PLAN)
};

enum BodyModelType : int {
    Membrane  = 0,
    Plate     = 1,
    Shell     = 2,
    String    = 3,
    Bell      = 4,
    NoiseBody = 5,
};

// Filter type normalised values used by a few kits.
namespace FilterType {
    constexpr double LP = 0.0;
    constexpr double HP = 0.5;
    constexpr double BP = 1.0;
}

// ==============================================================================
// Pad data -- mirrors the JS object shape one-for-one. Each field maps to a
// fixed slot in PadSnapshot::sound (see state_codec.h for the index map).
// ==============================================================================

struct Pad {
    int    exciterType = static_cast<int>(kPadDefaults.exciterType);
    int    bodyModel   = static_cast<int>(kPadDefaults.bodyModel);

    // Phase 1 core
    double material = authoredDefault(kPadDefaults.material), size = authoredDefault(kPadDefaults.size);
    double decay = authoredDefault(kPadDefaults.decay), strikePosition = authoredDefault(kPadDefaults.strikePosition);
    double level = authoredDefault(kPadDefaults.level);
    // Phase 2 tone shaper
    double tsFilterType = authoredDefault(kPadDefaults.tsFilterType);
    double tsFilterCutoff = authoredDefault(kPadDefaults.tsFilterCutoff);
    double tsFilterResonance = authoredDefault(kPadDefaults.tsFilterResonance);
    double tsFilterEnvAmount = authoredDefault(kPadDefaults.tsFilterEnvAmount);
    double tsDriveAmount = authoredDefault(kPadDefaults.tsDriveAmount);
    double tsFoldAmount = authoredDefault(kPadDefaults.tsFoldAmount);
    double tsPitchEnvStart = authoredDefault(kPadDefaults.tsPitchEnvStart);
    double tsPitchEnvEnd = authoredDefault(kPadDefaults.tsPitchEnvEnd);
    double tsPitchEnvTime = authoredDefault(kPadDefaults.tsPitchEnvTime);
    // Phase 10: tsPitchEnvCurve is now a continuous segment-1 curve amount.
    // Norm 0.5 -> curveAmount 0 (linear); 0.15 -> curveAmount -0.7 (matches the
    // old StringList "Exp" / EnvCurve::Logarithmic decay shape); 0.5 -> linear
    // (matches old "Lin"). Defaults to 0.15 to preserve the historical
    // exponential drop shape -- per-preset overrides explicit-set as needed.
    // AUTHORING EXCEPTION (PadConfig: 0.0): 428 of 459 factory pads are voiced
    // with this curve; the registration drift is fix plan T6.3's.
    double tsPitchEnvCurve = 0.15;
    double tsFilterEnvAttack = authoredDefault(kPadDefaults.tsFilterEnvAttack);
    double tsFilterEnvDecay = authoredDefault(kPadDefaults.tsFilterEnvDecay);
    double tsFilterEnvSustain = authoredDefault(kPadDefaults.tsFilterEnvSustain);
    double tsFilterEnvRelease = authoredDefault(kPadDefaults.tsFilterEnvRelease);
    // Unnatural zone
    double modeStretch = authoredDefault(kPadDefaults.modeStretch);
    double decaySkew = authoredDefault(kPadDefaults.decaySkew);
    double modeInjectAmount = authoredDefault(kPadDefaults.modeInjectAmount);
    double nonlinearCoupling = authoredDefault(kPadDefaults.nonlinearCoupling);
    // Material morph
    double morphEnabled = authoredDefault(kPadDefaults.morphEnabled);
    double morphStart = authoredDefault(kPadDefaults.morphStart);
    double morphEnd = authoredDefault(kPadDefaults.morphEnd);
    double morphDuration = authoredDefault(kPadDefaults.morphDuration);
    double morphCurve = authoredDefault(kPadDefaults.morphCurve);
    // Routing (uint8 below is authoritative; doubles mirrored on wire).
    int    chokeGroup = kPadDefaults.chokeGroup, outputBus = kPadDefaults.outputBus;
    // Exciter secondary. fmRatio is PadConfig's 1.4x (norm 0.133333); it was
    // 0.5 (2.5x) here until fix plan T5.6 (MB-156). Every FMImpulse pad below
    // sets its own ratio, so no factory pad changed sound.
    double fmRatio = authoredDefault(kPadDefaults.fmRatio);
    double feedbackAmount = authoredDefault(kPadDefaults.feedbackAmount);
    double noiseBurstDuration = authoredDefault(kPadDefaults.noiseBurstDuration);
    double frictionPressure = authoredDefault(kPadDefaults.frictionPressure);
    // Phase 5 per-pad coupling participation
    double couplingAmount = authoredDefault(kPadDefaults.couplingAmount);
    // Phase 6 macros (neutral)
    double macroTightness = authoredDefault(kPadDefaults.macroTightness);
    double macroBrightness = authoredDefault(kPadDefaults.macroBrightness);
    double macroBodySize = authoredDefault(kPadDefaults.macroBodySize);
    double macroPunch = authoredDefault(kPadDefaults.macroPunch);
    double macroComplexity = authoredDefault(kPadDefaults.macroComplexity);

    // Phase 7 noise layer (always-on filtered noise running parallel to the
    // modal body; great for snare/hat realism, can be muted by mix=0).
    double noiseLayerMix       = authoredDefault(kPadDefaults.noiseLayerMix);
    double noiseLayerCutoff    = authoredDefault(kPadDefaults.noiseLayerCutoff);
    double noiseLayerResonance = authoredDefault(kPadDefaults.noiseLayerResonance);
    double noiseLayerDecay     = authoredDefault(kPadDefaults.noiseLayerDecay);
    double noiseLayerColor     = authoredDefault(kPadDefaults.noiseLayerColor);
    // Snare-body fix: per-pad wire-buzz gain multiplier (default 1.0 = the
    // -18 dBFS accent ceiling). Snares push this up so the wire reaches
    // near-body level. Serialized at sound[57].
    double noiseLayerGain      = authoredDefault(kPadDefaults.noiseLayerGain);
    // Wire coupling: buzz-follows-body depth (0 = independent buzz, legacy).
    // Serialized at sound[58].
    double wireCoupling        = authoredDefault(kPadDefaults.wireCoupling);
    // Fix plan T4.7: Membrane radiation damping amount (0 = the plain damping
    // law; every factory kit keeps 0). Serialized at sound[59].
    double kettle              = authoredDefault(kPadDefaults.kettle);
    // Fix plan T4.36 (MB-284): Body Trim in dB (-30..+30), the gain on the
    // body path after the strike ceiling (T4.25). 0 dB = the ceiling level;
    // every factory kit keeps 0 until T5.14 restores factory levels through
    // it. Serialized at sound[60] as its norm (Membrum::bodyTrimNormFromDb).
    double bodyTrimDb          = static_cast<double>(Membrum::bodyTrimDbFromNorm(kPadDefaults.bodyTrim));
    // Fix plan T4.11 (MB-213): NoiseBody mode cloud, 0 = Sparse (the 1500 Hz
    // law), 1 = Dense (the 250 Hz law). Set per kit by kDenseNoiseCloudPads
    // (generator main). Serialized at sound[61].
    double noiseCloud          = authoredDefault(kPadDefaults.noiseCloud);
    // Fix plan T4.20 (MB-231): Head Coupling, the Membrane's two-mass head
    // pairs; 0 on every factory pad (user ruling 2026-11-27, Q2 (ii)).
    // Serialized at sound[62].
    double headCoupling        = authoredDefault(kPadDefaults.headCoupling);
    // Phase 7 attack click transient (raised-cosine filtered-noise burst).
    double clickLayerMix        = authoredDefault(kPadDefaults.clickLayerMix);
    double clickLayerContactMs  = authoredDefault(kPadDefaults.clickLayerContactMs);
    double clickLayerBrightness = authoredDefault(kPadDefaults.clickLayerBrightness);
    // Phase 8A per-mode damping, AUTHORED as an absolute law in the legacy
    // normalised form: b1 = 0.2 + n * 49.8 s^-1, b3 = n * 1e-3 s (a negative
    // value would keep the derived coefficient). encodeBodyDamping() (generator)
    // converts it into the stored values, which are relative to the pad's
    // derived law (fix plan T1.23, dsp/bodies/body_damping_encoding.h), so
    // Decay, Material and the macros stay live on every pad. b1=0.40 ->
    // 20.1 s^-1; b3=0.40 -> 4e-4 s, moderate woody high-mode damping.
    // AUTHORING EXCEPTION (PadConfig: kBodyDampingDerived, the relative
    // encoding's neutral value): the generator authors the absolute legacy form.
    double bodyDampingB1 = 0.40;
    double bodyDampingB3 = 0.40;
    // Phase 8C air-loading + modeScatter. 0.6 is the realistic membrane
    // default (Rossing 1982); modeScatter=0 keeps pure ratios.
    double airLoading  = authoredDefault(kPadDefaults.airLoading);
    double modeScatter = authoredDefault(kPadDefaults.modeScatter);
    // Phase 8D head/shell coupling (off by default).
    double couplingStrength  = authoredDefault(kPadDefaults.couplingStrength);
    double secondaryEnabled  = authoredDefault(kPadDefaults.secondaryEnabled);
    double secondarySize     = authoredDefault(kPadDefaults.secondarySize);
    double secondaryMaterial = authoredDefault(kPadDefaults.secondaryMaterial);
    // Phase 8E nonlinear tension modulation depth.
    double tensionModAmt = authoredDefault(kPadDefaults.tensionModAmt);
    // Phase 8F per-pad enable toggle (1.0 = on).
    double enabled = authoredDefault(kPadDefaults.enabled);

    // Phase 10: three-point pitch envelope extension. Defaults: knee OFF,
    // mid pitch at the midpoint of the 20..2000 Hz log scale (norm 0.5),
    // mid fraction 0.5, segment-2 curve linear (norm 0.5 -> curveAmount 0).
    double tsPitchEnvKneeEnabled = authoredDefault(kPadDefaults.tsPitchEnvKneeEnabled);
    double tsPitchEnvMidPitch    = authoredDefault(kPadDefaults.tsPitchEnvMidPitch);
    double tsPitchEnvMidFraction = authoredDefault(kPadDefaults.tsPitchEnvMidFraction);
    double tsPitchEnvCurve2      = authoredDefault(kPadDefaults.tsPitchEnvCurve2);
    // M-9: per-pad pan. 0.5 = center (equal-power, unity to both channels).
    double pan = authoredDefault(kPadDefaults.pan);
};

} // namespace MembrumPresetGen
