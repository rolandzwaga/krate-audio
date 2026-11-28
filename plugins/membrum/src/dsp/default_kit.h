#pragma once

// ==============================================================================
// DefaultKit -- GM-inspired default kit templates for Membrum Phase 4
// ==============================================================================
// FR-030: All 32 pads initialized with GM-inspired defaults on first load
// 7 template archetypes (Kick, Snare, Tom, Hat, Cymbal, Perc, Clap) plus a
// per-GM-pad recipe that sets only the fields where a pad differs from its
// template, so the 32 pads are 32 voices (fix plan T5.8, MB-062 / MB-086;
// supersedes FR-031's one parameter set per template)
// FR-032: Choke group 1 for hats (MIDI 42, 44, 46)
// FR-033: Tom pads have progressively increasing Size values
// ==============================================================================

#include "pad_config.h"
#include "exciter_type.h"
#include "body_model_type.h"
#include "bodies/body_damping_encoding.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace Membrum {

/// GM drum map template archetypes.
enum class DrumTemplate : std::uint8_t
{
    Kick,
    Snare,
    Tom,
    Hat,
    Cymbal,
    Perc,
    Clap,
};

namespace DefaultKit {

// ---------------------------------------------------------------------------
// Per-GM-pad recipe (fix plan T5.8): the fields where one pad differs from its
// template. kKeep (any negative value) keeps the template's value. b1 / b3 are
// authored like the templates' damping, in the legacy absolute form (b1 = 0.2
// + n * 49.8 s^-1, b3 = n * 1e-3 s), and are converted with the rest of the
// pad's law into the stored relative values (T1.23).
// ---------------------------------------------------------------------------
inline constexpr float kKeep = -1.0f;

struct PadRecipe
{
    int exciter = -1;  // ExciterType, -1 = keep
    int body    = -1;  // BodyModelType, -1 = keep
    float material             = kKeep;
    float size                 = kKeep;
    float decay                = kKeep;
    float strikePosition       = kKeep;
    float level                = kKeep;
    float modeStretch          = kKeep;
    float nonlinearCoupling    = kKeep;
    float noiseLayerMix        = kKeep;
    float noiseLayerCutoff     = kKeep;
    float noiseLayerDecay      = kKeep;
    float noiseLayerColor      = kKeep;
    float noiseLayerGain       = kKeep;
    float clickLayerMix        = kKeep;
    float clickLayerBrightness = kKeep;
    float b1                   = kKeep;
    float b3                   = kKeep;
};

namespace Detail {

inline void keepOr(float& field, float recipeValue) noexcept
{
    if (recipeValue >= 0.0f)
        field = recipeValue;
}

inline void applyRecipe(PadConfig& cfg, const PadRecipe& r, double& authoredB1,
                        double& authoredB3) noexcept
{
    if (r.exciter >= 0)
        cfg.exciterType = static_cast<ExciterType>(r.exciter);
    if (r.body >= 0)
        cfg.bodyModel = static_cast<BodyModelType>(r.body);
    keepOr(cfg.material, r.material);
    keepOr(cfg.size, r.size);
    keepOr(cfg.decay, r.decay);
    keepOr(cfg.strikePosition, r.strikePosition);
    keepOr(cfg.level, r.level);
    keepOr(cfg.modeStretch, r.modeStretch);
    keepOr(cfg.nonlinearCoupling, r.nonlinearCoupling);
    keepOr(cfg.noiseLayerMix, r.noiseLayerMix);
    keepOr(cfg.noiseLayerCutoff, r.noiseLayerCutoff);
    keepOr(cfg.noiseLayerDecay, r.noiseLayerDecay);
    keepOr(cfg.noiseLayerColor, r.noiseLayerColor);
    keepOr(cfg.noiseLayerGain, r.noiseLayerGain);
    keepOr(cfg.clickLayerMix, r.clickLayerMix);
    keepOr(cfg.clickLayerBrightness, r.clickLayerBrightness);
    if (r.b1 >= 0.0f)
        authoredB1 = static_cast<double>(r.b1);
    if (r.b3 >= 0.0f)
        authoredB3 = static_cast<double>(r.b3);
}

} // namespace Detail

// ---------------------------------------------------------------------------
// Internal: Apply a template archetype (and a pad's recipe) to a PadConfig
// ---------------------------------------------------------------------------
inline void applyTemplate(PadConfig& cfg, DrumTemplate tmpl, float sizeOverride = -1.0f,
                          const PadRecipe* recipe = nullptr)
{
    // Start from PadConfig defaults (already initialized by aggregate init)
    cfg = PadConfig{};

    // Body damping is authored as an ABSOLUTE law in the legacy normalised
    // form (b1 = 0.2 + n * 49.8 s^-1, b3 = n * 1e-3 s; -1 = keep the derived
    // coefficient) and converted below, once every field the derived law
    // depends on is set, into the stored values relative to the pad's derived
    // law (fix plan T1.23, Bodies::encodeLegacyBodyDamping).
    double authoredB1 = -1.0;
    double authoredB3 = -1.0;

    switch (tmpl) {
        case DrumTemplate::Kick:
            cfg.exciterType = ExciterType::Impulse;
            cfg.bodyModel   = BodyModelType::Membrane;
            cfg.material       = 0.3f;
            cfg.size           = 0.8f;
            cfg.decay          = 0.3f;
            cfg.strikePosition = 0.3f;
            cfg.level          = 0.8f;
            // Pitch envelope: 160->50Hz, 20ms
            // norm = log(Hz/20)/log(100)
            // 160 Hz: log(8)/log(100) = 0.45154...
            // 50 Hz:  log(2.5)/log(100) = 0.19897...
            // 20 ms / 500 ms = 0.04
            cfg.tsPitchEnvStart = static_cast<float>(std::log(160.0 / 20.0) / std::log(100.0));
            cfg.tsPitchEnvEnd   = static_cast<float>(std::log(50.0 / 20.0) / std::log(100.0));
            cfg.tsPitchEnvTime  = 0.04f;  // 20ms / 500ms
            // Phase 7.1: air-thump + beater thwack. Phase 8C rebalance:
            // the noise + click layers were drowning the modal body's
            // air-loading / damping character. Scaled 85% -> 50% and
            // 75% -> 40% so the Phase 8 body knobs stay audible.
            cfg.noiseLayerMix        = 0.50f;
            cfg.noiseLayerCutoff     = 0.08f;  // ~55 Hz low rumble
            cfg.noiseLayerResonance  = 0.15f;
            cfg.noiseLayerDecay      = 0.55f;  // ~280 ms tail
            cfg.noiseLayerColor      = 0.0f;   // brown (darkest, -6 dB/oct)
            cfg.clickLayerMix        = 0.40f;
            cfg.clickLayerContactMs  = 0.15f;  // ~2.4 ms short beater strike
            cfg.clickLayerBrightness = 0.4f;   // darker thwack (mallet felt)
            // Phase 8C: strong air-loading for a deep kick. Small scatter
            // breaks the tuned-bar symmetry of the pure Bessel lattice.
            cfg.airLoading  = 0.7f;
            cfg.modeScatter = 0.15f;
            // Phase 8D: coupling is opt-in (secondaryEnabled = 0 by
            // default). Sensible per-template seed values populated for
            // when the user flips the toggle on.
            cfg.secondarySize     = 0.55f;   // ~0.6 x head f0
            cfg.secondaryMaterial = 0.3f;    // wood-ish shell
            // Phase 8E: kicks respond strongly to velocity-driven tension.
            cfg.tensionModAmt     = 0.8f;
            break;

        case DrumTemplate::Snare:
            // Snare-body investigation (INVESTIGATION-snare-body-2026-07-01):
            // a snare = a SHORT body "tat" + a bright broadband WIRE buzz on top.
            // The old NoiseBurst recipe was all wires / no body (hi-hat); the
            // first fix pass over-corrected to a long tonal body with no wires
            // (hollow woodblock). This is the tuned balance (audition wire_high):
            //   * Impulse strike gives a real ~200 Hz body.
            //   * Short body (low decay + high b1) so the head is a quick tat
            //     that gets out of the way -- the wire buzz carries the tail.
            //   * Bright, loud wires via noiseLayerGain (the mix knob + the
            //     -18 dBFS accent ceiling alone can't reach snare-wire level).
            cfg.exciterType = ExciterType::Impulse;
            cfg.bodyModel   = BodyModelType::Membrane;
            cfg.material       = 0.5f;
            // Size 0.4 -> f0 ~199 Hz, on the measured 14" (0,1) mode (Rossing &
            // Bork 1992). Was 0.5 -> ~158 Hz, a whole tone flat.
            cfg.size           = 0.4f;
            // Short "tat": fast decay + b1 ~30 s^-1 so the body is a
            // snares-on thwack, not a sustained tom-like tone (the woodblock).
            cfg.decay          = 0.13f;
            cfg.strikePosition = 0.3f;
            cfg.level          = 0.8f;
            // Impulse exciter ignores noiseBurstDuration; kept as a seed value
            // for users who switch the exciter back to NoiseBurst.
            cfg.noiseBurstDuration = static_cast<float>((8.0 - 2.0) / 13.0);
            // WIRE buzz -- the snare's identity. Bright band (~5 kHz), white/
            // violet, decays a touch past the body. noiseLayerGain lifts it to
            // near-body level (mix + global ceiling cap it as a quiet accent).
            cfg.noiseLayerMix        = 0.65f;
            cfg.noiseLayerCutoff     = 0.80f;  // ~5 kHz wire sizzle band
            cfg.noiseLayerResonance  = 0.25f;
            cfg.noiseLayerDecay      = 0.55f;  // wire tail outlasts the body tat
            cfg.noiseLayerColor      = 0.75f;  // white->violet (bright rattle)
            cfg.noiseLayerGain       = 6.2f;   // wire reaches snare level (calibrated)
            // Wire coupling: buzz partially tracks the head so it dies with the
            // body and chokes on note-off, instead of running its full fixed
            // ~600 ms ADSR tail (Bilbao 2012: wires are driven by head motion).
            cfg.wireCoupling         = 0.45f;
            cfg.clickLayerMix        = 0.55f;  // stick crack
            cfg.clickLayerContactMs  = 0.2f;
            cfg.clickLayerBrightness = 0.7f;
            // Short-tat damping: b1 ~30 s^-1 (fast head decay), moderate b3 so
            // the body still has some crack (not over-damped into a dull thud).
            authoredB1 = 0.60;
            authoredB3 = 0.40;
            // Phase 8C: moderate air-loading; scatter 0.28 detunes (1,1) +2.6 %
            // and (2,1) -1.9 % as an inharmonicity colour. It splits no mode.
            // A real snare's pairs come from head-to-head air coupling
            // (Fletcher & Rossing, Table 18.6), which Membrum does not model.
            cfg.airLoading  = 0.5f;
            cfg.modeScatter = 0.28f;
            // Phase 8D coupling: off by default, seed values for snare shell.
            cfg.secondarySize     = 0.6f;
            cfg.secondaryMaterial = 0.5f;
            // Phase 8E: modest tension mod on snare (wires limit pitch glide).
            cfg.tensionModAmt     = 0.3f;
            break;

        case DrumTemplate::Tom:
            cfg.exciterType = ExciterType::Mallet;
            cfg.bodyModel   = BodyModelType::Membrane;
            cfg.material       = 0.4f;
            cfg.size           = 0.5f;  // overridden by sizeOverride
            cfg.decay          = 0.5f;
            cfg.strikePosition = 0.3f;
            cfg.level          = 0.8f;
            // Phase 7.1: head resonance + felt-mallet click.
            cfg.noiseLayerMix        = 0.55f;
            cfg.noiseLayerCutoff     = 0.3f;
            cfg.noiseLayerResonance  = 0.25f;
            cfg.noiseLayerDecay      = 0.4f;
            cfg.noiseLayerColor      = 0.3f;  // pink-leaning
            // Tom-depth Fix A.3: brighten the felt-mallet click so a real
            // transient lands at t=0 (baseline toms had ~0 energy in the
            // 2-8 kHz band -> a swell, not a strike). Shorter contact = more HF.
            cfg.clickLayerMix        = 0.85f;
            cfg.clickLayerContactMs  = 0.12f;
            cfg.clickLayerBrightness = 0.80f;
            // Phase 8C: tom-leaning air-loading + light scatter.
            cfg.airLoading  = 0.6f;
            cfg.modeScatter = 0.15f;
            // Tom-depth Fix B: frequency-dependent damping. The f^2 term
            // dissolves the inharmonic 100-500 Hz mid cluster (which rang
            // nearly as long as the fundamental and made toms read as thin/
            // toy-like) while the low fundamental keeps its long ring.
            // Authored as b3 = 0.10 * 1.0e-3 s. b1 is left derived (-1) so it
            // stays on the long-decay Decay / Material law -- a fixed b1 here
            // would clobber the long fundamental.
            // Fix plan T5.8 (MB-255, user ruling 2026-11-28 Q2): was 0.15. The
            // smallest b3 on a 0.005 grid that keeps every tom-depth contract
            // green; below it the floor tom's 0.01 b3 nudge moves decay60 by
            // more than 10 % (0.095: ratio 0.89996, bar 0.90). Measured
            // drum heads ring longer still at 500 Hz (Fletcher & Rossing,
            // Table 18.8); the f^2 law here stays a perceptual choice (T6.10).
            authoredB3 = 0.10;
            // Phase 8D coupling: off by default, seed values for tom shell.
            cfg.secondarySize     = 0.5f;
            cfg.secondaryMaterial = 0.4f;
            // Phase 8E: toms are the canonical "kerthump" case -- velocity-
            // dependent pitch glide (Marogna, Avanzini & Bank, DAFx-10; see
            // PadConfig::tensionModAmt). Tom-depth
            // Fix A.2: lowered 1.0 -> 0.25 so the tension energy-follower (which
            // drifts the pitch UP as modal energy rises) no longer fights the
            // downward ToneShaper pitch glide added per-pad in apply().
            cfg.tensionModAmt     = 0.25f;
            break;

        case DrumTemplate::Hat:
            cfg.exciterType = ExciterType::NoiseBurst;
            cfg.bodyModel   = BodyModelType::NoiseBody;
            cfg.material       = 0.9f;
            cfg.size           = 0.15f;
            cfg.decay          = 0.1f;
            cfg.strikePosition = 0.3f;
            cfg.level          = 0.8f;
            // NoiseBurstDuration = 3ms -> (3-2)/13 = 0.076923...
            cfg.noiseBurstDuration = static_cast<float>((3.0 - 2.0) / 13.0);
            // Phase 7.1: noise-dominated; click provides stick attack.
            cfg.noiseLayerMix        = 0.95f;
            cfg.noiseLayerCutoff     = 0.88f;
            cfg.noiseLayerResonance  = 0.2f;
            cfg.noiseLayerDecay      = 0.15f;
            cfg.noiseLayerColor      = 0.95f;  // very bright violet
            cfg.clickLayerMix        = 0.55f;
            cfg.clickLayerContactMs  = 0.05f;  // very short tick
            cfg.clickLayerBrightness = 0.9f;
            // Phase 8C: hi-hat is open-air -- no air-loading, modest scatter.
            cfg.airLoading  = 0.0f;
            cfg.modeScatter = 0.10f;
            // Fix plan T4.11 (MB-213, user ruling 2026-11-25 (C)): the Dense
            // cloud, f0 = 250 x 0.1^0.15 = 177 Hz, 64 modes under 19 kHz.
            cfg.noiseCloud  = 1.0f;
            break;

        case DrumTemplate::Cymbal:
            // Crash-cymbal redesign (CRASH-REDESIGN-PLAN.md). A crash is a thin
            // free-edge plate driven into a nonlinear (wave-turbulence) regime:
            //   * a dense inharmonic mode cloud (stretch + heavy scatter break
            //     the tuned-plate symmetry so the tail reads as wash, not pitch),
            //   * frequency-dependent decay -- the lowest modes ring for seconds
            //     while the top octave dies in ~0.5 s (explicit b1/b3 law), and
            //   * a delayed-HF "bloom" (energy cascades up after the strike),
            //     driven downstream by NonlinearCoupling (the bloom is gated on
            //     coupling > 0, so it activates here and stays off for hats/toms).
            cfg.exciterType = ExciterType::NoiseBurst;
            cfg.bodyModel   = BodyModelType::NoiseBody;
            cfg.material       = 0.95f;
            cfg.size           = 0.3f;
            cfg.decay          = 0.8f;
            // Fix plan T4.11 (user ruling 2026-11-25 (C)): 1.0, the free-plate
            // strike law at rho = 0.95 (near the edge, as a crash is struck),
            // which keeps the Dense cloud's wash and its dark-through-tail
            // decay (Crash AC-1 / AC-3).
            cfg.strikePosition = 1.0f;
            cfg.level          = 0.8f;
            // NoiseBurstDuration = 10ms -> (10-2)/13 = 0.615385...
            cfg.noiseBurstDuration = static_cast<float>((10.0 - 2.0) / 13.0);
            // Metallic inharmonic cloud: 1.9x stretch + heavy scatter so the 32+
            // plate modes fuse into a dense wash instead of a resolvable chime.
            // norm of [0.5,2.0] -> 1.9x: bank stretch 0.6, the warp this pad
            // had at 1.4x before Mode Stretch 1.0 became neutral (fix plan
            // T4.5, user ruling 2026-11-26).
            cfg.modeStretch = static_cast<float>((1.9 - 0.5) / 1.5);
            // Neutral (fix plan T4.8, user ruling 2026-11-25, option A): the old
            // 0.55 was authored for the amplitude tilt; as a per-mode decay tilt
            // it cut the wash below Crash AC-1 / AC-3's bars.
            cfg.decaySkew   = 0.5f;
            cfg.modeInjectAmount  = 0.0f;   // NO harmonic drone (a crash has no pitch)
            cfg.nonlinearCoupling = 0.35f;  // crash bloom (velocity-sensitive)
            // Frequency-dependent damping (the crash's dark-through-tail decay).
            // The lowest modes ring for SECONDS -- that long low ring IS the
            // wash (Rossing; FEM crash studies measure LF T60 up to ~8 s). The
            // top octave dies in ~0.5 s via the f^2 term. This long low ring is
            // also what keeps the voice above the pool's -60 dBFS auto-release
            // floor for the full tail instead of being cut at ~1.5 s.
            //   b1 = 0.2 + 0.020*49.8 ~ 1.2 s^-1  -> T60 ~ 5.8 s (5.77 s at the
            //                                        Dense cloud's 125.3 Hz
            //                                        fundamental, fix plan T4.11)
            //   b3 = 8.0e-5 * 1e-3 s              -> 15 kHz decayRate ~ 19 s^-1
            //                                        -> top-octave T60 ~ 0.36 s
            // b3 is tuned up (vs the naive 6e-5) because a slightly faster HF
            // roll-off makes the tail DENSER-sounding / less tonal: a small set
            // of surviving mid modes reinforces a pitch, whereas rolling them
            // off sooner leaves the broadband wash in charge (lower tail pitch
            // salience -- AC-4).
            authoredB1 = 0.020;
            authoredB3 = 0.00008;
            // Phase 7.1: sustained shimmer noise, short stick click.
            cfg.noiseLayerMix        = 0.95f;
            cfg.noiseLayerCutoff     = 0.82f;
            cfg.noiseLayerResonance  = 0.3f;
            cfg.noiseLayerDecay      = 0.95f;  // long sizzle wash (~1.6 s)
            cfg.noiseLayerColor      = 0.9f;
            // Make the bloomed wash the dominant tail so its dark->bright cutoff
            // sweep shapes the COMPOSITE brightness (a crash IS mostly wash --
            // SOS "HP-noise tail"): darkens the onset, brings HF up over the
            // first ~50 ms, then darkens through the tail. Like the snare wire
            // gain, mix + the -18 dBFS ceiling alone can't reach wash level.
            cfg.noiseLayerGain       = 3.5f;
            // Darker, quieter stick click so the onset is not a bright tick that
            // pins the HF maximum at t=0 (defeats the bloom).
            cfg.clickLayerMix        = 0.30f;
            cfg.clickLayerContactMs  = 0.15f;
            cfg.clickLayerBrightness = 0.45f;
            // Phase 8C: open-air cymbal; heavy scatter for a dense inharmonic
            // cloud (breaks the tuned-plate pitch salience -> wash, not tone).
            cfg.airLoading  = 0.0f;
            cfg.modeScatter = 0.35f;
            // Fix plan T4.11 (MB-213, user ruling 2026-11-25 (C)): the Dense
            // cloud, f0 = 250 x 0.1^0.3 = 125.3 Hz, 62 modes under 19 kHz.
            cfg.noiseCloud  = 1.0f;
            break;

        case DrumTemplate::Perc:
            cfg.exciterType = ExciterType::Mallet;
            cfg.bodyModel   = BodyModelType::Plate;
            cfg.material       = 0.7f;
            cfg.size           = 0.3f;
            cfg.decay          = 0.3f;
            cfg.strikePosition = 0.3f;
            cfg.level          = 0.8f;
            // Phase 7.1: prominent click + moderate noise body.
            cfg.noiseLayerMix        = 0.55f;
            cfg.noiseLayerCutoff     = 0.55f;
            cfg.noiseLayerResonance  = 0.25f;
            cfg.noiseLayerDecay      = 0.2f;
            cfg.noiseLayerColor      = 0.6f;
            cfg.clickLayerMix        = 0.75f;
            cfg.clickLayerContactMs  = 0.2f;
            cfg.clickLayerBrightness = 0.65f;
            // Phase 8C: wood-block style perc, light loading.
            cfg.airLoading  = 0.4f;
            cfg.modeScatter = 0.15f;
            break;

        case DrumTemplate::Clap:
            // Hand-clap (HAND-CLAP-PLAN). A clap is NOT a struck resonant body:
            // it is a multi-burst broadband noise flam + a diffuse room tail.
            //   * ClapExciter fires 4 bandpassed noise bursts (~10 ms apart) ->
            //     the "several hands not quite in sync" attack.
            //   * NoiseBody (dense-mode wash) gives broadband colour. NoiseBody
            //     is 0.6*modalBank + noise with a FIXED modalMix=0.6 (see
            //     noise_body_mapper.h) and a modal fundamental f0 = 1500 *
            //     0.1^size (the Sparse cloud: the Dense 250 Hz law's strong
            //     141-500 Hz modes break the clap's bars, fix plan T4.11), so
            //     pitch salience is real -- it is killed here with
            //     HEAVY modeScatter + modeStretch (like Cymbal), NOT by relying
            //     on NoiseBody being pitch-free (it is not).
            //   * Short body decay + high damping so the modal ring dies fast and
            //     the 4 bursts stay resolvable (no smearing into one blob).
            //   * The parallel NoiseLayer supplies the ~200 ms diffuse tail (the
            //     808 "reverb"); its gain is tuned AGAINST burst resolvability
            //     (a loud smooth noise floor fills the inter-burst valleys).
            //   * clickLayer is a small, dark crack -- NOT a bright metallic tick.
            //   * No modeInject / coupling (a clap has no pitch and must not ring
            //     undamped).
            cfg.exciterType = ExciterType::Clap;
            cfg.bodyModel   = BodyModelType::NoiseBody;
            cfg.material       = 0.70f;   // moderate broadband brightness
            cfg.size           = 0.25f;
            cfg.decay          = 0.10f;   // short modal ring
            // Fix plan T4.11: 0.6 on the free-plate strike law (rho = 0.59);
            // at 0.3 the clap's centroid fell from velocity 0.25 to 0.5
            // (2095.5 -> 2088.5 Hz, CLAP velocity response); 0.6 reads
            // 2104.5 / 2106.4 / 2120.9 / 2160.4 Hz.
            cfg.strikePosition = 0.6f;
            cfg.level          = 0.8f;
            // Fast modal decay so the four bursts do not smear together.
            authoredB1 = 0.65;   // high flat damping (short T60)
            authoredB3 = 0.30;
            // Diffuse "room" tail: low-passed white noise, ~200 ms decay. Gain is
            // START value; the burst-resolvability test (test_clap_acceptance
            // test 1) and the tail-audibility test (test 4) TRADE OFF against
            // this -- tune together.
            cfg.noiseLayerMix        = 0.70f;
            cfg.noiseLayerCutoff     = 0.60f;  // parallel layer is LOWPASS (~1.6
                                               // kHz): tail sits under the burst
                                               // band and pulls the centroid down.
            cfg.noiseLayerResonance  = 0.20f;
            cfg.noiseLayerDecay      = 0.58f;  // ~300 ms tail
            cfg.noiseLayerColor      = 0.60f;  // white
            cfg.noiseLayerGain       = 1.01f;  // tail must be AUDIBLE (T60 gate);
                                               // burst valleys have ~5x margin, so
                                               // this stays resolvability-safe.
            // Was 2.20 before the T2.14 noise-layer calibration (membrum audit
            // MB-046): at White 0.6 / cutoff 0.6 / resonance 0.2 the layer's
            // standalone gain rose 0.1790 -> 0.3896 (x2.1759, +6.75 dB), which
            // made "CLAP multi-burst count" read 5 bursts. 1.01 = 2.20 / 2.1759
            // re-encodes the old tail level under the new calibration (user
            // ruling 2026-11-26, the one default-kit exception; factory kits
            // are retuned in T5.6-T5.13).
            // Small dark crack for the initial contact (not a bright ping).
            cfg.clickLayerMix        = 0.25f;
            cfg.clickLayerContactMs  = 0.15f;
            cfg.clickLayerBrightness = 0.50f;
            // PRIMARY anti-pitch levers (NoiseBody's modalMix is fixed at 0.6 and
            // is NOT a PadConfig field, so these + damping are the only controls):
            cfg.airLoading  = 0.0f;
            cfg.modeScatter = 0.35f;   // heavy scatter -> inharmonic cloud (Cymbal
                                       // uses 0.35 for exactly this reason).
            // Stretch the plate ratios off their tuned grid so no single
            // partial dominates: 1.9x, bank stretch 0.6, the warp this pad had
            // at 1.4x before Mode Stretch 1.0 became neutral (fix plan T4.5,
            // user ruling 2026-11-26).
            cfg.modeStretch = static_cast<float>((1.9 - 0.5) / 1.5);
            break;
    }

    // Apply size override for toms (FR-033)
    if (sizeOverride >= 0.0f) {
        cfg.size = sizeOverride;
    }

    // Per-GM-pad recipe (fix plan T5.8), before the damping conversion, which
    // reads the pad's final body, Size, Decay and Material.
    if (recipe != nullptr) {
        Detail::applyRecipe(cfg, *recipe, authoredB1, authoredB3);
    }

    // Default macros are neutral, so cfg is what the pad plays.
    const auto damping = Bodies::encodeLegacyBodyDamping(cfg, authoredB1, authoredB3);
    cfg.bodyDampingB1 = damping.b1;
    cfg.bodyDampingB3 = damping.b3;
}

// ---------------------------------------------------------------------------
// DefaultKit::apply -- Initialize all 32 pads with GM-inspired templates
// ---------------------------------------------------------------------------
// GM Drum Map (MIDI 36-67) -> Template assignment plus per-pad recipe
// (fix plan T5.8; a recipe sets only the fields that differ from the template):
//
// Pad  MIDI  GM Name              Template   Size   Recipe
//  0    36   Bass Drum 1          Kick       -      -
//  1    37   Side Stick           Perc       -      -
//  2    38   Acoustic Snare       Snare      -      -
//  3    39   Hand Clap            Clap       -      -
//  4    40   Electric Snare       Snare      -      smaller, tighter, brighter wires
//  5    41   Low Floor Tom        Tom        0.8    tom pass
//  6    42   Closed Hi-Hat        Hat        -      tighter body  (choke 1)
//  7    43   High Floor Tom       Tom        0.7    tom pass
//  8    44   Pedal Hi-Hat         Hat        -      darker, quieter, faster  (choke 1)
//  9    45   Low Tom              Tom        0.6    tom pass
// 10    46   Open Hi-Hat          Hat        -      long sizzle  (choke 1)
// 11    47   Low-Mid Tom          Tom        0.5    tom pass
// 12    48   Hi-Mid Tom           Tom        0.45   tom pass
// 13    49   Crash Cymbal 1       Cymbal     -      -
// 14    50   High Tom             Tom        0.4    tom pass
// 15    51   Ride Cymbal 1        Cymbal     -      Impulse ping, darker wash
// 16    52   Chinese Cymbal       Cymbal     -      larger, stretched
// 17    53   Ride Bell            Cymbal     -      Bell body, Impulse
// 18    54   Tambourine           Perc       -      NoiseBurst / NoiseBody
// 19    55   Splash Cymbal        Cymbal     -      small, short
// 20    56   Cowbell              Perc       -      Bell body, Impulse
// 21    57   Crash Cymbal 2       Cymbal     -      larger, darker
// 22    58   Vibraslap            Perc       -      NoiseBody rattle
// 23    59   Ride Cymbal 2        Cymbal     -      larger ride
// 24    60   Hi Bongo             Perc       -      Membrane, Impulse
// 25    61   Low Bongo            Perc       -      Membrane, Impulse
// 26    62   Mute Hi Conga        Perc       -      Membrane, muted
// 27    63   Open Hi Conga        Perc       -      Membrane
// 28    64   Low Conga            Perc       -      Membrane
// 29    65   High Timbale         Perc       -      Membrane, Impulse
// 30    66   Low Timbale          Perc       -      Membrane, Impulse
// 31    67   High Agogo           Perc       -      Bell body
// ---------------------------------------------------------------------------
inline void apply(std::array<PadConfig, kNumPads>& pads)
{
    // Per-pad template and size override table.
    // Index = pad index (0-31), corresponding to MIDI notes 36-67.
    struct PadSpec {
        DrumTemplate tmpl;
        float sizeOverride;  // -1.0 = use template default
    };

    static constexpr PadSpec kSpecs[kNumPads] = {
        {.tmpl = DrumTemplate::Kick,   .sizeOverride = -1.0f },  //  0: MIDI 36 Bass Drum 1
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  //  1: MIDI 37 Side Stick
        {.tmpl = DrumTemplate::Snare,  .sizeOverride = -1.0f },  //  2: MIDI 38 Acoustic Snare
        {.tmpl = DrumTemplate::Clap,   .sizeOverride = -1.0f },  //  3: MIDI 39 Hand Clap
        {.tmpl = DrumTemplate::Snare,  .sizeOverride = -1.0f },  //  4: MIDI 40 Electric Snare
        {.tmpl = DrumTemplate::Tom,    .sizeOverride =  0.8f },  //  5: MIDI 41 Low Floor Tom
        {.tmpl = DrumTemplate::Hat,    .sizeOverride = -1.0f },  //  6: MIDI 42 Closed Hi-Hat
        {.tmpl = DrumTemplate::Tom,    .sizeOverride =  0.7f },  //  7: MIDI 43 High Floor Tom
        {.tmpl = DrumTemplate::Hat,    .sizeOverride = -1.0f },  //  8: MIDI 44 Pedal Hi-Hat
        {.tmpl = DrumTemplate::Tom,    .sizeOverride =  0.6f },  //  9: MIDI 45 Low Tom
        {.tmpl = DrumTemplate::Hat,    .sizeOverride = -1.0f },  // 10: MIDI 46 Open Hi-Hat
        {.tmpl = DrumTemplate::Tom,    .sizeOverride =  0.5f },  // 11: MIDI 47 Low-Mid Tom
        {.tmpl = DrumTemplate::Tom,    .sizeOverride = 0.45f },  // 12: MIDI 48 Hi-Mid Tom
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 13: MIDI 49 Crash Cymbal 1
        {.tmpl = DrumTemplate::Tom,    .sizeOverride =  0.4f },  // 14: MIDI 50 High Tom
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 15: MIDI 51 Ride Cymbal 1
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 16: MIDI 52 Chinese Cymbal
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 17: MIDI 53 Ride Bell
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 18: MIDI 54 Tambourine
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 19: MIDI 55 Splash Cymbal
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 20: MIDI 56 Cowbell
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 21: MIDI 57 Crash Cymbal 2
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 22: MIDI 58 Vibraslap
        {.tmpl = DrumTemplate::Cymbal, .sizeOverride = -1.0f },  // 23: MIDI 59 Ride Cymbal 2
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 24: MIDI 60 Hi Bongo
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 25: MIDI 61 Low Bongo
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 26: MIDI 62 Mute Hi Conga
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 27: MIDI 63 Open Hi Conga
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 28: MIDI 64 Low Conga
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 29: MIDI 65 High Timbale
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 30: MIDI 66 Low Timbale
        {.tmpl = DrumTemplate::Perc,   .sizeOverride = -1.0f },  // 31: MIDI 67 High Agogo
    };

    // --- Per-GM-pad recipes (fix plan T5.8, MB-062 / MB-086) ---------------
    // Only the fields where a pad differs from its template. Pads 0, 1, 2 and
    // 13 and the toms play their templates (test_default_kit.cpp pins them),
    // pad 6 its template with a tighter body damping (T8.7); every other pad
    // of a shared template gets its own voice here.
    constexpr int kImpulse    = static_cast<int>(ExciterType::Impulse);
    constexpr int kNoiseBurst = static_cast<int>(ExciterType::NoiseBurst);
    constexpr int kMembrane   = static_cast<int>(BodyModelType::Membrane);
    constexpr int kBell       = static_cast<int>(BodyModelType::Bell);
    constexpr int kNoiseBody  = static_cast<int>(BodyModelType::NoiseBody);
    static constexpr PadRecipe kRecipes[kNumPads] = {
        {},  //  0: MIDI 36 Bass Drum 1 (template)
        {},  //  1: MIDI 37 Side Stick (template)
        {},  //  2: MIDI 38 Acoustic Snare (template)
        {},  //  3: MIDI 39 Hand Clap (template)
        // 4: MIDI 40 Electric Snare -- smaller, tighter, brighter wires.
        {.size = 0.35f, .decay = 0.10f, .noiseLayerCutoff = 0.88f, .noiseLayerColor = 0.85f,
         .clickLayerBrightness = 0.85f},
        {},  //  5: MIDI 41 Low Floor Tom (tom pass)
        // 6: MIDI 42 Closed Hi-Hat -- the template with a tighter body: b1 4.43
        // s^-1 against its derived 2.8 s^-1 (fix plan T8.7, user ruling
        // 2026-11-28 on the retirement fourth stop). Under the tail-relative
        // auto-release the closed hat's 8-hit decay read 0.965 s and the open /
        // closed ratio 2.984 against 3.0; at 4.43 s^-1 it reads 0.671 s and
        // 4.29 (four disjoint 8-hit sets 4.13-4.84).
        {.b1 = 0.085f},
        {},  //  7: MIDI 43 High Floor Tom (tom pass)
        // 8: MIDI 44 Pedal Hi-Hat -- a quieter, darker foot "chick"; b1 6.2 s^-1
        // against the closed hat's 4.43 s^-1, so its body stops faster.
        {.level = 0.65f, .noiseLayerCutoff = 0.68f, .noiseLayerDecay = 0.08f,
         .noiseLayerColor = 0.75f, .clickLayerBrightness = 0.5f, .b1 = 0.12f},
        {},  //  9: MIDI 45 Low Tom (tom pass)
        // 10: MIDI 46 Open Hi-Hat -- the long sizzle: b1 0.80 s^-1 (closed: the
        // derived 2.8 s^-1; Decay 0.9 alone would derive 0.45 s^-1, a 15 s ring
        // at the cloud's low modes that outlasts the 5 s silence bar of
        // test_kit_switch_infinite_ring.cpp); b3 3e-7 s lets the mid modes shimmer.
        {.decay = 0.9f, .level = 0.9f, .noiseLayerDecay = 0.9f, .b1 = 0.012f, .b3 = 0.0003f},
        {},  // 11: MIDI 47 Low-Mid Tom (tom pass)
        {},  // 12: MIDI 48 Hi-Mid Tom (tom pass)
        {},  // 13: MIDI 49 Crash Cymbal 1 (template)
        {},  // 14: MIDI 50 High Tom (tom pass)
        // 15: MIDI 51 Ride Cymbal 1 -- stick ping, little bloom, a darker wash and
        // a longer low ring than the crash (b1 0.80 s^-1 against 1.20 s^-1).
        {.exciter = kImpulse, .size = 0.22f, .nonlinearCoupling = 0.10f, .noiseLayerCutoff = 0.72f,
         .noiseLayerColor = 0.70f, .noiseLayerGain = 1.5f, .b1 = 0.012f},
        // 16: MIDI 52 Chinese Cymbal -- larger, trashier stretch.
        {.size = 0.38f, .modeStretch = 0.75f, .noiseLayerColor = 0.70f},
        // 17: MIDI 53 Ride Bell -- a bell body struck with a stick.
        {.exciter = kImpulse, .body = kBell, .material = 0.9f, .size = 0.25f},
        // 18: MIDI 54 Tambourine -- jingles: a noise-body shake.
        {.exciter = kNoiseBurst, .body = kNoiseBody, .material = 0.9f, .size = 0.12f,
         .noiseLayerMix = 0.8f, .noiseLayerCutoff = 0.85f},
        // 19: MIDI 55 Splash Cymbal -- small and short.
        {.size = 0.18f, .decay = 0.45f, .noiseLayerDecay = 0.70f},
        // 20: MIDI 56 Cowbell.
        {.exciter = kImpulse, .body = kBell, .material = 0.8f, .size = 0.35f, .decay = 0.25f},
        // 21: MIDI 57 Crash Cymbal 2 -- larger and darker than crash 1.
        {.size = 0.40f, .noiseLayerCutoff = 0.76f},
        // 22: MIDI 58 Vibraslap -- a rattling noise body.
        {.body = kNoiseBody, .nonlinearCoupling = 0.3f, .noiseLayerDecay = 0.6f},
        // 23: MIDI 59 Ride Cymbal 2 -- a larger ride.
        {.exciter = kImpulse, .size = 0.26f, .nonlinearCoupling = 0.10f, .noiseLayerCutoff = 0.66f,
         .noiseLayerColor = 0.60f, .noiseLayerGain = 1.5f, .b1 = 0.012f},
        // 24 / 25: MIDI 60 / 61 Bongos -- small heads struck by hand.
        {.exciter = kImpulse, .body = kMembrane, .size = 0.30f, .strikePosition = 0.6f},
        {.exciter = kImpulse, .body = kMembrane, .size = 0.36f, .strikePosition = 0.6f},
        // 26 / 27 / 28: MIDI 62 / 63 / 64 Congas -- muted, open, low.
        {.body = kMembrane, .size = 0.45f, .decay = 0.12f},
        {.body = kMembrane, .size = 0.42f, .decay = 0.40f},
        {.body = kMembrane, .size = 0.52f, .decay = 0.45f},
        // 29 / 30: MIDI 65 / 66 Timbales -- bright shallow metal-shell heads struck
        // with a stick.
        {.exciter = kImpulse, .body = kMembrane, .material = 0.75f, .size = 0.33f,
         .clickLayerMix = 0.8f},
        {.exciter = kImpulse, .body = kMembrane, .material = 0.75f, .size = 0.40f,
         .clickLayerMix = 0.8f},
        // 31: MIDI 67 High Agogo.
        {.body = kBell, .size = 0.28f},
    };

    for (int i = 0; i < kNumPads; ++i) {
        applyTemplate(pads[i], kSpecs[i].tmpl, kSpecs[i].sizeOverride, &kRecipes[i]);
    }

    // --- Tom depth pass (fixes thin/toy toms) ---------------------------------
    // The pitch-env start/end are ABSOLUTE log-Hz norms, so they cannot live in
    // the shared Tom template (all six toms would get one pitch). Set them here,
    // per pad, keyed to each tom's size-derived natural fundamental.
    //
    // Fix A.1 -- downward "tonk" glide via the ToneShaper pitch envelope. END ==
    // the pad's natural size-derived f0 (500 * 0.1^size) so the SUSTAINED pitch
    // equals the membrane's natural fundamental (no up-tuning); START sits a few
    // % above so the whole modal bank glides DOWN onto f0. Encoding matches the
    // Kick: norm = log(Hz / 20) / log(100)  (20 Hz -> 0, 2000 Hz -> 1).
    // Fix D -- bigger tom = louder/weightier, to counteract the per-voice peak
    // normalizer that otherwise makes the floor tom the QUIETEST body of the row.
    {
        // Pad indices 5,7,9,11,12,14 = MIDI 41,43,45,47,48,50 (sizes 0.8..0.4).
        constexpr int   tomPad[6]   = {5, 7, 9, 11, 12, 14};
        // Natural f0 = 500 * 0.1^size for size {0.8,0.7,0.6,0.5,0.45,0.4}:
        constexpr float tomEndHz[6] = {79.24f, 99.76f, 125.59f, 158.11f, 177.42f, 199.05f};
        // Start = f0 * (1 + glide%), graded +10% (floor) down to +4% (high):
        constexpr float tomStartHz[6] = {87.16f, 108.74f, 135.64f, 167.60f, 186.29f, 207.01f};
        // Glide time normalized (ms / 500): 250,220,190,160,140,120 ms.
        constexpr float tomTimeN[6] = {0.50f, 0.44f, 0.38f, 0.32f, 0.28f, 0.24f};
        // Fix D: floor tom loudest, high tom quietest (all <= 0.95 for softClip
        // headroom -- the voice ends in a softClip and > 1 risks clipping).
        constexpr float tomLevel[6] = {0.95f, 0.88f, 0.82f, 0.76f, 0.71f, 0.67f};
        auto toLogNorm = [](float hz) {
            return (std::log(hz / 20.0f) / std::log(100.0f));
        };
        for (int i = 0; i < 6; ++i) {
            PadConfig& c = pads[static_cast<std::size_t>(tomPad[i])];
            c.tsPitchEnvStart = toLogNorm(tomStartHz[i]);
            c.tsPitchEnvEnd   = toLogNorm(tomEndHz[i]);
            c.tsPitchEnvTime  = tomTimeN[i];   // enables isPitchEnvActive()
            c.tsPitchEnvCurve = 0.0f;          // 0 = exponential settle
            c.level           = tomLevel[i];   // Fix D
        }
    }

    // FR-032: Hat pads in choke group 1
    // Pad 6 = MIDI 42 (Closed Hi-Hat)
    // Pad 8 = MIDI 44 (Pedal Hi-Hat)
    // Pad 10 = MIDI 46 (Open Hi-Hat)
    pads[6].chokeGroup  = 1;
    pads[8].chokeGroup  = 1;
    pads[10].chokeGroup = 1;
}

} // namespace DefaultKit
} // namespace Membrum
