#pragma once

// ==============================================================================
// Profundum - the parameter texts of the Presentation API's elements (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (SC-003)
// Plan: specs/krate-demo-phase11/plan.md (section 3.2, PD2)
//
// One row per parameter that an element of the editor shows, equal to plugins/profundum/demo/metadata.json. The element
// rows refer to these texts by VST ID. The texts are maintained by hand: a changed sidecar text changes here too
// (SC-003).
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "plugin_ids.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Profundum {

struct PresentationParameterText {
    std::int32_t parameter = -1;  // VST ID
    std::string_view semanticId;
    std::string_view title;
    std::string_view description;
};

inline constexpr std::size_t kNumPresentationParameterTexts = 91;
inline constexpr std::array<PresentationParameterText, kNumPresentationParameterTexts> kPresentationParameterTexts{{
    {.parameter = kOutputGainId,
     .semanticId = "global.output_gain",
     .title = "Output Gain",
     .description = "The final output level, from -inf to 0 dB, applied after the true-peak limiter at Output "
                    "Ceiling."},
    {.parameter = kVoiceModeId,
     .semanticId = "global.voice_mode",
     .title = "Voice Mode",
     .description = "Mono plays one note at a time, with glide and legato; Poly plays chords, with the voice count "
                    "set by Polyphony. The MONO / POLY switch in the header, visible on every page."},
    {.parameter = kPolyphonyId,
     .semanticId = "global.polyphony",
     .title = "Polyphony",
     .description = "How many notes can sound at once in Poly, 1 to 8. It is the CPU lever in Poly; Mono costs one "
                    "voice."},
    {.parameter = kOutputCeilingId,
     .semanticId = "global.output_ceiling",
     .title = "Output Ceiling",
     .description = "The highest true-peak level the output reaches, -12 to 0 dBTP. The output always ends in a "
                    "true-peak limiter at this ceiling."},
    {.parameter = kMacroWeightId,
     .semanticId = "macro.weight",
     .title = "Weight",
     .description = "A bipolar personality macro, neutral at 50 %. Toward 100 % it raises Depth, Body and Anchor "
                    "Level (each by up to 56 %); toward 0 % it lowers them by the same amount. It offsets the sound "
                    "the knobs describe and does not move the knobs."},
    {.parameter = kMacroDarkBrightId,
     .semanticId = "macro.dark_bright",
     .title = "Dark/Bright",
     .description = "A bipolar personality macro, neutral at 50 %. Toward Bright it raises Edge and Spectral Shift "
                    "(by up to 50 %) and Character Tone (by up to 30 %); toward Dark it lowers them by the same "
                    "amount. It does not move the knobs."},
    {.parameter = kMacroTightLooseId,
     .semanticId = "macro.tight_loose",
     .title = "Tight/Loose",
     .description = "The fourth personality macro, neutral at 50 %, in the Core Spectrum section. Toward Tight: "
                    "shorter attack, decay and release, a harder transient and more compression; toward Loose the "
                    "reverse. At 100 % the amp times are multiplied by 32 and Transient Attack is lowered by 15 dB."},
    {.parameter = kMacroCleanViolentId,
     .semanticId = "macro.clean_violent",
     .title = "Clean/Violent",
     .description = "A bipolar personality macro, neutral at 50 %. Toward Violent it raises Excitation Mix, "
                    "Excitation Drive and Character Amount (by up to 50 %) and Harmonic Fold (by up to 50); toward "
                    "Clean it lowers them by the same amount. It does not move the knobs."},
    {.parameter = kMassId,
     .semanticId = "macro.mass",
     .title = "Mass",
     .description = "Per endpoint: how heavy the note feels, 0 to 100: above 50 heavier, below 50 lighter, and 50 "
                    "changes nothing. One knob moves the core Depth and Body, the transient length, the fold, the "
                    "compression, the Anchor Level and an output trim together. A full sweep is smoothed over 40 ms; "
                    "the mod wheel and channel pressure add to it while you play."},
    {.parameter = kMorphPositionId,
     .semanticId = "macro.morph_position",
     .title = "Morph Position",
     .description = "Moves the sound from endpoint A (0 %) to endpoint B (100 %). Continuous values move smoothly; "
                    "stepped values change over once, near the middle of the travel. Morph Ramp Time sets how "
                    "quickly the sound follows a change, and Morph Modulation can move it without changing the saved "
                    "value."},
    {.parameter = kCoreDepthId,
     .semanticId = "core.depth",
     .title = "Depth",
     .description = "Per endpoint: how steeply the harmonics fall away above the fundamental, 0 to 100 %. High keeps "
                    "the energy in the fundamental and is rounder; low spreads it up through the harmonics and is "
                    "richer."},
    {.parameter = kCoreBodyId,
     .semanticId = "core.body",
     .title = "Body",
     .description = "Per endpoint: lifts the low harmonics (about 2 to 8) that carry the bass's body and make the "
                    "note sound full, 0 to 100 %."},
    {.parameter = kCoreBodyCurvatureId,
     .semanticId = "core.body_curvature",
     .title = "Body Curvature",
     .description = "Per endpoint: narrows or broadens the region Body lifts, 0 to 100 %."},
    {.parameter = kCoreBodyEmphasisId,
     .semanticId = "core.body_emphasis",
     .title = "Body Emphasis",
     .description = "Per endpoint: at 0 % all harmonics sound; toward -100 % the even harmonics fade for a hollower "
                    "tone."},
    {.parameter = kCoreEdgeId,
     .semanticId = "core.edge",
     .title = "Edge",
     .description = "Per endpoint: lifts the upper harmonics that give the bass its bite, 0 to 100 %."},
    {.parameter = kCoreShiftId,
     .semanticId = "core.shift",
     .title = "Spectral Shift",
     .description = "Per endpoint: moves the Body and Edge regions down (darker) or up (brighter) together, -100 to "
                    "+100 %; the centre is no change."},
    {.parameter = kCoreExcitationMixId,
     .semanticId = "core.excitation_mix",
     .title = "Excitation Mix",
     .description = "Per endpoint: blends the driven excitation into the clean tone, 0 to 100 %; 0 is clean."},
    {.parameter = kCoreExcitationDriveId,
     .semanticId = "core.excitation_drive",
     .title = "Excitation Drive",
     .description = "Per endpoint: how hard the excitation stage is driven, 0 to 100 %."},
    {.parameter = kCoreExcitationAsymmetryId,
     .semanticId = "core.excitation_asymmetry",
     .title = "Excitation Asymmetry",
     .description = "Per endpoint: biases the drive for uneven, even-harmonic grit, 0 to 100 %."},
    {.parameter = kCoreStiffnessId,
     .semanticId = "core.stiffness",
     .title = "Stiffness",
     .description = "Per endpoint: bends the upper harmonics sharp of the harmonic series, as a stiff string or a "
                    "metal bar does, for a metallic, bell-edged bass. Higher notes are stiffer, as on a piano; 0 "
                    "keeps the exact series."},
    {.parameter = kCorePhaseId,
     .semanticId = "core.phase",
     .title = "Phase",
     .description = "Per endpoint: turns the upper harmonics against the fundamental. The clean tone hardly changes, "
                    "but the waveform grows peakier, so Harmonic Fold and Character bite harder. 0 is the smoothest; "
                    "a change on a held note glides over at most 100 ms."},
    {.parameter = kAnchorWaveformId,
     .semanticId = "anchor.waveform",
     .title = "Anchor Waveform",
     .description = "Per endpoint: the shape of the sub tone: Sine, Triangle, Rounded Sine, Asymmetric Sine or "
                    "Octave Down. It is the Main page's CHARACTER menu, not the Character colouring stage."},
    {.parameter = kAnchorModeId,
     .semanticId = "anchor.mode",
     .title = "Anchor Mode",
     .description = "Per endpoint: how the sub tone tracks the note. Lock holds it steady on the played pitch; "
                    "Follow tracks the Mass's pitch, so the Drop and the glide move it too; Punch adds Punch Boost "
                    "to the start of each note for Punch Time; Ghost dips it at the start of each note for Ghost "
                    "Time, a kick-like thump."},
    {.parameter = kAnchorLevelId,
     .semanticId = "anchor.level",
     .title = "Anchor Level",
     .description = "Per endpoint: how loud the stable sub tone under the Mass is, 0 to 100 %. Weight and Mass both "
                    "reach it, so the balance between the two parts moves with them."},
    {.parameter = kAnchorPunchBoostId,
     .semanticId = "anchor.punch_boost",
     .title = "Punch Boost",
     .description = "Per endpoint: extra sub level at the note start in Punch mode, 0 to 12 dB."},
    {.parameter = kAnchorPunchTimeId,
     .semanticId = "anchor.punch_time",
     .title = "Punch Time",
     .description = "Per endpoint: how long the Punch boost lasts, 5 to 250 ms."},
    {.parameter = kAnchorGhostTimeId,
     .semanticId = "anchor.ghost_time",
     .title = "Ghost Time",
     .description = "Per endpoint: the timing of the dip in Ghost mode, 1 to 100 ms."},
    {.parameter = kAnchorFoldFeedId,
     .semanticId = "anchor.fold_feed",
     .title = "Anchor Fold Feed",
     .description = "Per endpoint: sends the sub tone into Harmonic Fold, the one route by which the Anchor reaches "
                    "a nonlinear stage. At 0 the fold never touches the Anchor; turned up, the sub tone itself is "
                    "folded with the Mass."},
    {.parameter = kDropAmountId,
     .semanticId = "drop.amount",
     .title = "Drop Amount",
     .description = "Per endpoint: how far the pitch falls into each note, 0 to 48 semitones: each note starts this "
                    "many semitones above its pitch and falls onto it."},
    {.parameter = kDropTimeId,
     .semanticId = "drop.time",
     .title = "Drop Time",
     .description = "Per endpoint: how long the pitch drop takes, 1 to 4000 ms."},
    {.parameter = kDropShapeId,
     .semanticId = "drop.shape",
     .title = "Drop Shape",
     .description = "Per endpoint: the curve of the pitch drop, 0 to 100 %."},
    {.parameter = kDropReboundId,
     .semanticId = "drop.rebound",
     .title = "Drop Rebound",
     .description = "Per endpoint: how much the pitch overshoots and settles at the end of the drop, 0 to 100 %."},
    {.parameter = kNoteMonoPriorityId,
     .semanticId = "note.mono_priority",
     .title = "Mono Priority",
     .description = "Which held note sounds in Mono: Last, Low or High."},
    {.parameter = kNoteLegatoId,
     .semanticId = "note.legato",
     .title = "Legato",
     .description = "Off or On. On lets overlapping notes glide without restarting the envelope."},
    {.parameter = kNotePortamentoId,
     .semanticId = "note.portamento",
     .title = "Portamento",
     .description = "The glide time between notes in Mono, 0 to 10 000 ms: the GLIDE knob in the header, visible on "
                    "every page. Its readout's unit follows Glide Mode."},
    {.parameter = kNotePortamentoModeId,
     .semanticId = "note.portamento_mode",
     .title = "Portamento Mode",
     .description = "Always glides on every note; Legato Only glides only between overlapping notes."},
    {.parameter = kNoteGlideModeId,
     .semanticId = "note.glide_mode",
     .title = "Glide Mode",
     .description = "How the glide is timed: Constant Time, Constant Rate or Quantized. The GLIDE readout's unit "
                    "follows it."},
    {.parameter = kNoteMemoryId,
     .semanticId = "note.memory",
     .title = "Note Memory",
     .description = "What carries over from one note to the next in Mono. Always Retrigger restarts the note from "
                    "the start every time; Legato carries the phase on across overlapping notes; Envelope Retrigger "
                    "restarts the envelope but not the oscillator; Oscillator Continuous lets the oscillator run on "
                    "through every note."},
    {.parameter = kNoteRetriggerId,
     .semanticId = "note.retrigger",
     .title = "Note Retrigger",
     .description = "Reset restarts the note's movement; Continue carries it on."},
    {.parameter = kNotePitchBendRangeId,
     .semanticId = "note.pitch_bend_range",
     .title = "Pitch Bend Range",
     .description = "The bend wheel range, 0 to 24 semitones."},
    {.parameter = kAmpAttackId,
     .semanticId = "amp.attack",
     .title = "Attack",
     .description = "Per endpoint: the amp envelope's time to full level, 0.1 to 10 000 ms. The amp envelope is one "
                    "per voice and shapes the Mass and the Anchor together."},
    {.parameter = kAmpDecayId,
     .semanticId = "amp.decay",
     .title = "Decay",
     .description = "Per endpoint: the amp envelope's time to fall to the Sustain level, 0.1 to 10 000 ms."},
    {.parameter = kAmpSustainId,
     .semanticId = "amp.sustain",
     .title = "Sustain",
     .description = "Per endpoint: the level the amp envelope holds while the key is down, 0 to 100 %."},
    {.parameter = kAmpReleaseId,
     .semanticId = "amp.release",
     .title = "Release",
     .description = "Per endpoint: the amp envelope's time to silence after the key is released, 0.1 to 10 000 ms. "
                    "The reported tail follows the longer of the two endpoints' Release."},
    {.parameter = kAmpAttackCurveId,
     .semanticId = "amp.attack_curve",
     .title = "Attack Curve",
     .description = "Per endpoint: bends the attack segment of the amp envelope, -100 to +100 %."},
    {.parameter = kAmpDecayCurveId,
     .semanticId = "amp.decay_curve",
     .title = "Decay Curve",
     .description = "Per endpoint: bends the decay segment of the amp envelope, -100 to +100 %."},
    {.parameter = kAmpReleaseCurveId,
     .semanticId = "amp.release_curve",
     .title = "Release Curve",
     .description = "Per endpoint: bends the release segment of the amp envelope, -100 to +100 %."},
    {.parameter = kFoldAmountId,
     .semanticId = "fold.amount",
     .title = "Harmonic Fold",
     .description = "Per endpoint: folds the waveform back on itself to grow new harmonics, 0 to 100; 0 is clean. It "
                    "is the FOLD knob of the Main page and appears in Core Spectrum and in Excitation & Fold; all "
                    "three are the same parameter."},
    {.parameter = kFoldShapeId,
     .semanticId = "fold.shape",
     .title = "Shape",
     .description = "Per endpoint: morphs the curve of the shaping stage, 0 to 100 %."},
    {.parameter = kCharacterId,
     .semanticId = "character.type",
     .title = "Character",
     .description = "Per endpoint: the type of colouring stage: Tube, Wavefold, Rectify, Bite, Crush or Fracture. In "
                    "the Wide image mode it adds a small offset between the two channels. It is not the Main page's "
                    "CHARACTER menu, which is Anchor Waveform."},
    {.parameter = kCharacterAmountId,
     .semanticId = "character.amount",
     .title = "Character Amount",
     .description = "Per endpoint: how much of the Character stage is heard, 0 to 100 %."},
    {.parameter = kCharacterToneId,
     .semanticId = "character.tone",
     .title = "Character Tone",
     .description = "Per endpoint: darkens or brightens the Character stage, 0 to 100 %."},
    {.parameter = kDynamicsTransientAttackId,
     .semanticId = "dynamics.transient_attack",
     .title = "Transient Attack",
     .description = "Per endpoint: boosts or softens the start of each note, -12 to +12 dB, in the dynamics stage "
                    "that Mass also drives."},
    {.parameter = kDynamicsTransientSustainId,
     .semanticId = "dynamics.transient_sustain",
     .title = "Transient Sustain",
     .description = "Per endpoint: boosts or softens the body that follows the start of each note, -12 to +12 dB, in "
                    "the dynamics stage that Mass also drives."},
    {.parameter = kFieldImageModeId,
     .semanticId = "field.image_mode",
     .title = "Image Mode",
     .description = "Per endpoint: Solid is mono, Spread widens above the crossover, Wide also adds the Character "
                    "offsets. In every mode the band below the crossover stays centred and the Anchor is identical "
                    "in both channels."},
    {.parameter = kFieldSpreadId,
     .semanticId = "field.spread",
     .title = "Spread",
     .description = "Per endpoint: the overall stereo width above the crossover, 0 to 100 %."},
    {.parameter = kFieldGravityId,
     .semanticId = "field.gravity",
     .title = "Gravity",
     .description = "Per endpoint: how far below the crossover the width begins, 0 to 100 %. At 0 the width reaches "
                    "lowest."},
    {.parameter = kFieldCrossoverId,
     .semanticId = "field.crossover",
     .title = "Crossover",
     .description = "Per endpoint: the frequency below which the bass stays centred, 60 to 250 Hz."},
    {.parameter = kFieldCurveId,
     .semanticId = "field.curve",
     .title = "Curve",
     .description = "Per endpoint: how quickly the width rises between the low and high knees, 0 to 100 %."},
    {.parameter = kFieldMotionDepthId,
     .semanticId = "field.motion_depth",
     .title = "Field Motion Depth",
     .description = "Per endpoint: how much the width moves over time, 0 to 100 %."},
    {.parameter = kFieldMotionRateId,
     .semanticId = "field.motion_rate",
     .title = "Field Motion Rate",
     .description = "Per endpoint: the speed of the width movement, 0 to 100 %."},
    {.parameter = kFieldMotionSourceId,
     .semanticId = "field.motion_source",
     .title = "Field Motion Source",
     .description = "Per endpoint: what moves the width: Drift wanders, Cycle repeats."},
    {.parameter = kFieldSyncId,
     .semanticId = "field.sync",
     .title = "Field Sync",
     .description = "Per endpoint: Off or On. On locks the width movement to the host tempo."},
    {.parameter = kFieldSyncRateId,
     .semanticId = "field.sync_rate",
     .title = "Field Sync Rate",
     .description = "Per endpoint: the note value of the synced width movement. Synced rates above 1 Hz fold into "
                    "0.5 to 1 Hz."},
    {.parameter = kMotionSourceId,
     .semanticId = "motion.source",
     .title = "Motion Source",
     .description = "Per endpoint: what moves the sound: Off, Env (an envelope), Cycle (a repeating cycle) or Drift "
                    "(a random drift), one source per voice aimed at Motion Target. Nothing moves until Motion "
                    "Amount is set away from 0. It is the MOTION selector of the Main page."},
    {.parameter = kMotionTargetId,
     .semanticId = "motion.target",
     .title = "Motion Target",
     .description = "Per endpoint: what Motion moves: Mass, Depth, Body, Edge or Shift."},
    {.parameter = kMotionAmountId,
     .semanticId = "motion.amount",
     .title = "Motion Amount",
     .description = "Per endpoint: how far and in which direction Motion moves its target, -100 to +100 %. At 0 "
                    "Motion does nothing, whatever the source."},
    {.parameter = kMotionDepthId,
     .semanticId = "motion.depth",
     .title = "Motion Depth",
     .description = "Per endpoint: the overall Motion depth, 0 to 100 %."},
    {.parameter = kMotionCycleRateId,
     .semanticId = "motion.cycle_rate",
     .title = "Cycle Rate",
     .description = "Per endpoint: the speed of the Cycle source, 0.01 to 20 Hz."},
    {.parameter = kMotionCycleShapeId,
     .semanticId = "motion.cycle_shape",
     .title = "Cycle Shape",
     .description = "Per endpoint: the waveform of the Cycle source: Sine, Triangle, Sawtooth, Square, S&H or Smooth "
                    "Random."},
    {.parameter = kMotionCycleSyncId,
     .semanticId = "motion.cycle_sync",
     .title = "Cycle Sync",
     .description = "Per endpoint: Off or On. On locks the Cycle to the host tempo."},
    {.parameter = kMotionCycleSyncRateId,
     .semanticId = "motion.cycle_sync_rate",
     .title = "Cycle Sync Rate",
     .description = "Per endpoint: the note value of the synced Cycle."},
    {.parameter = kMotionCyclePhaseId,
     .semanticId = "motion.cycle_phase",
     .title = "Cycle Phase",
     .description = "Per endpoint: the start phase of the Cycle, 0 to 360 degrees."},
    {.parameter = kMotionCycleRetriggerId,
     .semanticId = "motion.cycle_retrigger",
     .title = "Cycle Retrigger",
     .description = "Per endpoint: Off or On. On restarts the Cycle on each note."},
    {.parameter = kMotionCycleFadeInId,
     .semanticId = "motion.cycle_fade_in",
     .title = "Cycle Fade-In",
     .description = "Per endpoint: the time for the Cycle to reach full depth, 0 to 5000 ms."},
    {.parameter = kMotionPolarityId,
     .semanticId = "motion.polarity",
     .title = "Motion Polarity",
     .description = "Per endpoint: Bipolar or Unipolar. A Bipolar Env rests at minus the amount between notes; a "
                    "Unipolar one rests at the set value."},
    {.parameter = kMotionDriftSmoothnessId,
     .semanticId = "motion.drift_smoothness",
     .title = "Drift Smoothness",
     .description = "Per endpoint: how smoothly the Drift source wanders, 0 to 100 %."},
    {.parameter = kMotionEnvAttackId,
     .semanticId = "motion.env_attack",
     .title = "Env Attack",
     .description = "Per endpoint: the rise time of the Env source, 0.1 to 10 000 ms."},
    {.parameter = kMotionEnvDecayId,
     .semanticId = "motion.env_decay",
     .title = "Env Decay",
     .description = "Per endpoint: the fall time of the Env source, 0.1 to 10 000 ms."},
    {.parameter = kMorphAnchorModeId,
     .semanticId = "morph.anchor_mode",
     .title = "Anchor Morph Mode",
     .description = "How the Anchor takes part in the morph. Hold keeps endpoint A's Anchor all the way to B; Blend "
                    "moves it with the morph, like everything else; Yield keeps A's Anchor for most of the travel "
                    "and hands over to B's late. It is the MORPH BEHAVIOUR menu of the Main page, and appears in Sub "
                    "Anchor and Morph Behaviour."},
    {.parameter = kMorphEditTargetId,
     .semanticId = "morph.edit_target",
     .title = "Edit Target",
     .description = "Which endpoint, A or B, the sound parameters show and write. Switching it never changes the "
                    "sound. Host automation of a sound parameter writes the endpoint Edit Target selects at "
                    "playback. Edit Target is not automatable and is saved with the project; COMPARE A or B also "
                    "switches it to that side."},
    {.parameter = kMorphRampTimeId,
     .semanticId = "morph.ramp_time",
     .title = "Morph Ramp Time",
     .description = "How quickly the sound follows a change of Morph Position, 5 to 2000 ms, including the movement "
                    "of Morph Modulation: a full A-to-B move takes at least this long."},
    {.parameter = kMorphModSourceId,
     .semanticId = "morph.mod_source",
     .title = "Morph Mod Source",
     .description = "What moves the morph by itself: Off, Envelope, Cycle, Velocity or Mod Wheel. One source shared "
                    "by every voice; it moves Morph Position without changing the saved value. With Mod Wheel and a "
                    "non-zero Morph Mod Amount the wheel moves the morph and stops pushing Mass. Also MORPH MOD on "
                    "the Main page."},
    {.parameter = kMorphModAmountId,
     .semanticId = "morph.mod_amount",
     .title = "Morph Mod Amount",
     .description = "How far and in which direction the source moves the morph, -100 to +100 %: the morph travels "
                    "toward Morph Position plus Amount times the source, held inside 0 to 100 %. A positive Amount "
                    "pushes toward B, a negative one pulls back toward A. Also MORPH MOD on the Main page."},
    {.parameter = kMorphModAttackId,
     .semanticId = "morph.mod_attack",
     .title = "Morph Env Attack",
     .description = "The rise time of the morph envelope after each note starts, 0.1 to 10 000 ms. The envelope "
                    "restarts from 0 on every note-on the instrument accepts and has no release."},
    {.parameter = kMorphModDecayId,
     .semanticId = "morph.mod_decay",
     .title = "Morph Env Decay",
     .description = "The fall time of the morph envelope, 0.1 to 10 000 ms, for a full 100 % to 0 % fall; it stops "
                    "early at the Sustain level."},
    {.parameter = kMorphModSustainId,
     .semanticId = "morph.mod_sustain",
     .title = "Morph Env Sustain",
     .description = "The level the morph envelope rests at until the next note, 0 to 100 %."},
    {.parameter = kMorphModCycleShapeId,
     .semanticId = "morph.mod_cycle_shape",
     .title = "Morph Cycle Shape",
     .description = "The waveform of the morph Cycle: Sine, Triangle, Sawtooth, Square, S&H or Smooth Random. The "
                    "morph Cycle is free-running: no note restarts it."},
    {.parameter = kMorphModCycleRateId,
     .semanticId = "morph.mod_cycle_rate",
     .title = "Morph Cycle Rate",
     .description = "The speed of the morph Cycle when Morph Cycle Sync is Off, 0.01 to 20 Hz."},
    {.parameter = kMorphModCycleSyncId,
     .semanticId = "morph.mod_cycle_sync",
     .title = "Morph Cycle Sync",
     .description = "Off or On. On locks the morph Cycle to the host tempo at Morph Cycle Sync Rate, and Morph Cycle "
                    "Rate is not used."},
    {.parameter = kMorphModCycleSyncRateId,
     .semanticId = "morph.mod_cycle_sync_rate",
     .title = "Morph Cycle Sync Rate",
     .description = "The note value of one synced morph Cycle, 1/64T to 4/1D."},
}};

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
