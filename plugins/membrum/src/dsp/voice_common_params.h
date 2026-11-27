#pragma once

// ==============================================================================
// VoiceCommonParams -- Phase 2 (data-model.md §3.1)
// ==============================================================================
// Common parameter bundle passed from DrumVoice to body mapping helpers.
// Phase 1 parameters are identical to their DrumVoice counterparts; Phase 2
// adds modeStretch and decaySkew (routed from UnnaturalZone).
// ==============================================================================

namespace Membrum {

/// The Body Damping b1 / b3 value that plays the law the body derives from
/// Decay / Material / Size exactly. The encoding (b1 a factor, b3 an offset
/// relative to that derived law) is defined once, next to
/// Bodies::dampingLawFromParams in bodies/membrane_mapper.h (fix plan T1.23).
inline constexpr float kBodyDampingDerived = 0.5f;

struct VoiceCommonParams
{
    // Phase 1 parameters
    float material   = 0.0f;   // [0, 1]
    float size       = 0.0f;   // [0, 1]
    float decay      = 0.0f;   // [0, 1]
    float strikePos  = 0.0f;   // [0, 1]
    float level      = 0.0f;   // [0, 1]

    // Phase 2 additions (passed to body mappers)
    float modeStretch = 1.0f;  // [0.5, 2.0]   default 1.0 (no bank stretch on any body; Membrane stiffness comes from Material, T4.16)
    float decaySkew   = 0.0f;  // [-1.0, 1.0]  default 0.0 (uniform decay)

    // Phase 7: parallel noise layer + always-on click transient.
    // All values are the normalized [0, 1] PadConfig originals; the layer
    // components denormalize internally.
    float noiseLayerMix        = 0.0f;
    float noiseLayerCutoff     = 0.5f;
    float noiseLayerResonance  = 0.2f;
    float noiseLayerDecay      = 0.3f;
    float noiseLayerColor      = 0.5f;
    float clickLayerMix        = 0.0f;
    float clickLayerContactMs  = 0.3f;
    float clickLayerBrightness = 0.6f;

    // Phase 8A: per-mode damping law, normalized [0, 1], relative to the law
    // the mapper derives from decay/material (bodies/membrane_mapper.h).
    // kBodyDampingDerived (0.5) plays the derived law exactly.
    float bodyDampingB1        = kBodyDampingDerived;
    float bodyDampingB3        = kBodyDampingDerived;

    // Phase 8C: air-loading ratio morph + per-mode scatter.
    //   airLoading: [0, 1] applied by MembraneMapper as
    //               f_k = f0 * ratio_k * (1 + airLoading * (kAirLoadingTargetScale[k] - 1))
    //               (membrane_modes.h).
    //   modeScatter: [0, 1] -> per-mode dither of up to +/-10 % (C = scatter * 0.10
    //                in ModalResonatorBank), passed via MapperResult::scatter.
    float airLoading           = 0.0f;
    float modeScatter          = 0.0f;

    // Fix plan T4.7: Kettle [0, 1], scales the Membrane's radiation damping
    // keyed by mode order (MembraneMapper, membrane_modes.h). 0 = none.
    float kettle               = 0.0f;

    // Fix plan T4.11: NoiseBody's mode cloud, >= 0.5 = Dense (the 250 Hz law),
    // else Sparse (the 1500 Hz law); NoiseBodyMapper only.
    float noiseCloud           = 0.0f;

    // Fix plan T4.20: Head Coupling [0, 1], the Membrane's two-mass head pairs
    // (MembraneMapper, applyHeadPairs). 0 = none.
    float headCoupling         = 0.0f;

    // Phase 8D: secondary-body mapping parameters.
    float secondarySize        = 0.5f;
    float secondaryMaterial    = 0.4f;

    // Phase 8E: nonlinear tension modulation depth (norm).
    float tensionModAmt        = 0.0f;

    // Crash redesign (CRASH-REDESIGN-PLAN.md Phase 5): optional per-note cap on
    // the modal mode count. 0 = no cap (use the body's native count). DrumVoice
    // sets this to NoiseBodyMapper::kFeedbackModeCap when the FeedbackExciter is
    // active so the per-sample slow path stays within the CPU budget.
    int maxModes = 0;
};

} // namespace Membrum
