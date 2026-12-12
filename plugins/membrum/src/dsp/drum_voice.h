#pragma once

// ==============================================================================
// DrumVoice -- Phase 2 refactored single drum voice
// ==============================================================================
// Signal path (the chain processBlockFast runs; processBlockSlow runs the same
// chain per sample):
//   exciter + click layer (the click layer's output x ClickLayer::
//   standaloneGain() (kStandaloneOutputGain x brightness gain): half amplitude
//   (clickDriveGain_) into the excitation, full amplitude into the output
//   sum) -> BodyBank -> optional secondary shell bank (feedforward,
//   mixed in additively) -> + noise layer (standaloneGain() x noiseLayerGain_
//   x wireGainMod_) + click layer (direct) -> ModeInject -> NonlinearCoupling
//   -> ToneShaper (Drive -> Wavefolder -> DCBlocker -> SVF with the filter
//   envelope) -> x amp envelope x level -> Krate::DSP::hardClip.
//   NonlinearCoupling runs BEFORE the ToneShaper.
// There are three renderers: processBlockFast (every exciter but Feedback),
// processBlockSlow (the Feedback exciter, which needs the body's output per
// sample, and a held Friction bow's held stage, T6.11) and
// processBlockHeldBow, which renders a held bow's open-loop strike on the
// fast path and its held stage on the slow path.
//
// Phase 2.A default configuration (Impulse + Membrane + bypassed tone shaper +
// bypassed unnatural zone) is bit-identical to Phase 1's inline
// ImpactExciter + ModalResonatorBank path (FR-007, FR-031, FR-095).
//
// Phase 7 adds the Tone Shaper chain and the control-plane Pitch Envelope.
// The pitch envelope, tension, Material Morph and the wire follower are
// refreshed on a fixed voice-time grid of controlGridSamples() samples
// (kControlGridSamples = 32 at 48 kHz, scaled with the sample rate; T1.11),
// independent of the host block size; each grid point retunes the body's
// fundamental (ModalResonatorBank::retuneModes or WaveguideString::
// setFrequency) with the current pitch Hz.
// Chain order is per research.md §8 (Buchla west-coast flow).
// ==============================================================================

#include "body_bank.h"
#include "bodies/bell_mapper.h"
#include "bodies/membrane_mapper.h"
#include "bodies/natural_fundamental.h"
#include "bodies/noise_body_mapper.h"
#include "bodies/plate_mapper.h"
#include "bodies/shell_mapper.h"
#include "bodies/shell_modes.h"
#include "bodies/string_mapper.h"
#include "body_model_type.h"
#include "click_layer.h"
#include "exciter_bank.h"
#include "exciter_type.h"
#include "hit_seed.h"
#include "noise_layer.h"
#include "pad_config.h"
#include "tone_shaper.h"
#include "unnatural/unnatural_zone.h"
#include "voice_common_params.h"

#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/processors/modal_resonator_bank.h>
#include <krate/dsp/processors/waveguide_string.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <numbers>
#include <type_traits>

namespace Membrum {


/// Strike-normalisation output gains of one note: the primary body bank and
/// the secondary (shell) bank. Measured by DrumVoice's probe; VoicePool keeps
/// one per pad (StrikeNormTable) and supplies it at note-on.
/// refEnergy (fix plan T4.14) is the same probe's reference for tension
/// modulation: the largest modal amplitude^2 the body bank holds for 5 ms
/// during a full-velocity strike (T2.23, MB-223), 0 = not measured (String
/// body, Feedback exciter).
/// levelCurve (fix plan T4.13, MB-229, user ruling 2026-11-26) is the
/// measured strike level of an Impulse or Mallet pad on the velocity grid
/// v_k = (k + 1) / kStrikeLevelSteps: levelCurve[k] = sqrt(ampSq(v_k) /
/// ampSq(1)), ampSq(v) the amplitude^2 the body holds in the strike probe at
/// velocity v (the quantity of refEnergy). 0 = not measured.
/// resonance (fix plan T3.4, MB-262, user ruling (A) 2026-11-26) is the
/// tone shaper's resonance make-up: one gain after its SVF
/// (ToneShaper::setResonanceMakeup) that brings the strike's peak through the
/// pad's filter back to its peak through the same filter at Butterworth Q
/// (resonance 0), measured at the trimmed body level. 1 = no make-up (filter
/// bypassed, resonance 0, String body).
inline constexpr int kStrikeLevelSteps = 8;
using StrikeLevelCurve = std::array<float, kStrikeLevelSteps>;

struct StrikeNormGains
{
    float            body      = 1.0f;
    float            shell     = 1.0f;
    float            refEnergy = 0.0f;
    StrikeLevelCurve levelCurve{};
    float            resonance = 1.0f;
};

/// Fix plan T4.39: what a strike-norm measurement at DrumVoice::
/// kLevelReferenceRate (48 kHz) hands a measurement of the same configuration
/// at another rate (DrumVoice::setReferenceRateLevels): the level factor and
/// the strike-level curve (ratios), the per-configuration body gain and the
/// shell gain (played at the bank's rate law, x 48 kHz / fs) and the
/// resonance make-up (a ratio). A gain or make-up of 0 is measured at the
/// other rate instead.
struct RateReferenceLevels
{
    float            levelFactor = 1.0f;
    StrikeLevelCurve levelCurve{};
    float            configGain  = 0.0f;
    float            shellGain   = 0.0f;
    float            resonance   = 0.0f;
};

class DrumVoice
{
public:
    DrumVoice() = default;

    /// Phase 8A.5 / T1.10: release decay rate (s^-1) the modal bank adds to
    /// every mode's damping law on noteOff, so the body finishes through its
    /// own law (STK Modal::damp() idiom). 132.5 s^-1 = -ln(0.997) x 44100,
    /// the former per-sample 0.997 radius scale at 44.1 kHz: an extra T60 of
    /// ln(1000) / 132.5 = 52 ms. It is a rate in seconds, so the release
    /// takes the same time at every sample rate (MB-012), and the bank keeps
    /// it through every retune (MB-269).
    static constexpr float kNoteOffReleaseRate = 132.5f;

    /// Stronger release rate (s^-1) for VoicePool's fast-release (choke /
    /// steal) path, where the voice must fade within ~5 ms to keep the
    /// residual click below -30 dBFS. 5637 s^-1 = -ln(0.88) x 44100 (the
    /// former 0.88 per-sample scale at 44.1 kHz): an extra T60 of 1.2 ms at
    /// every sample rate, so the bank is essentially silent by the time the
    /// fast-release ramp hits its 1e-6 floor.
    static constexpr float kFastReleaseRate = 5637.0f;

    /// Audit N-1: per-voice body STRIKE-peak budget, the -6 dBFS field-standard
    /// per-element peak: drums have a 15-20 dB crest factor, so the transient
    /// PEAK must sit near the top for the RMS to land at a musical ~-18 to
    /// -24 dBFS; a -12 dBFS peak budget left the body ~15 dB too quiet. (Was
    /// 0.25 / -12 dBFS, an impulse-peak budget mis-applied as a strike budget.)
    ///
    /// Fix plan T4.25 (MB-218), user ruling 2026-11-25: the budget is a
    /// REFERENCE and a CEILING, no longer a per-configuration target. Each
    /// modal body (Membrane, Plate, Shell, Bell, NoiseBody) has one reference
    /// scale per exciter type, kBodyHeadroom / refPeak, where refPeak is the
    /// peak of that exciter's reference strike (velocity 1, its default
    /// settings, the pad-default click) on the body at the reference
    /// configuration (measureReferenceGains: Size 0.5, Strike Position 0.3,
    /// Material 0.5, Decay 0.3, derived damping, the pad-default air
    /// loading), measured once per sample rate (sharedReferenceGains).
    /// Against that fixed scale the BODY's configuration moves the level as
    /// it does in a struck body: Size, Strike Position, Material and damping
    /// set the per-mode gains from the mode shapes at the strike point under
    /// one output scale (K. van den Doel & D. K. Pai, "Synthesis of Shape
    /// Dependent Sounds with Physical Modeling", ICAD 1996; N. H. Fletcher &
    /// T. D. Rossing, The Physics of Musical Instruments, 2nd ed., 1998,
    /// ch. 18). The reference configuration itself strikes at this budget,
    /// with every exciter. A hot configuration is capped at kBodyHeadroom x
    /// kStrikeCeiling.
    ///
    /// A note's gain is its per-configuration gain (the note's own strike
    /// trimmed to this budget, as before) times the body's level factor
    /// (strikeLevelFactor): how much louder or quieter the configured body
    /// answers its exciter type's reference strike than the reference
    /// configuration does. How the body is struck therefore stays
    /// level-neutral, as it was: the exciter's settings, the click, and an
    /// FMImpulse note's velocity (it still peaks in proportion to its
    /// velocity, T1.18 / MB-260; FM Ratio steps do not jump the level,
    /// MB-261). The scale is per exciter type because the exciters' raw
    /// outputs are not on one scale: a Friction bow drives the reference
    /// Membrane about 60 dB below an Impulse strike (under one Impulse scale
    /// the default Friction voice peaked at 0.00047), and a soft Impulse
    /// barely reaches the modes of a hi-hat body that its own noise burst
    /// drives (with the Impulse as every body's reference strike the default
    /// open hat fell silent).
    ///
    /// The strike position's contact stiffness (contactStiffnessFor, MB-249)
    /// is part of how the body is struck, so it is level-neutral too. That
    /// law shortens the Impulse / Mallet contact toward the rim at a constant
    /// impulse, so the force peak rises there, as A. Wagner measured (KTH MSc
    /// thesis 2006, Fig. 4.6: about 98 N at the centre, about 162 N at the
    /// Rim position of a 14-inch head, forte stroke). The SOUND of the same
    /// strokes falls: Fig. 4.8 shows its peak amplitude at about 0.72
    /// (Center), 0.5 (Off-Center), 0.4 (Two Third) and 0.22 (Rim, 16.5 cm of
    /// 17.8 cm), about 10 dB from centre to rim (values read from the
    /// figures), because the modes a rim stroke feeds radiate poorly. The
    /// engine has no radiation model, so with the contact law inside the
    /// level the higher force peak cancelled the drop the mode shapes give
    /// (rim 0.9 against centre 0.1 on a Size 0.6 Membrane: 0.85 dB in peak).
    /// The reference strike uses the body's reference contact, so the contact
    /// law moves the timbre and the contact time, and the mode shapes move
    /// the level.
    ///
    /// The String waveguide keeps its per-configuration normalisation to this
    /// budget (T2.11, probeStringStrikePeak), and so does the secondary shell
    /// bank. Final loudness is still master gain + per-pad Level; the main-bus
    /// -1 dBTP true-peak limiter owns the N-voice coincident sum.
    static constexpr float kBodyHeadroom = 0.5f;  // -6 dBFS strike-peak budget

    /// Fix plan T4.25 (MB-218): the strike ceiling relative to kBodyHeadroom.
    /// A modal body's velocity-1 strike peaks at most kBodyHeadroom x 1.6 =
    /// 0.8 (-1.9 dBFS), under the per-voice hardClip rail (1.0). A design
    /// value (headroom), not a physical constant: no published source.
    static constexpr float kStrikeCeiling = 1.6f;

    /// Fix plan T4.19 (MB-256): the secondary shell's largest f^2 damping
    /// coefficient (s, f in Hz), reached at Shell Material 0; the shell's b3
    /// is (1 - Shell Material) x this. The magnitude keeps the previous
    /// maximum and is a design value with no published source. The direction
    /// (metal has a lower f^2 coefficient than wood) is from A. Sterling,
    /// N. Rewkowski, R. L. Klatzky, M. C. Lin, IEEE TVCG 2019, Table 1
    /// (steel wrench alpha2 6.9e-8 against wood block 1.3e-7), and Fletcher &
    /// Rossing, The Physics of Musical Instruments, 2nd ed., sec. 2.13.
    static constexpr float kShellMaxB3 = 1.0e-5f;

    /// Fix plan T4.19 (MB-207): measured snare shell/head ratio, 415 Hz /
    /// 183 Hz: bare-shell (4,0) mode against the complete drum's (0,1) mode,
    /// T. D. Rossing, "Acoustics of drums", Physics Today 45(3) 40-47, 1992.
    /// The figures are as the audit's research report quotes them; one audit
    /// verifier could not open the PDF to re-check them. The secondary
    /// shell's beam mode 1 sits at this ratio x the head f0 at Shell Size 0.5.
    static constexpr float kRossingShellHeadRatio = 2.268f;

    // Fix plan T2.16 (MB-045): ModeInject scales its series' worst-case peak
    // to this same budget (it is added after the normalised body).
    static_assert(ModeInject::kTargetPeak == kBodyHeadroom,
                  "ModeInject::kTargetPeak must equal DrumVoice::kBodyHeadroom");

    /// Fix plan T4.14 (MB-222, MB-223): tension-modulation depth. The pitch
    /// factor is `min(sqrt(1 + knob * this * E_norm), kTensionPitchModMax)`,
    /// where E_norm is the bank's modal amplitude^2 (getModalAmplitudeSq)
    /// divided by the largest value it holds for 5 ms in the full-velocity
    /// strike probe of the same configuration (strikeRefEnergy_; T2.23,
    /// MB-223), read on the control grid with no follower. Sources: the
    /// quasistatic tension rise is linear in the
    /// membrane energy (Marogna, Avanzini & Bank, "Energy based synthesis of
    /// tension modulation in membranes", DAFx-10, eq. 20), and an ideal
    /// membrane's mode frequency goes as sqrt(T) (f_mn = j_mn / (2 pi a)
    /// sqrt(T / sigma); Fletcher & Rossing, The Physics of Musical
    /// Instruments, 2nd ed., ch. 18), so f / f0 = sqrt(T / T0) = sqrt(1 + c E).
    /// The value is 2^(1.5 / 6) - 1: a full-knob, full-velocity strike glides
    /// +1.5 semitones at its held energy, the existing design target of ~1-2
    /// semitones (pinned by "Phase 8E: Tom tension modulation drifts pitch vs
    /// velocity", 1.0-2.5 semitones). No published value exists for a drum
    /// knob. Simplification: MAB eq. 20 predicts more glide for a looser or
    /// larger head at equal energy, but Membrum's Size knob carries no rest
    /// tension or radius, so neither Size nor tension scales the depth.
    static constexpr float kTensionRatioAtFullStrike = 0.1892f;

    /// Fix plan T4.24 (MB-235): the same energy-driven glide on the Plate and
    /// NoiseBody bodies (the flat gong and the noise metal), at a depth of
    /// 2^(3 / 6) - 1: a full-knob, full-velocity strike starts 3 semitones
    /// above the natural pitch and glides DOWN to it as the energy decays.
    /// Source: Chaigne, Touze & Thomas, "Nonlinear vibrations and chaos in
    /// gongs and cymbals", Acoust. Sci. & Tech. 26(5), 2005, sec. 4.1: large
    /// flat-centred Chinese opera gongs show "a downward glide in pitch by as
    /// much as three semitones" (hardening, cubic nonlinearity). The upward
    /// glide of small curved gongs (softening) is not modelled (user ruling
    /// 2026-11-27). Same driver and law as the Membrane: sqrt(1 + c E_norm),
    /// so E_norm = 1 gives sqrt(1.4142) = 1.1892, under kTensionPitchModMax.
    static constexpr float kGongGlideRatioAtFullStrike = 0.4142f;

    /// Fix plan T4.24: the full-knob glide depth of a body, 0 where the body
    /// has no energy-driven glide (Shell, Bell, String). One place, so the
    /// note start, the render and the resonance probe cannot diverge.
    [[nodiscard]] static constexpr float energyGlideDepth(BodyModelType body) noexcept
    {
        switch (body)
        {
        case BodyModelType::Membrane:  return kTensionRatioAtFullStrike;
        case BodyModelType::Plate:
        case BodyModelType::NoiseBody: return kGongGlideRatioAtFullStrike;
        default:                       return 0.0f;
        }
    }

    /// Audit N-1 / fix plan T2.12: the energy scale of the fallback driver,
    /// used only where no strike reference is measured (the Feedback exciter,
    /// whose closed loop sustains energy its open-loop strike probe does not
    /// represent): `1 + knob * this * energyEnv_`, with energyEnv_ the 20 ms
    /// follower on the modal amplitude^2, read at the 44.1 kHz calibration
    /// rate. Calibrated so a full-knob hard hit glides ~1-2 semitones.
    static constexpr float kTensionFallbackEnergyScale = 3.3e-5f;

    /// Fix plan T2.12 (MB-033, MB-171): kTensionFallbackEnergyScale was
    /// calibrated at 44.1 kHz. The bank adds `gain * excitation` every sample
    /// with no 1/sr factor and the exciters' pulses last a fixed time, so the
    /// modal energy of one strike grows with the square of the sample rate.
    /// prepare() derives energyRateNorm_ = (kTensionCalibrationRate / sr)^2,
    /// which maps the energy reading back to the calibration rate. (The
    /// normalised driver needs no such factor: E_norm is a ratio of two
    /// readings at the same rate.)
    static constexpr double kTensionCalibrationRate = 44100.0;

    /// Audit N-1: ceiling on the tension pitch-glide factor (+3.01 semitones),
    /// a safety rail against runaway energy, not a property of the membrane.
    /// Fix plan T4.23 (MB-224): no source states a saturation. Marogna,
    /// Avanzini & Bank (DAFx-10) keep the quasistatic tension linear in the
    /// energy (eq. 20) and validate it up to 20 m/s strikes; the curvature
    /// comes from f ~ sqrt(T) alone. Measured tom glides exceed this rail: a
    /// 7x12" tom's fundamental chirp spans 100-200 Hz at a hard hit (Kirby &
    /// Sandler, DAFx-20, Fig. 7). The rail is not reached in use: on the
    /// generic tom at sizes 0.2-1.0 (and 0.5 at 96 kHz), a full-knob,
    /// full-velocity Mallet, Impulse or Friction strike peaks at +1.29 to
    /// +1.49 semitones and the Feedback fallback at most +0.91 (T4.23
    /// measurement). "Phase 8E: tension glide has no flat plateau while modal
    /// energy falls (MB-224)" pins that no plateau forms.
    static constexpr float kTensionPitchModMax = 1.19f;  // ~+3 semitones

    /// T1.11 (MB-008, MB-026, MB-151, MB-159, MB-237): the pitch envelope,
    /// tension glide, Material Morph and the wire-coupling energy follower run
    /// on a fixed grid of voice time: a control step at every tick of the
    /// voice's ControlClock (controlClock_), whatever the host block
    /// size. Each step that retunes the modal bank snaps its coefficients, so
    /// the bank's per-call smoothing never turns the sweep into a lag of
    /// 2 ms x host block. 32 samples at 48 kHz (0.67 ms), the decimation
    /// Marogna, Avanzini & Bank use for tension modulation (DAFx-10).
    ///
    /// Fix plan T4.39: the grid is that length of TIME at every rate
    /// (controlGridSamples(): kControlGridSamples x fs / 48 kHz, rounded; 29 at
    /// 44.1 kHz, 64 at 96 kHz). A grid of 32 samples at every rate stepped a
    /// pitch sweep twice as often at 96 kHz, and the modal ring of a swept
    /// pad came out different: Experimental FX Kit 50 (Plate, 240 -> 80 Hz)
    /// read 4.8 dB less in its 1 kHz octave at 96 kHz than at 48 kHz, and
    /// 0.06 dB with a 64-sample grid there.
    static constexpr int kControlGridSamples = 32;
    static constexpr double kControlGridReferenceRate = 48000.0;

    /// T4.39: the control grid in samples at this voice's rate (block-rate
    /// T3.13: the interval of the voice's ControlClock).
    [[nodiscard]] int controlGridSamples() const noexcept
    {
        return static_cast<int>(controlClock_.interval());
    }

    /// T1.13 (MB-052): the voice's auto-release. Once the voice output (after
    /// level, before pan: what VoicePool used to measure) has stayed below
    /// the quiet threshold (T8.7 below) for kAutoReleaseHoldMs, the voice
    /// calls noteOff() at the next point of the controlGridSamples() grid, but
    /// never before kAutoReleaseGraceMs of voice time. The pool used to test
    /// the peak of each host block, so the release depended on the buffer
    /// size and a 1-sample host released every hit during its attack. The
    /// hold is the low end of the 20-50 ms range (user ruling 2026-11-24):
    /// 50 ms delayed the release of long tails, such as Orchestral pad 23,
    /// past their -80 dBFS window in test_kit_switch_infinite_ring.cpp.
    /// Fix plan T4.38 (Q5, user ruling 2026-11-27): every hit is released at
    /// the same depth below its own level. At -60 dBFS absolute a soft hit
    /// (Mallet at velocity 30 peaks near -56 dBFS) was released 30-110 ms
    /// into its tail and kept only the start of its pitch sweep, so it read
    /// brighter than the hard hit.
    /// Fix plan T8.7 (retirement ruling "T8.5 -> T8.7", user 2026-11-28,
    /// option (A), peak-sample law): an output sample counts as quiet while
    /// it is kAutoReleaseBelowTail under the tail's own peak sample, the
    /// largest |output| since the note-on or, for a note that held a sustain
    /// (isSustainHeld), since its MIDI note-off. T4.38 scaled an absolute
    /// -60 dBFS by velocity times the strike level, so a pad's Level, filter
    /// and layers moved its tail against the threshold: 76 of the factory
    /// pads were cut 30-50 dB under their own loudest level (a cliff at -73
    /// to -80 dBFS RMS), against lane B's rule (b) (T8.5: decay at least
    /// 0.9 x the natural decay). The margin is 60 dB under the tail's peak
    /// sample (user ruling 2026-11-28, on T8.7's fourth stop: a sweep of 60
    /// to 66 dB found no larger margin that keeps every existing retirement
    /// bound green). A peak sample sits a crest factor above the tail's
    /// loudest 10 ms RMS, so three pads were retuned through their kit data
    /// instead (default closed hat 42, Drone and Sustain 63, Orchestral 49).
    /// A tail-RMS reference was measured too and lengthened short hats and
    /// Feedback tails past their existing bounds. kAutoReleaseFloor only lets
    /// a voice that never sounds (Level 0) release.
    static constexpr float kAutoReleaseBelowTail = 1.0e-3f;  // -60 dB
    static constexpr float kAutoReleaseFloor     = 1.0e-9f;  // -180 dBFS
    static constexpr float kAutoReleaseGraceMs   = 10.0f;
    static constexpr float kAutoReleaseHoldMs    = 20.0f;

    /// Block-rate T4.5 (BR-081): release time constant of the level follower
    /// Quietest voice stealing reads (stealLevel). 20 ms holds the level over
    /// the half period of any fundamental down to 25 Hz, so a zero crossing
    /// never reads as quiet.
    static constexpr float kStealLevelReleaseMs = 20.0f;

    /// T1.11: the Material Morph's dirty-gate step (material units, range
    /// [0, 1]). A control step re-runs the body mapper only once the morph
    /// has moved this far since its last push, or has reached its end value:
    /// 1/256 of the range, inaudible as a step, and it keeps a morph's
    /// mapper cost below the pre-T1.11 one-push-per-host-block rate.
    static constexpr float kMorphDirtyStep = 1.0f / 256.0f;

    /// Fix plan T6.11 cost follow-up (round 2): a morph-only push (one that
    /// the pitch does not also need) waits at least this many control-grid
    /// points after the previous morph push: 8 x 0.667 ms = 5.3 ms at every
    /// rate (the grid is rate-referenced), a 190 Hz control rate. A sweep
    /// slower than kMorphDirtyStep per interval (0.73 per second, e.g. every
    /// factory sweep of 0.25 over 600 ms) reaches the step later than the
    /// interval and pushes exactly as before; a faster sweep pushes once per
    /// interval, its step a little larger than kMorphDirtyStep (four factory
    /// pads: Experimental FX Kit 42 / 44 / 46 and Orchestral 49, each within
    /// its 32-hit spread). Each push re-runs the body mapper and retunes every
    /// mode of the bank (a sin, an exp and the 48 kHz reference per mode), so
    /// Benchmark144's 300 ms sweep over 0.6 pushed every 3 grid points and
    /// was the largest Unnatural Zone cost of its un=on cells. The end value
    /// still lands at once.
    static constexpr int kMorphPushMinGridPoints = 8;

    /// Apply the fast-release damping directly (used by VoicePool fast-release
    /// path). Like noteOff()'s body release, with a much faster rate.
    void fastReleaseDamp() noexcept
    {
        bodyBank_.getSharedBank().raiseReleaseDecayRate(kFastReleaseRate);
    }

    // ------------------------------------------------------------------
    // Lifecycle
    // ------------------------------------------------------------------

    /// Phase 1-compatible overload (voiceId defaulted to 0).
    void prepare(double sampleRate) noexcept
    {
        prepare(sampleRate, 0u);
    }

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        prepareComponents(sampleRate, voiceId);
        // T4.25: the per-body reference scales of this sample rate.
        referenceBodyGain_ = sharedReferenceGains(sampleRate);
    }

    /// Forget the standalone strike-norm cache, so the next noteOn re-measures
    /// the note's own strike. The body's level factor (T4.25,
    /// strikeLevelFactor) stays cached under its own key, which holds every
    /// input of the exciter type's reference strike on this body: a
    /// StrikeNormTable measurement of an FMImpulse pad's 127 velocity steps
    /// then probes the reference strike once, not 127 times. prepare()
    /// forgets both. T4.29: the shell's real-drive cap is forgotten with the
    /// strike-norm gain.
    void invalidateStrikeNormCache() noexcept
    {
        strikeNormKey_ = StrikeNormKey{};
        shellCapKey_   = ShellCapKey{};
    }

private:
    void prepareComponents(double sampleRate, std::uint32_t voiceId) noexcept
    {
        sampleRate_ = sampleRate;
        voiceId_    = voiceId;
        ownHitCount_       = 0;
        hasPendingHitSeed_ = false;
        // llround: at 48 kHz the product is an exact integer that the double
        // may land an ulp below.
        safetyNetSamples_ =
            static_cast<std::int64_t>(std::llround(kSafetyNetSeconds * sampleRate));
        autoReleaseGraceSamples_ = static_cast<int>(
            std::lround(static_cast<double>(kAutoReleaseGraceMs) * 0.001 * sampleRate));
        autoReleaseHoldSamples_ = static_cast<int>(
            std::lround(static_cast<double>(kAutoReleaseHoldMs) * 0.001 * sampleRate));
        // T5.5: the Level smoother's one-pole coefficient (kLevelSmoothMs).
        levelSmoothCoeff_ = static_cast<float>(
            1.0 - std::exp(-1.0 / (static_cast<double>(kLevelSmoothMs) * 0.001 * sampleRate)));
        // T4.5 (BR-081): the steal-level follower's per-sample release.
        stealLevelRelease_ =
            std::exp(-1.0f / (kStealLevelReleaseMs * 0.001f * static_cast<float>(sampleRate)));
        // T4.39: the control grid is kControlGridSamples at 48 kHz, the same
        // length of time at every rate (exactly 32 at 48 kHz by the branch).
        // Block-rate T3.13 (BR-145, design 2.8, ruling R12 (a)): the grid is a
        // ControlClock in voice time with that interval.
        controlClock_.prepare(Krate::DSP::ControlClock::referenceTime(
            static_cast<std::size_t>(kControlGridSamples), sampleRate, kControlGridReferenceRate));
        netCheckSamples_ = controlGridSamples() * kNetCheckGridPoints;

        exciterBank_.prepare(sampleRate, voiceId);
        bodyBank_.prepare(sampleRate, voiceId);
        // T6.11: no held bow survives a prepare.
        bodyBank_.getSharedBank().setBowModeActive(false);
        // Block-rate T4.7 (BR-206): a mode the first call culled before the
        // strike reached it (a 1-sample call) comes back when it rings, so the
        // release and the silence count see it at every block size.
        bodyBank_.getSharedBank().setReactivateRingingModes(true);
        bowTapsOn_ = false;
        // Phase 8D: secondary bank lives parallel to the primary body bank.
        // Prepared once here; configured per-note in noteOn() from the
        // secondarySize / secondaryMaterial parameters.
        secondaryBank_.prepare(sampleRate);
        // Fix plan T4.20 (T4.28's shell part): the shell rings each mode as
        // its 48 kHz render does at every sample rate, as the body bank does
        // (body_bank.h; exact no-op at 48 kHz).
        secondaryBank_.setRateInvariantExcitation(true);
        // Phase 8E: 20 ms one-pole energy-follower coefficient.
        //   tau ~ 20 ms -> alpha = exp(-1 / (0.02 * sr)) per sample, raised to
        //   the control grid (T1.11): the follower steps once per grid point.
        const float energyAlpha = std::exp(-1.0f /
            (0.02f * static_cast<float>(sampleRate)));
        energyAlphaGrid_ =
            std::pow(energyAlpha, static_cast<float>(controlGridSamples()));
        // T2.12: exactly 1 at the calibration rate by a branch (fast-math may
        // turn the division into a reciprocal multiply that misses 1.0), so
        // 44.1 kHz renders stay bit-identical.
        if (sampleRate == kTensionCalibrationRate)
        {
            energyRateNorm_ = 1.0f;
        }
        else
        {
            const double r = kTensionCalibrationRate / sampleRate;
            energyRateNorm_ = static_cast<float>(r * r);
        }
        toneShaper_.prepare(sampleRate);
        unnaturalZone_.prepare(sampleRate, voiceId);
        noiseLayer_.prepare(sampleRate, voiceId);
        // Switch the parallel noise layer's filter from its default
        // Bandpass to Lowpass. White noise through a Bandpass at any Q
        // produces a spectrally-peaked output centered on cutoff that
        // reads as a pitched tone (the user-reported "monotonous beep"
        // on hat / cymbal / snare hits, reproduced by
        // test_kit_switch_infinite_ring.cpp's recipe test). A Lowpass
        // with the same cutoff gives broadband-rolloff hash. It is not
        // peak-free: above Q 0.707 (resonance norm above about 0.087) it
        // peaks at the cutoff, a broad hump used on purpose (the clap
        // formant; prior audit L-6, MB-155), and the layer's level is
        // calibrated to stay constant across Q (NoiseLayer::standaloneGain,
        // T2.14).
        // NoiseBody's *internal* noise layer stays Bandpass (its
        // hardcoded Q ≈ 0.94 is Butterworth-flat, no peak there).
        noiseLayer_.setFilterMode(Krate::DSP::SVFMode::Lowpass);
        clickLayer_.prepare(sampleRate, voiceId);

        ampEnvelope_.prepare(static_cast<float>(sampleRate));
        // Phase 8A.5: amp envelope holds at 1.0 during the gate so the
        // body's damping law (not a fixed 200 ms AD) drives voice lifetime
        // (STK Modal / Chromaphone / Faust physmodels idiom). Attack is a
        // short click-free smoother; release stays in the pre-Phase-8A.5
        // 300 ms ballpark because pre-existing behavioural tests (ADSR
        // silent by 600 ms, peak during release > 0) require it.
        // ModalResonatorBank::damp() fires on noteOff to simultaneously
        // accelerate body decay, so damping sweeps remain audible.
        ampEnvelope_.setAttack(0.5f);     // ms: click-free ramp-up
        ampEnvelope_.setDecay(1.0f);      // ms: ~no-op since sustain = 1.0
        ampEnvelope_.setSustain(1.0f);    // hold during gate
        ampEnvelope_.setRelease(300.0f);  // ms: same as pre-Phase-8A.5
        ampEnvelope_.setVelocityScaling(true);

        // MB-032: a gain measured at the previous rate is wrong at this one.
        invalidateStrikeNormCache();
        strikeLevelKey_ = StrikeNormKey{};
    }

    // T4.25 (MB-218): the reference configuration each modal body's output
    // scales are measured at, and the reference strike of each exciter type:
    // the default pad (PadConfig) struck at velocity 1 with the exciter at
    // its default settings. Design values, the defaults the old
    // per-configuration target was tuned at; no published source.
    static constexpr float kRefMaterial          = 0.5f;
    static constexpr float kRefSize              = 0.5f;
    static constexpr float kRefDecay             = 0.3f;
    static constexpr float kRefStrikePos         = 0.3f;
    static constexpr float kRefAirLoading        = 0.6f;
    static constexpr float kRefClickMix          = 0.5f;
    static constexpr float kRefClickContact      = 0.3f;
    static constexpr float kRefClickBright       = 0.6f;
    static constexpr float kRefNoiseBurstContact = 0.5f;
    static constexpr float kRefFMRatio           = 0.133333f;
    static constexpr float kRefFrictionPressure  = 0.0f;

    /// One output scale per body model and exciter type, indexed
    /// [BodyModelType][ExciterType] (the String row is unused).
    using ReferenceGains =
        std::array<std::array<float, static_cast<std::size_t>(ExciterType::kCount)>,
                   static_cast<std::size_t>(BodyModelType::kCount)>;

    /// T4.25 (MB-218): measure kBodyHeadroom / refPeak for every modal body
    /// and exciter type on a reference voice (voiceId 0, so every voice slot
    /// gets the same scales) that runs the plain per-configuration
    /// normalisation; each strike starts from a re-armed voice, as a
    /// StrikeNormTable measurement does. Setup thread only: it allocates the
    /// reference voice.
    [[nodiscard]] static ReferenceGains measureReferenceGains(double sampleRate) noexcept
    {
        ReferenceGains gains{};
        auto ref = std::make_unique<DrumVoice>();
        ref->prepareComponents(sampleRate, 0u);
        ref->referenceProbe_ = true;
        ref->setMaterial(kRefMaterial);
        ref->setSize(kRefSize);
        ref->setDecay(kRefDecay);
        ref->setStrikePosition(kRefStrikePos);
        ref->setAirLoading(kRefAirLoading);
        ref->setClickLayerMix(kRefClickMix);
        ref->setClickLayerContactMs(kRefClickContact);
        ref->setClickLayerBrightness(kRefClickBright);
        ref->setNoiseBurstContactMs(kRefNoiseBurstContact);
        ref->setFMRatio(kRefFMRatio);
        ref->setFrictionPressure(kRefFrictionPressure);
        for (std::size_t b = 0; b < gains.size(); ++b)
        {
            const auto body = static_cast<BodyModelType>(b);
            if (body == BodyModelType::String)
                continue;
            for (std::size_t e = 0; e < gains[b].size(); ++e)
            {
                ref->resetForStrikeProbe();
                ref->setBodyModel(body);
                ref->setExciterType(static_cast<ExciterType>(e));
                ref->invalidateStrikeNormCache();
                ref->noteOn(1.0f);
                gains[b][e] = ref->usedBodyGain_;
            }
        }
        return gains;
    }

    /// T4.25 (MB-218): the reference scales of `sampleRate`. They depend on
    /// nothing else, so every voice of the process shares one measurement per
    /// rate instead of rendering the reference strikes in each prepare() (a
    /// VoicePool prepares 32 voices and two probe voices). The last
    /// kReferenceRateSlots rates are kept. Setup thread only (it locks, and a
    /// new rate measures).
    static constexpr std::size_t kReferenceRateSlots = 8;
    [[nodiscard]] static ReferenceGains sharedReferenceGains(double sampleRate) noexcept
    {
        struct Slot
        {
            double         sampleRate = 0.0;
            ReferenceGains gains{};
        };
        static std::mutex mutex;
        static std::array<Slot, kReferenceRateSlots> slots{};
        static std::size_t nextSlot = 0;
        {
            const std::scoped_lock lock(mutex);
            for (const Slot& slot : slots)
            {
                if (slot.sampleRate == sampleRate)
                    return slot.gains;
            }
        }
        // Measured outside the lock: two threads that meet on a new rate both
        // measure, and store the same values.
        const ReferenceGains gains = measureReferenceGains(sampleRate);
        const std::scoped_lock lock(mutex);
        slots[nextSlot] = Slot{.sampleRate = sampleRate, .gains = gains};
        nextSlot = (nextSlot + 1) % slots.size();
        return gains;
    }

public:
    /// One-shot: the next noteOn uses these strike-norm gains (and the
    /// tension reference, T4.14) instead of measuring (VoicePool supplies its
    /// per-pad table entry). Cleared by noteOn.
    void setSuppliedStrikeNormGains(const StrikeNormGains& g) noexcept
    {
        suppliedBodyGain_  = g.body;
        suppliedShellGain_ = g.shell;
        suppliedRefEnergy_ = g.refEnergy;
        suppliedLevelCurve_ = g.levelCurve;
        suppliedResonanceMakeup_ = g.resonance;
        gainsSupplied_     = true;
    }

    /// Fix plan T4.13 (MB-229, MB-178, user ruling 2026-11-26): the exciters
    /// whose parallel noise layer and direct click follow the MEASURED strike
    /// level of the body
    /// (StrikeNormGains::levelCurve): Impulse and Mallet, whose Hertz contact
    /// (T4.12) makes the body's level a nonlinear function of velocity. The
    /// other exciters keep their closed-form level law (strikeLevel()).
    /// T4.38 (Q3, user ruling 2026-11-27): NoiseBurst too, for its noise
    /// layer, its NoiseBody wash and its click: the closed-form 0.2 + 0.8 v
    /// overstated a soft burst's modal level (its burst is shorter and
    /// darker at low velocity), so a soft hat's wash and noise sat above its
    /// modes and the soft hat read brighter than the hard one.
    [[nodiscard]] static constexpr bool strikeLevelIsMeasured(ExciterType t) noexcept
    {
        return t == ExciterType::Impulse || t == ExciterType::Mallet
            || t == ExciterType::NoiseBurst;
    }

    /// Every point of the strike-level velocity grid.
    static constexpr std::uint32_t kAllStrikeLevelSteps = (1u << kStrikeLevelSteps) - 1u;

    /// T4.13: the grid points (bit k = v_k = (k + 1) / kStrikeLevelSteps) the
    /// strike level at `velocity` is interpolated from (strikeLevelFromCurve).
    [[nodiscard]] static std::uint32_t strikeLevelStepMask(float velocity) noexcept
    {
        const float x = std::clamp(velocity, 0.0f, 1.0f) * static_cast<float>(kStrikeLevelSteps);
        if (x < 1.0f)
            return 0b11u;  // below the first point: the first segment's law
        const int a = std::min(static_cast<int>(x), kStrikeLevelSteps);
        if (static_cast<float>(a) == x)
            return 1u << (a - 1);
        return (1u << (a - 1)) | (1u << a);
    }

    /// T4.13: the strike level at `velocity` from a measured curve, or -1 when
    /// a point it needs was not measured. Between two grid points the level
    /// follows the power law through them (exact at the points by a branch);
    /// below the first point, the first segment's power law.
    [[nodiscard]] static float strikeLevelFromCurve(const StrikeLevelCurve& curve,
                                                    float velocity) noexcept
    {
        const float x = std::clamp(velocity, 0.0f, 1.0f) * static_cast<float>(kStrikeLevelSteps);
        const auto at = [&curve](int j) { return curve[static_cast<std::size_t>(j)]; };
        const auto powerLaw = [](float la, float lb, float va, float vb, float v) {
            const float p = std::log(lb / la) / std::log(vb / va);
            return std::clamp(la * std::pow(v / va, p), 0.0f, 1.0f);
        };
        if (x < 1.0f)
        {
            if (at(0) <= 0.0f || at(1) <= 0.0f)
                return -1.0f;
            return powerLaw(at(0), at(1), 1.0f, 2.0f, std::max(x, 1.0e-3f));
        }
        const int a = std::min(static_cast<int>(x), kStrikeLevelSteps);
        if (at(a - 1) <= 0.0f)
            return -1.0f;
        if (static_cast<float>(a) == x)
            return at(a - 1);
        if (at(a) <= 0.0f)
            return -1.0f;
        return powerLaw(at(a - 1), at(a), static_cast<float>(a), static_cast<float>(a + 1), x);
    }

    /// T4.13: the strike-level grid points the next strike-norm measurement
    /// of this voice also probes (on top of the ones its note's velocity
    /// needs). StrikeNormTable's probe voices ask for kAllStrikeLevelSteps
    /// off the audio path; a voice used on its own probes only what its
    /// notes need.
    void setStrikeLevelProbeSteps(std::uint32_t mask) noexcept { strikeLevelProbeSteps_ = mask; }

    /// T3.4 (MB-262, fourth ruling 2026-11-26, Q3): whether the next
    /// strike-norm measurement of this voice also measures the tone shaper's
    /// resonance make-up (on by default). StrikeNormTable measures an
    /// FMImpulse pad's make-up only on its coarse velocity grid and
    /// interpolates between the grid steps; off the grid it turns this off,
    /// and a pad whose make-up would be measured then reports resonance 0
    /// (not measured). Only a probe voice turns it off.
    void setResonanceMakeupProbe(bool on) noexcept { resonanceMakeupProbe_ = on; }

    /// T1.18 (MB-260): whether an exciter's strike-norm gain depends on the
    /// note's velocity. FMImpulse's velocity moves its spectrum (carrier
    /// 400 x 6.25^v Hz, sidebands, modulation index), so a gain probed at
    /// velocity 1.0 is wrong for every other velocity on a sparse body; it is
    /// probed at the note's own (MIDI-quantised) velocity instead. Every other
    /// exciter keeps the velocity-1.0 probe.
    [[nodiscard]] static constexpr bool strikeNormFollowsVelocity(ExciterType t) noexcept
    {
        return t == ExciterType::FMImpulse;
    }

    /// MB-249: relative stiffness of the struck body at the strike point, fed
    /// to the Impulse and Mallet contact (ImpactExciter::setContactStiffness:
    /// Hertz T ~ (m / k)^(2/5), F. Avanzini & D. Rocchesso, SMC 2004).
    /// bodyFactor(body) x posFactor(strikePos):
    /// - posFactor = (7/4)^(2.5 (strikePos - 0.3)): 1 at the reference strike
    ///   0.3 and (7/4)^2.5 = 4.05 from centre (0) to rim (1, r/a = 0.9 in
    ///   membrane_mapper.h). A. Wagner, KTH MSc thesis 2006, Fig. 4.7, measured
    ///   a drumhead contact of about 7 ms at the centre and about 4 ms near the
    ///   rim; through T ~ k^-0.4 that is a stiffness ratio of (7/4)^2.5. The
    ///   exponential interpolation between the two endpoints is a design
    ///   choice (Wagner gives no closed law).
    /// - bodyFactor: kHardBodyContactStiffness for Plate, Shell and Bell; 1 for
    ///   Membrane and String (the D4 size hint already sets their mass term)
    ///   and for NoiseBody. NoiseBody's output adds its own noise layer to
    ///   0.6 x the strike-normalised modal layer, and the strike probe measures
    ///   only the modal layer, so a shorter contact moved its v = 1 peak 1.2 dB
    ///   off the -6 dBFS budget ("N-1: every body, String included, strikes at
    ///   the -6 dBFS budget": -7.26 dBFS at 1.5, -6.99 dBFS at 1.2, against a
    ///   1 dB bar). NoiseBody's normalisation belongs to T2.13 / T4.11; no
    ///   factory pad strikes a NoiseBody with Impulse or Mallet.
    /// Exactly 1 on a Membrane struck at 0.3, which keeps the contact (and the
    /// tension-glide calibration, mallet_exciter.h D4) unchanged there.
    [[nodiscard]] static float contactStiffnessFor(BodyModelType body, float strikePos) noexcept
    {
        constexpr float kReferenceStrikePos = 0.3f;
        constexpr float kCentreToRimRatio   = 1.75f;  // Wagner Fig. 4.7: 7 ms / 4 ms
        constexpr float kHertzStiffnessExp  = 2.5f;   // T ~ k^-0.4 inverted
        const float pos = std::clamp(strikePos, 0.0f, 1.0f);
        // Exact 1 at the reference strike by a branch (fast-math safe).
        const float posFactor = (pos == kReferenceStrikePos)
            ? 1.0f
            : std::pow(kCentreToRimRatio, kHertzStiffnessExp * (pos - kReferenceStrikePos));
        switch (body)
        {
        case BodyModelType::Plate:
        case BodyModelType::Shell:
        case BodyModelType::Bell:
            return kHardBodyContactStiffness * posFactor;
        case BodyModelType::Membrane:
        case BodyModelType::String:
        case BodyModelType::NoiseBody:
        case BodyModelType::kCount:
            break;
        }
        return posFactor;
    }

    /// MB-249: contact stiffness of the hard bodies (Plate, Shell, Bell)
    /// relative to a Membrane. A design value with no published number
    /// (report section 5 gives none), bounded on both sides (44.1 kHz,
    /// voiceId 42, 0.02 grid):
    /// - from below by "Hard small bodies get short contacts for Impulse and
    ///   Mallet (MB-249)": a contact FWHM below 2 ms on a size-0.3 hard body
    ///   at velocity 0.5 (D4's 0.5-2 ms small-metal class) first holds at
    ///   1.08 (Impulse 1.996 ms; 2.086 ms at 1.0);
    /// - from above by T1.23's 2x Decay range on the size-0 Shell / Impulse
    ///   pads (909 Drum Machine 47, LinnDrum CR-78 57), whose ring is about as
    ///   long as the contact: decay60 ratio 2.13 at 1.2, 2.00 at 1.3, 1.82 at
    ///   1.5.
    /// 1.2 keeps a two-sample FWHM margin (1.950 ms) for fast-math builds.
    /// The FWHM also moves with the contact-noise realisation (64 voiceIds:
    /// worst 2.22 ms at 1.2, 2.36 ms at 1.0).
    static constexpr float kHardBodyContactStiffness = 1.2f;

    /// T1.18: the MIDI velocity step (1..127) a velocity-following strike-norm
    /// gain is probed and keyed at; the probe velocity is step / 127, exact
    /// for every MIDI note.
    [[nodiscard]] static int strikeNormVelocityStep(float velocity) noexcept
    {
        const float v = std::clamp(velocity, 0.0f, 1.0f);
        return std::clamp(static_cast<int>(std::lround(v * 127.0f)), 1, 127);
    }

    /// The strike-norm gains the last noteOn applied (body, shell) and its
    /// tension reference (T4.14), its strike-level curve (T4.13) and its tone
    /// shaper resonance make-up (T3.4). Shell is 1.0 when the note did not
    /// engage the secondary bank.
    [[nodiscard]] StrikeNormGains lastStrikeNormGains() const noexcept
    {
        return {.body = usedBodyGain_, .shell = usedShellGain_, .refEnergy = strikeRefEnergy_,
                .levelCurve = usedLevelCurve_, .resonance = usedResonanceMakeup_};
    }

    // ------------------------------------------------------------------
    // Note control
    // ------------------------------------------------------------------

    /// T2.23 (MB-025): one-shot noise seed for the next noteOn (VoicePool
    /// passes hitNoiseSeed(pad, that pad's hit count)). Cleared by noteOn.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        pendingHitSeed_    = seed;
        hasPendingHitSeed_ = true;
    }

    void noteOn(float velocity) noexcept
    {
        // T2.23 (MB-025): seed every noise source of this hit (exciter, String
        // burst, noise layer, click layer) before anything triggers them, the
        // strike-norm probe below included, so the probe leaves no residue on
        // the note. A voice used on its own (no setHitSeed) counts its own
        // hits, so it also varies per hit.
        currentHitSeed_ = hasPendingHitSeed_
            ? pendingHitSeed_
            : hitNoiseSeed(kNumPads + static_cast<int>(voiceId_), ownHitCount_++);
        hasPendingHitSeed_ = false;
        applyHitSeed(currentHitSeed_);

        // Fix plan T6.11: a previous held bow on this voice may have left the
        // bank's bowed-mode taps on; every strike (and its probes) runs
        // without them, so the bank renders as before.
        setBowTaps(false);

        // FR-054: Material Morph override. When enabled, the voice uses the
        // morph's start value as the effective Material at note-on; the body
        // mapper is re-configured on the control grid from the morph envelope
        // via controlStep(). When disabled, the DrumVoice's own
        // material_ is used verbatim (Phase 1 path).
        unnaturalZone_.materialMorph.trigger();
        const float effectiveMaterial = unnaturalZone_.materialMorph.isEnabled()
            ? unnaturalZone_.materialMorph.process()
            : material_;

        // Push cached parameters into the common bundle.
        params_.material   = effectiveMaterial;
        params_.size       = size_;
        params_.decay      = decay_;
        params_.strikePos  = strikePos_;
        params_.level      = level_;
        params_.modeStretch = unnaturalZone_.getModeStretch();
        params_.decaySkew   = unnaturalZone_.getDecaySkew();
        params_.bodyDampingB1 = bodyDampingB1_;
        params_.bodyDampingB3 = bodyDampingB3_;
        params_.airLoading    = airLoading_;
        params_.modeScatter   = modeScatter_;
        params_.kettle        = kettle_;
        params_.noiseCloud    = noiseCloud_;
        params_.headCoupling  = headCoupling_;
        // Phase 5: cap NoiseBody modes on the FeedbackExciter slow path (which
        // pays per-sample coefficient smoothing) so the dense 64-mode crash
        // cloud doesn't blow the CPU budget on that one costly combination.
        params_.maxModes =
            (exciterBank_.getPendingType() == ExciterType::Feedback)
            ? Bodies::NoiseBodyMapper::kFeedbackModeCap : 0;

        // Compute and store the body's natural (Size-derived) fundamental.
        // Each body model has its own base frequency (Membrane 500 Hz, Plate
        // 800, Shell 1500, String/Bell 800, NoiseBody 1500 or 250 by its
        // Noise Cloud); the shared helper
        // keeps the formula in one place so ToneShaper's pitch-envelope
        // baseline and ModeInject's harmonic series line up with the body
        // that's actually playing. getPendingType() is correct here because
        // bodyBank_.configureForNoteOn() (called below) applies the deferred
        // swap -- so the "pending" type is the body about to be active.
        naturalFundamentalHz_ = Bodies::naturalFundamentalHz(
            bodyBank_.getPendingType(), size_,
            Bodies::isDenseNoiseCloud(noiseCloud_));
        toneShaper_.setNaturalFundamentalHz(naturalFundamentalHz_);

        // Cache the baseline mapper result for control-grid pitch-envelope and
        // Material-Morph updates. Audit H-3/M-1: this must reflect the body
        // that's ACTUALLY about to play (getPendingType() -- the deferred swap
        // applies inside configureForNoteOn() below), so the pitch-envelope
        // scaling and morph refresh operate on the correct modal spectrum for
        // every modal body, not just Membrane. (String ignores this; its pitch
        // and material run through the waveguide setters instead.)
        cachedMapperResult_ =
            mapModalBody(bodyBank_.getPendingType(), params_, /*pitchHz*/ 0.0f);

        // Tone shaper lifecycle (sets up filter env, pitch env gate).
        toneShaper_.noteOn(velocity);

        // Control-plane query: pitch envelope returns its initial Hz value.
        // When disabled this is naturalFundamentalHz_; when enabled it's pitchEnvStartHz_.
        const float initialPitchHz = toneShaper_.processPitchEnvelope();

        // Phase 11 (spec 145): configure the modal bank's output stage. Every
        // exciter, FeedbackExciter included since T1.16 (MB-017), gets
        // per-configuration strike normalisation and no soft clip, so
        // per-mode damping modulation (Material, decay, body-damping b1/b3)
        // propagates audibly. The String body sets its own output gain from
        // a measured strike (probeStringStrikePeak); the shared bank's gain
        // and clip never reach its audio path. Every other body gets
        // measuredStrikeOutputGain: kBodyHeadroom over the measured peak of
        // a canonical strike, cached on the mapper inputs. This measured-peak
        // normalisation is a project design decision (N-1 in
        // plugins/membrum/AUDIT-signal-path-2026-06-07.md). The references it
        // is often compared with do NOT do it: STK Modal.cpp keeps
        // masterGain_ = 1.0 with per-mode setGain, Faust physmodels.lib mode
        // banks end in a fixed `:> /(nModes)`, and J.O. Smith's PASP "Modal
        // Expansion" fits per-mode gains with no global renormalisation.
        // The voice's final bound is Krate::DSP::hardClip, not a soft clip.
        // Configure the body for this note (applies deferred body-model swap).
        // For Membrane: we pass the baseline pitchHz — the mapper currently
        // ignores this and derives f0 from size_ (unchanged Phase 1 behavior).
        // The pitch envelope sweep runs on the control grid (controlStep).
        // T2.11 (MB-035): the String body writes its noteOn burst at the
        // note's velocity.
        bodyBank_.setStringNoteVelocity(velocity);
        // T4.38 (Q7): a bowed String's burst follows the bow's brightness.
        bodyBank_.setStringBowBrightness(exciterBank_.getPendingType() == ExciterType::Friction);
        // T4.3 (MB-210): with the pitch envelope active, the String starts at
        // the envelope's start pitch, its noteOn burst laid out for that
        // pitch (instead of a noteOn at the mapper's f0 retuned a few lines
        // below); with it off, at the mapper's f0.
        bodyBank_.setStringNoteOnPitch(
            toneShaper_.isPitchEnvActive() ? initialPitchHz : 0.0f);
        bodyBank_.configureForNoteOn(params_, initialPitchHz);

        // Audit H-3: if the pitch envelope is active, seed the body with the
        // initial envelope Hz so the note starts at the START frequency rather
        // than the body's natural f0 -- for EVERY body type, not just Membrane.
        // retuneFundamental() scales the modal bank (Membrane/Plate/Shell/Bell/
        // NoiseBody); the String already started at that pitch (T4.3 above),
        // so its retune is skipped as a move under 0.1 cent. T1.11
        // (MB-237, MB-026): snap the bank onto the seeded targets, or the start
        // pitch only becomes a target the bank never reaches. setModes just
        // cleared the states, so the snap (inside pushModes) is click-free,
        // and the strike-norm probe below measures the bank at the pitch the
        // note starts at.
        controlClock_.reset();
        quietRunSamples_   = 0;      // T1.13: re-arm the auto-release
        releaseLatched_    = false;
        lastPushedPitchHz_ = initialPitchHz;
        lastPushedMorph_   = effectiveMaterial;
        lastMorphPushSample_ = 0;
        currentPitchRatio_ = 1.0f;
        const bool seedPitch = toneShaper_.isPitchEnvActive();
        if (seedPitch)
            retuneFundamental(initialPitchHz);

        // D4 (06-orchestralKit-fix-plan.md): mallet contact time scales with
        // the struck body -- crotale-sized bodies get ~1 ms contacts, timpani
        // keep the long soft thump. Cached in the bank, so it survives the
        // deferred exciter swap inside trigger(). Set BEFORE the strike-norm
        // probe below, so the probe strikes with this pad's own contact (it
        // used to run with the previous note's hint: MB-003).
        exciterBank_.setMalletBodySizeHint(size_);
        // MB-249: the struck body's stiffness at the strike point shortens
        // the Impulse and Mallet contact (rim and hard bodies: shorter). Set
        // before the probe too; the strike-norm key holds body and strikePos.
        exciterBank_.setContactStiffness(
            contactStiffnessFor(bodyBank_.getCurrentType(), strikePos_));
        // T1.18 (MB-261): the FMImpulse carrier tracks the body's natural
        // fundamental, so its sidebands sit at fixed multiples of the body's
        // pitch. Set before the probe too (the gain is keyed on body + Size).
        exciterBank_.setFMReferenceFrequencyHz(naturalFundamentalHz_);

        // T4.13: the strike level of the noise layer and the direct click,
        // when measured (< 0: none).
        float measuredStrikeLevel = -1.0f;
        {
            // Phase 11 (spec 145): the body bank runs without an output soft
            // clip (setOutputSoftClipThreshold(0) below): every per-mode pole
            // is |R| < 1, so the bank is BIBO-safe, and the per-sample tanh
            // at -3 dBFS was gain staging, not a stability safeguard. The
            // bank's output gain is measured, not a fixed norm: kBodyHeadroom
            // over the configuration's realised strike peak, against the
            // body's reference scale and capped at kBodyHeadroom x
            // kStrikeCeiling (T4.25; measuredStrikeOutputGain, or the gain
            // VoicePool's StrikeNormTable supplies), times Body Trim. The
            // voice's post-chain ends in `Krate::DSP::hardClip(shaped * env
            // * level)` (processBlock), which bounds its output to [-1, 1].
            //
            // FeedbackExciter (T1.16, MB-017) is normalised like every other
            // exciter: the probe measures its OPEN-loop strike (see
            // probeStrikePeakExcited), and the bank runs without a soft clip.
            // It used to run at unity gain into a 0.707 soft clip, which the
            // raw modal sum pinned for 1-3 s: a square at 0.707 x velocity
            // whatever the body or Feedback Amount. The closed loop stays
            // bounded without the clip: every pole is |R| < 1, the exciter's
            // output is tanh-bounded, its loop is regulated against the
            // normalised body's level and faded by an envelope Feedback
            // Amount sets (feedback_exciter.h), so the loop dies out.
            auto& bank = bodyBank_.getSharedBank();
            usedLevelCurve_.fill(0.0f);
            frictionExpectedPeak_ = 0.0f;
            if (bodyBank_.getCurrentType() == BodyModelType::String)
            {
                // T2.11 (MB-175, MB-221): String runs a WaveguideString, not
                // the shared modal bank, and is normalised like every modal
                // body: the gain trims a canonical velocity-1 strike (burst,
                // exciter and click, probeStringStrikePeak) to kBodyHeadroom
                // and is applied on the String body's output. In the plugin
                // VoicePool's StrikeNormTable measures it off the audio path
                // and supplies it; a DrumVoice used on its own measures here,
                // cached on the same StrikeNormKey. The shared bank's gain and
                // clip never reach the audio path for String.
                const float g = gainsSupplied_
                    ? suppliedBodyGain_
                    : measuredStrikeOutputGain(bank, params_, BodyModelType::String,
                                               exciterBank_.getPendingType(),
                                               seedPitch ? initialPitchHz : 0.0f,
                                               velocity);
                // T4.36 (MB-284): Body Trim after the normalisation.
                bodyBank_.getStringBody().setOutputGain(g * bodyTrimGain_);
                bank.setOutputGain(kBodyHeadroom / bank.getInputGainSum());
                bank.setOutputSoftClipThreshold(0.0f);
                usedBodyGain_ = g;
                // T4.14: no modal strike reference for the waveguide.
                strikeRefEnergy_ = 0.0f;
                // T3.4: the resonance make-up is measured on the modal strike.
                usedResonanceMakeup_ = 1.0f;
            }
            else
            {
                // Audit N-1: bound the body to its budget against the REALISED
                // resonant-strike peak, not the t=0 in-phase impulse bound
                // (getInputGainSum). A bank driven by a multi-sample strike
                // rings UP -- its real peak exceeds Sum|a_k| by ~3-18x, and the
                // over-run is NOT a per-body constant (it is dominated by Size:
                // larger body -> lower f0 -> weaker b3*f^2 damping -> more
                // ring-up). So a precomputed scalar, a pure constant-peak-gain
                // (2/(1-R^2)) norm, and a runtime peak follower are all wrong
                // (see AUDIT-signal-path-2026-06-07.md N-1 design decision +
                // J.O. Smith / Steiglitz constant-peak-gain resonator). Instead
                // we measure the configured bank's peak response to a canonical
                // strike once per pad config. T4.25 (MB-218): the gain then
                // puts the configuration at its own level against the body's
                // fixed reference scale, capped at kBodyHeadroom x
                // kStrikeCeiling, so the configuration moves the level (see
                // kBodyHeadroom). In the
                // plugin, VoicePool's StrikeNormTable measures it on a
                // probe voice (in prepare, or on a worker after an edit) and
                // supplies the per-pad gain here, so this note-on does not
                // render. A DrumVoice used on its own measures here, cached on
                // every input that changes the strike (MB-003 / MB-021).
                // FMImpulse is probed at this note's velocity (T1.18, MB-260).
                const float g = gainsSupplied_
                    ? suppliedBodyGain_
                    : measuredStrikeOutputGain(bank, params_,
                                               bodyBank_.getCurrentType(),
                                               exciterBank_.getPendingType(),
                                               seedPitch ? initialPitchHz : 0.0f,
                                               velocity);
                // T4.36 (MB-284): Body Trim after the strike ceiling. The
                // Feedback loop is set against this output gain below
                // (setFeedbackLoopBody), so it stays sub-unity at any trim.
                bank.setOutputGain(g * bodyTrimGain_);
                bank.setOutputSoftClipThreshold(0.0f);
                usedBodyGain_ = g;
                // T4.14: the tension driver's reference, measured by the same
                // probe (or supplied with the gain). The Feedback exciter's
                // closed loop sustains energy its open-loop probe strike does
                // not represent, so it keeps the unnormalised fallback driver.
                strikeRefEnergy_ = gainsSupplied_ ? suppliedRefEnergy_ : strikeNormRefEnergy_;
                if (exciterBank_.getPendingType() == ExciterType::Feedback)
                    strikeRefEnergy_ = 0.0f;
                // T3.4 (MB-262, user ruling (A) 2026-11-26): the resonance
                // make-up after the tone shaper's SVF, measured by the same
                // probe (or supplied with the gain).
                usedResonanceMakeup_ =
                    gainsSupplied_ ? suppliedResonanceMakeup_ : strikeNormResonanceMakeup_;
                // T4.13 (MB-229, user ruling 2026-11-26): the measured strike
                // level of an Impulse / Mallet pad at this velocity, for the
                // noise layer and the direct click. In the plugin it comes with the supplied gains
                // (StrikeNormTable measures the curve off the audio path); a
                // DrumVoice used on its own probes the grid points this note
                // needs, cached with the strike-norm gain.
                if (strikeLevelIsMeasured(exciterBank_.getPendingType()))
                {
                    if (!gainsSupplied_)
                    {
                        measureStrikeLevelSteps(bank, exciterBank_.getPendingType(),
                                                strikeLevelStepMask(velocity) | strikeLevelProbeSteps_);
                        usedLevelCurve_ = strikeLevelCurve_;
                    }
                    else
                    {
                        usedLevelCurve_ = suppliedLevelCurve_;
                    }
                    measuredStrikeLevel = strikeLevelFromCurve(usedLevelCurve_, velocity);
                }
                // T9.68 (T9.59 item 4, ruling 2026-12-11): a held Friction note's level
                // reference is the strike's EXPECTED body peak at this
                // velocity (the mean over the fixed probe seeds, measured with
                // the gains), not the peak of this hit's strike: the click
                // layer's noise made that one draw per hit, and the held level
                // of one pad spread over about 6 dB from hit to hit. A
                // Friction pad has no measured strike level, so its level
                // curve carries these peaks (measured, supplied and handed
                // out as the strike-level curve, StrikeNormGains::levelCurve).
                if (exciterBank_.getPendingType() == ExciterType::Friction)
                {
                    if (!gainsSupplied_)
                    {
                        measureFrictionPeakSteps(bank, strikeLevelStepMask(velocity) | strikeLevelProbeSteps_);
                        usedLevelCurve_ = frictionPeakCurve_;
                    }
                    else
                    {
                        usedLevelCurve_ = suppliedLevelCurve_;
                    }
                    frictionExpectedPeak_ =
                        frictionPeakFromCurve(usedLevelCurve_, velocity) * g * bodyTrimGain_;
                }
            }
            // NOTE: the secondary (shell) bank's output gain is set AFTER
            // configureSecondaryBank() below, once its modes (and hence
            // getInputGainSum()) are configured for THIS note -- setting it
            // here would use the previous note's mode profile.
            toneShaper_.setResonanceMakeup(usedResonanceMakeup_);
        }

        // Phase 8D: configure the secondary bank for this note. Only spin it
        // up when secondaryEnabled_ >= 0.5 AND couplingStrength_ > 0 so the
        // default (disabled) path does zero extra work. We ALWAYS reset
        // the secondary bank here regardless of whether 8D is enabled,
        // because if the previous voice on this slot had 8D enabled and
        // the current voice doesn't, the disabled path won't process the
        // bank but its integrator state (residual sin/cos at the previous
        // shell's modal frequencies) is still alive in memory. Without
        // a reset that residual energy can be exposed if 8D ever toggles
        // back on, and on some configurations it can colour subsequent
        // hits via the body bank that the new voice happens to share.
        // Fix plan T4.29: configured before the note's exciter, noise and
        // click layers trigger, because the shell's real-drive probe strikes
        // them (shellRealDriveCap); nothing in between touches the shell.
        secondaryBank_.reset();
        secondaryLastOutput_ = 0.0f;
        effectiveCoupling_   = 0.0f;
        usedShellGain_       = 1.0f;
        if (secondaryEnabled_ >= 0.5f && couplingStrength_ > 0.0f)
        {
            configureSecondaryBank();
            // Now that the shell modes are set for this note, apply the same
            // measured-strike normalisation as the body (audit N-1): the shell
            // is a modal bank too, so its resonant-strike peak likewise exceeds
            // the Sum|a_k| impulse bound. In the plugin the gain comes from
            // VoicePool's per-pad StrikeNormTable (measured off the audio
            // path); a DrumVoice used on its own measures it here.
            // Fix plan T4.29 (MB-277, user ruling 2026-11-27, Q1 (A)): the
            // raised-cosine proxy is capped by the shell's peak under the
            // drive it really gets, the probe strike's normalised body output
            // (per configuration, before the level factor and Body Trim) x
            // coupling, so only a shell that overshoots kBodyHeadroom there
            // gets quieter.
            // Fix plan T4.39: a probe at another rate plays the 48 kHz shell
            // gain at the bank's rate law (setReferenceRateLevels): the cap
            // reads the sampled peak of a noise-driven body.
            float sg = suppliedShellGain_;
            if (!gainsSupplied_)
            {
                sg = (hasRefRateLevels_ && refRate_.shellGain > 0.0f)
                    ? refRate_.shellGain * static_cast<float>(kLevelReferenceRate / sampleRate_)
                    : std::min(measuredStrikeOutputGain(secondaryBank_),
                               shellRealDriveCap(velocity, seedPitch ? initialPitchHz : 0.0f));
            }
            secondaryBank_.setOutputGain(sg);
            secondaryBank_.setOutputSoftClipThreshold(0.0f);
            usedShellGain_ = sg;
            effectiveCoupling_ = effectiveCouplingStrength();
        }

        // UnnaturalZone: set Mode Inject fundamental (per-voice f0) and
        // randomize phases by calling trigger(). NonlinearCoupling picks up
        // velocity for its cross-modal strength.
        unnaturalZone_.modeInject.setFundamentalHz(naturalFundamentalHz_);
        // D2 (06-orchestralKit-fix-plan.md): tie the inject decay envelope to
        // the pad's decay so the synthetic series dies WITH the drum instead
        // of ringing as an undamped plateau. Perceptual curve, not physical:
        // decay 0 -> ~0.3 s, decay 1 -> ~5 s.
        unnaturalZone_.modeInject.setDecaySeconds(modeInjectDecaySeconds());
        unnaturalZone_.modeInject.trigger();
        // Fix plan T6.11 (user ruling 2026-11-25, T6.10 / MB-184): the series
        // holds a flat plateau while the note is held and decays with the
        // T60 above from the note-off (releaseExciter / noteOff). A
        // NoteOn-only hit therefore rings until a note-off: the documented
        // contract ("modeInject > 0 rings undamped").
        unnaturalZone_.modeInject.hold();
        unnaturalZone_.nonlinearCoupling.setVelocity(velocity);
        unnaturalZone_.nonlinearCoupling.reset();

        // T4.30 (MB-278): the Feedback loop is set against the body it closes
        // over, as configured and strike-normalised for this note: the
        // broadband loop's gain stays below unity on every mode and the
        // regulated loop is tuned to one mode (pushModes keeps both current
        // while the modes move). The String body is a waveguide, not the
        // shared bank: no modes, so no broadband loop (the regulated loop
        // keeps its default mode).
        if (exciterBank_.getPendingType() == ExciterType::Feedback)
            setFeedbackLoopBody(bodyBank_.getSharedBank(), true);

        // Trigger exciter (applies deferred exciter-type swap).
        exciterBank_.trigger(velocity);
        // Fix plan T6.11 (user ruling 2026-11-27, option A): a Friction note
        // keeps bowing after its open-loop strike while it is held, closed
        // against the body (processBlock: the held-bow path). The strike-norm
        // probes above triggered the exciter without this, so they measure
        // the strike alone.
        // The fast path tracks the strike's body peak, the held level's
        // reference (processBlockHeldBow hands it to the bow).
        trackStrikePeak_    = exciterBank_.getCurrentType() == ExciterType::Friction;
        frictionStrikePeak_ = 0.0f;
        if (trackStrikePeak_)
            exciterBank_.frictionExciter().holdBow();

        // Parallel noise layer (Phase 7, always-on when mix > 0).
        configureNoiseLayerForNote(velocity);
        // T4.13 (MB-229, MB-178): the layer takes the strike's level relative
        // to a full-velocity strike, so the noise follows the body's velocity
        // law instead of growing against it on soft hits; the amp envelope's
        // velocity applies to both. Impulse / Mallet: the measured body level
        // sqrt(ampSq(v) / ampSq(1)) (user ruling 2026-11-26: the Hertz
        // contact makes it steeper than v); the other exciters, and a body
        // without a modal reference, their closed-form law (trigger() above
        // applied the deferred type swap).
        const float strikeLevel = measuredStrikeLevel >= 0.0f ? measuredStrikeLevel
                                                              : exciterBank_.strikeLevel(velocity);
        // Fix plan T4.43 (follow-up of T4.38's second ruling, user standing
        // ruling adopted 2026-11-27): on a Membrane the pitch envelope models
        // the head's strike-raised tension relaxing, and the quasistatic
        // tension rise is linear in the vibrational energy the strike puts in
        // (Marogna, Avanzini & Bank, DAFx-10, eq. 20), as controlStep's
        // tension modulation reads it. So the sweep's excursion from End
        // follows the strike energy relative to a full-velocity strike: every
        // envelope value is End + E x (configured value - End), a soft hit
        // starts nearer the settled pitch, and time and curve are kept.
        // E = v^2, the striker's kinetic energy (1/2 m v^2 at a fixed mass),
        // the E_norm of a strike whose modal amplitude goes as v (see the
        // tension depth below). Not the measured strike level squared: it is
        // measured with the bank at the envelope's full start, where the soft
        // Hertz contact hardly excites the head, and a soft note no longer
        // plays there (with it, 808 Electronic Kit 48 at velocity 100 peaked
        // 4.9 dB above velocity 127). Before, the soft hit read 2.9x brighter
        // than the hard one (SC-005 Mallet / Membrane pitch-envelope row
        // 0.339): its contact barely excited the 501 Hz start, so the click
        // and noise layers set its spectrum. Full velocity keeps the
        // configured envelope by a branch (bit-identical); so do the other
        // bodies and the sustained drives (Friction, Feedback), which strike
        // nothing. The strike-norm probes above measured at the full start, as
        // VoicePool's StrikeNormTable does (velocity 1.0); the note re-seeds
        // its start here, before any sample is rendered (the probes left the
        // bank reset).
        if (seedPitch && velocity < 1.0f
            && bodyBank_.getCurrentType() == BodyModelType::Membrane
            && exciterBank_.getCurrentType() != ExciterType::Friction
            && exciterBank_.getCurrentType() != ExciterType::Feedback)
        {
            const float energy = std::max(velocity, 0.0f) * std::max(velocity, 0.0f);
            toneShaper_.setPitchEnvDepth(energy);
            const float endHz   = toneShaper_.getPitchEnvEndHz();
            const float startHz = endHz + energy * (initialPitchHz - endHz);
            retuneFundamental(startHz);
            lastPushedPitchHz_ = startHz;
        }
        noiseLayer_.trigger(strikeLevel);
        // Fix plan T4.33 (MB-281): a Clap on the NoiseBody plays the body's
        // noise wash at the clap's strike level too. Left at 1 under the
        // velocity-scaled bursts, the wash grew about 8 dB against them at
        // velocity 0.25 and the soft clap lost its flam (one burst on the
        // 8-hit mean against three hard) and read brighter than the hard one.
        // At full velocity the level is 1: the hard clap is unchanged.
        // T4.38 (Q2, user ruling 2026-11-27): the same for every exciter, at
        // the strike level the parallel noise layer takes: a wash left at 1
        // under a soft strike's quieter modes made the soft hat brighter than
        // the hard one (note 42 of eight factory kits).
        bodyBank_.withActive([strikeLevel](auto& body, Krate::DSP::ModalResonatorBank&) noexcept {
            if constexpr (requires { body.retriggerNoise(strikeLevel); })
                body.retriggerNoise(strikeLevel);
        });

        // Always-on click transient (Phase 7). Fires alongside the selected
        // exciter; its output sums into the excitation path so it drives the
        // body's modal bank.
        clickLayer_.configure(clickLayerParams_);
        clickLayer_.trigger(velocity);
        // T4.13 (MB-178, user ruling 2026-11-26 Q2): the click's direct,
        // audible path follows the measured strike level in energy, like the
        // noise layer: its output already carries velocity and plays a burst
        // that velocity shortens (ClickLayer::burstMs), so the factor is
        // level / velocity x sqrt(burst(1) / burst(v)), exactly 1 at full
        // velocity (by a branch). With the click at velocity alone, the
        // Hertz body (about v^2 to v^3.7 in level on small heads, 8-hit
        // probe) fell under the click on soft hits and the soft hit read
        // brighter than the hard one (Hand Drums 38: centroid ratio
        // v127 / v40 0.42 with the click, 1.04 without).
        // Fix plan T4.38 (QA, option C, user ruling 2026-11-27): the click's
        // half-amplitude drive into the body takes the same factor
        // (clickDriveGain_), and the strike-level probes measure the body
        // with that scaled drive (measureStrikeLevelSteps). At velocity alone
        // the drive was about 21 dB hotter against the body than the matched
        // level on a soft hit of a small head, so the click's own spectrum
        // rang the soft hit's modes and it read brighter than the hard one.
        clickDirectGain_ = 1.0f;
        if (measuredStrikeLevel >= 0.0f && velocity < 1.0f)
            clickDirectGain_ = clickLevelGain(measuredStrikeLevel, velocity);
        clickDriveGain_ = kClickDriveFraction * clickDirectGain_;

        // Phase 8E / fix plan T4.14: tension modulation depth. The quasistatic
        // tension rise is LINEAR in the membrane's vibrational energy
        // (Marogna, Avanzini & Bank, DAFx-10, eq. 20), so the depth is just
        // knob * kTensionRatioAtFullStrike, with no velocity term: the driver
        // E_norm (controlStep) is the modal amplitude^2 relative to a
        // full-velocity strike of this configuration, so it carries the
        // velocity dependence by construction (a strike whose modal amplitude
        // goes as v gives E_norm ~ v^2) and is the same for every exciter at
        // the same strike level. The Feedback fallback driver scales this by
        // kTensionFallbackEnergyScale / kTensionRatioAtFullStrike.
        // T4.24 (MB-235): the depth is the body's (energyGlideDepth).
        tensionAmtEffective_ = std::clamp(tensionModAmt_, 0.0f, 1.0f)
                             * energyGlideDepth(bodyBank_.getCurrentType());
        energyEnv_ = 0.0f;
        // Wire coupling: reset the running energy peak and gain modulation so a
        // reused voice starts tracking from scratch.
        wireEnergyPeak_ = 0.0f;
        wireGainMod_    = 1.0f;

        // Reset the amp envelope so its attack ramps from 0 instead of
        // from whatever sustain level the previous voice left behind.
        // ADSREnvelope's Hard retrigger calls enterAttack() which uses
        // output_ as the start point; without a reset, a slot that's
        // been re-used (voice steal / kit switch) inherits the prior
        // note's sustain output and the new note skips most of its
        // attack ramp.
        ampEnvelope_.reset();
        ampEnvelope_.setVelocity(velocity);
        ampEnvelope_.gate(true);
        // T8.7: the auto-release measures this note's tail from here.
        tailPeakSq_ = 0.0f;
        stealLevel_ = 0.0f;
        silentSinceSample_ = -1;
        // T5.5: a new note starts at its Level; only a change while it sounds glides.
        levelCur_ = level_;
        active_ = true;
        gainsSupplied_ = false;  // one-shot: the next note measures or is supplied anew
    }

    void noteOff() noexcept
    {
        // T1.13: a voice is released once, by MIDI or by its own auto-release
        // (autoReleaseAtGridPoint), whichever comes first; noteOn re-arms it.
        if (releaseLatched_)
            return;
        releaseLatched_ = true;
        exciterBank_.release();
        unnaturalZone_.modeInject.release();  // T6.11: the plateau decays from here
        toneShaper_.noteOff();
        ampEnvelope_.gate(false);
        // Phase 8A.5 (STK Modal idiom): accelerate modal decay by adding
        // kNoteOffReleaseRate (52 ms extra T60 at every sample rate) to every
        // mode's damping law; the bank's flushSilentModes() then retires the
        // voice once amplitudes fall below kSilenceThreshold. The bank call is
        // idempotent too, so a second release never compounds it (MB-034).
        bodyBank_.getSharedBank().raiseReleaseDecayRate(kNoteOffReleaseRate);
    }

    /// FR-114 (fix plan T2.9, ruling 2026-11-25): a MIDI note-off on a drum
    /// voice releases only a sustaining exciter (Friction's bow); the amp
    /// envelope, tone shaper and body decay naturally, so a short note plays
    /// the full hit. The voice still retires through noteOff() from its own
    /// auto-release. Every other exciter's release() is a no-op.
    ///
    /// Fix plan T4.37 (T8.3's third stop, user ruling 2026-11-26): on a
    /// sustaining exciter (Friction, Feedback) the note-off also gates the
    /// tone shaper's filter envelope off, so its release segment is heard.
    /// The amp envelope, the pitch envelope and the body keep FR-114; any
    /// other exciter's note-off stays a no-op.
    ///
    /// Fix plan T6.11: the note-off ends what the note holds: the Friction
    /// bow's held stage (a 5 ms fade, then the body rings out) and the Mode
    /// Inject plateau (it decays with its T60 law from here).
    void releaseExciter() noexcept
    {
        // Fix plan T8.7 (retirement ruling): a note that held a sustain has
        // its tail from here, so the auto-release measures the tail's peak
        // sample from the note-off (the hit's attack may lie far above it).
        if (isSustainHeld())
            tailPeakSq_ = 0.0f;
        exciterBank_.release();
        unnaturalZone_.modeInject.release();
        const ExciterType type = exciterBank_.getCurrentType();
        if (type == ExciterType::Friction || type == ExciterType::Feedback)
            toneShaper_.releaseFilterEnvelope();
    }

    /// Hard wipe of every per-voice DSP state container. Used by
    /// VoicePool::fadeOutAllVoicesForKitSwitch when the host loads a new
    /// preset (on the voice left in each main role once the sounding one
    /// fades in the shadow role), so the next noteOn against the new kit
    /// starts from a clean slate.
    ///
    /// noteOn already resets most of these per-trigger, but kit-switch
    /// is a stronger guarantee: a voice slot that's been Active without
    /// ever receiving a noteOff (typical pad-click case) still has a
    /// hot envelope and integrator state that the user can hear if the
    /// next hit lands on this slot before the body has fully decayed.
    /// This call is also safer than relying on every sub-component's
    /// reset to be exactly right: every state-bearing primitive gets
    /// touched explicitly here.
    void resetForKitSwitch() noexcept
    {
        ampEnvelope_.reset();
        bodyBank_.reset();
        setBowTaps(false);  // T6.11
        trackStrikePeak_ = false;
        secondaryBank_.reset();
        secondaryLastOutput_ = 0.0f;
        effectiveCoupling_   = 0.0f;
        exciterBank_.reset();
        noiseLayer_.reset();
        clickLayer_.reset();
        toneShaper_.reset();
        unnaturalZone_.modeInject.reset();
        unnaturalZone_.nonlinearCoupling.reset();
        // No public reset on materialMorph: it's only triggered via
        // trigger() at noteOn and (when disabled) is a no-op. Setting
        // active_ = false below ensures process() short-circuits even
        // if the morph state is non-default until the next noteOn
        // overwrites it.
        energyEnv_           = 0.0f;
        tensionAmtEffective_ = 0.0f;
        strikeRefEnergy_     = 0.0f;
        wireEnergyPeak_      = 0.0f;
        wireGainMod_         = 1.0f;
        silentSinceSample_   = -1;
        active_              = false;
    }

    /// resetForKitSwitch() plus a full re-arm of every exciter alternative
    /// (re-seeds the Impulse / Mallet RNG that reset() keeps) and of the
    /// String body (re-seeds its waveguide burst RNG, T2.11). Used by the
    /// strike-norm probe voice so a pad config measures one deterministic
    /// gain, independent of what the probe measured before. Allocation-free.
    void resetForStrikeProbe() noexcept
    {
        resetForKitSwitch();
        // T2.23: the probe's noteOn always plays the probe voice's hit 0.
        ownHitCount_       = 0;
        hasPendingHitSeed_ = false;
        exciterBank_.restartAll();
        bodyBank_.getStringBody().restart(voiceId_);
        // T3.4: the resonance make-up's probe pass plays the Mode Inject
        // series; its phases are drawn per trigger, so a probe voice starts
        // every measurement from its prepared phase generator, and a pad's
        // make-up is a function of the pad alone (StrikeNormTable).
        unnaturalZone_.modeInject.restartPhaseGenerator();
    }

    // ------------------------------------------------------------------
    // Processing
    // ------------------------------------------------------------------

    /// One sample through the production renderer (T2.1, MB-041): a
    /// one-sample processBlock, so the shell, tension, wire, pitch-envelope
    /// and retirement stages are the ones VoicePool runs.
    [[nodiscard]] float process() noexcept
    {
        float s = 0.0f;
        processBlock(&s, 1);
        return s;
    }

    // Block-level audio-thread hot path (T043 / FR-001 / FR-002 / research.md §1,
    // plus Phase 9 SIMD emergency fallback per plan.md §SIMD Emergency Fallback /
    // FR-071). Dispatches the ExciterBank and BodyBank alternatives exactly
    // ONCE per block via their withActive() / processBlock() single-dispatch
    // helpers.
    //
    // Two code paths:
    //   - FAST PATH: every exciter except FeedbackExciter. The exciter runs
    //     per-sample into a scratch buffer, then BodyBank::processBlock()
    //     routes the modal work through ModalResonatorBank::processBlock
    //     (SIMD-accelerated via Highway), then the unnatural + tone shaper +
    //     amp env post chain runs per-sample. This is the path that brings the
    //     144-combination CPU budget back under the 1.25% per-voice target.
    //
    //   - SLOW PATH: the active exciter is FeedbackExciter (needs strict
    //     per-sample body feedback per research.md §3), or a held Friction
    //     bow past its strike (fix plan T6.11, processBlockHeldBow). Keeps
    //     the original nested-visit per-sample inner loop for correctness.
    //
    // Both paths run the pitch envelope, tension, Material Morph and the wire
    // follower on the controlGridSamples() voice-time grid (T1.11): while any
    // of them is active, each chunk is cut at the next grid point and a grid
    // point retunes and snaps the bank (controlStep), so the render does not
    // depend on the host block size.
    static constexpr int kMaxBlockSize = 2048;

    void processBlock(float* out, int numSamples) noexcept
    {
        if (numSamples <= 0)
            return;

        if (!active_)
        {
            for (int i = 0; i < numSamples; ++i)
                out[i] = 0.0f;
            return;
        }

        const bool feedbackExciter =
            exciterBank_.getCurrentType() == ExciterType::Feedback;

        // Decide fast vs slow path. Only strict per-sample FeedbackExciter
        // semantics force the original nested-visit per-sample loop. The
        // pitch envelope, tension and Material Morph run on both paths on the
        // 32-sample voice-time grid with a snap (controlStep): a 20 ms sweep
        // @ 44.1 kHz gets ~28 retunes whatever the host block size.
        const bool useSlowPath = feedbackExciter;

        // Fix plan T6.11 (user ruling 2026-11-27, option A): a held Friction
        // note plays its open-loop strike on the fast path, then bows against
        // the body per sample on the slow path (processBlockHeldBow).
        FrictionExciter* const bow =
            (exciterBank_.getCurrentType() == ExciterType::Friction)
                ? &exciterBank_.frictionExciter() : nullptr;
        float railSum = 0.0f;
        if (bow != nullptr && (bow->isHoldPending() || bow->isHolding()))
        {
            railSum = processBlockHeldBow(*bow, out, numSamples);
        }
        else
        {
            setBowTaps(false);  // a held bow that ended: back to the SIMD bank
            trackStrikePeak_ = false;
            railSum = useSlowPath ? processBlockSlow(out, numSamples)
                                  : processBlockFast(out, numSamples);
        }

        // T2.2 (MB-010, MB-154): the voice's NaN rail, one check per block.
        // `railSum` sums the samples BEFORE hardClip: hardClip is std::clamp,
        // which maps +-Inf to +-1 and, under /fp:fast or -ffast-math, a NaN
        // to a bound, so the clipped output alone cannot show a poisoned
        // voice. A NaN or Inf anywhere in the block makes the sum non-finite:
        // the block is silenced and the voice wiped and retired, so it
        // neither outputs NaN nor stays active forever (flushSilentModes'
        // `energy < threshold` is false for NaN).
        if (!Krate::DSP::detail::isFinite(railSum))
        {
            std::fill(out, out + numSamples, 0.0f);
            resetForKitSwitch();
            return;
        }
    }

private:
    // Fix plan T5.5: one sample of the Level smoother. While no live Level
    // edit is gliding, levelCur_ == level_ and the output is bit-identical to
    // a constant level; the glide snaps to the target within kLevelSnap.
    [[nodiscard]] float nextLevel() noexcept
    {
        if (levelCur_ != level_)
        {
            levelCur_ += levelSmoothCoeff_ * (level_ - levelCur_);
            if (std::abs(level_ - levelCur_) <= kLevelSnap)
                levelCur_ = level_;
        }
        return levelCur_;
    }

    // FAST PATH: Phase 9 SIMD emergency fallback. The body runs at block rate
    // through ModalResonatorBank::processBlock (SIMD via Highway). The exciter
    // runs per-sample into a scratch buffer using body feedback from the
    // previous sample (within the excitation phase) OR the last body output
    // from the previous block. This matches the research.md §3 spec for
    // feedback semantics for the 5 non-feedback exciters, which do not
    // actually consume bodyFeedback (see research.md §3 and the
    // ExciterBank::process documentation). For FeedbackExciter we use the
    // slow path instead to preserve strict per-sample semantics.
    /// Returns the sum of the block's samples before hardClip (the NaN rail
    /// in processBlock).
    float processBlockFast(float* out,
                           int numSamples) noexcept
    {
        float railSum = 0.0f;
        // Scratch buffers live as DrumVoice members so we don't pay a large
        // stack allocation per processBlock call (audio-thread friendly).
        float* excScratch   = excScratch_.data();
        float* bodyScratch  = bodyScratch_.data();
        float* noiseScratch = noiseScratch_.data();
        float* clickScratch = clickScratch_.data();

        int offset = 0;
        int remaining = numSamples;
        float lastBody = bodyBank_.getLastOutput();
        // T1.11: while a modulation runs, cut every chunk at the next point
        // of the voice-time control grid; a chunk that starts on one runs
        // controlStep first. Without modulation the chunking is unchanged.
        const bool gridActive = isControlGridActive();

        while (remaining > 0)
        {
            // Block-rate T4.7: retirement is decided at the chunk start, at a
            // point of voice time; from there the call outputs zeros.
            if (retireAtGridPoint())
            {
                std::fill(out + offset, out + numSamples, 0.0f);
                break;
            }
            // T1.13: the auto-release acts at the chunk start, and the chunk
            // ends at the next grid point where it could act.
            autoReleaseAtGridPoint();
            int chunk = remaining < kMaxBlockSize ? remaining : kMaxBlockSize;
            chunk = autoReleaseChunk(chunk);
            chunk = retirementChunk(chunk);
            if (gridActive)
                chunk = beginControlChunk(bodyBank_.getSharedBank(), chunk);

            // --- Exciter phase: per-sample into scratch. ------------------
            // Single std::visit on the exciter for the whole chunk.
            exciterBank_.withActive([&](auto& exciter) noexcept {
                for (int i = 0; i < chunk; ++i)
                {
                    // Non-feedback exciters ignore bodyFeedback; passing
                    // lastBody here is harmless for them.
                    excScratch[i] = exciter.process(lastBody);
                }
            });

            // --- Always-on click transient: write to scratch, apply the
            // Phase 7 standalone gain, then route half-amplitude into
            // excitation (drives body modes) and full-amplitude directly
            // into the output (audible thwack) in the post chain below.
            clickLayer_.processBlock(clickScratch, chunk);
            {
                const float gain = clickLayer_.standaloneGain();
                for (int i = 0; i < chunk; ++i)
                    clickScratch[i] *= gain;
            }
            // T4.38 (QA): clickDriveGain_ = 0.5 x the direct gain (0.5 at
            // full velocity and without a measured strike level).
            for (int i = 0; i < chunk; ++i)
                excScratch[i] += clickScratch[i] * clickDriveGain_;
            // T4.13: the direct (audible) click follows the strike level.
            if (clickDirectGain_ != 1.0f)
            {
                for (int i = 0; i < chunk; ++i)
                    clickScratch[i] *= clickDirectGain_;
            }

            // --- Body phase: block-rate SIMD path. ------------------------
            // Single std::visit on the body; the body implementations route
            // to ModalResonatorBank::processBlock (SIMD) internally.
            bodyBank_.processBlock(bodyScratch, excScratch, chunk);
            lastBody = bodyScratch[chunk - 1];
            // T6.11: the held bow's level reference, the strike's body peak.
            if (trackStrikePeak_)
            {
                for (int i = 0; i < chunk; ++i)
                    frictionStrikePeak_ = std::max(frictionStrikePeak_, std::fabs(bodyScratch[i]));
            }

            // --- Phase 8D: secondary (shell) bank with scalar coupling. --
            // Only when the secondary bank was configured at noteOn (a
            // shortcut that keeps the default path zero-overhead). The
            // feedforward coupling reads this chunk's primary output
            // (bodyScratch, filled just above), sample for sample, as the
            // slow path (processBlockSlow) does per sample. The head pair
            // doublets come from the head modes themselves (Head Coupling,
            // fix plan T4.20, membrane_mapper.h), not from this shell stage.
            if (effectiveCoupling_ > 0.0f)
            {
                float* secExc = secondaryExcScratch_.data();
                float* secOut = secondaryOutScratch_.data();
                // Secondary excitation = primary body samples * coupling.
                // This is feedforward (body → shell), not feedback.
                for (int i = 0; i < chunk; ++i)
                    secExc[i] = bodyScratch[i] * effectiveCoupling_;
                secondaryBank_.processBlock(secExc, secOut, chunk);
                // Mix shell output into the audible body output. This is
                // passive (additive only, no return path into the body's
                // modal excitation). The shell still rings audibly --
                // user keeps the snare/tom shell character -- but it
                // can't pump energy back into the body.
                //
                // The previous closed-loop topology (`excScratch += secOut
                // * coupling/2`) created a feedback loop body↔shell whose
                // peak loop gain at frequency-aligned modes was
                //     coupling² · 0.5 · Q_body · Q_shell
                // which with typical body Q ≈ 30 and shell Q ≈ 6 and the
                // hard-clamped max coupling of 0.25 reached ≈ 5 (≫ 1).
                // That violated the Nyquist criterion for the loop, and
                // any frequency where body and shell modes happened to
                // align became a self-sustained oscillator -- exactly
                // the user-reported "continuous beep with no envelope"
                // on bayan / dayan / ride / crash. Standard physical-
                // modelling literature (Bilbao, Karjalainen, et al.)
                // requires passive coupling for stability; we drop the
                // feedback path entirely. Shell still drives the body
                // forward (body → shell input), but shell energy can
                // only leave through the audible mix and the shell's own
                // damping law -- never back through the body bank.
                for (int i = 0; i < chunk; ++i)
                    bodyScratch[i] += secOut[i];     // mix into output (passive)
                secondaryLastOutput_ = secOut[chunk - 1];
                lastBody = bodyScratch[chunk - 1];
            }

            // --- Parallel noise layer (Phase 7). -------------------------
            // Writes to noiseScratch independently of the body, then applies
            // the Phase 7 standalone calibration gain so the layer is
            // audible at moderate mix values. Per-sample post chain sums it
            // into the body output before the UnnaturalZone chain so
            // ModeInject / NonlinearCoupling / ToneShaper treat the combined
            // signal.
            // Mix 0 (MB-048): the layer is silent, so skip it and the gain
            // pass and just zero the scratch once.
            if (noiseLayer_.mix() <= 0.0f)
            {
                std::fill(noiseScratch, noiseScratch + chunk, 0.0f);
            }
            else
            {
                noiseLayer_.processBlock(noiseScratch, chunk);
                // Wire coupling: wireGainMod_ (from the modal energy at the
                // last control-grid point) scales the buzz so it tracks the head.
                // 1.0 when coupling is off => bit-exact legacy path.
                const float gain =
                    noiseLayer_.standaloneGain() * noiseLayerGain_ * wireGainMod_;
                for (int i = 0; i < chunk; ++i)
                    noiseScratch[i] *= gain;
            }

            // --- Post chain: unnatural -> tone shaper -> env * level. -----
            // Hoist the modeInject / nonlinearCoupling amount==0 checks out
            // of the inner loop so the compiler can aggressively dead-code
            // eliminate the UN side of the chain when the UN zone is fully
            // off. This is the common default-off Phase 1 case (FR-055).
            const bool modeInjectActive =
                unnaturalZone_.modeInject.getAmount() != 0.0f;
            const bool couplingActive =
                unnaturalZone_.nonlinearCoupling.getAmount() != 0.0f;

            // Fix plan T6.11 cost follow-up: the chain runs stage by stage over
            // the chunk (the Unnatural Zone into excScratch, which the body has
            // consumed; the tone shaper's block pass; envelope and level).
            // Every stage sees the same samples in the same order as one
            // per-sample loop of the whole chain, so the output is the same,
            // but the tone shaper's long per-sample chain no longer holds up
            // the others.
            float* const post = excScratch;
            if (!modeInjectActive && !couplingActive)
            {
                // Default-off fast lane: no UN per-sample work at all.
                // combined = body + noise_layer + click_layer (direct).
                for (int i = 0; i < chunk; ++i)
                    post[i] = bodyScratch[i] + noiseScratch[i] + clickScratch[i];
            }
            else
            {
                for (int i = 0; i < chunk; ++i)
                {
                    const float combined = bodyScratch[i] + noiseScratch[i] + clickScratch[i];
                    const float injected = combined + unnaturalZone_.modeInject.process();
                    post[i] = unnaturalZone_.nonlinearCoupling.processSample(injected);
                }
            }
            toneShaper_.processBlock(post, chunk);
            for (int i = 0; i < chunk; ++i)
            {
                const float env = ampEnvelope_.process();
                const float y   = post[i] * env * nextLevel();
                railSum += y;
                out[offset + i] = Krate::DSP::hardClip(y);
            }

            trackQuietRun(out + offset, chunk);
            controlClock_.advance(static_cast<std::size_t>(chunk));
            offset    += chunk;
            remaining -= chunk;
        }
        return railSum;
    }

    // SLOW PATH: per-sample inner loop. Used when FeedbackExciter is the
    // active exciter (strict per-sample body-feedback semantics required per
    // research.md §3) and for a held Friction bow (T6.11). The pitch envelope, tension, Material Morph and the
    // wire follower run on the same 32-sample voice-time control grid as the
    // fast path (T1.11): while one is active the block is cut into sub-chunks
    // at the grid points, each with its own block-rate smoothing pass.
    /// Returns the sum of the block's samples before hardClip (the NaN rail
    /// in processBlock).
    float processBlockSlow(float* out,
                           int numSamples) noexcept
    {
        float railSum = 0.0f;
        const bool gridActive = isControlGridActive();

        // Phase 8D secondary (shell) bank gate, mirrored from the fast path.
        // Computed once per block; when engaged the per-sample loop drives a
        // feedforward body -> shell coupling and mixes the shell output back
        // into the audible signal (passive: no return path into the body's
        // modal excitation, so it cannot self-oscillate at any coupling value).
        const bool secondaryActive = effectiveCoupling_ > 0.0f;

        // Nested single-visit: one std::visit on the exciter, one on the body.
        // Inside both visits we hold typed references so every sample call is
        // a direct non-virtual call — no per-sample variant dispatch.
        exciterBank_.withActive([this, out, numSamples, gridActive, secondaryActive,
                                 &railSum](auto& exciter) noexcept {
            bodyBank_.withActive(
                [this, out, numSamples, gridActive, secondaryActive, &railSum, &exciter](
                    auto& body, Krate::DSP::ModalResonatorBank& sharedBank) noexcept {
                    float lastBody  = bodyBank_.getLastOutput();
                    float lastShell = secondaryLastOutput_;
                    float blockSum  = 0.0f;
                    int offset = 0;
                    while (offset < numSamples)
                    {
                        // T1.11: one sub-chunk per control-grid interval while a
                        // modulation runs; the whole block otherwise.
                        // T1.13: the auto-release acts at the sub-chunk start,
                        // and the sub-chunk ends at the next grid point where
                        // it could act.
                        // Block-rate T4.7: retirement at the sub-chunk start.
                        if (retireAtGridPoint())
                        {
                            std::fill(out + offset, out + numSamples, 0.0f);
                            break;
                        }
                        autoReleaseAtGridPoint();
                        int len = autoReleaseChunk(numSamples - offset);
                        len = retirementChunk(len);
                        if (gridActive)
                            len = beginControlChunk(sharedBank, len);

                        // Phase 9 perf: hoist the modal bank's coefficient
                        // smoothing out of the per-sample inner loop. Without this
                        // the slow path's per-sample processSample() smooths
                        // 3 floats * numModes per sample, which after the Phase 8B
                        // mode-count bump (membrane 16->48, plate 16->48,
                        // shell 12->32) blew the FeedbackExciter combo's per-voice
                        // CPU budget. processSampleNoSmooth() below pairs with
                        // this single block-rate prepare and additionally routes
                        // through the SIMD modal kernel when bow taps are off.
                        sharedBank.prepareBlockSmoothing();

                        // Audit M-6: the secondary (shell) bank must run on the
                        // slow path too -- it was previously dropped, so
                        // FeedbackExciter + coupling pads silently lost all shell
                        // character. Use the same block-rate smoothing hoist as the
                        // body bank so the 24-mode shell doesn't reintroduce per-
                        // sample smoothing cost on the budget-sensitive slow path.
                        if (secondaryActive)
                            secondaryBank_.prepareBlockSmoothing();
                        // Fix plan T6.11 cost follow-up: only the exciter and
                        // the body close a loop sample by sample (the Feedback
                        // exciter's and the held bow's), so the sub-chunk runs
                        // in two passes: the loop (click, exciter, body) per
                        // sample into bodyScratch_ / clickScratch_, then the rest
                        // of the chain stage by stage (shell, noise layer and the
                        // Unnatural Zone into excScratch_, the tone shaper's
                        // block pass, envelope and level). Every stage sees the
                        // same samples in the same order as one per-sample loop
                        // of the whole chain, so the output is the same, but the
                        // tone shaper's long per-sample chain no longer holds up
                        // the loop. Cost round 2: a NoiseBody's wash does not
                        // depend on the excitation either, so it is rendered
                        // ahead of the loop (NoiseBody::renderWash, the same
                        // samples) and the loop only adds it.
                        float* const bodyBuf  = bodyScratch_.data();
                        float* const clickBuf = clickScratch_.data();
                        float* const post     = excScratch_.data();
                        int p = offset;
                        constexpr bool kWashBody =
                            std::is_same_v<std::decay_t<decltype(body)>, NoiseBody>;
                        float* const washBuf = noiseScratch_.data();
                        while (p < offset + len)
                        {
                            const int n = std::min(kMaxBlockSize, offset + len - p);
                            if constexpr (kWashBody)
                                body.renderWash(washBuf, n);
                            for (int j = 0; j < n; ++j)
                            {
                                const float clickSample =
                                    clickLayer_.processSample() * clickLayer_.standaloneGain();
                                // T6.11: a held bow's level detector reads the body output.
                                if constexpr (std::is_same_v<std::decay_t<decltype(exciter)>, FrictionExciter>)
                                    exciter.setBodyOutput(lastBody);
                                const float excMain =
                                    exciter.process(exciterFeedback(exciter, body, sharedBank, lastBody));
                                const float exc     = excMain + clickSample * clickDriveGain_;
                                float bodyOut = 0.0f;
                                if constexpr (kWashBody)
                                    bodyOut = body.processSampleNoSmoothWithWash(sharedBank, exc, washBuf[j]);
                                else
                                    bodyOut = body.processSampleNoSmooth(sharedBank, exc);
                                lastBody    = bodyOut;
                                bodyBuf[j]  = bodyOut;
                                clickBuf[j] = clickSample;
                            }

                            // Phase 8D shell stage (slow path). Feedforward
                            // body -> shell, then a passive additive mix into the
                            // body signal -- identical topology to the fast path
                            // (processBlockFast). No return path into the body
                            // excitation.
                            if (secondaryActive)
                            {
                                for (int j = 0; j < n; ++j)
                                {
                                    lastShell = secondaryBank_.processSampleNoSmooth(
                                        bodyBuf[j] * effectiveCoupling_);
                                    bodyBuf[j] += lastShell;
                                }
                            }

                            // Parallel noise layer (Phase 7) sums into body
                            // output before the UnnaturalZone chain; click layer
                            // is mixed directly so it's heard as a transient.
                            // UnnaturalZone chain per contract: body + modeInject
                            // -> nonlinear coupling -> tone shaper -> env x level.
                            for (int j = 0; j < n; ++j)
                            {
                                const float noiseSample =
                                    noiseLayer_.processSample() * noiseLayer_.standaloneGain()
                                    * noiseLayerGain_ * wireGainMod_;
                                const float combinedBody =
                                    bodyBuf[j] + noiseSample + clickBuf[j] * clickDirectGain_;
                                const float injected = combinedBody + unnaturalZone_.modeInject.process();
                                post[j] = unnaturalZone_.nonlinearCoupling.processSample(injected);
                            }
                            toneShaper_.processBlock(post, n);
                            for (int j = 0; j < n; ++j)
                            {
                                const float env = ampEnvelope_.process();
                                const float y   = post[j] * env * nextLevel();
                                blockSum += y;
                                out[p + j]  = Krate::DSP::hardClip(y);
                            }
                            p += n;
                        }
                        trackQuietRun(out + offset, len);
                        controlClock_.advance(static_cast<std::size_t>(len));
                        offset += len;
                    }
                    // T1.7 (MB-027): processSampleNoSmooth never culls silent
                    // modes; the shared bank is flushed at the points of voice
                    // time where retirement is decided (retireAtGridPoint),
                    // so the active-mode count still reaches 0 and the voice
                    // retires. Block-rate T4.9 (BR-207): no flush at the end
                    // of the call. It zeroed the modes under the silence
                    // threshold wherever the host ended its block, and the
                    // Feedback exciter's loop through the body grew that into
                    // a -50 dB re peak difference between 32-sample and
                    // 512-sample blocks. The shell bank's flush went with it:
                    // nothing reads its active modes.
                    bodyBank_.setLastOutput(lastBody);
                    if (secondaryActive)
                        secondaryLastOutput_ = lastShell;
                    railSum = blockSum;
                });
        });
        return railSum;
    }

    // Fix plan T6.11 (user ruling 2026-11-27, option A): a held Friction
    // note. The open-loop strike (FrictionExciter::samplesUntilHold() samples
    // from the note-on) renders on the fast path exactly as an unheld hit;
    // the chunk is cut where the held stage starts, so the switch lands on
    // the same voice sample at every host block size. From there the bow
    // reads the body's velocity every sample, so the voice runs the slow
    // path, with the bank's bowed-mode taps on (still the SIMD bank kernel:
    // BodyBank enables setBowInjectionThroughInputGains).
    // Returns the sum of the block's samples before hardClip.
    float processBlockHeldBow(FrictionExciter& bow, float* out, int numSamples) noexcept
    {
        float railSum = 0.0f;
        int done = 0;
        if (bow.isHoldPending())
        {
            const int strike = std::min(numSamples, bow.samplesUntilHold());
            if (strike > 0)
                railSum += processBlockFast(out, strike);
            done = strike;
        }
        if (done < numSamples)
        {
            if (bow.isHoldPending())
            {
                // T9.68: the expected strike peak, where measured.
                bow.setStrikePeak(frictionExpectedPeak_ > 0.0f ? frictionExpectedPeak_ : frictionStrikePeak_);
                trackStrikePeak_ = false;
            }
            setBowTaps(true);
            railSum += processBlockSlow(out + done, numSamples - done);
        }
        return railSum;
    }

    /// T6.11: the note holds a sustain that only its note-off ends: the
    /// Friction bow (armed for the strike, or in its held stage) or a sounding
    /// Mode Inject plateau.
    [[nodiscard]] bool isSustainHeld() noexcept
    {
        if (exciterBank_.getCurrentType() == ExciterType::Friction)
        {
            const FrictionExciter& bow = exciterBank_.frictionExciter();
            if (bow.isHoldPending() || bow.isHolding())
                return true;
        }
        return unnaturalZone_.modeInject.isHeld()
            && unnaturalZone_.modeInject.getAmount() != 0.0f;
    }

    /// T6.11: switch the shared bank's bowed-mode velocity taps
    /// (ModalResonatorBank::setBowModeActive). On, the bank also runs its
    /// velocity taps after each sample (the bow force enters through the
    /// input gains: BodyBank's setBowInjectionThroughInputGains); off (every
    /// other note), the bank is untouched.
    void setBowTaps(bool on) noexcept
    {
        if (bowTapsOn_ == on)
            return;
        bowTapsOn_ = on;
        bodyBank_.getSharedBank().setBowModeActive(on);
    }

    /// The feedback argument of the slow path's exciter.process(): the body's
    /// last output for every exciter (the Feedback exciter's loop), the
    /// body's velocity at the bow point for Friction (T6.11): the bank's
    /// bowed-mode taps, or the String waveguide's feedback velocity scaled
    /// by the String's output gain (the taps read the bank's output, which
    /// carries its output gain), so both are in body-output units.
    template <typename Exciter, typename Body>
    [[nodiscard]] static float exciterFeedback(
        const Exciter& /*exciter*/, [[maybe_unused]] const Body& body,
        [[maybe_unused]] const Krate::DSP::ModalResonatorBank& sharedBank,
        [[maybe_unused]] float lastBody) noexcept
    {
        if constexpr (std::is_same_v<Exciter, FrictionExciter>)
        {
            if constexpr (std::is_same_v<Body, StringBody>)
                return body.string_.getFeedbackVelocity() * body.outputGain_;
            else
                return sharedBank.getFeedbackVelocity();
        }
        else
        {
            return lastBody;
        }
    }

public:

    /// Phase 8A.5: voice lifetime now tracks the modal bank, not the amp
    /// envelope. The bank's flushSilentModes() pass (at the end of each fast
    /// path chunk and at the retirement points of voice time) retires modes
    /// below kSilenceThreshold; this accessor
    /// reports the aggregate voice-active flag maintained by processBlock.
    [[nodiscard]] bool isActive() const noexcept { return active_; }

    /// T4.5 (BR-081): the level Quietest voice stealing compares, a follower
    /// of |output| advanced per sample in voice time (attack instant, release
    /// kStealLevelReleaseMs), so it does not depend on the render-call length.
    [[nodiscard]] float stealLevel() const noexcept { return stealLevel_; }

    /// T1.6: VoicePool calls this on a slot's main voice right before it
    /// re-configures the voice for a new note (applyPadConfigToSlot, then
    /// noteOn). A retriggered or re-acquired voice can still read active, and
    /// then every guarded body setter re-maps the modes that noteOn re-maps
    /// anyway. noteOn sets the flag again.
    void markInactiveForNoteOn() noexcept { active_ = false; }

    // ------------------------------------------------------------------
    // Phase 1 parameter setters (unchanged API; FR-007)
    // ------------------------------------------------------------------

    void setMaterial(float v) noexcept
    {
        material_ = v;
        if (active_)
            updateModalParameters();
    }

    void setSize(float v) noexcept
    {
        size_ = v;
        if (active_)
            updateModalParameters();
    }

    void setDecay(float v) noexcept
    {
        decay_ = v;
        if (active_)
            updateModalParameters();
    }

    void setStrikePosition(float v) noexcept
    {
        strikePos_ = v;
        if (active_)
            updateModalParameters();
    }

    /// The voice's output level. A note starts at it (noteOn); a change while
    /// the voice sounds (fix plan T5.5, a live Level edit) glides to it over
    /// a one-pole of kLevelSmoothMs, so a step cannot click.
    void setLevel(float v) noexcept { level_ = v; }

    // ------------------------------------------------------------------
    // Phase 2 setters
    // ------------------------------------------------------------------

    void setExciterType(ExciterType type) noexcept
    {
        exciterBank_.setExciterType(type);
    }

    void setBodyModel(BodyModelType type) noexcept
    {
        bodyBank_.setBodyModel(type);
    }

    /// Test-only accessor to the body bank (for verifying internal state
    /// from unit tests). Not part of the public API.
    BodyBank& getBodyBankForTest() noexcept { return bodyBank_; }

    /// Test-only accessor to the secondary (shell) bank (fix plan T4.19).
    const Krate::DSP::ModalResonatorBank& getSecondaryBankForTest() const noexcept
    {
        return secondaryBank_;
    }

    // ------------------------------------------------------------------
    // Phase 7 setters (parallel noise layer + always-on click transient)
    // ------------------------------------------------------------------
    /// Fix plan T5.5: a sounding voice's layer follows the mix at once
    /// (NoiseLayer::setLiveMix); the next noteOn configures it from the params.
    void setNoiseLayerMix(float v) noexcept
    {
        noiseLayerParams_.mix = v;
        if (active_)
            noiseLayer_.setLiveMix(v);
    }
    void setNoiseLayerCutoff(float v) noexcept    { noiseLayerParams_.cutoff    = v; }
    void setNoiseLayerResonance(float v) noexcept { noiseLayerParams_.resonance = v; }
    void setNoiseLayerDecay(float v) noexcept     { noiseLayerParams_.decay     = v; }
    void setNoiseLayerColor(float v) noexcept     { noiseLayerParams_.color     = v; }
    /// Snare-body fix: per-pad multiplier on the standalone noise-layer gain
    /// (default 1.0). Lets a snare push its wire buzz to near-body level, which
    /// the mix knob + global -18 dBFS ceiling cannot reach on their own.
    void setNoiseLayerGain(float v) noexcept      { noiseLayerGain_ = v; }
    /// Wire coupling: 0 = independent buzz envelope (legacy, bit-exact), 1 =
    /// buzz amplitude fully tracks the body's modal-energy envelope (snare wires
    /// driven by head motion). A follower on the gain-invariant modal
    /// amplitude^2 (getModalAmplitudeSq), stepped on the control grid.
    void setWireCoupling(float v) noexcept        { wireCoupling_ = std::clamp(v, 0.0f, 1.0f); }

    void setClickLayerMix(float v) noexcept        { clickLayerParams_.mix        = v; }
    void setClickLayerContactMs(float v) noexcept  { clickLayerParams_.contactMs  = v; }
    void setClickLayerBrightness(float v) noexcept { clickLayerParams_.brightness = v; }

    // ------------------------------------------------------------------
    // Phase 8A setters (per-mode damping law)
    // ------------------------------------------------------------------
    /// Set normalised [0,1] b1 override, or -1.0f to keep the legacy
    /// decay-derived value (bit-identical to Phase 1).
    void setBodyDampingB1(float v) noexcept
    {
        bodyDampingB1_ = v;
        if (active_)
            updateModalParameters();
    }

    void setBodyDampingB3(float v) noexcept
    {
        bodyDampingB3_ = v;
        if (active_)
            updateModalParameters();
    }

    // ------------------------------------------------------------------
    // Phase 8C setters (air-loading + per-mode scatter)
    // ------------------------------------------------------------------
    void setAirLoading(float v) noexcept
    {
        airLoading_ = v;
        if (active_)
            updateModalParameters();
    }

    void setModeScatter(float v) noexcept
    {
        modeScatter_ = v;
        if (active_)
            updateModalParameters();
    }

    /// Fix plan T4.7 (MB-252): Kettle amount [0, 1] of the Membrane's
    /// radiation damping keyed by mode order (0 = the plain damping law).
    void setKettle(float v) noexcept
    {
        kettle_ = std::clamp(v, 0.0f, 1.0f);
        if (active_)
            updateModalParameters();
    }

    /// Fix plan T4.11 (MB-213): NoiseBody's mode cloud, float-as-bool
    /// (>= 0.5 = Dense, the 250 Hz law; else Sparse, the 1500 Hz law).
    /// Re-maps a ringing voice as setSize does.
    void setNoiseCloud(float v) noexcept
    {
        noiseCloud_ = std::clamp(v, 0.0f, 1.0f);
        if (active_)
            updateModalParameters();
    }

    /// Fix plan T4.20 (MB-231): Head Coupling [0, 1], the Membrane's two-mass
    /// head pair (Bodies::applyHeadPairs, membrane_mapper.h); 0 = no pair.
    /// Re-maps a ringing voice as setKettle does.
    void setHeadCoupling(float v) noexcept
    {
        headCoupling_ = std::clamp(v, 0.0f, 1.0f);
        if (active_)
            updateModalParameters();
    }

    /// Fix plan T4.20: the upper (anti-phase) mode of a head pair whose lower
    /// mode sits at `f` Hz, at Head Coupling `c` (the (0,1) law; see
    /// Bodies::headPairUpperHz).
    [[nodiscard]] static float headPairUpperHz(float f, float c) noexcept
    {
        return Bodies::headPairUpperHz(f, c, Bodies::kHeadPairFcRatio01);
    }

    /// Fix plan T4.36 (MB-284): Body Trim in dB, a gain on the body path
    /// after the strike ceiling (T4.25): it multiplies the body's output gain
    /// that noteOn sets (the modal bank's, or the String's), so the shell and
    /// every stage after the body hear it, and the strike-norm gain and its
    /// ceiling stay as measured (T3.4: the tone shaper's resonance make-up is
    /// measured at the trimmed level, so a trim change re-measures it).
    /// Applied from the next noteOn. Exactly unity at 0 dB by a branch.
    void setBodyTrimDb(float db) noexcept
    {
        bodyTrimGain_ = (db == 0.0f) ? 1.0f : Krate::DSP::dbToGain(db);
    }

    /// T4.36: the T4.25 level factor (min(kStrikeCeiling, reference /
    /// reference-strike gain)) of the voice's own last strike-norm
    /// measurement: 1 for the String body. Not updated by gains VoicePool
    /// supplies (setSuppliedStrikeNormGains). The state codec reads it to give
    /// a state saved before the ceiling the Body Trim that keeps its old body
    /// level.
    [[nodiscard]] float lastStrikeLevelFactor() const noexcept { return strikeNormLevelFactor_; }

    /// Fix plan T4.39: the 48 kHz reference of a measurement at another rate.
    /// The level factor (strikeLevelFactor) and the strike-level curve
    /// (measureStrikeLevelSteps) are ratios of two probes of the same body:
    /// probed at the host rate they read the body's sampled response, which
    /// differs from the 48 kHz one by up to several dB on a noise-driven
    /// NoiseBody (Acoustic Studio Kit 49's curve read -0.75 dB at v100 at
    /// 48 kHz and -5.69 dB at 96 kHz), and a factor at the strike ceiling at
    /// one rate fell under it at the other. The per-configuration gain is a
    /// peak normalisation: the sampled peak of a noise-driven body moves with
    /// the rate (NoiseBurst pads read -1.9 to +2.1 dB off the bank's rate law
    /// at 96 kHz, every Impulse / Mallet pad within 0.1 dB of it), and so
    /// are the shell gain's real-drive cap and the resonance make-up (Trap
    /// Modern 38's make-up read -0.21 dB at 48 kHz, -3.64 dB at 96 kHz). Set
    /// before a probe noteOn, this voice takes the level factor and the
    /// curve points of `ref` (measured by a voice prepared at
    /// kLevelReferenceRate on the same configuration) instead of probing
    /// them, and, where they are > 0, the resonance make-up and the
    /// per-configuration and shell gains, the gains at the rate law of the
    /// rate-invariant bank (ModalResonatorBank::setRateInvariantExcitation:
    /// a strike sampled at fs drives the bank fs / 48 kHz harder, so a gain
    /// is the 48 kHz gain x 48 kHz / fs; a String body takes configGain as
    /// its whole gain, unchanged). The probe strike still runs here
    /// for the tension reference; a curve point of 0 is still probed here.
    /// Cleared by clearReferenceRateLevels(); StrikeNormTable sets it around
    /// each measurement.
    static constexpr double kLevelReferenceRate = 48000.0;
    void setReferenceRateLevels(const RateReferenceLevels& ref) noexcept
    {
        refRate_          = ref;
        hasRefRateLevels_ = true;
        invalidateStrikeNormCache();
    }
    /// T4.39: the per-configuration gain of the last strike-norm measurement,
    /// before the level factor (the String body's whole gain).
    [[nodiscard]] float lastStrikeConfigGain() const noexcept { return strikeNormConfigGain_; }
    void clearReferenceRateLevels() noexcept
    {
        if (!hasRefRateLevels_)
            return;
        hasRefRateLevels_ = false;
        invalidateStrikeNormCache();
    }

    /// T4.36 test hook: with `on`, the level factor is still measured (the
    /// note is the same strike) but forced to 1, so the strike-norm gain is
    /// the plain per-configuration gain, as before the strike ceiling (T4.25):
    /// a test can render a pad's old body level. Forgets the cached gain.
    void setStrikeLevelFactorBypassForTest(bool on) noexcept
    {
        levelFactorBypassed_ = on;
        invalidateStrikeNormCache();
    }

    /// T8.7 test hook (fifth-stop ruling, user 2026-11-28): with `on`, the
    /// auto-release (autoReleaseAtGridPoint) never fires, so a test can read
    /// a tail's decay untruncated. Off by default; nothing else changes.
    void setAutoReleaseBypassForTest(bool on) noexcept { autoReleaseBypassed_ = on; }

    // ------------------------------------------------------------------
    // Phase 8D setters (head <-> shell coupling)
    // ------------------------------------------------------------------
    void setCouplingStrength(float v)  noexcept { couplingStrength_  = v; }
    void setSecondaryEnabled(float v)  noexcept { secondaryEnabled_  = v; }
    void setSecondarySize(float v)     noexcept { secondarySize_     = v; }
    void setSecondaryMaterial(float v) noexcept { secondaryMaterial_ = v; }

    // ------------------------------------------------------------------
    // Phase 8E setter (nonlinear tension modulation / pitch glide)
    // ------------------------------------------------------------------
    void setTensionModAmt(float v) noexcept { tensionModAmt_ = v; }

    /// Phase 7 bug-fix: plumb PadConfig::noiseBurstDuration (normalized) into
    /// the NoiseBurstExciter so the host-side parameter finally takes effect.
    void setNoiseBurstContactMs(float v) noexcept
    {
        exciterBank_.setNoiseBurstContactMs(v);
    }

    /// Audit findings 3-5: plumb the secondary exciter parameters (FM Ratio,
    /// Feedback Amount, Friction Pressure) through to their exciters so the
    /// host-side knobs finally take effect. Normalized [0,1] in every case.
    void setFMRatio(float v) noexcept { exciterBank_.setFMRatio(v); }
    void setFeedbackAmount(float v) noexcept { exciterBank_.setFeedbackAmount(v); }
    void setFrictionPressure(float v) noexcept { exciterBank_.setFrictionPressure(v); }

    [[nodiscard]] ToneShaper& toneShaper() noexcept { return toneShaper_; }
    [[nodiscard]] UnnaturalZone& unnaturalZone() noexcept { return unnaturalZone_; }

    /// Body-type-aware natural fundamental frequency (Hz), computed at the
    /// last noteOn(). Exposed so tests can verify that ToneShaper / ModeInject
    /// see the correct f0 for the active body model (not just the membrane
    /// value). Returns 0 before the first noteOn().
    [[nodiscard]] float getNaturalFundamentalHz() const noexcept
    {
        return naturalFundamentalHz_;
    }

    // Exposed for testing and state helpers
    [[nodiscard]] const ExciterBank& exciterBank() const noexcept { return exciterBank_; }
    [[nodiscard]] const BodyBank& bodyBank() const noexcept { return bodyBank_; }

    /// Fix plan T4.1 (MB-232, MB-258): the RESTING modes of the pad this voice
    /// is configured for (applyPadConfigToVoice), for the cross-pad coupling
    /// receivers (PadReceiverBank). An idle drum answers a neighbour at its
    /// own modes, with its own damping (Fletcher & Rossing, The Physics of
    /// Musical Instruments, 2nd ed., 1998, §18.10), so these are the modes
    /// the pad rings at when struck, at the pitch it settles at (T2.17,
    /// MB-068): the pitch envelope's END Hz when the envelope is on, else the
    /// natural (Size-derived) fundamental.
    ///   * Modal bodies: the body's own mapper (the same mapModalBody the
    ///     note-on uses), scaled to the settled pitch and pushed through the
    ///     shared modal bank, so stretch, scatter, Nyquist culling and the
    ///     damping law (b1 + b3 f^2, Kettle, Decay Skew) are the ones the pad
    ///     plays. Writes the first `maxModes` active modes below `maxHz`.
    ///   * String: the waveguide's f0 and its harmonics, each decaying with
    ///     the StringMapper's T60 (the HF decay term is not modelled here).
    /// `freqHz[k]` is in Hz; `radius[k]` is the mode's per-sample amplitude
    /// decay exp(-rate_k / fs), the bank's own convention. Returns the count.
    /// Configures this voice's shared modal bank: call it only on a voice
    /// that is not sounding (the receivers' private scratch voice).
    int restModesForCoupling(float* freqHz, float* radius, int maxModes,
                             float maxHz) noexcept
    {
        const BodyModelType t = bodyBank_.getPendingType();
        VoiceCommonParams p = makeBodyParams(material_);
        p.maxModes = (exciterBank_.getPendingType() == ExciterType::Feedback)
            ? Bodies::NoiseBodyMapper::kFeedbackModeCap : 0;
        const float naturalHz = Bodies::naturalFundamentalHz(
            t, size_, Bodies::isDenseNoiseCloud(noiseCloud_));
        const float settledHz = toneShaper_.isPitchEnvActive()
            ? toneShaper_.getPitchEnvEndHz()
            : naturalHz;
        const float fs = static_cast<float>(sampleRate_);
        int count = 0;
        if (t == BodyModelType::String)
        {
            // decayTime is the waveguide's T60 (StringMapper:
            // hfDecayTime = 60 / (60 / decayTime + Dhf), both T60s).
            const float t60  = std::max(Bodies::StringMapper::map(p, 0.0f).decayTime, 1e-3f);
            const float rate = 6.907755f / t60;  // ln(1000) / T60
            const float r    = std::exp(-rate / fs);
            for (int k = 0; k < maxModes; ++k)
            {
                const float f = settledHz * static_cast<float>(k + 1);
                if (f >= maxHz)
                    break;
                freqHz[count] = f;
                radius[count] = r;
                ++count;
            }
            return count;
        }

        const Bodies::MapperResult m = mapModalBody(t, p, /*pitchHz*/ 0.0f);
        const float ratio = naturalHz > 0.0f ? settledHz / naturalHz : 1.0f;
        float scaled[Bodies::MapperResult::kMaxModes];
        for (int k = 0; k < m.numPartials; ++k)
            scaled[k] = m.frequencies[k] * ratio;
        auto& bank = bodyBank_.getSharedBank();
        bank.setModes(scaled, m.amplitudes, m.numPartials, m.damping, m.stretch,
                      m.scatter, m.extraDecayRateOrNull(), m.decayRateScaleOrNull());
        const float* radii = bank.getRadiusTargets();
        for (int k = 0; k < bank.getNumModes() && count < maxModes; ++k)
        {
            const float f = bank.getModeFrequency(k);
            if (f <= 0.0f || f >= maxHz)
                continue;
            freqHz[count] = f;
            radius[count] = radii[k];
            ++count;
        }
        return count;
    }

private:
    // Probe window (MB-263): render at least `minSec`; then stop once no new
    // maximum has appeared for 10 ms, and at the latest after 100 ms. A slow
    // ring-up (Mallet / Plate and Mallet / Bell peak at 40-48 ms) keeps setting
    // new maxima, so the window grows with it instead of cutting it at 30 ms.
    // The primary-body probe renders the whole 100 ms (minimum = maximum,
    // T1.17): a beating Bell ring-up peaks at 31 ms and again, higher, at
    // 62-63 ms, so any quiet-span stop shorter than the beat period cut it
    // and the full-velocity hit peaked 2.2 dB over kBodyHeadroom.
    static constexpr float kProbeQuietSec      = 0.010f;
    static constexpr float kProbeMaxSec        = 0.100f;
    static constexpr float kProbeMinExcitedSec = kProbeMaxSec;  // primary-body probe

    // T2.23 (MB-223, user ruling 2026-11-26): the tension reference is the
    // largest amplitude^2 the body holds for this long (probeStrikePeakExcited):
    // an excitation transient that decays faster does not set it.
    static constexpr float kTensionRefHoldSec = 0.005f;
    // Upper bound on the hold in control reads (5 ms at 384 kHz is 60).
    static constexpr int kTensionRefHoldMaxReads = 64;

    // Audit N-1: render a canonical strike through the (already mode-configured)
    // bank and return its raw peak. RT-safe: no allocation, the excitation is a
    // short raised-cosine generated per-sample, and the probe state is cleared
    // afterwards (reset() zeroes the oscillators but preserves the modes), so
    // the real note proceeds from a clean bank. The window covers the input
    // pulse plus the resonant ring-up where the strike peak lives: at least
    // 20 ms, then the adaptive stop above. The bank was just configured, so its
    // smoothed coefficients already sit on their targets: one block-rate
    // smoothing pass, then the SIMD per-sample kernel.
    [[nodiscard]] float probeStrikePeak(Krate::DSP::ModalResonatorBank& bank) const noexcept
    {
        const float sr = static_cast<float>(sampleRate_);
        const int strikeLen = std::max(1, static_cast<int>(0.002f * sr));  // 2 ms
        const int minLen    = std::max(strikeLen,
                                       static_cast<int>(0.020f * sr));     // 20 ms
        const int quietLen  = std::max(1, static_cast<int>(kProbeQuietSec * sr));
        const int maxLen    = std::max(minLen, static_cast<int>(kProbeMaxSec * sr));

        const float prevGain = bank.getOutputGain();
        const float prevClip = bank.getOutputSoftClipThreshold();
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        bank.prepareBlockSmoothing();

        float peak = 0.0f;
        int lastMaxIndex = 0;
        for (int i = 0; i < maxLen; ++i) {
            if (i >= minLen && i - lastMaxIndex >= quietLen)
                break;
            float in = 0.0f;
            if (i < strikeLen) {
                const float ph = static_cast<float>(i) / static_cast<float>(strikeLen);
                in = 0.5f * (1.0f - std::cos(2.0f * std::numbers::pi_v<float> * ph));
            }
            const float a = std::abs(bank.processSampleNoSmooth(in));
            if (a > peak) {
                peak = a;
                lastMaxIndex = i;
            }
        }

        bank.reset();  // clear probe oscillator state, keep configured modes
        bank.setOutputGain(prevGain);
        bank.setOutputSoftClipThreshold(prevClip);
        return peak;
    }

    // Snare-body Fix D (INVESTIGATION-snare-body): probe the bank with the REAL
    // excitation shape instead of a clean raised-cosine. The N-1 raised-cosine
    // proxy rings the low modes coherently and peaks HIGHER than the note's
    // actual excitation does for phase-random / HF-tilted exciters (NoiseBurst
    // above all), so kBodyHeadroom / probePeak came out too small and the body
    // shipped several dB below its budget -- the core "snare sounds like a
    // hi-hat" cause. Here we drive the bank with the configured exciter at a
    // canonical hard strike (velocity 1.0) plus the click layer's
    // half-amplitude excitation contribution, exactly as process() feeds the
    // body. The live exciter and click layer are re-triggered for the strike
    // and re-triggered again for the audible note.
    //
    // RT-safe / allocation-free: this reuses the voice's LIVE exciter and click
    // layer (already prepared in DrumVoice::prepare) rather than constructing
    // local copies -- ImpactExciter::prepare allocates a comb-delay line, so a
    // per-probe local ExciterBank would allocate on the audio thread. Triggering
    // exciterBank_ here applies the deferred exciter-type swap that noteOn()
    // performs a few lines later anyway; the swap only re-arms an alternative
    // ExciterBank::prepare already prepared, so it allocates nothing (MB-002),
    // and both components are re-triggered for the audible note below. The
    // probe strikes with the fixed probe seeds (strikeProbeSeed), so the gain
    // depends on the configuration only, never on the hit; it then restores
    // the note's own seed, and each trigger() re-seeds every noise source
    // from it (T2.23, MB-025), so the probe leaves no residue on the note.
    // exciterType picks the number of probe strikes (strikeProbeCount); the
    // live bank already holds the pending type.
    // `probeVelocity` drives the exciter and the click layer: 1.0 for every
    // exciter whose spectrum does not follow velocity, the note's quantised
    // velocity for FMImpulse (T1.18, MB-260), so the probe excites the bank
    // with exactly the spectrum the note will.
    // T4.14: `refAmpSq` receives the tension driver's reference, the bank's
    // getModalAmplitudeSq() read on the voice's control grid (after every
    // controlGridSamples()-th probe sample, where controlStep reads the note):
    // the largest value it holds for kTensionRefHoldSec (T2.23, MB-223),
    // divided by probeVelocity^2: the full-velocity reference, exact
    // for every exciter probed at 1.0 and, for FMImpulse (probed at the
    // note's velocity; its strike level is proportional to velocity), an
    // estimate that keeps E_norm ~ v^2.
    // `strikeCount` (> 0) overrides the number of probe strikes (T4.13's
    // strike-level points, measureStrikeLevelSteps).
    // `clickDriveGain` (T4.38, QA) is the click's drive into the body
    // (clickDriveGain_ of a note at this strike level; the full-velocity 0.5
    // by default).
    // `glideRefAmpSq` (T4.42) > 0 plays controlStep's tension glide during
    // the strikes, driven by that reference (E_norm = ampSq / glideRefAmpSq,
    // at most 1), with the pitch envelope as the note runs it (as
    // resonancePass does); 0, the default, keeps the bank at its configured
    // pitch. Only glideStrikeRefEnergy passes it.
    [[nodiscard]] float probeStrikePeakExcited(
        Krate::DSP::ModalResonatorBank& bank, ExciterType exciterType,
        float probeVelocity, float& refAmpSq, int strikeCount = 0,
        float clickDriveGain = kClickDriveFraction, float glideRefAmpSq = 0.0f) noexcept
    {
        const float sr = static_cast<float>(sampleRate_);
        // The full 100 ms: spans the NoiseBurst (up to ~15 ms) and the body's
        // resonant ring-up, including the slow beating ring-up of a large
        // Mallet / Plate (Orchestral 49 sits near its 20 ms level until 47 ms,
        // then peaks at 47.8 ms: no new maximum for over 25 ms, so a 30 ms
        // minimum with the 10 ms quiet stop still cut it, MB-263) and of a
        // Bell (peaks at 31 ms, then higher at 62-63 ms: a 60 ms minimum
        // still cut it, T1.17).
        const int minLen   = std::max(1, static_cast<int>(kProbeMinExcitedSec * sr));
        const int quietLen = std::max(1, static_cast<int>(kProbeQuietSec * sr));
        const int maxLen   = std::max(minLen, static_cast<int>(kProbeMaxSec * sr));

        const float prevGain = bank.getOutputGain();
        const float prevClip = bank.getOutputSoftClipThreshold();
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        // Freshly configured bank: smoothed coefficients already equal their
        // targets, so one block-rate pass, then the SIMD per-sample kernel.
        bank.prepareBlockSmoothing();

        // Reference velocity 1.0 = canonical hard strike (the level
        // kBodyHeadroom is defined against); FMImpulse uses the note's own
        // velocity (see above). Applies the deferred exciter swap.
        // Reset first: a retrigger keeps exciter state the previous note left
        // (the Friction bow's energy and rosin-noise position), which moved the
        // probed peak by ~5 dB against a fresh voice (MB-021 test (b)).
        // T2.23 (MB-025, user ruling 2026-11-26): every hit plays its own
        // noise, so one probe strike scored one noise draw (14 factory pads
        // moved > 3 dB through it). The probe strikes once per fixed probe
        // seed (strikeProbeSeed) and returns the mean peak and the mean
        // tension reference: kStrikeProbeSeeds strikes, one for FMImpulse,
        // which is probed per velocity step. The note's own seed is restored
        // afterwards.
        const int strikes = (strikeCount > 0) ? strikeCount : strikeProbeCount(exciterType, 1);
        const int holdReads = std::clamp(
            static_cast<int>(std::lround(kTensionRefHoldSec * sr / static_cast<float>(controlGridSamples()))),
            1, kTensionRefHoldMaxReads);
        // T4.42: controlStep's tension law (Membrane only, as isTensionActive).
        const float glideAmt =
            (glideRefAmpSq > 0.0f && bodyBank_.getCurrentType() == BodyModelType::Membrane)
                ? std::clamp(tensionModAmt_, 0.0f, 1.0f) * kTensionRatioAtFullStrike
                : 0.0f;
        const bool glide = glideAmt > 1e-6f;
        const bool sweep = glide && toneShaper_.isPitchEnvActive();
        const float startRatio = currentPitchRatio_;
        float peakSum  = 0.0f;
        float ampSqSum = 0.0f;
        for (int k = 0; k < strikes; ++k)
        {
            applyHitSeed(strikeProbeSeed(k));
            exciterBank_.reset();
            exciterBank_.trigger(probeVelocity);
            clickLayer_.configure(clickLayerParams_);
            clickLayer_.trigger(probeVelocity);
            // The pitch envelope as the note will continue it (T4.42).
            PitchSegmentEnvelope pitchEnv = toneShaper_.pitchEnvelopeState();

            float peak     = 0.0f;
            float maxAmpSq = 0.0f;
            // T2.23 (MB-223, user ruling 2026-11-26): the tension reference
            // is the decaying energy, not the maximum read: the largest
            // amplitude^2 the body holds for kTensionRefHoldSec (the minimum
            // over the last holdReads control reads, maximised over the
            // probe; a morphological opening of the read sequence). The
            // maximum scored the excitation itself: a NoiseBurst's violet
            // high-mode spike at about 1.3 ms, which varies 10x from seed to
            // seed and is gone within a few milliseconds, made the free ring
            // read a fraction of the reference (glide 0.46 st against the
            // Mallet's 1.41). A ring that decays slowly reads nearly its
            // maximum either way.
            std::array<float, kTensionRefHoldMaxReads> holdRing{};
            int holdCount = 0;
            float heldAmpSq = 0.0f;
            int lastMaxIndex = 0;
            for (int i = 0; i < maxLen; ++i)
            {
                if (i >= minLen && i - lastMaxIndex >= quietLen)
                    break;
                if (glide)
                {
                    // T4.42: controlStep's pitch push at each grid point.
                    const float basePitchHz = sweep ? pitchEnv.process() : naturalFundamentalHz_;
                    if (i % controlGridSamples() == 0)
                    {
                        const float eNorm =
                            std::min(bank.getModalAmplitudeSq() / glideRefAmpSq, 1.0f);
                        setPitchRatio(basePitchHz
                                      * std::min(std::sqrt(1.0f + glideAmt * eNorm),
                                                 kTensionPitchModMax));
                        pushModes(bank);
                        bank.prepareBlockSmoothing();
                    }
                }
                const float clickSample =
                    clickLayer_.processSample() * clickLayer_.standaloneGain();
                // Open loop: the Feedback exciter gets 0 instead of the body's
                // last output (T1.16). Closing the loop at the probe's unity
                // bank gain is the saturation the normalisation removes, and
                // the open-loop strike does not depend on Feedback Amount (it
                // scales the zero feedback input). The other exciters ignore
                // the arg.
                const float exc = exciterBank_.process(0.0f) + clickSample * clickDriveGain;
                const float a = std::abs(bank.processSampleNoSmooth(exc));
                if (a > peak) {
                    peak = a;
                    lastMaxIndex = i;
                }
                if ((i + 1) % controlGridSamples() == 0)
                {
                    const float ampSq = bank.getModalAmplitudeSq();
                    maxAmpSq = std::max(maxAmpSq, ampSq);
                    holdRing[static_cast<std::size_t>(holdCount % holdReads)] = ampSq;
                    ++holdCount;
                    if (holdCount >= holdReads)
                    {
                        float held = ampSq;
                        for (int r = 0; r < holdReads; ++r)
                            held = std::min(held, holdRing[static_cast<std::size_t>(r)]);
                        heldAmpSq = std::max(heldAmpSq, held);
                    }
                }
            }
            peakSum  += peak;
            ampSqSum += (heldAmpSq > 0.0f) ? heldAmpSq : maxAmpSq;
            bank.reset();  // clear this strike's ring, keep configured modes
            if (glide)
            {
                // Back to the start pitch noteOn seeded.
                currentPitchRatio_ = startRatio;
                pushModes(bank);
            }
        }
        const float peak = peakSum / static_cast<float>(strikes);
        refAmpSq = (ampSqSum / static_cast<float>(strikes)) / (probeVelocity * probeVelocity);

        // Leave the live components clean; noteOn() re-triggers both below.
        exciterBank_.reset();
        clickLayer_.reset();
        applyHitSeed(currentHitSeed_);

        bank.reset();  // clear probe ring, keep configured modes
        bank.setOutputGain(prevGain);
        bank.setOutputSoftClipThreshold(prevClip);
        return peak;
    }

    // Audit N-1: output gain that normalises the bank's measured resonant-strike
    // peak to kBodyHeadroom. Guards a near-silent probe (falls back to the
    // impulse bound) so an empty/degenerate bank can't divide-by-~0.
    // Raised-cosine proxy path -- used for the secondary (shell) bank, which is
    // driven by the body output rather than an exciter.
    [[nodiscard]] float measuredStrikeOutputGain(
        Krate::DSP::ModalResonatorBank& bank) const noexcept
    {
        const float peak = probeStrikePeak(bank);
        if (peak <= 1.0e-4f)
            return kBodyHeadroom / bank.getInputGainSum();
        return kBodyHeadroom / peak;
    }

    // Snare-body Fix D: real-excitation variant for the PRIMARY body.
    // T1.18 (MB-260): probed at `probeVelocity`, the gain is
    // kBodyHeadroom x probeVelocity / peak, so the body peaks at
    // kBodyHeadroom x velocity before the amp envelope: the velocity-1.0 law
    // of a linear exciter, now also where the spectrum moves with velocity.
    // probeVelocity is 1.0 for every exciter but FMImpulse (unchanged gain).
    // T4.14: `refAmpSq` receives the probe's tension reference.
    [[nodiscard]] float measuredStrikeOutputGainExcited(
        Krate::DSP::ModalResonatorBank& bank, ExciterType exciter,
        float probeVelocity, float& refAmpSq) noexcept
    {
        const float peak = probeStrikePeakExcited(bank, exciter, probeVelocity, refAmpSq);
        if (peak <= 1.0e-4f * probeVelocity)
            return kBodyHeadroom / bank.getInputGainSum();
        return kBodyHeadroom * probeVelocity / peak;
    }

    // Fix plan T4.42 (follow-up of T4.16's ruling, MB-223): the tension
    // reference of an FMImpulse Membrane strike, measured with the glide it
    // drives. FMImpulse drives the head with a tone (carrier and sidebands at
    // fixed multiples of the body's natural fundamental, fm_impulse_exciter.h)
    // for about 80 ms, so the tension glide detunes the modes off the
    // sidebands that feed them: on the generic tom at full knob and velocity
    // the head held 0.58 of the reference its unglided probe measured (0.68 at
    // the peak; at knob 0 exactly 1.00), and it glided 32 % less than the
    // Mallet. The broadband strikes are over before the glide moves the modes
    // (Mallet, Impulse 0.96-1.00 of their references at full knob), so they
    // keep the unglided reference. The reference is the fixed point
    // R = H(R): the energy a strike holds for kTensionRefHoldSec while the
    // glide it drives runs against R (probeStrikePeakExcited with
    // glideRefAmpSq), iterated from the unglided reference until it moves less
    // than kGlideRefTolerance, at most kGlideRefMaxPasses passes. Measured at
    // the probe velocity (the note's MIDI velocity step, T1.18), so the
    // reference matches the strike per velocity as the gain does; in the
    // plugin StrikeNormTable measures it off the audio path. Knob 0 or a
    // non-Membrane body: the unglided reference, unchanged. No published value
    // is involved: the law is controlStep's.
    static constexpr int   kGlideRefMaxPasses = 6;
    static constexpr float kGlideRefTolerance = 0.01f;  // relative change
    [[nodiscard]] float glideStrikeRefEnergy(Krate::DSP::ModalResonatorBank& bank,
                                             float probeVelocity, float refAmpSq) noexcept
    {
        if (!(refAmpSq > 0.0f)
            || std::clamp(tensionModAmt_, 0.0f, 1.0f) * kTensionRatioAtFullStrike <= 1e-6f)
            return refAmpSq;
        float fixedPoint = refAmpSq;
        for (int pass = 0; pass < kGlideRefMaxPasses; ++pass)
        {
            float held = 0.0f;
            (void)probeStrikePeakExcited(bank, ExciterType::FMImpulse, probeVelocity, held, 0,
                                         kClickDriveFraction, fixedPoint);
            if (!(held > 0.0f))
                break;
            const bool settled = std::abs(held - fixedPoint) <= kGlideRefTolerance * held;
            fixedPoint = held;
            if (settled)
                break;
        }
        return fixedPoint;
    }

    // Fix plan T3.4 (MB-262), rulings (B) of 2026-11-25 and (A) of
    // 2026-11-26: the tone shaper's resonance make-up, one gain after its SVF
    // (the M-2 make-up principle) that removes the peak the filter's
    // resonance adds over a Butterworth response at the same cutoff
    // (ToneShaper::ResonanceProbe), on the strike at `probeVelocity` with the
    // body at `bodyGain` (the note's normalised body gain times Body Trim).
    // It scales everything the filter passes (body, noise and click layers,
    // Mode Inject, Nonlinear Coupling), so the strike's peak through the
    // pad's filter lands on its peak at resonance 0. The SVF and everything
    // after it up to the peak (the amp envelope) are linear, so the make-up
    // scales each strike's filtered peak exactly. 1 when the filter is
    // bypassed, the resonance is 0 or adds no peak: no render.
    // Fix plan T4.40 (T3.4's fifth ruling, option (b)): a hit a VoicePool
    // plays has its own noise seed and its own Mode Inject phases, and the
    // peak the resonance adds varies from hit to hit (one probe strike left
    // the 8-hit power mean of the pool's hits up to 2.9 dB off). The make-up
    // is therefore measured on several strikes (T8.7: `draws`), draw k with the
    // fixed probe seed strikeProbeSeed(k) and its own fixed Mode Inject
    // phases, as the power-mean ratio sqrt(sum peakButterworth^2 /
    // sum peakAtQ^2): the gain that puts the strikes' power-mean peak on
    // their power-mean peak at resonance 0. The note's own seed is put back
    // afterwards. The bank is left reset at its own output gain.
    // Fix plan T8.7 (user ruling 2026-11-28, Q1 (A3)): `draws` strikes,
    // resonanceProbeCount(): 32 for a pad probed at one velocity.
    // Allocation-free.
    [[nodiscard]] float resonanceMakeup(Krate::DSP::ModalResonatorBank& bank,
                                        float probeVelocity, float bodyGain, int draws) noexcept
    {
        if (!toneShaper_.makeResonanceProbe().isActive() || !(bodyGain > 0.0f))
            return 1.0f;
        const int len = std::max(1, static_cast<int>(kProbeMaxSec * static_cast<float>(sampleRate_)));

        const float prevGain = bank.getOutputGain();
        const float prevClip = bank.getOutputSoftClipThreshold();
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        bank.prepareBlockSmoothing();

        double powerAtQ = 0.0;
        double powerButterworth = 0.0;
        for (int draw = 0; draw < draws; ++draw)
        {
            const ToneShaper::ResonanceProbe r =
                resonancePass(bank, probeVelocity, bodyGain, len, draw);
            powerAtQ += static_cast<double>(r.peakAtQ()) * static_cast<double>(r.peakAtQ());
            powerButterworth += static_cast<double>(r.peakButterworth())
                              * static_cast<double>(r.peakButterworth());
        }
        const float makeup = (powerButterworth > 0.0 && powerAtQ > powerButterworth)
            ? static_cast<float>(std::sqrt(powerButterworth / powerAtQ))
            : 1.0f;

        exciterBank_.reset();
        clickLayer_.reset();
        noiseLayer_.reset();
        applyHitSeed(currentHitSeed_);
        bank.reset();
        bank.setOutputGain(prevGain);
        bank.setOutputSoftClipThreshold(prevClip);
        return makeup;
    }

    // T3.4 (MB-262), ruling (B) of 2026-11-25: one strike rendered into the
    // tone shaper's ResonanceProbe, with the body at `bodyGain` (bank at unity
    // output gain). The probe is fed what the tone shaper receives: body +
    // noise layer + click layer, summed as the post chain sums them, plus the
    // pad's Mode Inject series and through its Nonlinear Coupling stage (a
    // copy, started as noteOn() starts the live one). The pitch envelope moves
    // the body on the voice's control grid as the note does; the peaks are
    // read after the note's amp envelope. T4.40: probe draw `draw` seeds the
    // exciter, click and noise layer with strikeProbeSeed(draw) and plays the
    // Mode Inject phases of that seed, so the make-up depends on neither the
    // note's own seed nor the voice's phase generator.
    ToneShaper::ResonanceProbe resonancePass(Krate::DSP::ModalResonatorBank& bank,
                                             float probeVelocity, float bodyGain,
                                             int len, int draw) noexcept
    {
        const bool sweep = toneShaper_.isPitchEnvActive();
        // The pitch envelope as the note will continue it (noteOn already
        // read the start pitch from the live one).
        PitchSegmentEnvelope pitchEnv = toneShaper_.pitchEnvelopeState();
        const float startRatio = currentPitchRatio_;
        // controlStep's tension law (a Membrane, Plate or NoiseBody pitch
        // rises with its modal energy against the strike reference this probe
        // just measured, T4.24); the Feedback exciter's fallback follower is
        // not modelled.
        const float tensionAmt = std::clamp(tensionModAmt_, 0.0f, 1.0f)
                               * energyGlideDepth(bodyBank_.getCurrentType());
        const bool tension = tensionAmt > 1e-6f
            && exciterBank_.getPendingType() != ExciterType::Feedback
            && strikeNormRefEnergy_ > 0.0f;
        const bool retune = sweep || tension;

        applyHitSeed(strikeProbeSeed(draw));
        bank.reset();
        exciterBank_.reset();
        exciterBank_.trigger(probeVelocity);
        clickLayer_.configure(clickLayerParams_);
        clickLayer_.trigger(probeVelocity);
        configureNoiseLayerForNote(probeVelocity);
        // At the probe velocity the strike level is 1 for an Impulse / Mallet
        // pad (probed at 1.0) and the exciter's closed-form law otherwise, as
        // noteOn() triggers the layer; the click's direct gain is 1 there.
        noiseLayer_.trigger(exciterBank_.strikeLevel(probeVelocity));
        const bool noiseActive = noiseLayer_.mix() > 0.0f;
        // wireGainMod_ is 1 at a note's start.
        const float noiseGain = noiseLayer_.standaloneGain() * noiseLayerGain_;

        // The live Mode Inject, started as noteOn() starts it, with the
        // phases of this draw's fixed generator state (T4.40); the voice's
        // phase generator is restored afterwards, so the note's trigger()
        // draws the phases it would have drawn without the probe.
        ModeInject& modeInject = unnaturalZone_.modeInject;
        const bool injectActive = modeInject.getAmount() != 0.0f;
        const std::uint32_t injectPhaseState = modeInject.phaseGeneratorState();
        if (injectActive)
        {
            modeInject.restorePhaseGeneratorState(strikeProbeSeed(draw));  // never 0
            modeInject.setFundamentalHz(naturalFundamentalHz_);
            modeInject.setDecaySeconds(modeInjectDecaySeconds());
            modeInject.trigger();
        }
        NonlinearCoupling coupling = unnaturalZone_.nonlinearCoupling;
        coupling.setVelocity(probeVelocity);
        coupling.reset();

        // The note's amp envelope after the tone shaper, as noteOn() starts
        // it (a copy: the live one is gated by noteOn below).
        Krate::DSP::ADSREnvelope ampEnv = ampEnvelope_;
        ampEnv.reset();
        ampEnv.setVelocity(probeVelocity);
        ampEnv.gate(true);

        ToneShaper::ResonanceProbe resonance = toneShaper_.makeResonanceProbe();
        for (int i = 0; i < len; ++i)
        {
            if (retune)
            {
                // controlStep's pitch push at each grid point, then the
                // block-rate smoothing pass the renderers run per chunk.
                const float basePitchHz = sweep ? pitchEnv.process() : naturalFundamentalHz_;
                if (i % controlGridSamples() == 0)
                {
                    float pitchHz = basePitchHz;
                    if (tension)
                    {
                        const float eNorm =
                            std::min(bank.getModalAmplitudeSq() / strikeNormRefEnergy_, 1.0f);
                        pitchHz *= std::min(std::sqrt(1.0f + tensionAmt * eNorm),
                                            kTensionPitchModMax);
                    }
                    setPitchRatio(pitchHz);
                    pushModes(bank);
                    bank.prepareBlockSmoothing();
                }
            }
            const float clickSample =
                clickLayer_.processSample() * clickLayer_.standaloneGain();
            // Open loop for the Feedback exciter, as in probeStrikePeakExcited.
            const float exc   = exciterBank_.process(0.0f) + clickSample * 0.5f;
            const float body  = bank.processSampleNoSmooth(exc) * bodyGain;
            const float noise = noiseActive ? noiseLayer_.processSample() * noiseGain : 0.0f;
            float x = body + noise + clickSample;
            if (injectActive)
                x += modeInject.process();
            x = coupling.processSample(x);
            resonance.process(x, ampEnv.process());
        }
        if (injectActive)
        {
            modeInject.restorePhaseGeneratorState(injectPhaseState);
            modeInject.reset();
        }
        if (retune)
        {
            // Back to the start pitch noteOn seeded (its retuneFundamental).
            currentPitchRatio_ = startRatio;
            pushModes(bank);
        }
        return resonance;
    }

    // D2 (06-orchestralKit-fix-plan.md): the Mode Inject decay is tied to the
    // pad's decay (noteOn() and the T3.4 resonance probe).
    [[nodiscard]] float modeInjectDecaySeconds() const noexcept
    {
        return 0.3f + 4.7f * decay_ * decay_;
    }

    // The parallel noise layer's per-note configuration (Phase 7), shared by
    // noteOn() and the strike probe's resonance pass (T3.4). Trigger after.
    void configureNoiseLayerForNote(float velocity) noexcept
    {
        noiseLayer_.configure(noiseLayerParams_);
        // Crash "bloom" (CRASH-REDESIGN-PLAN.md Phase 3): when NonlinearCoupling
        // is engaged (cymbals), sweep the parallel noise cutoff DARK -> BRIGHT
        // -> darker so the wash's HF energy builds over the first tens of ms
        // (the wave-turbulence cascade) instead of being brightest at the hit.
        // Gated on coupling > 0, so hats/toms (coupling == 0) are bit-identical.
        // Bloom is a CYMBAL-WASH feature: gate it on the NoiseBody body (the
        // cymbal/hat family) AND coupling > 0. This keeps it off the snare,
        // which is a Membrane body that also uses NonlinearCoupling (for its
        // attack bloom) but whose bright wire buzz must NOT be filter-swept.
        const float nlcAmt = unnaturalZone_.nonlinearCoupling.getAmount();
        if (nlcAmt > 0.0f &&
            bodyBank_.getCurrentType() == BodyModelType::NoiseBody) {
            const float baseHz  = NoiseLayer::cutoffHzFromNorm(noiseLayerParams_.cutoff);
            const float startHz = baseHz * 0.35f;                 // dark at contact
            // Peak brightness scales with velocity: a soft tap blooms darker and
            // less (bell-like), a hard hit blooms bright and broadband
            // (Stowell tap=bell / hard=broadband).
            const float peakHz  = std::clamp(
                baseHz * (1.0f + 1.2f * nlcAmt) * (0.45f + 0.55f * velocity),
                1500.0f, 16000.0f);
            const float endHz   = baseHz * 0.55f;                 // darkening tail
            const float riseMs  = 140.0f - 90.0f * velocity;      // hard hit blooms faster
            const float fallMs  = 500.0f;
            noiseLayer_.configureBloom(startHz, peakHz, endHz, riseMs, fallMs);
        }
    }

    struct StrikeNormKey;  // defined with the members below

    // T4.25 (MB-218): the per-configuration gain of the bank as configured,
    // struck with the REFERENCE strike of the pad's exciter type instead of
    // the pad's own: velocity 1, the exciter's default settings (noise-burst
    // contact, FM Ratio, Friction pressure), the body's reference contact
    // (the stiffness at Strike Position kRefStrikePos) and the pad-default
    // click. What follows the body stays the pad's: the Mallet's size hint
    // (D4) and the FMImpulse carrier reference. The exciters are re-armed
    // first (allocation-free, as a type swap re-arms), so the reference
    // strike is the same strike whatever this voice played or probed before.
    // The pad's settings are put back before it returns.
    [[nodiscard]] float referenceStrikeGain(Krate::DSP::ModalResonatorBank& bank,
                                            const StrikeNormKey& key) noexcept
    {
        const ClickLayerParams ownClick = clickLayerParams_;
        exciterBank_.setNoiseBurstContactMs(kRefNoiseBurstContact);
        exciterBank_.setFMRatio(kRefFMRatio);
        exciterBank_.setFrictionPressure(kRefFrictionPressure);
        exciterBank_.setContactStiffness(contactStiffnessFor(key.body, kRefStrikePos));
        exciterBank_.restartAll();
        clickLayerParams_.mix        = kRefClickMix;
        clickLayerParams_.contactMs  = kRefClickContact;
        clickLayerParams_.brightness = kRefClickBright;
        float unusedRefEnergy = 0.0f;
        const float gain =
            measuredStrikeOutputGainExcited(bank, key.exciter, 1.0f, unusedRefEnergy);
        clickLayerParams_ = ownClick;
        exciterBank_.setContactStiffness(contactStiffnessFor(key.body, key.strikePos));
        exciterBank_.setFrictionPressure(key.frictionPressure);
        exciterBank_.setFMRatio(key.fmRatio);
        exciterBank_.setNoiseBurstContactMs(key.noiseBurstContact);
        return gain;
    }

    // T4.25 (MB-218): the level factor of the body configuration in `key`,
    // the factor on a note's per-configuration gain (see kBodyHeadroom):
    //   min(kStrikeCeiling, reference scale / referenceStrikeGain)
    // that is, how much louder or quieter the configured body answers its
    // exciter type's reference strike than the reference configuration does
    // (exactly that ratio of peaks), capped at the ceiling. It depends on the
    // exciter type and the body side of the key only (body, Size, Strike
    // Position, Material, Decay, damping, air loading, mode stretch /
    // scatter, decay skew, kettle, noise cloud, the seeded start pitch, the sample rate),
    // and is cached on them: an edit of the exciter's settings or of the
    // click, or another FMImpulse velocity step, reuses it. `configGain` is
    // the gain measuredStrikeOutputGainExcited just returned for the note's
    // own strike; when that strike is the reference strike, no second probe
    // runs.
    [[nodiscard]] float strikeLevelFactor(
        Krate::DSP::ModalResonatorBank& bank, const StrikeNormKey& key,
        float configGain) noexcept
    {
        const StrikeNormKey levelKey{
            .body = key.body, .exciter = key.exciter, .material = key.material,
            .size = key.size, .decay = key.decay, .strikePos = key.strikePos,
            .modeStretch = key.modeStretch, .decaySkew = key.decaySkew,
            .airLoading = key.airLoading, .modeScatter = key.modeScatter,
            .b1 = key.b1, .b3 = key.b3, .kettle = key.kettle,
            .noiseCloud = key.noiseCloud, .headCoupling = key.headCoupling,
            .sampleRate = key.sampleRate, .startPitchHz = key.startPitchHz};
        if (!(levelKey == strikeLevelKey_))
        {
            // Velocity step 0 (probed at velocity 1) or 127 (FMImpulse at 1).
            const bool ownIsReferenceStrike =
                (key.velocityStep == 0 || key.velocityStep == 127) &&
                key.clickMix == kRefClickMix && key.clickContact == kRefClickContact &&
                key.clickBright == kRefClickBright &&
                key.noiseBurstContact == kRefNoiseBurstContact &&
                key.fmRatio == kRefFMRatio &&
                key.frictionPressure == kRefFrictionPressure &&
                contactStiffnessFor(key.body, key.strikePos) ==
                    contactStiffnessFor(key.body, kRefStrikePos);
            const float levelGain = ownIsReferenceStrike
                ? configGain
                : referenceStrikeGain(bank, key);
            const float reference = referenceBodyGain_[static_cast<std::size_t>(key.body)]
                                                      [static_cast<std::size_t>(key.exciter)];
            strikeLevelFactor_ = std::min(kStrikeCeiling, reference / levelGain);
            strikeLevelKey_    = levelKey;
        }
        return strikeLevelFactor_;
    }

    // Cached variant for the primary body: re-measures only when the mapper
    // inputs (and hence the configured mode set) OR the excitation shape change.
    // Snare-body Fix D: keyed additionally on the exciter type + the click/
    // noise-burst excitation-shaping params so a change to how the body is
    // struck re-runs the real-excitation probe.
    [[nodiscard]] float measuredStrikeOutputGain(
        Krate::DSP::ModalResonatorBank& bank,
        const VoiceCommonParams& p,
        BodyModelType body,
        ExciterType exciter,
        float startPitchHz,
        float velocity) noexcept
    {
        // T1.18: FMImpulse is probed (and keyed) at the note's MIDI-quantised
        // velocity; every other exciter at 1.0 with a fixed key of 0.
        const bool followsVelocity = strikeNormFollowsVelocity(exciter);
        const int velocityStep = followsVelocity ? strikeNormVelocityStep(velocity) : 0;
        const float probeVelocity = followsVelocity
            ? static_cast<float>(velocityStep) / 127.0f
            : 1.0f;
        const StrikeNormKey key{
            .body = body, .exciter = exciter, .material = p.material, .size = p.size, .decay = p.decay, .strikePos = p.strikePos, .modeStretch = p.modeStretch,
            .decaySkew = p.decaySkew, .airLoading = p.airLoading, .modeScatter = p.modeScatter,
            .b1 = p.bodyDampingB1, .b3 = p.bodyDampingB3, .kettle = p.kettle,
            .noiseCloud = p.noiseCloud, .headCoupling = p.headCoupling,
            .clickMix = clickLayerParams_.mix, .clickContact = clickLayerParams_.contactMs,
            .clickBright = clickLayerParams_.brightness,
            .noiseBurstContact = exciterBank_.getPendingNoiseBurstContactNorm(),
            .fmRatio = exciterBank_.getPendingFMRatioNorm(),
            .frictionPressure = exciterBank_.getPendingFrictionNorm(),
            .feedbackAmount = exciterBank_.getPendingFeedbackNorm(),
            .sampleRate = static_cast<float>(sampleRate_),
            .startPitchHz = startPitchHz,
            .velocityStep = velocityStep,
            .filterType = toneShaper_.getFilterType(),
            .filterCutoff = toneShaper_.getFilterCutoff(),
            .filterResonance = toneShaper_.getFilterResonance(),
            .filterEnvAmount = toneShaper_.getFilterEnvAmount(),
            .filterEnvAttack = toneShaper_.getFilterEnvAttackMs(),
            .filterEnvDecay = toneShaper_.getFilterEnvDecayMs(),
            .filterEnvSustain = toneShaper_.getFilterEnvSustain(),
            .drive = toneShaper_.getDriveAmount(),
            .fold = toneShaper_.getFoldAmount(),
            .noiseMix = noiseLayerParams_.mix,
            .noiseCutoff = noiseLayerParams_.cutoff,
            .noiseResonance = noiseLayerParams_.resonance,
            .noiseDecay = noiseLayerParams_.decay,
            .noiseColor = noiseLayerParams_.color,
            .noiseGain = noiseLayerGain_,
            .nonlinearCoupling = unnaturalZone_.nonlinearCoupling.getAmount(),
            .modeInject = unnaturalZone_.modeInject.getAmount(),
            .pitchEnvEndHz = toneShaper_.getPitchEnvEndHz(),
            .pitchEnvTimeMs = toneShaper_.getPitchEnvTimeMs(),
            .bodyTrim = bodyTrimGain_,
            .tensionModAmt = tensionModAmt_};
        if (!(key == strikeNormKey_)) {
            // T2.11: the key holds every StringMapper input (Size, Material,
            // Decay, Strike Position), so it serves the String body too.
            // T4.14: the modal probe also caches the tension reference
            // (strikeNormRefEnergy_); the String has none.
            strikeNormRefEnergy_ = 0.0f;
            strikeNormLevelFactor_ = 1.0f;
            strikeNormResonanceMakeup_ = 1.0f;
            if (body == BodyModelType::String)
            {
                strikeNormGain_ =
                    measuredStringStrikeGain(bank, probeVelocity, startPitchHz, velocity);
                // T4.39: the String's 48 kHz gain, where supplied (the probe
                // above still runs: it restrikes the string). The waveguide's
                // level per unit strike does not scale with the rate, so it
                // plays at the 48 kHz gain unchanged.
                if (hasRefRateLevels_ && refRate_.configGain > 0.0f)
                    strikeNormGain_ = refRate_.configGain;
                strikeNormConfigGain_ = strikeNormGain_;
            }
            else
            {
                // T4.25 (MB-218): the per-configuration gain times the body
                // configuration's level factor (its level against the body's
                // reference scale, capped at kStrikeCeiling). The reference
                // voice keeps the plain per-configuration gain (that is what
                // it measures). A test that renders the level before the
                // ceiling (T4.36) forces the factor to 1 after measuring it,
                // so its note is the same strike with the old gain.
                const float probedGain = measuredStrikeOutputGainExcited(
                    bank, exciter, probeVelocity, strikeNormRefEnergy_);
                // T4.42: FMImpulse's tension reference, measured with the
                // glide it drives (glideStrikeRefEnergy).
                if (exciter == ExciterType::FMImpulse && body == BodyModelType::Membrane)
                    strikeNormRefEnergy_ =
                        glideStrikeRefEnergy(bank, probeVelocity, strikeNormRefEnergy_);
                // T4.39: the 48 kHz per-configuration gain at the bank's
                // rate law (setReferenceRateLevels) and the 48 kHz level
                // factor, where they are supplied. The probe above still
                // runs: it measures the tension reference at this rate.
                const float configGain = (hasRefRateLevels_ && refRate_.configGain > 0.0f)
                    ? refRate_.configGain * static_cast<float>(kLevelReferenceRate / sampleRate_)
                    : probedGain;
                if (!referenceProbe_)
                    strikeNormLevelFactor_ = hasRefRateLevels_
                        ? refRate_.levelFactor
                        : strikeLevelFactor(bank, key, probedGain);
                strikeNormConfigGain_ = configGain;
                strikeNormGain_ = levelFactorBypassed_
                    ? configGain
                    : configGain * strikeNormLevelFactor_;
                // T3.4 (MB-262, user ruling (A) 2026-11-26): the tone
                // shaper's resonance make-up, measured at the body level the
                // note plays (this normalised gain times Body Trim, fourth
                // ruling 2026-11-26: the filtered strike mixes the body with
                // Mode Inject and the noise and click layers, so their ratio
                // moves the make-up), so a resonant filter changes the
                // strike's timbre, not its peak level. A separate gain after
                // the SVF, so the body gain, its level factor (which T4.36's
                // Body Trim migration reads) and the reference voice's scales
                // stay what they were.
                // Fourth ruling (Q3): a probe voice can skip it
                // (setResonanceMakeupProbe); it then reads 0, not measured.
                // T4.39: the 48 kHz make-up, where supplied (a ratio of two
                // peaks through the filter, which the sampled peak moves).
                if (!referenceProbe_ && hasRefRateLevels_ && refRate_.resonance > 0.0f)
                    strikeNormResonanceMakeup_ = refRate_.resonance;
                else if (!referenceProbe_ && resonanceMakeupProbe_)
                    strikeNormResonanceMakeup_ = resonanceMakeup(
                        bank, probeVelocity, strikeNormGain_ * bodyTrimGain_,
                        resonanceProbeCount(exciter));
                else if (!referenceProbe_ && toneShaper_.makeResonanceProbe().isActive())
                    strikeNormResonanceMakeup_ = 0.0f;
            }
            // T4.13: the strike-level curve belongs to this measurement; its
            // full-velocity point is 1 by definition, the others are probed
            // on demand (measureStrikeLevelSteps).
            strikeLevelCurve_.fill(0.0f);
            frictionPeakCurve_.fill(0.0f);  // T9.68
            strikeLevelRefAmpSq_ = 0.0f;
            if (body != BodyModelType::String && strikeNormRefEnergy_ > 0.0f)
                strikeLevelCurve_[kStrikeLevelSteps - 1] = 1.0f;
            strikeNormKey_  = key;
        }
        return strikeNormGain_;
    }

    // Fix plan T4.13 (MB-229, user ruling 2026-11-26, "C-amp"): probe the
    // grid points of `mask` the cached curve does not hold yet. Point k is the
    // strike at v_k = (k + 1) / kStrikeLevelSteps through the configured bank
    // (the same probe as the strike-norm gain, probeStrikePeakExcited), and
    // its level is sqrt(ampSq(v_k) / ampSq(1)), ampSq the amplitude^2 the
    // body holds (the quantity of strikeNormRefEnergy_). The level therefore
    // follows how the configured body answers a softer strike, including the
    // Hertz contact's longer, darker pulse (T4.12). Both strikes of the ratio
    // play the same kStrikeLevelProbeStrikes probe seeds, so the seed's
    // contact jitter cancels in the ratio and a point costs that many probe
    // strikes, not the gain's kStrikeProbeSeeds (the eight-seed curve made
    // VoicePool::prepare of the default kit 7.6x slower, 50 -> 382 ms).
    // Called on a freshly configured bank before the note's exciter
    // triggers; allocation-free.
    // Fix plan T4.38 (QA, option C, user ruling 2026-11-27): a note drives
    // the body with the click at clickDriveGain_ = 0.5 x clickLevelGain(L(v),
    // v), so point k is probed with that drive too. The drive depends on the
    // level being measured: the point is the fixed point L = level(drive(L)),
    // iterated from the full-velocity drive (the first pass is T4.13's level)
    // until the level moves less than kClickDriveTolerance, at most
    // kClickDriveMaxPasses passes. The click is part of the excitation only,
    // so each pass changes the level by the click's share of it: the
    // iteration contracts by that share and stops after two or three passes.
    // A pad without a click needs one pass.
    static constexpr int kStrikeLevelProbeStrikes = 1;
    static constexpr int   kClickDriveMaxPasses   = 4;
    static constexpr float kClickDriveTolerance   = 0.01f;  // relative level change
    void measureStrikeLevelSteps(Krate::DSP::ModalResonatorBank& bank, ExciterType exciter,
                                 std::uint32_t mask) noexcept
    {
        if (strikeNormRefEnergy_ <= 0.0f)
            return;
        // T4.39: the 48 kHz curve's points where one is supplied.
        if (hasRefRateLevels_)
        {
            for (int j = 0; j < kStrikeLevelSteps - 1; ++j)
            {
                const auto ji = static_cast<std::size_t>(j);
                if ((mask & (1u << j)) != 0u && strikeLevelCurve_[ji] <= 0.0f)
                    strikeLevelCurve_[ji] = refRate_.levelCurve[ji];
            }
        }
        clickLayer_.configure(clickLayerParams_);  // burstMs, mix
        const bool hasClick = clickLayer_.mix() > 0.0f;
        for (int j = 0; j < kStrikeLevelSteps - 1; ++j)
        {
            const auto ji = static_cast<std::size_t>(j);
            if ((mask & (1u << j)) == 0u || strikeLevelCurve_[ji] > 0.0f)
                continue;
            if (strikeLevelRefAmpSq_ <= 0.0f)
            {
                (void)probeStrikePeakExcited(bank, exciter, 1.0f, strikeLevelRefAmpSq_,
                                             kStrikeLevelProbeStrikes);
                if (strikeLevelRefAmpSq_ <= 0.0f)
                    return;
            }
            const float v = static_cast<float>(j + 1) / static_cast<float>(kStrikeLevelSteps);
            float drive = kClickDriveFraction;
            float level = 0.0f;
            for (int pass = 0;; ++pass)
            {
                float refAmpSq = 0.0f;  // ampSq(v) / v^2
                (void)probeStrikePeakExcited(bank, exciter, v, refAmpSq, kStrikeLevelProbeStrikes,
                                             drive);
                const float next = std::clamp(
                    std::sqrt(std::max(refAmpSq * v * v, 0.0f) / strikeLevelRefAmpSq_), 1.0e-6f, 1.0f);
                const bool settled = !hasClick || pass + 1 >= kClickDriveMaxPasses
                    || (pass > 0 && std::abs(next - level) <= kClickDriveTolerance * next);
                level = next;
                if (settled)
                    break;
                drive = kClickDriveFraction * clickLevelGain(level, v);
            }
            strikeLevelCurve_[ji] = level;
        }
    }

    // T4.13 / T4.38: the click's gain against its full-velocity level for a
    // strike at `level` (relative to a full-velocity strike) and `velocity`:
    // level / velocity x sqrt(burst(1) / burst(v)), because the click's output
    // already carries velocity and velocity shortens its burst. Needs the
    // click layer configured (burstMs).
    [[nodiscard]] float clickLevelGain(float level, float velocity) const noexcept
    {
        return level / std::max(velocity, 1.0e-3f)
             * std::sqrt(clickLayer_.burstMs(1.0f) / clickLayer_.burstMs(velocity));
    }

    // T9.68 (T9.59 item 4, ruling 2026-12-11): probe the points of `mask` (the strike-level
    // grid, v_k = (k + 1) / kStrikeLevelSteps) of a Friction pad's expected
    // strike peak the cached curve does not hold yet: the mean peak at unity
    // bank gain over the kStrikeProbeSeeds fixed probe seeds (the click at the
    // drive a Friction note plays, kClickDriveFraction), as the strike-norm
    // gain is probed. Cached with the strike-norm gain; allocation-free.
    void measureFrictionPeakSteps(Krate::DSP::ModalResonatorBank& bank, std::uint32_t mask) noexcept
    {
        for (int j = 0; j < kStrikeLevelSteps; ++j)
        {
            const auto ji = static_cast<std::size_t>(j);
            if ((mask & (1u << j)) == 0u || frictionPeakCurve_[ji] > 0.0f)
                continue;
            const float v = static_cast<float>(j + 1) / static_cast<float>(kStrikeLevelSteps);
            float refAmpSq = 0.0f;
            frictionPeakCurve_[ji] =
                probeStrikePeakExcited(bank, ExciterType::Friction, v, refAmpSq, kStrikeProbeSeeds);
        }
    }

    // T9.68: the expected strike peak at `velocity` (unity bank gain) from
    // `curve`, interpolated as strikeLevelFromCurve interpolates a level;
    // 0 when a point it needs was not measured.
    [[nodiscard]] static float frictionPeakFromCurve(const StrikeLevelCurve& curve, float velocity) noexcept
    {
        float top = 0.0f;
        for (float p : curve)
            top = std::max(top, p);
        if (top <= 0.0f)
            return 0.0f;
        StrikeLevelCurve ratio{};
        for (std::size_t k = 0; k < ratio.size(); ++k)
            ratio[k] = curve[k] / top;
        const float level = strikeLevelFromCurve(ratio, velocity);
        return level > 0.0f ? level * top : 0.0f;
    }

    // T2.11 (MB-175, MB-221): the String body's strike peak, measured like
    // probeStrikePeakExcited: the live exciter and click layer at
    // `probeVelocity` drive the String body for the same window, here with its
    // noteOn burst restruck at `probeVelocity` and its output gain at 1.
    // The waveguide loop is linear (kStringLoopHeadroom keeps it off its soft
    // clip), so the peak scales with velocity. The noise burst sets most of
    // the peak and its peak varies from burst to burst (one strike read the
    // same pad 2-3 dB either side of the budget), so the probe strikes
    // strikeProbeCount times and returns the mean peak. Allocation-free.
    // Strike k plays the noise of the fixed seed strikeProbeSeed(k) (T2.23,
    // MB-025: every trigger re-seeds from the hit seed, so without a seed per
    // strike the strikes would repeat one burst), so the gain depends on the
    // configuration only. The probe then restores the note's seed and leaves
    // the string as this note's own noteOn leaves it: silenced and restruck at
    // `noteVelocity`, at the seeded pitch-envelope start (`startPitchHz` > 0).
    static constexpr int kStringProbeStrikes = 4;

    // T2.23 (MB-025, user ruling 2026-11-26): the strike-norm probes score
    // the mean over kStrikeProbeSeeds fixed noise seeds, for every exciter
    // except FMImpulse, which keeps its own count (`fmImpulseCount`: 1 for a
    // modal body, kStringProbeStrikes for the String): it is probed once per
    // MIDI velocity step, and its only noise is the click layer.
    static constexpr int kStrikeProbeSeeds = 8;
    [[nodiscard]] static constexpr int strikeProbeCount(ExciterType exciter,
                                                        int fmImpulseCount) noexcept
    {
        return strikeNormFollowsVelocity(exciter) ? fmImpulseCount : kStrikeProbeSeeds;
    }
    // Fix plan T8.7 (user ruling 2026-11-28, Q1 (A3)): the resonance make-up
    // (resonanceMakeup) scores kResonanceProbeSeeds strikes for a pad probed
    // at one velocity. Its eight fixed draws read the make-up up to 0.8 dB
    // off the power mean of the hits a pool plays (909 Drum Machine 38) by
    // sampling chance: per seed the probe is exact (6.949 against 6.921 dB
    // live), and 1024 draws land 0.07 dB from the live mean. FMImpulse,
    // probed at every velocity step, keeps kStrikeProbeSeeds (T4.40's cost).
    static constexpr int kResonanceProbeSeeds = 32;
    [[nodiscard]] static constexpr int resonanceProbeCount(ExciterType exciter) noexcept
    {
        return strikeNormFollowsVelocity(exciter) ? kStrikeProbeSeeds : kResonanceProbeSeeds;
    }
    // Probe strike k's seed: hit k of the pad index past the last pad, the
    // same seed whatever voice or hit runs the probe.
    [[nodiscard]] static constexpr std::uint32_t strikeProbeSeed(int strike) noexcept
    {
        return hitNoiseSeed(kNumPads, static_cast<std::uint32_t>(strike));
    }

    // T2.23 (MB-025): hand one seed to every noise source of the voice; each
    // trigger() after this re-seeds from it.
    void applyHitSeed(std::uint32_t seed) noexcept
    {
        exciterBank_.setHitSeed(seed);
        bodyBank_.setHitSeed(seed);
        noiseLayer_.setHitSeed(seed);
        clickLayer_.setHitSeed(seed);
    }
    [[nodiscard]] float probeStringStrikePeak(Krate::DSP::ModalResonatorBank& bank,
                                              float probeVelocity, float startPitchHz,
                                              float noteVelocity) noexcept
    {
        const float sr = static_cast<float>(sampleRate_);
        const int minLen   = std::max(1, static_cast<int>(kProbeMinExcitedSec * sr));
        const int quietLen = std::max(1, static_cast<int>(kProbeQuietSec * sr));
        const int maxLen   = std::max(minLen, static_cast<int>(kProbeMaxSec * sr));

        StringBody& body = bodyBank_.getStringBody();
        // T4.3 (MB-210): each strike starts at the seeded pitch itself, as
        // the note does (StringBody::setNoteOnPitch; 0 = the mapper's f0).
        const auto strike = [this, &body, &bank, startPitchHz](float v) noexcept {
            body.string_.silence();
            body.setNoteVelocity(v);
            body.setNoteOnPitch(startPitchHz);
            body.configureForNoteOn(bank, params_, 0.0f);
        };

        body.setOutputGain(1.0f);
        const int strikes =
            strikeProbeCount(exciterBank_.getPendingType(), kStringProbeStrikes);
        float peakSum = 0.0f;
        for (int k = 0; k < strikes; ++k)
        {
            applyHitSeed(strikeProbeSeed(k));
            strike(probeVelocity);
            exciterBank_.reset();
            exciterBank_.trigger(probeVelocity);
            clickLayer_.configure(clickLayerParams_);
            clickLayer_.trigger(probeVelocity);

            float peak = 0.0f;
            int lastMaxIndex = 0;
            for (int i = 0; i < maxLen; ++i)
            {
                if (i >= minLen && i - lastMaxIndex >= quietLen)
                    break;
                const float clickSample =
                    clickLayer_.processSample() * clickLayer_.standaloneGain();
                // Open loop for the Feedback exciter, as in probeStrikePeakExcited.
                const float exc = exciterBank_.process(0.0f) + clickSample * 0.5f;
                const float a = std::abs(body.processSample(bank, exc));
                if (a > peak) {
                    peak = a;
                    lastMaxIndex = i;
                }
            }
            peakSum += peak;
        }

        // Leave the live components clean; noteOn() re-triggers both below.
        exciterBank_.reset();
        clickLayer_.reset();
        applyHitSeed(currentHitSeed_);
        strike(noteVelocity);
        return peakSum / static_cast<float>(strikes);
    }

    // T2.11: output gain that trims the String body's measured strike peak to
    // kBodyHeadroom x probeVelocity, with measuredStrikeOutputGainExcited's
    // near-silent fallback.
    [[nodiscard]] float measuredStringStrikeGain(Krate::DSP::ModalResonatorBank& bank,
                                                 float probeVelocity, float startPitchHz,
                                                 float noteVelocity) noexcept
    {
        const float peak = probeStringStrikePeak(bank, probeVelocity, startPitchHz, noteVelocity);
        if (peak <= 1.0e-4f * probeVelocity)
            return kBodyHeadroom / bank.getInputGainSum();
        return kBodyHeadroom * probeVelocity / peak;
    }

    // Fix plan T4.29 (MB-277, user ruling 2026-11-27, Q1 (A)): the largest
    // secondary-shell gain at which the shell, driven as process() drives it
    // (the body's output x coupling, feedforward), peaks at kBodyHeadroom x
    // probeVelocity: kBodyHeadroom x probeVelocity / peak, peak the shell's
    // peak at unit output gain under the probe strike (the body probe's
    // exciter and click, its fixed probe seeds and strike count, the probe
    // velocity of measuredStrikeOutputGain) through the body at its
    // per-configuration normalised gain: the gain that strikes this body at
    // kBodyHeadroom x probeVelocity, before T4.25's level factor and Body
    // Trim, which scale body and shell alike (as they did with the proxy
    // alone, so T4.36's Body Trim migration still restores a saved kit's
    // level). The raised-cosine proxy (measuredStrikeOutputGain on the
    // shell bank) drives the shell with a 2 ms pulse, but the body rings for
    // its whole decay: a shell mode near a head mode rang far past the budget
    // (78 of 151 factory shell pads gained > 1 dB of peak through the shell;
    // Latin Perc 55 +3.27 dBTP with the shell, -5.25 without). The window runs
    // at least the body probe's 100 ms, then stops once no new maximum has
    // appeared for kProbeQuietSec, at the latest after kShellProbeMaxSec: a
    // shell driven at a slowly decaying head mode rings up for longer than
    // the body itself (two resonances at decay rates a < b peak at
    // ln(b / a) / (b - a): 134 ms for 1 and 25 s^-1, the shell's b1 floor).
    // Cached on the body's strike-norm key, the body gain and the shell's
    // inputs. Leaves the banks reset at their output gains, the exciter and
    // click layer reset, the note's seed applied and a String body restruck
    // at `noteVelocity` (as probeStringStrikePeak does). Allocation-free.
    // Returns a value no shell gain reaches when the drive is silent.
    static constexpr float kShellProbeMaxSec = 0.300f;
    [[nodiscard]] float shellRealDriveCap(float noteVelocity, float startPitchHz) noexcept
    {
        // usedBodyGain_ = the per-configuration gain x the cached level factor
        // (1 for the String, the reference voice and the test bypass).
        const float configBodyGain = (levelFactorBypassed_ || strikeNormLevelFactor_ <= 0.0f)
            ? usedBodyGain_
            : usedBodyGain_ / strikeNormLevelFactor_;
        const ShellCapKey key{.body = strikeNormKey_, .bodyGain = configBodyGain,
                              .size = secondarySize_, .material = secondaryMaterial_,
                              .coupling = couplingStrength_};
        if (key == shellCapKey_)
            return shellCap_;

        const ExciterType exciter = exciterBank_.getPendingType();
        const bool followsVelocity = strikeNormFollowsVelocity(exciter);
        const float probeVelocity = followsVelocity
            ? static_cast<float>(strikeNormVelocityStep(noteVelocity)) / 127.0f
            : 1.0f;
        const bool isString = bodyBank_.getCurrentType() == BodyModelType::String;
        auto& bank = bodyBank_.getSharedBank();
        StringBody& string = bodyBank_.getStringBody();
        const auto strikeString = [this, &string, &bank, startPitchHz](float v) noexcept {
            string.string_.silence();
            string.setNoteVelocity(v);
            string.setNoteOnPitch(startPitchHz);
            string.configureForNoteOn(bank, params_, 0.0f);
        };

        const float sr = static_cast<float>(sampleRate_);
        const int minLen   = std::max(1, static_cast<int>(kProbeMinExcitedSec * sr));
        const int quietLen = std::max(1, static_cast<int>(kProbeQuietSec * sr));
        const int maxLen   = std::max(minLen, static_cast<int>(kShellProbeMaxSec * sr));
        const float drive  = configBodyGain * effectiveCouplingStrength();

        const float prevBankGain = bank.getOutputGain();
        const float prevBankClip = bank.getOutputSoftClipThreshold();
        if (isString)
        {
            string.setOutputGain(1.0f);
        }
        else
        {
            bank.setOutputGain(1.0f);
            bank.setOutputSoftClipThreshold(0.0f);
            bank.prepareBlockSmoothing();
        }
        secondaryBank_.setOutputGain(1.0f);
        secondaryBank_.setOutputSoftClipThreshold(0.0f);
        secondaryBank_.prepareBlockSmoothing();

        const int strikes = strikeProbeCount(exciter, isString ? kStringProbeStrikes : 1);
        float peakSum = 0.0f;
        for (int k = 0; k < strikes; ++k)
        {
            applyHitSeed(strikeProbeSeed(k));
            if (isString)
                strikeString(probeVelocity);
            exciterBank_.reset();
            exciterBank_.trigger(probeVelocity);
            clickLayer_.configure(clickLayerParams_);
            clickLayer_.trigger(probeVelocity);

            float peak = 0.0f;
            int lastMaxIndex = 0;
            for (int i = 0; i < maxLen; ++i)
            {
                if (i >= minLen && i - lastMaxIndex >= quietLen)
                    break;
                const float clickSample =
                    clickLayer_.processSample() * clickLayer_.standaloneGain();
                // Open loop for the Feedback exciter, as in the body probe.
                const float exc = exciterBank_.process(0.0f) + clickSample * 0.5f;
                const float body = isString ? string.processSample(bank, exc)
                                            : bank.processSampleNoSmooth(exc);
                const float a = std::abs(secondaryBank_.processSampleNoSmooth(body * drive));
                if (a > peak) {
                    peak = a;
                    lastMaxIndex = i;
                }
            }
            peakSum += peak;
            if (!isString)
                bank.reset();  // clear this strike's ring, keep configured modes
            secondaryBank_.reset();
        }

        // Leave the live components clean; noteOn() re-triggers them below.
        exciterBank_.reset();
        clickLayer_.reset();
        applyHitSeed(currentHitSeed_);
        if (isString)
        {
            string.setOutputGain(usedBodyGain_ * bodyTrimGain_);
            strikeString(noteVelocity);
        }
        else
        {
            bank.setOutputGain(prevBankGain);
            bank.setOutputSoftClipThreshold(prevBankClip);
        }

        const float peak = peakSum / static_cast<float>(strikes);
        shellCap_ = (peak > 1.0e-9f) ? kBodyHeadroom * probeVelocity / peak
                                     : std::numeric_limits<float>::max();
        shellCapKey_ = key;
        return shellCap_;
    }

    // Phase 8D: configure the secondary bank's modes from the per-pad
    // secondarySize + secondaryMaterial. Uses a small shell-style mode
    // set (24 partials, free-free beam ratios, shell damping) placed
    // relative to the primary body's natural fundamental.
    void configureSecondaryBank() noexcept
    {
        constexpr int kSecondaryModes = 24;
        // Fix plan T4.19 (MB-207): the shell's beam mode 1 is anchored at the
        // measured snare shell/head ratio at the default Shell Size (0.5) and
        // moves an octave either way: Shell Size 0 puts it at 4.5x the head
        // (near Rossing's mounted-drum shell-dominated (4,0), 874 / 183 Hz =
        // 4.8x), Shell Size 1 puts beam mode 0 at 0.41x the head (near the
        // ring-theory (2,0) ovaling estimate of about 0.42x). Replaces the
        // unsourced "shell f0 ~0.6 f_head" rule (the Chromaphone 3 manual
        // states no such ratio; report section 5, claim 20).
        const float f0 = std::max(naturalFundamentalHz_, 20.0f) *
                         (kRossingShellHeadRatio / Bodies::kShellRatios[1]) *
                         std::exp2(1.0f - 2.0f * std::clamp(secondarySize_, 0.0f, 1.0f));

        // Shell ratios (free-free Euler-Bernoulli beam) -- reuse the first
        // 24 values from shell_modes.h.
        float freqs[kSecondaryModes];
        float amps[kSecondaryModes];
        const int shellCount =
            std::min(kSecondaryModes, Bodies::kShellModeCount);
        // Strike position drives the secondary (shell) bank's mode shape too --
        // audit §3-B: the strikePos was hard-coded to 0.3, so the coupled shell
        // timbre never responded to the Strike Position knob. Use the voice's
        // current strikePos so the shell accent tracks where the body is struck.
        const float shellStrike = std::clamp(strikePos_, 0.0f, 1.0f);
        for (int k = 0; k < shellCount; ++k)
        {
            freqs[k] = f0 * Bodies::kShellRatios[k];
            amps[k]  = std::abs(Bodies::computeShellAmplitude(k, shellStrike));
            amps[k] = std::max(amps[k], 0.03f);
        }
        for (int k = shellCount; k < kSecondaryModes; ++k) {
            freqs[k] = 0.0f;
            amps[k]  = 0.0f;
        }

        // Shell-like damping in the Rayleigh-type form R_k = b1 + b3·f_k²
        // (Chaigne & Askenfelt, JASA 95(2), 1994, Eq. 3, fitted for piano
        // strings; the standard modal-synthesis convention): b1 sets global
        // decay and b3 gives high-frequency rolloff. For solid shells and
        // plates internal friction gives a loss rate linear in f (Fletcher &
        // Rossing, The Physics of Musical Instruments, 2nd ed., Eq. 2.42),
        // which this law does not model.
        //
        // Topology note (audit L-7/L-8): the head<->shell coupling is now
        // FEEDFORWARD + a PASSIVE additive mix -- the shell is a parallel
        // resonator driven by the body output and summed into the audible
        // signal, with NO return path into the body's modal excitation. The
        // earlier closed-loop topology (shell output fed back into the body
        // bus) could self-oscillate at frequency-aligned modes -- the source
        // of the user-reported "continuous beep / infinite ring". That loop
        // was removed, so there is no longer a closed-loop stability bound on
        // the shell damping or on the coupling gain.
        //
        // We still keep the shell decaying faster than the body it accents:
        // not for stability, but so a long shell tail can't outlast its
        // primary and leave an audible hanging layer after the body modes
        // (which gate voice retirement) have gone silent. b1 lies in
        // [25, 140] s^-1 (2.5 x 50 + 15; t60 ≈ 0.05..0.28 s). Verified by the
        // stress test in test_kit_switch_infinite_ring.cpp.
        const float mat = std::clamp(secondaryMaterial_, 0.0f, 1.0f);
        // The body's effective b1: the law the voice applied at note-on
        // (fix plan T1.23: no re-denormalisation, no 0.4 fallback for a
        // derived law).
        const float bodyB1 = cachedMapperResult_.damping.b1;
        // Shell b1 sits at least 2.5× above the body so its t60 is at most
        // ~40 % of the body's; soft floor of 25 s⁻¹ keeps the shell short
        // even when the body is set to a low-damping (long-tail) config.
        const float b1 = std::max(25.0f, 2.5f * bodyB1) +
                         (1.0f - mat) * 15.0f;
        // T4.19 (MB-256): Shell Material means what Material means on the
        // head: toward 1 ("metal") the f^2 damping falls, so the shell gets
        // brighter, as b1 above falls too.
        const float b3 = (1.0f - mat) * kShellMaxB3;
        const Krate::DSP::ModalResonatorBank::DampingLaw law{.b1 = b1, .b3 = b3};
        secondaryBank_.setModes(freqs, amps, shellCount,
                                law, /*stretch*/ 0.0f, /*scatter*/ 0.0f);
    }

    // Map the per-pad couplingStrength (0..1) to the feedforward drive gain
    // for the shell stage. Audit L-7: the old 0.25 ceiling existed to keep the
    // closed-loop eigenvalue (coupling² · primaryDecay · secondaryDecay) inside
    // the unit circle. That loop was removed -- coupling is now a feedforward
    // drive into a passive parallel resonator (see configureSecondaryBank), so
    // there is no feedback eigenvalue to bound. The strength maps directly to
    // the full range; the shell mix is bounded by the secondary bank's own
    // unit-peak output normalisation and the main-bus true-peak limiter.
    float effectiveCouplingStrength() const noexcept
    {
        return std::clamp(couplingStrength_, 0.0f, 1.0f);
    }

    /// Control-grid wire-buzz gain modulation. `ampSq` is the bank's modal
    /// amplitude^2 (getModalAmplitudeSq) read at this grid point.
    ///
    /// Fix plan T4.13 (MB-257): with a strike reference (strikeRefEnergy_, the
    /// amplitude^2 a full-velocity strike of this configuration holds, from
    /// the strike-norm probe), norm = ampSq / strikeRefEnergy_ (at most 1), so
    /// the buzz follows the head's ABSOLUTE amplitude relative to a
    /// full-velocity strike: a soft hit rattles proportionally less than a
    /// hard one. The wires buzz only while the head drives them against it:
    /// the contact force exists only under penetration, so the interaction
    /// depends on amplitude (S. Bilbao, A. Torin, V. Chatziioannou, "Numerical
    /// modeling of collisions in musical instruments", Acta Acustica united
    /// with Acustica 101(1), 2015; A. Torin and M. Newton, "Collisions in drum
    /// membranes: a preliminary study on a simplified system", NESS, 2014).
    /// The instantaneous read, not the 20 ms follower energyEnv_: the follower
    /// starts at 0 at note-on and would mute the onset.
    ///
    /// Not modelled: no contact threshold and no 1-3 ms batter-to-snare-head
    /// cavity delay. No source gives values for a generic snare; Torin,
    /// Hamilton and Bilbao (DAFx-14, Sec. 5.2) report the snares hitting the
    /// head about 9 ms after the strike for one simulated drum.
    ///
    /// Without a reference (Feedback exciter: its closed loop has no strike
    /// reference) the former self-normalised ratio stays: energyEnv_ over its
    /// running peak wireEnergyPeak_ since noteOn (a hard and a soft hit both
    /// start at ~1 and relax to 0). sqrt(norm) tracks the head's amplitude
    /// envelope. Guards: pre-strike (peak ~ 0) and non-modal bodies (String
    /// keeps modal energy at 0 and has no reference) return 1.0, so coupling
    /// silently bypasses.
    [[nodiscard]] float computeWireGainMod(float ampSq) const noexcept
    {
        if (wireCoupling_ <= 1.0e-6f)
            return 1.0f;
        float norm = 0.0f;
        if (strikeRefEnergy_ > 0.0f)
        {
            norm = std::clamp(ampSq / strikeRefEnergy_, 0.0f, 1.0f);
        }
        else
        {
            if (wireEnergyPeak_ <= 1.0e-12f)
                return 1.0f;
            norm = std::clamp(energyEnv_ / wireEnergyPeak_, 0.0f, 1.0f);
        }
        const float track = std::sqrt(norm);
        return 1.0f + wireCoupling_ * (track - 1.0f);   // lerp(1, track, coupling)
    }

    /// Build the common parameter bundle from the voice's cached Phase-1/8
    /// state, overriding only `material`. Single source of truth for the live
    /// param-edit (updateModalParameters) and Material-Morph refresh paths.
    VoiceCommonParams makeBodyParams(float material) noexcept
    {
        VoiceCommonParams p{};
        p.material      = material;
        p.size          = size_;
        p.decay         = decay_;
        p.strikePos     = strikePos_;
        p.level         = level_;
        p.modeStretch   = unnaturalZone_.getModeStretch();
        p.decaySkew     = unnaturalZone_.getDecaySkew();
        p.bodyDampingB1 = bodyDampingB1_;
        p.bodyDampingB3 = bodyDampingB3_;
        p.airLoading    = airLoading_;
        p.modeScatter   = modeScatter_;
        p.kettle        = kettle_;
        p.noiseCloud    = noiseCloud_;
        p.headCoupling  = headCoupling_;
        // Keep the Feedback slow-path mode cap consistent on live re-maps
        // (material-morph / pitch-env refresh) so mode count never jumps
        // mid-note (Phase 5).
        p.maxModes =
            (exciterBank_.getCurrentType() == ExciterType::Feedback)
            ? Bodies::NoiseBodyMapper::kFeedbackModeCap : 0;
        return p;
    }

    /// Dispatch the per-body modal mapper. Returns a MapperResult for any modal
    /// body (Membrane/Plate/Shell/Bell/NoiseBody). String is a waveguide, not a
    /// modal bank, so it falls through to the Membrane result, which the String
    /// callers never consume (they route through the BodyBank waveguide setters
    /// instead).
    static Bodies::MapperResult mapModalBody(BodyModelType type,
                                             const VoiceCommonParams& p,
                                             float pitchHz) noexcept
    {
        switch (type)
        {
        case BodyModelType::Plate:     return Bodies::PlateMapper::map(p, pitchHz);
        case BodyModelType::Shell:     return Bodies::ShellMapper::map(p, pitchHz);
        case BodyModelType::Bell:      return Bodies::BellMapper::map(p, pitchHz);
        // NoiseBodyMapper returns a composite (modal + noise-layer params);
        // only the modal spectrum drives the shared bank that the pitch
        // envelope / morph scale, so take its `.modal` MapperResult.
        case BodyModelType::NoiseBody: return Bodies::NoiseBodyMapper::map(p, pitchHz).modal;
        case BodyModelType::Membrane:
        case BodyModelType::String:
        case BodyModelType::kCount:
        default:                       return Bodies::MembraneMapper::map(p, pitchHz);
        }
    }

    /// Live Phase-1/8 parameter edit on a held note (Size/Material/StrikePos/
    /// damping/air-loading/scatter). Audit H-3/M-1 theme: re-run the ACTIVE
    /// body's mapper so these edits reach every modal body, not only Membrane.
    /// String runs through its own waveguide setters and is left untouched here
    /// (its sustained live retuning is a separate concern). T1.12 (MB-161): the
    /// re-map uses the material the voice is playing (the morph's last pushed
    /// value while Material Morph is on), and pushModes keeps the current
    /// pitch-envelope / tension ratio, so a live edit does not drop the voice
    /// back to its natural pitch.
    void updateModalParameters() noexcept
    {
        const BodyModelType t = bodyBank_.getCurrentType();
        if (t == BodyModelType::String)
            return;

        const float material = unnaturalZone_.materialMorph.isEnabled()
            ? lastPushedMorph_
            : material_;
        cachedMapperResult_ = mapModalBody(t, makeBodyParams(material), 0.0f);
        pushModes(bodyBank_.getSharedBank());
    }

    /// Audit H-3: retune the active body to absolute pitchHz. Modal bodies
    /// store the ratio to the natural fundamental and push their cached modes
    /// scaled by it; the String waveguide retunes its loop length
    /// (WaveguideString::retune through StringBody::retune, T4.3 / MB-210).
    /// Used by the seed at noteOn.
    void retuneFundamental(float pitchHz) noexcept
    {
        if (bodyBank_.getCurrentType() == BodyModelType::String)
        {
            bodyBank_.setStringFrequency(pitchHz);
            return;
        }
        setPitchRatio(pitchHz);
        pushModes(bodyBank_.getSharedBank());
    }

    /// currentPitchRatio_ = pitchHz / naturalFundamentalHz_ (the pitch
    /// envelope and the tension factor relative to the body's natural f0).
    void setPitchRatio(float pitchHz) noexcept
    {
        currentPitchRatio_ = (naturalFundamentalHz_ > 0.0f)
            ? pitchHz / naturalFundamentalHz_
            : 1.0f;
    }

    // ------------------------------------------------------------------
    // T1.11 control grid (MB-008, MB-026, MB-151, MB-159, MB-237)
    // ------------------------------------------------------------------

    /// Phase 8E tension modulation: Membrane, and since T4.24 (MB-235) the
    /// Plate and NoiseBody gong glide (energyGlideDepth).
    [[nodiscard]] bool isTensionActive() const noexcept
    {
        return tensionAmtEffective_ > 1e-6f
            && energyGlideDepth(bodyBank_.getCurrentType()) > 0.0f;
    }

    /// Wire coupling drives the same modal-energy follower as tension, but
    /// ANY modal body participates.
    [[nodiscard]] bool isWireActive() const noexcept { return wireCoupling_ > 1e-6f; }

    /// True while anything runs on the control grid. False keeps every
    /// renderer's pre-T1.11 chunking, so an unmodulated pad is bit-identical.
    [[nodiscard]] bool isControlGridActive() const noexcept
    {
        return toneShaper_.isPitchEnvActive()
            || unnaturalZone_.materialMorph.isEnabled()
            || isTensionActive()
            || isWireActive();
    }

    /// Advance the pitch envelope and the morph envelope by `n` samples
    /// without retuning: every rendered sample that is not a grid point.
    void tickModulators(int n) noexcept
    {
        if (toneShaper_.isPitchEnvActive())
            for (int i = 0; i < n; ++i)
                (void)toneShaper_.processPitchEnvelope();
        if (unnaturalZone_.materialMorph.isEnabled())
            for (int i = 0; i < n; ++i)
                (void)unnaturalZone_.materialMorph.process();
    }

    /// Start a renderer chunk of at most `maxLen` samples while the grid is
    /// active: cut it at the next grid point, run controlStep when it starts
    /// on one, and advance the modulators over its other samples. Returns
    /// the chunk length; the caller renders it and advances controlClock_
    /// by it.
    [[nodiscard]] int beginControlChunk(Krate::DSP::ModalResonatorBank& sharedBank,
                                        int maxLen) noexcept
    {
        const bool onTick = controlClock_.atTick();
        const int toNextTick = onTick ? controlGridSamples()
                                      : static_cast<int>(controlClock_.samplesToNextTick());
        const int len = std::min(maxLen, toNextTick);
        int ticks = len;
        if (onTick)
        {
            controlStep(sharedBank);
            --ticks;
        }
        tickModulators(ticks);
        return len;
    }

    // ------------------------------------------------------------------
    // T1.13 auto-release (MB-052)
    // ------------------------------------------------------------------

    /// At a grid point of voice time, past the onset grace period, release
    /// the voice once its output has stayed quiet for the hold time. Every
    /// renderer calls this at the start of each chunk, before rendering it.
    void autoReleaseAtGridPoint() noexcept
    {
        // Fix plan T6.11: a held sustain ends at its note-off, never at a
        // quiet stretch (a held bow builds its loop up from the strike's
        // decayed ring, which can sit under the threshold for a moment).
        if (!releaseLatched_
            && !autoReleaseBypassed_
            && !isSustainHeld()
            && controlClock_.atTick()
            && controlClock_.position() >= autoReleaseGraceSamples_
            && quietRunSamples_ >= autoReleaseHoldSamples_)
            noteOff();
    }

    /// The longest chunk (at most `maxLen`) a renderer may run before the
    /// next grid point at which autoReleaseAtGridPoint() could fire: that is
    /// the first grid point past the grace period that is at least the rest
    /// of the hold time away. The release therefore starts at the same voice
    /// sample whatever the host block size, while a loud voice still renders
    /// in long chunks.
    [[nodiscard]] int autoReleaseChunk(int maxLen) const noexcept
    {
        if (releaseLatched_)
            return maxLen;
        const std::int64_t now = controlClock_.position();
        const std::int64_t earliest = std::max<std::int64_t>(
            autoReleaseGraceSamples_,
            now + std::max(1, autoReleaseHoldSamples_ - quietRunSamples_));
        const auto grid = static_cast<std::int64_t>(controlClock_.interval());
        const std::int64_t gridPoint = (earliest + grid - 1) / grid * grid;
        return static_cast<int>(std::min<std::int64_t>(maxLen, gridPoint - now));
    }

    // ------------------------------------------------------------------
    // Block-rate T4.7 retirement (BR-206, BR-083)
    // ------------------------------------------------------------------
    // Phase 8A.5: the amp envelope is only a click-free smoother + release
    // curve, not a lifetime gate. The voice is finished once the body is
    // silent AND the envelope has completed its release (natural end): the
    // body's damping law IS the decay (the STK / Chromaphone / Faust physmodels
    // idiom). "Body silent" is body-aware (MB-106, MB-160): a modal body once
    // the bank reports zero active modes, the String body once its waveguide
    // output has decayed below -100 dBFS RMS. The noise and click layers do
    // not gate it: their envelopes come to rest at output 0 in their Sustain
    // stage. A safety net retires a voice whose body has been silent for
    // kSafetyNetSeconds while its envelope still runs (pad-click hosts never
    // send a note-off and the auto-release did not fire), so a preset whose
    // layered output settles above the quiet threshold once the body modes
    // have died cannot sit Active forever.
    //
    // Both rules are decided in voice time, at the start of a renderer chunk,
    // never at the end of a host call: a voice retired at the end of each
    // processBlock call, so whether a later note-on found its slot free (and
    // which voice object played it) depended on the host block size.
    //   - The natural end is evaluated at every point of the control grid
    //     while the envelope releases or has finished (its release starts at a
    //     chunk start: a note-off between calls, or the auto-release at a grid
    //     point), so every partition cuts its chunks there.
    //   - The safety net is evaluated at the net check points, every
    //     kNetCheckGridPoints grid points, where every renderer cuts its chunk
    //     while the voice is active. Its count is an origin in voice time, so
    //     the net ends at the first check point at or after kSafetyNetSeconds
    //     of body silence (at most one check interval, 43 ms, late), at the
    //     same voice sample at every block size. 65536 / 48000 s stays the net
    //     length (R12: Membrum's 48 kHz reference).
    // "Body silent" is read after an explicit flushSilentModes(): the fast
    // path's bank flushes at the end of each of its chunks, the slow path only
    // here (T4.9), so without it the active-mode count at a check point
    // would depend on where the call ended.
    // Fix plan T6.11: a held sustain (the Friction bow, a sounding Mode Inject
    // plateau) keeps the voice alive until its note-off whatever the body
    // does. Fix plan T8.7: a released Mode Inject series that still sounds
    // (ModeInject::isSounding) is not silence for the net; it ends through the
    // auto-release once the voice is 60 dB under its tail's loudest level.

    /// At the start of a renderer chunk: retire the voice when a rule above
    /// holds at this voice sample. Returns true when the voice retired; the
    /// renderer then outputs zeros for the rest of the call.
    bool retireAtGridPoint() noexcept
    {
        if (!controlClock_.atTick())
            return false;
        const std::int64_t now = controlClock_.position();
        // Nothing rendered yet: the flush below would retire every mode of
        // the bank before the strike reaches it.
        if (now == 0)
            return false;
        const bool releasing = !ampEnvelope_.isActive() || ampEnvelope_.isReleasing();
        const bool netPoint = now % netCheckSamples_ == 0;
        // Only points every partition cuts at decide anything.
        if (!releasing && !netPoint)
            return false;
        if (isSustainHeld())
        {
            silentSinceSample_ = -1;
            return false;
        }
        bodyBank_.getSharedBank().flushSilentModes();
        const bool bodySilent = bodyBank_.isBodySilent();
        bool retire = bodySilent && !ampEnvelope_.isActive();
        if (netPoint)
        {
            if (bodySilent && !unnaturalZone_.modeInject.isSounding())
            {
                if (silentSinceSample_ < 0)
                    silentSinceSample_ = now;
                if (now - silentSinceSample_ >= safetyNetSamples_)
                    retire = true;
            }
            else
            {
                silentSinceSample_ = -1;
            }
        }
        if (retire)
        {
            active_ = false;
            silentSinceSample_ = -1;
        }
        return retire;
    }

    /// The longest chunk (at most `maxLen`) a renderer may run before the
    /// next point at which retireAtGridPoint() could retire the voice: the
    /// next grid point while the envelope releases or has finished, the next
    /// net check point otherwise. At least 1.
    [[nodiscard]] int retirementChunk(int maxLen) const noexcept
    {
        const std::int64_t now = controlClock_.position();
        const bool releasing = !ampEnvelope_.isActive() || ampEnvelope_.isReleasing();
        const std::int64_t step = releasing
            ? static_cast<std::int64_t>(controlClock_.interval())
            : static_cast<std::int64_t>(netCheckSamples_);
        const std::int64_t next = (now / step + 1) * step;
        return static_cast<int>(std::min<std::int64_t>(maxLen, next - now));
    }

    /// Extend or restart the run of output samples below the threshold. The
    /// run is capped at the hold time: a longer run means nothing more.
    /// T8.7: the threshold follows the tail's peak sample, tracked here
    /// sample by sample (so it does not depend on the host block size).
    void trackQuietRun(const float* y, int n) noexcept
    {
        constexpr float kBelowSq = kAutoReleaseBelowTail * kAutoReleaseBelowTail;
        constexpr float kFloorSq = kAutoReleaseFloor * kAutoReleaseFloor;
        int q = quietRunSamples_;
        float peakSq = tailPeakSq_;
        // T4.5 (BR-081): the steal-level follower, advanced per sample in
        // voice time (instant attack, kStealLevelReleaseMs release).
        float steal = stealLevel_;
        for (int i = 0; i < n; ++i)
        {
            const float ySq = y[i] * y[i];
            peakSq = std::max(peakSq, ySq);
            q = (ySq < std::max(kBelowSq * peakSq, kFloorSq)) ? q + 1 : 0;
            steal = std::max(std::abs(y[i]), steal * stealLevelRelease_);
        }
        tailPeakSq_ = peakSq;
        stealLevel_ = steal;
        quietRunSamples_ = std::min(q, autoReleaseHoldSamples_);
    }

    /// One control step at a grid point. Reading the pitch and morph envelopes
    /// here counts as this sample's advance.
    void controlStep(Krate::DSP::ModalResonatorBank& sharedBank) noexcept
    {
        // 1. The bank's modal amplitude^2 (getModalAmplitudeSq: invariant to
        // the body output gain and, unlike getModalEnergy, free of the
        // magic-circle 2f ripple, MB-272), read once per grid point: every
        // 32 samples, the update interval of Marogna, Avanzini & Bank
        // (DAFx-10, Sec. 4.2).
        const bool tension = isTensionActive();
        const bool wire    = isWireActive();
        const bool tensionNormalised = strikeRefEnergy_ > 0.0f;
        float tensionFactor = 1.0f;
        if (tension || wire)
        {
            const float ampSq = sharedBank.getModalAmplitudeSq();
            // Tension and wire coupling where no strike reference exists
            // (Feedback exciter): one-pole follower, one step per grid point
            // with the per-sample 20 ms coefficient raised to the grid length.
            // T2.12: energy at the 44.1 kHz calibration rate (see
            // kTensionCalibrationRate); wire coupling divides by its own
            // running peak, so the constant factor cancels there. With a
            // reference both read ampSq against it (T4.14, T4.13).
            if (!tensionNormalised)
            {
                const float e = ampSq * energyRateNorm_;
                energyEnv_ = energyAlphaGrid_ * energyEnv_ + (1.0f - energyAlphaGrid_) * e;
            }
            if (wire)
            {
                wireEnergyPeak_ = std::max(wireEnergyPeak_, energyEnv_);
                wireGainMod_    = computeWireGainMod(ampSq);
            }
            // T4.14 (MB-222, MB-223): pitch factor sqrt(1 + c E_norm), E_norm
            // the amplitude^2 relative to the full-velocity strike reference,
            // with no follower: the pitch starts at the tension-modulated
            // value at the strike and relaxes as the energy decays, as
            // measured on toms (Kirby & Sandler, DAFx-20, Sec. 3.3: the first
            // samples sit at the tension-modulated frequency and the activity
            // shifts down to the unmodulated one). The former 20 ms follower
            // started at 0 and peaked 30-50 ms after the strike, the low-pass
            // artefact MAB name for a filtered Tqs.
            if (tension)
            {
                // T2.23 (MB-223): E_norm is bounded at 1, the energy a
                // full-velocity strike holds for kTensionRefHoldSec. Energy
                // above it is an excitation transient held for less than
                // that (the reference is the largest value held that long);
                // followed, a NoiseBurst's violet spike set the pitch to the
                // cap during the burst, the raised modes took up more of the
                // violet input and the ring came out about 2.4x as energetic,
                // so the glide ran to the cap (median 3.01 st, Mallet 1.44).
                tensionFactor = tensionNormalised
                    ? std::min(std::sqrt(1.0f + tensionAmtEffective_
                                                    * std::min(ampSq / strikeRefEnergy_, 1.0f)),
                               kTensionPitchModMax)
                    : std::min(1.0f + tensionAmtEffective_
                                          * (kTensionFallbackEnergyScale / kTensionRatioAtFullStrike)
                                          * energyEnv_,
                               kTensionPitchModMax);
            }
        }

        // 2. Pitch: the tension factor around the envelope or natural pitch.
        const float basePitchHz = toneShaper_.isPitchEnvActive()
            ? toneShaper_.processPitchEnvelope()
            : naturalFundamentalHz_;
        const float pitchHz = tension ? basePitchHz * tensionFactor : basePitchHz;

        // 3. Material Morph.
        const bool morph = unnaturalZone_.materialMorph.isEnabled();
        const float m = morph ? unnaturalZone_.materialMorph.process() : lastPushedMorph_;

        // 4. Dirty gate: retune only when the pitch or the morph moved. The
        // morph re-runs the body mapper, the costly half of a step, so it
        // pushes once the material has moved by kMorphDirtyStep (a 300 ms
        // sweep over the whole range then pushes every ~1.2 ms) or has
        // reached the morph's end value. T6.11 cost round 2: a push the pitch
        // does not also need waits kMorphPushMinGridPoints grid points after
        // the previous morph push; a pitch push carries the morph along.
        const bool pitchDirty =
            std::abs(pitchHz - lastPushedPitchHz_) > 1e-6f * pitchHz;
        const bool morphPushDue = pitchDirty
            || controlClock_.position() - lastMorphPushSample_
                   >= static_cast<std::int64_t>(kMorphPushMinGridPoints)
                          * static_cast<std::int64_t>(controlClock_.interval());
        const bool morphDirty = morph && m != lastPushedMorph_
            && ((std::abs(m - lastPushedMorph_) >= kMorphDirtyStep && morphPushDue)
                || m == unnaturalZone_.materialMorph.getEnd());
        if (!pitchDirty && !morphDirty)
            return;

        // T1.12 (MB-028, MB-161): the morph refresh only re-maps
        // cachedMapperResult_ (unscaled); the pitch ratio is applied on top of
        // it by the one push below, so neither feature overwrites the other.
        const bool retune = pitchDirty || pitchHz != naturalFundamentalHz_;
        if (morphDirty)
        {
            refreshBodyForMaterialOnBank(m);
            lastPushedMorph_ = m;
            lastMorphPushSample_ = controlClock_.position();
        }
        if (bodyBank_.getCurrentType() == BodyModelType::String)
        {
            // T4.3 (MB-210): the waveguide retunes its loop length and snaps
            // its smoothers once per grid point (StringBody::retune), the
            // cadence of the modal path. Every renderer (process() is a
            // one-sample processBlock) reaches this only at grid points, so
            // the stair step is one kControlGridSamples step of the envelope:
            // on an 800 -> 100 Hz (3600 cents), 120 ms sweep at 48 kHz with
            // the default curve (-0.7) that is 20 cents per step on average,
            // 516 cents on the first step (the curve's own drop over 32
            // samples), 116 on the second and at most 25.4 cents after
            // 10 ms. WaveguideString ramps the loop length to each new value
            // over 2 ms and reads the moving loop through a windowed sinc
            // (WaveguideString::readGlideSinc). Its material refresh leaves
            // the frequency alone.
            if (retune)
            {
                bodyBank_.setStringFrequency(pitchHz);
                lastPushedPitchHz_ = pitchHz;
            }
            return;
        }
        if (retune)
        {
            setPitchRatio(pitchHz);
            lastPushedPitchHz_ = pitchHz;
        }
        pushModes(sharedBank);
    }

    /// The one push into the modal bank: cachedMapperResult_ (the unscaled
    /// modes of the current material) with its frequencies scaled by
    /// currentPitchRatio_, one state-preserving retuneModes(): the
    /// coefficients snap onto the new targets, so the bank's per-call
    /// smoothing step is a no-op and the render does not depend on how the
    /// host splits blocks, and every ringing mode keeps its amplitude, so a
    /// high-start pitch envelope no longer dulls the upper partials by a
    /// sample-rate-dependent amount (T2.21, MB-270). Body-agnostic: the ratio
    /// retunes Plate/Shell/Bell/NoiseBody exactly as it does Membrane. Used by
    /// the noteOn seed (silent state: the correction is a no-op), controlStep
    /// and the live parameter edits (updateModalParameters).
    void pushModes(Krate::DSP::ModalResonatorBank& sharedBank) noexcept
    {
        float scaled[Bodies::MapperResult::kMaxModes];
        const int n = cachedMapperResult_.numPartials;
        for (int k = 0; k < n; ++k)
            scaled[k] = cachedMapperResult_.frequencies[k] * currentPitchRatio_;

        sharedBank.retuneModes(
            scaled,
            cachedMapperResult_.amplitudes,
            n,
            cachedMapperResult_.damping,
            cachedMapperResult_.stretch,
            cachedMapperResult_.scatter,
            // T4.7: the Membrane's radiation term rides every retune; T4.8:
            // so does the Decay-Skew per-mode decay scale.
            cachedMapperResult_.extraDecayRateOrNull(),
            cachedMapperResult_.decayRateScaleOrNull());
        // T4.30 (MB-278): the modes' radii move with their frequencies (a
        // pitch envelope settling lower raises the strongest mode's loop gain
        // about fourfold), so the Feedback loop is re-set against the body
        // after every push; it keeps the mode it chose at note-on.
        if (exciterBank_.getCurrentType() == ExciterType::Feedback)
            setFeedbackLoopBody(sharedBank, false);
    }

    /// T4.30 (MB-278): hand the Feedback exciter the body its loop closes
    /// over (FeedbackExciter::setLoopBody).
    void setFeedbackLoopBody(const Krate::DSP::ModalResonatorBank& bank,
                             bool selectMode) noexcept
    {
        const bool modal = bodyBank_.getCurrentType() != BodyModelType::String;
        exciterBank_.setFeedbackLoopBody(bank.getEpsilonTargets(), bank.getRadiusTargets(),
                                         bank.getInputGainTargets(),
                                         modal ? bank.getNumModes() : 0,
                                         bank.getOutputGain(), selectMode);
    }

    /// FR-054 / Audit M-1: Material Morph refresh. Re-run the ACTIVE body's
    /// mapper with the morph's current material value. Modal bodies only
    /// re-map cachedMapperResult_ (the caller pushes it once, scaled by the
    /// current pitch ratio: pushModes); String re-applies its material-derived
    /// HF decay / decay through the waveguide.
    void refreshBodyForMaterialOnBank(float material) noexcept
    {
        const BodyModelType t = bodyBank_.getCurrentType();
        const VoiceCommonParams p = makeBodyParams(material);

        if (t == BodyModelType::String)
        {
            bodyBank_.refreshStringMaterial(p);
            return;
        }

        cachedMapperResult_ = mapModalBody(t, p, /*pitchHz*/ 0.0f);
    }

    // Sub-components
    ExciterBank                exciterBank_;
    BodyBank                   bodyBank_;
    ToneShaper                 toneShaper_;
    UnnaturalZone              unnaturalZone_;
    NoiseLayer                 noiseLayer_;
    ClickLayer                 clickLayer_;
    Krate::DSP::ADSREnvelope   ampEnvelope_;

    // Scratch buffers for the fast block-rate path. Kept as members so each
    // processBlock call avoids the 16 KB stack footprint of 2048-sample
    // float arrays. Audio-thread safe (no allocation, pre-sized).
    std::array<float, kMaxBlockSize> excScratch_{};
    std::array<float, kMaxBlockSize> bodyScratch_{};
    std::array<float, kMaxBlockSize> noiseScratch_{};
    std::array<float, kMaxBlockSize> clickScratch_{};
    // Phase 8D: secondary bank (head <-> shell coupling). Separate scratch
    // holds the secondary excitation and output for the fast-path's
    // block-rate coupling loop.
    std::array<float, kMaxBlockSize> secondaryExcScratch_{};
    std::array<float, kMaxBlockSize> secondaryOutScratch_{};
    Krate::DSP::ModalResonatorBank   secondaryBank_{};
    float secondaryLastOutput_ = 0.0f;

    // Phase 7 per-voice layer params (applied at noteOn).
    NoiseLayerParams noiseLayerParams_{};
    ClickLayerParams clickLayerParams_{};
    // Snare-body fix: per-pad noise-layer gain multiplier (default 1.0).
    float noiseLayerGain_ = 1.0f;

    // Wire coupling: modulate the parallel noise layer ("wire buzz") by the
    // body's modal energy so the buzz tracks the head's vibration envelope
    // (Bilbao 2012: snare wires are driven by head motion). 0 = fixed ADSR buzz
    // (bit-exact legacy), 1 = full tracking. Control-grid rate, RT-safe. Fix
    // plan T4.13 (MB-257): the gain-invariant modal amplitude^2 relative to
    // the full-velocity strike reference strikeRefEnergy_, so the buzz
    // follows the head's absolute amplitude and soft hits rattle less (see
    // computeWireGainMod). Without a reference (Feedback exciter) a follower
    // (energyEnv_ below, shared with the Feedback exciter's tension fallback)
    // over its running peak wireEnergyPeak_ self-normalises the tracking.
    float wireCoupling_   = 0.0f;  // per-pad depth (norm)
    float wireGainMod_    = 1.0f;  // block-rate gain modulation into noise layer
    float wireEnergyPeak_ = 0.0f;  // running peak of energyEnv_ since noteOn

    // Reusable parameter bundle (populated on every noteOn to avoid alloc).
    VoiceCommonParams params_{};

    // The UNSCALED mapper result for the material the voice plays (set at
    // noteOn, by the morph refresh and by updateModalParameters); pushModes
    // scales it by currentPitchRatio_.
    Bodies::MapperResult cachedMapperResult_{};

    // Audit N-1: cache for the body's measured-strike output gain, used by a
    // DrumVoice that is driven on its own (unit tests, tools/membrum-fit); in
    // the plugin VoicePool supplies a per-pad gain instead. Keyed on the
    // mapper inputs that change the configured mode set, the excitation-shaping
    // params and the sample rate; a repeated hit on an unchanged config reuses
    // the gain instead of re-running the probe render.
    struct StrikeNormKey {
        BodyModelType body = BodyModelType::kCount;  // sentinel = "no cache yet"
        ExciterType   exciter = ExciterType::kCount; // Fix D: excitation shape
        float material = 0.0f, size = 0.0f, decay = 0.0f, strikePos = 0.0f;
        float modeStretch = 0.0f, decaySkew = 0.0f, airLoading = 0.0f;
        float modeScatter = 0.0f, b1 = 0.0f, b3 = 0.0f;
        float kettle = 0.0f;  // T4.7: the radiation term changes the decay
        float noiseCloud = 0.0f;  // T4.11: NoiseBody's mode set
        float headCoupling = 0.0f;  // T4.20: the Membrane's head pairs
        // Fix D: excitation-shaping params that change the probed strike peak.
        float clickMix = 0.0f, clickContact = 0.0f, clickBright = 0.0f;
        float noiseBurstContact = 0.0f;
        // MB-021 / MB-032: the other exciter params and the sample rate.
        float fmRatio = 0.0f, frictionPressure = 0.0f, feedbackAmount = 0.0f;
        float sampleRate = 0.0f;
        // T1.11 (MB-026): the seeded pitch-envelope start the probe measures
        // the bank at (0 when the pitch envelope is off).
        float startPitchHz = 0.0f;
        // T1.18 (MB-260): the MIDI velocity step an FMImpulse strike is probed
        // at (1..127); 0 for every exciter probed at velocity 1.0.
        int velocityStep = 0;
        // T3.4 (MB-262): what the resonance make-up is measured through (the
        // tone shaper, Nonlinear Coupling) and on (the noise layer, Mode
        // Inject, the pitch sweep). The click layer and Decay are keyed above.
        ToneShaperFilterType filterType = ToneShaperFilterType::Lowpass;
        float filterCutoff = 0.0f, filterResonance = 0.0f, filterEnvAmount = 0.0f;
        float filterEnvAttack = 0.0f, filterEnvDecay = 0.0f, filterEnvSustain = 0.0f;
        float drive = 0.0f, fold = 0.0f;
        float noiseMix = 0.0f, noiseCutoff = 0.0f, noiseResonance = 0.0f;
        float noiseDecay = 0.0f, noiseColor = 0.0f, noiseGain = 0.0f;
        float nonlinearCoupling = 0.0f, modeInject = 0.0f;
        float pitchEnvEndHz = 0.0f, pitchEnvTimeMs = 0.0f;
        // T3.4, fourth ruling (2026-11-26): the make-up is measured at the
        // trimmed body level, so a Body Trim change re-measures.
        float bodyTrim = 1.0f;
        // T4.42: the tension glide an FMImpulse Membrane reference (and
        // T3.4's resonance probe) is measured with.
        float tensionModAmt = 0.0f;
        [[nodiscard]] bool operator==(const StrikeNormKey&) const = default;
    };
    StrikeNormKey strikeNormKey_{};
    float         strikeNormGain_ = 1.0f;
    // T4.29 (MB-277): the shell's real-drive cap (shellRealDriveCap) and its
    // key: the body's strike-norm key, the body gain the probe drove the
    // shell with, and the shell's own inputs.
    struct ShellCapKey {
        StrikeNormKey body{};
        float bodyGain = 0.0f, size = 0.0f, material = 0.0f, coupling = 0.0f;
        [[nodiscard]] bool operator==(const ShellCapKey&) const = default;
    };
    ShellCapKey shellCapKey_{};
    float       shellCap_ = 1.0f;
    // T4.25 (MB-218): each modal body's reference scale per exciter type,
    // kBodyHeadroom / refPeak at the reference configuration, for the
    // prepared sample rate (sharedReferenceGains); whether this voice IS the
    // reference voice (plain per-configuration gain, no level factor); and
    // the cached level factor with its key (strikeLevelFactor; only the
    // key's exciter type and body-side fields are set).
    ReferenceGains referenceBodyGain_{};
    bool           referenceProbe_ = false;
    StrikeNormKey  strikeLevelKey_{};
    float          strikeLevelFactor_ = 1.0f;
    // T4.36 (MB-284): the level factor of the cached strike-norm measurement
    // (1 for the String and the reference voice; lastStrikeLevelFactor), the
    // test bypass that keeps it out of strikeNormGain_, and the Body Trim gain
    // noteOn applies to the body's output gain after the ceiling.
    float          strikeNormLevelFactor_ = 1.0f;
    bool           levelFactorBypassed_   = false;
    float          bodyTrimGain_          = 1.0f;
    // T4.39: the 48 kHz measurement a probe at another rate takes instead of
    // its own (setReferenceRateLevels), and the per-configuration gain of
    // the cached strike-norm measurement, before the level factor
    // (lastStrikeConfigGain).
    RateReferenceLevels refRate_{};
    bool                hasRefRateLevels_     = false;
    float               strikeNormConfigGain_ = 0.0f;
    // T4.14: the tension reference the cached probe measured (0 = none).
    float         strikeNormRefEnergy_ = 0.0f;

    // One-shot strike-norm gains supplied by VoicePool for the next noteOn,
    // and the gains the last noteOn applied (lastStrikeNormGains()).
    float suppliedBodyGain_  = 0.0f;
    float suppliedShellGain_ = 0.0f;
    float suppliedRefEnergy_ = 0.0f;
    // T4.13: the strike-level curve cached with the strike-norm gain (a
    // voice used on its own), the supplied one, the one the last noteOn used
    // (lastStrikeNormGains) and the grid points a probe voice measures too.
    StrikeLevelCurve strikeLevelCurve_{};
    float            strikeLevelRefAmpSq_ = 0.0f;  // the curve's full-velocity reference
    StrikeLevelCurve suppliedLevelCurve_{};
    StrikeLevelCurve usedLevelCurve_{};
    std::uint32_t    strikeLevelProbeSteps_ = 0;
    // T9.68: a Friction pad's expected strike peak (unity bank gain) on the
    // same grid, cached with the strike-norm gain (supplied and used as the
    // level curve), and this note's expected strike peak in body units (0 =
    // none: the tracked peak).
    StrikeLevelCurve frictionPeakCurve_{};
    float            frictionExpectedPeak_ = 0.0f;
    // T4.13: this note's gain on the click's direct output (level / velocity
    // when the strike level is measured, else 1).
    float            clickDirectGain_ = 1.0f;
    // T4.38 (QA): the click's drive into the body, kClickDriveFraction (half
    // amplitude, Phase 7) times clickDirectGain_.
    static constexpr float kClickDriveFraction = 0.5f;
    float            clickDriveGain_ = kClickDriveFraction;
    bool  gainsSupplied_     = false;
    float usedBodyGain_      = 1.0f;
    float usedShellGain_     = 1.0f;
    // T3.4 (MB-262): the tone shaper's resonance make-up cached with the
    // strike-norm gain (a voice used on its own), the supplied one and the
    // one the last noteOn applied (lastStrikeNormGains).
    float strikeNormResonanceMakeup_ = 1.0f;
    float suppliedResonanceMakeup_   = 1.0f;
    float usedResonanceMakeup_       = 1.0f;
    bool  resonanceMakeupProbe_      = true;  // setResonanceMakeupProbe

    // Natural (Size-derived) body fundamental in Hz, computed at noteOn.
    float naturalFundamentalHz_ = 0.0f;

    // Cached Phase 1 parameters (normalized 0-1)
    float material_  = 0.5f;
    float size_      = 0.5f;
    float decay_     = 0.3f;
    float strikePos_ = 0.3f;
    float level_     = 0.8f;

    // Fix plan T5.5 (MB-076): the level the output plays, gliding to level_
    // over a one-pole of kLevelSmoothMs after a live Level edit.
    static constexpr float kLevelSmoothMs = 5.0f;
    static constexpr float kLevelSnap     = 1.0e-6f;
    float levelCur_         = 0.8f;
    float levelSmoothCoeff_ = 1.0f;

    // Phase 8A: per-mode damping law, relative to the derived law
    // (kBodyDampingDerived = the derived law exactly; bodies/membrane_mapper.h).
    float bodyDampingB1_ = kBodyDampingDerived;
    float bodyDampingB3_ = kBodyDampingDerived;

    // Phase 8C: air-loading + per-mode scatter.
    float airLoading_  = 0.0f;
    float modeScatter_ = 0.0f;
    // Fix plan T4.7: Membrane radiation-damping amount.
    float kettle_      = 0.0f;
    // Fix plan T4.11: NoiseBody mode cloud (>= 0.5 = Dense).
    float noiseCloud_  = 0.0f;
    // Fix plan T4.20: Membrane head-pair coupling (0 = no pair).
    float headCoupling_ = 0.0f;

    // Phase 8D: head <-> shell coupling.
    float couplingStrength_   = 0.0f;
    float secondaryEnabled_   = 0.0f;  // 0 = off, >= 0.5 = on
    float secondarySize_      = 0.5f;
    float secondaryMaterial_  = 0.4f;
    // Cached at noteOn: effective coupling after stability clamp.
    float effectiveCoupling_  = 0.0f;

    // Phase 8E: nonlinear tension modulation (energy-dependent pitch
    // glide, Avanzini et al. JASA 2012 "Efficient synthesis of tension
    // modulation in strings and membranes based on energy estimation").
    float tensionModAmt_        = 0.0f;  // per-pad depth (norm)
    float tensionAmtEffective_  = 0.0f;  // knob * kTensionRatioAtFullStrike
    // T4.14: this note's full-velocity strike reference for E_norm, the
    // body bank's maximum modal amplitude^2 in the strike probe (0 = not
    // measured: String body, Feedback exciter; tension then falls back to
    // the energyEnv_ follower).
    float strikeRefEnergy_      = 0.0f;
    float energyEnv_            = 0.0f;  // one-pole amplitude^2 follower (wire, fallback)
    float energyAlphaGrid_      = 0.0f;  // follower coeff per control-grid step
    float energyRateNorm_       = 1.0f;  // (44.1 kHz / sr)^2, T2.12

    // T1.11 control grid: the voice-time clock (block-rate T3.13, BR-145: a
    // ControlClock, reset at noteOn, advanced by every rendered sample; its
    // position is the samples rendered since noteOn, its ticks the grid
    // points, interval controlGridSamples() from prepareComponents), and the
    // pitch (Hz, including the tension factor) and morph material last pushed
    // into the body.
    Krate::DSP::ControlClock controlClock_;
    float        lastPushedPitchHz_ = 0.0f;
    float        lastPushedMorph_   = 0.0f;
    // T6.11 cost round 2: the clock's position at the last morph push (0 at
    // noteOn, where the strike's material is pushed).
    std::int64_t lastMorphPushSample_ = 0;
    // T1.12: lastPushedPitchHz_ / naturalFundamentalHz_, the ratio pushModes
    // scales every re-mapped mode set by (noteOn seed, controlStep).
    float        currentPitchRatio_ = 1.0f;

    // T1.13 auto-release: the grace and hold times in samples (set by
    // prepare), the current run of consecutive output samples below the
    // quiet threshold (T8.7: kAutoReleaseBelowTail under the tail's peak
    // sample), and whether the voice was released (by MIDI or
    // by the auto-release) since its noteOn.
    int  autoReleaseGraceSamples_ = 0;
    int  autoReleaseHoldSamples_  = 0;
    int  quietRunSamples_         = 0;
    bool releaseLatched_          = false;
    // T8.7 test hook: the auto-release is off (setAutoReleaseBypassForTest).
    bool autoReleaseBypassed_     = false;
    // T8.7: the tail's peak sample (trackQuietRun), the largest squared
    // output sample since the note-on (a held note: since its note-off).
    float tailPeakSq_             = 0.0f;
    // T4.5 (BR-081): the Quietest steal's level follower (trackQuietRun) and
    // its per-sample release coefficient (prepareComponents).
    float stealLevel_             = 0.0f;
    float stealLevelRelease_      = 0.0f;
    // T6.11: the shared bank's bowed-mode taps are on (a held Friction bow).
    bool bowTapsOn_               = false;
    // T6.11: a Friction note's strike is running; the fast path records its
    // body peak (frictionStrikePeak_), the held bow's level reference.
    bool  trackStrikePeak_        = false;
    float frictionStrikePeak_     = 0.0f;

    // Voice identity
    std::uint32_t voiceId_    = 0;
    double        sampleRate_ = 0.0;

    // T2.23 (MB-025): per-hit noise seed. pending = VoicePool's seed for the
    // next noteOn; ownHitCount_ = hits of a voice used on its own.
    std::uint32_t pendingHitSeed_    = 0;
    bool          hasPendingHitSeed_ = false;
    std::uint32_t ownHitCount_       = 0;
    std::uint32_t currentHitSeed_    = 0;   // the seed of the note being played

    // State
    bool active_ = false;
    /// Block-rate T4.7: the net check point (voice sample) from which the
    /// body has been silent at every check point since; -1 when it was not
    /// silent at the last one. The safety net retires the voice once
    /// safetyNetSamples_ have passed since it (retireAtGridPoint).
    std::int64_t silentSinceSample_ = -1;
    /// The safety net's check interval in grid points (2048 voice samples at
    /// 48 kHz, 1856 at 44.1 kHz), and in samples at this voice's rate.
    static constexpr int kNetCheckGridPoints = 64;
    int netCheckSamples_ = 2048;
    /// The safety net's length: 65536 samples at 48 kHz (1.365 s), the old
    /// 256-block net at 48 kHz with 256-sample blocks (which retired after
    /// 257 blocks, one block later), while the net no longer depends on the
    /// block size (since T4.7 it is checked at net check points in voice
    /// time).
    static constexpr double kSafetyNetSeconds = 65536.0 / 48000.0;
    std::int64_t safetyNetSamples_ = 65536;
};

} // namespace Membrum
