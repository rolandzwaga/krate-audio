# Seraphis audit — 2027-01-01

Plugin version 1.1.5. Fix plan: [fix-plan.md](fix-plan.md).

## 1. Summary

Seraphis has serious faults in its sound: on the default patch it plays sharp, the reverb tail drifts out of tune, and note level, velocity response and spectrum choice do not behave as the controls suggest. No finding is critical, 30 are high, and several controls, macros and factory presets do little or nothing.

**Out of tune.** Inharmonicity makes the default patch 25.6 cents sharp (SER-015) and misplaces Organ partials (SER-024); Bell is 34 cents sharp (SER-034); morphing with Organ slides by an octave (SER-025). Reverb Size Breath detunes the tail by semitones (SER-001). Spectral Freeze shifts pitches (SER-035). Chamber rings flat (SER-075); released low notes settle on reverb modes (SER-072, PLAUSIBLE).

**Clicks, jumps, drones.** Loading presets over held sound clicks (SER-F201, SER-F203) or leaves an endless drone from the old preset (SER-F202). Bloom note-ons (SER-003), leaving reverb Freeze (SER-006) and Atmosphere Freeze (SER-008, SER-051) click or sweep. Many live control changes step or burst (SER-005, SER-014, SER-049, SER-053, SER-061, SER-063, SER-064, SER-069, SER-083, SER-090, SER-091).

**Level and dynamics.** Held notes sink and recover (SER-011); level depends on the voice's previous note (SER-012) or a material change (SER-013); velocity has almost no effect (SER-023). Glass, Metal Plate and Ice reduce every spectrum to nearly a sine (SER-022). Reverb Density colours the sound (SER-021); preset loudness differs by up to 20 dB (SER-079); high notes, low decays and reverb mix lose level (SER-004, SER-016, SER-050).

**Envelopes and voices.** Growth works once per voice (SER-019), repeated keys skip the attack (SER-020), Release is cut short (SER-026), morph start depends on the voice (SER-032), stealing loses mask edits and chord notes (SER-017, SER-040). Bloom reaches only some notes (SER-002). Pedal, pitch bend and All Notes Off do nothing (SER-094).

**Edits and stored state.** Re-preparing replaces edited spectra with factory ones (SER-038); loads or dropdowns can discard edits (SER-031, SER-039, SER-116). Edit mode is blank in silence (SER-018), and other editing faults follow (SER-065–SER-068).

**Controls and presets that do little.** Atmos Freeze (SER-027), Entropy macro (SER-030), saturation (SER-029), shimmer (SER-007), Position (SER-056), drift (SER-078), wander (SER-080, PLAUSIBLE) and others (SER-033, SER-084–SER-087, SER-112 PLAUSIBLE). Delay Sync off keeps the synced time (SER-036). Stored Freeze leaves presets without reverb or delay (SER-028, SER-037). Most factory presets never leave their first spectrum (SER-081).

Tests miss pitch, keyboard level, full-pool chords and repeated notes (SER-042–SER-048).

**Not looked at.** Nothing was judged by listening. Most measurements used single DSP classes, often at one sample rate, not the whole plugin; several large headers were read only in part; no real host or editor window was exercised, and some findings rest on code reading alone. Average CPU load was excluded. Unverified, all low: SER-096–SER-098, SER-100–SER-111, SER-113, SER-114, SER-117, SER-F102, SER-F204.

## 2. Statistics

| Severity | CONFIRMED | PLAUSIBLE | UNVERIFIED | Total |
|---|---|---|---|---|
| critical | 0 | 0 | 0 | 0 |
| high | 30 | 0 | 0 | 30 |
| medium | 60 | 2 | 0 | 62 |
| low | 10 | 1 | 20 | 31 |

Refuted: 2. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).

## 3. Scope

Left out because a permanent check guards it: allocation in `process()`, the state and preset paths, block size and sample rate (the rows in `plugins/seraphis/tests/block_rate_baseline.txt` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.

```text

aether
  read: dsp/include/krate/dsp/effects/aether_reverb.h, dsp/include/krate/dsp/processors/diffusion_network.h, dsp/include/krate/dsp/processors/pitch_shift_processor.h, plugins/seraphis/src/parameters/aether_params.h, plugins/seraphis/src/engine/seraphis_engine_config.h, plugins/seraphis/src/processor/processor.cpp, dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/systems/seraphis_macro_matrix.h
  not checked: dsp/include/krate/dsp/primitives/stft.h was not read; the spectral stage was only measured at diffusion 0, where it is transparent, and the level and sound of Spectral Diffusion above 0 were not measured; the per-sample code of the granular shifter in pitch_shift_processor.cpp was not read; its grain sidebands and aliasing were not measured on their own; the diffuser's own delay steps while Size moves (snapSmoothers once per 64 samples) were not separated from the delay-line steps; bloom after a voice steal and after a polyphony change was read in the engine only in part and not rendered; click on setDensity changes and the tone of the damping control; growth was looked for only at 48 kHz with decay 60 s, damping 0, mod depth 1, sends 0 or 1, size 0 / 0.5 / 1 and dimensionality 0 / 0.5 / 1 over 90 s: none found, every tail fell below -115 dB; recovery path: it is armed by non-finite values only and peaks stayed below 0.8 in those runs; loud multi-voice playing through the whole plugin was not rendered
atmosphere
  read: dsp/include/krate/dsp/systems/atmosphere_engine.h, dsp/include/krate/dsp/processors/grain_scheduler.h, dsp/include/krate/dsp/core/grain_envelope.h, dsp/include/krate/dsp/primitives/rolling_capture_buffer.h (LinearReader, extractSlice), dsp/include/krate/dsp/processors/grain_span_simd.h, dsp/include/krate/dsp/primitives/stft.h (OverlapAdd), dsp/include/krate/dsp/processors/spectral_freeze_oscillator.h (prepare, reset, freeze, unfreeze, processBlock, synthesizeFrame), dsp/include/krate/dsp/systems/seraphis_voice.h (atmosphere calls, noteOn, silence, isFinished), dsp/include/krate/dsp/systems/seraphis_engine.h (freeze latch and retry, steal teardown, dispatch), plugins/seraphis/src/parameters/atmosphere_params.h (ranges, defaults, Position), plugins/seraphis/src/engine/seraphis_engine_config.h
  not checked: Reverse grains were only read, not measured: SeraphisVoice does not forward setGrainReverseProbability, so the plugin cannot reach them.; The SIMD kernel body (grain_span_simd.cpp) was not read; only its effect was measured.; STFT analysis class of stft.h was not read; blur at 0 and its level were measured, a listening check for a frame-rate buzz was not done.; All measurements ran at 48 kHz on the DSP classes, none through the full Processor.; Checked and found sound: a note on a finished, reused slot has the previous note's grains at -110 dB or lower, a stolen slot is fully cleared, the wrap and read-ahead limits hold by the arithmetic read, mono sum is 3.2 dB below the channels at every setting (incoherent, no cancellation).
body
  read: dsp/include/krate/dsp/systems/continuous_body.h, plugins/seraphis/src/parameters/body_params.h, dsp/include/krate/dsp/systems/seraphis_voice.h (noteOn, reset, silence, setup and render order), dsp/include/krate/dsp/systems/seraphis_engine.h (applyVoiceParams, event dispatch, non-finite recovery), dsp/tests/unit/systems/continuous_body_test.cpp (cold start and bypass reset cases; the other cases run, not read)
  not checked: modal_resonator_bank.h, waveguide_string.h, timevar_comb_bank.h and diffusion_network.h were measured through the body, not read line by line; the known Membrum and Innexus defects of the bank and the string were not matched one by one; Recovery after an overflow: read only, not provoked; no defect seen in the code; Flutter of the diffusion cloud was not measured. Its decay was: at Damping 0 to 30 % the measured decay time is 0.8 to 1.0 times the display; at Damping 100 % and 30 s it is 10 to 16 s; Retuning per chunk while the cloud drifts, Resonance and Damping steps: only the step size and level were measured on C4 (Glass, Strings, Chamber), no defect found; All measurements at 44.1 kHz on Linux, without listening; the proposed fixes of the estimator were tried in a scratch copy only, never in the repository, and not against Vorago
cloud
  read: dsp/include/krate/dsp/systems/harmonic_cloud.h, dsp/include/krate/dsp/processors/harmonic_oscillator_bank_simd.cpp, dsp/include/krate/dsp/systems/seraphis_voice.h (calls into the cloud only), dsp/include/krate/dsp/systems/seraphis_macro_matrix.h (cloud rows and apply), plugins/seraphis/src/parameters/cloud_params.h (ranges and defaults), plugins/seraphis/src/processor/processor.cpp (repushPartialOverrides and its call after the macros)
  not checked: Perceived pitch by listening or a pitch model: only the frequency of the partials was computed; Level and clicks after the body, reverb and limiter: all measurements are at the cloud output; Amplitude drift beyond 30 minutes (30 minutes at 50 cents drift moved the orbit energy of partials 1 to 32 by under 4 % and of partials 48 and 64 by about 25 %, under 1 dB, not reported); Sample rates other than 48 kHz in the measurements; The existing test suite with the suggested fixes: they ran only in a scratch copy against the measurement program; the fixes for the fundamental, the pan smoothing and the 4 kHz limit were not tried
compromises
  read: specs/seraphis-phase*/compliance.md (grep hits and gap lists), specs/seraphis-phase*/spec.md (amendment, restatement and ruling passages), specs/Seraphis-roadmap.md (success and exit criteria), dsp/include/krate/dsp/systems/seraphis_voice.h (setSpectralState gate, grep), dsp/include/krate/dsp/systems/continuous_body.h (FR-033a cold-start notes, grep), dsp/include/krate/dsp/systems/seraphis_macro_matrix.h (grep), plugins/seraphis/tests/integration/ui_perf_test.cpp (ceiling and baseline constants, grep)
  not checked: Judged settled (or test-method / CI / process only): P2 SC-005, SC-007; P3 D5, D6, D12, D15-D18; P4 FR-070a, FR-033a cold-start ramp; P5 SC-004, FR-022, FR-025 truncation; P6 FR-055 bloom path, SC-002, SC-006, peak bound 4 to 8; P7 SC-006(b), SC-009, SC-015; P8 SC-001, SC-004, SC-016, SC-020, SC-027/FR-044, SC-005a; P9 FR-050, FR-057, SC-004, SC-008, SC-009; P10 SC-015, dsp scope change; P11 D1, D2, OQ-4, SC-009, SC-010(b), SC-014, SC-017, SC-019, SC-031; P12 FR-029a, SC-017; P11.5 exit criteria and P12 SC-025 (whole-process() at most 25 % of a core): not reported, because average CPU load is excluded from this brief. For whoever owns CPU: kSc010BaselinePinned is still false (plugins/seraphis/tests/integration/ui_perf_test.cpp:881) and no new CPU measurement was made; P12 SC-029 / FR-034a (presets never listened to): known, excluded; Nothing was built or run; 'settled' rests on the compliance records plus the spot greps listed above, not on a re-run of each test
editor-wiring
  read: plugins/seraphis/resources/editor.uidesc, plugins/seraphis/src/plugin_ids.h, plugins/seraphis/src/ui/cloud_view.cpp, plugins/seraphis/src/ui/cloud_view.h, plugins/seraphis/src/ui/edit_sub_controller.cpp, plugins/seraphis/src/ui/edit_sub_controller.h, plugins/seraphis/src/ui/drawer_container.cpp, plugins/seraphis/src/ui/macro_ring_knob.h, plugins/seraphis/src/controller/controller.cpp, plugins/seraphis/src/processor/processor.cpp
  not checked: Menu entry order against each StringListParameter label table (menus are filled from the parameter; labels not read); No test or editor was run; findings come from reading code; Whether a retired voice leaves non-zero cloud amplitudes on screen after release; Real-window behaviour of CSlider wheel gestures
followup-1
  read: dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/effects/aether_reverb.h, plugins/seraphis/src/processor/processor.cpp
  not checked: Listening: the consequence is measured as band levels only, with Bloom Send at 100 %; the Mix 50 % comparison covers one test note.; The wet level is compared with the same run whose stale bloom voices were released by hand, not with a run at Polyphony 2 from the start, because that run uses other voice slots and so other random seeds.; No dedicated render for a steal while the note-on is pending or for a same-note retrigger: both are only inside random note runs (12 notes, 200 to 400 blocks, Polyphony 2, 8 and 16; 36 runs without Polyphony changes, 0 leaks). Those runs end-check only, so a leak that healed before the end would not show.; Non-finite recovery was raised through the engine's test probe (12 random runs, 0 leaks), not by a real non-finite sample, and not combined with a Polyphony decrease.; setActive off and on (12 random runs): 0 driven resonators right after each deactivation and at the end.; More than 8 sounding voices: 16 notes at Polyphony 16 with one partial each, 0 left at the end and late ends of evicted voices did nothing; not rendered at higher Richness apart from the random runs.; The fix was compiled into a scratch build only; the existing test suites were not run against it.
followup-2
  read: plugins/seraphis/src/processor/processor.cpp, plugins/seraphis/src/engine/seraphis_engine_config.h, plugins/seraphis/src/parameters/component_state.h, plugins/seraphis/tests/integration/preset_load_test.cpp, plugins/seraphis/tests/preset_test_support.h, plugins/seraphis/tests/seraphis_test_fixture.h, dsp/include/krate/dsp/systems/harmonic_cloud.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/effects/aether_reverb.h
  not checked: Measured without a finding: no level burst at a load. In 26 factory pairs (14 held, 12 tail) the highest 10 ms level in the 2 s after the load was at most 0.7 dB above the louder of A and B, and the snapped macros, Body, Atmosphere, Master Gain, saturation and delay-send values did not burst either; Limiter gain reduction was not read from the limiter; only the tap before tape and limiter was compared with the output (at most about 1 dB apart); Carry-over after the tail has gone: two A presets without a freeze, one with the bloom send at full, one with all five macros at 1, and four presets left behind with a freeze on leave the same levels as a fresh instance; the remaining spectral differences vanish when A and B share the seed (Ghost Choir and Event Horizon checked); Per-partial mask and pan edits that a user preset brings into sounding voices were not rendered; param_continuity_test.cpp was only searched for its test names, not read; Body Mix jumps give a small click (3 to 6x) on a load and also when turned live; taken as part of SER-100 and not traced further; The freeze hold of finding 2 is a design and was not built; the fixes of findings 1 and 3 were built into a private copy and measured; Only 48 kHz and block 512 were rendered
followup-3
  read: dsp/include/krate/dsp/processors/true_peak_limiter.h, dsp/include/krate/dsp/systems/seraphis_engine.h (prepare, processOutputStage, sum gain), plugins/seraphis/src/processor/processor.cpp (renderSlice from the reverb to the output stage, getLatencySamples), plugins/seraphis/tests/seraphis_test_fixture.h, specs/seraphis-phase7-voice-engine/spec.md (FR-052 to FR-054)
  not checked: 16 held notes were measured only at the base settings, and for the middle register only on the default patch, Temple Rim, Orbit Study and Spiral Arms; Resonance, Bloom Send and macro Bloom at maximum were measured with 4 low, 4 middle and 8 middle notes, not with 1, 8 low or 16.; Master Gain 2 was derived by doubling the pre-output tap at Master Gain 1; a real render at Master Gain 2 was made for one case only (Quiet Machine, 4 middle notes) and gave the same band levels.; Audibility was judged from band levels and a simple masking model, not by listening.; No finding on the sum gain: it follows the Polyphony setting, not the sounding notes, as FR-052 of the phase 7 spec decides. In practice one note at Polyphony 1 is 9 dB louder than at 8; on the loud presets it then reaches up to 3.5 dB of gain reduction at Master Gain 1, and the default patch stays 7 dB below the ceiling.; The tape stage's own harmonics at levels above 0 dBFS were not assessed as a defect (SER-029 is known); the limiter figures are taken after the tape stage, so they do not include them.
followup-4
  read: dsp/include/krate/dsp/processors/spectral_state.h, dsp/include/krate/dsp/processors/spectral_state.cpp, specs/seraphis-phase3-spectral-morph/spec.md
  not checked: pmc.txt prints no table of formant means in Hz (Table I is stimuli, Table II is significance only, the means are in figures), so Vowel and Choir were compared with formants.txt only.; Hibbert lists only the rim partials (hum, tierce, nominal and above), not the prime or the quint.; Bell as a bar or handbell spectrum: the papers cover church bells only, and no spec or comment names a bell type (spec FR-022 says 'inharmonic metal').; No listening test of Vowel or Choir; the comparison is on formant frequencies, levels and widths computed from the amplitude law.
life-modulators
  read: dsp/include/krate/dsp/processors/breathing_modulator.h, dsp/include/krate/dsp/processors/tidal_modulator.h, dsp/include/krate/dsp/processors/orbit_modulator.h, dsp/include/krate/dsp/processors/brownian_drift.h, dsp/include/krate/dsp/processors/spline_trajectory.h, dsp/include/krate/dsp/processors/growth_envelope.h, dsp/include/krate/dsp/processors/multi_stage_envelope.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/systems/atmosphere_engine.h, dsp/include/krate/dsp/effects/aether_reverb.h, plugins/seraphis/src/parameters/life_mod_params.h, plugins/seraphis/src/processor/processor.cpp
  not checked: aether_reverb.h, atmosphere_engine.h, seraphis_engine.h and processor.cpp were read only where they advance or read a life modulator or start a voice; continuous_body.h reads none of the seven classes; the readers of SplineTrajectory and BrownianDrift inside spectral_morph_engine.h and entropy_processor.h, and the drift lanes of harmonic_cloud.h; whether a velocity change on a repeated key clicks at low Body Mix: one probe showed no clear step above the new steady state; the measurements ran on SeraphisEngine alone, without the plugin processor, the macros or the reverb
lit-aether
  read: dsp/include/krate/dsp/effects/aether_reverb.h, dsp/include/krate/dsp/processors/diffusion_network.h, dsp/include/krate/dsp/core/rate_reference.h, dsp/include/krate/dsp/core/interpolation.h, plugins/seraphis/src/engine/seraphis_engine_config.h, plugins/seraphis/src/parameters/aether_params.h
  not checked: Already reported in aether.json with measurements and not repeated here: the in-loop DC blocker shortens the low-frequency decay, Size Breath detunes the tail, delay lengths move in 64-sample steps, leaving Freeze sweeps the read pointers, the shimmer is nearly inaudible above 200 Hz; Checked in the code, no defect found: the three matrices are orthogonal with determinant -1 and the path between them is a rotation, so the loop stays lossless while it moves; the cubic read never has a gain above 1; per-line gains follow Jot and include the injection; echo density reaches 0.9 of Gaussian within 20 to 100 ms; Loop stability of the shimmer with the granular shifter was not measured again (aether.json: no growth in 90 s renders); pitch_shift_processor.cpp was not read; The Schur reduction in aether_reverb.h (lines 1035 to 1400) was read only in part; the gain derivation of the harmonic bloom (header item 5f) was read but not recalculated; Schlecht and Habets 1606.07729 and 1912.08888 and Dal Santo and others 2402.11216 were downloaded but not read: orthogonal matrices need no further proof, and no defect depends on scattering or colour optimisation; Schroeder and Logan 1961 (mode density rule) was not opened, only its account by J. O. Smith; Sizes and decays were measured at 48 kHz only
lit-atmosphere
  read: dsp/include/krate/dsp/systems/atmosphere_engine.h, dsp/include/krate/dsp/processors/grain_scheduler.h, dsp/include/krate/dsp/core/grain_envelope.h, dsp/include/krate/dsp/processors/grain_span_simd.h, dsp/include/krate/dsp/processors/spectral_freeze_oscillator.h, dsp/include/krate/dsp/primitives/stft.h, dsp/include/krate/dsp/primitives/rolling_capture_buffer.h
  not checked: Regular triggering and jitter were checked by calculation only: Density stops at 20 grains/s, so triggering stays below the pitch range, and grains of 50 ms or more keep envelope side lobes within tens of Hz of each partial; no defect found there.; The short blur window (1024 points, 23 ms) spreads a 110 Hz line so far that only 15 % of its energy stays within a semitone at blur 1; the specification chose 1024 on purpose (OQ-3), so it is not reported as a finding.; Laroche and Dolson, 'Improved phase vocoder time-scale modification of audio', IEEE Trans. Speech and Audio Processing, 1999 (identity phase locking): not opened, known only through the reference in their WASPAA 1999 paper.; Keller and Truax 1998 was searched by keyword, not read in full; Bitton and others (arXiv 2008.01393) was not opened, because it is background only.; The measurements used the DSP classes at 44.1 kHz (freeze also at 48 kHz), not the complete plugin; how loud the aliased partials are in real Seraphis clouds was not measured.
lit-body
  read: dsp/include/krate/dsp/systems/continuous_body.h, dsp/include/krate/dsp/processors/modal_resonator_bank.h, dsp/include/krate/dsp/processors/waveguide_string.h, dsp/include/krate/dsp/systems/timevar_comb_bank.h, dsp/include/krate/dsp/primitives/comb_filter.h, dsp/include/krate/dsp/systems/seraphis_voice.h, plugins/seraphis/src/parameters/body_params.h, tools/seraphis_preset_defs.h
  not checked: Bell and wine-glass mode ratios (kGlassRatios) against a measured table: no primary source opened; Room mode density against a plate for Chamber: six combs are a documented simplification; Kuttruff, Room Acoustics, was not opened; Waveguide dispersion and the loss filter of Strings in depth: only ring pitch (within 5 cents) and decay time were measured; the Membrum audit covers the filter design; The diffusion cloud after the resonators: only its feedback and loop-time formulas were read, nothing was measured; Jaffe and Smith 1983 and Leissa 1969 were not opened; both are cited second-hand; The measurements used a single voice and the body alone, not the whole plugin with reverb and limiter
lit-cloud
  read: dsp/include/krate/dsp/systems/harmonic_cloud.h, dsp/include/krate/dsp/systems/spectral_morph_engine.h, dsp/include/krate/dsp/processors/spectral_state.h, dsp/include/krate/dsp/processors/spectral_state.cpp, dsp/include/krate/dsp/processors/entropy_processor.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/seraphis_macro_matrix.h, plugins/seraphis/src/parameters/cloud_params.h, tools/seraphis_preset_defs.h
  not checked: Not repeated here because cloud.json and morph-entropy.json already report them, and this reading of the code agrees: Inharmonicity raises the fundamental by sqrt(1+B) (25.6 cents at the default), the Bell spectrum starts at ratio 1.02 (34 cents sharp), and the level normalizer counts partials above Nyquist.; Bell partials against published church-bell tables (hum, prime, tierce, quint, nominal): the code has ratios 1.02, 2.15, 3.50, 5.12, 7.07. Papers: Charnley, Perrin and de Pont, 'Normal modes of church bells' (www.ioa.org.uk), and Hibbert, 'Partial Frequencies and Chladni's Law in Church Bells', 2014 (www.scirp.org). Both hosts are blocked here.; Vowel and Choir formants against a formant table: Hillenbrand and others, 1995 (homepages.wmich.edu, pmc.ncbi.nlm.nih.gov) is blocked here.; How much inharmonicity shifts the perceived pitch beyond the first partial: Jarvelainen, Verma and Valimaki, ICMC 2000, not found as full text; Jarvelainen, Valimaki and Karjalainen on the audibility of inharmonicity (core.ac.uk) is blocked here.; Measured B values of real pianos: only search-result summaries were seen, so no claim rests on them.; Linear against dB interpolation of amplitudes: the sources disagree (Kazazis and others, Eq. 2, use the logarithm; the McGill thesis found the logarithm smoother, but quotes another paper that recommends linear), so the linear law is not reported.; No audio was rendered and no listening was done; the numbers come from the cloud's and the morph engine's own read-out functions with the oscillator kernel stubbed.; The recurrence oscillator, equal-power panning, phase handling and random detuning were compared by reading only; no deviation worth a finding was seen.
macros-parameters
  read: plugins/seraphis/src/plugin_ids.h, plugins/seraphis/src/parameters/ (all packs: handlers, registration, formatters, defaults; component_state.h only grepped), plugins/seraphis/src/engine/seraphis_engine_config.h, plugins/seraphis/src/processor/processor.cpp (routing, push and render functions), dsp/include/krate/dsp/systems/seraphis_macro_matrix.h, dsp headers: relevant functions of seraphis_voice.h, seraphis_engine.h, spectral_morph_engine.h, harmonic_cloud.h, atmosphere_engine.h, aether_reverb.h, tools/seraphis_preset_defs.h (excerpts and a check of the normalized-value comments)
  not checked: No build or audio render: findings are from code and arithmetic; component_state.h save/load (out of scope); controller.cpp registration beyond the register*Params call list and setParamNormalized; Every factory preset value against its description; Body material engines' internal use of the body parameters, and the DSP ranges behind delay width and wander rate
measured
  read: specs/seraphis-audit/probes/audit_accuracy-results.txt (all flagged rows; B2 and D2 only for flags), specs/seraphis-audit/probes/audit_audibility-results.txt (flagged rows, macros, C_fine, D rows), specs/seraphis-audit/probes/audit_accuracy.cpp.txt (click meter, neutral patch, steal and velocity cases), specs/seraphis-audit/probes/audit_audibility.cpp.txt (drift read-back), specs/seraphis-audit/probes/audit_audibility.js.txt (sweep contexts, macro cases), dsp/include/krate/dsp/systems/seraphis_macro_matrix.h (kRows), dsp/include/krate/dsp/systems/harmonic_cloud.h (drift and mutation), dsp/include/krate/dsp/systems/seraphis_engine.h (output stage, atmosphere freeze), dsp/include/krate/dsp/systems/vorago_engine.h (setOutputDriveDb), dsp/include/krate/dsp/processors/tape_saturator.h (simple model), dsp/include/krate/dsp/processors/brownian_drift.h, dsp/include/krate/dsp/effects/aether_reverb.h (freeze, geometry modulation), plugins/seraphis/src/processor/processor.cpp (push functions, send, wander, synced travel), plugins/seraphis/src/engine/seraphis_engine_config.h (applyAetherParams), tools/seraphis_preset_defs.h (the presets named in the findings)
  not checked: Flagged groups whose cause is already a finding in another hunt file and is not repeated here. The cause was taken from that file, not traced again. Body (body.json): level hole after the onset, swell 6.8 to 13.1 dB beyond the envelope in B1 and -26 to -46 dB within 2 s in D_agc; material switch in B3, dips to 16.0 dB and overshoot to 11.5 dB; velocity in E4, 10.5 dB of range missing with the Input AGC on.; Same, atmosphere (atmosphere.json, lit-atmosphere.json): level rise of 20.6 dB over Density and 23.7 dB over Grain Length without spreads (C1, C2); Blur -6.1 dB (C3); frozen layer 7.2 to 7.4 dB louder and +20.8 / -25.4 cents off (C4); Position dead above its first quarter.; Same, reverb (aether.json, lit-aether.json): low-band decay short by 48 % at 4 s and 74 % at 15 s, size 0.1 (D1), which the DC blocker explains to within 27 %; Mix law 12 to 14 dB (D3); shimmer inert in Angelic Drift.; Same, other files: synced journey never shorter than 1 s (A6, morph-entropy.json); notes above 107 sound at 4000 Hz (A1, cloud.json); stolen voice ends in a 1 ms ramp, click ratio 11.4 at polyphony 1 with the default patch (E3, voices-engine.json); presets that never leave their first spectrum (morph-entropy.json).; No finding for E2 (every echo 31 ms late at 48 kHz, also in tempo sync): the lateness is a recorded decision, ruling R14 (c) 'kept, not subtracted', processor.cpp:772-777. The user may want to revisit it for synced echoes.; No finding for the 'same note again' clicks at -9.3 ms in E3 on the neutral patch: the time is that of the note-off 32 ms earlier plus the chain latency, and that patch sets the release to its minimum, so the test signal causes it.; No finding for A3 partial levels (random start phase, up to 2.9 dB, documented and inaudible) and the H level row.; A_resonance rows: not judged. The meter compares a band with the median of two neighbours on each side, so a single strong partial or the upper edge of a spectrum also triggers it; needs listening. Glass Carillon (52 % of its energy above 6 kHz) was taken as the author's choice.; Macro rows not traced to a cause: Dream raises the default patch by 8.7 dB, Gravity spans 7.8 dB on Continuum and is weak above 0.5 on the default patch, Bloom is weak above 0.5 on Continuum and spans 9.6 dB on Orbit Study.; Sweeps with little effect not traced: Cloud Env Offset Spread, Atmos Pan Spread, Atmos Jitter, Aether Damping (the test note has little treble), Env Stage 1 (masked by the body's gain control), Delay Tilt and Width.; The suggested values were not rendered in the plugin; only HarmonicCloud and TapeSaturator were run alone to check the causes.
morph-entropy
  read: dsp/include/krate/dsp/processors/spectral_state.h, dsp/include/krate/dsp/processors/spectral_state.cpp, dsp/include/krate/dsp/systems/spectral_morph_engine.h, dsp/include/krate/dsp/processors/entropy_processor.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/systems/seraphis_macro_matrix.h, dsp/include/krate/dsp/systems/harmonic_cloud.h, plugins/seraphis/src/processor/processor.cpp, plugins/seraphis/src/parameters/morph_params.h, plugins/seraphis/src/parameters/dropdown_mappings.h, tools/seraphis_preset_defs.h
  not checked: How audible each entropy stage is to a listener: only the stage weights and lifecycle numbers were checked, no listening test or literature on detuning thresholds; Whether the formant-like spectra (Choir, Vowel, Breath) sound like their names: only tuning, level and partial counts were checked; The amplitude laws of the factory spectra apart from Bell, in the .cpp file; The large headers and processor.cpp were read only in the parts that touch the morph, the entropy and the slots
process-effects
  read: plugins/seraphis/src/processor/processor.cpp, plugins/seraphis/src/parameters/effects_params.h, plugins/seraphis/src/parameters/dropdown_mappings.h, plugins/shared/src/processor/block_slicer.h, dsp/include/krate/dsp/effects/spectral_delay.h
  not checked: midside_processor.h: only its use in runWanderStage was read; level and mono sum of the wander were measured at one note only, without a defect; Saturation at 0: the code path was read and the output level checked, distortion against the input was not measured with a phase-correct comparison; The fixed 35 ms lateness of the first echo is not reported: ruling R14 (c) of the block-rate audit keeps it; Preset load while a frozen send sounds: the new preset keeps the old frozen spectrum if both have the freeze on (read, not measured); All measurements were made at 44.1 kHz and 512-sample blocks
threading
  read: plugins/seraphis/src/processor/processor.cpp, plugins/seraphis/src/processor/processor.h, plugins/seraphis/src/ui/edit_message.h, plugins/seraphis/src/controller/controller.cpp, plugins/seraphis/src/ui/cloud_view.cpp, extern/vst3sdk/public.sdk/source/vst/utility/dataexchange.cpp, plugins/seraphis/tests/unit/state_v3_test.cpp, plugins/seraphis/tests/integration/preset_load_test.cpp, plugins/seraphis/tests/integration/partial_edit_test.cpp
  not checked: processor.cpp was read in full only for setState / getState, setActive, connect / disconnect, notify, process, the staging ring, pushAllSurfaces, applyEditMessage and publishCloudFrame, and in part for setupProcessing; processor.h only around the shared members; block_slicer.h and cloud_view.cpp only in excerpts.; Shared items found correct, by reading: partialPanStaging_ / partialPanOverrideBits_ / partialMaskBits_ (writer message thread, reader audio thread, relaxed values behind the release / acquire flag partialOverridesPending_; a half-written table lasts at most until the next block, because the flag is raised after the last write); cloudFrameEnabled_ (relaxed, publishes nothing else); forcePushAllPending_ and the slicer's request flags (release / acquire); dataExchangeHandler_ (plain pointer, safe only while the host connects and disconnects with processing stopped, as VST3 requires); cachedCloudFrame_ (UI thread only, queueOpened refuses background dispatch).; ThreadSanitizer run of 50 s (process() against edits of kinds 0 to 3, getState and setState on a second thread, 95,294 blocks of 16 samples, no notes): no report. Only processor.cpp, the harness and three SDK files were instrumented. Blend and tilt edits were not in it, and x86 cannot show a reordering that only ARM allows; memory orders were checked by reading.; Malloc-family calls inside process(): 0 in 3,695 blocks of 512 samples at 48 kHz, counted by replacing malloc / calloc / realloc / free / aligned_alloc / posix_memalign, with notes, slot edits and every parameter at 1, 0 and 0.5. Not run at other sample rates, with factory presets, or with a connected DataExchange queue.; The DataExchange queue with a real host (native API and IMessage fallback) and a disconnect during playback were only read, not run.; Hosts that call getState or setState from a thread other than the message thread: the mirror members are not atomic and rely on that thread; no such host was tested.
voices-engine
  read: dsp/include/krate/dsp/systems/seraphis_engine.h, dsp/include/krate/dsp/systems/seraphis_voice.h, dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/processors/tape_saturator.h, dsp/include/krate/dsp/processors/true_peak_limiter.h, dsp/include/krate/dsp/processors/growth_envelope.h, dsp/include/krate/dsp/primitives/rolling_capture_buffer.h, plugins/seraphis/src/processor/processor.cpp
  not checked: Limiter pumping and saturation at extreme settings (maximum drive, resonance, Saturation, master gain 2, 16 voices). At velocity 0.8, 10 to 12 s, the initial patch and all 42 factory presets leave the output stage idle: only Warm Static with 6 notes goes over the ceiling (0.06 % of samples, 0.3 dB). One note peaks between -25 and -7 dBFS.; The freeze capture was read, not timed: it is staggered to one voice per 64 samples. The slice times were taken with blur on and freeze off, on a shared 4-core machine, as the minimum of 4 identical renders.; The tail buffer and timing of bloom events handed to the reverb (other hunters' area).; Whether the legato retrigger of a releasing note (envelope jumps to sustain in about 5 ms, no new attack) is wanted: it is a documented decision (phase 7 spec, Q8), measured as free of clicks with the body fully wet.
weak-tests
  read: dsp/tests/unit/systems/seraphis_voice_test.cpp, dsp/tests/unit/systems/seraphis_engine_test.cpp, dsp/tests/unit/effects/aether_reverb_test.cpp, dsp/tests/unit/systems/harmonic_cloud_test.cpp, dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp, plugins/seraphis/tests/integration/macro_wiring_test.cpp, plugins/seraphis/tests/integration/preset_render_sweep_test.cpp, plugins/seraphis/tests/integration/processor_audio_test.cpp, plugins/seraphis/tests/integration/partial_edit_test.cpp
  not checked: The covered files were searched and read in parts only, not whole.; dsp [.slow] _Full cases were not built or run.; entropy_processor, spectral_morph_engine, continuous_body and seraphis_macro tests were not read for weak assertions.; Level against polyphony, sound quality after a live cloud-view edit, and Aether freeze over minutes were not checked for coverage beyond case names.

```

## 4. Measurements

- [audit_accuracy-A1_keyboard.csv](probes/audit_accuracy-A1_keyboard.csv)
- [audit_accuracy-A2_controls.csv](probes/audit_accuracy-A2_controls.csv)
- [audit_accuracy-A3_spectra.csv](probes/audit_accuracy-A3_spectra.csv)
- [audit_accuracy-A4_morph.csv](probes/audit_accuracy-A4_morph.csv)
- [audit_accuracy-A5_entropy.csv](probes/audit_accuracy-A5_entropy.csv)
- [audit_accuracy-A6_travel.csv](probes/audit_accuracy-A6_travel.csv)
- [audit_accuracy-B1_body.csv](probes/audit_accuracy-B1_body.csv)
- [audit_accuracy-B2_decay.csv](probes/audit_accuracy-B2_decay.csv)
- [audit_accuracy-B3_switch.csv](probes/audit_accuracy-B3_switch.csv)
- [audit_accuracy-C1_density.csv](probes/audit_accuracy-C1_density.csv)
- [audit_accuracy-C2_length.csv](probes/audit_accuracy-C2_length.csv)
- [audit_accuracy-C3_pitch.csv](probes/audit_accuracy-C3_pitch.csv)
- [audit_accuracy-C4_freeze.csv](probes/audit_accuracy-C4_freeze.csv)
- [audit_accuracy-D1_decay1.csv](probes/audit_accuracy-D1_decay1.csv)
- [audit_accuracy-D1_decay15.csv](probes/audit_accuracy-D1_decay15.csv)
- [audit_accuracy-D1_decay4.csv](probes/audit_accuracy-D1_decay4.csv)
- [audit_accuracy-D2_extras.csv](probes/audit_accuracy-D2_extras.csv)
- [audit_accuracy-D3_freeze.csv](probes/audit_accuracy-D3_freeze.csv)
- [audit_accuracy-E1_eight.csv](probes/audit_accuracy-E1_eight.csv)
- [audit_accuracy-E1_one.csv](probes/audit_accuracy-E1_one.csv)
- [audit_accuracy-E1_sixteen.csv](probes/audit_accuracy-E1_sixteen.csv)
- [audit_accuracy-E1_triad.csv](probes/audit_accuracy-E1_triad.csv)
- [audit_accuracy-E2_send.csv](probes/audit_accuracy-E2_send.csv)
- [audit_accuracy-E3_wander.csv](probes/audit_accuracy-E3_wander.csv)
- [audit_accuracy-E4_velocity.csv](probes/audit_accuracy-E4_velocity.csv)
- [audit_accuracy-H_harness.csv](probes/audit_accuracy-H_harness.csv)
- [audit_accuracy-results.txt](probes/audit_accuracy-results.txt)
- [audit_accuracy.cpp.txt](probes/audit_accuracy.cpp.txt)
- [audit_audibility-fine.csv](probes/audit_audibility-fine.csv)
- [audit_audibility-inert.csv](probes/audit_audibility-inert.csv)
- [audit_audibility-late.csv](probes/audit_audibility-late.csv)
- [audit_audibility-macros.csv](probes/audit_audibility-macros.csv)
- [audit_audibility-params.csv](probes/audit_audibility-params.csv)
- [audit_audibility-presets.csv](probes/audit_audibility-presets.csv)
- [audit_audibility-results.txt](probes/audit_audibility-results.txt)
- [audit_audibility-seeds.csv](probes/audit_audibility-seeds.csv)
- [audit_audibility.cpp.txt](probes/audit_audibility.cpp.txt)
- [audit_audibility.js.txt](probes/audit_audibility.js.txt)

## 5. Findings

### High

#### SER-001 — Size Breath retunes the whole reverb tail by 2 to 7 semitones at the shipped default

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3336-3355`

**Problem.** updateGeometry() adds breath (depth * [-1,1]) to the Size control and then maps it through 0.25 * 2^(4 * size). Depth 0.20 therefore moves all eight delay lengths together by up to +/-0.8 octave, depth 0.80 (Dream macro at 1) over the full 4 octaves. The sound that recirculates in the lines is pitch-shifted by the same ratio, and because all lines move together nothing averages out.

**Consequence.** The reverb tail of a held chord slides out of tune with the dry note, continuously and by several semitones, on the default patch. This is a pitch error in a synth for harmonic clouds, not a slow change of room size.

**Evidence.** Code: `const float breath = sizeBreathDepth_ * breath_.getCurrentValue(); sizeCombined_ = std::clamp(sizeSm_.getCurrentValue() + breath, 0.0f, 1.0f);` and sizeScale: `0.25f * std::exp2(4.0f * v)`. Measured at 48 kHz, 0.5 s burst of 440 Hz started at 20 different seconds, mod depth and tide 0, all else default, strongest spectral peak of the tail: breath 0 -> 0 to 10 cents off; breath 0.20 (default) -> 1 s after the burst mean 238, max 440 cents, 2 s after mean 422, max 770 cents; breath 0.80 -> mean 611, max 1950 cents after 1 s.

**Suggested fix.** aether_reverb.h: keep the breath out of the common delay scale. In updateGeometry() compute currentSizeScale_ from sizeSm_ alone (this is what the delay lines, diffuser and Jot gains use) and apply the breath to the lines only as a bounded excursion: length = base * (1 + kBreathExcursion * sizeBreathDepth_ * breath), with kBreathExcursion = 0.006 (about 10 cents at depth 1). To keep the breathing audible as space, let the same breath value modulate quantities that do not shift pitch: the decay time used in updateDecayAndDamping() (for example T60 * 2^(0.5 * depth * breath), clamped to 0.5..60 s) and the density. If real room-size motion must stay, read each line with two heads at fixed lengths and crossfade between them every few hundred ms instead of moving the read length. Include the breath in the headroom used for maxSizeScale_ and in the line sizing (excursionFactor). Changes the sound of all presets with breath > 0, so refresh the reference fingerprints.

**Failing test.** TEST_CASE "AetherReverb_SizeBreath_KeepsTailInTune" in dsp/tests/unit/effects/aether_reverb_test.cpp: default controls with mix 1, mod depth 0, tide 0; for 10 burst start times spread over one 20 s breath period feed 0.5 s of 440 Hz and find the strongest peak of a 200 ms Hann window 1 s after the burst; assert it is within 30 cents of 440 Hz for breath depth 0.20 and 0.80. Today it is up to 440 and 1950 cents off.

**Verification.** Round 1, confirmed: aether_reverb.h:3337-3348 adds depth * breath to Size and scales all delay lengths by 0.25 * 2^(4v) (:3313), and the loop reads those moving lengths directly (:4677), so recirculating sound is pitch-scaled by the length ratio; the default depth is 0.20 (aether_params.h:64) at a 20 s period, pushed by applyAetherTargets (seraphis_engine_config.h:105). Reproduced independently on the real class (48 kHz, 440 Hz burst, mod depth and tide 0, 10 start times): breath 0 gives at most 5 cents error, breath 0.20 gives mean 233 / max 425 cents after 1 s and mean 435 / max 775 cents after 2 s, breath 0.80 up to 1945 cents after 1 s. With a held 440 Hz tone at depth 0.20, 26 to 78 % of the wet power was more than 50 cents off pitch in 10 of 11 windows, against 0 % at depth 0. FR-070 of specs/seraphis-phase6-aether-space/spec.md:1147 does decide that Size breathes, but it treats this as room size and never mentions the pitch shift, so it is not a documented acceptance; at the default mix of 0.35 the effect is in the shipped sound. The finding has no stored probe in specs/seraphis-audit/probes, but its numbers match this re-measurement.

#### SER-002 — Bloom resonator pool is taken by the first one to three notes, later notes of a chord get none

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:2679-2738`

**Problem.** bloomNoteOn() claims up to 32 slots for one voice out of a pool of 32 (kMaxBloomResonators), and acquireBloomSlot() refuses to take a driven slot, so it returns -1 once the pool is full and the note is registered with no resonators. Slots freed later are never given to notes that are still held. The engine sends up to kBloomPartialCap = 32 partials per voice. In addition only 8 bloom voices exist (kMaxBloomVoices) while polyphony goes to 16.

**Consequence.** With Bloom up, only the lowest-numbered first notes of a chord bloom. At Richness 1, which the Bloom macro itself drives, one single note takes everything. When that first note ends, the notes still held have no bloom at all until they are played again.

**Evidence.** Code: `const std::size_t wanted = std::min(count, static_cast<std::size_t>(kMaxBloomResonators));` ... `if (slot < 0) { break; }`. Measured with the real SeraphisEngine feeding the reverb (notes 45, 52, 57 at default settings): driven slots 0 -> 12 -> 24 -> 32, so note 3 gets 8 of 12 and note 4 would get 0. Partials sent per note by Richness: 0.3 -> 3, 0.6 -> 12, 0.8 -> 28, 1.0 -> 32. Two notes with 32 partials: after note 2 still 32 driven, all owned by note 1; after note 1 off: 0 driven although note 2 is held. Wet level at the second note's 164.8 Hz fundamental: -18.8 dB with its resonators, -24.6 dB when the first note owns the pool.

**Suggested fix.** aether_reverb.h: give every voice a fixed share. Set kMaxBloomVoices = 16 and add kBloomResonatorsPerVoice = 8 with kMaxBloomResonators = 128; in bloomNoteOn() use wanted = min(count, kBloomResonatorsPerVoice); when no free or released slot is left, take the quietest released slot as today. seraphis_engine.h: change kBloomPartialCap from 32 to 8 so that collectHeldPartials() sends the 8 loudest partials (it already selects by amplitude). To hold the CPU cost, pass processSympatheticBankSIMD the highest allocated slot index rounded up to 8 instead of the full pool, and prefer the lowest free slot (already the case). Resize bloomPartials_ in plugins/seraphis/src/processor/processor.h (it follows kBloomPartialCap) and update tests that pin 32.

**Failing test.** TEST_CASE "AetherReverb_Bloom_EveryHeldNoteGetsResonators" in dsp/tests/unit/effects/aether_reverb_test.cpp: call bloomNoteOn for 8 voices, each with the 32 harmonics of its own fundamental; after each call assert getActiveBloomResonatorCount() grew by at least 4; then bloomNoteOff(0) and assert the count is still > 0. Today the count is 32 after the first call, does not grow, and is 0 after voice 0 is released.

**Verification.** Round 1, confirmed: Traced on the live path: Processor::deliverBloomEvents (processor.cpp:2670-2691) sends up to 32 partials per voice (seraphis_engine.h:263, :939), bloomNoteOn breaks when acquireBloomSlot returns -1 because every slot is driven (aether_reverb.h:2679-2729, :3711-3735), and releaseBloomVoice (:3743-3759) never gives freed slots to notes still held. Only the 8-voice limit is documented as accepted (phase 7 spec FR-071); starving a note is not, and the phase 6 spec FR-056 says a full bank retires its oldest voice, which the code does only for voice entries, not for resonators. Own probe of AetherReverb (48 kHz, 4-note chord, mix 1, bloom send 0.6, which is what the Bloom macro reaches at 1 together with Richness 1, seraphis_macro_matrix.h:279-327): 12 partials per note gives 12/24/32/32 driven slots, and the starved fourth note is 5.0 dB lower at its fundamental than with 8 slots per note. With 32 partials the first note holds all 32, and its note-off leaves 0 driven, so the steady wet level falls from -28.6 to -43.1 dB, the level without any bloom, while three notes are still held. Limits: the bloom send defaults to 0 and the only factory preset that raises it uses the Bloom macro at 0.45 (tools/seraphis_preset_defs.h:431), but Bloom is one of the five main macros and the note-off comes only when the voice has finished its release (8 s by default), so overlapping notes and chord changes hit this regularly.

#### SER-003 — Every bloom note-on and every reclaimed resonator steps the level of the bloom output: a click and a 2 to 4 dB jump

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3862-3915`

**Problem.** refreshBloomDerived() recomputes bloomInvSqrtCount_ = 1 / sqrt(allocated slots), and from it chunkBloomEmphasisGain_ and chunkBloomGain_, the moment a slot is claimed or cleared. renderSlice multiplies the ringing bank output with these gains without any ramp. Going from 12 to 24 slots is an instant factor 0.707 on the sound that is already ringing. updateBloom() steps it back up each time a released slot is reclaimed.

**Consequence.** With Bloom up, a new note puts a click on the held chord and ducks its bloom at once; as released resonators are reclaimed the level climbs back in small steps. Note attacks in this synth are slow, so nothing masks it.

**Evidence.** Code: `bloomInvSqrtCount_ = (allocated > 0u) ? (1.0f / std::sqrt(static_cast<float>(allocated))) : 0.0f;`, `chunkBloomEmphasisGain_ = send01 * kBloomEmphasisGain * bloomInvSqrtCount_;`, used as `const float emphasis = unfreeze * chunkBloomEmphasisGain_ * shelved;`. Measured with a steady 220 Hz input, bloom send 0.6, 12 resonators ringing, then 12 more for a second note: largest sample-to-sample step 0.0140 before, up to 0.1196 at the note-on (8.5 times); energy above 1220 Hz relative to the total -130.0 dB without the second note, -41.1 dB with it; level -9.3 -> -11.4 dB at once. With 8 -> 32 slots at send 1: -3.9 -> -8.3 dB.

**Suggested fix.** aether_reverb.h: smooth the two gains per sample. Add two members bloomGainNow_ and bloomEmphasisNow_ and in renderSlice step 5 move them toward chunkBloomGain_ and chunkBloomEmphasisGain_ with a one-pole of 50 ms (coefficient computed in prepare()), and use them in place of the chunk values for bloomRet and emphasis. Keep the stability guard safe: when chunkBloomGain_ falls, set bloomGainNow_ = min(bloomGainNow_, chunkBloomGain_) only if the ceiling would be exceeded, otherwise ramp (the ceiling 0.30 leaves room for a 50 ms ramp). When the bank was not live before, start both at the target, because the resonators start from zero. Reset both in reset() and clearBloomBankState().

**Failing test.** TEST_CASE "AetherReverb_Bloom_SecondNoteDoesNotClick" in dsp/tests/unit/effects/aether_reverb_test.cpp: mix 1, breath, tide and mod depth 0, bloom send 0.6, 12 harmonics of 110 Hz on voice 0, steady 220 Hz sine at 0.25; after 5 s call bloomNoteOn(1, 12 harmonics of 164.8 Hz); repeat at four 64-sample offsets; assert that the largest |y[n+1]-y[n]| in the 5000 samples after the note-on is below 1.5 times the largest before it. Look past the spectral stage's latency (about 1100 samples). Today the ratio reaches 8.5.

**Verification.** Round 1, confirmed: bloomNoteOn calls refreshBloomDerived at once (aether_reverb.h:2742), which recomputes 1/sqrt(allocated) (:3862-3863) and both return gains (:3878, :3915); renderSlice multiplies the ringing bank with them per sample without a ramp (:4756-4762), and only the send itself is smoothed. The FR-058 comment (:3834-3848) keeps the count large on release to avoid a hard cut but does not cover the step when slots are claimed or cleared, so this is not a documented decision. An independent probe of the header (48 kHz, 12 + 12 resonators, mix 1, send 0.6, one 64-sample offset) gave -9.27 to -11.40 dB for the 220 Hz sine, with the largest sample step rising 2.15 times (7.5 times with a 12-partial input); I did not reproduce the 8.5 times of the finding, which used several offsets. At the plugin's default mix 0.35 with the 12-partial input the rise is 2.4 times at send 0.6, 1.25 times at 0.3 and none at 0.1, and the total level barely moves because the dry sound dominates. It is reachable in normal playing: default Richness 0.60 (cloud_params.h:66) gives 64^0.6 = 12 partials per note (harmonic_cloud.h:1498) and the Bloom macro raises the send up to 0.6 (seraphis_macro_matrix.h:323-328), but the send defaults to 0, and a note with 32 or more partials fills the bank so that later notes cause no step.

#### SER-006 — Leaving Freeze sweeps every read pointer to the new size in 50 ms: an audible pitch swoop

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:4674-4677`

**Problem.** During the freeze ramp the code crossfades the delay LENGTH between the latched and the live value and reads once. Breath, drift and the Size smoother keep running under freeze, so on release the live length can be far from the latched one and the read pointer travels the whole distance in the 50 ms ramp.

**Consequence.** Switching Freeze off plays a fast pitch sweep, with part of the stored sound read backwards, instead of letting the frozen sound fade into the live tail. It happens at the shipped default breath depth, and also when Size was changed during the freeze.

**Evidence.** Code: `const float d = (freezeRamp > 0.0f) ? crossfade(dynamicDelay, latchedDelay_[i], freezeRamp) : dynamicDelay; delRead[i] = delayReadInterpolated(i, d);`. Measured at default breath 0.20, 440 Hz input, freeze held for 5 s: line 7 goes from 5781 to 8808 samples in the 50 ms ramp, 1.26 samples of delay per sample of time, so it reads backwards. Energy more than 60 Hz away from 440 Hz: -8.5 dB while frozen, -0.8 dB during the release. With breath 0 (length 5088 -> 5084) the release reads -45.1 dB.

**Suggested fix.** aether_reverb.h, renderSlice step 1: crossfade the two SIGNALS, not the lengths. For 0 < freezeRamp < 1: delRead[i] = crossfade(delayReadInterpolated(i, dynamicDelay), delayRead(i, (size_t)latchedDelay_[i]), freezeRamp); for freezeRamp >= 1 read only the latched integer length; for 0 only the dynamic one. On entering freeze both lengths are less than one sample apart, so the fade stays clean. In refreshControlState()/snapshotBlockScalars() make sure that on the first thawed chunk chunkDelayStart_ equals chunkDelayEnd_, so that with glideGeometryPerSample on the dynamic head does not sweep either.

**Failing test.** TEST_CASE "AetherReverb_FreezeRelease_DoesNotSweepPitch" in dsp/tests/unit/effects/aether_reverb_test.cpp: mix 1, mod depth 0, breath 0, size 0.5, 440 Hz input for 4 s; setFreeze(true), then setSize(0.65) under freeze, 2 s later setFreeze(false). In a 200 ms Hann window centred on the 50 ms release ramp, assert that the energy more than 60 Hz away from 440 Hz is below -25 dB relative to the total. With length interpolation the lines move by a factor of about 1.5 in 50 ms and the measure approaches 0 dB.

**Verification.** Round 1, confirmed: aether_reverb.h:4674-4677 crossfades the read LENGTH over the 50 ms ramp; under freeze updateGeometry() is skipped (:3968-3969) while breath_ and sizeSm_ keep advancing in runControlStep(), so the first thawed chunk jumps effectiveDelay_ to the live value and the read pointer travels from latchedDelay_ to it. The plugin reaches this through ID 1204 (seraphis_engine_config.h:138) with the shipped breath depth 0.20 (aether_params.h:64), and FR-033 / FR-034 of the phase 6 spec only say that the ramp is reversed and a stored Size then applies, not that a swoop is accepted. The cited measurement is not in the committed probes, so I re-measured AetherReverb alone at 48 kHz, 440 Hz: after a 5 s hold line 7 goes 5781 -> 8809 samples (1.26 samples per sample, reads backwards), off-pitch energy is -7.9 dB frozen and -0.8 dB at the release, against -44.9 dB without a freeze and -45.1 dB with breath 0; holds of 1 to 15 s other than near a whole 10 s half period give -0.6 to -2.1 dB, and Size 0.50 -> 0.65 under freeze gives -1.1 dB. Limits: with the input still sounding at the default mix 0.35 the dry signal masks most of it (-22.6 dB frozen, -18.8 dB at the release), but with the input silent, the usual way to play a frozen tail, it is fully exposed at the same mix (-0.9 dB) and the swept sound keeps recirculating (-4.6 dB one second later).

#### SER-008 — Atmosphere Freeze loops a raw 2048-sample cut: a click every 43-46 ms, heard as a 21-23 Hz buzz

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:1034-1037`

**Problem.** captureFreeze() hands the newest 2048 ring samples to SpectralFreezeOscillator::freeze(), which takes the FFT without an analysis window, keeps every magnitude and advances bin k by exactly k*2*pi*hop/N per frame. The resynthesis is therefore the exact periodic repetition of the cut block. Its last and first samples do not join, so the splice step repeats every N samples. The Hann overlap-add cannot smooth it, because all overlapped frames carry the same periodic signal.

**Consequence.** Every frozen sound that is not aligned to the FFT bins (all real notes) gets a hard click 21 to 23 times per second. The factory preset Ghost Choir freezes at 70 % mix.

**Evidence.** atmosphere_engine.h:1034 `capture_.extractSlice(freezeCapture_[0].data(), freezeCapture_[1].data(), need, 0);` and :1036 `freezeOsc_[ch].freeze(...)`; spectral_freeze_oscillator.h:260 `Forward FFT WITHOUT analysis window`. Measured on AtmosphereEngine at 48 kHz, mix 1: a 440 Hz sine of amplitude 0.5 frozen gives a largest second difference of 0.521, the clean sine 0.00166 (314 times more), and output[i] equals output[i-2048] within 7e-6. A bin-aligned 468.75 Hz sine gives 0.00188, clean. A 20-partial 110 Hz tone: largest step 0.452 frozen, 0.039 in the source.

**Suggested fix.** atmosphere_engine.h only (the oscillator is shared with other plugins). In captureFreeze() make the block loop seamlessly before freeze(): with N = freezeOsc_[0].getFftSize() and X = N/4, require getAvailableSamples() >= N + X, extract N + X samples into freezeCapture_ (size it N + X in prepare()), call them x[0..N+X). Build y[i] = x[X+i] for i < N-X; for i >= N-X, with w = 0.5 - 0.5*cos(pi*(i-(N-X)+1)/(X+1)), y[i] = (1-w)*x[X+i] + w*x[X+i-N]. The last y sample then leads into x[X] = y[0]. Do it in place (the tail only reads indices below X, so write the tail first, then pass freezeCapture_.data()+X). Pass N samples to freeze(). Update the availability test in AtmosphereEngine_FreezeCaptureAndRelease.

**Failing test.** AtmosphereEngine_FreezeLoopHasNoSplice, dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp: 48 kHz, 440 Hz sine of amplitude 0.5 for 2 s, captureFreeze(), setFreezeMix(1), skip 1 s, then over 2 s assert the largest |x[i]-2x[i-1]+x[i-2]| is below 8 times that of the source sine (today 314 times), and RMS within 3 dB of the source.

**Also reported as.** lit-atmosphere: Atmos Freeze is a raw 46 ms loop with a hard seam: it buzzes at 21.5 Hz and moves the pitch to the FFT grid. freeze() transforms one frame without an analysis window, and every bin k then advances by its bin-centre phase 2*pi*k*hop/N per frame. That is a circular rotation of the captured frame by one hop, so all overlapping frames hold the same value at the same output time and the Hann overlap-add (sum 1) only multiplies them by 1. The output is the captured block played as a loop of N samples (2048 = 46.4 ms at 44.1 kHz) with no crossfade at the seam. The comment says the synthesis window 'ensures smooth overlap-add reconstruction' for frequencies off the bin grid; the measurement contradicts it. The published phase vocoder advances a component by its own instantaneous frequency times the hop, with the bins around a peak rotated together. Fix proposed there: Add an opt-in mode to SpectralFreezeOscillator, so Ruinae's oscillator_adapters.h keeps its sound, and use it in AtmosphereEngine. (1) spectral_freeze_oscillator.h: add 'void freezeTracked(const float* input, size_t length)' that needs length == fftSize_ + hopSize_ and returns without effect otherwise. Window input[0..N) and input[hop..hop+N) with the Hann table synthesisWindow_, transform both (one more Complex vector of numBins_, allocated in prepare()); magnitudes and initial phases come from the SECOND frame. For k in 2..numBins-3, k is a peak if its magnitude exceeds both neighbours on each side. Peak increment per hop: e = 2*pi*k*hop/N; d = phase2[k] - phase1[k] - e, wrapped to [-pi, pi]; inc = e + d. Split the axis halfway between neighbouring peaks and give every bin of a region the inc of its peak, in a second vector trackedIncrements_ (no peak: keep phaseIncrements_). Set a member bool tracked_ = true; freeze() and reset() set it to false. Move the output-buffer reset and pipeline pre-fill of freeze() into a private helper that both functions call. (2) synthesizeFrame(): when tracked_, advance phaseAccumulators_ by trackedIncrements_ and use a normalisation of 1 / sum(w^2) at 75 % overlap (= 1 / 1.5 for Hann) in place of colaNormalization_, because the frame now carries the analysis window as well; partialMode_ stays as it is. (3) atmosphere_engine.h: size freezeCapture_[ch] in prepare() (line 545) to getFftSize() + getHopSize(); in captureFreeze() set need = getFftSize() + getHopSize(), keep the early return on too little history, extract 'need' samples and call freezeTracked(). Correct the comment in freeze(). No allocation is added outside prepare().

**Verification.** Round 1, confirmed: atmosphere_engine.h:1034-1036 passes the raw newest 2048 samples to freeze(); spectral_freeze_oscillator.h:253-275 transforms them unwindowed and :599-602 advances every bin by its bin-centre phase, so the output is the block repeated with an unsmoothed seam. Nothing enables partialMode_ here, no later stage hides the seam, and the phase 5 spec (FR-050..FR-054, SC-007) checks level and mix-crossfade clicks, not the seam. My own probe at 48 kHz reproduced the numbers: 440 Hz sine, largest second difference 0.521 against 0.00166 in the source, period-2048 repeat within 6.8e-6; 468.75 Hz is clean. In SeraphisEngine (note 48, Chamber, body mix 0.55, freeze engaged at 8 s) the largest second difference rises from 0.0052 to 0.039 at Freeze Mix 0.7 and 0.054 at 1.0 (17 and 14 dB below peak), and energy above 6 kHz rises from -83 to -45 and -42 dB re RMS; on a triad the rise is about 7 to 10 dB and partly masked. The Ghost Choir claim is overstated: with Freeze already latched, seraphis_engine.h:1190-1202 captures the first 43 ms or so of the 2 s attack (seraphis_voice.h:368), and the same engine probe (default spectra, not the full preset) then shows almost no added step (0.0052 against 0.0052); the defect is heard when Freeze is engaged on a sounding note with Freeze Mix up, which is the normal use of the control although both are off by default.

#### SER-011 — A held note's body level falls 9 to 15 dB within 3 s and then climbs back for 10 s, with a constant input

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3681-3685`

**Problem.** updateExcitationComp() tracks the realised coupling with couplingEnv_: 50 ms attack, 2000 ms release (kEnginePeakReleaseMs). At note onset the modal bank or string is still charging, so engineInEnv_ (the lagged input, one-pole with the plant time constant) is far too small and windowPeak / engineInEnv_ reads much too high. couplingEnv_ grabs that transient in 50 ms and lets go of it only with the 2 s release. compTarget is divided by it, so excitationComp_ is cut to a quarter or less of its right value (Glass C4: 79 to 20, right value 91) and then rises again exactly at the release rate.

**Consequence.** Default patch, AGC on (its default), every modal material and Strings, all notes from C3 up: the note swells in, sinks by 9 to 15 dB in the first 3 s and needs 4 to 12 s to come back. It sounds like a slow pump that the player did not ask for, and it makes the level of short and long notes differ.

**Evidence.** Code: `const float couplingTauMs = (windowCoupling > couplingEnv_) ? kCouplingAttackMs : kEnginePeakReleaseMs;`. Measured at 44.1 kHz, HarmonicCloud with the voice's own settings into ContinuousBody, cloud mix 0, input rms constant within 0.3 dB from 0.5 s on; body rms in dB / getExcitationComp() for seconds 0-1, 1-2, 2-3, 5-6, 9-10, 15-16: C4 Glass -17.0/79, -23.0/20, -29.7/22, -23.9/47, -19.2/77, -17.4/91. C4 Metal Plate -17.0/382, -23.0/94, -31.6/84, -27.9/153, -21.7/299, -18.6/410. C5 Glass -21.1/79, -26.6/22, -32.3/24, -25.5/58, -19.4/110, -17.0/140. C4 Strings -16.7/21, -20.5/6, -26.3/7, -21.7/11, -20.1/12, -20.2/13. ContinuousBody_ColdStartReachesTargetQuickly does not see it: it tests one pitch (220 Hz), one static spectrum and no attack.

**Suggested fix.** continuous_body.h, updateExcitationComp(): let couplingEnv_ release as fast as it attacks until the engine has charged once. Add a member `bool estCharging_ = true;`. Before couplingTauMs is computed: `if (rmsGain_ >= kMaxRmsGain) estCharging_ = true; else if (estInputLag_ >= 0.9f * std::max(windowRms, kRmsFloor)) estCharging_ = false;` and use `((windowCoupling > couplingEnv_) || estCharging_) ? kCouplingAttackMs : kEnginePeakReleaseMs`. Set estCharging_ = true in clearExcitationComp(). It must be a latch: the same condition without the latch lets a log sweep into Strings reach a peak of 0.912 against the 0.73 bound of ContinuousBody_SustainedDriveBounded. Tried in a scratch copy of the header: C4 Glass becomes -17.0, -18.0, -18.0, -17.7, -17.3, -17.3 dB for the same seconds, C4 Metal Plate -17.0, -18.0, -18.6, -18.5, -18.0, -17.8, C4 Strings -16.7, -18.1, -19.9, -19.9, -20.0, -20.2, and 26 cases of continuous_body_test.cpp pass (all but the perf, long and no-allocation cases, which were not run). Vorago uses the same class: run its body tests and compare its reference sound.

**Failing test.** TEST_CASE("ContinuousBody_HeldNoteLevelDoesNotSag", "[systems][continuous_body]") in dsp/tests/unit/systems/continuous_body_test.cpp: for the 5 Seraphis materials and the notes C3, C4, C5, feed a HarmonicCloud (richness 0.6, inharmonicity 0.03, mutation 0.25, gravity 0.2, SineStack target, 0.5 s linear attack) into a fresh body with cloud mix 0 for 16 s. Assert that the rms of each second from 2 to 8 s is no more than 6 dB below the rms of seconds 12 to 16. Today C4 Glass reads about 12 dB and C4 Metal Plate about 13 dB below.

**Verification.** Round 1, confirmed: continuous_body.h:3669-3685 divides the window peak by the plant-lagged engineInEnv_, catches the onset over-read with the 50 ms attack and releases it with 2000 ms; compTarget (:3787) divides by that held value, and the onset law at :3827-3829 stops correcting as soon as charge nears 1 while couplingEnv_ still holds the transient. Reproduced independently at 44.1 kHz (HarmonicCloud into ContinuousBody, 0.5 s linear attack, cloud mix 0): C4 Glass -15.8, -22.0, -29.5 dB in seconds 1-3 and back to -17.3 at 16 s (comp 79 -> 18 -> 79), C4 Metal Plate -31.2 against -18.2, C4 Strings -27.3 against -20.0; Chamber hardly sags (about 3 dB or less). In the real SeraphisVoice at its shipped defaults (attack envelope, entropy, cloud mix 0.25) the correction also falls 79 -> 27 and needs about 10 s to return; against the same render with the suggested latch the body is 8.9 dB too low in second 4 for C4 Glass, 9.6 dB for Metal Plate and 3.9 dB for Strings, and a second note in the same voice sags by 11 dB in second 3, so it is not only a cold start. Part of the level movement in the default patch is the envelope decay (3 dB) and entropy, so the audible sag there is nearer 4 to 10 dB than 9 to 15 dB. The comments at :3801-3820 and :508-509 (T9.56) know the undershoot and mean to remove it, they do not accept it as a Seraphis level law; stored probe audit_accuracy-B1_body.csv also marks the onset swell bad at note 60 for Glass (12.6 dB), Strings (13.1), Ice (11.5) and Metal Plate (6.8).

#### SER-012 — The level of a note depends on which note the same voice played before: up to 17 dB, peaks above 2

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:529-548`

**Problem.** ContinuousBody's excitation estimate (excitationComp_, couplingEnv_ and the followers) is learned for one pitch and spectrum; the value it settles on runs from about 7 to 840 between notes and materials. SeraphisVoice::noteOn() only calls body_.setNoteFrequencyHz(). The body is reset only in a steal, so a voice that finished its note normally and is used again starts the next note with the gain learned for the old note. The same path is taken when the material changes while the voice is idle: startFadeTo() passes reseedExcitation = false, so the first note in the new material gets the old material's gain.

**Consequence.** Common playing: a low note on a voice that last played a high note is 4 to 11 dB too loud and can overshoot full scale; a high note after a low one is 9 to 17 dB too quiet for its first 3 s. Which one happens depends on the voice allocator, so equal notes come out at random levels. Choosing a material and then playing gives a wrong first note on every voice: Strings 10 dB too loud, Metal Plate 15 dB too quiet.

**Evidence.** Code: noteOn() has `body_.setNoteFrequencyHz(frequencyHz);` and no estimator call; continuous_body.h:2753 `configureSlotEngine(incoming, incomingIndex, false);`. SeraphisEngine, polyphony 1, velocity 100, note A 10 s, off, 25 s later note B; B's rms 0-0.5 / 0.5-1 / 1-2 / 2-3 s against B as the first note: Glass C6 after C2 -35.9 -36.2 -36.7 -36.9 against -27.0 -26.5 -25.8 -28.0; Chamber C6 after C2 -40.9 -41.1 -42.4 -33.5 against -26.5 -25.7 -25.0 -26.0; Metal Plate C2 after C6 -9.3 -6.3 -10.1 against -13.1 -10.1 -12.3. Body alone, Chamber C3 after C7: -1.6 +1.6 -1.1 dB, peak 2.93, against -12.1 -9.0 -11.2, peak 0.88 on a fresh body. Material chosen on an idle engine, then C4: Strings -19.7 -15.9 -15.3 dB against -30.2 -26.4 -25.4 with the bodies reset after the choice; Metal Plate -47.0 -44.6 -44.2 -42.6 against -31.8 -31.1 -30.7 -34.1.

**Suggested fix.** Add a public `void restartExcitationEstimate() noexcept { clearExcitationComp(); snapDrive(); }` to ContinuousBody (clearExcitationComp() already seeds from material_, the chosen material). In SeraphisVoice::noteOn(), before mse_.gate(true), call it when the voice is not sounding: evaluate isFinished() (or carryIsLifeOnly_) first and call only then, so that a live retrigger keeps its estimate and a ringing tail is not touched. Not tried in code; the seed is one constant per material, so the fix of the held-note sag (continuous_body.h:3681) is needed as well for the level to be right after the onset.

**Failing test.** TEST_CASE("SeraphisEngine_NoteLevelIndependentOfPreviousNote") in dsp/tests/unit/systems/seraphis_engine_test.cpp: polyphony 1, atmosphere density at minimum, for Glass, Metal Plate and Chamber. Render note B (36 and 84) as the first note, and again after note A (84 and 36) was held 10 s, released and given 25 s of silence. Assert that the rms of 0.5-1 s and 1-2 s of B differ by less than 3 dB. Today Chamber 84 differs by 15 dB. Second section: applyVoiceParams with Strings or Metal Plate on an idle engine and then a note, against the same after reset(): less than 3 dB apart (today 10 to 15 dB).

**Also reported as.** voices-engine: The same note is 3 to 9 dB louder on a stolen or fresh slot than on an idle slot that was used before. A note on an idle slot takes the plain voices_[i].noteOn and inherits the state the last note left in the voice, above all the body's input AGC follower and excitation-compensation estimate (continuous_body.h rmsFollower_, excitationCompLog2_), which are only cleared by reset(). A note that steals gets a fully reset voice. The two paths therefore start from different gains, and the note's level depends on the slot's history. Fix proposed there: Give both paths one start state. In SeraphisEngine::dispatch, NoteOn row: when the slot is idle and voices_[i].isFinished(), run the same run-state reset as a steal (resetForSteal(), then re-apply the bypass flag and re-arm a latched freeze as teardownAndStart does) before noteOn. This needs the O(1) capture-ring reset first. The absolute level of the two cases then has to be judged by ear, because presets were balanced on the first, louder note.

**Verification.** Round 1, confirmed: seraphis_voice.h:529-548 only retunes the body, and seraphis_engine.h:1547-1549 calls this plain noteOn for an idle slot; clearExcitationComp() (continuous_body.h:3454) is reached only from prepare()/reset(), so a finished voice carries the last note's estimate into the next one, and the onset gates in updateExcitationComp hold it there. My own engine probe (48 kHz, polyphony 1, atmosphere density 0, velocity 100, voice isFinished() before note B) reproduces it in the default Glass too: note 36 at 1-2 s is -18.9 dB after 36 but -6.5 dB after 84 (peak 0.40 against 1.54), and note 84 is -31.1 dB after 36 against -17.8 dB after 84; Chamber 84 spreads 16.8 dB, Metal Plate 36 after 84 peaks at 2.49 before the output stage, and the levels only meet again after 3 to 10 s. The material half is real as well: startFadeTo passes reseedExcitation=false (continuous_body.h:2753), and Glass to Strings on an idle engine then note 60 gives -7.3 dB at 1-2 s against -18.2 dB as a first note, Metal Plate -34.2 against -21.4. The comment at continuous_body.h:3474-3488 justifies not re-seeding only for a body that is already sounding, so it does not cover an idle voice. Two-octave steps still give about 5 to 13 dB, so this is audible in common playing; the limiter catches the peaks in the plugin, and the proposed re-seed makes the level repeatable but not correct, as the finding itself says.

#### SER-013 — Changing the material under a held note leaves the new material up to 27 dB too quiet or 9 dB too loud for seconds

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:2753`

**Problem.** startFadeTo() and retargetIncomingSlot() (line 2784) configure the incoming engine with reseedExcitation = false, so it is driven with the gain learned on the OLD engine. The settled gain differs widely between materials at the same note. Worse, couplingEnv_, engineInEnv_ and estInputLag_ also still describe the old engine: couplingEnv_ is in units of the old engine's peak per drive and releases with 2 s, so the estimator first moves the gain in the wrong direction. The comment at 3479-3488 says that nothing is lost by holding because G-hat re-levels the incoming engine; the measurement shows that this is not so.

**Consequence.** Switching or automating Body Material on a pad: Glass, Metal Plate or Ice to Chamber makes the body almost vanish for about 4 s and needs 8 s or more to return; to Strings it drops by 13 to 18 dB. Chamber to Glass or Ice jumps up by 11 to 12 dB.

**Evidence.** Code: `configureSlotEngine(incoming, incomingIndex, false);  // FR-033a: see there`. Real cloud at C4, switch at 6 s, body rms before, then 0.5-1 s, 1-2 s, 3-4 s, 8-12 s after, and the same material held from the start: Glass to Chamber -27.7, then -51.9 -50.7 -42.8 -25.2 (from the start -23.3). Metal Plate to Chamber -31.6, then -47.7 -46.1 -38.7 -24.3. Glass to Strings -27.7, then -34.7 -44.6 -39.9 -25.0 (-22.2). Chamber to Ice -23.6, then -11.3 -13.5 -18.4 -20.1 (-20.2). Chamber to Glass -23.6, then -12.1 -12.6 -17.5 -20.0 (-20.3).

**Suggested fix.** In startFadeTo() and retargetIncomingSlot(): pass reseedExcitation = true (reseedExcitationCompFor() scales by the ratio of the seeds, at crossfade gain 0) AND drop the measurements of the old engine: couplingEnv_ = 0, engineInEnv_ = 0, estInputLag_ = 0, restartEstimatorWindow(), and the charging latch of the held-note fix set to true. Tried in a scratch copy together with the fast coupling release while the engine charges: Glass to Chamber gives -23.2 -23.1 -23.3 -23.3 dB, Glass to Strings -27.2 -25.4 -23.7 -22.8, Chamber to Ice -27.9 -25.2 -22.4 -20.3. Re-seeding alone is not enough (Glass to Chamber still -47 dB at 1-2 s). Open point: with the full change ContinuousBody_CrossfadeClickless and ContinuousBody_RetargetClickless go red on their step bar (Glass to Chamber max|dx| 0.250 against 0.197; Glass to Strings to Chamber 0.204 against 0.180), because the incoming Chamber briefly overshoots. Keep the bars: start the incoming slot's gain lower (for example the re-scaled gain minus 6 dB) or limit it during the 500 ms fade, and re-measure. Vorago uses the same path.

**Failing test.** TEST_CASE("ContinuousBody_MaterialSwitchKeepsLevel", "[systems][continuous_body]") in dsp/tests/unit/systems/continuous_body_test.cpp: HarmonicCloud input at C4, cloud mix 0.25, for all 20 pairs of Seraphis materials: 6 s in the first, setMaterial, 12 s more. Assert that the rms of 1-2 s and of 3-4 s after the switch lies within 10 dB of the rms of 8-12 s after it. Today Glass to Chamber is 25 dB below at 1-2 s.

**Verification.** Round 1, confirmed: continuous_body.h:2753 and :2784 configure the incoming engine with reseedExcitation = false, so engineDriveFor() (:3870) multiplies its new 1/G-hat by the excitationComp_ learned on the old engine, and nothing in startFadeTo() clears couplingEnv_, engineInEnv_ or estInputLag_ (only clearExcitationComp() at :3455 does). Material ID 800 reaches sounding voices without a gate (processor.cpp:3426, :3543, seraphis_engine.h:755). Holding the estimate is a documented decision (:3479-3488, phase 4 spec about line 1040), but it was taken to pass the click bar, and its premise that 'nothing is lost by holding' is false. I rendered a shipped-default SeraphisVoice at 48 kHz, atmosphere level 0, C4, switch at 6 s: Glass to Chamber goes from -24.9 dB to -37.7 / -43.7 / -45.7 / -41.7 / -35.7 dB at 0.5-1 / 1-2 / 2-3 / 3-4 / 4-6 s and ends at -22.2 dB, Plate to Chamber reaches -43.1 and Glass to Strings -41.8, while Chamber to Glass and Chamber to Ice jump to -8.6 and -7.4 dB against a settled -17.8; C3 behaves the same, and the default atmosphere level 0.5 changes the 2-4 s values by about 1 dB or less. The committed B3 probe, at note 48 through the whole processor, agrees in direction (Glass to Chamber dips 15.2 dB below the softer end, Chamber to Glass overshoots by 15.6 dB). Limits: pairs whose learned gains are close (Glass and Ice, Chamber to Strings) stay within about 4 dB, and I did not test the suggested fix or the Vorago claim.

#### SER-015 — Inharmonicity raises the fundamental, so the default patch plays 25.6 cents sharp

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1367`

**Problem.** recalculateFrequencies multiplies every partial, including n = 1, by sqrt(1 + B*n^2). In the piano law f0 is the frequency of the ideal string without stiffness, not the sounding first partial; the code passes the played note as f0 without dividing the factor of partial 1 out. Spectral Gravity is explicitly built so that the fundamental never moves; Inharmonicity does move it, on every key by the same number of cents.

**Consequence.** Seraphis is out of tune with every other instrument: +25.6 cents at the plugin default B = 0.030, +66.6 cents at B = 0.08 (a factory preset uses 0.80 of the range), +82.5 cents at the maximum. Moving the knob or the Dream macro (which takes B to 0) glides the whole note. The body is tuned to the unshifted note frequency, so cloud and resonator disagree.

**Evidence.** harmonic_cloud.h:1367 `const float stretch = std::sqrt(1.0f + inharmonicity_ * n * n);` and `const float f = fundamentalHz_ * ratioG * stretch;`; default plugins/seraphis/src/parameters/cloud_params.h:67 `kCloudInharmonicityDefault = 0.030`; seraphis_voice.h noteOn gives the same frequencyHz to body_.setNoteFrequencyHz and cloud_.setFundamentalHz. Measured with getPartialFrequencyHz(0) after setFundamentalHz(440): B 0.03 -> 446.55 Hz (+25.6 cents), B 0.08 -> 457.26 Hz (+66.6), B 0.10 -> 461.48 Hz (+82.5).

**Suggested fix.** harmonic_cloud.h, HarmonicCloud::recalculateFrequencies: normalise the stretch to partial 1: `stretch = (inharmonicity_ == 0.0f || i == 0) ? 1.0f : std::sqrt((1.0f + inharmonicity_ * n * n) / (1.0f + inharmonicity_));` (keep the branch, so B = 0 and partial 1 are exact under fast-math). The ratios between partials do not change. FR-051 of specs/seraphis-phase2-harmonic-cloud/spec.md states the unnormalised law, so the change needs the user's ruling; then adapt the expected frequencies in HarmonicCloud_InharmonicityFollowsPianoLaw, HarmonicCloud_GravityMapsMonotonically and the stored fingerprints that use B > 0. All patches with B > 0 drop to the played pitch.

**Failing test.** TEST_CASE "HarmonicCloud_InharmonicityKeepsTheFundamentalInTune" in dsp/tests/unit/systems/harmonic_cloud_test.cpp: prepare(48000), setSpectralGravity(0), setDriftDepthCents(0), setMutation(0), setFundamentalHz(440); for B in {0.03, 0.08, 0.1}: setInharmonicity(B), noteOn, render 64 samples, assert |1200*log2(getPartialFrequencyHz(0)/440)| < 0.1 cent and that getPartialFrequencyHz(9)/getPartialFrequencyHz(0) equals 10*sqrt((1+100B)/(1+B)) within 0.1 cent. Today the first assertion reads 25.6, 66.6 and 82.5 cents.

**Verification.** Round 1, confirmed: harmonic_cloud.h:1367-1368 multiplies every partial, n = 1 included, by sqrt(1 + B*n^2), and seraphis_voice.h:542-543 passes the unshifted note frequency to both the body and the cloud; I found no compensation in the voice, engine or processor. The stored full-plugin probe (audit_accuracy-A2_controls.csv) measures the rendered fundamental at +21.4 cents for B = 0.025, +42.2 for 0.05 and +82.5 for 0.1 on notes 36, 48 and 72, and partial_edit_test.cpp:185-188 itself notes +25.6 cents on n = 1 at the registered default 0.03 (cloud_params.h:67, seraphis_voice.h:304). FR-051 (phase 2 spec.md:481-484) does prescribe the literal law, so the code follows its spec and a fix needs a ruling, but the spec never states or accepts a shift of the played pitch, and the phase 7 reason for 0.030 (spec.md:655) is only that Dream needs room to descend. The header's claim that the fundamental never moves (harmonic_cloud.h:1307-1308) holds for gravity only. The offset is the same on every key, so Seraphis is in tune with itself but about a quarter of a semitone sharp against other instruments at the default, and it glides with the Inharmonicity knob and the Dream macro (seraphis_macro_matrix.h:220-225).

#### SER-017 — Voice steal wipes the per-partial mask and pan edits and nothing re-applies them

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1483-1504`

**Problem.** teardownAndStart() calls silence() and resetForSteal(); resetRunState() calls HarmonicCloud::reset(), which clears positionOverridden_ and masked_. The engine restores only the body bypass, and the processor re-pushes overrides only on a new edit, state load, prepare, seed, polyphony or composed-spread change.

**Consequence.** Once all voices are busy (default 8, long releases), each stolen or orphan-recycled voice plays the partials the user muted and drops the user pans, while the editor still shows them masked and overridden.

**Evidence.** seraphis_voice.h:982-983 resetRunState() { cloud_.reset(); ... }; harmonic_cloud.h reset(): positionOverridden_.fill(false); masked_.fill(false); seraphis_engine.h teardownAndStart re-applies only setBodyResonatorBypass.

**Suggested fix.** seraphis_engine.h: keep an engine-side override table (mask bits, pan bits, pan values) written by setPartialPositionAllVoices / clearPartialPositionAllVoices / setPartialMaskAllVoices / clearPartialMaskAllVoices, and re-apply it to voices_[i] in teardownAndStart() after resetForSteal(), next to the body-bypass restore, and after the per-voice reset() on the poison path. Keep: overrides reach all kMaxVoices, unmask stays possible, audio-thread only, no allocation.

**Failing test.** TEST_CASE "SeraphisEngine_PartialOverridesSurviveSteal" in dsp/tests/unit/systems/ (seraphis engine tests): polyphony 1, setPartialMaskAllVoices(0,false) and setPartialPositionAllVoices(1,-1.0f), noteOn, render, noteOn a second note (steal), render 1 s; assert voice 0 cloud getPartialCurrentAmplitude(0) is below 1e-4 and getPartialPosition(1) == -1.0f.

**Verification.** Round 1, confirmed: With no idle voice, the engine sets stealTeardown_ (seraphis_engine.h:1469) and the NoteOn row runs teardownAndStart (:1522-1544, :1483-1504), whose silence() and resetForSteal() both call HarmonicCloud::reset(), which clears positionOverridden_ and masked_ (harmonic_cloud.h:349-350); only the body bypass is restored, and the non-finite recovery (:1224-1226) has the same gap. Nothing repairs it: every repushPartialOverrides() call in processor.cpp is keyed on an edit or state load, prepare, seed, polyphony or composed-spread change (:991, :1083, :1401, :2180, :2211, :2505), and cloud reset() leaves the spread value unchanged. Reproduced on the real engine (48 kHz, polyphony 1, all even harmonics masked, partial 0 panned to -1): the first note has 6 partials above 1e-4, even/odd energy below -190 dB and pan -1.000; the stolen note has 12 partials, even/odd energy -3.5 dB and pan -0.237. Factory presets ship such data (Bell Garden masks all even harmonics, tools/seraphis_preset_defs.h:269-273; Sea Glass authors pans, :296-298), so at the default polyphony of 8 with long tails the preset changes timbre voice by voice. SC-014 of specs/seraphis-phase11-ui/spec.md:1801 wants the overrides to survive clearing events and its list does not accept a steal as a loss; one correction to the finding: the editor keeps the masked and overridden flags (from the processor table), but the drawn pan position of the focused voice does move (processor.cpp:4395).

#### SER-018 — Edit mode is blank in silence because the authored-slot drawing never runs once frames arrive

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/src/ui/cloud_view.cpp:234-254`

**Problem.** The silent Edit-mode fallback is gated on f.partialCount == 0, but every published frame has partialCount = HarmonicCloud::getActivePartialCount(), which is clamped to at least 1. With no note played, voice 0 has all current amplitudes 0 (radius kMinRadius = 0) and a default 220 Hz harmonic series, not the selected slot.

**Consequence.** With the editor open and no note played, Edit mode shows no partials and the slot buttons change nothing visible; invisible hit targets sit at 220 Hz harmonics while a drag writes ratio = hz / 261.63 into the slot.

**Evidence.** cloud_view.cpp: if (mode_ == Mode::Edit && f.partialCount == 0 && controller_ != nullptr); harmonic_cloud.h:1499 activeCount_ = std::clamp(..., 1, kMaxPartials); processor.cpp publishCloudFrame: pendingFrame_.partialCount = n; kMinRadius = 0.0.

**Suggested fix.** CloudView::buildPoints (cloud_view.cpp): take the authored-slot branch when mode_ == Edit, f.activeVoices == 0 and no amplitude[i] below partialCount exceeds a small threshold (audible release tails stay drawn from the frame). In that branch keep partials set in f.maskBits as hollow rings at kMaskedRingRadius and use xFromPosition(f.position[i]) for partials set in f.overriddenBits, centre otherwise; use the same condition in selectedSlotContributes() (return true). Keep: click-to-unmask, drag index equal to partial index, live frames while a voice sounds, dragged point under the pointer.

**Failing test.** TEST_CASE "Seraphis_CloudView_EditDrawsSlotForRealSilentFrame" in plugins/seraphis/tests/unit/ (cloud view tests): run a prepared Processor with the editor gate open and no notes, feed the published CloudFrame (partialCount > 0) to the controller, set Edit mode, renderForTest(); assert point 0 has radius > 0 and y == yFromHzForTest(slotMirror(0).ratios[0] * 261.63f).

**Verification.** Round 1, confirmed: cloud_view.cpp:230 draws the authored slot only when partialCount == 0, but processor.cpp:4368-4371 publishes getActivePartialCount() on every process() call while the editor gate is open, with no voice check, and harmonic_cloud.h:1499 clamps that count to at least 1; the controller copies each frame over its cache (controller.cpp:774-776), so the branch dies with the first delivered frame. With no note, voice 0 is never rendered (seraphis_engine.h:574-577) and its currentAmplitude_ stays 0 from reset() (harmonic_cloud.h:332), so the radius is kMinRadius = 0 (cloud_view.h:64) and emit() skips every point; the fundamental stays at 220 Hz (harmonic_cloud.h:188, 324). The gate comment at cloud_view.cpp:227-229 is deliberate only for audible release tails; the phase 11 spec (Q6 at line 135 and the edge case at line 2365) requires the selected slot's ratios to be drawn at activeVoices == 0, and the test at custom_view_test.cpp:449 passes only because it never delivers a frame. hitTestForTest (cloud_view.cpp:419) still hits the invisible points, so a click masks an unseen partial and a vertical drag writes hz / 261.63 into the slot. The only ways around it are to hold a note or a host that does not call process() while idle; no audio is damaged, but the editing view is blank in its normal idle state.

#### SER-019 — Growth envelope works only once per voice slot: every later note starts at full level

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:545-548`

**Problem.** GrowthEnvelope::trigger() does nothing unless the phase is Idle, and after a completed rise it holds phase Complete with value 1. Only GrowthEnvelope::reset() returns it to Idle, and the voice calls that only in silence() and resetRunState() (steal, engine reset, non-finite recovery). When a voice retires normally, SeraphisEngine::runPostRenderControlStep only calls allocator_.voiceFinished(v), and the next note is dispatched as a plain voices_[i].noteOn(). So on a slot that has already played one full growth, growth stays at 1 while Growth mode has set all pre-sustain stage times to 0 ms. A rise that was cut short by a release resumes at its old position in the next note.

**Consequence.** In Growth mode the first note of each of the 8 slots swells. As soon as slots are reused after their tails, notes start at full envelope level at once instead of over 1 to 60 s. The factory presets First Light, Approach Vector and Rising Dread use Growth, so they lose their character after the first pass over the voices, and a chord can mix swelling and instant notes.

**Evidence.** seraphis_voice.h: 'mse_.gate(true); if (envMode_ == EnvelopeMode::Growth) { growth_.trigger();  // no-op while Rising }'. growth_envelope.h trigger(): 'if (phase_ == Phase::Idle) { phase_ = Phase::Rising; elapsed_ = 0.0; }'. Measured with SeraphisEngine at 48 kHz, polyphony 1, growth 4 s, velocity 100, second note struck after the allocator reported the slot Idle: first note env = 0.0000 at 5 ms, 0.0090 at 0.5 s, 0.2744 at 2 s, 0.5511 at 4 s; second note env = 0.5511 at 5 ms. With growth 8 s, output RMS over the first 100 ms: 0.00011 for the first note against 0.17486 for a later note on the retired slot (+64 dB).

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_voice.h, SeraphisVoice::noteOn: before mse_.gate(true), in Growth mode, if !mse_.isActive() call growth_.reset(), then gate and trigger as today. With the envelope idle the excitation gain is already 0, so the reset makes no step. Do not touch GrowthEnvelope::trigger() itself: Vorago uses the same class. The case of a note-on while the envelope is still releasing is a separate finding (repeat of a key during its release).

**Failing test.** TEST_CASE "SeraphisEngine_GrowthRisesOnEveryNoteOfAReusedVoice" in dsp/tests/unit/systems/seraphis_engine_test.cpp: engine with polyphony 1, Growth mode, growth 1 s, release 50 ms, atmosphere level 0, body cloud mix 0; play a note for 1.5 s, release it, render until getVoiceState(0) is Idle, play it again. Assert that getEnvelopeOutput() per control chunk of the second note equals that of the first within 1e-4 (today 0.55 against 0.00 in the first chunk). Add the same check for a first note released after 0.3 s.

**Also reported as.** voices-engine: Growth envelope only works for the first note of each voice slot; every later note starts at full level at once. SeraphisVoice::noteOn only calls growth_.trigger(), and GrowthEnvelope::trigger() does something only in Phase::Idle. Nothing returns growth_ to Idle when a note ends: noteOff leaves it alone, the engine's retirement (runPostRenderControlStep step 5) only calls allocator_.voiceFinished, and a note on an idle slot takes the plain voices_[i].noteOn path in dispatch(). growth_.reset() runs only on a steal, reset() or silence(). So the slot's second note finds the phase Complete (value held at 1) or Rising (value held where the last note left it), while the pre-sustain stages are 0 ms in Growth mode. Fix proposed there: dsp/include/krate/dsp/systems/seraphis_voice.h, SeraphisVoice::noteOn: before mse_.gate(true), add `if (envMode_ == EnvelopeMode::Growth && !mse_.isActive()) { growth_.reset(); }` and leave the trigger() call as it is. While mse_ is idle the excitation gain is exactly 0, so the reset cannot click. A retrigger of a note that is held or still releasing (mse_ active) keeps the documented continuation ('never snaps back'). GrowthEnvelope itself stays unchanged (Vorago uses it too).

**Verification.** Round 1, confirmed: SeraphisVoice::noteOn only calls growth_.trigger() (seraphis_voice.h:545-548), which acts only in Phase::Idle (growth_envelope.h:175-180); growth_.reset() is reached only from silence() and resetRunState() (seraphis_voice.h:444, :988), while normal retirement calls just allocator_.voiceFinished(v) (seraphis_engine.h:1285) and a note on a retired slot takes the plain noteOn path (seraphis_engine.h:1548). Reproduced with the real engine (48 kHz, polyphony 1, growth 4 s, velocity 100, second note after the slot was Idle): note 1 env 0.0001 at 10 ms, 0.2744 at 2 s, 0.5511 at 4 s; notes 2 and 3 env 0.5511 from 10 ms, with RMS over the first 100 ms 0.00025 against 0.137 (+55 dB). A note held for only 1 s gives the same result, because the rise runs on during the 7 s tail. Phase 7 spec FR-023/FR-024 and Phase 1 FR-062 accept continuation for a retrigger mid-rise or during the tail, but not for a new note on a silent, retired slot, where FR-021 says that GrowthEnvelope supplies the rise. Growth is opt-in, but three factory presets use it (tools/seraphis_preset_defs.h:429, :1118, :1194) and they lose their swell as soon as slots are reused; a stolen slot does swell, so behaviour is also inconsistent between notes.

#### SER-020 — Repeating a key during its release skips the attack: the envelope jumps to sustain in 5 ms

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:376`

**Problem.** The voice uses RetriggerMode::Legato for every note-on. In that mode MultiStageEnvelope::gate(true) on a Releasing envelope does not restart a stage: it goes straight to Sustaining, whose level smoother has a 5 ms settling time. The allocator sends a repeat of a note whose voice is still releasing to that same voice. The comment justifies Legato only by the wish not to restart the attack on a re-articulation; but Hard mode starts stage 0 from the current level, so for a releasing voice it gives a click-free rise over the set attack time. In Growth mode the same path ignores the growth duration, because the growth value is still held at 1.

**Consequence.** With the default 8 s release, repeating a pad key or chord a few seconds after letting it go gives an abrupt onset instead of the 2 s attack (or a 10 s attack, or a 60 s growth). The Attack and Growth Duration settings are ignored for these notes.

**Evidence.** seraphis_voice.h 'mse_.setRetriggerMode(RetriggerMode::Legato);' and multi_stage_envelope.h gate(): 'else if (state_ == MultiStageEnvState::Releasing) { ... state_ = MultiStageEnvState::Sustaining; currentStage_ = sustainPoint_; }' with 'kSustainSmoothTimeMs = 5.0f'. Measured at 48 kHz, defaults, key repeated 5 s into the release: env 0.00166 before the repeat, 0.40633 after 1.3 ms, 0.54853 after 5.3 ms, in Standard and in Growth mode (4 s) alike. Output RMS of the first 100 ms, repeat 6 s into the release: Standard 0.11305 against 0.01892 for a fresh note (+15 dB); Growth 8 s: 0.11711 against 0.00011 (+60 dB).

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_voice.h, SeraphisVoice::noteOn. (1) Standard mode: directly before mse_.gate(true) call mse_.setRetriggerMode(mse_.isReleasing() ? RetriggerMode::Hard : RetriggerMode::Legato), so a releasing voice runs stage 0 from its current level while a held note is still not restarted. (2) Growth mode and mse_.isReleasing(): keep the composite continuous and let it rise again. Compute c = growth_.getCurrentValue() * mse_.getOutput() / stageLevel_[sustain] * oldVelocity / newVelocity, clamped to [0, 1]; add GrowthEnvelope::continueFrom(float v) (phase Rising, elapsed_ = duration_ * tau with tau = 0.5 - ln(1 / (l0_ + v / invSpan_) - 1) / kSteepness clamped to [0, 1], smoother snapped to v) and MultiStageEnvelope::jumpToSustain() (state Sustaining, currentStage_ = sustainPoint_, output_ = that stage's level), and call both instead of gate and trigger. Both new methods are used by Seraphis only.

**Failing test.** TEST_CASE "SeraphisVoice_RepeatDuringReleaseRunsTheAttackAgain" in dsp/tests/unit/systems/seraphis_voice_test.cpp: for Standard (attack 2 s) and Growth (4 s), hold a note 8 s, noteOff, render 5 s, noteOn again at the same velocity. Assert that getEnvelopeOutput() 20 ms after the repeat is below 0.05 (today 0.55), that no chunk-to-chunk change in the first second exceeds 0.02, and that the sustain level is reached later. Keep the existing section 'a legato retrigger on a Releasing envelope does not drop the composite' green.

**Verification.** Round 1, confirmed: seraphis_voice.h:376 sets Legato; a same-note repeat reaches the releasing voice as a plain noteOn (voice_allocator.h:843-868, seraphis_engine.h:1567), and multi_stage_envelope.h:111-119 then goes to Sustaining, whose smoother (:356-361) reaches the sustain level in about 5 ms. In Growth mode trigger() is a no-op unless Idle (growth_envelope.h:175-180) and noteOff leaves growth_ alone (seraphis_voice.h:551-556), so the rise is skipped as well (traced, not measured). Legato is a documented decision (specs/seraphis-phase7-voice-engine/spec.md:122-127, :742-748, Edge Case 14 at :2018), but its reason, that the envelope continues 'at the current level', does not hold: re-measured on SeraphisEngine at 48 kHz with the engine defaults (note 57, velocity 100), the envelope goes from 0.055 to 0.549 in 5 ms for a repeat 2 s after note-off, and from 0.00166 to 0.549 after 5 s. The first 100 ms are then at -25.5 and -26.5 dB RMS, against -43.8 dB for a fresh note and -32.3 dB for the held note, so the repeat is about 17 dB louder than a fresh onset and 6 to 7 dB louder than the sustain it is meant to continue. This happens with default settings whenever a pad key is repeated seconds into its release; the fix reverses part of ruling Q8 (no new attack on a repeat), so the user has to confirm it.

#### SER-021 — Reverb Density between two stages turns the input diffuser into a comb filter: the default 0.70 loses 6.5 dB and has 14 dB notches

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-aether | **At:** `dsp/include/krate/dsp/processors/diffusion_network.h:616-653`

**Problem.** Density maps to 0..8 Schroeder allpass stages and the last, partly enabled stage is a linear blend of dry and allpass output. A Schroeder allpass is flat only alone or in series; dry + allpass is not allpass. The allpass starts with -0.618 times the input, which cancels most of the dry part, and the rest is a comb whose notches repeat at 1/D of that stage. AetherReverb snaps the blend on every control chunk, so the blend is a permanent setting here and not a short crossfade.

**Consequence.** At the shipped default (Density 0.70 = 5.6 stages) everything that enters the reverb is filtered by a 0 to -14 dB comb and is 6.5 dB quieter than at 0.625 or 0.75. Turning Density from 0 to 1 pumps the wet level down by 7.3 dB and back eight times; only the multiples of 1/8 are flat. Partials that fall in a notch nearly vanish from the tail.

**Evidence.** Code: `enable = numActiveStages - stageThreshold;  // Crossfade` and in AllpassStage::processBlend `buf[i] = sample + enable * (output - sample);`; aether_reverb.h updateDiffuser(): `diffuser_.setDensity(...); diffuser_.snapSmoothers();`. Measured at 48 kHz, DiffusionNetwork magnitude 100 Hz to 5 kHz: density 0.625 / 0.75 / 1.0 -> 0.0 dB flat; density 0.70 and 0.80 -> min -14.0, mean -9.1, standard deviation 4.5 dB. Full AetherReverb, white noise in, mix 1, all motion off, left wet RMS: density 0.625 -26.5, 0.6563 -30.6, 0.6875 -33.7, 0.70 -33.0, 0.75 -26.5, 0.8125 -33.7, 1.0 -26.5 dBFS.

**Suggested fix.** diffusion_network.h: keep the partly enabled stage an allpass by scaling its DELAY instead of blending (an allpass whose delay goes to 0 becomes the identity). Add `void setAllpassPartialStage(bool)` (member allpassPartialStage_, default false, so Iterum, ContinuousBody and the other users keep their sound). When true: in processStatic() use makeTap(delaySamplesL * enable) and makeTap(delaySamplesR * enable) and call processBlend(..., 1.0f); in the per-sample loop of process() pass delaySamplesL * stageEnable and delaySamplesR * stageEnable and take outL / outR without the blend. Keep the `enable < 0.001f` skip. aether_reverb.h: add PrepareConfig::allpassDensity = false and call diffuser_.setAllpassPartialStage(config.allpassDensity) after diffuser_.prepare(). seraphis_engine_config.h, makeSeraphisReverbConfig(): cfg.allpassDensity = true. Tried on a patched copy: wet RMS -26.4 to -26.5 dBFS at every density and the diffuser is flat to 0.0 dB. While Density moves, the delay of that stage now glides; a fast 0.6 to 0.8 sweep (20 ms smoothing) in 64-sample steps gave -28 dB off-tone energy against -37 dB before, so in the new mode also interpolate that stage's delay per sample across the chunk. The wet level of every preset with a density that is not a multiple of 1/8 rises by up to 7 dB: refresh the reference fingerprints and re-check preset mix levels.

**Failing test.** TEST_CASE("AetherReverb_DensityDoesNotChangeWetLevel", "[effects][aether]") in dsp/tests/unit/effects/aether_reverb_test.cpp: prepare with allpassDensity = true, mix 1, mod depth, size breath and tide 0, decay 4, feed seeded white noise for 8 s, take the wet RMS of the last 4 s for density 0.625, 0.6563, 0.6875, 0.70, 0.75 and 1.0, and require max - min < 1.0 dB (today 7.2 dB). Second section: impulse response of a DiffusionNetwork with setAllpassPartialStage(true) at density 70 %, size 50 %: |H| between 100 Hz and 5 kHz stays within +/-0.5 dB (today -14 dB).

**Sources.** S. J. Schlecht, Allpass Feedback Delay Networks, IEEE Trans. Signal Processing, 2021 (arXiv 2007.07337v2), section VI-A (SISO - Series Schroeder Allpass), eq. 78: the series connection of Schroeder allpasses is allpass for every choice of the delays; a parallel dry path is not part of that structure. Full text opened, this section read.; L. Dahl and J.-M. Jot, A Reverberator Based on Absorbent All-Pass Filters, DAFX-00, 2000, section 2.1: a unitary network, the multi-channel equivalent of an allpass filter, returns the energy of its input; the blended stage does not. Full text opened, read in part.

**Verification.** Round 1, confirmed: diffusion_network.h:616-638 gives the partial stage enable = frac(8 * density) and AllpassStage::processBlend outputs x + enable * (A(x) - x); aether_reverb.h:3523-3531 pushes the density and snaps the smoothers on the control grid, and the diffuser output is the only signal that goes on to the FDN (step C, :4566), so the blend is permanent and has no make-up gain. The plugin default is 0.70 (aether_params.h:52) = 5.6 stages, and neither tools/seraphis_preset_defs.h nor the generator names kAetherDensityId, so the factory presets do not choose another value. My own probe at 48 kHz against the current headers gives for the diffuser at 0.70 an impulse-response energy of -6.51 dB and |H| from -14.0 to 0 dB, at 0.6875 -7.19 dB with notches below -80 dB, and 0.0 dB flat at 0.625, 0.75 and 1.0; this matches the closed form (1-e)^2 + e^2 - 2e(1-e)*0.618. The full AetherReverb (mix 1, decay 4 s, white noise, motion off) reads -27.8 dBFS at 0.625, -34.3 at 0.70, -34.9 at 0.6875 and -27.8 at 0.75, and a 110 Hz harmonic tone with the default motion loses about 9.5 dB at 0.70. The phase 6 spec (FR-040, FR-041, FR-044) plans the per-stage crossfade to avoid a step when Density moves, but nowhere accepts a level loss or a comb at rest. The effect is a quieter, coloured wet signal and a Density knob that pumps the level, not broken audio, so high and not critical.

#### SER-022 — Glass, Metal Plate and Ice turn every spectrum into almost a pure sine at the default Body Mix

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:751-790`

**Problem.** The modal materials put mode 1 exactly on the played note (key tracking 1) and the other 31 modes at inharmonic ratios, each only about 0.3 to 0.5 Hz wide at the default Resonance (sigma / pi, sigma = b1 * 3.02 = 0.9 to 1.8 per second). The excitation is a line spectrum near multiples of the note, so its upper partials fall between the modes and get only their skirts, while the fundamental gets the full resonance gain; the level compensation (x99 for Glass) then lifts that one partial to the target level. Published resonators for a sustained source do not behave like this: a piano soundboard has modes that overlap by 30 to 100 % above 150 Hz (loss factor 1 to 3 %), so each string partial is passed on. Here the overlap for Metal Plate at C4 is 0.3 Hz / 453 Hz = 0.06 %. The voice and the parameter both default to Body Mix 1.0, so no dry sound covers it.

**Consequence.** On the default patch (Glass, Mix 100 %) the sustained sound is a sine at the note plus a residue 35 dB or more down; the choice of spectrum is nearly inaudible. Damping does nothing at all to a held note on these three materials, and Resonance changes the octave bands of Glass by about 1 dB or less between 0.7 and 0.2. Factory presets run Body Mix 0.15 to 0.85, so there the wet share has the same fault but the dry share hides part of it. Atmosphere and reverb are fed by the same signal.

**Evidence.** Measured on a real SeraphisVoice (48 kHz, note 261.63 Hz, atmosphere level 0, 8 to 12 s, energy per octave band relative to the total; bands <1.4 f0 / 1.4-2.8 / 2.8-5.7 / 5.7-11.3 / 11.3-22.6). SineStack dry (Mix 0): -2.2 / -7.5 / -9.0 / -14.5 / -13.4 dB. Glass: 0.0 / -45.3 / -40.9 / -46.1 / -58.0. Ice: 0.0 / -43.3 / -36.1 / -49.9 / -60.4. Metal Plate: 0.0 / -61.9 / -44.2 / -23.2 / -42.6. Same picture at 65.4 and 1046.5 Hz, and for the Bell and Glass spectra through Glass (all upper bands below -35 dB). Damping 0 against 1: Glass, Plate and Ice identical to 0.2 dB in every band. Chamber keeps the spectrum (-2.4 / -9.2 / -6.9 / -10.4 / -21.6). Defaults: seraphis_voice.h:324 `body_.setMix(1.0f);` and body_params.h `kBodyMixDefault = 1.0`.

**Suggested fix.** continuous_body.h: give the modal engines the broadband transfer that overlapping modes have. In renderSub, for a slot whose engine is Engine::Modal, add a direct term to that slot's output before the crossfade sum: kModalDirectGain * mono[s] * rmsGain_ * userDrive_, with kModalDirectGain about 0.2 (input held at 0.25 RMS, so about 10 dB under the resonant level of 0.16 RMS). Ramp rmsGain_ per sample or reuse the smoothed drive, and add the term AFTER enginePeakAccum_ has read the engine, so that the excitation estimator still measures the resonator only. To make Damping act on a held note, pass the term through a one-pole low-pass whose cutoff falls with damping_ (the existing cloud map 18 kHz to 800 Hz fits). Vorago uses the same class: make it an opt-in setter that only SeraphisVoice::prepare switches on. The level is a sound choice: get a ruling from the owner. The small alternative is a lower default Body Mix (about 0.5) in seraphis_voice.h and body_params.h, which leaves Damping dead on held notes.

**Failing test.** TEST_CASE "SeraphisVoice_ModalBodyKeepsTheSpectrum" in dsp/tests/unit/systems/seraphis_voice_test.cpp: default voice at 48 kHz, note 261.63 Hz, all slots SineStack, atmosphere level 0, mean spectrum of 8 to 12 s. For Glass, MetalPlate and Ice require that the energy above 1.4 f0 is at least -20 dB of the total (today about -39 dB for Glass and -35 dB for Ice, -23 dB for Metal Plate), and that Damping 1 against 0 lowers the energy above 5.7 f0 by at least 3 dB (today under 0.2 dB).

**Sources.** K. Ege, X. Boutillon, M. Rebillat, 'Vibroacoustics of the piano soundboard: (Non)linearity and modal properties in the low- and mid-frequency ranges', Journal of Sound and Vibration, 2013, arXiv 1212.2323 (read): definition of the modal overlap (half-power bandwidth over mean mode spacing), 'exceeds 30% for all frequencies above 150 Hz', and the conclusion (30 % at 150 Hz to 100 % at 1 kHz, loss factor 1 to 3 %); J.O. Smith, Physical Audio Signal Processing, 2010, 'Modal Expansion' (read): a modal body is the source-filter transfer function from the excitation point to the listening point, a sum of second-order sections fitted to a measured response

**Verification.** Round 1, confirmed: The modal slot has no direct path: continuous_body.h:2438-2446 puts mode 1 on the note and the rest at the inharmonic ratios of :751-790, and the default patch is Glass at Mix 1.0 (body_params.h:86, seraphis_voice.h:324), so nothing else carries the cloud's partials. Re-measured on a real SeraphisVoice (own probe, 48 kHz, 261.63 Hz, 8 to 12 s, SineStack): energy above 1.4 f0 is -4.3 dB of the total dry, but -34.4 dB through Glass (also with the default atmosphere level 0.5), -38.1 dB at 65.4 Hz and -31.5 dB through Ice, while Chamber keeps it (-1.7 dB); Damping 0 against 1 changes no band of Glass or Metal Plate by more than 0.1 dB, although phase 4 spec FR-036 says it darkens. The stored probe agrees (audit_accuracy-B1_body.csv: centroid exactly 261.63 Hz for Glass and Ice), and the coupling is known but not accepted as a timbre: phase 4 spec.md:855-858 corrects only the level, and seraphis_preset_defs.h:200-216 moves the presets off the default because the body 'replaces the voice'. The title is too strong for Metal Plate (upper energy -17.7 dB here, which already passes the proposed -20 dB bar) and for some spectra (Glass body: Choir -24.5 dB, Breath -9.9 dB); at Mix 0.45 to 0.85 the dry share restores the upper partials to -4.7 to -9.8 dB, so the presets are only mildly affected. The piano-soundboard source is an analogy and not evidence of an error, but the defect on the default patch does not depend on it.

#### SER-023 — Velocity has no effect on the body sound: 127 and 32 are equally loud at the default settings

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:4350-4353`

**Problem.** SeraphisVoice multiplies velocity and the voice envelope into the excitation BEFORE the body, and the body then divides by the RMS of that excitation (target 0.25 RMS, gain 0.05 to 4, attack 50 ms, release 200 ms). Every level difference above an input of 0.0625 RMS is therefore removed, be it velocity, sustain level or a slow envelope stage. Below 0.0625 RMS the gain sits at its ceiling and the excitation estimator stops, so soft notes play with the fixed per-material starting value instead, which is wrong by a different amount for each material. In the published driven-resonator model the resonator is linear: a stronger excitation gives a proportionally stronger sound; only the gain of the resonator itself needs normalising.

**Consequence.** With the default patch a keyboard player hears no dynamics from velocity 127 down to about 32. Below that the level falls in a way that depends on the material, and a very soft C3 on Chamber is 3.3 dB LOUDER than a full one. With Body Mix below 1 velocity changes the tone balance (only the dry part follows) and the range shrinks. One factory preset switches Body Input AGC off, all others are affected.

**Evidence.** `rmsGain_ = agcEnabled_ ? std::clamp(kTargetInputRms / std::max(inputRms_, kRmsFloor), kMinRmsGain, kMaxRmsGain) : 1.0f;` and seraphis_voice.h:1091 `const float g = velocity_ * mse_.process();`. Measured on SeraphisVoice (48 kHz, C4, RMS of 8 to 12 s, velocity 1.00 / 0.79 / 0.50 / 0.25 / 0.10): input -11.8 / -13.9 / -17.8 / -23.8 / -31.8 dB; output Glass -23.9 / -23.9 / -23.8 / -23.7 / -32.6, Strings -24.7 / -24.7 / -24.7 / -24.7 / -28.1, Chamber -25.1 / -25.1 / -25.1 / -25.1 / -30.8. Chamber at C3: -18.5 dB at velocity 1.00 and -15.2 dB at 0.10. At Body Mix 0.55 Strings at C4 covers only 12.6 dB between 1.00 and 0.10 instead of 20.

**Suggested fix.** Tell the body how loud the note is meant to be. Add ContinuousBody::setExcitationLevel(float g) (default 1, clamped to [1e-3, 1], smoothed 20 ms) and use the level-free input in both places that compute the gain (controlStep at 4350 and recoverControlState at 4675): rmsGain_ = clamp(kTargetInputRms * g / max(inputRms_, kRmsFloor), kMinRmsGain, kMaxRmsGain). Since the input already carries g, inputRms_ / g is the level of the full-velocity note, the gain no longer depends on velocity, the output follows it and the estimator keeps running for soft notes. SeraphisVoice::noteOn calls it with velocity_; renderOneChunk stays as it is. Vorago never calls the setter and is unchanged. Whether the sustain level should also be heard (pass velocity times the sustain level) is a question for the owner.

**Failing test.** TEST_CASE "SeraphisVoice_VelocityReachesTheBodyOutput" in dsp/tests/unit/systems/seraphis_voice_test.cpp: default voice, note 261.63 Hz, atmosphere level 0, for each of the five materials the RMS of 8 to 12 s at velocity 1.0, 0.5, 0.25 and 0.1; require a level within 1.5 dB of 20*log10(velocity) relative to velocity 1.0 (today 0 dB at 0.5 and 0.25).

**Sources.** S. Conan, M. Aramaki, R. Kronland-Martinet, S. Ystad, 'Intuitive Control of Rolling Sound Synthesis', Springer LNCS, 2013, HAL hal-00877743 (read in extracts): source-resonator model in which the excitation, a series of impacts, drives modal resonators; J.O. Smith, Physical Audio Signal Processing, 2010, 'Modal Expansion' (read): a modal body is a linear transfer function, each mode with a frequency, a bandwidth and a gain, driven by the excitation

**Also reported as.** body: With the default input gain control, velocity does not change the loudness of a held note. Velocity and the amplitude envelope scale the body's input (seraphis_voice.h:1091). The input gain control then brings any input from 12 dB below to 26 dB above 0.25 rms back to 0.25 rms, so both are removed again from the body, which at Body Mix 100 % (the default) is the whole voice. Fix proposed there: Needs a ruling, because the spec says that velocity scales the excitation only. Option: give ContinuousBody a setInputReferenceGain(g) that SeraphisVoice sets to velocity times envelope per chunk; controlStep() divides the measured rms by g (floored) before the clamp, so the control levels the spectrum and not the dynamics.

**Verification.** Round 1, confirmed: seraphis_voice.h:1081-1096 multiplies velocity_ into the cloud before body_.processStereoBlock (:1104), and continuous_body.h:4349-4353 then sets rmsGain_ = clamp(0.25 / inputRms_, 0.05, 4), which feeds both engineDriveFor (:3866) and cloudDriveGain (:3876), so any input between 0.0625 and 5 RMS loses its level; the AGC is on and Body Mix is 1.0 by default (body_params.h:86, :100), and nothing after the body applies velocity again. The stored whole-plugin probe agrees: audit_accuracy-E4_velocity.csv gives -0.02 dB between velocity 1.0 and 0.3 at 12-20 s with all defaults (1.7 dB at 0.5 s), against 10.48 dB with the AGC off or Body Mix 0, and E1_one reads K level -26.41 / -26.50 / -26.51 dB at velocity 0.3 / 0.7 / 1.0. It is not a documented decision: the phase 7 spec FR-023 (4) only says velocity scales the excitation and colours how hard the body is struck, which the AGC cancels, and FR-034 / FR-034a of phase 4 never mention velocity; the only way around it is the Body Input AGC switch (ID 811), which only one factory preset sets to off. Below 0.0625 RMS rmsGain_ sits at 4 and the estimator holds (:3765), so the per-material seed stays in force as claimed; the exact low-velocity figures (Chamber C3 3.3 dB louder at 0.10, 12.6 dB range at Body Mix 0.55) have no stored probe and were not re-measured, and the main claim does not need them.

#### SER-024 — Inharmonicity, Gravity and Tilt use the slot number instead of the partial's own ratio, so the Organ spectrum plays its 8' rank 97 cents away from the octave at the default settings

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1346-1370`

**Problem.** In a stiff string, f_n = n*f0*sqrt(1+B*n^2), n is the harmonic number. With a spectral target active (always the case in SeraphisVoice) recalculateFrequencies() computes stretch and warp from n = i + 1, the position in the array, and multiplies them onto targetRatio_[i]. tiltGain(i) does the same with log2(i+1). This only equals the law when ratio i is i+1 (Sine Stack, Choir, Breath, Vowel). Organ (ratios 0.5, 1, 1.5, 2, 3, 4...), Hollow (1, 3, 5...) and Shimmer (1, 8.1, 12.3...) came later and do not satisfy it. Phase 3 FR-082 / FR-083 write the index form down, but neither the spec nor the comments mention this consequence.

**Consequence.** Default cloud values (Inharmonicity 0.03, Gravity 0.2), Organ spectrum: the 16' partial (ratio 0.5) is +25.6 cents, the 8' partial (ratio 1, the strongest) is +122.1 cents, the 4' partial +387 cents. The 16'-8' octave is therefore 1296.5 cents wide and the loudest partial sits more than a semitone above the played note. By the law the 8' partial would be +25.6 cents. Five factory presets start on Organ and keep these defaults (tools/seraphis_preset_defs.h: Paper Sky, Cathedral Moss, Continuum, Wander Lamp, Vast). Tilt is also wrong: at -12 dB/oct Shimmer's second partial, 3.0 octaves above the first, drops 12 dB instead of 36 dB, and Hollow's third harmonic drops 12 dB instead of 19 dB.

**Evidence.** harmonic_cloud.h:1355 'std::exp2(gravity_ * kGravityExponentRange * detail::kHarmonicCloudLog2N[i])'; :1367 'const float stretch = std::sqrt(1.0f + inharmonicity_ * n * n);' with n = i + 1; :1470 'std::exp2(tiltDb_ * detail::kHarmonicCloudLog2N[index] * kLog2TenOver20)'. Measured with a probe that drives SpectralMorphEngine + HarmonicCloud and reads getPartialFrequencyHz / f0 for Organ, B 0.03, gravity 0.2: 0.507, 1.073, 1.728, 2.502, 4.098 for source ratios 0.5, 1, 1.5, 2, 3. At B 0.1 the 8' partial is +315 cents, the 16' partial +82.5 cents.

**Suggested fix.** harmonic_cloud.h. In recalculateFrequencies(), inside the 'hasTarget_ && targetRatio_[i] != n' arm, take r = targetRatio_[i] and compute warp = gravityIsZero ? 1 : exp2(gravity_ * kGravityExponentRange * log2(r)); after the branch use h = (hasTarget_ ? targetRatio_[i] : n) in stretch = sqrt(1 + inharmonicity_ * h * h). In recalculateAmplitudes() / tiltGain(), when hasTarget_ is true and targetRatio_[i] != n, use log2(targetRatio_[i]) in place of kHarmonicCloudLog2N[i]; keep the table and the exact identity branches when the ratio equals n, so the identity render (SC-014) and all harmonic spectra stay bit-identical. updateControl() already calls markAmpDirty() after a frequency recompute, so tilt follows a moving ratio. Skip the log2 when gravity and tilt are both 0. No change of order is possible: r*sqrt(1+B*r^2)*r^(0.1*g) rises with r for every allowed setting. This changes the sound of Organ, Hollow, Shimmer, Bell, Glass and Metal when Inharmonicity, Gravity or Tilt is not 0 (Hollow and Shimmer get a clearly stronger stretch), so the presets on those spectra need a listen. If another task removes the sharpening of the fundamental, divide by sqrt(1+B) in the same expression.

**Failing test.** TEST_CASE("HarmonicCloud_TargetStretchFollowsPartialRatio") in dsp/tests/unit/systems/harmonic_cloud_test.cpp: prepare(48000), f0 200 Hz, Richness 0.6, Mutation 0, drift 0, setInharmonicity(0.03f), setSpectralGravity(0.2f), setSpectralTarget with the Organ ratios and amplitudes of makeFactoryState(SpectralStateId::Organ), noteOn, render 64 samples. For each of the 9 partials assert that getPartialFrequencyHz(i) is within 0.5 cent of 200 * r * exp2(0.02*log2(r)) * sqrt(1+0.03*r*r). Today partial 1 (r = 1) is 96.5 cents too high. Second section: Shimmer, B 0, gravity 0, tilt -12 against tilt 0: the level change of partial 1 relative to partial 0 is -12*log2(8.128) = -36.3 dB within 0.5 dB (today -12 dB).

**Sources.** J. O. Smith, Physical Audio Signal Processing (online book, CCRMA, Stanford), section 'Dispersion Filter-Design' (Dispersion_Filter_Design_I.html): f_n = n*f0*sqrt(1+B*n^2), where n is the partial overtone number of the string; read directly; H. Jarvelainen and others, 1999, and N. Fletcher and T. Rossing, 1998, p. 65: cited by Smith for the same law; second-hand only

**Verification.** Round 1, confirmed: SeraphisVoice sets a spectral target every chunk (seraphis_voice.h:1066), and harmonic_cloud.h:1345-1368 then takes both the gravity warp and sqrt(1+B*n^2) from n = i+1 and multiplies them onto targetRatio_[i]; tiltGain (:1470) also uses the index. Organ stores 0.5, 1, 1.5, 2... with slot 1 (ratio 1) strongest (spectral_state.h:366-368), so at the defaults B 0.03 and gravity 0.2 (cloud_params.h:67,70) my arithmetic gives +25.6 cents for the 16' partial and +122.1 cents (98.1 stretch + 24.0 warp) for the 8' partial, as the finding says; no stored probe run of this case was found, but the formula settles it. Phase 3 FR-082 does prescribe the index form, but its reason is only that ratio = n stays an identity, which the ratio form also satisfies, and Organ, Hollow and Shimmer were added later (commit be1d2bd6), so this is not a documented acceptance of the consequence. Five factory presets have Organ in slot 0 and set neither Inharmonicity nor Gravity (seraphis_preset_defs.h:339, 470, 656, 1011, 1213). Limits: the default stretch is strong by design (Sine Stack's second partial is also at +122 cents), so the proposed law still leaves the 16'-8' octave about 43 cents wide, not pure; the clear pitch defect is Organ only, while Hollow and Shimmer merely get less stretch and a shallower tilt.

#### SER-025 — Morphing pairs partials by slot number, so a morph with Organ slides the whole sound by an octave and two harmonic spectra are inharmonic halfway

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-cloud | **At:** `dsp/include/krate/dsp/systems/spectral_morph_engine.h:648-677`

**Problem.** interpolate() joins partial i of one spectrum to partial i of the other, whatever their frequencies are, and glides the ratio between them. Published partial morphing first finds which partials correspond, by nearest frequency or harmonic; a partial with no partner keeps its own frequency and fades in or out from zero amplitude. Kazazis and others name exactly the Hollow case: between a sound with odd and even harmonics and one with only odd harmonics, only the odd harmonics should be paired. (The McGill thesis, section 2, reports that pairing by component number is one of three options in another published toolbox; its own choice, section 4.5.2, is the closest neighbour.)

**Consequence.** Organ to Vowel, both harmonic on the same note: at Position halfway the partials are at 0.707, 1.414, 2.121, 2.828, 3.873 times the note, with the strongest at 1.414. No partial is on the played note; the sound is 6 semitones off and glides one octave over the journey. The same happens for Organ with every harmonic spectrum. Sine Stack to Hollow gives 1, 2.449, 3.873, 5.292, 6.708 halfway, an inharmonic chord between two harmonic sounds, where a matched morph would only fade the even harmonics. Sine Stack to Shimmer moves the second harmonic up two octaves. The factory preset Wander Lamp (Organ and Vowel, Spline travel, 0.1 journeys per second) slides in pitch all the time; every user who moves Position with such a pair hears it.

**Evidence.** spectral_morph_engine.h:675 'logRatio_[i] = slotLog2Ratio_[a][i] * invU + slotLog2Ratio_[b][i] * uI;' and :674 the same index for the amplitude. Probe output at position 0.50, Entropy 0, Inharmonicity 0, Gravity 0, Organ-Vowel: ratios 0.707 (-9.7 dB), 1.414 (-6.7 dB), 2.121 (-14.4 dB), 2.828 (-12.0 dB).

**Suggested fix.** spectral_morph_engine.h: give all slots one common column layout in which a column is the same partial in every slot. Keep the authored partials of each slot as they arrive, and on setState() and setStateCount() rebuild: start with the partials of slot 0; merge every further active slot in ascending order; a partial joins the nearest still unused column when their distance is less than half the distance to that column's neighbours, in an order-preserving way; otherwise it opens a new column. In a slot without a partner the column gets amplitude 0 and the ratio of the nearest slot that has it, clamped to keep kFillSpacingCents to its neighbours. Above 64 columns drop the ones with the smallest maximum amplitude. Write the result into slotLog2Ratio_ / slotAmp_ and set the active count to the number of columns; interpolate(), bloom and repairSpacing() stay as they are. armStateFade() must map departLogRatio_ / departAmp_ to the new columns with the same matching, or the 2 s fade itself glides. Everything is fixed-size work on a configuration call, no allocation. Two spectra with the same ratio table keep today's layout and sound. Do this after the finding on slot-number stretch, because columns no longer equal harmonic numbers. Trade-off to rule on: Richness counts columns, so a sparse spectrum paired with a dense one shows fewer of its own partials at the same Richness unless Richness counts non-silent columns.

**Failing test.** TEST_CASE("SpectralMorph_HarmonicPairsStayHarmonicHalfway") in dsp/tests/unit/systems/spectral_morph_engine_test.cpp: two states, Entropy 0, Bloom 0, travel rate 1, target position 0.5, run updateChunk(64) until getTravelPosition() is 0.5. Organ to Vowel: every output partial with amplitude above 0.02 lies within 5 cents of a multiple of 0.5, one of them within 5 cents of ratio 1. Sine Stack to Hollow: every output partial with amplitude above 0.02 lies within 5 cents of an integer. Today both fail: 0.707 and 1.414, and 2.449 and 3.873.

**Sources.** S. Kazazis, P. Depalle and S. McAdams, 'Sound morphing by audio descriptors and parameter interpolation', DAFx-16, 2016, section 3.1.1 'Estimating partial-to-partial correspondences' (nearest neighbour in frequency; unmatched partials keep their frequency and start at zero amplitude; the odd / even harmonics case); read directly; F. O'Reilly Regueiro, 'Evaluation of Interpolation Strategies for the Morphing of Musical Sound Objects', Master's thesis, McGill University, 2010, section 4.5.2 'Matching partials between inharmonic sounds and underlying harmonic structures' (closest neighbour; the rest is paired with a zero-magnitude version of itself), and section 2, footnote 9 (interpolating two harmonic sounds without such partials gives partial glissandi or an inharmonic result); read directly in part

**Verification.** Round 1, confirmed: spectral_morph_engine.h:671-676 lerps log2 ratio and amplitude of partial i of slot A with partial i of slot B, and seraphis_voice.h:1066 passes the result straight to the cloud; nothing matches partials or corrects the pitch. I compiled the engine with Entropy 0 and Bloom 0: Organ to Vowel at 0.5 gives 0.707, 1.414 (strongest), 2.121, 2.828, 3.873, Sine Stack to Hollow gives 1, 2.449, 3.873, 5.292, 6.708, and the same engine with the Wander Lamp settings (tools/seraphis_preset_defs.h:1002-1015, Spline, 0.1 journeys per second) moves the partial that starts on the note between 1.0 and 2.0 times the note without end. Index pairing with geometric ratios is a written decision (specs/seraphis-phase3-spectral-morph/spec.md:406-413 and FR-041 at :779), but it only argues geometric against linear interpolation and predates Organ, whose first partial is 0.5 (spectral_state.h:366); no text accepts a pitch shift of 6 semitones, so the fix needs a user ruling because it changes the decided law. Reach: both ends of the journey are correct and most presets rest at Position 0, but the Bloom macro also moves the position from slot 0 to slot 1 (seraphis_macro_matrix.h:305-310), and eight factory presets hold Organ in one of the two slots. I did not check the cited papers, and the finding's own probe output is not stored in specs/seraphis-audit/probes/; its dB values are about 2.7 dB below mine by a constant offset, its ratios are identical.

#### SER-026 — Env Release is cut off by the 0.5 s Cloud Decay default

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** macros-parameters | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:553-556`

**Problem.** noteOff gates off both the cloud's own per-partial envelope and the voice MSE. The MSE multiplies the cloud output, and the cloud falls linearly to zero in Cloud Decay (default 0.5 s, plus offset spread), so the voice release (default 8 s, range 1 ms to 10 s) is multiplied by zero after that.

**Consequence.** At default Cloud Decay, turning Env Release from 0.5 s to 10 s changes almost nothing (only body, atmosphere and reverb tails remain), and Dissolve's EnvReleaseMs +2000 ms row is inaudible. Factory presets that set Env Release 4 to 5 s without Cloud Decay (seraphis_preset_defs.h:1148, 1222) do not get that release.

**Evidence.** seraphis_voice.h:554-555 `cloud_.noteOff(); mse_.gate(false);`, :1087-1093 `cloudL_[s] *= g` with g = velocity * mse; harmonic_cloud.h:1672-1673 `decaySec = decaySec_ + decayOffsetSec_[index]; envValue_ -= dt / decaySec;`; cloud_params.h kCloudDecayDefault = 0.5, life_mod_params.h kEnvReleaseMsDefault = 8000.

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_voice.h: make the cloud's release at least as long as the voice release, without changing the Cloud Decay parameter's meaning for longer values: keep userDecaySec_ and releaseMs_ in the voice and forward cloud_.setDecayTimeSec(std::max(userDecaySec_, releaseMs_ * 0.001f)) from both setDecayTimeSec() and setEnvelopeReleaseMs() (the cloud clamps to [0.05, 60] s). Re-check preset renders and voice-retirement tests.

**Failing test.** TEST_CASE "SeraphisVoice_EnvReleaseAudibleAtDefaultCloudDecay" in dsp/tests/unit/systems/seraphis_voice_test.cpp: two default voices with body bypassed and atmosphere level 0, release 500 ms vs 8000 ms, note on 10 s, note off, render 2 s; assert the RMS of seconds 1..2 after note-off is at least 20 dB higher for the 8000 ms voice (today both are about equal).

**Verification.** Round 1, confirmed: seraphis_voice.h:553-556 gates off both envelopes, :1087-1093 multiplies them, and harmonic_cloud.h:1671-1677 ramps every partial linearly to 0 in Cloud Decay (0.5 s default, offset spread 0), so the 8 s release (seraphis_voice.h:372) multiplies silence after 0.5 s; processor.cpp:3405 and seraphis_engine.h:740 forward the 0.5 s unchanged. No comment or spec line accepts this: phase 7 spec.md:662 only calls 0.5 s 'unchanged', while spec.md:754 says the release comes from the MultiStageEnvelope. Measured on SeraphisVoice (220 Hz, 10 s hold, 48 kHz, one seed): with body mix 0 and atmosphere 0 the voice is below -75 dB at 0.6 s for release 8 s and 10 s alike, against -21 dB at 2 s with Cloud Decay 8 s. In the default voice the body tail masks part of it: 2 s after note-off, release 0.5 / 8 / 10 s give -25.5 / -20.7 / -19.7 dB, against -9.5 dB at release 8 s with Cloud Decay 8 s, so 'almost nothing' is about 6 dB and the Dissolve row adds about 1 dB. The preset examples are weak, because Event Horizon and Vast (seraphis_preset_defs.h:1142, 1217) freeze the Aether, which hides the lost release; Cloud Decay is a manual workaround.

#### SER-027 — Atmos Freeze button does nothing at the default Freeze Mix of 0

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** macros-parameters | **At:** `plugins/seraphis/src/processor/processor.cpp:2156-2200`

**Problem.** Atmos Freeze only captures a spectrum into the freeze oscillators; the output is wet*(1-freezeMix) + frozen*freezeMix, and Atmos Freeze Mix defaults to 0. The header toggle gives no hint that a knob on a drawer page is also needed.

**Consequence.** Pressing 'Atmos Frz' on the init patch, or on any preset that does not set Freeze Mix, has no audible effect; grains keep playing live material.

**Evidence.** atmosphere_engine.h:2811-2814 `mix = freezeMixRamp_.process(); sampleL = sampleL * (1-mix) + freezeL_[i] * mix;`; atmosphere_params.h kAtmosFreezeMixDefault = 0.0; editor.uidesc:202 tooltip 'Suspend the atmosphere on its current material'. The delay's Spectral Freeze already has a floor for this case (processor.cpp updateEffectsBypassState, kFxFreezeMinReturnGain).

**Suggested fix.** plugins/seraphis/src/processor/processor.cpp, buildVoiceParams(): set p.atmosFreezeMix to 0 when atmosParams_.freeze is off, and to the parameter value or 1.0 if the parameter is 0 when freeze is on (alternatively a floor such as 0.5). Because Route::ENG does not bump voiceParamGeneration_, increment voiceParamGeneration_ in pushGlobalParams() where the freeze change is pushed. This also fixes the muting described in the next finding.

**Failing test.** TEST_CASE "Seraphis_AtmosFreezeAudibleAtDefaultFreezeMix" in plugins/seraphis/tests/integration/param_reach_test.cpp: render a held note twice with the same seed, Aether Mix 0, toggle kAtmosFreezeId to 1 after 3 s in the second run only; assert the two outputs differ over seconds 5..8 by more than -40 dB relative (today they are identical).

**Verification.** Round 1, confirmed: ID 1008 only reaches SeraphisEngine::setAtmosphereFreeze (processor.cpp:2216), which arms captureFreeze (seraphis_engine.h:660-669, :1190-1203); the capture only fills freezeOsc_ and never stops the grains (atmosphere_engine.h:1026-1037), while Freeze Mix goes through unmodified (processor.cpp:3449, default 0.0 at atmosphere_params.h:69). At a settled mix of 0 the oscillators are bypassed to zeros (atmosphere_engine.h:2732-2735) and finishChunk outputs wet*1 + 0*0 (:2811-2814), so the switch changes no sample; the stored probe agrees (audit_audibility-params.csv row 1008, Atmos Level 0.8, Freeze Mix left at default: every difference is 0), and the later 'audible' row C_fine sets Freeze Mix to 1 first (audit_audibility.js.txt:167). Only one factory preset sets Freeze Mix (Ghost Choir, tools/seraphis_preset_defs.h:870), so the header switch is dead on the init patch and on every other preset until the knob on the Atmos page is raised. Phase 5 FR-052 and the phase 9 table document the crossfade and the default 0, but not a silent switch: the tooltip (editor.uidesc:202) and MANUAL.md:193 promise 'Suspend the atmosphere on its current material', and the project gave the sibling switch 1430 a 0.5 floor because a freeze at mix 0 is 'a silent no-op the user cannot distinguish from a broken control' (processor.h:200-202). Mitigation: the Freeze Mix knob sits next to the second Freeze switch on the Atmos page, and nothing is damaged.

#### SER-028 — With Aether Freeze stored as on, the reverb freezes before the first note: Vast and Event Horizon play with an empty reverb

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/seraphis/src/engine/seraphis_engine_config.h:138`

**Problem.** applyAetherParams() passes the stored Freeze flag straight to AetherReverb::setFreeze(). The freeze latches in 50 ms and from then on the reverb takes no input (aether_reverb.h:4804-4805 multiplies the injection by 1 - freezeRamp). A preset or project loaded with Freeze on is therefore frozen while the delay lines are empty, and every later note reaches only the dry path. The same pattern silences the two other freezes: the Spectral Freeze of Signal Lost (processor.cpp:2407-2414 counts samples, not signal) and the Atmos Freeze of Ghost Choir (seraphis_engine.h:1190-1203 captures the silent start of the attack). Those two have their own briefs; the cause they share is that a freeze restored at load does not wait for sound.

**Consequence.** Cinematic/Vast ('Frozen Aether at full width', Mix 90 %) and Cinematic/Event Horizon ('Aether frozen at maximum size - the note never lands', Mix 80 %) have no reverb and no held tail, and are the two quietest or near-quietest presets of the bank. Every project saved with Aether Freeze on comes back without its reverb.

**Evidence.** Code: 'reverb.setFreeze(p.freeze.load(kRelaxed));' and 'const float injectL = unfreeze * inputInjectionGain_ * diffScratchL_[k];'. Measured (audit_audibility D_freeze): Vast holds at -38 dB as shipped against -32 to -36 dB with Freeze off, and has no tail; Event Horizon is 2 to 3 dB quieter with no reverb bloom, while Freeze pressed at 4 s holds a tail at -44 dB. Against the bank median Vast is -13.1 dB and Event Horizon -10.3 dB. Related rows: Signal Lost renders identically with the delay removed (0.00 dB); Ghost Choir differs by 1.4 dB from a render without atmosphere, 10.8 dB when Freeze is pressed at 4 s.

**Suggested fix.** Gate the flag in the Processor, as step 7 of pushEffectsParams() does for the spectral freeze, but on signal. (1) Remove the setFreeze line from applyAetherParams() in seraphis_engine_config.h. (2) processor.h: add 'bool aetherFreezeEffective_ = false;', 'bool aetherFreezeWaits_ = false;', and counters in engine cells. (3) processor.cpp: once per 64-sample engine cell, on the absolute grid so that block size does not matter, take the peak of the bus that enters the reverb. When the Freeze flag is on and not yet effective: if the reverb has been fed above 1e-3 (-60 dBFS) for at least 2 s in total since the last reset or prepare, call reverb_->setFreeze(true) at once, so that a button pressed during a note acts as today; otherwise keep the reverb running and call setFreeze(true) when the fed time reaches 2 s. When the flag is off, call setFreeze(false) at once and clear the waiting state. (4) Clear the fed-time counter in setupProcessing() and setActive(false). Regenerate nothing: the presets keep Freeze on.

**Failing test.** TEST_CASE("Seraphis_StoredAetherFreezeHoldsTheFirstNote", "[seraphis][effects]") in plugins/seraphis/tests/integration/effects_chain_test.cpp: load Cinematic/Vast.vstpreset through Processor::setState, 1 s without notes, hold note 57 for 12 s, release, render 20 s more. Assert that the RMS of the pre-output tap in seconds 12 to 14 after the release is above -60 dBFS and within 2 dB of its RMS in seconds 16 to 18. Today the tail is silent once the 5 s envelope release has ended. Repeat for Event Horizon.

**Verification.** Round 1, confirmed: The stored flag goes ungated from pushAetherParamsIfDirty (processor.cpp:3674-3680) to setFreeze (seraphis_engine_config.h:138); the ramp reaches 1 in 50 ms (aether_reverb.h:1519, 2437-2442) and then multiplies the injection by 0 (:4804-4805), so a freshly prepared reverb stays empty for every later note. Only the spectral freeze has a prime gate (processor.cpp:2407-2414), and no comment or spec accepts an empty frozen reverb; MANUAL.md:471-474 and :507 promise the opposite. Event Horizon and Vast both store 1204 = 1 with mix 0.80 and 0.90 (tools/seraphis_preset_defs.h:1143-1144, 1217-1218), which leaves only the equal-power dry path (aether_reverb.h:3546) at -10.2 and -16.1 dB. The stored probe agrees: -10.3 and -13.1 dB against the bank median and tails of only 2.6 and 2.1 s (audit_audibility-presets.csv:16, 19), rendered through setState plus about 0.26 s of silence. I did not re-render; the freeze-on / freeze-off comparison exists only as summary rows (audit_audibility-results.txt:279-280), and a preset loaded while an older tail still sounds would freeze that old tail instead of silence.

#### SER-030 — The Entropy macro has no audible effect over its whole travel

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/seraphis_macro_matrix.h:449-465`

**Problem.** All four Entropy rows land on targets that change next to nothing. MorphEntropy stops at 0.50, before the ratio-scatter and death stages of EntropyProcessor begin to act. The comment says that 'Entropy's audible width is carried by the two drift rows below', but cloud drift at its full 50 cents moves the first 8 partials by only about 1 to 1.7 cents RMS (see the Cloud Drift finding), Atmos Drift acts on a layer that lies under the voice, and Wander Depth at 0.50 is inaudible even at 1.0. The row was capped to keep a spectral-flatness rank correlation monotone, and that test measures flatness from 0.000198 to 0.000270, far below anything audible.

**Consequence.** One of the five headline macros does nothing a player can hear. Textures/Rust Bloom stores it at 50 % without result.

**Evidence.** Code: '.target = SeraphisMacroTarget::MorphEntropy, .base = 0.20f, .amount = 0.30f'. Measured from 0 to 100 % on the default patch, Bell Garden, Continuum and Orbit Study: the largest change of any feature is 0.8, 0.4, 0.5 and 0.6 of the audibility threshold (the spread between seeds); band distance per quarter 0.3 to 0.8 dB. The finer 1/24-octave check gives 1.41 dB against 1.75 dB between seeds.

**Suggested fix.** seraphis_macro_matrix.h, kRows: raise the MorphEntropy amount from 0.30 to 0.65, so that the macro reaches 0.85, the end of the ratio-scatter stage, and add one Voice row Entropy -> CloudMutation with base 0.25 and amount +0.75 (kNumRows + 1). Fix the Cloud Drift scaling first, because the CloudDriftDepthCents row depends on it. Rewrite the comment above the row. The Entropy trend in dsp/tests/unit/systems/seraphis_macro_test.cpp (sweepEntropy) must then use a measure that keeps rising when scatter starts: the partial-frequency variance that the test already computes (series.freqVariance) becomes the primary, and the flatness clause is dropped. That changes a test criterion and needs the user's ruling.

**Failing test.** TEST_CASE("Seraphis_EntropyMacroIsAudible", "[seraphis][macro]") in plugins/seraphis/tests/integration/macro_wiring_test.cpp: default patch, one seed, note 57 held for 14 s, renders with the Entropy macro at 0 and at 1. Over 1 s windows from 3 to 14 s take the mean RMS difference of 24 logarithmic bands between 20 Hz and 20 kHz (floor 50 dB under the loudest band of the window). Assert at least 3 dB (today at most 2.4 dB: 0.8 of the 2.98 dB threshold).

**Verification.** Round 1, confirmed: seraphis_macro_matrix.h:449-466 adds only +0.30 to Morph Entropy (default 0.20), so at full macro EntropyProcessor has stage 3 and 4 weight 0 (entropy_processor.h:66-69) and gains only amplitude jitter weight 0.57 to 1.0 (kMaxAmpJitter 0.5) and under 3 cents of decoherence (:74-75, :821-847). The cap is a documented choice, but its comment relies on the drift rows for the audible width, and harmonic_cloud.h:1238-1242 scales the 50 cents by n/64 * u, so partials 1 to 8 get at most 0.8 to 6.3 cents peak; the wander row is depth 0.5 * walk * 50 % width (processor.cpp:3001-3003). The stored numbers match audit_audibility-results.txt:189-196 and :245, and the probe compares window by window, so slow movement is not averaged away. My own renders with the same probe tried longer holds (40 s), Richness 1, a triad and base Entropy 0: macro 0 against 1 gives 1.15 to 1.56 dB in 24 bands and 1.23 to 1.84 dB in 1/24-octave bands, mostly below the distance between two seeds (fine 1.3 to 2.3 dB). Two limits: the change is borderline rather than zero (up to 1.84 dB fine, just over the probe's 1.5 dB floor), and the rows add to the stored base, so a patch with Morph Entropy above 0.20 does reach the scatter stage; at 0.85 that stage still moves a partial by at most 7 cents, so the suggested amount alone may not be enough.

#### SER-032 — Where a note starts its morph depends on which voice it gets, not on the patch

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:529-551`

**Problem.** SeraphisVoice::noteOn() never touches the morph engine. A voice that was never used starts at state 1 (position 0), a voice that is used again starts where its previous note stopped, and a stolen voice is reset to position 0 (resetRunState -> morph_.reset()). An idle voice does not move its position either (advanceOneChunkLifeOnly does not call the morph engine).

**Consequence.** The same key with the same patch gives a different spectrum and a different evolution each time. With a slow journey the first eight notes start on the first spectrum, later notes start part of the way through or at the end and no longer evolve, and a note that steals a voice jumps back to the first spectrum. A chord can hold all three cases at once. It also differs between playback and export, because the export starts with fresh voices.

**Evidence.** noteOn() body: body_, cloud_, mse_ and growth_ calls only, no morph_ call. Measured with SeraphisEngine + SeraphisMacroMatrix, polyphony 8, three states, target position 1.5, travel rate 0.05 j/s (the values of the preset Tide Pool), 4 s notes: getTravelPosition() at note start is 0.000 for notes 1 to 8, 1.120 on the second use of a voice and 1.500 on the third.

**Suggested fix.** Give every new note the same start. In dsp/include/krate/dsp/systems/spectral_morph_engine.h add `void snapToTarget() noexcept` that sets position_ = targetPosition_ (position_ is double) when mode_ == External and does nothing in Spline mode. In seraphis_voice.h add a bool morphSnapPending_: set it in noteOn() inside the existing `if (carryIsLifeOnly_)` branch (true for a silent, recycled or stolen voice, false for a live retrigger, which must stay continuous), clear it in resetRunState(), and in renderOneChunk(), just before morph_.updateChunk(n), call morph_.snapToTarget() when it is set and clear it. Doing it at the first rendered chunk matters: SeraphisMacroMatrix::apply() has by then pushed the target again after morph_.reset() zeroed it. This makes External mean 'the spectrum is where Position says'; patches that want a journey use Spline. The preset Tide Pool (position 1.5 in External) then needs Spline mode to keep crawling. The alternative, a rewind to position 0 at every fresh note, also removes the defect but leaves Position unable to choose the starting spectrum: ask the user which of the two is wanted.

**Failing test.** TEST_CASE "SeraphisEngine_NoteStartsMorphAtSamePosition" in dsp/tests/unit/systems/seraphis_engine_test.cpp: polyphony 2, three states, target 1.5, rate 0.05. Play six 4 s notes one after another with the release finished in between, then two held notes and a third that steals. Assert that getVoice(v).morph().getTravelPosition() after the first 64 samples of every note is the same value within 0.01, and that a same-note retrigger of a sounding voice does not move the position by more than one slew step.

**Verification.** Round 1, confirmed: SeraphisVoice::noteOn (dsp/include/krate/dsp/systems/seraphis_voice.h:529-547) has no morph_ call, advanceOneChunkLifeOnly (:1175) does not run the morph engine, and only the steal path resets it (seraphis_engine.h:1488-1491 -> seraphis_voice.h:984 -> position_ = 0, spectral_morph_engine.h:256-258), so first use, reuse and steal start differently. I rebuilt the measurement with SeraphisEngine + SeraphisMacroMatrix (polyphony 8, 4 s notes): with the Tide Pool values notes 1-8 start at 0.000, notes 9-16 at 1.121 and note 17 on at 1.500, where they no longer move; with the Wander Lamp values (Spline) reused voices start anywhere from 0.245 to 0.810. It is not a documented decision: the phase 3 spec (spec.md:205-211, Q6) leaves restart or continuation to phase 7 by name, I found no such decision in the phase 7 spec or plan, and the shipped result mixes both policies. Scope: with External travel and Position 0 (the init patch and most factory presets) nothing changes unless the Bloom macro moves the target; it shows in Tide Pool, Wander Lamp and any user patch that uses Position or Spline, while in Glass Carillon (rate 1/600) the spread between voices is only about 0.02-0.04, its larger problem being that the note starts at slot A and not at the set Position 1.0. The steal case is traced in the code, not measured.

#### SER-034 — The Bell spectrum plays 34 cents sharp

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `dsp/include/krate/dsp/processors/spectral_state.cpp:79-81`

**Problem.** The stretch law n * sqrt(1 + 0.04 n^2) is also applied to partial 1, so the lowest and by far the loudest partial sits at 1.0198 times the played note. The law is written for the string constant and is never normalised to its first partial. Metal (+0.6 cents) and Glass (+6.9 cents) have the same shape with harmless sizes.

**Consequence.** Every patch that starts on Bell is a third of a semitone sharp against other instruments and against Seraphis' own harmonic spectra, and the body resonator is tuned to the played note, so it is excited beside its resonance. Four factory presets play Bell as their first state. A morph from Bell to any harmonic state glides down 34 cents. The cloud's own Inharmonicity stretch adds to it.

**Evidence.** spectral_state.cpp:80 `ratio = n * std::sqrt(1.0f + detail::factory::kBellB * n * n);` with kBellB = 0.04 gives 1.01980 for n = 1, which is 1200 * log2(1.0198) = 33.9 cents. Amplitude law n^-1.4: partial 1 is 8.4 dB louder than partial 2, so it sets the pitch. tools/seraphis_preset_defs.h lines 700, 765, 783 and 800 select Bell as state 1.

**Suggested fix.** dsp/include/krate/dsp/processors/spectral_state.cpp, makeFactoryState(), Bell case: normalise to the first partial, `ratio = n * std::sqrt((1.0f + kBellB * n * n) / (1.0f + kBellB));`, so ratio_1 is exactly 1 and every interval inside the bell stays as it is (all partials move by the same 33.9 cents; the highest ratio gets smaller, so the 128 limit holds). Update the law in the spectral_state.h table and the pinned Bell distances in dsp/tests/unit/processors/spectral_state_test.cpp, and regenerate the factory presets, which store the four spectra as payloads. Projects saved earlier keep their stored payload and so their old tuning.

**Failing test.** TEST_CASE "SpectralState_FactoryFundamentalIsInTune" in dsp/tests/unit/processors/spectral_state_test.cpp: for all ten ids, find the partial whose ratio is nearest to 1.0 and assert that |1200 * log2(ratio)| <= 10 cents (Glass reads 6.9, Bell reads 33.9 today). Add an arm that asserts Bell's ratios[1] / ratios[0] is unchanged at 2 * sqrt(1.16 / 1.04).

**Verification.** Round 1, confirmed: spectral_state.cpp:79-81 computes n * sqrt(1 + 0.04 n^2) for every n, so ratios[0] = sqrt(1.04) = 1.0198 (+33.9 cents), and nothing later removes it: seraphis_voice.h:1066 hands the morph ratios straight to the cloud and harmonic_cloud.h:1356-1368 renders f0 * ratio * stretch, while body_ and cloud_ both get the unshifted note frequency (seraphis_voice.h:542-543). The A3_spectra probe compares the rendered peaks with f0 * the stored ratios and reads at most 0.048 cents of error for Bell, so the offset really reaches the output (that probe's ok does not clear it, because it uses the table as its reference). The law and B = 0.04 are pinned in the phase 3 spec (FR-022, spec.md:727-736), but only against the 128 ratio cap and the state distances; I found no mention there of a sharp first partial, so it is not a documented decision. Partial 1 is 8.4 dB above partial 2 (n^-1.4) and the upper partials are sharper still, so the heard pitch is at least a third of a semitone high; it affects one of ten spectra, not the default slot A (Sine Stack), and the four factory presets that start on Bell (seraphis_preset_defs.h:700, 765, 783, 800), two of which add more stretch through Cloud Inharmonicity. The weak part is the body claim: the mismatch is real, but its effect on level was not measured.

#### SER-035 — Spectral Freeze does not hold the pitch: every frozen sound snaps to multiples of 86.13 Hz

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `dsp/include/krate/dsp/effects/spectral_delay.h:1505-1534`

**Problem.** On freeze, SpectralDelay stores one frame's magnitudes and phases and resynthesizes that same frame at every hop. The frozen phase only gets a drift of 0.01 rad per frame; it never advances by frequency x hop. The output therefore repeats every hop (512 samples at 44.1 kHz), so it can only contain multiples of fs / hop = 86.13 Hz. Every partial between two multiples is moved to the nearest ones or split over two.

**Consequence.** Pressing Spectral Freeze on a held note changes its pitch and, for low notes, turns it into two wrong tones: A4 drops 37 cents, A3 (220 Hz) becomes 172 Hz plus 259 Hz. A frozen chord becomes a buzz on an 86 Hz grid, whatever was played. The factory preset Signal Lost uses this freeze.

**Evidence.** Code: 'float frozenPhaseL = frozenSpectrumL_.getPhase(bin);' ... 'frozenPhaseL += freezePhaseDrift_ * binFactor;' with kPhaseDriftRate = 0.01f per frame. Measured with a 0.5 sine at 44.1 kHz: 440 Hz at -6.1 dB before, 431 Hz at -6.5 dB frozen; 220 Hz at -6.1 dB before, 259 Hz at -12.0 dB + 172 Hz at -14.4 dB frozen; 261.6 Hz becomes 259 Hz. Through the whole Processor, note A3, richness 0: 223 Hz at -31.2 dB before, 259 Hz at -33.6 dB + 172 Hz at -38.1 dB frozen.

**Suggested fix.** dsp/include/krate/dsp/effects/spectral_delay.h. Keep the previous analysis frame's complex input (two vectors of 2 x maxBins per channel, assigned in prepare(), zeroed in startIncrementalReset() and applyFFTSize(), copied at the end of finishSpectralFrame() while not freezing). In beginSpectralFrame(), in the 'freezing && !wasFrozen_' branch, compute per bin the phase advance per hop = phase(captured frame) - phase(previous frame), then lock every bin of a peak's region to its peak's advance with the peak / region search readDelayedSpectrum() already uses (peaks_, regionPeak_), into new vectors frozenAdvanceL_ / frozenAdvanceR_. In every later frozen frame add frozenAdvance to the stored frozen phase of the bin and wrap it to +-pi. Keep the small freezePhaseDrift_ on top. No allocation outside prepare(). The component is shared: Iterum (Spectral mode) and Ruinae change their frozen sound in the same way, so run their suites and regenerate their goldens if a freeze golden exists.

**Failing test.** TEST_CASE "SpectralDelay freeze holds the pitch of the captured sound", dsp/tests/unit/effects/spectral_delay_test.cpp: at 44.1, 48 and 96 kHz, dry/wet 1, delay 0, feed a 0.5 sine for 1 s at 110, 220, 261.63 and 440 Hz, setFreezeEnabled(true), feed silence for 4 s. Over seconds 2 to 3 after the freeze assert: the strongest spectral peak is within 5 cents of the input frequency, no other peak is above -30 dB relative to it, and the RMS is within 1.5 dB of the unfrozen wet RMS. Today 440 Hz reads 431 Hz and 220 Hz reads 259 + 172 Hz.

**Verification.** Round 1, confirmed: spectral_delay.h:1347-1353 captures one frame and :1509-1532 writes that same magnitude and phase at every hop, plus only an accumulated drift of 0.01 rad per frame (:1370, :1675, about 0.1 Hz); nothing adds frequency x hop, so the output repeats every hop (50 % overlap, :768). Seraphis uses this path directly at the default 1024 frame (processor.cpp:739, :2411, :2799), and the switch is also in the editor header (editor.uidesc:204). Re-measured on the real class (0.5 sine, 100 % wet, 2 s after the freeze): at 44.1 kHz 220 Hz becomes 259 Hz at -12.0 dB + 172 Hz at -14.4 dB and 440 Hz becomes 431 Hz, as the finding says; at 48 and 96 kHz the grid is 93.75 Hz, not 86.13, and 440 Hz becomes 469 Hz (+110 cents, -8.3 dB) + 375 Hz (-18.7 dB). specs/seraphis-phase10-effects/spec.md:623 and SC-007 (:1406) ask for a held spectrum, level and centroid and give the drift as a cure for static resonance; the pitch grid is accepted nowhere. One consequence does not hold today: Signal Lost as shipped freezes silence (D_freeze row in probes/audit_audibility-results.txt), so that preset only shows the defect when the freeze is re-engaged while notes sound.

#### SER-036 — Switching Delay Sync off leaves the delay at the synced time

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `dsp/include/krate/dsp/effects/spectral_delay.h:679-681`

**Problem.** In Synced mode process() overwrites the target of baseDelaySmoother_ with the note length. setTimeMode(0) only stores the mode and restores nothing, and process() does nothing in Free mode. Processor::pushEffectsParams (processor.cpp, step 3) calls setBaseDelayMs() only when ID 1411 changes, so nobody writes the free time back.

**Consequence.** After Delay Sync (ID 1418) goes on and off again, by the user or by automation, the delay keeps playing the last note length while Delay Time shows another value, until the Delay Time knob is moved or the plugin is re-activated. A saved and reloaded project then sounds different from the session.

**Evidence.** 'void setTimeMode(int mode) noexcept { timeMode_ = (mode == 1) ? TimeMode::Synced : TimeMode::Free; }' and in process(): '// In Free mode (FR-004), base delay is set via setBaseDelayMs() - no change needed'. Measured: set 1000 ms free reads 1000.0; sync 1/16 at 120 BPM reads 125.0; sync off again reads 125.0 with getBaseDelayMs() = 1000.0. Through the Processor with Delay Time 1000 ms the echo of a note comes after 1100 ms if sync was never on, and after 229 ms after sync on then off (the same 229 ms as with sync still on).

**Suggested fix.** dsp/include/krate/dsp/effects/spectral_delay.h, setTimeMode(): after storing the mode, if timeMode_ is TimeMode::Free call baseDelaySmoother_.setTarget(baseDelayMs_). It glides over the existing 50 ms smoother. No change is needed in the Seraphis processor. Ruinae and Iterum use the same setter; the line only restores the value they set themselves.

**Failing test.** TEST_CASE "Seraphis_DelaySyncOffRestoresDelayTime", plugins/seraphis/tests/integration/effects_chain_test.cpp: ProcessorFixture at 44.1 kHz / 512, Aether mix 0, atmosphere level 0, delay mix 1, feedback 0, spread 0, Delay Time 1000 ms. Arm A never touches ID 1418; arm B sends 1418 = 1 for 0.5 s, then 1418 = 0 and waits 1 s. Then both play a 100 ms note. Assert that the echo onset (output minus a render with mix 0) of arm B is within 15 ms of arm A. Today it is about 870 ms early. Add a component case in dsp/tests/unit/effects/spectral_delay_test.cpp: getSmoothedBaseDelayMs() returns to getBaseDelayMs() after setTimeMode(1), 200 blocks, setTimeMode(0), 200 blocks.

**Verification.** Round 1, confirmed: In Synced mode process() retargets baseDelaySmoother_ to the note length (dsp/include/krate/dsp/effects/spectral_delay.h:429-449), setTimeMode() only stores the mode (:679-681), and every frame reads that smoother in both modes (:1316). Processor::pushEffectsParams pushes setBaseDelayMs() only on a first push or when ID 1411 changes (plugins/seraphis/src/processor/processor.cpp:2310-2315), and the 1418 push calls setTimeMode() alone (:2364-2369), so a live sync-off leaves the synced target in place. My own run of the component at 44.1 kHz and 120 BPM: 1000 ms free reads 1000.0, sync on (note index 2) reads 46.9, sync off still reads 46.9 after 2000 blocks with getBaseDelayMs() = 1000.0, and only a new setBaseDelayMs() restores 1000.0. I found no comment or spec that intends this (the phase 10 spec row for 1418 only says setTimeMode), and I did not repeat the finding's 229 ms versus 1100 ms plugin-level reading. The effect is limited to a send that is in use (Delay Mix default 0) and it heals when Delay Time moves, on re-activation, and on a state or preset load, because pushAllSurfaces clears lastPushedFxValid_ (:3879); still, a visible toggle does nothing when switched off and the delay can be wrong by hundreds of ms.

#### SER-037 — Spectral Freeze that is already on when a preset or project loads captures silence and mutes the delay send

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `plugins/seraphis/src/processor/processor.cpp:2407-2414`

**Problem.** With ID 1430 stored as on, the state machine engages the send on the first cell, and freezeReady becomes true after 2 x 1024 samples (46 ms) of live bus, whether or not anything sounds. Before the first note that bus is silence, so an empty spectrum is captured. From then on the frozen send ignores its input.

**Consequence.** The factory preset Cinematic / Signal Lost (description: 'Spectral freeze over a saturated, inharmonic bed', delay mix 40 %) produces no frozen sound and no delay at all: its named effect is silent until the user switches the freeze off and on during a note. The same happens to every project saved with Spectral Freeze on, and after each re-activation by the host.

**Evidence.** 'const bool freezeReady = freezeOn && (fxSendState_ == FxSendState::Active) && fxLiveSamplesSinceEngage_ >= fxFreezePrimeSamples_;' counts samples, not signal. Measured with the shipped preset file (Dissolve macro 0, note C2 held): send return 5 to 20 s after the note is -200.0 dB when the preset had 1 s of idle time before the note and -111.5 dB with no idle time, against a dry bus of -28.7 dB. With the freeze switched on 10 s into the note instead, the return is -23.4 dB.

**Suggested fix.** plugins/seraphis/src/processor/processor.cpp and processor.h. In runSendStage(), while the send is Active, keep the peak of the live input of each reference cell (new member fxInputCellPeak_, moved to fxInputPrevCellPeak_ and cleared in onCell()). In pushEffectsParams() step 7, when freezeOn is true, the priming count is reached and the freeze is not yet pushed: if the last cell's peak is below a named floor (1e-3, -60 dBFS), set fxFreezeWaitsForSound_ = true and keep freezeReady false, so the send goes on as a normal delay. While that flag is set, let freezeReady become true once the cell peak is above the floor and no longer rises (last cell peak <= 1.05 x the one before), or 2 s after the floor was crossed. Clear the flag when the capture is pushed, when freezeOn is false and in setupProcessing() / setActive(false). A freeze pressed while sound is present captures at once as today. Every decision stays on cell ticks, so it remains independent of the block size.

**Failing test.** TEST_CASE "Seraphis_StoredSpectralFreezeCapturesTheFirstSound", plugins/seraphis/tests/integration/effects_chain_test.cpp: 44.1 kHz / 512, freeze on and delay mix 0.4 in the first block, 1 s without notes, then a note held for 4 s and released, 6 s more. Isolated return = pre-output tap minus the tap of a render with mix 0 and freeze off. Assert that its RMS in seconds 3 to 5 after the release is above -60 dBFS and within 2 dB of its RMS one second earlier. Today it is -200 dB. Add a second arm that loads Signal Lost.vstpreset through Processor::setState and makes the same non-silence check.

**Verification.** Round 1, confirmed: processor.cpp:3138-3163 engages the send as soon as 1430 is on, and :3192-3195 counts elapsed samples, not signal, so freezeReady (:2407-2411) goes true 2 x FFT size (:788, about 46 ms) after load even on a silent bus. spectral_delay.h:1347-1358 captures only on the off-to-on edge; once the crossfade is complete the output is the frozen magnitude alone (:1523-1533) and the delay lines are no longer written (:1492), so an empty capture mutes the whole send until the freeze is toggled; nothing re-captures on a note, and setActive(false) (:1180-1182) re-arms the same sequence. The comment at processor.cpp:2387-2400 and FR-023a of specs/seraphis-phase10-effects/spec.md:1003-1010 protect only an engage over an already sounding bus and name a silent frozen spectrum as the failure to avoid, so this is not a documented decision. The factory preset Signal Lost stores 1430 on with delay mix 0.40 (tools/seraphis_preset_defs.h:1158-1173), and the audit probe agrees: removing its delay changes nothing (0.00 dB, audit_audibility-inert.csv:134), while freeze off differs by 34 dB (audit_audibility-results.txt:281). The finding's own -200 / -111.5 / -23.4 dB send-return figures have no stored probe and I did not re-measure them; the dry sound is unaffected, and the scope is one factory preset plus every project saved with the freeze on.

#### SER-038 — Every re-prepare (offline bounce, sample-rate or block-size change) replaces edited spectra with the factory ones in the sound

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/seraphis/src/processor/processor.cpp:662-666`

**Problem.** setupProcessing re-seeds the audio thread's spectralSlots_ from the factory table by dropdown index. It ignores spectralSlotsAuthoring_, the message-thread copy that holds the user's partial, tilt and blend edits and the payloads a project or preset loaded. Once process() has consumed a handoff, nothing publishes those payloads again, so they are gone from the sound until the next edit or setState.

**Consequence.** A patch with edited partials plays its plain factory spectra after any setupProcessing without a following setState, such as a switch to offline processing or a sample-rate change. A bounce can then differ from playback. The editor and the saved state still hold the edited spectra, and the next edit of any slot brings all of them back at once as a sudden timbre change.

**Evidence.** processor.cpp:663-665 `const int stateId = morphParams_.slot[s].load(std::memory_order_relaxed); spectralSlots_[s] = factoryStates_[clampFactoryIndex(stateId)]; lastPushedSlotStateId_[s] = stateId;`. The only other runtime writers of spectralSlots_ are the dropdown path (:3383) and the handoff (:3793). Measured with the real Processor at 48 kHz, slot 0 partial 5 edited to amplitude 0.77: after one block the audio slot reads 0.7700; after setActive(false) / setActive(true) alone 0.7700; after setActive(false), setupProcessing (same rate, kOffline), setActive(true) and one block it reads 0.1306 (factory) while spectralAuthoringSlotForTest(0) still reads 0.7700; after an edit of slot 1 the audio slot 0 is 0.7700 again.

**Suggested fix.** processor.cpp, Processor::setupProcessing, step 3c: call `syncAuthoringMirrorFromDropdowns();` before the loop and, inside it, replace the factory copy with `spectralSlots_[s] = spectralSlotsAuthoring_[s];`. Keep `lastPushedSlotStateId_[s] = stateId;`. The audio thread is stopped here, so reading the mirror is legal. The mirror is seeded with the factory defaults in the constructor, overwritten by setState and follows the dropdowns through the sync, so setState before setupProcessing still gives the loaded payloads. A handoff that is still outstanding holds the same payloads and is consumed by the next process() as today. Correct the 3c comment.

**Failing test.** TEST_CASE "Seraphis_EditedSlots_SurviveReprepare" in plugins/seraphis/tests/integration/partial_edit_test.cpp: ProcessorFixture prepare(48000, 512), one block, sendEdit(*fx.proc, makeEdit(1, 0, 5, 6.0f, 0.77f)), one block, keep a copy `authored` of spectralSlotForTest(0) and REQUIRE it differs from makeFactoryState of the slot's default. For {48000 kOffline, 96000 kRealtime}: setActive(false), setupProcessing with that rate and mode, setActive(true), one block; CHECK statesEqual(spectralSlotForTest(0), authored) and statesEqual(spectralSlotForTest(0), spectralAuthoringSlotForTest(0)). Repeat with the edit loaded through getState / setState into a second fixture and one block before the re-prepare. Today amplitudes[5] reads 0.1306 instead of 0.77.

**Also reported as.** morph-entropy: A second setupProcessing() replaces edited spectral slots with the factory spectra, so an export sounds different from playback. setupProcessing() step 3c rebuilds all four live slots from factoryStates_[dropdown index]. A slot that was edited (partial ratio / amplitude, tilt, blend) or loaded as an authored payload from a project has no other source than spectralSlotsAuthoring_, and that array is not read here. The handoff that once delivered the payload is already consumed, so nothing delivers it again. The comment's claim that the atomics hold everything ('the two orders converge on the same result') is only true before the first process() call. Fix proposed there: plugins/seraphis/src/processor/processor.cpp, Processor::setupProcessing step 3c: seed from the authoring mirror, which setState(), the edit messages and the dropdowns already keep complete. Call syncAuthoringMirrorFromDropdowns() first (it re-seeds only a slot whose dropdown moved), then in the loop set spectralSlots_[s] = spectralSlotsAuthoring_[s] and keep lastPushedSlotStateId_[s] = morphParams_.slot[s]. setupProcessing() runs on the host's main thread with processing stopped, the same thread that owns the mirror, so no new synchronisation is needed. A handoff that is still pending is consumed by the next process() as before. Correct the step 3c comment.

**Verification.** Round 1, confirmed: Traced in source: plugins/seraphis/src/processor/processor.cpp:662-666 refills all four spectralSlots_ from factoryStates_[dropdown index] on every setupProcessing, and the handoff that delivered an edit or a loaded payload was cleared at its first consumption (:3791-3793), so the next applySpectralStates (:3716) pushes factory spectra; spectralSlotsAuthoring_, which still holds the payloads, is not read there, and only setState (:1957) or stageSlotEdit (:4020) publishes again. The 3c comment covers only setState before the first prepare, where the still pending handoff saves the payload; it does not document a loss on re-prepare, and specs/seraphis-phase11-ui/spec.md FR-043 (about :1438) says sample-rate and block-size changes must not invalidate any Phase 11 state, while its test (partial_edit_test.cpp:1047-1056) covers only pan and mask overrides. The path is normal: ivstaudioprocessor.h:141-143 requires setupProcessing for a realtime to offline switch, and auwrapper.mm:1825-1848 does it with no setState after it. Only patches with edited partials, tilt or blend are affected (factory presets use plain factory spectra), but for them the bounce has a different timbre from playback while the editor and the saved state still show the edit. The quoted 0.7700 / 0.1306 readings are not backed by a probe file in specs/seraphis-audit/probes, so they were not checked; the verdict rests on the code trace.

#### SER-F201 — Every preset load with another Seed redraws the phases of all sounding partials in one sample: a loud click on a held chord

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:719-724`

**Problem.** Processor::pushGlobalParams() (processor.cpp, `engine_->setSeed(seed)`) runs when a loaded state has another Seed index. It reaches HarmonicCloud::setSeed of all 16 voices, also the sounding ones. setSeed calls reseed(), and reseed() ends with redrawPhases(), which overwrites sinState_ and cosState_ of all 64 partials at once. noteOn() redraws phases only while the cloud is quiescent, for exactly this reason; setSeed has no such guard. The 42 factory presets use 16 different seeds, so almost every preset change does this. seraphis_voice.h:561-562 says 'callers seed before the first note': the code relies on a silent synth, but no VST3 host silences notes for setState. Turning the Seed control under a note takes the same path.

**Consequence.** Browsing presets over held notes clicks. The click is a full-band jump of up to 0.41 of full scale, 23 ms after the load (the plugin's latency), and no smoother downstream hides it.

**Evidence.** Code: `configuredSeed_ = seed; positionOverridden_.fill(false); reseed(); recalculatePan();` and, at the end of reseed(), `applyEnvelopeOffsetSpread(); redrawPhases();`. Measured with the real Processor at 48 kHz, 4-note chord held 8 s, then setState of a copy of A with only the seed field changed; largest second difference in the 50 ms after the load against the larger of the largest in the 1 s before and in 0.5 to 2 s after: Deep Well 9.4x (sample step 0.133 against 0.032), Paper Sky 17.2x (0.168), Blue Hour 4.2x, Warm Static 3.2x (step 0.407 against 0.129). Still there with Stereo Spread 0, Body Mix 0, Atmos Level 0, Spatial Depth 0 or Aether Mix 0, so the cloud is the source. All 41 neighbours in browser order, chord held: 22 loads exceed 1.5x; with the seed of A kept in B only 8 do. Deep Well to Iron Lung: 11.9x, with the seed kept 1.7x. With the change below built into a copy: Deep Well 0.9x, Paper Sky with Stereo Spread 0 0.8x (11.4x before); what is left at Stereo Spread 0.75 is the pan step already reported.

**Suggested fix.** harmonic_cloud.h: give reseed() a parameter, `void reseed(bool redraw = true) noexcept`, and make its last statement `if (redraw) { redrawPhases(); }`. In setSeed() call `reseed(isQuiescent());`. phaseRng_ is still seeded, so the next note from silence draws its phases from the new seed; reset() and prepare() keep the default and stay bit-identical. Do not defer the seed in SeraphisVoice instead: setSeed clears the partial pan overrides, and Processor::pushGlobalParams() puts them back directly after the call. Correct the comment at seraphis_voice.h:561-562. Run the HarmonicCloud tests and the Vorago tests, which use the same class.

**Failing test.** TEST_CASE("Seraphis_PresetLoad_SeedChangeUnderHeldChordDoesNotClick") in plugins/seraphis/tests/integration/preset_load_test.cpp: ProcessorFixture at 48 kHz, block 512. Load the Comp chunk of Drones/Deep Well.vstpreset with parseVstPreset (preset_test_support.h), render 1 s, hold notes 48, 55, 60, 64 for 8 s, then setState the same bytes with the int32 at byte offset 36 (Seed index) changed from 4 to 15, and render 2.2 s. Assert on preOutputTapLForTest / RForTest that the largest |x[n] - 2x[n-1] + x[n-2]| in the 50 ms after the load is below 2x the larger of the same maximum in the 1 s before and in 0.5 to 2 s after. Today 9.4x, with the fix 0.9x. Add a cloud test in dsp/tests/unit/systems/harmonic_cloud_test.cpp: setSeed while gated leaves the sine state of every partial unchanged.

**Verification.** Round 1, confirmed: processor.cpp:2196-2202 calls engine_->setSeed on any changed seed index, seraphis_engine.h:463-467 passes it to all 16 voices with no sounding check, and harmonic_cloud.h:719-722 -> :1267 -> :1202-1207 overwrites sinState_/cosState_ of all 64 partials, while noteOn (:654) and the spectral-target path take care not to. It is not a documented decision: specs/seraphis-phase7-voice-engine/spec.md:2053 defines re-seeding a sounding engine as 'takes effect on the next note'; the phase 9 exemption of kSeedId (spec.md:2127-2135) names only the morph scatter step and the reverb drift, not a phase jump. Reproduced with my own probe on the real Processor output (48 kHz, 4-note chord held 8 s, only the seed field changed, left channel, largest second difference in 50 ms after the load against before/after): 9 of 10 changes on Deep Well, Paper Sky, Blue Hour, Slow Snow and Vast read 2.5x to 18.7x, one 0.7x, and reloading the same state 0.7x to 0.9x; Deep Well to Iron Lung reads 8.1x, with the seed kept 1.5x. With reseed(isQuiescent()) in a copy, Deep Well and Vast fall to 0.7-0.8x and Deep Well to Iron Lung to 1.3x, which puts the cause in the phase redraw; Paper Sky, Blue Hour and Slow Snow keep 1.7x to 6.4x from other seed steps, so the proposed fix alone does not make every seed change clean. The 42 presets use 16 seeds and all 41 neighbours in file order differ in seed; the size depends on the preset (the hunter's own run shows 1.2x on Stone Circle).

#### SER-F202 — Loading a freeze preset while anything sounds freezes the OLD preset's sound: an endless drone that no key or note-off stops

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `plugins/seraphis/src/processor/processor.cpp:3861-3888`

**Problem.** pushAllSurfaces(PresetLoad) makes the three freeze flags of the new state take effect in the block after setState: Aether Freeze through applyAetherParams(), Atmos Freeze through pushGlobalParams(), Spectral Freeze after 43 ms of live bus in pushEffectsParams(). Nothing separates the sound of the old preset from that of the new one, so the reverb loop, the voices' atmosphere layers and the send each capture the old chord or its tail and hold it without end. This is the other side of the reported empty-freeze cases (SER-028, SER-037), and the fixes proposed there do not cover it: both capture at once when the reverb or send has already been fed.

**Consequence.** Going to Event Horizon, Vast, Ghost Choir or Signal Lost while a chord or tail sounds leaves that chord of the previous preset droning for ever with all keys up, at -23 to -34 dBFS, in Event Horizon and Vast louder than the notes of the new preset. All Notes Off does nothing (SER-094). The preset sounds different each time, depending on what was played before it, and the only way out is to switch the Freeze button off or load again.

**Evidence.** Code: `lastPushedFreezeValid_ = false;`, `++aetherParamGeneration_;`, then `reverb.setFreeze(p.freeze.load(kRelaxed));` and `engine_->setAtmosphereFreeze(freeze);` with no condition. Measured at 48 kHz: chord held 8 s on A, B loaded, keys released 0.5 s later, level 20 s after that with no key down: Warm Static to Event Horizon -23.4 dBFS, Angelic Drift to Ghost Choir -26.6, Restless to Signal Lost -29.4; 10 s after: Blue Hour to Vast -33.5. Same procedure with B loaded from the start: silence (-180), -61.4, silence, silence. A new note in Event Horizon reaches -38 dBFS, 15 dB below the drone. Single parameter, copy of Blue Hour with only that freeze on: Aether -34.9, Atmos (Freeze Mix 0.7) -28.4, Spectral (send 0.4) -30.5 dBFS after 10 s. Load 2 s after the keys were released, tail only: Warm Static to Event Horizon holds -45 dBFS for the whole 10 s.

**Suggested fix.** processor.h/.cpp, together with the fixes of SER-028 and SER-037. Add audio-thread members `bool freezeLoadHold_ = false;` and `std::uint32_t freezeFedCells_ = 0;`. (1) In pushAllSurfaces(), for scope PresetLoad only: if any of the three freeze flags is on, set freezeLoadHold_ = true and freezeFedCells_ = 0, and call reverb_->silence() (non-latching: fades 20 ms, clears, resumes). (2) While freezeLoadHold_ is true all three effective freezes are off: call reverb_->setFreeze(aetherFreeze && !freezeLoadHold_) from the Processor instead of applyAetherParams(); in pushGlobalParams() use `freeze && !freezeLoadHold_`; in pushEffectsParams() step 7 AND the same term into freezeReady. This also thaws what the old preset had frozen. (3) Start counting 64-sample engine cells at the first note-on after the load (onEvent / dispatchEvent) in which the voice bus peak is above 1e-3; after 2 s of such cells clear freezeLoadHold_ and mark the three pushes dirty. (4) A Freeze parameter change that arrives from the host or editor after the load clears the hold at once, so that a pressed button captures as today. Keep the count on the absolute cell grid so that the block size does not matter.

**Failing test.** TEST_CASE("Seraphis_PresetLoad_FreezePresetDoesNotCaptureThePreviousPreset") in plugins/seraphis/tests/integration/preset_load_test.cpp: for each pair Warm Static to Event Horizon, Blue Hour to Vast, Angelic Drift to Ghost Choir, Restless to Signal Lost: load A, hold 48, 55, 60, 64 for 8 s, setState B, note-offs 0.5 s later, render 12 s without notes; assert the RMS of the last 100 ms is below -55 dBFS (today about -23 to -34 dBFS). Second section: after that, hold note 60 for 4 s, release, render 4 s and assert that the output still sounds (above -60 dBFS), so that the freeze of the new preset does engage.

**Verification.** Round 1, confirmed: setState only stores the values and raises the push request (processor.cpp:1960-1971); the next process() runs pushAllSurfaces(PresetLoad) (:1381-1382, :3861-3888), which resets neither the reverb, the voices nor the send, and the three freeze flags then act on whatever they hold: ungated setFreeze (seraphis_engine_config.h:138), setAtmosphereFreeze on change (processor.cpp:2214-2219, seraphis_engine.h:660-664, 1190-1203), and the spectral freeze after a prime window that counts samples only (processor.cpp:2407-2411). I found no comment or spec that accepts holding the previous preset's sound; MANUAL.md:507 describes freeze as something the player engages on a held chord. I rebuilt the hunter's probe from its source and rendered longer waits (48 kHz, block 512, chord on A for 8 s, load B, keys up 0.5 s later): Warm Static to Event Horizon still holds -23.5 dBFS after 60 s without keys, and after 40 s Blue Hour to Vast holds -33.7, Angelic Drift to Ghost Choir -26.6 and Restless to Signal Lost -29.4, against -180, -180, -60.7 and -180 dBFS when B was loaded from the start. A new note in a fresh Event Horizon reaches only about -36 to -40 dBFS, so the drone masks it. The scope is the four factory presets with a freeze on plus user presets saved that way, and the drone ends when Freeze is switched off, a preset without freeze is loaded or the host deactivates the plugin; the probe is not stored in specs/seraphis-audit/probes, and I did not re-render the tail-only and single-parameter figures.

### Medium

#### SER-004 — Decay is not honoured below about 400 Hz: 60 s gives 6 s at 110 Hz

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:1853-1857`

**Problem.** The DC blocker inside every delay line has its corner at about 40 Hz (R = 1 - 250/sr), is first order, and is passed once per round trip. It costs 0.5 dB per pass at 110 Hz and about 30 passes per second happen at the default size. The header admits a deviation but states T60(110 Hz) = 23 s and T60(220 Hz) = 36 s for a 60 s decay; that is the value for one large size. At the default size and smaller it is far worse.

**Consequence.** The fundamentals of most notes below middle C die in a few seconds however long Decay is set, and the tail turns thin. Above about 10 s the knob has almost no effect on bass and low mids. The smaller the Size, the worse.

**Evidence.** Code: `dcBlockR_ = 1.0f - (250.0f / static_cast<float>(sampleRate_));` applied by `chanOut_[i] = crossfade(dcBlock(i, damped), damped, freezeRamp);`. Measured T60 at 48 kHz with damping 0, all motion and sends 0. Decay 60 s, size 0.5: 65 Hz 7.4 s, 110 Hz 6.2 s, 220 Hz 15.3 s, 440 Hz 33.4 s, 1 kHz 50.4 s, 4 kHz 63.1 s. Decay 60 s, size 0: 220 Hz 5.8 s. Decay 10 s, size 0.5: 110 Hz 4.1 s. Default decay 4 s, size 0.5: 65 Hz 1.7 s, 110 Hz 2.4 s, 220 Hz 3.4 s, 1 kHz 4.0 s.

**Suggested fix.** aether_reverb.h: split the two jobs of the blocker. (1) In the delay lines only DC must be stopped: lower the in-loop corner to about 2 Hz (R = 1 - 12.5/sr, same (1+R)/2 gain). (2) The header's reason for 40 Hz is the unshifted content below the grain rate that returns through the shimmer legs: put a second-order highpass at 60 Hz on the signal that feeds the two shifters (tapSumScratch_), or on octRet and fifthRet, so that the shimmer path has no gain below the grain rate. Give the filter its own state, clear it in reset(), clearScalarLoopState() and runClearStage. Re-measure the shimmer stability tests (sends 1, decay 60, damping 0, sizes 0 / 0.5 / 1). The Jot gains need no change.

**Failing test.** TEST_CASE "AetherReverb_DecayHonouredInTheLowRegister" in dsp/tests/unit/effects/aether_reverb_test.cpp: damping 0, mod depth, breath and tide 0, sends 0, decay 20 s, sizes 0.25 / 0.5 / 0.9; feed 2 s of a noise band around 110 Hz and around 220 Hz, fit T60 from the band level between 1 s and 7 s after the end; assert 20 s +/- 20 %. Today 110 Hz at size 0.5 gives about 5 s.

**Verification.** Round 1, confirmed: Every delay line passes the 39.8 Hz first-order highpass once per round trip (aether_reverb.h:1853-1857, 4362-4365, 4708), and the Jot gain at :3444 does not compensate for it. My own calculation from kRefDelays8 (:1705) at size 0.5 gives T60 at 110 / 220 / 440 Hz of 5.4 / 16.5 / 36 s for Decay 60 and 2.4 / 3.4 / 3.8 s for the default 4 s, which matches the finding; the probe agrees (audit_accuracy-D1_decay15.csv, size 0.5: 8.2 s in the 125 Hz band, 10.6 s at 250 Hz). The tilt is a documented decision (:181-217, spec phase 6 FR-016: the blocker holds the sub-grain shimmer loop down), but the quoted 36 s / 23 s belong to the maximum size (sum of lines 81712 = 4 x the reference table, :201), and the stability reason does not apply at the default shimmer sends of 0 (aether_params.h:59-60). Medium, not high: at the default decay only the register below about 150 Hz is clearly short (110 Hz 40 %, 220 Hz 15 %), the large errors need long decays, and 'almost no effect above 10 s' holds near 65-110 Hz only, since 220 Hz still goes from 6.9 to 16.5 s. Several factory presets do store 10 to 30 s (seraphis_preset_defs.h:592, 619, 676, 941), so it is reached in real use.

#### SER-005 — Delay lengths step once per 64 samples: a 750 Hz staircase on every moving tail, already fixed for Vorago but left off here

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `plugins/seraphis/src/engine/seraphis_engine_config.h:71-90`

**Problem.** makeSeraphisReverbConfig() leaves glideGeometryPerSample at its default false, so AetherReverb moves every read pointer in one jump at each control chunk while breath, drift or the Size control moves it. The header itself calls it a 750 Hz buzz and measured 441 click detections in a 32 s render. Vorago turns the option on.

**Consequence.** The reverb tail carries inharmonic buzz around each partial whenever size breathing or line modulation runs, and that is always on the default patch. It is clearest on pure, slow sounds, which are this instrument's core.

**Evidence.** PrepareConfig: `bool glideGeometryPerSample = false;`, never set in makeSeraphisReverbConfig(). Measured at the shipped reverb defaults with mix 1 and a steady 440 Hz sine, energy more than 250 Hz away from the tone: mean -38.8 dB, worst -31.0 dB; with glideGeometryPerSample = true: mean -58.8 dB, worst -44.3 dB. With size 0.95: mean -56.5 dB against -78.0 dB. With all motion at 0: -115 dB in both cases.

**Suggested fix.** seraphis_engine_config.h, makeSeraphisReverbConfig(): add `cfg.glideGeometryPerSample = true;`. Nothing else is needed for the delay lines. The reference fingerprints of Seraphis change and must be refreshed. Mirror the value in tests/test_helpers/seraphis_chain.h if it builds its own config.

**Failing test.** TEST_CASE "Seraphis_ReverbTail_HasNoControlRateStaircase" in plugins/seraphis/tests/unit/ (new case in the file that tests seraphis_engine_config.h): prepare an AetherReverb with makeSeraphisReverbConfig(2048) at 48 kHz, mix 1, other controls default; feed 30 s of 440 Hz; over windows of 65536 samples from 4 s to 28 s compute the energy more than 250 Hz away from 440 Hz relative to the total (window: squared Hann); assert the mean is below -50 dB. Today it is -38.8 dB.

**Verification.** Round 1, confirmed: processor.cpp:631 prepares the reverb with makeSeraphisReverbConfig (seraphis_engine_config.h:68-88), which never sets glideGeometryPerSample; the default is false (aether_reverb.h:1734), so snapshotBlockScalars (:3570-3580) gives both glide endpoints the same value and renderSlice reads a length that jumps once per 64 samples. The flag being off is a documented deferral (aether_reverb.h:1729-1733, vorago-phase9 spec FR-049: 'its own decision, for its own phase'), not a claim that the sound is right, so it does not refute the defect. My own probe (48 kHz, 440 Hz sine, mix 1, other reverb defaults) reproduces the numbers: energy more than 250 Hz away is mean -37.8 dB / worst -31.0 dB off against -58.6 / -41.2 dB on, and the size breath causes nearly all of it (-77.4 dB with breath 0). The impact is overstated: those figures are for mix 1, while at the shipped mix 0.35 (aether_params.h:50) with the dry sound present it is mean -56.2 / worst -45.9 dB for 440 Hz and -57.6 / -49.7 dB for a four-sine chord, and the 441 detections were measured at Vorago's Size 0.75 / breath 0.5, not at Seraphis defaults. It becomes clearly relevant on wet settings, in the bare tail after the dry sound ends, and with more breath (breath 0.5 at mix 0.35: mean -43.7 dB); for high tones the legitimate Doppler spread dominates and the glide gains only about 4 dB at 1760 Hz, hence medium.

#### SER-007 — Shimmer Octave and Fifth are practically inaudible above about 200 Hz, even at 100 %

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:1567-1573`

**Problem.** The return of both shimmer legs runs through a one-pole lowpass at 120 Hz with a floor of 0. The wanted octave of a 440 Hz note is at 880 Hz and loses 17 dB there before it enters the loop, and 6 dB more per octave above. The corner was lowered to stop aliasing build-up at 16 kHz inside the loop, and no other path brings the shimmer out.

**Consequence.** The two Shimmer controls, and the shimmer part of the Bloom macro, do nothing that a player can hear for middle and high notes. What they add is low and dull, the opposite of a shimmer.

**Evidence.** Code: `static constexpr float kReturnShelfCornerHz = 120.0f; static constexpr float kReturnShelfHfGain = 0.0f;`. Measured octave send 1.0, steady sine, motion 0, default decay 4 s, level of the band 2f +/- 30 % against the fundamental in the wet signal: 110 Hz -20.4 dB, 220 Hz -17.9 dB, 440 Hz -25.8 dB, 880 Hz -38.5 dB, 1760 Hz -35.8 dB. The total wet level at 440 Hz changes by 0.1 dB between send 0 and send 1. At decay 20 s the 440 Hz figure is still -25.8 dB.

**Suggested fix.** aether_reverb.h: keep the 120 Hz return inside the loop (it holds the cascade down) and add an OUT-OF-LOOP return, as the bloom already has with kBloomEmphasisGain. In renderSlice step 6 add to wetScratchL_/wetScratchR_: unfreeze * shimmerSend * kShimmerEmphasisGain * lowpass(shimmerOut[chunkIdx]), octave slightly left and fifth slightly right, with a one-pole at 6 kHz and its own state. To keep the aliasing of the linear-interpolation shifter out of it, lowpass the shifter input (tapSumScratch_) at min(8 kHz, 0.2 * sr) with a second-order filter. Set kShimmerEmphasisGain by measurement so that send 1 puts the octave at -6 dB below the fundamental at 440 Hz. It writes to the wet bus only, so it cannot make the loop unstable. Clear the new states in reset() and clearScalarLoopState().

**Failing test.** TEST_CASE "AetherReverb_ShimmerOctaveIsAudibleAcrossTheKeyboard" in dsp/tests/unit/effects/aether_reverb_test.cpp: mix 1, breath, tide and mod depth 0, decay 4 s, octave send 1; steady sine at 220, 440 and 880 Hz; after 20 s measure the band 2f +/- 30 % against the band f +/- 30 %; assert at least -12 dB at all three. Today: -17.9, -25.8 and -38.5 dB.

**Verification.** Round 1, confirmed: Both shimmer legs pass the one-pole at 120 Hz with floor 0 (aether_reverb.h:1567-1573, :4776-4779) and only enter the loop through the channel masks (:4818-4822); unlike the bloom (:4755-4757) there is no out-of-loop return. My own AetherReverb render (48 kHz, mix 1, decay 4 s, motion 0, damping 0, send 1, mono sum, steady sine) gives the octave against the fundamental at -19.5 / -31.7 / -31.4 / -38.8 dB for 220 / 440 / 880 / 1760 Hz and the fifth at -21.7 / -23.9 / -19.2 / -35.7 dB; with a 1/h harmonic input both sends at 1 move the 2f band by only 0.0 to 0.2 dB while the note is held. The claim 'nothing a player can hear' is too strong: 2 to 3 s after the input stops the octave is at -10.5 dB (220 Hz) and -14.4 dB (440 Hz) and the fifth at -0.4 and -3.4 dB, though that tail is itself about 41 to 43 dB below the held level, and audit_audibility-params.csv shows a band change of about 4.7 dB for each control. The 120 Hz / 0 choice is a documented, measured stability decision (aether_reverb.h:100-178, phase 6 compliance.md T008), but its acceptance test SC-016 uses only a 220 Hz sine, decay 20 s and the tail, so the weak result for held and higher notes was not recorded as accepted. Medium, not high: the two sends default to 0 (aether_params.h:59-60), nothing is unsafe, and the effect is weak rather than absent.

#### SER-009 — With Freeze already on, a new note freezes its first 43 ms, which is the near-silent start of the attack

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1190-1203`

**Problem.** The per-chunk retry captures a voice as soon as its ring holds 2048 samples, whatever the envelope is doing. With the default 2 s attack the voice is then about 2 % up, and the captured block is held for the rest of the note.

**Consequence.** Playing with Freeze on gives an almost silent atmosphere on every new note, while pressing Freeze later on the same note gives the full layer. Ghost Choir is stored with Freeze on, so its frozen bed is some 25 dB too low on all its notes.

**Evidence.** seraphis_engine.h:1197-1200 `if (voices_[v].isFreezeCaptured()) { ... } else { voices_[v].captureFreeze(); }`; atmosphere_engine.h:1031 `if (need == 0 || capture_.getAvailableSamples() < need) return;`. Measured at the atmosphere output of one default voice, freeze mix 1, 7 to 10 s into the run: -57.1 dB with Freeze on before the note, -30.9 dB with Freeze pressed at 6 s.

**Suggested fix.** seraphis_voice.h: add `bool isPastOnset() const noexcept`: Standard mode true when mse_.getCurrentStage() > 0 or mse_.isReleasing(); Growth mode true when growth_.getCurrentValue() >= 0.9f or the voice is releasing. seraphis_engine.h, runPreRenderControlStep step 2: in the else branch call captureFreeze() only when voices_[v].isPastOnset(), else leave the pending bit set and move the cursor on. Until the capture exists the voice's freeze leg is silent, so in AtmosphereEngine::finishChunk use mix 0 while nothing is captured (ramped through freezeMixRamp_: target = isFreezeCaptured() ? freezeMix_ : 0), so that the live grains are heard until the freeze takes over.

**Failing test.** SeraphisEngine_FreezeLatchedBeforeTheNoteHoldsTheSustain, dsp/tests/unit/systems/seraphis_engine_test.cpp: two engines, same seed, default voice parameters, freeze mix 1, note 57 at 0.1 s; one has setAtmosphereFreeze(true) at 0 s, the other at 6 s. Isolate the atmosphere as the difference between a render with atmosphere level 1 and one with level 0. Assert that the RMS of 7 to 10 s differs by less than 9 dB (today about 24 to 26 dB).

**Verification.** Round 1, confirmed: With the latch on, seraphis_engine.h:1190-1203 calls captureFreeze() every chunk and atmosphere_engine.h:1031 only asks for one full window, so the capture lands 49 ms after the note and is then held; the ring is fed by the post-body signal, which is gated by the voice envelope (seraphis_voice.h:1081-1111). Re-measured on the real engine at 48 kHz (note 57, default envelope, atmosphere isolated by difference, 7 to 10 s): freeze mix 1 gives -67.5 dB with Freeze on before the note against -36.9 to -43.9 dB when pressed 0.9 to 5.9 s into it. With Ghost Choir's own values (Chamber, body mix 0.55, atmosphere 0.80, freeze mix 0.70; seraphis_preset_defs.h:869-873) the whole layer is -47.9 dB against -29.6 to -32.2 dB, and the frozen part alone about 31 dB too low, so the finding's 25 dB is the right order. specs/seraphis-phase7-voice-engine/spec.md:878-885 does prescribe the capture as soon as the ring has filled, but only to cover late and stolen voices; it never mentions or accepts the near-silent result. Medium and not high: Freeze is off and Freeze Mix is 0 by default (atmosphere_params.h:69, :77), one factory preset uses it, and the dry voice is unaffected.

#### SER-010 — Freeze switched off while its mix is 0 never completes the release; the next Freeze then plays 11 ms and goes silent

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:1045-1059`

**Problem.** releaseFreeze() only arms the oscillator's one-hop fade, and the fade runs in processBlock(). At a settled mix of 0, the default, renderFreezeChunk() skips processBlock(), and a finished voice renders nothing. isFrozen() therefore stays true with the release still armed. The next setAtmosphereFreeze(true) sees isFreezeCaptured() true, clears the pending bit and captures nothing. As soon as the mix is raised the old fade runs out in 512 samples and the oscillator stops.

**Consequence.** Freeze on, off, on again, then raising Freeze Mix silences the whole atmosphere (the grains are faded out by the mix, the freeze leg is empty) until Freeze is toggled once more. Freeze Mix is 0 by default, so this is the natural first thing to try.

**Evidence.** atmosphere_engine.h:1050 `osc.unfreeze();`, :1058 `return freezeEnabled_ && freezeOsc_[0].isFrozen();`, :2733-2735 `if (settledDry) { std::fill_n(freezeL_...` with no processBlock; spectral_freeze_oscillator.h unfreeze() sets only `unfreezing_ = true; unfadeSamplesRemaining_ = hopSize_;`; seraphis_engine.h:1197 `if (voices_[v].isFreezeCaptured()) freezePending_ &= ~voiceBit(v);`. Measured: 5 s after releaseFreeze() at mix 0 isFreezeCaptured() is still true. Engine run with Freeze on at 4 s, off at 5 s, on at 7 s, mix 1 at 8 s: the voice's atmosphere is -36 dB at 7 to 8 s and -144 dB at 9 to 12 s.

**Suggested fix.** atmosphere_engine.h: add `bool freezeReleasing_ = false;`. captureFreeze(): set it false after the two freeze() calls. releaseFreeze(): set it true when freezeOsc_[0].isFrozen(). reset(): false. isFreezeCaptured(): `return freezeEnabled_ && freezeOsc_[0].isFrozen() && !freezeReleasing_;`. The engine's retry then captures again after an off / on pair, and freeze() itself clears the oscillator's pending fade.

**Failing test.** AtmosphereEngine_FreezeReleasedAtZeroMixCanBeCapturedAgain, dsp/tests/unit/systems/atmosphere_engine_test.cpp: render 2 s of a harmonic tone at freeze mix 0, captureFreeze(), 1 s, releaseFreeze(), 1 s, REQUIRE_FALSE(isFreezeCaptured()); captureFreeze(), setFreezeMix(1), render 1.5 s, and assert that the last second is above -40 dB RMS. Add an engine case with setAtmosphereFreeze on / off / on at mix 0, then mix 1, that asserts the same.

**Verification.** Round 1, confirmed: releaseFreeze() only arms the fade (spectral_freeze_oscillator.h:334-339), and frozen_ is cleared only inside processBlock() (:385-395), which renderFreezeChunk() skips at a settled mix of 0 (atmosphere_engine.h:2732-2741). The retry in seraphis_engine.h:1197-1198 then sees isFreezeCaptured() still true and drops the pending bit without a capture; nothing in the processor path (processor.cpp:2214-2219) guards it, and no spec accepts it: seraphis_voice_test.cpp:1447-1450 only opens the mix first to avoid the trap. Reproduced on the real engine (48 kHz, note 48, default voice parameters, freeze on / off / on at mix 0, then mix 1): the voice still reads captured 2 s after the release, reads not captured 1 s after the mix is raised with the latch on, and its atmosphere layer is exactly zero against -42.1 dB for a single freeze. Medium, not high: it needs an off / on pair while Freeze Mix is 0 (where Freeze is inaudible anyway), one more toggle with the mix up repairs it, and only the atmosphere layer is lost; in the default patch that layer is about 14 dB below the whole voice, so the total changes by only 0.2 dB.

#### SER-014 — Turning Resonator Bypass off under a held note bursts out 18 to 24 dB louder than before

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3568-3614`

**Problem.** While the bypass is engaged the engine is not advanced, so enginePeakAccum_ stays 0 (engineMixed = engineGain * engineOut with engineGain 0). updateExcitationComp() has no hold condition for that: with the input still present every window reads a coupling of 0, couplingEnv_ decays towards its 1e-7 floor with the 2 s release, and compTarget = gainBound * ... / coupling grows until excitationComp_ sits at its ceiling of 1024. When the bypass is released the engine is driven with that gain.

**Consequence.** Comparing the sound with and without the resonator while holding a note, or automating the bypass: after 4 s or more of bypass the body returns with a peak of 0.9 to 2.0 per voice instead of about 0.1 to 0.2 and stays too loud for over 2 s. Even 1 s of bypass is audible.

**Evidence.** Code: `enginePeak = std::max(enginePeak, std::fabs(engineMixed));` (4052) and the only holds `if (rmsGain_ >= kMaxRmsGain) return;`, drive, `if (!(coupling > kEnginePeakFloor)) return;` (3765-3774). Held C4, bypass for 10 s, then off; rms / peak before, and in the first 0.5 s after: Glass -27.7 dB / 0.073, then -3.7 dB / 1.43; Strings -24.3 / 0.14, then -6.2 / 1.16; Chamber -23.6 / 0.21, then -4.1 / 1.98 with 113 hits of the +/-2.0 clamp; Ice -26.3 / 0.08, then -3.8 / 1.30. After 4 s of bypass: Glass -10.3 dB / 0.90.

**Suggested fix.** updateExcitationComp(), straight after the !agcEnabled_ branch: `if (resonatorBypass_ || bypassPos_ > 0.0f) { enginePeakAccum_ = 0.0f; engineInEnv_ = 0.0f; estInputLag_ = 0.0f; restartEstimatorWindow(); return; }`, so that excitationComp_ is held for the whole bypass and the engine counts as uncharged afterwards (it was silenced). Set the charging latch of the held-note fix there too. Tried in a scratch copy with both parts: after 10 s of bypass the first 0.5 s peak is 0.46 to 0.53 (this window still contains the end of the much louder direct path), and 1-2 s after it Glass reads -25.7 dB, Strings -23.9, Chamber -22.2, no clamp hits.

**Failing test.** TEST_CASE("ContinuousBody_BypassHoldsExcitationEstimate", "[systems][continuous_body]") in dsp/tests/unit/systems/continuous_body_test.cpp: for the 5 Seraphis materials feed a steady harmonic input at C4 for 6 s, setResonatorBypass(true) for 10 s, then false. Assert that getExcitationComp() just before the release is within 1 dB of its value before the bypass, and that the peak from 50 ms to 1 s after the release is no more than 6 dB above the peak of the 2 s before the bypass (today about +25 dB for Glass).

**Verification.** Round 1, confirmed: With the bypass engaged renderSub sets engineGain to 0 and skips the engines (continuous_body.h:3985-3994), so enginePeakAccum_ stays 0 (4043-4055), while controlStep still calls updateExcitationComp (4357); none of its holds (3759-3774) tests the bypass, so couplingEnv_ decays with the 2 s release (460, 3681-3685) and the estimate climbs to the 1024 ceiling, and setResonatorBypass(false) (1650-1680) does not reset it. No comment or spec clause (phase 4 FR-063, FR-033a) declares this intended. Own run of SeraphisEngine at its defaults (44.1 kHz, before the plugin's output stage, C4, velocity 100), 10 s of bypass: excitationComp Glass 76 to 1021, Strings 14 to 999, Chamber 74 to 1024; rms 0.05-0.5 s after the release against the second before the bypass: Glass +17 dB, Strings +19, Chamber +15, Ice +15, Metal Plate +12; a 4-note chord peaks at 1.6 to 1.8 (Metal Plate 0.65), against 0.2 to 0.35 before. After 4 s of bypass the single note is still +12 to +14 dB up, after 1 s the estimate is only about 2 to 3 dB up. Medium rather than high: it needs a non-default toggle held for several seconds under a sounding note, the direct path heard during the bypass is itself 6 to 11 dB louder than the body so the step at the release is only about 0 to +9 dB, most of the excess is gone after 2 to 4 s, and the limiter bounds the plugin output.

#### SER-016 — The level normalizer counts partials above Nyquist, so bright sounds lose 5 to 30 dB up the keyboard

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1834-1845`

**Problem.** currentNormGainTarget sums a_i^2 over all active partials, including those the anti-alias fade has silenced because their frequency lies between 0.8 Nyquist and above. Their share of the energy is subtracted from the audible partials through the common gain, and nothing gives it back.

**Consequence.** Loudness falls with pitch, more with a higher Richness, Tilt or Inharmonicity (the Bloom macro raises the first two together). At the default cloud settings the Shimmer and Breath spectra lose 5 to 7 dB by C7; at Richness 1 and Tilt +6 dB/oct the spectra with strong upper partials (Glass, Breath, Hollow, Metal, Shimmer, and the cloud without a target) are 14 to 20 dB quieter at C7 than at C3.

**Evidence.** harmonic_cloud.h:1836-1838 `for (int i = 0; i < activeCount_; ++i) { const float a = baseAmplitude_[...]; sumSquares += a * a; }`, no use of the fade that updateAntiAliasGain applies. Measured at 48 kHz, L+R power in dB at 130.8 / 1046.5 / 2093 / 3951 Hz: Richness 0.6, B 0.03, gravity 0.2, tilt 0: Shimmer -5.7 / -10.7 / -12.4 / -19.0, Breath -5.8 / -6.8 / -11.2 / -13.6. Richness 1, B 0, tilt +6: no target -6.5 / -16.3 / -21.2 / -28.0, Breath -6.5 / -19.3 / -26.2 / -37.3, Glass -6.8 / -17.8 / -21.2 / -29.6. With the fix below in a scratch copy, every one of these readings lies between -4.6 and -8.0 dB.

**Suggested fix.** harmonic_cloud.h, HarmonicCloud::currentNormGainTarget: weight each partial by its anti-alias fade at the undrifted frequency: `const float fade = std::clamp((nyquist_ - frequencyHz_[i]) * invFadeRange_, 0.0f, 1.0f); const float a = baseAmplitude_[i] * fade;`. No other call site is needed: a frequency recompute already calls markAmpDirty(), and reset() and noteOn() recompute frequencies before amplitudes. Use frequencyHz_ and not the detuned frequency, so drift does not modulate the gain. kMaxNormGain stays as the ceiling.

**Failing test.** TEST_CASE "HarmonicCloud_LevelIsSteadyAcrossTheKeyboard" in dsp/tests/unit/systems/harmonic_cloud_spectral_test.cpp: 48 kHz, drift 0, mutation 0, attack 0.05 s, factory states Breath and Shimmer as spectral target (for the unused slots a rising ratio and amplitude 0), settings {Richness 0.6, B 0.03, gravity 0.2, tilt 0} and {Richness 1, B 0, gravity 0, tilt +6}; render 1.2 s at 130.8, 1046.5 and 2093 Hz, measure 10*log10(mean(L^2 + R^2)) from 0.2 s on, assert that each note is within 3 dB of the 130.8 Hz reading. Today the differences reach 6.7 dB (first setting) and 19.9 dB (second).

**Verification.** Round 1, confirmed: harmonic_cloud.h:1834-1845 sums baseAmplitude_ over every active partial, while updateAntiAliasGain (:1609-1624) fades partials from 0.8 Nyquist to zero at Nyquist, and the kernel applies that gain after the normalizer (:938-943); seraphis_voice.h:1066 feeds the morph spectra into this path and I found no makeup gain in the cloud or the voice. My own cloud-only render at 48 kHz reproduces the cited numbers I compared: at Richness 0.6, B 0.03, gravity 0.2, tilt 0, Shimmer reads -5.7 / -10.7 / -12.4 dB and Breath -5.8 / -6.8 / -11.2 dB at 131 / 1047 / 2093 Hz, and at Richness 1, tilt +6 the cloud without a target reads -6.5 / -16.3 / -21.2 dB. FR-017 (phase 2 spec.md:297-312) pins the sum over a_i, so the code follows its spec, but it excludes only mutation, drift and envelope and never mentions or accepts the energy lost to the FR-015 fade, so a fix needs a spec change. I rate it medium because the default patch (Sine Stack and Glass, seraphis_voice.h:290-291) loses only 0.7 to 1.8 dB between C3 and C7 and most spectra stay within 2 dB up to C6 at the default cloud settings. The large losses need Shimmer or Breath on high keys, or a strong Bloom (up to tilt +9 and Richness 1, seraphis_macro_matrix.h:273-284), where at tilt +6 the no-target cloud, Glass, Breath, Hollow, Metal and Shimmer lose about 4 to 6 dB at C5 and 9 to 13 dB at C6.

#### SER-029 — FX Saturation and Soft Limit do nothing audible at any setting: the tape stage runs at 0 dB drive

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:253`

**Problem.** prepare() fixes the drive of both TapeSaturators at kOutputDriveDb = 0 dB, and setOutputSaturation() changes only the blend between the straight signal and tanh(x). At the levels the plugin really delivers (single notes -38 to -18 dBFS K level, triads 50 ms RMS at most -11.2 dBFS) tanh(x) is almost x, so blending it in changes nothing. Soft Limit (ID 2) only switches that amount to 0, so it is equally silent.

**Consequence.** Two visible controls are dead in normal use. Four factory presets are built and described around saturation (Warm Static 50 %, Tectonic 70 %, Rust Bloom 65 %, Signal Lost 60 %) and sound the same without it.

**Evidence.** Code: 'static constexpr float kOutputDriveDb = 0.0f;' with 'satL_.setDrive(kOutputDriveDb);'. Measured with a six-note chord and Master Gain at maximum: Saturation 0 to 100 % changes the fine spectrum by 0.11 dB at most (seed-to-seed 3.57 dB), level 0.00 dB. Setting Saturation back to default in the four presets changes 0.01 to 0.05 dB. Own check of TapeSaturator alone at 48 kHz, 220 Hz sine, drive 0 dB, saturation 100 %: amplitude 0.1 gives -0.025 dB and 0.08 % THD, 0.5 gives -0.52 dB and 2.0 %. With 12 dB drive the same amplitude 0.1 gives 1.3 % and 0.5 gives 17 %.

**Suggested fix.** Let the amount raise the drive, with the gain made up after the tape stage, as VoragoEngine::setOutputDriveDb() and its processOutputStage() already do (vorago_engine.h:1242-1264: +d dB into the saturators, -d dB after them through a 5 ms per-sample makeup smoother, skipped at 0). In seraphis_engine.h add the same makeup smoother and apply it in processOutputStage() between the saturators and the limiter. In setOutputSaturation(amount) also set driveDb = 18 * max(0, (amount - kOutputSaturation) / (1 - kOutputSaturation)), so 0 to 15 % (the default) stays at 0 dB and default renders stay bit-equal. Re-measure the level of the four presets afterwards.

**Failing test.** TEST_CASE("SeraphisEngine_OutputSaturationIsAudibleAtPlayingLevel") in dsp/tests/unit/systems/seraphis_engine_test.cpp: prepared engine at 48 kHz, 1 s of a 220 Hz sine of amplitude 0.1 on both channels through processOutputStage() with setOutputSaturation(1). Assert that the THD of the last 0.5 s is at least 1 % (today 0.08 %) and that the level is within 3 dB of a render with saturation 0. Second arm: with the default 0.15 the output stays bit-equal to a reference stage with drive 0 dB.

**Verification.** Round 1, confirmed: seraphis_engine.h:253 and :338-339 fix the drive at 0 dB, setOutputSaturation (:675-678) moves only the linear/tanh blend (tape_saturator.h:422-426), and processor.cpp:2259-2263 makes Soft Limit a gate that sends 0, so neither control can raise the level into tanh. My own run of TapeSaturator at 48 kHz, 0 dB drive and 100 % reproduces the cited figures (220 Hz: amplitude 0.1 gives -0.025 dB and 0.08 % THD, 0.5 gives -0.52 dB and 1.96 %), and the probe CSVs hold the cited 0.107 dB fine change (six notes, Master Gain at maximum) and at most 0.05 dB in the four presets. 'At any setting' is overstated: the pre-limiter peak is -18.6 dBFS for one note and -15.1 dBFS for a triad, but -8.5 dBFS for 8 notes and -4.3 dBFS for 16 (audit_accuracy-results.txt E1), and the +9 dB emphasis above 3 kHz raises the 4 kHz figure to 2.2 % THD at 0.28, so very dense playing at high gain may colour slightly (not rendered). The 0 dB drive is a documented owner ruling (specs/seraphis-phase10-effects/spec.md RQ-3, 'gentle ceiling', amount-only, no dsp setter), so the suggested fix needs that ruling reopened, but the ruling does not say the knob should be inaudible, and presets described as 'Saturated' and 'driven hard' (tools/seraphis_preset_defs.h:355, :606) assume it is not. Medium instead of high: two controls are ineffective in normal playing, but the audio is clean, the default sound is unaffected and the peak limiter still works.

#### SER-031 — After a project or preset load, the first unchanged value a host sends for a Morph State dropdown erases the edited slot

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `plugins/seraphis/src/processor/processor.cpp:3889`

**Problem.** pushAllSurfaces() fills lastPushedSlotStateId_ with -1 on every state load. The 'an unchanged automation point costs nothing' guard in refreshSpectralSlotFromFactory() then fails for the next value of parameters 409-412 even when it names the spectrum that is already selected, and the function copies the factory state over the authored payload that the same load has just delivered.

**Consequence.** A host that plays back an automation lane holding the same slot value, or sends all parameter values once after a load, silently swaps the user's edited spectrum for the factory one. The editor and the next save still show the edited spectrum, so the user has no clue why the sound changed.

**Evidence.** processor.cpp:3889 `lastPushedSlotStateId_.fill(-1);  // force the next CFG compare to miss` and 3379-3383 `if (stateId == lastPushedSlotStateId_[...]) return; ... spectralSlots_[...] = factoryStates_[clampFactoryIndex(stateId)];`. Measured: a project with slot 0 partial 1 = 1.5 / 0.1 loads correctly (audio slot 1.5000 / 0.1000); one block with kMorphState0Id = 0.0, the value it already has, gives audio slot 1.0000 / 0.7834 while the authoring mirror keeps 1.5000 / 0.1000.

**Suggested fix.** plugins/seraphis/src/processor/processor.cpp, Processor::pushAllSurfaces: do not invalidate the slot ids. After slotsMoved is computed at the end of the function, set lastPushedSlotStateId_[s] = morphParams_.slot[s].load(relaxed) for the four slots instead of fill(-1) at line 3889. The slot content of a load always comes through consumeSpectralSlotHandoff(), which raises the push itself, and setupProcessing() step 3c sets the same tracker for a re-prepare, so the -1 has no other use. A dropdown value that really differs still misses the compare and refreshes the slot. Keep lastPushedStateCount_ = -1.

**Failing test.** TEST_CASE "Seraphis_UnchangedSlotValueKeepsLoadedSpectrum" in plugins/seraphis/tests/unit/state_v2_test.cpp: save a state with an edited slot 0, load it into a prepared fixture, process a block, then setParam(kMorphState0Id, the value already selected) and process a block. Assert spectralSlotForTest(0) still equals the loaded payload. A second arm sends a different index and asserts that the slot becomes that factory state.

**Also reported as.** threading: After a project or preset load, the first slot-dropdown automation point with an unchanged value wipes the loaded edited spectrum from the sound. pushAllSurfaces sets lastPushedSlotStateId_ to -1 on every state load. The next point on 409-412 then counts as a change even when it carries the index that was just loaded, and refreshSpectralSlotFromFactory copies the factory state over the payload that the handoff installed in the same call. Without a load, the same point is ignored, as intended. Fix proposed there: processor.cpp, Processor::pushAllSurfaces: remove the fill(-1) and, in the loop at the bottom that compares `wanted` with previousSlotIds, store `lastPushedSlotStateId_[s] = wanted;` for all four slots (drop the break). The content of the slots after a load comes from the handoff that setState always publishes, and after a prepare from step 3c, so nothing relies on the forced miss. lastPushedStateCount_ = -1 can stay: it changes no slot content.

**Verification.** Round 1, confirmed: Traced: setState() publishes the payloads and raises the push request (processor.cpp:1950-1964); process() runs pushAllSurfaces(), which fills lastPushedSlotStateId_ with -1 (1382, 3889), then consumeSpectralSlotHandoff() installs the edited slots (1384, 3793), but nothing sets the slot ids again. The next point on 409-412 goes markDirty() (Route::CFG, 3336) -> refreshSpectralSlotFromFactory(), where the compare at 3379 misses and 3383 copies the factory state over the payload even for an unchanged index; the mirror compares with its own tracker (3987), so editor and save keep the edit. It is not intended: FR-035 (specs/seraphis-phase11-ui/spec.md:1359) discards edits only on MOVING a dropdown, and the comment at plugins/seraphis/tests/integration/preset_load_test.cpp:372-378 records the same mechanism as a confirmed bug, for which only the browser's parameter replay was removed. Severity is medium, not high: it needs a user-edited slot, a load, and then a host that sends a point on one of four discrete dropdowns (an automation lane or a parameter re-send); setState alone does not trigger it and the saved data stays intact. The quoted 1.0000 / 0.7834 reading has no probe source in specs/seraphis-audit/probes, so this verdict rests on the code trace, not on that number.

#### SER-033 — At the default Travel Rate, Position and the Bloom macro's morph need ten minutes to arrive

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `plugins/seraphis/src/parameters/morph_params.h:76`

**Problem.** Travel Rate limits the speed in External mode too, and its default is its minimum, 1/600 journeys per second. The phase 7 table that chose this value calls it 'inert under External', which is not what advanceTravel() does: one slew limiter serves both modes.

**Consequence.** Turning Position from state 1 to state 2 on a held note, or raising the Bloom macro ('morph toward brighter state'), changes nothing a listener can hear for minutes. The preset Glass Carillon, described as 'Parked on the glass state', plays Shimmer: it starts at state 1 and is 5 % of the way to Glass after 30 s. Switching to Spline at the default rate covers only about a third of the way between two states in five minutes.

**Evidence.** morph_params.h:76 `kMorphTravelRateDefault = kMorphTravelRateMin`; spectral_morph_engine.h:728 `cap = travelRate_ * (numStates_ - 1) * dt` is applied whatever mode_ is. Measured: target 1.0, default rate, note held 30 s: position 0.050. Spline at default rate, 20 to 300 s, three seeds: position stays within 0.033 to 0.357.

**Suggested fix.** Raise the default of ID 404 to a speed at which the controls respond, for example 0.1 journeys per second (10 s from the first state to the last): kMorphTravelRateDefault in plugins/seraphis/src/parameters/morph_params.h, the equal default in SeraphisVoiceParams::morphTravelRate (dsp/include/krate/dsp/systems/seraphis_engine.h:130) and the setTravelRate call in SeraphisVoice::prepare (seraphis_voice.h:316), which the tests require to agree. Saved projects keep their sound because the state stores the plain rate. Regenerate the factory presets, which take the registered default when they do not set 404. The note-start finding (snap to the target) is the other half: it fixes Glass Carillon and new notes, this one fixes moves while a note is held.

**Failing test.** TEST_CASE "Seraphis_PositionKnobArrivesAtDefaultRate" in plugins/seraphis/tests/unit/morph_sync_test.cpp: default fixture, note 60 held, one second later setParam(kMorphPositionId, 1.0 / 3.0). Assert engineForTest()->getVoice(0).morph().getTravelPosition() > 0.9 after 15 s. Second arm: kMacroBloomId to 1.0 instead, same assertion.

**Also reported as.** macros-parameters: Morph Position (and Bloom's morph row) takes 10 minutes per slot at the default Travel Rate. Travel Rate defaults to kMinTravelRate = 1/600 journeys/s, and SpectralMorphEngine::advanceTravel slews position_ toward the target by at most travelRate*(numStates-1)*dt, also in External mode. position_ starts at 0 after reset() and has no snap path. Fix proposed there: dsp/include/krate/dsp/systems/spectral_morph_engine.h: add a bool snapPending_ set true in reset() and prepare(); in advanceTravel(), in TravelMode::External, if snapPending_ set position_ = targetPosition_ and clear it (clear it on the first advance in either mode). The voice applies the target before its first rendered chunk, so a fresh voice starts where the knob points. Also raise kMorphTravelRateDefault in plugins/seraphis/src/parameters/morph_params.h (e.g. 0.1 journeys/s) so a knob move during a held note is audible within seconds; update the CLAP/default expectations and regenerate factory presets. Check the Bloom-driven preset and 'Glass Carillon' afterwards.

**Verification.** Round 1, confirmed: spectral_morph_engine.h:713-737 applies cap = travelRate_ * (numStates_ - 1) * dt in both travel modes, and the registered default is the floor of 1/600 journeys/s (morph_params.h:76, pushed through processor.cpp:3411 and seraphis_engine.h:745), so with the default two states a Position move from 0 to 1 takes 600 s and covers 0.05 in 30 s. The value is a deliberate choice (phase 3 spec.md:548, 'nothing moves fast before it is asked to'), but the phase 7 reason for keeping it, 'Inert under External' (phase 7 spec.md:672), is false, and it defeats FR-019a in the same table, which put Glass in slot 1 so that Bloom's morph row would be audible. The consequence is overstated for Bloom: its other rows (tilt +9 dB/oct, richness, spread, width, shimmer and bloom sends, seraphis_macro_matrix.h:267-325) act without this limiter and the probe rates the macro clearly audible (audit_audibility-results.txt:162), so only its morph row is missing. Glass Carillon (seraphis_preset_defs.h:732-751) sets Position 1.0 and no Travel Rate, so it does start on Shimmer. I rate it medium, a trap: MANUAL.md:237 tells the user that the default full sweep takes ten minutes and to raise Rate, and that one knob cures it; the Spline figures of the finding have no stored probe that I found, but the cap alone limits that mode to 0.5 in 300 s.

#### SER-039 — A slot dropdown moved away and back leaves the discarded edits in the saved state while the sound is the factory spectrum

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/seraphis/src/processor/processor.cpp:3978-3987`

**Problem.** The message-thread mirror spectralSlotsAuthoring_ notices a dropdown change only by comparing the current index with the one it saw last, and it looks only when getState or a slot edit (kinds 1, 4, 5, 7) runs. A change 0 -> 4 -> 0 between two looks is invisible, so the mirror keeps the old edit. The audio thread sees both changes and loads the factory state, and so does the controller's display mirror (reseedSlotMirrorFromDropdown runs on each change).

**Consequence.** Picking another spectrum and returning is a natural way to undo partial edits. The user then hears and sees the clean factory spectrum, but the project or preset saves the discarded edit, and it sounds again on reload. The next edit in any slot also brings it back, because stageSlotEdit publishes all four mirror slots. A host that happens to call getState between the two picks hides the defect.

**Evidence.** processor.cpp:3981 `if (stateId == lastAuthoredSlotStateId_[s]) { continue;  // unchanged: an authored edit in this slot SURVIVES }`; the audio side at :3379-3383 compares with its own tracker and copies factoryStates_. Measured with the real Processor: slot 0 partial 5 edited to 0.77, dropdown 409 to index 4 and one block (audio 0.1549), back to index 0 and one block, getState: audio slot 0.1306 (factory), mirror and saved payload 0.7700; a second Processor that loads this state plays 0.7700; an edit of slot 1 in the first one puts 0.7700 back into its slot 0.

**Suggested fix.** processor.h: add `std::array<std::atomic<std::uint32_t>, 4> slotFactoryLoads_{};` (written by the audio thread) and a message-thread `std::array<std::uint32_t, 4> seenSlotFactoryLoads_{};`. processor.cpp, refreshSpectralSlotFromFactory: after the copy into spectralSlots_[slot], `slotFactoryLoads_[slot].fetch_add(1, std::memory_order_release);`. syncAuthoringMirrorFromDropdowns: read the counter with acquire BEFORE the slot index, and re-seed the mirror slot from factoryStates_ when the counter differs from seenSlotFactoryLoads_[s] or the index differs from lastAuthoredSlotStateId_[s]; then store both. setState: where it re-arms lastAuthoredSlotStateId_, also set seenSlotFactoryLoads_[s] to the current counter. Fix the same-value reload of pushAllSurfaces (its own finding in this file) in the same change; otherwise an unchanged automation point after a load raises the counter and also wipes the saved payload.

**Failing test.** TEST_CASE "Seraphis_SlotDropdown_AwayAndBackDiscardsTheEdit" in plugins/seraphis/tests/unit/state_v3_test.cpp: ProcessorFixture prepare(48000, 512), sendEdit(makeAmplitudeEdit(0, spectralAuthoringSlotForTest(0), 0.125f)), one block; setParam(kMorphState0Id, slotDropdownNorm(4)), one block; setParam(kMorphState0Id, slotDropdownNorm(0)), one block (clear the fixture's params between blocks); no getState and no edit in between. captureState, then CHECK that slotPayloadOf(*saved, 0) equals makeFactoryState(SineStack) and equals spectralSlotForTest(0). Then send an edit of slot 1, one block, and CHECK that spectralSlotForTest(0) is still the factory state. Today the saved payload and, after the second edit, the audio slot hold the discarded edit.

**Also reported as.** editor-wiring: Reselecting a factory spectrum does not discard the edit in the saved state. The message-thread authoring mirror re-seeds only if the dropdown id differs from the last one it saw, and it looks only on edit messages and getState. Moving a slot menu away and back (X to Y to X) with neither in between loads factory X in audio and in the controller mirror, but the processor mirror keeps the edited payload. Fix proposed there: processor.cpp: give each slot an atomic factory-reseed generation, incremented where the audio thread detects a dropdown change and loads factoryStates_ into spectralSlots_ (near lines 3376-3383, not on the forced re-push after a state load or prepare); syncAuthoringMirrorFromDropdowns() also re-seeds a slot whose generation differs from the one it last saw. setState() must record the current generations so loaded payloads survive. Keep: an authored edit survives while the menu is not moved, and survives save/load and prepare.

**Verification.** Round 1, confirmed: Traced in the source, not re-measured: syncAuthoringMirrorFromDropdowns (processor.cpp:3978-3987) compares only the current index with the last one it saw and runs only from getState (:2014) and edit kinds (:4066, :4110, :4117, :4129), while the audio thread reloads the factory state on each change it sees (:3379-3383) and the controller mirror does the same (controller.cpp:232-261). After edit, X to Y to X with neither call in between, getState writes the stale mirror (:2049-2053) and stageSlotEdit republishes all four mirror slots (:4014), so the discarded edit is saved and also returns to the sound on the next edit of any slot. This breaks FR-035 and SC-016 of specs/seraphis-phase11-ui/spec.md:1358 and :1868; the lazy design is documented (processor.h:1075-1086) but its comment does not mention this case, and the existing test (state_v3_test.cpp:1152) only moves the dropdown one way. I found no reset control for a slot in the editor, and picking the same entry again does nothing, so away and back is the way to undo partial edits. Medium, not high: it needs a partial edit, a return to the same spectrum, and no getState or edit in between (a host that snapshots state after the first pick hides it); the numbers 0.1306 and 0.7700 have no stored probe that I found, but they agree with the code path.

#### SER-040 — A chord played over a full pool steals its own new notes, so most of the chord is lost

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1405-1435`

**Problem.** When no voice is Releasing, freeChosenVictimSlot takes the Active voice with the lowest getCurrentLevel(). A voice that has just started has level 0 (resetRunState sets level_ = 0) and stays the quietest for as long as its attack lasts (2 s by default, up to 60 s in Growth mode). Every further note-on therefore steals the note played just before it, and the old loud held voices are never chosen. The tie-break on the serial also picks the older of the new notes. On top, the second silence() on the slot copies lastOut = 0 into fadeTailL_/R_, so the anti-click tail of the first victim is thrown away.

**Consequence.** Lost notes in normal playing: a legato chord change (new chord before the old one is released), pads held with one hand, or any chord that needs more slots than are idle or releasing. Keys are held but silent, and the releases of the old notes then leave only the last one or two notes of the new chord.

**Evidence.** seraphis_engine.h:1426-1428 `const bool better = !found || level < bestLevel || (level == bestLevel && voiceSerial_[i] < voiceSerial_[victim]);`. Measured, polyphony 8: 6 notes held for 3 s, then a 6-note chord at one sample: victims are slots 6, 7, 6, 7 (the two slots the new chord itself had just taken), and after the old keys are released only 2 of the 6 held notes of the new chord are Active. With the new notes 50 ms apart: slot 7 is stolen four times, again 2 of 6 survive. Only with 300 ms between notes do all 6 survive (that run used a 2 s attack).

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_engine.h, freeChosenVictimSlot: change pass 2 (Active victims) to prefer notes that have already spoken. Simplest safe rule: in pass 2 rank by voiceSerial_ only, lowest first (the oldest held note goes), which is the 'Oldest' semantics the allocator is configured with; passes 0 and 1 (Releasing voices by level) stay as they are. If the level should still count for held notes, skip every voice whose envelope has not finished its attack unless all Active voices are in attack, and then take the lowest serial. Update clauses of SeraphisEngine_QuietestStealWithAmnesty that pin the quietest Active victim, and the FR-045 comment above the function.

**Failing test.** TEST_CASE("SeraphisEngine_ChordOverFullPoolKeepsEveryNewNote") in dsp/tests/unit/systems/seraphis_engine_test.cpp: polyphony 8, default envelope; note-on 36 43 48 52 55 60, render 3 s, then note-on 41 45 50 53 57 62 at one sample, then note-off of the six old notes, render 2 s. Require that six voices are VoiceState::Active and that getVoiceAllocationSerial of the Active voices is 7..12 (every new note kept its own slot). Repeat with 50 ms between the new notes, and with polyphony 4 and two 4-note chords.

**Verification.** Round 1, confirmed: With no idle and no Releasing slot, pass 2 of freeChosenVictimSlot takes the Active voice with the lowest level (seraphis_engine.h:1405-1435); a stolen slot restarts at level_ = 0 (seraphis_voice.h:1034) under a 2 s default attack (:368), so the newest note is the next victim, and a second steal at the same sample copies the zeroed lastOut (:1042) into the fade tail (:437), which drops the first victim's anti-click tail. Reproduced on the real engine with the default config (chord 1 held 3 s, chord 2 on, chord 1 off, 2 s later): polyphony 8 with 6-note chords steals slots 6 7 6 7 and keeps 2 of 6 new notes, 5-note chords keep 3 of 5, polyphony 4 with 4-note chords keeps 1 of 4; 50 ms spacing gives the same counts, 300 ms spacing keeps all. FR-045 step 3 (specs/seraphis-phase7-voice-engine/spec.md:1034) does prescribe the quietest Active voice, so the code follows its spec, but that text says nothing about notes still in their attack, so this is not an accepted trade-off. Medium rather than high: it needs more keys held at once than the polyphony (9 or more at the default 8); two overlapping 4-note chords fit, a chord change that releases the old keys first kept every new note (6 of 6 and 4 of 4), and src/ has no sustain-pedal handling that would hold more notes.

#### SER-041 — A stolen note clears 4 MiB of capture ring inside the note-on; a stolen chord overruns a short buffer

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1483-1502`

**Problem.** teardownAndStart calls voices_[i].silence() and then voices_[i].resetForSteal(). Both reach AtmosphereEngine::reset(), and that calls RollingCaptureBuffer::reset(), which std::fills both channels of the whole ring (2^18 floats each at 48 kHz, 2 MiB). So each steal writes 2 x 2 MiB on the audio thread, and nothing bounds the number of steals in one slice. The engine bounds the same clearing to one voice per control chunk for non-finite recovery and calls it 'NOT AN AUDIO-THREAD OPERATION' on reset(), but the steal path has no such bound.

**Consequence.** With 8 voices and the 8 s default release nearly every note after the first bars is a steal. A chord that steals 4 voices costs about 1.5 ms and one that steals 8 costs about 2.6 ms, on top of the normal render, against 1.33 ms for a 64-sample buffer and 2.67 ms for 128 at 48 kHz: a dropout on chord changes. The cost doubles at 96 kHz and again at 192 kHz (larger ring) while the deadline halves.

**Evidence.** rolling_capture_buffer.h:96-98 `void reset() noexcept { std::fill(bufferL_.begin(), bufferL_.end(), 0.0f); std::fill(bufferR_.begin(), bufferR_.end(), 0.0f);`; seraphis_voice.h:445 and :986 both `atmos_.reset();`. Measured (x86-64, -O3, 48 kHz): one stealing note-on 0.34 to 0.44 ms; 8 at one sample 2.60 to 2.73 ms; 16 at polyphony 16 5.95 to 6.93 ms. For comparison, the slowest 64-sample slice of the voice render with blur on is 0.48 ms at 8 voices and 1.02 ms at 16.

**Suggested fix.** dsp/include/krate/dsp/primitives/rolling_capture_buffer.h: make reset() O(1): set writeIndex_ = 0 and samplesWritten_ = 0 and do not fill (prepare() still zeroes the memory). First confirm that no reader can pass the valid range: extractSlice and getAvailableSamples use samplesWritten_, and AtmosphereEngine's spawn already refuses a grain that needs more than getAvailableSamples() (atmosphere_engine.h:1913-1917, :1929-1935) and reset() drops all live grains; make LinearReader clamp its maximum age to the written samples if it does not. Check the other users of the class with tools/header-consumers.js. Independently, drop the double work: SeraphisVoice::silence() followed by resetForSteal() needs the sub-component resets only once (let silence() arm the tail and call resetRunState() while keeping the tail).

**Failing test.** TEST_CASE("RollingCaptureBuffer_ResetIsConstantTime") in the RollingCaptureBuffer primitives test: fill a ring of 1 s and one of 30 s, call reset(), and require that getAvailableSamples() == 0, that every read after writing 100 samples returns only those samples or 0 (never old content), and that the median of 100 reset() calls on the large ring is below 10 us. Plus a [wallclock] case SeraphisEngine_ChordStealCostIsBounded in dsp/tests/unit/systems/seraphis_engine_test.cpp: 8 voices releasing, 8 note-ons at one sample, median of 20 runs below 0.3 ms.

**Verification.** Round 1, confirmed: teardownAndStart (seraphis_engine.h:1483-1491) calls silence() and resetForSteal(); both reach atmos_.reset() (seraphis_voice.h:445, :986), which calls capture_.reset() (atmosphere_engine.h:591), so the full 2^18 x 2 float ring (captureSeconds 4, seraphis_voice.h:111) is filled twice per steal, and dispatch has no per-slice limit, unlike the non-finite path (:1204-1215). My own engine-only probe (g++ -O3, loaded 4-core box, medians of 25) gave 0.37 ms for 1 steal, 0.96 ms for 4 and 1.73 ms for 8 at 48 kHz, and 0.81 / 2.12 ms for 1 / 4 at 96 kHz, against deadlines of 1.33 and 0.67 ms for 64 samples; this is somewhat below the finding's 1.5 and 2.6 ms for 4 and 8 steals, whose probe is not stored. The cost is a known decision, priced in specs/seraphis-phase7-voice-engine/plan.md section 3.6.1 and risk R13, but only against a 512-sample block (10.67 ms) and as one 2 MiB fill per teardown, so the double fill and short buffers are not covered. Default polyphony 8 and release 8 s make steals normal, but an overrun needs several steals in one buffer plus a short buffer: 48 kHz at 64 samples (4 steals plus one voice render is 1.30 ms before the reverb), 8 steals near the limit at 128, or 96 kHz at 64 to 128 samples; at 256 samples and more at 48 kHz it fits, hence medium and not high.

#### SER-042 — Growth envelope is tested only on the first note of a fresh voice

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/seraphis_voice_test.cpp:1200-1302`

**Problem.** The Growth section builds a fresh voice (makeVoice), plays one noteOn and compares with a reference GrowthEnvelope. No case plays a second note on the same voice in Growth mode; the reused-voice case never selects Growth.

**Consequence.** A growth envelope that does not restart on a reused voice slot (every later note starts at full level) passes the suite.

**Evidence.** v->setEnvelopeMode(SeraphisVoice::EnvelopeMode::Growth); ... v->noteOn(kTestNoteHz, kVelocity);  // the only note; SeraphisVoice_ReusedVoiceRendersLikeAFreshOneOffTheDefaultPitch never sets EnvelopeMode

**Suggested fix.** Extend seraphis_voice_test.cpp with a second-note case; if it is red, restart the GrowthEnvelope from zero in SeraphisVoice::noteOn (seraphis_voice.h) when the voice was idle or released.

**Failing test.** SeraphisVoice_GrowthRestartsOnReusedVoice in dsp/tests/unit/systems/seraphis_voice_test.cpp: Growth mode, 2 s duration; noteOn, render 3 s, noteOff, render until finished, noteOn; assert the composite envelope in the first chunk of note 2 is below 0.1 and crosses 0.99 no earlier than 1.8 s.

**Verification.** Round 1, confirmed: The gap is real: the Growth section plays one note on a fresh voice (dsp/tests/unit/systems/seraphis_voice_test.cpp:1200-1302), its engine twin also plays one note (seraphis_engine_test.cpp:4387-4511), Seraphis_GrowthNoteInParameterBlockSounds uses one note per render (plugins/seraphis/tests/integration/processor_audio_test.cpp:1196-1240), and the reused-voice case stays in Standard mode and only reuses after reset / prepare / steal (seraphis_voice_test.cpp:912-960). The other Growth hits I found are parameter reach, broadcast and preset coverage, or the block-rate scenario, which compares the plugin with itself. The gap hides a live defect: noteOn only calls growth_.trigger() (seraphis_voice.h:546-548), a no-op unless Idle (growth_envelope.h:175-180), and a normally retired slot gets a plain noteOn without a reset (seraphis_engine.h:1285, :1548). That audible defect is already SER-019, so this entry is only its missing regression test, hence medium and best merged into SER-019's task. The proposed assertion needs a correction: with the 0.7 sustain level the composite never reaches 0.99, so the crossing must be taken relative to the final value.

#### SER-043 — Retrigger during release is only bounded from below, so a jump to sustain passes

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/seraphis_voice_test.cpp:1304-1326`

**Problem.** The only assertion after the retrigger is afterGate >= preGate. A snap straight to the sustain level satisfies it.

**Consequence.** Repeating a key during its release can lose the attack (envelope jumps to sustain within milliseconds) and the test stays green.

**Evidence.** REQUIRE(afterGate.front() >= preGate);

**Suggested fix.** Add an upper bound to this section; if it is red, fix the retrigger path used by SeraphisVoice::noteOn (MultiStageEnvelope) so the attack ramps from the current level with the configured stage time.

**Failing test.** SeraphisVoice_RetriggerDuringReleaseRamps in dsp/tests/unit/systems/seraphis_voice_test.cpp: attack 2000 ms, sustain reached, noteOff, render until composite < 0.2, noteOn; assert composite 50 ms later <= preGate + 0.1 and >= preGate.

**Verification.** Round 1, confirmed: dsp/tests/unit/systems/seraphis_voice_test.cpp:1304-1326 renders one 64-sample chunk after the repeat and asserts only afterGate.front() >= preGate (:1325), so any upward jump passes. The jump exists: seraphis_voice.h:376 selects Legato, multi_stage_envelope.h:109-120 goes from Releasing to Sustaining, and the 5 ms smoother (envelope_utils.h:53, multi_stage_envelope.h:355-363) covers about 74 % of the distance to sustain within that one chunk. No other Seraphis test found bounds it: multi_stage_envelope_test.cpp:982-996 checks only the state, and the engine lifecycle case (seraphis_engine_test.cpp:4325-4377) drives such repeats but judges clicks and the peak ceiling, not the envelope rise. Legato itself is a documented decision (phase 7 spec Q8, FR-020, Edge Case 14), but the spec says that the envelope returns to sustain 'at its current level', and that half is what the test leaves unchecked. Medium, not high: this is a test gap, the audible defect behind it is SER-020 and is rated there; the proposed upper bound also changes ruling Q8 (no new attack on a repeat), so it must follow the user's decision on SER-020.

#### SER-044 — No test checks the pitch of a played note

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/seraphis_engine_test.cpp:3040-3045`

**Problem.** The only audio pitch estimate searches +-2 % around the cloud's own fundamental and compares it between sample rates (3395-3442), never against the note played. The HarmonicCloud 0.1 cent accuracy test forces inharmonicity and drift to 0, and the inharmonicity test uses the code's own law as the expected value.

**Consequence.** A default patch that is tens of cents sharp (inharmonicity stretching partial 1, or a sharp factory spectrum such as Bell) is invisible to the suite.

**Evidence.** estimateFundamentalHz(segment, sampleRate, out.cloudFundamentalHz, 0.02);  ...  REQUIRE(centsBetween(at48.fundamentalHz, other.fundamentalHz) <= 1.0);

**Suggested fix.** Add a played-note pitch test at engine defaults; if red, normalise the inharmonicity stretch in HarmonicCloud so partial 1 stays at f0 (divide by sqrt(1+B)).

**Failing test.** SeraphisEngine_PlayedNoteIsInTune in dsp/tests/unit/systems/seraphis_engine_test.cpp: default engine, notes 45, 60, 72 rendered 3 s; assert the estimated fundamental is within 5 cents of 440*2^((n-69)/12), and the same for each of the 10 factory spectra.

**Verification.** Round 1, confirmed: The engine pitch check centres its search on getPartialFrequencyHz(0), which already contains the stretch (dsp/tests/unit/systems/seraphis_engine_test.cpp:3028-3045, harmonic_cloud.h:1367-1369), and then only compares sample rates (:3411-3413, :3442); the block-rate probe likewise compares with its own 44.1 kHz render and uses the expected note only in the message text (tests/test_helpers/block_rate_probe.h:2826-2833). The title is slightly too strong: plugins/seraphis/tests/integration/partial_edit_test.cpp:647-669 does hold a rendered C4 within 5 cents, but of the cloud's own getFundamentalHz(), with the slot 0 spectrum only, and after setting Inharmonicity to 0 because the default 0.03 would add 25.6 cents (:185-190, :215-216). The gap hides real defects: param_reach_test.cpp:1559-1561 even records 132.76 Hz for a 130.81 Hz note (+25.6 cents) and works around it, and the Bell offset of 34 cents is unchecked too. Medium, not high: this is a test gap, and the audible defects behind it are SER-015 and SER-034 and are rated there, so it is best merged into their tasks as the regression test. The proposed 5 cent assertion at the defaults and for all ten spectra depends on the user's ruling on those two, since FR-051 prescribes the literal stretch law.

#### SER-045 — No test measures the level of a note across the keyboard

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/harmonic_cloud_test.cpp:253-290`

**Problem.** No HarmonicCloud case compares RMS between low and high notes; the frequency cases are explicitly kept below 0.8*Nyquist and the macro-sweep case states its top partial is 7920 Hz so nothing fades against Nyquist.

**Consequence.** A normalizer that counts partials faded out above Nyquist can drop high notes by many dB with every test green.

**Evidence.** REQUIRE(fExpected < 0.8 * kNyquist);  // harmonic_cloud_test.cpp:287; :4360 "top partial lands at 7920 Hz, so nothing is fading against Nyquist"

**Suggested fix.** Add a level-versus-pitch test; if red, compute the HarmonicCloud level normalizer from the amplitudes after the Nyquist fade.

**Failing test.** HarmonicCloud_LevelHoldsUpTheKeyboard in dsp/tests/unit/systems/harmonic_cloud_test.cpp: richness 64, bright tilt, 48 kHz, notes 36, 48, 60, 72, 84, 96 rendered 2 s each; assert each RMS is within 4 dB of the note-36 RMS.

**Verification.** Round 1, confirmed: I found no test that compares level between pitches: the accuracy case keeps every partial below 0.8 Nyquist (dsp/tests/unit/systems/harmonic_cloud_test.cpp:287), the parameter grid uses two fundamentals but checks only finiteness and the upper clamp (:3508-3551), the spectral file's alias case at 4 kHz checks fold-back and its tilt and rate cases use 110 Hz (harmonic_cloud_spectral_test.cpp:130, :729, :1161), and the plugin's end-to-end loudness section has a wide -28 to -12 dBFS peak window on a held note (plugins/seraphis/tests/integration/processor_audio_test.cpp:685-724). The gap hides a live defect: currentNormGainTarget sums baseAmplitude_ over all active partials (harmonic_cloud.h:1834-1842) while updateAntiAliasGain fades those from 0.8 Nyquist to zero (:1609-1624), downstream of that gain. That defect is SER-016, already confirmed there as medium with measured losses of up to about 15 dB at C7 for tilt +6; I read those numbers but did not re-measure them. The audit probe's A1 row (rms spread 0.14 to 0.27 dB, notes 24 to 108) does not contradict it, because it runs at tilt 0 on the neutral patch. This entry has no sound of its own and is the missing regression test of SER-016, whose failing test already covers it, so it is medium at most and best merged into that task.

#### SER-047 — No test plays a chord over a full voice pool

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/seraphis_engine_test.cpp:1700-5073`

**Problem.** SeraphisEngine_QuietestStealWithAmnesty steals exactly one voice with one new note after levels are settled; no case found that sends several note-ons with no render between them into a full pool.

**Consequence.** A chord that steals its own freshly started (still silent) notes loses most of its notes and nothing fails.

**Evidence.** engine->noteOn(midi(84), kVel); REQUIRE(engine->getLastStolenVoiceIndex() == 1);  // one note per section

**Suggested fix.** Add the chord case; if red, make the steal choice in seraphis_engine.h skip voices started since the last rendered block.

**Failing test.** SeraphisEngine_ChordOverFullPoolKeepsEveryNewNote in dsp/tests/unit/systems/seraphis_engine_test.cpp: polyphony 4, hold 4 notes for 3 s, then 4 new noteOns with no render between; assert each of the 4 new pitches is held by an Active voice.

**Verification.** Round 1, confirmed: The gap is real: every steal in dsp/tests/unit/systems/seraphis_engine_test.cpp is one new note on a settled pool (:1399, :1437, :1483, :1532, :1924, :2041), makeStealScript spaces its steals at least half a cell apart (:3971-3995), the allocation and partition scripts steal one note at a time (:2380-2450), and the note groups sent at one sample go into free slots (:1042, :2128, :2153). The nearest case is clause 5 (:1543-1584), which sends note-ons with nothing rendered, but its victims are Releasing, so it never reaches the Active pass; I found no plugin test with more held notes than the polyphony that checks which notes survive. The gap hides a live defect: with all slots Active, pass 2 of freeChosenVictimSlot takes the lowest level (dsp/include/krate/dsp/systems/seraphis_engine.h:1405-1435) and a just stolen slot has level 0 (seraphis_voice.h:1034), so the next note-on takes the newest note, and the proposed case (polyphony 4, 4 held, 4 new) would keep one of four. That audible defect is SER-040, already confirmed there as medium because it needs more held keys than the polyphony (default 8) with none released; this entry has no sound of its own and is the missing regression test, so it cannot rank higher and is best merged into SER-040's task, whose failing test has the same name. I traced this by reading and did not build or run the proposed test.

#### SER-048 — No test checks that an edited spectral slot survives a second setupProcessing

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/seraphis/tests/integration/partial_edit_test.cpp:1011-1015`

**Problem.** The partial-edit cases prepare each fixture once; the clearing-events case covers setActive. Another test file notes that setupProcessing re-seeds the spectral slots but nothing asserts what happens to user edits.

**Consequence.** A host that re-runs setupProcessing (offline export, sample-rate change) can replace edited slots with factory spectra unnoticed.

**Evidence.** REQUIRE(fx.proc->setActive(false) == Steinberg::kResultOk); REQUIRE(fx.proc->setActive(true) == Steinberg::kResultOk);  // effects_chain_test.cpp:396 "setupProcessing() re-prepares both components, re-seeds the spectral slots"

**Suggested fix.** Extend partial_edit_test.cpp; if red, keep the edited slot data in Processor and re-apply it after the engine prepare in Processor::setupProcessing (processor.cpp) instead of reseeding factory spectra.

**Failing test.** Seraphis_EditedSlot_SurvivesReSetupProcessing in plugins/seraphis/tests/integration/partial_edit_test.cpp: edit a partial ratio in slot A, record getState bytes, setActive(false), setupProcessing at 96 kHz, setActive(true); assert the slot data and getState bytes are unchanged.

**Verification.** Round 1, confirmed: The gap is real, but the finding's text is partly wrong: Seraphis_PartialOverrides_SurviveClearingEvents does call setupProcessing a second time at 44.1 kHz (partial_edit_test.cpp:1047-1063), yet it edits and asserts only the pan and mask override table, never a slot's ratios, amplitudes, tilt or blend. The other re-prepare tests use factory content: state_v2_test.cpp:1363-1370 loads a preset made from parameters only, block_rate_test.cpp:108-112 fills the payloads with makeFactoryState of the dropdown index, and ui_negative_control_test.cpp:113-126 edits nothing, so none can see the loss. It hides a live defect: processor.cpp:662-666 refills spectralSlots_ from factoryStates_ on every setupProcessing, and a consumed handoff (:3791-3793) is not published again, against FR-043 of specs/seraphis-phase11-ui/spec.md (:1435). The suggested test would go red on the spectralSlotForTest comparison only; the getState half already passes, because getState reads spectralSlotsAuthoring_ (:2043-2052). Medium, not high: the audible consequence is the product defect SER-038, already counted there, and this entry is the missing regression test for it, best merged into that fix.

#### SER-049 — Pre-Delay moves in steps of 64 samples and crackles when turned or automated

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3548-3549`

**Problem.** chunkPreDelaySamples_ is taken once per control chunk from the smoother and used as a constant read position for 64 samples, so a moving Pre-Delay jumps the read pointer by up to hundreds of samples per chunk.

**Consequence.** Turning or automating Pre-Delay feeds a row of discontinuities into the reverb, heard as crackle in the tail.

**Evidence.** Code: `chunkPreDelaySamples_ = ms * 0.001f * static_cast<float>(sampleRate_);` read by `preDelayL_.readLinear(chunkPreDelaySamples_)`. Measured with a steady 220 Hz sine, mix 1, Pre-Delay 0 -> 100 ms: energy above 1220 Hz relative to the total rises from -128.6 dB to -26.6 dB.

**Suggested fix.** renderSlice step 1: keep two read heads (old and new pre-delay) and crossfade the signals over 30 ms when the target changes, and start the next fade only when the last one has ended.

**Failing test.** TEST_CASE "AetherReverb_PreDelayChange_DoesNotCrackle" in dsp/tests/unit/effects/aether_reverb_test.cpp: steady 220 Hz, mix 1, motion 0, setPreDelayMs(100) after 5 s; energy above 1220 Hz in the next 200 ms below -50 dB relative to the total.

**Verification.** Round 1, confirmed: snapshotBlockScalars takes one pre-delay length per chunk from the 50 ms smoother (aether_reverb.h:3548-3549) and step B reads both lines at that constant (4560-4563), so a 0 to 100 ms change jumps about 600 samples on the first 64-sample chunk; glideGeometryPerSample does not cover this path. My own probe (220 Hz, mix 1, motion off) shows energy above 1220 Hz rising from -59.6 to -29.4 dB after the step (-42.5 to -24.4 dB with default motion), a smaller rise than the finding quotes but clearly audible. It needs Pre-Delay (default 0) to be moved while sound runs.

#### SER-050 — The wet signal is 10 to 24 dB quieter than the dry one, so raising Mix turns the instrument down

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3546-3547`

**Problem.** The mix law is equal power, which assumes dry and wet of equal level, but the wet level depends strongly on Decay and Size and has no make-up gain.

**Consequence.** Mix 1 at the defaults is about 14 to 16 dB quieter than Mix 0. Turning Mix or Dream up makes the sound smaller, and Size and Decay act as volume controls.

**Evidence.** Code: `chunkDryGain_ = std::cos(mix * kHalfPi); chunkWetGain_ = std::sin(mix * kHalfPi);`. Measured steady noise, output against input: mix 0 0.0 dB, 0.35 -1.3 dB, 0.5 -2.9 dB, 1.0 -16.2 dB. Wet gain at size 0.5: decay 1 s -19.4 dB, 4 s -14.1 dB, 20 s -8.8 dB, 60 s -6.0 dB; at decay 4 s: size 0.1 -5.3 dB, size 0.9 -18.5 dB.

**Suggested fix.** aether_reverb.h: compute a wet make-up gain in updateDecayAndDamping() from the line gains, about sqrt(mean(1 - g_i^2)) inverted relative to a reference, limited to +12 dB, smoothed over 200 ms, held under freeze, and apply it to the wet bus before the mix.

**Failing test.** TEST_CASE "AetherReverb_WetLevelStaysNearDryAcrossDecayAndSize" in dsp/tests/unit/effects/aether_reverb_test.cpp: steady noise, mix 1, decay 1 / 4 / 20 s and size 0.1 / 0.5 / 0.9; wet level within 6 dB of the input.

**Verification.** Round 1, confirmed: The mix is cos/sin equal power with no wet make-up (aether_reverb.h:3546-3547, 4871-4873). My probe with steady noise reproduces the levels: mix 1 at defaults -15.6 dB, mix 0.35 -1.3 dB, mix 0.5 -2.9 dB, decay 1 s -21.4 dB against 20 s -9.6 dB, size 0.1 -8.4 dB against 0.9 -19.7 dB. I found no documented decision on dry/wet loudness (phase 6 spec only says no FR asks for decay-time normalisation, about a peak bound); the drop is modest at the default mix and large only toward full wet.

#### SER-051 — Pressing Freeze with Freeze Mix up starts the frozen sound at full level on one sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:1034-1037`

**Problem.** freeze() pre-fills its overlap-add and skips the fade-in part, so its first output sample has full amplitude. The only ramp, freezeMixRamp_, moves with the mix and not with the capture.

**Consequence.** A click when Freeze is pressed at a high mix, per voice, and again for each staggered capture. Before the press the layer is muted by (1 - mix), so the step is not masked by it.

**Evidence.** spectral_freeze_oscillator.h freeze(): `outputReadIndex_ = skipSamples & outputMask_;` after `outputBuffer_[i & outputMask_] = 0.0f` for the skipped part; atmosphere_engine.h:2811 `const float mix = freezeMixRamp_.process();`. Measured at 48 kHz with a 468.75 Hz sine of amplitude 0.5 and mix 1: the output jumps from 0.000 to -0.421 in one sample, the sine's own largest step is 0.031.

**Suggested fix.** atmosphere_engine.h: let the ramp follow the capture. In captureFreeze(), setFreezeMix() and releaseFreeze() set freezeMixRamp_'s target to (captured and not releasing) ? freezeMix_ : 0, so that the 100 ms ramp fades the frozen leg in and the grains out. On release keep the oscillator frozen until the ramp reaches 0, then reset it.

**Failing test.** AtmosphereEngine_FreezePressIsClickFree, dsp/tests/unit/systems/atmosphere_engine_test.cpp: 468.75 Hz sine, mix 1 before the capture, captureFreeze(), and assert that no sample step in the next 0.2 s exceeds twice the sine's own largest step.

**Verification.** Round 1, confirmed: freeze() pre-synthesizes four frames and skips the ramp-up region, so its first output sample is at full overlap-add level (spectral_freeze_oscillator.h:303-326), and captureFreeze() (atmosphere_engine.h:1026-1038) adds no fade. freezeMixRamp_ only follows setFreezeMix (999-1002), so with the mix already up it is settled and finishChunk (2810-2815) switches from a silent oscillator to the full frozen signal in one sample. It needs Freeze Mix above 0 before Freeze is pressed, and the step scales with that mix.

#### SER-052 — A voice slot reused under a latched Freeze keeps the previous note's frozen spectrum

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1547-1549`

**Problem.** Only a stolen slot re-arms the capture (teardownAndStart). The normal note-on path for a finished voice calls voices_[i].noteOn() alone, and that touches neither the frozen oscillator nor freezePending_.

**Consequence.** With Freeze on at mix 0 (at a higher mix a voice with a frozen layer does not finish), later notes keep the frozen sound of the first note in each slot. Raising Freeze Mix plays a chord of old pitches under the new notes.

**Evidence.** seraphis_engine.h:1548 `voices_[i].noteOn(e.frequency, velocity);` against :1498-1499 `if (freezeLatched_) freezePending_ |= voiceBit(i);` in teardownAndStart only. Measured with polyphony 1: Freeze on at 2 s during note 57, voice finished at 10.1 s, note 66 at 24 s; at 26 s isFreezeCaptured() is 1, the pending bit is 0 and the sum of all magnitude changes is 0. The stored peak is 234 Hz (note 57 is 220 Hz, note 66 is 370 Hz).

**Suggested fix.** seraphis_engine.h dispatch(), NoteOn else branch: read `const bool wasFinished = voices_[i].isFinished();` before noteOn(). If freezeLatched_ and wasFinished, call a new SeraphisVoice::discardFreeze() that forwards to a new AtmosphereEngine::discardFreeze() (reset both freezeOsc_), and set freezePending_ |= bit.

**Failing test.** SeraphisEngine_ReusedSlotRecapturesTheFreeze, dsp/tests/unit/systems/seraphis_engine_test.cpp: polyphony 1, freeze mix 0, note 57, Freeze on, note off, render until the voice is idle, note 66, 3 s, then freeze mix 1. Assert that the frozen layer's strongest partial belongs to note 66.

**Verification.** Round 1, confirmed: seraphis_engine.h:1547-1549 calls only voices_[i].noteOn() for a finished, non-orphan slot; SeraphisVoice::noteOn (seraphis_voice.h:529-547) does not touch the frozen oscillator, and the pending bit was cleared at capture (:1197-1198), so only teardownAndStart (:1498) or a non-finite reset re-arms it. Holding a capture is what a latched freeze does (FR-030a), but which slots keep old pitches depends on hidden slot history. It needs Freeze on with the voice able to finish (mix near 0).

#### SER-053 — Changing the grain envelope reshapes all sounding grains at once and clicks

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2445`

**Problem.** The envelope table is chosen once per chunk for all grains, not stored at birth. Each grain in flight jumps from its old window value to the new one at its present phase, for instance from 0.1 to 1 between Hann and Trapezoid at 10 % of the grain.

**Consequence.** A click when the Grain Envelope menu or its automation changes while the atmosphere sounds.

**Evidence.** atmosphere_engine.h:2445 `const float* envelope = activeEnvelope();` passed to every renderGrainSpan() call. Measured with a 110 Hz sine at default settings: the largest second difference is 0.00025 without changes and 0.235 when switching Hann / Trapezoid once per second.

**Suggested fix.** atmosphere_engine.h: add `GrainEnvelopeType envelopeType` to AtmosphereGrain, set it in tryBirthGrain() and select the table per grain in renderGrainSpan(). A change then reaches new grains only, like every other birth parameter.

**Failing test.** AtmosphereEngine_EnvelopeChangeDoesNotClick, dsp/tests/unit/systems/atmosphere_engine_test.cpp: 110 Hz sine, 20 s warm-up, switch Hann / Trapezoid once per second for 10 s, and assert that the largest second difference stays below 4 times the value without switches.

**Verification.** Round 1, confirmed: atmosphere_engine.h:2445 takes activeEnvelope() once per chunk for every live grain and setGrainEnvelope (:1076) is a bare store reached from parameter 1016, with no per-grain snapshot or crossfade. My probe (48 kHz, 110 Hz sine, Hann/Trapezoid switched once per second) measured a largest second difference of 0.156 against 0.0002 without switches, so a click follows on a menu change or automation while the layer sounds.

#### SER-054 — Pitched-up grains wait until the note is long enough: +12 semitones at the default grain length is silent for 5.5 s

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:1868-1917`

**Problem.** A grain that reads faster than it records must start at least (ratio - 1) * length behind the write head. tryBirthGrain() shortens the grain only to fit the ring's full capacity, never to fit what is recorded so far, and then rejects it as ring cold.

**Consequence.** With Pitch up, shorter notes get no atmosphere at all and long ones get it seconds late. The normal Position setting does not help, because the clamp overrides it.

**Evidence.** `const double lifetime = (w * requested > slack) ? std::floor(slack / w) : requested;` with slack from `capacity`, then `if (static_cast<double>(capture_.getAvailableSamples()) < needed) { ++skipRingCold_; return; }`. Measured at 48 kHz with 4 s capture, Position 1 s, grain 4 s: first grain at 1.0 s for pitch 0, 2.3 s for +7, 5.5 s for +12, 5.7 s for +24. With a 1 s grain at +12 it is 1.2 s.

**Suggested fix.** tryBirthGrain(): while the ring is not full and wUp > 0, also limit the lifetime to floor((available - 2*guard - decorr - 2) / wUp), and reject only below a useful minimum (for example 50 ms). Clamp birthAge to the available range as well. Nothing changes once the ring is full.

**Failing test.** AtmosphereEngine_PitchedUpGrainsStartEarly, dsp/tests/unit/systems/atmosphere_engine_test.cpp: capture 4 s, pitch +12, grain 4 s, position 1 s; assert that the first grain is born within 1.5 s and that the smallest observed grain age stays at 64 samples or more.

**Verification.** Round 1, confirmed: atmosphere_engine.h:1868-1917 truncates lifetime only against capacity and then rejects the birth as ring cold; my probe reproduced first grain at 0.93 s (pitch 0), 2.26 s (+7), 5.43 s (+12) and 5.66 s (+24) with 4 s grains. The scope is narrower than stated: the ring is cold only after prepare, reset, silence or a voice steal (seraphis_voice.h:419-445, :978-988), and an idle voice reused later keeps its ring.

#### SER-055 — Blur lowers the atmosphere by 6 dB at full amount

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2650-2656`

**Problem.** The overlap-add is normalized for frames that add in phase. Random phases make the four overlapped Hann frames add as noise, and the frame energy spreads over the full window, so the level falls with the blur amount. Nothing compensates for it, although the comment calls the stage a decoherer and not a filter.

**Consequence.** Turning Blur up, by its knob or by the macro that drives it, fades the layer into the background and has to be corrected with Level.

**Evidence.** `spectrum.setPhase(k, spectrum.getPhase(k) + blurAmount * kPi * blurRng_.nextFloat());` followed by `blurOla_[ch].synthesize(spectrum);` with no gain. Measured over 60 s on a 20-partial tone: -22.2, -22.9, -24.8, -27.2 and -28.2 dB at blur 0, 0.25, 0.5, 0.75 and 1.

**Suggested fix.** pumpBlur(): scale each frame by g(blur). With c = sin(pi*blur)/(pi*blur) (the mean of the phase factor) the output power is c^2 + (1 - c^2)/4, so use g = 1/sqrt(c^2 + (1 - c^2)/4), with exactly 1 at blur 0. This gives 0.7, 2.6, 5.0 and 6.0 dB at 0.25, 0.5, 0.75 and 1, which matches the measured loss within 0.2 dB.

**Failing test.** AtmosphereEngine_BlurKeepsTheLevel, dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp: harmonic tone, 30 s warm-up, 30 s RMS at blur 0, 0.5 and 1; assert that all lie within 1.5 dB of each other.

**Also reported as.** lit-atmosphere: Atmos Blur lowers the level of the layer by up to 6 dB, because nothing makes up for the lost overlap-add coherence. Blur adds an independent uniform phase of +/- blur*pi to every bin in every frame and keeps the overlap-add normalisation for coherent frames, 1 / sum(w^2) = 1/1.5. Frames with random phases add in power, not in amplitude. With s = sin(pi*blur)/(pi*blur), the output power is s^2 + (1 - s^2)/4 of the input (Hann analysis and synthesis windows, 75 % overlap). The comment 'MAGNITUDE IS NEVER WRITTEN ... a decoherer and not a filter' is true per frame, not for the output level. Fix proposed there: atmosphere_engine.h, pumpBlur(): once per frame pair, after blurAmount is read, compute s = (blurAmount > 1e-4f) ? sin(kPi*blurAmount)/(kPi*blurAmount) : 1 and g = 1 / sqrt(s*s + 0.25f*(1 - s*s)). In the non-zero branch multiply every bin of the spectrum by g (setMagnitude(k, g * getMagnitude(k)), DC and Nyquist included) before synthesize(), so the overlap-add smooths gain changes. Leave the exact blur == 0 path as it is. Re-check the Atmos Level of the preset with Blur 0.70 and the level-based bars of the Dissolve macro test.

**Verification.** Round 1, confirmed: pumpBlur (atmosphere_engine.h:2645-2656) randomizes phases and synthesizes with no make-up gain; my probe measured -22.2, -22.9, -24.8 and -28.2 dB at blur 0, 0.25, 0.5 and 1. The full 6 dB needs the knob at maximum; the Dissolve macro tops out at 0.40 (seraphis_macro_matrix.h:367-372, about -1.7 dB) and one factory preset uses 0.70.

#### SER-056 — The Position knob does nothing above about 5 s of its 30 s range

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `plugins/seraphis/src/engine/seraphis_engine_config.h:52`

**Problem.** The plugin records 4 s per voice (rounded up to 262144 samples, 5.46 s at 48 kHz), but the Position parameter is linear from 0 to 30 s and the grain birth clamps it to the ring without a sign of it.

**Consequence.** More than 80 % of the knob's travel has no effect while the display shows up to 30 s. The factory preset Aftermath asks for 8 s and gets at most about 5 s.

**Evidence.** `cfg.voice.captureSeconds  = 4.0f;` against atmosphere_engine.h:318 `kMaxPositionSeconds = 30.0f` and the clamp `birthAge = std::clamp(birthAge, ageLo, ageHi);`. Measured: with Position 30 s the grain's birth age is 5.14 s at 48 kHz.

**Suggested fix.** atmosphere_params.h: cap the range at what the ring can hold (for example kAtmosPositionMax = 4 s minus the guard) and convert stored states and presets to the same seconds, or raise captureSeconds after a check of the memory for 16 voices. This needs a decision by the owner, because it changes saved values.

**Failing test.** Seraphis_AtmosPositionRangeIsReachable, plugins/seraphis/tests/unit: set Position to its maximum, render until the ring is full, and assert that the birth age of a grain is within 10 % of the displayed seconds.

**Also reported as.** macros-parameters: Atmos Position above about 5.5 s does nothing (knob shows 0 to 30 s). The parameter range is 0..kMaxPositionSeconds = 30 s but the capture ring is configured for 4 s (rounded up to about 5.5 to 5.9 s), and every grain's birth age is clamped to the ring. Fix proposed there: plugins/seraphis/src/parameters/atmosphere_params.h: set kAtmosPositionMax to the capture length (4 s) for handler, registration, formatter and state-to-controller (state stores seconds, so old values clamp as they sound today); or raise captureSeconds at the memory cost listed in atmosphere_engine.h.

**Verification.** Round 1, confirmed: seraphis_engine_config.h:52 records 4 s (a ring of about 5.5 to 5.9 s after power-of-two rounding), atmosphere_params.h:56-57 exposes 0 to 30 s, and atmosphere_engine.h clamps birthAge to [ageLo, ageHi] below the ring capacity. Most of the knob's travel therefore does nothing while the display shows it, and Aftermath's stored 8 s is clamped. The short ring is a memory choice, but nothing documents the dead parameter range.

#### SER-057 — With position spread, pitch spread and drift at 0 the grains add in phase and the level rises by up to 16 dB with Density

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2536-2537`

**Problem.** The population gain is 1/sqrt(n), which is right for grains that differ. With all three spreads at 0 every grain reads the same ring position, so the sum grows with n and the gain leaves sqrt(n).

**Consequence.** Density or Grain Length then works as a loudness control, and the layer jumps into the limiter. The channels also become unequal, because only the right one is decorrelated.

**Evidence.** `1.0f / std::sqrt(static_cast<float>(std::max(std::size_t{1}, activeCount_)))`. Measured with pan spread 0 as well, left channel: -22.2, -17.9, -11.9 and -5.9 dB at 0.25, 1, 4 and 20 grains/s, right channel -22.2 to -19.7 dB. At the default spreads the level is constant within 0.5 dB from 0.5 to 20 grains/s.

**Suggested fix.** tryBirthGrain(): give every grain a small minimum spread of the birth age that the spread control cannot remove (for example +/- 15 ms from the existing uPos draw, so that no RNG stream moves). The partials of overlapping grains then get different phases. For very low fundamentals check the result by measurement.

**Failing test.** AtmosphereEngine_PopulationGainHoldsWithoutSpread, dsp/tests/unit/systems/atmosphere_engine_test.cpp: harmonic tone, position spread, pitch spread, drift depth and pan spread at 0; assert that the RMS at 1 and 20 grains/s differs by less than 4 dB on each channel.

**Also reported as.** lit-atmosphere: With all grain spreads at 0 every grain reads the same spot, and the layer gets 10 to 16 dB louder. The 1/sqrt(n) gain is right only for uncorrelated grains, whose powers add. With Position Spread, Pitch Spread and Drift Range (or Drift Depth) at 0, all grains read the same age at ratio 1, so they are identical copies, their amplitudes add, and the sum grows with sqrt(n) after the gain. Fix proposed there: atmosphere_engine.h, tryBirthGrain() step (d): guarantee a minimum position scatter of 40 ms before the clamp: missing = max(0, 0.04 * sampleRate_ - 2 * positionSeconds_ * sampleRate_ * positionSpread_); birthAge += 0.5 * (uPos + 1) * missing. uPos is already drawn, so the random streams do not move, and settings with more than 40 ms of scatter (the defaults have 600 ms) stay bit-identical.

**Verification.** Round 1, confirmed: The target gain is 1/sqrt(activeCount_) (atmosphere_engine.h:2536-2537); with position spread, pitch spread and drift at 0 my probe measured the left channel at -22.2, -17.9, -11.9 and -5.9 dB for 0.25, 1, 4 and 20 grains/s, against a flat -22 dB at default spreads. It needs several non-default knobs at zero together, so it is an edge case, and the 'into the limiter' consequence depends on the input level and Atmos Level.

#### SER-058 — Input AGC off makes the resonator almost silent, and turning it on again takes seconds to recover

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3570-3578`

**Problem.** With the AGC off the excitation correction is forced to 1, although the materials need 20 to 400 at their normal level, and nothing replaces it with a fixed value. The level is then set by the worst-case bound alone. When the AGC is turned on again the correction starts from 1 (log2 = 0) instead of from the material's seed, because only reset() seeds it.

**Consequence.** The switch reads like a leveller on/off but works like a mute: C4 at 2-4 s drops to -41 dB (Strings), -55 dB (Glass), -57 dB (Chamber) and -70 dB (Metal Plate), 29 dB apart between materials. Switching it back on leaves a gap: the level goes down further and needs 2 to 7 s to return.

**Evidence.** Code: `excitationCompLog2_ = 0.0f; excitationComp_ = kMinExcitationComp;`. Body rms with the AGC on / off at C4, 2-4 s: Glass -31.7 / -55.4, Strings -27.4 / -41.1, Metal Plate -34.2 / -69.5, Chamber -24.9 / -56.6, Ice -30.1 / -54.4. Held C4, AGC off for 2 s, then on, rms 0-0.5 s / 1-2 s / 3-4 s after: Metal Plate -46.5 / -42.1 / -29.7, Glass -48.8 / -30.3 / -23.8. Engine at the default patch, velocity 127, AGC off: -65.8 dB at 1-2 s.

**Suggested fix.** In the AGC-off branch hold the material's seed as a fixed correction (seedLog2For() without its agcEnabled_ early return, updated on a material change) instead of 1; the path stays a fixed gain. In setInputAgcEnabled(true) after false, set excitationCompLog2_ to that seed. One factory preset uses AGC off with Drive 2.5 (tools/seraphis_preset_defs.h:632-633): set its level again by measurement.

**Failing test.** TEST_CASE("ContinuousBody_AgcOffLevelsMaterials") in dsp/tests/unit/systems/continuous_body_test.cpp: AGC off, harmonic input at 0.25 rms, C4: the rms of the 5 Seraphis materials lies within 15 dB and above -45 dB; after turning the AGC on the rms 1 s later is not lower than before.

**Verification.** Round 1, confirmed: With AGC off, updateExcitationComp forces the correction to 1 (continuous_body.h:3570-3578) and seedLog2For returns 0 (continuous_body.h:3437-3441), while the seeds are about x20 to x382, and re-enabling only sets a flag (continuous_body.h:1626-1629) so the estimate climbs from 0. The comment documents a fixed gain when AGC is off, but a fixed seed would satisfy that too, so the loss of level is not what the comment justifies. audit_audibility-results.txt:283-284 shows -65 to -70 dB at the default patch; the factory preset Iron Lung reads about 8 dB under the bank median rather than silent.

#### SER-059 — Body Drive steps without smoothing while Resonator Bypass is on

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3874-3877, 4039-4053`

**Problem.** The direct path of the bypass uses cloudDriveGain() = rmsGain_ * userDrive_, read raw per sub-chunk. Only the engine path goes through the 50 ms driveLog10 smoother. setDrive() and setInputAgcEnabled() document that the drive smoother absorbs the step. userDrive_ comes straight from the parameter atomic.

**Consequence.** With the bypass on, each host step of the Drive knob or its automation is a click; the AGC switch clicks as well.

**Evidence.** Code: `return rmsGain_ * userDrive_;` and `bodyScratch_[s] = engineMixed + (bypassGain * cloudDrive * mono[s]);`. 261.6 Hz sine in, content above 6 kHz: Drive 1 to 4 with the bypass on goes from -73.9 dB to -22.7 dB at the step (signal peak 0.34); the same step without the bypass stays at -92.2 dB. AGC off with the bypass on: -52.2 dB.

**Suggested fix.** Give the direct path its own OnePoleSmoother in log10 (kDriveSmoothMs), target log10(max(rmsGain_ * userDrive_, kMinDriveGain)), advanced in updateDrive(), snapped in snapDrive(), and interpolate the gain linearly over the sub-chunk in renderSub().

**Failing test.** TEST_CASE("ContinuousBody_BypassDriveStepIsClickless") in dsp/tests/unit/systems/continuous_body_test.cpp: sine input, bypass on, setDrive(1 to 4) at four chunk phases: the content above 6 kHz stays more than 40 dB below the signal.

**Verification.** Round 1, confirmed: The bypass direct path uses rmsGain_ * userDrive_ read once per sub-chunk and applied as a constant (continuous_body.h:3874-3877, 4039, 4053), while setDrive stores the raw value (continuous_body.h:1550-1556) and only the engine path has driveLog10 smoothing (continuous_body.h:3879-3886). The AGC switch steps rmsGain_ the same way (continuous_body.h:4350). It only affects Resonator Bypass with Drive or AGC being changed during sound; I did not rerun the quoted spectral figures.

#### SER-060 — With Key Tracking below 100 %, a material change retunes the old, still ringing material at once

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:2324-2333, 2933-2946`

**Problem.** The body pitch is one value, computed from the reference pitch of the NEW material as soon as setMaterial() is called. applyEngineRetune() retunes every active slot to it, the outgoing one included, and the pitch smoother does not help because the reference is not smoothed.

**Consequence.** The ring that should fade out at its own pitch jumps by up to three octaves (Ice to Chamber at 0 %) in one chunk and fades out there: at 0 % tracking Glass rings at 660 Hz and continues at 330 Hz when Metal Plate is chosen.

**Evidence.** Code: `const float refHz = profileFor(material_).referenceHz;` and `for (Slot& slot : slots_) { ... buildModalModeSet(p, bodyHz_, slot.modeCount);`. Input off, Resonance 100 %, amplitude before and 20-170 ms after the switch: tracking 0 %, Glass to Metal Plate: 660 Hz 0.0086 to 0.0000, 330 Hz 0.0000 to 0.0074; tracking 50 %: 416 Hz 0.0106 to 0.0000, 294 Hz 0.0000 to 0.0093. Without the switch 660 Hz keeps 0.0078.

**Suggested fix.** Compute the body pitch per slot: a bodyHzFor(slot.material) helper with the formula of updateBodyPitch(), stored in the slot, and use it in applyEngineRetune(), applyNonModalRetune(), the configure functions and combFundamentalHz() in place of the shared bodyHz_. At 100 % tracking nothing changes.

**Failing test.** TEST_CASE("ContinuousBody_OutgoingMaterialKeepsItsPitch") in dsp/tests/unit/systems/continuous_body_test.cpp: tracking 0, Glass rung with noise, input off, setMaterial(MetalPlate): in the next 150 ms the 660 Hz line stays above 50 % of its amplitude and 330 Hz below 10 % of it.

**Verification.** Round 1, confirmed: updateBodyPitch takes referenceHz from the new material_ (continuous_body.h:2324-2332), startFadeTo calls it at once (continuous_body.h:2751), and applyEngineRetune retunes every active slot, the outgoing one included, to the shared bodyHz_ with no exemption (continuous_body.h:2935-2990). The crossfade lasts 500 ms (continuous_body.h:193), so the jump is audible while the old ring fades. At the default Key Tracking of 100 % bodyHz_ does not depend on the material, so only lowered tracking with a live material change is affected.

#### SER-062 — The envelope of a partial outside the active count stands still: level dips when Richness rises, and partials come back at full level in the release

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1728-1777`

**Problem.** updateControl calls advanceEnvelope only for i < kernelCount_. A partial that Richness has removed keeps its envelope value and stage. (1) A partial that Richness adds to a held note starts at 0 and needs the full cloud attack (up to 30 s), while the normalizer reduces the gain for it within 20 ms. (2) A partial that was removed while the note was held stays at 1; after note-off it enters Release but does not fall, so raising Richness in the tail, or on the next note of this voice, switches it on at full level.

**Consequence.** With a slow cloud attack (Dissolve sets 2 s, a preset 4 s) a Richness, Bloom or Gravity move makes the held note quieter for seconds. In a release, a Richness move brings faded partials back almost at the level of the held note. On a reused voice the upper partials skip the attack.

**Evidence.** harmonic_cloud.h:1728 `for (std::size_t i = 0; std::cmp_less(i, kernelCount_); ++i)` contains the only call, :1777 `const float env = advanceEnvelope(i, chunkSeconds);`. Measured at 130.8 Hz. Richness 0.3 -> 1 in 1 s, attack 2 s, Breath, B 0.03: -6.1 dB falls to -18.2 dB (-9.0 dB with the fix); a jump with attack 3 s and no target at tilt +6: -6.1 -> -27.4 dB. Release of 4 s, Richness 1 -> 0.3 while held, 3.6 s after note-off back to 1, Breath: -25.0 -> -5.9 dB (-27.4 dB with the fix). Reused voice, attack 5 s: 20 ms after note-on partial 4 stands at 0.999 of its target, partial 1 at 0.004.

**Suggested fix.** harmonic_cloud.h, HarmonicCloud::updateControl: after the step 3 loop add `for (std::size_t i = static_cast<std::size_t>(kernelCount_); i < kMaxPartials; ++i) { (void)advanceEnvelope(i, chunkSeconds); }`, as the drift lanes already run for all 64 partials. In noteOn, inside the isQuiescent() branch, add `envValue_.fill(0.0);`, because the quiescent early-out of processStereoBlock also stops the envelopes. An added partial then enters through the 2 ms amplitude smoother at the envelope value of its neighbours.

**Failing test.** TEST_CASE "HarmonicCloud_RichnessKeepsPartialEnvelopesRunning" in dsp/tests/unit/systems/harmonic_cloud_test.cpp, 48 kHz, 130.8 Hz, drift, mutation and offset spread 0. (a) Breath target, Richness 1, attack 0.05 s, decay 4 s: noteOn, 1 s, Richness 0.3, 0.2 s, noteOff, 3.6 s, Richness 1, 0.1 s; assert that the level of the last 90 ms is not above the level of the 100 ms before the change (today +19.1 dB). (b) No target, attack 5 s: hold 6 s at Richness 1, Richness 0.3 for 0.5 s, noteOff, 3 s, Richness 1, noteOn, 20 ms; assert getPartialCurrentAmplitude(i) / getPartialUnmutatedTargetAmplitude(i) < 0.02 for every partial (today 0.999).

**Verification.** Round 1, confirmed: The only advanceEnvelope call sits in the i < kernelCount_ loop (harmonic_cloud.h:1728-1777), and noteOn (:653-678) does not clear envValue_ for a quiescent cloud, so a removed partial keeps its value. My probe: after a release, restoring Richness raises the level from -28 to -11 dB; on a reused voice partials 3 and 30 stand at 0.998 and 0.90 of target 20 ms into a 5 s attack; adding partials to a held note with a 2 s attack drops the level by 4 dB.

#### SER-063 — The normalizer gain lags 20 ms behind the amplitudes: an upward jump of Tilt hits the hard clip

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1745`

**Problem.** A new base amplitude reaches the target in the same chunk (2 ms smoother), but the gain that belongs to it slides in over 20 ms through normGain_. Until then the new, larger amplitudes play with the gain of the old set. noteOn removes exactly this error with snapTo for a silent cloud; a sounding cloud keeps it.

**Consequence.** A stepped automation point, a preset change or a fast knob move of Spectral Tilt (also through Bloom or Gravity) on a sounding note gives a burst of 8 to 13 dB for about 20 ms, clipped hard at 2.0. The burst also drives the body and the grains.

**Evidence.** harmonic_cloud.h:1745 `unmutatedTarget_[i] = gainSmoothed_ * baseAmplitude_[i];` with :1552 `normGain_.setTarget(currentNormGainTarget());` and kNormGainSmoothMs = 20. Measured, highest 20 ms level, steady level about -6 dB, Richness 0.6: tilt 0 -> +12 jump: SineStack +5.2, Glass +6.4, Breath +7.5 dB, peak 2.00 (the clamp); tilt 0 -> +6 jump: Glass -0.6, Breath +2.2 dB, peak 2.00; tilt 0 -> +12 in 0.1 s: -3.3 dB, peak 1.93. With the fix in a scratch copy no reading is above -5.4 dB and no peak above 1.57.

**Suggested fix.** harmonic_cloud.h, HarmonicCloud::updateControl, step 0: after recalculateAmplitudes() inside `if (ampDirty_)` add `normGain_.snapTo(currentNormGainTarget()); gainSmoothed_ = normGain_.getCurrentValue();`. Gain and amplitudes then change together in unmutatedTarget_, and the 2 ms smoother of the kernel still de-zippers the product, because the gain never multiplies the output directly. Correct the comment above noteOn that says a sounding cloud must not snap. Run HarmonicCloud_MacroSweepsAreClickFree and HarmonicCloud_RetriggerIsClickFree.

**Failing test.** TEST_CASE "HarmonicCloud_TiltJumpKeepsTheLevel" in dsp/tests/unit/systems/harmonic_cloud_test.cpp: 48 kHz, 130.8 Hz, Richness 0.6, drift and mutation 0, Breath as spectral target; render 1 s, setSpectralTiltDb(12), render 0.3 s; assert that every 20 ms window after the jump is within 2 dB of the level before it and that no sample reaches HarmonicCloud::kOutputClamp. Today the highest window is 13.3 dB above and the peak is 2.0.

**Verification.** Round 1, confirmed: recalculateAmplitudes only retargets the 20 ms normGain_ (harmonic_cloud.h:1552), while updateControl applies the old gainSmoothed_ to the new amplitudes (:1745, advanced at :1793), and Tilt reaches the cloud unsmoothed (processor.cpp:3476, macro-base route). Without a spectral target at 130.8 Hz a 0 to +12 dB/oct jump gives a +8.6 dB 20 ms window and hits the 2.0 clamp (peak 0.67 before); a +6 jump peaks at 1.14. It needs a large, stepped Tilt change on a sounding note.

#### SER-064 — Stereo Spread and partial pan changes step the pan gains in one sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** cloud | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1855-1857`

**Problem.** updatePanGains writes panLeft_ and panRight_ directly, and the kernel multiplies the output by them. The amplitude has a 2 ms smoother and the frequency is phase-continuous, but the pan gain has no smoothing at all. setStereoSpread, setPartialPosition and clearPartialPosition all use this path.

**Consequence.** A click in the cloud when Stereo Spread jumps (stepped automation, preset change on a sounding note), or when a partial is given a new position in the cloud view while it sounds. Small, slow moves stay inaudible.

**Evidence.** harmonic_cloud.h:1857 `equalPowerGains(p01, panLeft_[i], panRight_[i]);`; harmonic_oscillator_bank_simd.cpp `vSumL = hn::MulAdd(vAmpSample, vPanL, vSumL);`. Measured at 65.4 Hz, Richness 0.6, no target: largest difference between two neighbouring left samples 0.0150 in the steady sound, 0.2664 at a spread change 1 <-> 0 (18 times more) and 0.0764 at 1 <-> 0.5.

**Suggested fix.** harmonic_cloud.h: let updatePanGains write new arrays panTargetLeft_ / panTargetRight_, and in updateControl move panLeft_ / panRight_ towards them once per chunk with `k = 1 - exp(-chunkSeconds / 0.02)`. Copy the targets directly in reset() and in the isQuiescent() branch of noteOn. getPartialPanLeft / getPartialPanRight return the targets, because HarmonicCloud_EqualPowerPanAndSpread reads them right after a setter.

**Failing test.** TEST_CASE "HarmonicCloud_SpreadJumpIsClickFree" in dsp/tests/unit/systems/harmonic_cloud_test.cpp: 48 kHz, 65.4 Hz, Richness 0.6, B, gravity, drift and mutation 0, spread 1; render 1 s, then 40 times alternate setStereoSpread(0) and setStereoSpread(1) with 1024 samples between; assert that the largest left sample difference at the block seams is at most 3 times the largest difference in the last 0.5 s before the first change (today 17.8 times).

**Verification.** Round 1, confirmed: updatePanGains writes panLeft_ and panRight_ directly (harmonic_cloud.h:1855-1857), the kernel uses them with no smoother, and Stereo Spread is not smoothed upstream (processor.cpp:3477). My probe at 65.4 Hz, Richness 0.6: a 1 to 0 spread jump gives a seam step of 0.274 against 0.051 steady (the absolute figure matches the finding; my ratio is 5.4, not 18), and 1 to 0.5 gives 0.092. This is a click on stepped automation or a preset change; small moves (1 to 0.9) stay below the steady slope.

#### SER-065 — Dots frozen at a released or default pitch are edited against C4

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/src/ui/cloud_view.cpp:170-176`

**Problem.** With activeVoices == 0 the frame still carries the focus voice frequencies of its last note, but referenceHz() returns 261.63 Hz, so a vertical drag converts the pointer to a ratio against a different fundamental than the one the dots are drawn at.

**Consequence.** After a low note is released, dragging a still-drawn partial by a few pixels writes a ratio off by C4 / note frequency (a factor of 4 for C2), and the spectrum jumps.

**Evidence.** referenceHz(): if (f.activeVoices > 0 && f.fundamentalHz > 0.0f) return f.fundamentalHz; return kFallbackReferenceHz; onMouseMoved: newRatio = hzFromY(where.y) / referenceHz().

**Suggested fix.** CloudView::buildPoints: when activeVoices == 0 in Edit mode, draw from the slot mirror against kFallbackReferenceHz (same branch as the blank-Edit-mode finding) so dots and drag share one reference. Keep the undetuned voice reference while a voice sounds.

**Failing test.** TEST_CASE "Seraphis_CloudView_SilentDragUsesDrawnReference" in plugins/seraphis/tests/unit/: frame with activeVoices 0, partialCount 8, frequencies at 65.4 Hz harmonics; in Edit mode drag point 3 vertically by 5 px from its drawn position; assert the mirror ratio changes by less than 10 percent.

**Verification.** Round 1, confirmed: publishCloudFrame sends fundamentalHz = 0 with no active voice (processor.cpp:4381) but still fills frequencyHz from the focus cloud (:4386-4394), buildPoints draws those whenever partialCount > 0 (cloud_view.cpp:229,248-257), and the vertical drag divides by the C4 fallback (:141-146,525). After a note far from C4 the written ratio is scaled by noteHz/261.63 (a quarter for C2). Phase 11 spec C-4 (spec.md:665) says the Edit axis is drawn from the mirror ratios times referenceHz, so this is not intended.

#### SER-066 — A pan edit can never be removed

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/src/processor/processor.cpp:4072-4078`

**Problem.** Edit kind 2 only sets a bit in partialPanOverrideBits_; no edit kind or control clears it, and choosing a slot spectrum does not either.

**Consequence.** After one horizontal drag (also an accidental one) the partial stays pinned and ignores Stereo Spread and Seed until another preset or state is loaded.

**Evidence.** case 2: partialPanOverrideBits_.fetch_or(bit, std::memory_order_relaxed); applyEditMessage has no fetch_and on that atomic.

**Suggested fix.** CloudView::onMouseDown in Edit mode sends a clear-pan edit on double-click of a partial (e.g. kind 2 with b != 0); Processor::applyEditMessage clears the bit, after which repushPartialOverrides() already calls clearPartialPositionAllVoices for dropped bits. Keep: single click still toggles the mask and drag still pans.

**Failing test.** TEST_CASE "Seraphis_EditPanOverrideCanBeCleared" in plugins/seraphis/tests/unit/processor/: send kind 2, process, send the clear form, process; assert getState partials.panOverrideBits == 0 and the voice position equals the seeded scatter.

**Verification.** Round 1, confirmed: applyEditMessage case 2 only does fetch_or on partialPanOverrideBits_ (plugins/seraphis/src/processor/processor.cpp:4072-4078), and the only other write is the state load (processor.cpp:1936). CloudView's click toggles the mask and its drag only sets pan (src/ui/cloud_view.cpp:529, :565-573), and repushPartialOverrides re-installs every set bit (processor.cpp:3763-3765), so a pan edit cannot be undone short of loading a state. specs/seraphis-phase11-ui/spec.md:1846 notes there is no clearing message, but only as a test-design limit, not as a user-facing decision.

#### SER-067 — A drag switches between pitch and pan mid-gesture

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/src/ui/cloud_view.cpp:509-528`

**Problem.** The drag axis is re-decided on every mouse move from the total offset instead of being locked when the drag leaves the click slop, and both message kinds share one throttle slot (editThrottle_.pending).

**Consequence.** A slightly diagonal pitch drag also writes a permanent pan override, and the last ratio value can be dropped when the axis flips within the 33 ms window.

**Evidence.** onMouseMoved: if (std::abs(dy) > std::abs(dx)) { streamDrag(1u, ...) } else { streamDrag(2u, ...) }; onEditGestureValue overwrites editThrottle_.pending.

**Suggested fix.** CloudView::onMouseMoved: store a drag axis chosen at the first move beyond kClickSlopPx, reset it in onMouseUp and setMode, and use it for the rest of the gesture; buildPoints pins only that coordinate of the dragged point. Keep: Alt selects amplitude on the vertical axis, click toggles mask, final value flushed at mouse-up.

**Failing test.** TEST_CASE "Seraphis_CloudView_DragAxisLocks" in plugins/seraphis/tests/unit/: mouse down on a point, move (0,-20), then (40,-20), mouse up; assert no kind-2 message was sent and the last message is kind 1.

**Verification.** Round 1, confirmed: onMouseMoved re-decides the axis on every move from the total offset (cloud_view.cpp:515-530), so any event where |dx| >= |dy|, including first jitter past the slop, sends a kind-2 pan edit during a pitch drag. Both kinds share editThrottle_.pending (controller.cpp:647-662), so a not-yet-sent ratio value is overwritten, although the local mirror has already applied it (:655). The spec fixes only the per-drag meaning of vertical and horizontal and documents no mid-gesture switching.

#### SER-068 — Blend and Tilt sliders do not show the state of the selected slot

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/resources/editor.uidesc:255-264`

**Problem.** Neither slider is ever set from the slot: Tilt opens at value 0, which stands for -12 dB/oct while the slot tilt is 0; both keep their position across slot changes; each Blend gesture latches the already blended slot as A.

**Consequence.** The controls show a wrong value after open or slot change, and dragging Blend back to 0 in a later gesture does not restore the spectrum from before the first blend.

**Evidence.** controller.cpp showSlot() updates only cloudView and slotBar; edit_sub_controller.cpp: message.a = kMinDb + value * (kMaxDb - kMinDb); controlBeginEdit sends kind 7 at every gesture.

**Suggested fix.** controller.cpp: register the tilt and blend sliders like slotBar (ViewSlots in EditorViews) and in showSlot() set tilt to (slotMirror_[slot].tiltDbPerOct - min) / (max - min) and blend to 0; call it after setComponentState too. Keep: absolute tilt semantics and per-window views.

**Failing test.** TEST_CASE "Seraphis_Editor_TiltSliderShowsSlotTilt" in plugins/seraphis/tests/unit/controller/: open the editor and assert the tilt slider normalized value is 0.5; set slot B tilt, switch slots, assert the slider follows.

**Verification.** Round 1, confirmed: Controller::showSlot (controller.cpp:574-579) sets only cloudView and slotBar, and controller.cpp never references kTiltTag or kBlendTag, so Tilt (editor.uidesc:262) stays at 0, which edit_sub_controller.cpp:170-175 maps to -12 dB/oct. The tilt display is wrong after open and after a slot change. The Blend half is mostly intended: the pristine A is latched per gesture by design (phase11 spec Q2, :669), although the slider keeping its position across slots is still misleading.

#### SER-069 — Changing Envelope Mode while a note sounds cuts it to silence, or jumps it to full level

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:581-593`

**Problem.** setEnvelopeMode switches envMode_ at once for all voices, sounding ones included. renderOneChunk then multiplies by growth_.getCurrentValue(), but a note that began in Standard mode never triggered the growth envelope, which is Idle at 0 (or holds an old value). In the other direction the factor is dropped at once, whatever its value.

**Consequence.** Standard to Growth on a held note: the excitation goes to 0 from one chunk to the next and stays there until the key is struck again. Growth to Standard during the rise: the note jumps to the sustain level. This happens on a menu change, on automation and when a preset with the other mode is loaded while notes are held.

**Evidence.** 'envMode_ = mode;' without a look at the voice state, and 'const float gGrowth = growth_.getCurrentValue(); ... const float g = velocity_ * gGrowth * mse_.process();'. Measured: held Standard note env 0.5512; in the first chunk after the switch 0.0000; 30 s later still 0.0000 with voice level 0.000000; back to Standard: 0.5512 in the next chunk.

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_voice.h: keep the requested mode in envMode_ and add activeEnvMode_, which noteOn copies from envMode_ before the gate (pushing the matching pre-sustain stage times into mse_ there) and resetRunState copies too. renderOneChunk and applyStage read activeEnvMode_; setEnvelopeMode applies at once only when !mse_.isActive().

**Failing test.** TEST_CASE "SeraphisVoice_EnvelopeModeChangeKeepsTheHeldNote" in dsp/tests/unit/systems/seraphis_voice_test.cpp: hold a Standard note to sustain, call setEnvelopeMode(Growth), render 1 s, assert getEnvelopeOutput() stays within 1e-3 of its value before; the same for Growth to Standard at half of the rise, asserting no chunk-to-chunk change above 0.02; then assert that the next note uses the new mode.

**Verification.** Round 1, confirmed: setEnvelopeMode (seraphis_voice.h:581-591) switches envMode_ and the stage times with no look at the voice state, and the engine pushes it to every voice (seraphis_engine.h:752). growth_ is triggered only in noteOn under Growth (seraphis_voice.h:545-547), so a held Standard note is multiplied by an Idle 0 (:1081-1088), and the reverse switch drops the factor in one chunk. The comment at processor.cpp:1535-1550 covers only the same-buffer note-on ordering, and FR-021 says nothing about sounding voices.

#### SER-070 — In Growth mode the sound keeps swelling after the key is released

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:1081-1088`

**Problem.** noteOff starts the release of the stage envelope, but the growth factor goes on rising along its S-curve. With a long release the early logistic rises much faster (about 10 / duration per second) than the release falls (time constant release / 9.2), so the product grows after note-off.

**Consequence.** A short tap with a short growth and the default 8 s release is almost silent while the key is down and then swells on its own: for a 1 s growth about 32 dB above the level at release, 0.6 s after the key went up.

**Evidence.** 'growth_.processBlock(n); const float gGrowth = growth_.getCurrentValue(); ... velocity_ * gGrowth * mse_.process()' runs the same way while mse_ is releasing. Measured, key held 0.1 s, release 8 s, velocity 127: growth 1 s: env 0.00761 at release, peak 0.30959 at 0.61 s after it; growth 3 s: 0.00186 to 0.07321 at 1.60 s; growth 5 s: 0.00100 to 0.02216 at 2.27 s.

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_voice.h, renderOneChunk Growth branch: call growth_.processBlock(n) only while !mse_.isReleasing(), so the factor is held at its value during the release. A repeat of the key continues the rise from there.

**Failing test.** TEST_CASE "SeraphisVoice_GrowthNeverRisesAfterNoteOff" in dsp/tests/unit/systems/seraphis_voice_test.cpp: Growth 1 s, release 8 s, noteOff after 0.1 s; assert that getEnvelopeOutput() per chunk never exceeds its value at note-off by more than 1e-4 during the next 3 s.

**Verification.** Round 1, confirmed: The Growth branch calls growth_.processBlock regardless of the release state (seraphis_voice.h:1081-1085) and multiplies it with the releasing mse_, whose release is exponential (multi_stage_envelope.h:453-457). FR-024 (phase7 spec.md:782-784) documents only that growth is not reset, not that the gain may rise after note-off. The rise appears when the growth duration is short against the release (1-5 s against 8 s); at the 10 s default growth (life_mod_params.h:65) it is negligible. I did not re-run the dB figures.

#### SER-071 — Spatial Growth: the positive half does nothing and the negative half switches the orbit off for good

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/processors/orbit_modulator.h:276-308`

**Problem.** The orbit radius starts at its maximum 1.0 and is clamped to [0.05, 1], so a growth above 0 has nothing to grow. A growth below 0 integrates down to 0.05 in about 9.5 / |growth| seconds and stays there; growth 0 holds whatever radius is left. The voice never restarts the radius on a note: only a steal or an engine reset does, and the orbit also runs down in idle voices.

**Consequence.** Values from 0 to +1 sound the same, although the tooltip says the orbit expands. With any negative value the movement is gone some seconds after the plugin starts, before the first note, for every note. After the knob is turned back to 0, or a preset with 0 is loaded without an engine reset, the radius stays at 5 % and Spatial Depth seems dead.

**Evidence.** initState: 'radius_ = 1.0;'; advanceControlStep: 'radius_ = std::clamp(radius_ + growth_ * kRadiusRate * dt, kRadiusMin, 1.0)'. Measured max |x| at depth 1 during a note struck after 30 s of idle: growth 0: 1.000, growth +1: 1.000, growth -1: 0.050, growth -0.5: 0.050. Tooltip: 'Orbit radius shrinks below zero and expands above'.

**Suggested fix.** dsp/include/krate/dsp/processors/orbit_modulator.h: add restartRadius(), which sets radius_ to kRadiusMin when growth_ > 0 and to 1.0 otherwise and leaves the phases alone. Call it in SeraphisVoice::noteOn when the voice is not sounding (!hasSounded_ or isFinished(), read before hasSounded_ is set), so every note runs its own inward or outward spiral. The 20 ms output smoother covers the change.

**Failing test.** TEST_CASE "SeraphisVoice_SpatialGrowthShapesEveryNote" in dsp/tests/unit/systems/seraphis_voice_test.cpp: depth 1, rate 0.5 Hz, 30 s of advanceLifeOnly, then a note. Assert max |azimuth| over the first 2 s is above 0.8 for growth -1 (today 0.05) and below 0.4 for growth +1 (today 1.0), and that for growth +1 it exceeds 0.9 between 10 and 14 s.

**Verification.** Round 1, confirmed: initState sets radius_ = 1.0, the clamp ceiling (orbit_modulator.h:276, 305-308), so positive growth has no effect, while negative growth integrates to 0.05 within 9.5/|g| s and growth 0 holds it there. SeraphisVoice::noteOn (seraphis_voice.h:529-549) never restarts the orbit; only reset or resetForSteal does, and idle voices keep ticking it through applySpatialStage (1179). The tooltip (editor.uidesc:545) promises expansion; the default of 0 limits the reach to users of this control.

#### SER-072 — Too few modes for the decay times on offer: released and frozen low notes settle on the nearest reverb mode, tens of cents out of tune

**Severity:** medium | **Verdict:** PLAUSIBLE | **Hunter:** lit-aether | **At:** `plugins/seraphis/src/engine/seraphis_engine_config.h:72`

**Problem.** Seraphis builds the network with 8 lines: 20,428 samples in total at the default size, 0.43 modes per Hz, and 0.11 at Size 0. Schroeder's rule asks for 0.15 x T60 modes per Hz: 0.6 for the default 4 s, 1.5 for 10 s, 9 for 60 s. Once the input stops, a feedback delay network can ring only at its own modes, on average 2.3 Hz apart here (9.4 Hz at Size 0), and Freeze holds them for ever.

**Consequence.** The tail of a bass or low-mid note drifts to the nearest strong mode, and Freeze keeps the wrong pitch. It is not masked by the known Size Breath pitch movement and remains after that is repaired. High notes are hardly affected.

**Evidence.** Code: `cfg.numChannels              = 8;`. Measured at 48 kHz, breath, tide and mod depth 0, sine notes C2 to C4 (25 semitones), strongest peak of a 2.7 s window from 0.5 s after the end: Freeze at Size 0.5: median 12, 80th percentile 37, max 160 cents off (C2 reads 63.2 instead of 65.4 Hz, -60 cents, unchanged for 48 s); Freeze at Size 0.25: median 35, 80th percentile 122 cents; 4 s tail at Size 0.5: median 10, 80th percentile 28, max 111 cents; at Size 0.25: median 20, 80th percentile 53, max 181 cents.

**Suggested fix.** seraphis_engine_config.h, makeSeraphisReverbConfig(): cfg.numChannels = 16 (already supported, 0.84 modes per Hz at the default size). Measured gain: 4 s tail at Size 0.5 max 111 -> 30 cents, 80th percentile 28 -> 20; Freeze at Size 0.25 median 35 -> 23 cents. Cost in this container: 1.3 % -> 2.1 % of real time. 16 lines do not make Freeze exact: that needs a hold that does not depend on the modes, for example a captured wet loop of 2 s or more with equal-power crossfades, or a phase-vocoder freeze. That is a product decision. The sound of all presets changes: refresh the fingerprints.

**Failing test.** TEST_CASE("Seraphis_ReverbTailKeepsPitch") in plugins/seraphis/tests/unit/: AetherReverb prepared with makeSeraphisReverbConfig, mix 1, breath, tide and mod depth 0, size 0.5, decay 4; for MIDI notes 36 to 60 play a 4 s sine with a 50 ms fade-out, take the strongest FFT peak of L + R from 0.5 s to 3.2 s after the end, require every note within 50 cents (today 111).

**Sources.** J. O. Smith, Physical Audio Signal Processing, 2010, online section 'Mode Density Requirement': M >= 0.15 * t60 * fs. He cites Schroeder and Logan 1961 for it; I did not open that paper.; S. J. Schlecht and E. A. P. Habets, Modal Decomposition of Feedback Delay Networks, IEEE Trans. Signal Processing, 2019 (arXiv 1901.08865), section IV-B: the spread of residue magnitudes makes the audible modal density considerably lower than the theoretical one.

**Verification.** Round 1, plausible: seraphis_engine_config.h:72 selects 8 lines, and aether_reverb.h:1705 sums to 20428 samples (about 0.43 modes/Hz), so a frozen or decaying FDN can only ring on sparse modes; half the mean spacing is tens of cents at C2. The cent figures were measured with breath, tide and mod depth at 0, no probe source is stored under probes/, and the defaults (mod depth 0.25, size breath 0.20) move the modes, so the size in normal use is unsettled. 8 lines is the phase 6 spec default, and 16 lines only reduces the effect.

#### SER-074 — Grains transposed up alias at full level: the capture ring is read faster than it was written with no low-pass

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2169-2176`

**Problem.** A grain reads the ring at ratio r (up to 4 from the Pitch knob, 8 with spread and drift) through two-point linear interpolation. For r > 1 everything in the source above fs / (2r) folds back. Resampling theory asks for a low-pass at the lower of the two Nyquist frequencies first; linear interpolation has none, its sinc^2 response only rolls off gently.

**Consequence.** With Atmos Pitch at +24 st all content above 5.5 kHz lands as inharmonic tones anywhere in the band; at +12 st all content above 11 kHz. Bright clouds (Glass, Metal, high Richness, or high notes) get a harsh, non-harmonic layer. No factory preset raises Atmos Pitch; the preset with Pitch Spread 0.50 reaches about +8 st.

**Evidence.** 'reader.indexAt(ageNow, newerOffset, idxL0[m], idxL1[m], fracL[m]);' followed directly by the two-point lerp in accumulateGrainSpanSIMD. Measured at 44.1 kHz with a -20 dB sine: 10 kHz at +24 st lands at 4.1 kHz with -27.6 dB, 8 kHz at +24 st at 12.1 kHz with -29.5 dB. A 7 kHz sine at -12 st, a correct transposition, reads -31.3 dB, so the alias is as loud as a wanted partial.

**Suggested fix.** atmosphere_engine.h: keep low-passed copies of the capture ring, cut at fs/4 and fs/8 (written in pass A of renderGrainChunk with a steep biquad cascade or half-band FIR), and let each grain choose its ring at birth from ratioMax (above about 1.19: fs/4 copy, above 2.4: fs/8 copy). To save memory the copies can be allocated only when the pitch range is used, or stored decimated by 2 and 4.

**Failing test.** TEST_CASE("AtmosphereEngine_TransposedGrainsDoNotAlias", "[atmosphere]") in dsp/tests/unit/systems/atmosphere_engine_spectral_test.cpp: pitch +24 st, no spread or drift, 10 kHz sine at -20 dB, 44.1 kHz; assert that the amplitude at 4.1 kHz is below -65 dB (today -27.6 dB) and that a 2 kHz sine at the same setting still gives 8 kHz within 1 dB of today's level.

**Sources.** J. O. Smith, Physical Audio Signal Processing, W3K Publishing, 2010, section 'Linear Interpolation Frequency Response': sinc^2 response, not flat in the passband, first side lobe only 26 dB down (https://ccrma.stanford.edu/~jos/pasp/Linear_Interpolation_Frequency_Response.html); J. O. Smith, Physical Audio Signal Processing, 2010, section 'Delay-Line Interpolation': linear interpolation sounds good when the signal bandwidth is small compared with half the sampling rate (https://ccrma.stanford.edu/~jos/pasp/Delay_Line_Interpolation.html)

**Verification.** Round 1, confirmed: Grains advance by ratio up to 8 (atmosphere_engine.h:2096-2110) and read the ring through two-point weights from LinearReader::indexAt (atmosphere_engine.h:2169-2174) with no band-limiting, and neither that header nor the Phase 5 spec documents aliasing as accepted. Resampling theory makes content above fs/(2r) fold back with only the weak linear-interpolation rolloff, so the mechanism is certain; I did not rerun the quoted dB figures and found no probe file for them. It needs Pitch or Pitch Spread raised (default 0) and source energy above 5.5 to 11 kHz, so it is an edge-setting defect.

#### SER-075 — Chamber rings flat of the played note, 10 to 33 cents at the default and up to 2.6 semitones with Damping up

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3130-3143`

**Problem.** Each comb of Chamber has a one-pole low-pass in its loop, and that filter delays the signal by about d / (1 - d) samples at low frequencies: 1.05 samples at the default Damping 0.25 (d = 0.51) and up to 19 samples at Damping 1 (d = 0.95). The comb delay is set to 1 / f without subtracting it. Karplus-Strong tuning must include the delay of every filter in the loop; the Strings material does this in its retune().

**Consequence.** The resonances of Chamber lie below the partials that drive them, more so for high notes, and the Damping knob also detunes the body. At 880 Hz and Resonance 1 the steady level of a sine on the note falls from -27.4 dB (Damping 0) to -38.2 dB (Damping 0.25), and the ring after note-off is audibly flat.

**Evidence.** `comb_.setFundamental(f0);` followed by `comb_.setCombDamping(n, dampEff);`; comb_filter.h: `const float damped = (1.0f - damping_) * delayed + damping_ * dampingState_;`. Measured ring frequency after a sine on the note stops (48 kHz, Resonance 1): Damping 0.25: -5 cents at 130.8 Hz, -10 at 261.6, -20 at 523.3, -33 at 880. Damping 1: -85, -156 and -261 cents at 130.8, 261.6 and 523.3 Hz. Predicted for C4 at the default: 1.05 / 183.5 samples = -9.9 cents.

**Suggested fix.** continuous_body.h, configureNonModalSlot and applyNonModalRetune: compute the delay per comb as before (combTauSec), subtract the phase delay of the one-pole at the comb frequency, D = atan(d * sin(w) / (1 - d * cos(w))) / w samples with w = 2*pi*f/fs, and push it with comb_.setCombDelay(n, ms) (this selects Custom tuning, so drop the setTuningMode / setFundamental / setSpread calls). Keep the delay at 1 sample or more. Keep combTauSec, the real loop time, as the input of the feedback solve. Recompute when dampEff changes; the existing dirty gate already covers it.

**Failing test.** TEST_CASE "ContinuousBody_ChamberRingsAtTheNote" in dsp/tests/unit/systems/continuous_body_test.cpp: Chamber, Resonance 1, cloud mix 0, a sine at the note for 3 s, then silence; the peak of the spectrum 20 to 320 ms after the stop must be within 3 cents of the note at 130.8, 261.6 and 523.3 Hz for Damping 0, 0.25 and 0.5 (today up to -20 cents and more).

**Sources.** J.O. Smith, Physical Audio Signal Processing, 2010, 'The Extended Karplus-Strong Algorithm' (read): the loop has a string-damping filter H_d and a separate string-tuning allpass H_eta, so that the whole loop delay equals the period N; D.A. Jaffe, J.O. Smith, 'Extensions of the Karplus-Strong Plucked-String Algorithm', Computer Music Journal 7(2), 1983 (not opened; cited by the page above)

**Verification.** Round 1, confirmed: The comb delay is 1/f while the loop also holds the one-pole at comb_filter.h:346-347 (and :387), and configureNonModalSlot and applyNonModalRetune (continuous_body.h:2617, :3135) never subtract its phase delay. My ring measurement on ContinuousBody Chamber, Resonance 1, reproduces the figures: at default Damping 0.25 -5, -10, -20 and -33 cents at 130.8, 261.6, 523.3 and 880 Hz, and -85, -156 and -265 cents at Damping 1. The default Damping parameter is 0.25 (body_params.h:83) and no comment or spec line makes the detune intended.

#### SER-076 — Atmos Freeze Mix mutes the grain layer while Freeze is off

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** macros-parameters | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2810-2815`

**Problem.** The freeze crossfade runs whether or not anything is frozen; an unfrozen SpectralFreezeOscillator outputs zeros, so Freeze Mix m just scales the grains by 1-m.

**Consequence.** Raising 'Atmos Freeze Mix' without the Freeze toggle turns the atmosphere down, and silences it completely at 100 %.

**Evidence.** atmosphere_engine.h:2812-2814 `wetGain = 1.0f - mix; sampleL = sampleL * wetGain + freezeL_[i] * mix;`; SpectralFreezeOscillator::processBlock: `if (!frozen_) { std::fill_n(output, numSamples, 0.0f); return; }`.

**Suggested fix.** plugins/seraphis/src/processor/processor.cpp, buildVoiceParams(): pass atmosFreezeMix = 0 while kAtmosFreezeId is off and bump voiceParamGeneration_ when the freeze flag changes in pushGlobalParams() (or gate the ramp target on the frozen state inside AtmosphereEngine).

**Failing test.** TEST_CASE "Seraphis_FreezeMixWithoutFreezeLeavesAtmosphere" in plugins/seraphis/tests/integration/param_reach_test.cpp: render with Freeze off at Freeze Mix 0 and 1.0, same seed; assert the outputs are equal within 1e-6.

**Verification.** Round 1, confirmed: finishChunk scales the grains by 1-mix whenever the prepare-time freezeEnabled_ is set (atmosphere_engine.h:2810-2815), which the voice sets true (seraphis_voice.h:115), and an unfrozen oscillator writes zeros (spectral_freeze_oscillator.h:366-368). The processor passes the raw parameter (processor.cpp:3449) and the engine forwards it regardless of the Freeze toggle (seraphis_engine.h:772), so 100 % silences the atmosphere with Freeze off or after releasing it. Phase 5 FR-052 describes a grain/drone crossfade and does not say it should mute while nothing is held.

#### SER-078 — Cloud Drift Depth reads up to 50 cents but moves the audible partials by 1 to 2 cents; Drift Smoothness and Mutation stay inaudible too

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1238-1242`

**Problem.** Two things shrink the drift. Each partial gets depth * (n / 64) * u with u between 0.5 and 1, and the 64 is fixed, so partials 1 to 8 get at most 1/64 to 8/64 of the knob; at the default Richness only 12 partials sound at all. In addition every walk starts at exactly 0 when the cloud is reset (resetDriftLanes(), line 2058) and, at the default smoothness, has a time constant of 15 s, so a voice needs many seconds to reach even that. The mutation bank has the same cold start with a fixed 15 s time constant.

**Consequence.** Turning Drift Depth from 0 to 100 % is not heard, Drift Smoothness then has nothing to act on, and Mutation is hard to hear within a normal note. The Entropy macro relies on this row, and the four presets that store Drift (Paper Sky 12 cents, Slow Weather 15, Undertow 20, Aeolian Voices 30) get well under 1 cent on their low partials.

**Evidence.** Code: 'driftAmount_[i] = std::pow(indexTerm, kDriftIndexExponent) * u;' with kDriftIndexExponent = 1. Plugin read-back at 100 %: 0.65 cents RMS, 4.14 cents peak over the first 32 partials (diluted, as only 12 are active). Own run of HarmonicCloud at Richness 1, depth 50 cents, 4 seeds: partials 1 to 8 0.63 to 0.80 cents RMS in the first 4 s, 0.86 to 1.35 up to 16 s, 1.09 to 1.68 after a minute; mutation lane RMS 0.22 to 0.24 in the first 4 s against 0.45 to 0.51 settled. Sweeps 0 to 100 %, dry cloud: Drift Depth 0.62 dB, Drift Smoothness 0.81 dB, Mutation 1.27 dB band change, all under the threshold of 1.86 dB.

**Suggested fix.** harmonic_cloud.h: lower kDriftIndexExponent from 1.0 to 0.35, which gives partial 1 a share of 0.23 and partial 8 a share of 0.48 and keeps the bound driftAmount_ <= 1, so 50 cents stays the true maximum. In reset(), after the lanes are cleared, start each lane from its settled distribution: walk = kDriftInternalStd * (three nextFloat() draws of its own stream summed), smoothTgt and smoothCur set to the clamped walk; the voice is silent there, so nothing steps. HarmonicCloud_DriftLaneMatchesBrownianDrift compares with a BrownianDrift that starts at 0 and needs the same start. It changes the sound of every patch with Drift or Mutation above 0, so it needs the user's ear.

**Failing test.** TEST_CASE("HarmonicCloud_DriftDepthReachesTheLowPartials") in dsp/tests/unit/systems/harmonic_cloud_test.cpp: depth 50 cents, smoothness 0.5, Richness 0.6, 8 seeds, 0 to 8 s after noteOn(). Assert that the RMS of getPartialDriftDetune() in cents over partials 1 to 8 is at least 5 (today about 1) and that no value exceeds 50.

**Verification.** Round 1, confirmed: harmonic_cloud.h:1236-1242 scales drift by (n/64)*u and the lane RMS is 0.5 (kDriftInternalStd, :156), so at 50 cents partials 1-8 settle at about 1.5 cents RMS, and the C_param/D_drift rows in probes/audit_audibility-results.txt match. The law itself is a documented decision (phase2 spec FR-022/Q8, upper partials wander more), but the knob being near-inaudible does not follow from it; high partials at high Richness still move more. The cold start is only after a cloud reset and is then kept across notes (idle voices do not advance the lanes, seraphis_voice.h:1175-1188).

#### SER-079 — Factory presets differ by up to 20 dB in loudness: Distant Choir, Iron Lung, Approach Vector and Struck Ice are far too quiet, Warm Static far too loud

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/seraphis_preset_defs.h:479-500`

**Problem.** Only one of the 42 presets sets Master Gain (line 1042). The others keep the default although their settings change the level strongly: a high Aether Mix (Distant Choir 75 % plus Dream 60 %) lowers it because the wet signal is about 14 dB under the dry one, Body Input AGC off (Iron Lung) takes away the make-up gain, and Resonator Bypass (Warm Static) leaves the cloud at full level. No test compares the levels of the presets.

**Consequence.** Stepping through the browser jumps by 17 dB between Distant Choir and Warm Static in the same Pads category. A listener sets the volume for one and is startled or hears next to nothing at the next.

**Evidence.** K level against the bank median, one note / triad: Vast -13.1 / -12.5, Distant Choir -10.5 / -10.1, Event Horizon -10.3 / -10.3, Iron Lung -8.1 / -7.5, Approach Vector -7.7 / -7.6, Struck Ice -6.5 dB (one note), Warm Static +6.5 / +7.9 dB. Bank range -37.9 to -18.2 dB for one note.

**Suggested fix.** After the Aether Freeze, Saturation and body level findings are fixed, measure again and set kMasterGainId in tools/seraphis_preset_defs.h for each preset more than 4 dB from the median (normalized value = linear gain / 2, at most +6 dB). Where +6 dB is not enough (Distant Choir), lower its Aether Mix or raise its dry level as well. Then run the preset generator.

**Failing test.** TEST_CASE("Seraphis_PresetSweep_LoudnessWithinBand", "[seraphis][preset][sweep]") in plugins/seraphis/tests/integration/preset_render_sweep_test.cpp: K-weighted level of note 57 held 12 s over the sustain windows for every preset; assert that each lies within 6 dB of the bank median (today seven do not).

**Verification.** Round 1, confirmed: kMasterGainId is set by only one of the 42 presets (tools/seraphis_preset_defs.h:1042, Restless, +1.09 dB), and specs/seraphis-audit/probes/audit_audibility-presets.csv gives the quoted levels: Warm Static -18.2, Distant Choir -35.2, Vast -37.9 dB against a -24.7 median, with seven presets outside +-6 dB. The preset sweep cases (preset_render_sweep_test.cpp:653-1975) have no cross-preset level bar, and I found no phase spec decision that wants this spread. I relied on the probe's K-level numbers without re-rendering; the per-cause attributions (Aether Mix, AGC off, bypass) were not isolated.

#### SER-080 — Wander Depth and Wander Rate are inaudible, also in Wander Lamp, the preset named after them

**Severity:** medium | **Verdict:** PLAUSIBLE | **Hunter:** measured | **At:** `plugins/seraphis/src/processor/processor.cpp:2996-3006`

**Problem.** Wander only scales the side signal by 1 + depth * walk * 0.5. The walk has a standard deviation of 0.5 and starts at 0, so at full depth the side moves by about 25 %, some 2 dB. The side is small to begin with (left/right correlation 0.80 on the default patch), so the image hardly changes. At the slower half of the Rate range the walk also needs 15 to 30 s to leave 0.

**Consequence.** Two knobs without a result. Motion/Wander Lamp ('a wandering image') and Motion/Spiral Arms sound the same with the wander stage off, and the Entropy macro's wander row is lost too.

**Evidence.** Code: 'fxWidthBase_ + depthW * driftW * kWanderWidthSpanPercent' with kWanderWidthSpanPercent = 50. Rate swept over its range at Depth 100 %, 16 s: balance 0.52 dB, correlation 0.07, fine spectrum 0.26 dB, each under its threshold (1 dB, 0.15, 1.5 dB) and under the seed spread. Wander section removed: Wander Lamp 0.18 dB band and 0.03 correlation, Spiral Arms 1.48 dB and 0.07. The Depth sweep alone proves less, because the probe ran it at the slowest rate.

**Suggested fix.** processor.h: raise kWanderWidthSpanPercent from 50 to 150; the existing clamp to MidSideProcessor::kMinWidth / kMaxWidth still bounds the width, and at depth 1 it then typically covers 25 to 175 %. Limit the lower end to 20 % so that it never becomes mono. Re-check the monotone side-level test of the Entropy macro in effects_chain_test.cpp and the mono loss.

**Failing test.** TEST_CASE("Seraphis_WanderMovesTheImage", "[seraphis][effects]") in plugins/seraphis/tests/integration/effects_chain_test.cpp: default patch, triad held 40 s, Wander Depth 1 and Rate 0, same render with Depth 0. Assert that the side/mid level ratio in 0.5 s windows, taken relative to the render without wander, spans at least 8 dB.

**Verification.** Round 1, plausible: The code is as stated (processor.cpp:3001-3006): with walk std 0.5 and span 50 the side signal moves about +/-25 % at 1 sigma (about -2.5/+1.9 dB), and the probe figures match audit_audibility-results.txt:241-242 and 273-274. The span is a documented choice (processor.h:213-218; specs/seraphis-phase10-effects/spec.md:135: width typically 75-125 %), so this is a tuning shortfall rather than a wiring error. Whether it is truly inaudible rests on window-averaged probe thresholds that a slowly moving width can slip under, which I could not settle by ear.

#### SER-081 — 38 of 42 factory presets never leave their first spectrum, 'Slow Weather' (four states) included

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `tools/seraphis_preset_defs.h:1077-1096`

**Problem.** Travel Mode defaults to External and Position to 0, and External only moves towards Position. A preset that sets states, a state count or a travel rate without Position, Spline or the Bloom macro therefore stays on state 1. Only four presets set one of these three: lines 431 (Bloom macro), 747 and 989 (Position) and 1014 (Spline).

**Consequence.** Slow Weather is described as 'All four states in play, crossed at a geological rate' and plays Choir only; Metal, Breath and Bell never sound. In the other 37 the second spectrum, chosen as one of the preset's 'distinctness axes', is silent, and the instrument's main feature, the spectral journey, is missing from nearly the whole factory bank.

**Evidence.** Slow Weather sets kMorphStateCountId 1.0, four states and kMorphTravelRateId 0.02 j/s, but neither kMorphTravelModeId nor kMorphPositionId. advanceTravel() (spectral_morph_engine.h:713) uses `target = targetPosition_`, here 0, so position_ stays 0.

**Suggested fix.** tools/seraphis_preset_defs.h: give Slow Weather {kMorphTravelModeId, 1.0} with a long waypoint interval (for example 20 s) and a rate that reaches the outer states, and review the other External presets one by one: Spline where the description promises movement (the Motion and Choirs categories first, Orbit Study included), External where a parked spectrum is meant. Then regenerate the presets with seraphis_preset_generator. Add a rule to the preset tests so that the gap cannot return.

**Failing test.** TEST_CASE "Seraphis_MultiStatePresetsTravel" beside the factory preset tests in plugins/seraphis/tests/integration: for each preset with state count above 2, load it, hold note 60 for 120 s and assert that getTravelPosition() of the sounding voice covers a range of at least 1.0. Slow Weather reads 0.0 today.

**Verification.** Round 1, confirmed: External travel only slews towards targetPosition_ (spectral_morph_engine.h:713-735), which is the Position parameter (default 0, processor.cpp:3481) plus the Bloom macro row (seraphis_macro_matrix.h:305-309, applied at :778); travel rate and state count never move it. Only the presets at tools/seraphis_preset_defs.h:431, 747, 989 (Position 1.5, then parked) and 1014 (Spline) set one of these, so the other 38 stay on slot 0. Slow Weather (:1077-1095) sets four states and a rate but no mode or position, contradicting its description 'All four states in play'.

#### SER-082 — Changing to a spectrum with fewer partials cuts the upper partials at once instead of fading them over 2 s

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `dsp/include/krate/dsp/systems/spectral_morph_engine.h:653`

**Problem.** interpolate() sets outCount_ from the new slots only. During the 2 s state-change fade the amplitudes above that count still hold the departing spectrum, but the cloud is handed outCount_ and zeroes everything above it.

**Consequence.** With Position on the last state, choosing Organ (9 partials), Shimmer (16), Bell (24) or Hollow (32) in place of a 64-partial state, or loading a preset whose first two states are both short while notes ring, drops the upper partials within about 2 ms and then fades only the rest. The header promises an absorption fade for this case.

**Evidence.** Line 653 `outCount_ = max(slotNumPartials_[a], slotNumPartials_[b])`; harmonic_cloud.h setSpectralTarget: `a = (i < count) ? amplitudes[i] : 0.0f`. Measured, Metal/Glass to Organ/Organ: before, count 64 with energy 1.000, of which 0.464 above partial 9. One 64-sample chunk later isStateFadeActive() is true, count is 9 and the energy handed over is 0.536.

**Suggested fix.** spectral_morph_engine.h: add a member departCount_. In armStateFade() set departCount_ = outCount_ (the count of the last emitted chunk). At the end of applyAbsorption(), while fadeX_ < 1, set outCount_ = std::max(outCount_, departCount_). When the fade ends, interpolate() gives the short count again, with the departed amplitudes at zero. Overlapping fades work because outCount_ already holds the larger count when the second one is armed. Initialise departCount_ to 0 in reset().

**Failing test.** TEST_CASE "SpectralMorphEngine_ShrinkingStateFadesUpperPartials" in dsp/tests/unit/systems/spectral_morph_engine_test.cpp: slots Metal and Glass, run 200 chunks, set both slots to Organ, then per chunk sum the squared output amplitudes over [0, getOutputCount()). Assert that no amplitude slot, read as 0 above the count, changes by more than kMaxAmpDeltaPerChunk in one chunk during the 2 s, and that the count is 9 after the fade. Second arm: one slot edit at position 1.

**Verification.** Round 1, confirmed: spectral_morph_engine.h:653 takes outCount_ from the bracketing slots only, while applyAbsorption (:697-708) keeps the departing amplitudes in all 64 entries. harmonic_cloud.h setSpectralTarget writes 0 above count and smooths with kAmpSmoothTimeSec = 2 ms (:166), and seraphis_voice.h:1066 passes getOutputCount(), so the upper partials drop at once instead of over the FR-047 fade. It needs both bracketing states to be short (or Position on the last state), so it is limited to those settings.

#### SER-083 — Setting Entropy to 0 switches dead partials back on in one step, the fundamental included

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `dsp/include/krate/dsp/processors/entropy_processor.h:293-295`

**Problem.** The exact-zero fast path returns before the lifecycle factor is applied. A partial that is dying, dead or coming back is therefore multiplied by its factor at Entropy 0.01 and not at all at Entropy 0. The comment calls this observable but bounded by 5 s; it bounds the duration, not the size of the step.

**Consequence.** Pulling Entropy down from the top of its range to 0, or loading a zero-entropy preset while notes ring, makes the missing partials jump in, smoothed only by the cloud's 2 ms. On a spectrum with a strong fundamental this is a thump. Raising Entropy again within the same 5 s drops them just as suddenly.

**Evidence.** `if (entropy_ == 0.0f) { return; }` precedes applyStages(), which holds `amplitudes[i] *= life_[i]`. Measured on Sine Stack at Entropy 1: 5.4 partials below half level on average (13 at most), the fundamental 11.9 % of the time. With the fundamental dead, its amplitude is 0.000 at Entropy 0.01 and 0.783 one 64-sample chunk after Entropy 0, which is 31 times kMaxAmpDeltaPerChunk (0.025).

**Suggested fix.** entropy_processor.h, processChunk(): take the fast path only when no lifecycle is in flight. Let advanceLifecycles() count the partials whose phase_ is not Alive into a member lifecyclesInFlight_ (0 in clearDynamicState()) and test `entropy_ == 0.0f && lifecyclesInFlight_ == 0`. Otherwise run applyStages(): with all four weights at 0 it changes nothing but the life_ factor, so the running fades finish and the output is bit-identical to the input again within 5 s.

**Failing test.** TEST_CASE "EntropyProcessor_ZeroEntropyFinishesLifecyclesWithoutStep" in dsp/tests/unit/processors/entropy_processor_test.cpp: amplitudes all 1, Entropy 1, advance until getLifeAmplitudeFactor(0) is 0, call setEntropy(0). Assert that amplitude 0 changes by at most 0.01 per 64-sample chunk, reaches exactly 1 within 5 s, and that from then on the arrays pass through bit-identical.

**Verification.** Round 1, confirmed: processChunk advances the lifecycles and then returns at entropy_ == 0.0f before applyStages (entropy_processor.h:279-296), which is the only place life_[i] multiplies the amplitude (829), so a Dead partial goes from factor 0 to 1 in one chunk, smoothed only by the cloud. The comment at 286-292 admits the skip and bounds only its duration, while advanceLifecycles' own note (D5) says such a step must not happen. It needs entropy above 0.75 followed by exactly 0 while notes sound.

#### SER-084 — Morph Bloom reaches only 60 % of its range because the 0.6 factor is applied twice

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `plugins/seraphis/src/parameters/morph_params.h:59-60`

**Problem.** The parameter runs from 0 to kMaxBloomFraction (0.6), but SpectralMorphEngine::setBloom() expects 0 to 1 and multiplies by kMaxBloomFraction itself. Full knob gives 0.6 * 0.6 = 0.36.

**Consequence.** At the knob's maximum the first partial completes its change at 64 % of the segment instead of the designed 40 %, so the ordering of the partials stays weak, and the display shows 0.60 for a value the engine treats as 60 %.

**Evidence.** morph_params.h `kMorphBloomMax = static_cast<double>(SpectralMorphEngine::kMaxBloomFraction)`; spectral_morph_engine.h `bloom_ = std::clamp(bloom, 0.0f, 1.0f)` and line 636 `e = 1.0f - bloom_ * kMaxBloomFraction * lead`.

**Suggested fix.** morph_params.h: set kMorphBloomMax = 1.0 and show the value in percent in formatMorphParam(). The state stores the plain value, so saved projects and presets keep their sound and the knob appears at 60 % of its travel for a stored 0.6. Recorded automation of ID 401 becomes stronger; mention it in the changelog. Update the parameter tables in the tests that pin 0.6.

**Failing test.** TEST_CASE "Seraphis_MorphBloomReachesEngineFullScale" in plugins/seraphis/tests/integration/param_reach_test.cpp: set kMorphBloomId to 1.0, process a block and assert getVoice(0).morph().getBloom() == 1.0f (0.6 today).

**Verification.** Round 1, confirmed: morph_params.h:59-60 caps the parameter at kMaxBloomFraction (0.6), while spectral_morph_engine.h:343 expects 0 to 1 and :636 multiplies by 0.6 again, so the knob maximum gives e_1 = 0.64 instead of the 0.4 of phase3 FR-051. The phase9 spec table (:619) lists 0 to 0.6 but gives no reason for it, so this reads as a spec-carried error and not a deliberate limit.

#### SER-085 — Morph Sync only sets a speed limit: Spline waypoints stay in free seconds, and the short note values are all the same

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** morph-entropy | **At:** `plugins/seraphis/src/processor/processor.cpp:3843-3845`

**Problem.** The synced value is written to the travel rate, which is only the maximum slew. In Spline mode the movement comes from Waypoint Interval, which ignores the tempo. In External mode the morph glides once to Position and stops. The rate is also limited to 1 journey per second.

**Consequence.** With Sync on and '1 Bar' selected nothing repeats or turns on the bar. At 120 BPM 1/16, 1/8, 1/4 and 1/2 all give the same one-second journey, although the menu shows four different values.

**Evidence.** `rate = clamp(tempoBPM / (60.0 * beats), kMinTravelRate, kMaxTravelRate)` with kMaxTravelRate = 1.0: at 120 BPM the beats 0.25, 0.5, 1 and 2 give 8, 4, 2 and 1, all limited to 1. buildVoiceParams() takes morphWaypointSeconds from waypointSeconds alone.

**Suggested fix.** processor.cpp, updateSyncedTravelRate() and buildVoiceParams(): while sync is on with a valid tempo, also derive morphWaypointSeconds = 60 * beats / tempoBPM, so that a Spline journey reaches a new waypoint once per chosen value (SplineTrajectory limits it to 0.5-30 s), and bump voiceParamGeneration_ when it changes. Values shorter than the 0.5 s and 1 s limits cannot be honoured: either remove 1/16 and 1/8 from the meaning of the menu by showing the effective value, or extend the list at the long end. Dropdown indexes are saved, so entries must not be reordered. Ask the user which is wanted.

**Failing test.** TEST_CASE "Seraphis_MorphSync_SetsSplineWaypoints" in plugins/seraphis/tests/unit/morph_sync_test.cpp: Spline mode, sync on, '1 Bar', 120 BPM, 4/4. Assert getVoice(0).morph().getWaypointInterval() is 2.0 s with Waypoint Interval set to 7 s, 4.0 s at 60 BPM, and 7 s again with sync off.

**Verification.** Round 1, confirmed: The synced value only replaces morphTravelRate (processor.cpp:3410-3414, 3843-3845), which is just a slew cap in advanceTravel (dsp/include/krate/dsp/systems/spectral_morph_engine.h:727), while Spline waypoints stay on waypointSeconds. With kMaxTravelRate = 1.0 (:102), 1/16 to 1/2 at 120 BPM (rates 8, 4, 2, 1) all give 1.0. specs/seraphis-phase9-parameters/spec.md C-7 specifies the rate formula and the clamp, but says nothing about the menu values collapsing or Spline mode not following the tempo.

#### SER-086 — The send drain stops while echoes are still inside the delay, and they come out late at the next engage

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `plugins/seraphis/src/processor/processor.cpp:3200-3209`

**Problem.** When Delay Mix goes to 0 the send keeps running for at most 2 s, or until the peak of its last output chunk is below 1e-6. The output chunk is also silent when the first echo has not come out yet, so the drain ends after one or two cells with a full delay line. The bypassed send is then paused, not running. On a re-engage within 2 s nothing is cleared, and the paused echo continues from where it stopped. A freeze-forced engage never clears it, however long ago it was ('&& !freezeOn').

**Consequence.** Automating Delay Mix as a send throw with a long delay time puts the echo off the beat by the length of the pause. After a freeze engage, audio of any age comes back when the freeze is released.

**Evidence.** '} else if (fxDrainRemaining_ <= 0 || fxDrainPeak_ < kFxSendDrainFloor) { fxSendState_ = FxSendState::Bypassed; fxBypassedSamples_ = 0;' and 'fxResetDue_ = std::cmp_greater(fxBypassedSamples_, fxSendDrainSamples_) && !freezeOn;'. Measured, Delay Time 1000 ms, mix to 0 at 0.3 s after the note: the echo starts 1599 ms after the note when the mix was 0 for 0.5 s, 2098 ms for 1.0 s and 2899 ms for 1.8 s (1100 ms without the excursion). Mix 0 for 20 s, freeze on for 1 s, mix 1, freeze off: a -48.8 dB echo of the 20 s old note.

**Suggested fix.** processor.cpp, updateEffectsBypassState(), Draining arm: take the energy exit only after the output has been below kFxSendDrainFloor for as long as the longest bin delay in force (base or synced time + spread, clamped to the prepared maximum, + fxSendChunk_ + the FFT size), counted in a new member fxDrainQuietSamples_ that is cleared when a chunk is above the floor and on Active -> Draining. In the Bypassed arm set fxResetDue_ whenever the drain ended by its time limit with sound left, and also for a freeze-forced engage after the window: the freeze waits for 2048 live samples anyway, so it captures the live bus. The arm of param_cadence_test.cpp (about line 1436) that requires 0 resets on a freeze-forced engage has to be changed with it.

**Failing test.** TEST_CASE "Seraphis_SendExcursionKeepsEchoTime", plugins/seraphis/tests/integration/effects_chain_test.cpp: Delay Time 1000 ms, feedback 0, Aether mix 0, a 100 ms note, mix to 0 at 0.3 s and back to 1 after 0.5 s. Assert that the echo onset is within 15 ms of a render without the excursion (today 499 ms late).

**Verification.** Round 1, confirmed: The Draining arm leaves as soon as one output chunk peaks below 1e-6 (processor.cpp:3204-3206, 2800-2809), which is also true while the first echo is still inside a long delay line; the Bypassed send then stops running, and a re-engage within the 2 s window, or any freeze-forced engage, skips the reset (processor.cpp:3161), so the held audio resumes late. The phase 10 spec intends an energy-based early exit for a decayed tail and no reset on a freeze engage (specs/seraphis-phase10-effects/spec.md drain protocol), not the replay of undelivered echoes. I did not rerun the onset measurements.

#### SER-087 — Delay Spread has no effect above 2000 ms in total: at Delay Time 2000 ms the knob is nearly dead

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `plugins/seraphis/src/processor/processor.cpp:742`

**Problem.** The send is prepared with the default maxDelayMs of 2000, which also bounds the per-bin delay lines. Delay Time (0 to 2000 ms) plus Delay Spread (0 to 2000 ms) can ask for 4000 ms; ringFrame() silently clamps every bin to 2000 ms.

**Consequence.** With long delay times the spread collapses: all high (or low) bins pile up at 2000 ms instead of fanning out, and the displayed spread is not what plays.

**Evidence.** 'spectralDelay_.prepare(sampleRate_, bound);' and 'std::min(delay, ringMaxDelay_)'. Measured energy centre of the echo of one C4 note for spread 0 / 500 / 1000 / 2000 ms: Delay Time 250 ms 583 / 898 / 1213 / 1855 ms; Delay Time 1000 ms 1326 / 1650 / 1967 / 2336 ms; Delay Time 2000 ms 2324 / 2336 / 2336 / 2336 ms.

**Suggested fix.** processor.cpp setupProcessing(): call spectralDelay_.prepare(sampleRate_, bound, kFxDelayTimeMaxMs + kFxDelaySpreadMaxMs). Delay Time stays limited to 2000 ms by its parameter and the longest synced value is 1/8T, so only the spread gains range. Raise kFxSendDrainMs (processor.h line 193) to the same sum, because its comment ties it to the longest delay.

**Failing test.** TEST_CASE "Seraphis_DelaySpreadReachesItsRangeAtLongTimes", plugins/seraphis/tests/integration/effects_chain_test.cpp: one short C4 note, feedback 0, energy centre of the isolated return for spread 0 and 2000 ms. Assert that the shift at Delay Time 2000 ms is within 10 % of the shift at 250 ms (1272 ms; today 12 ms).

**Verification.** Round 1, confirmed: prepare() is called without a third argument (processor.cpp:742), so maxDelayMs stays 2000 (dsp/include/krate/dsp/effects/spectral_delay.h:142, 186-190), and ringFrame clamps every per-bin delay to that many frames (:997-998, :1144-1146). Delay Time and Delay Spread each range 0-2000 ms (phase 10 spec IDs 1411/1412) and spread adds a non-negative offset per bin, so at Delay Time 2000 ms the spread has essentially no effect.

#### SER-088 — Master Gain does not turn down a frozen or ringing send

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process-effects | **At:** `plugins/seraphis/src/processor/processor.cpp:2538-2542`

**Problem.** Master Gain is multiplied onto the reverb return before the send reads the bus. Whatever is already inside the send is no longer under the fader, and a frozen spectrum stays there for ever.

**Consequence.** With Spectral Freeze on, moving Master Gain to 0 leaves the plugin sounding at unchanged level; with high feedback the delay tail ignores the fader while it rings.

**Evidence.** 'wetL_[s] *= g;' runs before 'runSendStage(wetL_.data(), wetR_.data(), n);'. Measured: note frozen with mix 1, output -29.5 dB before and still -29.5 dB from 1 to 4 s after Master Gain went to 0.

**Suggested fix.** processor.cpp renderSlice(): run the send on the bus before the master gain loop, then apply the gain loop, then runWanderStage() and processOutputStage(). Everything the limiter sees is still scaled by one fader before the limiter, as the order comment wants. At Master Gain 100 % the sound does not change. The section 'step 4 follows step 3' of effects_chain_test.cpp keeps its 6.02 dB statement only within the linear range of the feedback limiter and needs a look.

**Failing test.** TEST_CASE "Seraphis_MasterGainControlsFrozenSend", plugins/seraphis/tests/integration/effects_chain_test.cpp: freeze a held note with delay mix 1, release it, wait 6 s, set ID 0 to 0. Assert that the output RMS from 0.5 s later is below -100 dBFS (today -29.5 dBFS).

**Verification.** Round 1, confirmed: processor.cpp:2541-2544 applies master gain before runSendStage (:2591), which only adds the delay return into the bus (:2873-2879) under its own mix ramp, so nothing after the send is under the fader and a frozen or ringing send keeps sounding at Master Gain 0. spec phase10 C-1 (spec.md:506) chose post-fader send so that master gain stays one scalar on everything the limiter sees, and that claim is false for frozen or fed-back energy. It needs the send engaged, with Spectral Freeze for the indefinite case; I did not re-measure the -29.5 dB.

#### SER-090 — A higher velocity on a repeated note steps the excitation gain in one sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:541`

**Problem.** noteOn writes velocity_ at once and renderOneChunk multiplies it into the gain of a voice that is already sounding (`velocity_ * mse_.process()`). The legato envelope does not move, so the whole velocity difference arrives as one step. The body hides most of it, but not with the resonator bypassed, with a low Body Mix, or with the Chamber material.

**Consequence.** A click when a held or releasing note is struck again with a different velocity, strongest in patches where the cloud is heard directly.

**Evidence.** seraphis_voice.h:1091 `const float g = velocity_ * mse_.process();`. Measured, E2 held at velocity 20 and struck again at 127: largest sample-to-sample step 0.0106 before and 0.464 at the retrigger with resonator bypass on; 0.0013 before and 0.143 with Body Mix 0. Chamber material, fully wet: energy above 6 kHz rises from -108 to -43.5 dB. Glass, fully wet: no larger step (0.0125).

**Suggested fix.** SeraphisVoice: make velocity_ the target of a OnePoleSmoother (about 10 to 20 ms, configured in prepare) and multiply the smoothed value in both branches of renderOneChunk; snap it to the target in noteOn when !mse_.isActive() and in resetRunState().

**Failing test.** TEST_CASE("SeraphisVoice_VelocityChangeOnRetriggerIsClickless") in dsp/tests/unit/systems/seraphis_voice_test.cpp: resonator bypass on, hold at velocity 20/127, retrigger at 1.0, largest sample step in the next 10 ms at most 3 times the steady-state step at full velocity.

**Verification.** Round 1, confirmed: noteOn writes velocity_ directly (seraphis_voice.h:541) and renderOneChunk multiplies it unsmoothed into the excitation (:1083, :1091). A same-note retrigger reaches a plain noteOn on the sounding slot (seraphis_engine.h dispatch: Steal ignored for retriggerSlot_, then NoteOn), where legato keeps the envelope level, so the gain steps by the velocity ratio. How audible it is depends on the body masking it; resonator bypass is a real parameter (processor.cpp:222).

#### SER-091 — The end of a stolen voice is a 1 ms ramp of its last sample value

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:436-439`

**Problem.** silence() stops the sound at once and adds the last output sample, falling linearly to 0 over kSilenceRampMs = 1 ms. The waveform stays continuous, but its slope and its whole content stop in one sample, so a stolen voice ends with a broadband tick. The existing test SeraphisEngine_VoiceStealIsClickless compares only the largest sample-to-sample step with the music's own steps, which a slope break never exceeds.

**Consequence.** A tick at every steal of a voice that is still loud, easiest to hear on dark, low pads, followed by a hole of 30 dB or more until the new note's attack has risen. With the 8 s default release steals are ordinary.

**Evidence.** seraphis_voice.h:156 `kSilenceRampMs = 1.0f`; :437 `fadeTailL_ = lastOutL_;`. Measured on a dark held E2 (richness 0.1, tilt -6 dB/oct), new E3 at polyphony 1: the loudest 1 ms RMS above 1.5 kHz rises by 55.6 / 20.6 / 56.8 / 36.2 / 56.4 dB for materials 0 to 4, to between -46 and -36 dBFS, 38 to 40 dB below the note's peak level.

**Suggested fix.** Crossfade the real signal: keep a small engine-side tail buffer, render the victim for one further 5 to 10 ms before the teardown (one or a few control chunks, faded out with a raised cosine) and add it to the bus while the new note starts. Cheaper step: extrapolate the tail with value and slope and use a raised-cosine fade of 5 ms. Measure the burst above 1.5 kHz in both cases.

**Failing test.** TEST_CASE("SeraphisEngine_StealHasNoBroadbandTick") in dsp/tests/unit/systems/seraphis_engine_test.cpp: dark held E2, steal at polyphony 1, 1 ms RMS above 1.5 kHz in the 10 ms after the steal at least 60 dB below the note's peak.

**Verification.** Round 1, confirmed: silence() holds only the last sample pair, ramps it over kSilenceRampMs = 1 ms and hard-resets every source (seraphis_voice.h:156, :436-452), and teardownAndStart runs it on every steal (seraphis_engine.h teardownAndStart). The 1 ms ramp is a documented choice (phase7 spec.md:950-954), but its click-free rationale assumes a signal at the tail of its release, which a stolen loud or held voice is not. The mechanism is certain; the quoted burst levels are the hunter's and I did not re-measure them.

#### SER-094 — Sustain pedal, pitch bend and All Notes Off from the host do nothing

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `plugins/seraphis/src/processor/processor.cpp:114-137`

**Problem.** dispatchEvent knows only note-on and note-off, and the controller does not implement IMidiMapping, so a VST3 host has no parameter to send CC 64, pitch bend or CC 123 to. The allocator has setPitchBend, but nothing calls it. No MPE and no note expression are stated decisions; the absence of these three basic controllers is not stated in controller.h.

**Consequence.** A keyboard player's sustain pedal and bend wheel have no effect on a pad instrument, and a host's All Notes Off sent as a controller does not release notes.

**Evidence.** processor.cpp:135 `// Every other event type (controller, poly-pressure, data, ...) is ignored:`; grep for IMidiMapping, getMidiControllerAssignment, kPitchBend and kCtrlSustain in plugins/seraphis/src finds nothing.

**Suggested fix.** Add IMidiMapping to the controller with hidden parameters for sustain, pitch bend and all notes off; handle them in the processor: the pedal defers note-offs in the engine, the bend retunes active voices through the cloud and the body, CC 123 releases every voice. Needs a user decision, because it adds parameter IDs.

**Failing test.** TEST_CASE("Seraphis_SustainPedalHoldsNotes") in plugins/seraphis/tests/unit/midi_event_test.cpp: mapped CC 64 at 1, note-on, note-off: the voice stays Active; CC 64 at 0: Releasing.

**Verification.** Round 1, confirmed: dispatchEvent (processor.cpp:114-137) handles only note-on and note-off, and a grep of plugins/seraphis/src finds no IMidiMapping, getMidiControllerAssignment or setPitchBend caller, so a VST3 host has no route for CC 64, bend or CC 123. FR-019 (phase8 spec.md:475) decides only note expression and MPE out of scope; I found no decision about these three basic controllers. It is a missing capability rather than wrong audio, and ordinary note-offs still release notes.

#### SER-116 — An edit made while no block runs is overwritten by a dropdown change that was made before it

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/seraphis/src/processor/processor.cpp:1384-1419`

**Problem.** Edits arrive by message at once, dropdown changes only with the next process() call, where the handoff is consumed before the parameter points are applied.

**Consequence.** If the host is not calling process(), picking a spectrum and then editing that slot loses the edit in sound and state while the editor still shows it.

**Evidence.** `consumeSpectralSlotHandoff();` runs before `slicer_->run(data, *this)`, whose onParam reaches `spectralSlots_[...] = factoryStates_[...]` (:3383); derived from the code order, not measured.

**Suggested fix.** Carry the slot's dropdown index with each slot edit from the controller, and let the processor seed the mirror from it and skip the factory reload for that index.

**Raised from low.** An edit is lost from sound and state while the editor still shows it (host not processing): edge-case data loss.

**Verification.** Round 1, confirmed: applyEditMessage runs at once and syncAuthoringMirrorFromDropdowns reads morphParams_.slot[] (processor.cpp:3978-3986), which still holds the old index until process() delivers the dropdown change, so the edit is built on the old spectrum. The next call consumes the handoff (:1384) before slicer_->run (:1440) applies the dropdown, whose factory reload overwrites that slot (:3377-3383). The mirror meanwhile keeps the old spectrum plus edit, so getState (:2043-2053) saves something other than what plays; it needs a dropdown pick and an edit with no process() call in between.

#### SER-F101 — After Polyphony is lowered, the reverb bloom stays tuned to dead notes: their note-off is never sent

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1270-1288`

**Problem.** setPolyphony (431-458) calls allocator_.setVoiceCount, which sets every excess slot to Idle at once, also slots that are only releasing. runPostRenderControlStep step 5 raises bloomOffMask_ only for slots the allocator still calls Releasing, so it never fires for these slots. The orphan half of step 4 clears orphanTail_ when the voice has rung out, but does not raise bloomOffMask_; an excess voice that is already finished when Polyphony is lowered gets no note-off either. AetherReverb::bloomNoteOff is therefore never called for that voice index. Its resonators stay driven, and they hold slots of the 32-slot pool, until the same voice index plays again (impossible while Polyphony stays lower), its bloom voice is evicted as the oldest of 8, or the plugin is deactivated.

**Consequence.** With Bloom Send up, new notes lose some or all of their own bloom, and partials that lie near the dead note's partials are emphasised instead. It does not heal while Polyphony stays low. Measured at Richness 100 %, Bloom Send 100 %: each of 6 new notes at Polyphony 2 got 0 resonators (32 without the leak). On the wet signal alone (Mix 100 %, three test notes) the level was 1.3 to 4.5 dB too high, single partials near the dead note rose by up to 9 dB (1173 Hz) and the note's own partials moved by -6 to +6 dB. At Mix 50 % (one test note) the total level changed by only 0.3 dB, so it is subtle in a normal mix. All factory presets use Polyphony 8 and Bloom Send defaults to 0, so it needs a user edit, automation or a project with a lower Polyphony.

**Evidence.** Code: `if ((orphanTail_ & voiceBit(v)) != 0u && voices_[v].isFinished()) { orphanTail_ &= ~voiceBit(v); }` and `if (allocator_.getVoiceState(v) == VoiceState::Releasing && voices_[v].isFinished()) { allocator_.voiceFinished(v); bloomOffMask_ |= voiceBit(v); }`. Measured on the real Processor at 48 kHz, 512-sample blocks: five notes played one after the other at Polyphony 8 (the fifth is on voice 4), Polyphony set to 2, all keys released, every voice finished: getActiveBloomResonatorCount() = 32, all owned by voice 4, and still 32 after 20 s more (expected 0). Releasing the key before the change gives the same 32. Polyphony 8 to 4 at Richness 50 %, Bloom Send 30 %: 8 left. Chord of 8 at Richness 5 %: 6 left, owners 2 to 7. Chord of 8 at Richness 100 %: 0 resonators left (voice 0 owned the whole pool), but 6 of the 8 bloom voice entries stay taken. Random notes with random Polyphony changes: 4 of 12 runs ended with driven resonators; 0 of 12 with the fix below.

**Suggested fix.** dsp/include/krate/dsp/systems/seraphis_engine.h: add a private helper `void endBloomNote(std::size_t v) noexcept { bloomOnPending_ &= ~voiceBit(v); bloomOnMask_ &= ~voiceBit(v); bloomOffMask_ |= voiceBit(v); }` and call it (1) in runPostRenderControlStep, in the orphan half of step 4, right after `orphanTail_ &= ~voiceBit(v);`; (2) in setPolyphony, in an else branch of `if (!voices_[i].isFinished())`; (3) in step 5 in place of `bloomOffMask_ |= voiceBit(v);`. Clearing the two note-on bits is needed because the processor delivers note-offs before note-ons, so a note-on still waiting for the ended note would otherwise be applied after its note-off. Tried on a scratch copy of the header compiled into the real Processor: all five scenarios above end at 0 driven resonators and the next note gets its full set.

**Failing test.** TEST_CASE("Seraphis_BloomReleasedAfterPolyphonyDecrease", "[seraphis][bloom]") in plugins/seraphis/tests/integration/bloom_wander_grid_test.cpp, with SeraphisTest::ProcessorFixture at 48 kHz, 512-sample blocks. Set kPolyphonyId 7/15 (8 voices), kCloudRichnessId 1.0, kAetherBloomSendId 1.0, kEnvReleaseMsId 0.35, kCloudDecayId 0.0. Play notes 36, 43, 48, 52 one at a time, each held 0.3 s, released, and rendered until engineForTest()->getRenderingVoiceCount() and getActiveVoiceCount() are both 0. Hold note 55 for 1 s and REQUIRE reverbForTest()->getActiveBloomResonatorCount() == 32 (proof that the test is not vacuous). Set kPolyphonyId 1/15 (2 voices), render 0.1 s, send note-off 55, render until both counts are 0 plus 8 blocks. CHECK getActiveBloomResonatorCount() == 0 (today 32). Add a section that sends the note-off 0.05 s before the Polyphony change (today also 32).

**Verification.** Round 1, confirmed: setVoiceCount force-idles excess slots (voice_allocator.h:335-353), so step 5 (seraphis_engine.h:1282-1287) never sees them as Releasing; setPolyphony (seraphis_engine.h:450-458) and the orphan half of step 4 (1270-1274) raise no bloomOffMask_. Only that mask drives bloomNoteOff (processor.cpp:2671-2677), so the slots stay bloomDriven_, which updateBloom never reclaims (aether_reverb.h:3929-3933); they release only on a re-note of that index, eviction among 8 bloom voices or a reset, and a full 32-slot pool gives new notes nothing (aether_reverb.h:2723-2726). No comment or spec makes this intended; it needs Bloom Send above 0 and a Polyphony reduction, so it is an edge case, and the quoted dB figures were not re-measured.

#### SER-F203 — A preset load jumps the reverb's Size Breath offset in one step: a pop in the ringing tail

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3336-3338`

**Problem.** On a load with another Seed, Processor::pushGlobalParams() calls reverb_->setSeed(), and reseedStreams() also runs breath_.reset(), tide_.reset() and drift_[j].reset(). The breathing value jumps back to its start, and updateGeometry() adds it unsmoothed to the Size that scales all eight delay lengths, so every read pointer jumps at once. A changed Size Breath depth does the same, because sizeBreathDepth_ has no smoother and the load snaps breathDepthSm_; the Dream macro drives that depth too.

**Consequence.** Changing the preset while only a reverb tail rings gives an audible pop well above the tail, and the tail changes pitch at once. It happens at the default Breath depth of 0.20.

**Evidence.** Code: `breath_.setSeed(...); breath_.reset();` and `const float breath = sizeBreathDepth_ * breath_.getCurrentValue(); sizeCombined_ = std::clamp(sizeSm_.getCurrentValue() + breath, 0.0f, 1.0f);`. Measured at 48 kHz, keys released 2 s before the load, largest second difference in the 50 ms after the load against the larger maximum of the 1 s before and of 0.5 to 2 s after. Blue Hour with release 50 ms, decay 20 s, Aether Mix 1, only the seed changed: 13.9x, sample step 0.059 over a tail of -33 dBFS RMS; the same with Breath depth 0: 1.1x. Only Breath depth 0.2 to 0.8: 6.6x; to 0: 10.4x; only Dream 0 to 1: 7.8x. Factory pair Stone Circle to Warm Static: 9.4x, step 0.065 against 0.009 before; with the seed kept 0.3x.

**Suggested fix.** aether_reverb.h: add `float breathOffset_ = 0.0f;` and in updateGeometry() replace the breath line by `breathOffset_ += (sizeBreathDepth_ * breath_.getCurrentValue() - breathOffset_) * breathCoeff_; const float breath = breathOffset_;` with breathCoeff_ = 1 - exp(-kControlChunkSamples / (1.0 s * sampleRate)) computed in prepare(); reset() sets breathOffset_ to the current product. Also set `cfg.glideGeometryPerSample = true;` in makeSeraphisReverbConfig() (seraphis_engine_config.h; also the fix of SER-005), because without it the slewed length still moves in 64-sample steps. Both changes together, built into a copy, gave 0.6x for the seed, Breath depth and Dream cases above and 0.6x for Stone Circle to Warm Static. Guard the slew with a PrepareConfig flag that is off by default, so that Vorago's reverb stays bit-identical.

**Failing test.** TEST_CASE("Seraphis_PresetLoad_ReverbTailDoesNotPop") in plugins/seraphis/tests/integration/preset_load_test.cpp: Stone Circle, notes 48, 55, 60, 64 for 6 s, released, 2 s later setState Warm Static, render 2.2 s; assert that the largest second difference of the pre-output tap in the 50 ms after the load is below 2x the larger maximum of the 1 s before and of 0.5 to 2 s after (today 9.4x).

**Verification.** Round 1, confirmed: A changed Seed on load reaches reverb_->setSeed (processor.cpp:2196-2203), reseedStreams() resets breath_ (aether_reverb.h:3280-3282, breathing_modulator.h:235-241), and updateGeometry() adds depth * breath unsmoothed to Size (aether_reverb.h:3337-3339) with glide off for Seraphis, so all delay lengths jump in one step while a preset load leaves the tail ringing (the reverb is reset only on reactivation, processor.cpp:1090-1098); a changed Breath depth is snapped the same way on load (processor.cpp:3890, 4179). The setSeed comment accepting a mid-render discontinuity (aether_reverb.h:2560-2567) mentions only drift and tide and claims geometry smoothing bounds it, which this path does not have. The pop figures (dB, ratios) were not re-measured and I found no probe file for them, but a jump of up to 2^(4*0.2) in delay scale at the default depth makes an audible transient on a ringing tail follow; it is limited to preset or state changes that alter Seed or Breath depth, hence medium.

### Low

#### SER-046 — Reverb decay is checked only with a broadband T60, and the preset decay test accepts half the drop

**Severity:** low (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/effects/aether_reverb_test.cpp:420-427`

**Problem.** measureImpulseT60 integrates the broadband tail, which the longest-lived band dominates, at damping 0. The banded measurement (clause D) checks relative damping, not the set decay. The plugin SC-011 arm requires only half the drop that the set RT60 implies, with no bound on too fast a decay.

**Consequence.** Bass can decay many times faster than the Decay setting (reported: 6 s at 110 Hz for a 60 s setting) while both tests pass.

**Evidence.** const std::vector<double> env = renderImpulseEnvelope(engine, totalSamples); return schroederT60(env, ...);  // preset_render_sweep_test.cpp:192 "asks for HALF the drop a pure RT60 decay would produce"

**Suggested fix.** Add a per-band assertion; if red, fix the in-loop filtering in AetherReverb (aether_reverb.h) so loop gain at low frequencies follows setDecaySeconds.

**Failing test.** AetherReverb_Rt60HoldsPerBand in dsp/tests/unit/effects/aether_reverb_test.cpp: damping 0, decay 8 s, size 0.5; octave-band Schroeder T60 at 125, 250, 500, 1000, 2000 Hz; assert each within +-30 % of 8 s.

**Verification.** Round 1, confirmed: The test gap is real: measureImpulseT60 (aether_reverb_test.cpp:420-427) fits the unfiltered envelope at damping 0, clause D (:777-804) only compares an 8 kHz / 250 Hz ratio at damping 1 with the one at damping 0, and the BR-044 case (:4519-4534), which the finding does not mention, has 250 Hz to 8 kHz bands but compares them only with the 44.1 kHz result, never with the set decay. The preset arm asks only for dropDb >= min(0.5 * 60 * W / RT60, 20 dB) (preset_render_sweep_test.cpp:267-275, :916, :938), so a decay that is too fast cannot fail; the factor 0.5 and the broadband metric are deliberate (:189-193; phase 6 spec SC-005, :1668-1686), but neither note covers the missing band or upper check. The gap hides a real deviation: audit_accuracy-D1_decay15.csv shows -45 % at 125 Hz and -29 % at 250 Hz for size 0.5, and -19 % / -14 % at the default 4 s. Low, because the audible defect is SER-004 (the in-loop blocker, aether_reverb.h:4362-4367), this item has no effect on the sound of its own, and the tilt is already known and documented (aether_reverb.h:197-217). The proposed test is weak: at 8 s the 1/T60 loss read from the 4 s and 15 s probe rows predicts about -31 % at 125 Hz against a +-30 % bar and about -18 to -25 % at 250 Hz, so it may not go red; it needs a longer decay, and a fix has to respect FR-016's reason for the blocker.

#### SER-061 — Moving Cloud Size roughens the sound: the eight allpass delays jump once per 64 samples

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:2313-2321`

**Problem.** applyCloudGeometry() pushes the smoothed size once per control chunk and then snaps the network's own smoothers, so all the delay lengths change in steps at the chunk rate and the read positions jump. The comment says that the snap only relocates the continuity; for a delay length it removes it.

**Consequence.** Automating or turning Cloud Size adds broadband zipper noise to the decay cloud, also with a slow sweep and at the default Cloud Mix of 25 %. With Cloud Mix 100 % the largest sample step grows from 0.002 to 0.054 (Glass).

**Evidence.** Code: `cloud_.diffusion.setSize(...); ... cloud_.diffusion.snapSmoothers();`. 261.6 Hz sine in, Cloud Mix 25 %, signal peak 0.17: content above 6 kHz is -108.9 dB at rest, -39.9 dB during a 2 s sweep of Size from 100 % to 0, -61.0 dB for a step from 100 % to 90 %. A 2 s sweep of Width stays at -105.7 dB.

**Suggested fix.** While cloudSizeSmoother_ has not settled, do not snap the size: let DiffusionNetwork take its per-sample path (its own 10 ms smoother then ramps between the chunk targets) and snap only once the size is settled, which keeps the cheap static path at rest. Measure the CPU cost of the moving case and the block-size rows.

**Failing test.** TEST_CASE("ContinuousBody_CloudSizeSweepIsSmooth") in dsp/tests/unit/systems/continuous_body_test.cpp: sine input, Cloud Mix 0.25, Size swept from 1 to 0 over 2 s: the content above 6 kHz stays at least 50 dB below the signal (today about 25 dB below).

**Verification.** Round 1, confirmed: applyCloudGeometry (continuous_body.h:2313-2321) snaps DiffusionNetwork every 64 samples, so the allpass delays (diffusion_network.h:550-615) step, and the comment's 'relocates the continuity' does not hold for a delay length. The size of the effect is much smaller than stated: my probe (Glass, 261.6 Hz, Cloud Mix 25 %, peak about 0.17) reads content above 6 kHz of -129 dB at rest, -76 dB (worst 10 ms -67 dB) in a 2 s sweep and -85 dB for a 100 to 90 % step, against the finding's -40 and -61 dB; the largest step at Mix 100 % was 0.040, not 0.054. That is a faint artefact, 50 to 60 dB under the signal, only while Cloud Size moves.

#### SER-073 — The 1/sqrt(n) grain gain counts grains that are still silent, so sparse grain settings pump by 3 dB at every grain start and end

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** lit-atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2536-2537`

**Problem.** The gain target is 1/sqrt(number of live grains), smoothed over 50 ms. A newborn grain counts in full while its envelope is still 0, and a dying grain counts until its last sample. From 1 to 2 grains the gain falls by 3 dB in 50 ms, just when the older grain is loudest, and it rises by 3 dB when the silent old grain is removed. The specification justifies this with n changing 'rarely and by +/-1 out of ~16', which holds only for the default density and length. Overlap normalisation in the literature uses the sum of the windows, not their count.

**Consequence.** With about 1 to 3 overlapping grains (Density x Grain Length, both ordinary knob positions) the layer pumps: the 5 to 95 % level range is 7.8 dB at 1 grain/s x 2 s, against 5.1 dB with no population gain at all and 1.0 dB with an envelope-weighted gain. The factory preset with 8 grains/s x 0.35 s (overlap 2.8) has gain jumps of up to 2.9 dB within 100 ms. At the default overlap of 16 the effect is only 0.3 dB.

**Evidence.** '1.0f / std::sqrt(static_cast<float>(std::max(std::size_t{1}, activeCount_)))'. Measured on the engine: 1 grain/s x 1.9 s, jitter 0, Hann, steady 1 kHz sine; the 25 ms RMS sits at -6.1 to -6.8 dB and jumps to -3.0 dB and back once per second, when one grain has retired and the next is not yet born. The level ranges come from a power model of the same scheduler, envelopes and 50 ms smoother over 200 s.

**Suggested fix.** atmosphere_engine.h: store the mean square of each conditioned envelope in a std::array<float, kEnvelopeTypeCount>, filled in regenerateEnvelopeBank(). In runControlStep(), in the loop over the active grains, add up e*e with e = GrainEnvelope::lookup(activeEnvelope(), kEnvelopeTableSize, ageSamples * envPhaseInc), and set the gain target to 1 / sqrt(max(1, sum / meanSquare)) in place of the grain count. The mean of sum / meanSquare is the mean grain count, so the level at 16 grains stays where it is.

**Failing test.** TEST_CASE("AtmosphereEngine_SparseGrainsDoNotPump", "[atmosphere]") in the DSP systems test file that holds AtmosphereEngine_PopulationGain: density 1, grain length 1.9 s, jitter 0, Hann, no spread, drift, pan or decorrelation, steady 1 kHz sine; over seconds 10 to 30 assert that two 25 ms RMS readings 100 ms apart never differ by more than 1.5 dB (today 3 dB).

**Sources.** J. O. Smith, Spectral Audio Signal Processing, W3K Publishing, 2011, section 'Overlap-Add Decomposition': the amplitude of an overlap-add is set by the sum of the shifted windows, which must be constant (https://ccrma.stanford.edu/~jos/sasp/Overlap_Add_Decomposition.html); D. Keller and C. Rolfe, 'The Corner Effect', 1998, section 'The overlap': average overlap follows from grain rate and grain duration, and overlapping grains reinforce each other (https://ccrma.stanford.edu/~dkeller/pdf/KellerRolfe98.pdf)

**Verification.** Round 1, confirmed: atmosphere_engine.h:2536-2537 counts every live grain including ones at envelope zero; spec FR-028 (seraphis-phase5 spec.md:711-716) mandates the active count, but on the premise that n changes by 1 in about 16, which fails for sparse settings. My probe measured 3.2 dB steps within 100 ms at 1 grain/s x 1.9 s, 1.4 dB at 8/s x 0.35 s and 0.01 dB at the defaults, and an envelope power model gives 6.7 dB ripple with the count gain against 3.7 without gain and 0.2 weighted.

#### SER-089 — First note-off ends a pitch that is still held by a second, overlapping note

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:525-531`

**Problem.** A repeated pitch retriggers the one voice that plays it, and note-off is matched by pitch alone; noteId, channel and the number of open note-ons are not looked at. For on(C), on(C), off(C), off(C) the first note-off releases the voice although the second note is still down.

**Consequence.** Overlapping notes of one pitch (legato clips, two tracks or MIDI channels on one instance, a clip plus live playing) lose the rest of the second note: it fades out early and does not come back.

**Evidence.** processor.cpp dispatchEvent: `engine.noteOff(static_cast<std::uint8_t>(pitch));` with no use of noteOff.noteId or channel; voice_allocator.h noteOff releases every Active voice with that note. Measured: note-on 60, 1 s, note-on 60, 0.1 s, one note-off 60: voice state is Releasing 1 s later while one key is still down.

**Suggested fix.** SeraphisEngine: keep std::array<std::uint8_t, 128> heldCount_; noteOn increments (saturating), noteOff decrements and forwards to the allocator only when the count reaches 0. Clear it in clearRunState() and prepare(). A note-off without a note-on leaves the count at 0 and is forwarded as today.

**Failing test.** TEST_CASE("SeraphisEngine_OverlappingSamePitchHoldsUntilLastNoteOff") in dsp/tests/unit/systems/seraphis_engine_test.cpp: on 60, on 60, off 60: the voice stays Active; second off 60: Releasing; silence() in between clears the count.

**Verification.** Round 1, confirmed: noteOn reuses the slot already playing the pitch (seraphis_engine.h:498-505) and voice_allocator.h:257-280 releases every Active voice with that note on the first note-off, with no open-note count; processor.cpp:129-133 passes only the pitch. The trace holds, but it needs overlapping note-ons of one pitch into one instance, it releases with a tail rather than sticking, and first-off-releases is common synth behaviour.

#### SER-092 — A short note is freed before its delayed grains have sounded

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:834-838`

**Problem.** isFinished() looks only at the last 4 control chunks below -100 dBFS. It does not ask the atmosphere whether its ring still holds sound that a later grain will read. With a dead body and a long Atmosphere Position there is a silent gap between the note and its grains, and the voice is retired in that gap.

**Consequence.** The delayed texture of short notes is cut off when the position is longer than the body tail plus about 1.2 s of detector release. It is an edge case: it needs high damping, low resonance, a short release, no body cloud and a position of 2 to 4 s.

**Evidence.** seraphis_voice.h:835-837 `return !mse_.isActive() && cloud_.isQuiescent() && quiescentChunks_ >= kQuiescentChunksToRetire;`. Measured: note of 0.5 s, damping 1, resonance 0, body cloud 0, release 50 ms, position 3 s, density 1/s, grain 0.5 s: isFinished() at 1.5 to 1.7 s for all 11 materials; rendering the same voice further gives grains with a peak of -4 to -15 dBFS from 1.6 s after that point. With default resonance and damping (Glass) the voice stays alive for 7 s and nothing is lost above -87 dB.

**Suggested fix.** AtmosphereEngine: add a const query hasPendingContent() that is true while grains are active or while the time since the last input above -100 dBFS is shorter than position + spread + grain length (capped at the ring length) and level and density are above 0. SeraphisVoice::isFinished() then also requires !atmos_.hasPendingContent().

**Failing test.** TEST_CASE("SeraphisVoice_DelayedGrainsKeepVoiceAlive") in dsp/tests/unit/systems/seraphis_voice_test.cpp: the settings above; isFinished() must be false until the last grain has ended, and the peak rendered after isFinished() stays below -80 dBFS.

**Verification.** Round 1, confirmed: isFinished() tests only the envelope, the cloud and four quiet chunks (seraphis_voice.h:834-838), nothing about pending atmosphere ring content. The engine then retires the Releasing voice (seraphis_engine.h deferred retirement) and calls only advanceLifeOnly, so later grains are not rendered; FR-032 (spec.md:906-925) does not consider delayed grains. It needs a dead body, short release and a position longer than the tail plus about 1.15 s, so it is a narrow edge case.

#### SER-093 — Lowering Polyphony releases held notes although lower slots are free

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** voices-engine | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:431-458`

**Problem.** setPolyphony releases every slot with an index at or above the new count. The allocator walks through all slots, so a single held note often sits in a high slot and is released although far fewer notes sound than the new limit allows.

**Consequence.** Changing Polyphony from 8 to 4 while one note is held can end that note, and the key has to be struck again.

**Evidence.** voice_allocator.h setVoiceCount: `for (size_t i = count; i < voiceCount_; ++i)` releases and idles each one. Measured: six short notes, then one held note (it lands in slot 6), polyphony 8 to 4: active voices 0, the held note is gone while slots 0 to 3 are idle.

**Suggested fix.** Let held voices above the limit finish: keep them allocated (still matched by note-off and retrigger) and only forbid new allocations there, releasing the oldest held notes only when more than n notes are held. If the slot-index rule is kept, document it at the parameter.

**Failing test.** TEST_CASE("SeraphisEngine_PolyphonyShrinkKeepsHeldNotesWithinLimit") in dsp/tests/unit/systems/seraphis_engine_test.cpp: one held note in slot 6, setPolyphony(4), the note is still held and its note-off still releases it.

**Verification.** Round 1, confirmed: voice_allocator.h:334-358 releases every Active or Releasing slot with index >= count regardless of free lower slots, and seraphis_engine.h:449-458 turns that into voices_[i].noteOff(). Releasing excess slots as a musical release is documented (phase7 spec FR-040 and edge case 8), but neither considers a sole held note in a high slot; it takes a polyphony change during a held note, and the note fades with its tail.

#### SER-095 — Hidden [.slow] macro test is red on current code and no CI lane runs it

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/seraphis/tests/integration/macro_wiring_test.cpp:1876-1921`

**Problem.** Seraphis_MacroSweep_MovesItsAxis fails in its Dissolve section on the present Linux build: the blur-induced side-energy trend must rise (Spearman >= 0.90) and measures -0.84 (0.612 at 0 %, 0.630 at 25 %, 0.602 at 100 %). [.slow] is hidden from ci.yml and not selected by the nightly [long] filter. The other three [.slow] seraphis cases pass.

**Consequence.** Either Dissolve no longer widens through blur or the assertion is wrong; the plugin-level macro direction tests protect nothing while hidden.

**Evidence.** seraphis_tests "Seraphis_MacroSweep_MovesItsAxis": macro_wiring_test.cpp:1215 REQUIRE( rho >= kSpearmanGate ) with expansion -0.836 >= 0.9; 936 of 937 assertions passed

**Suggested fix.** Retag the [.slow] cases [long] so the nightly lane runs them, then fix either the Dissolve blur row (seraphis_macro_matrix.h line 365) or the secondary metric so it measures a real widening.

**Failing test.** Seraphis_MacroSweep_MovesItsAxis (retagged [long]), same file: the Dissolve blur-decorrelation series rises from 0 % to 100 % with Spearman >= 0.90.

**Verification.** Round 1, confirmed: I ran the Dissolve section on the Linux build: it fails at macro_wiring_test.cpp:1925 via :1215 with rho = -0.836 against 0.9 (series 0.612, peak 0.630, end 0.602), and the case is tagged [.slow] (:1876), which no workflow selects. The primary atmosphere-fraction trend passes (0.164 to 0.697), so only a secondary blur-width metric moving by under 0.03 is red; it is a test-coverage gap with no demonstrated audible defect.

#### SER-096 — The non-finite recovery switches Freeze off while the Freeze parameter stays on

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:4144-4150`

**Problem.** beginDeferredClear() clears freezeTarget_ and the bloom notes, and the processor pushes Freeze only when an Aether parameter changes.

**Consequence.** After a recovery the button shows Freeze on but the reverb is not frozen, and held notes have no bloom.

**Evidence.** `freezeTarget_ = false; freezeRamp_.snapTo(0.0f);` in beginDeferredClear(); `if (aetherParamGeneration_ == lastAppliedAetherParamGeneration_) {` returns early in pushAetherParamsIfDirty().

**Suggested fix.** Processor: when getNonFiniteRecoveryCount() of the reverb changes and isRecovering() is false again, mark the Aether parameters dirty.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-097 — A change of Density is heard only after the old grain interval has run out

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/processors/grain_scheduler.h:48-51`

**Problem.** setDensity() recomputes the interval but leaves the running countdown, and a birth rejected on a cold ring also waits one full interval.

**Consequence.** At 0.1 grains/s the first grain of a note comes after 8.6 s, and a jump to 20 grains/s takes effect up to 12.5 s later.

**Evidence.** `density_ = std::max(0.1f, grainsPerSecond); calculateInteronset();` leaves samplesUntilNextGrain_ as it is; measured wait after 0.1 -> 20 grains/s: 7.5 s.

**Suggested fix.** atmosphere_engine.h / grain_scheduler.h: scale the remaining countdown by new interval / old interval when the density changes, as an opt-in for this engine, and retry a cold-ring rejection when enough is recorded.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-098 — Linear interpolation adds images to transposed bright partials

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** atmosphere | **At:** `dsp/include/krate/dsp/primitives/rolling_capture_buffer.h:279-285`

**Problem.** Grain reads use two-point interpolation at every ratio, and all default grains are transposed by spread and drift.

**Consequence.** A faint hiss-like haze follows loud partials above 5 kHz.

**Evidence.** readStereoLinear / indexAt use `left[i0] + frac * (left[i1] - left[i0])`; measured noise relative to the grain at +7 semitones: -59 dB for a 1 kHz tone, -44 dB for 3 kHz, -32 dB for 6 kHz.

**Suggested fix.** grain_span_simd.cpp: use a four-point cubic read if the CPU budget allows it.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-099 — The Chamber body stops following the note at 1000 Hz, and its combs merge from about 555 Hz

**Severity:** low | **Verdict:** CONFIRMED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3273-3289`

**Problem.** The comb pitch is clamped to 1000 Hz and each comb delay to 1 ms, so above B5 all six combs share one fixed pitch.

**Consequence.** High Chamber notes ring at 1 kHz whatever the key, with Key Tracking at 100 %.

**Evidence.** `std::clamp(bodyHz_, kCombMinFundamentalHz, kCombMaxFundamentalHz)` with a maximum of 1000, and `std::clamp(1000.0f / std::max(freq, 1.0f), 1.0f, kCombMaxDelayMs)`.

**Suggested fix.** combFundamentalHz(): fold a body pitch above 500 Hz down by octaves so that all the combs stay inside the range.

**Raised from low.** Wrong pitch: above 1000 Hz the Chamber body ignores the key with Key Tracking at 100 percent.

**Verification.** Round 1, confirmed: combFundamentalHz clamps to 1000 Hz (continuous_body.h:3273-3276) as does the bank (timevar_comb_bank.h:94, :574), and with the 1 ms delay floor (continuous_body.h:3281-3289, timevar_comb_bank.h:685) combs with f0*sqrt(1+0.45n) above 1000 Hz collapse to 1 ms from about 555 Hz. The 1000 Hz saturation is documented behaviour (specs/seraphis-phase4-continuous-body/spec.md:2181-2183), which covers the headline; the earlier merging of the upper combs is not stated there. It affects only the Chamber material's resonance in the high register, while the cloud still plays the right pitch.

#### SER-100 — The Cloud Mix and bypass gains are held for 64 samples and step between chunks

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:3984, 4063-4084`

**Problem.** The equal-power gains are read once per sub-chunk while their ramps last only 10 to 20 ms, so the ramp is a staircase of 7 to 14 steps.

**Consequence.** A faint zipper when Cloud Mix jumps or the bypass is switched.

**Evidence.** Content above 6 kHz with a sine input: -108.9 dB at rest, -44.7 dB for Cloud Mix 25 % to 100 %; bypass on -45.0 dB.

**Suggested fix.** renderSub(): interpolate the gains linearly from the last chunk's values to the new ones.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-101 — Controls stay live although they cannot act

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/seraphis/resources/editor.uidesc:342-352`

**Problem.** Travel Rate, Sync Note, Position, Delay Time and similar are never disabled when their mode makes them inert.

**Consequence.** Turning them has no audible effect.

**Evidence.** No controller code changes alpha or mouse-enabled on mode changes.

**Suggested fix.** Dim them per mode in the controller.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-102 — All voices orbit at exactly the same rate, so their relative positions never change

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/systems/seraphis_voice.h:629`

**Problem.** Each voice gets the same rate in Hz and only its start phases differ by seed, so the phase offsets between voices are constant.

**Consequence.** The voices of a chord turn as one rigid picture, although the comment at setCoupling(0) says they must drift independently.

**Evidence.** 'void setSpatialRate(float hz) noexcept { orbit_.setRate(hz); }' with one p.spatialRateHz for all voices, and in OrbitModulator 'omega1 = kTwoPi * rate'.

**Suggested fix.** seraphis_voice.h, setSpatialRate: multiply by a fixed per-voice factor drawn from the seed, for example 0.9 to 1.1.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-103 — The reverb size breath has a lasting upward offset

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** life-modulators | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:3337`

**Problem.** The breath is added to Size as if it were centred on 0, but the asymmetric shape has a mean of +0.144.

**Consequence.** Raising Size Breath also makes the average room larger: about +0.14 of the Size range at depth 1 and +0.03 at the default 0.2.

**Evidence.** 'const float breath = sizeBreathDepth_ * breath_.getCurrentValue();'; measured mean of BreathingModulator over 10 cycles at 0.05 Hz and depth 1: 0.1437.

**Suggested fix.** aether_reverb.h, updateGeometry: subtract the mean of the breath shape (a named constant) before the depth multiply.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-104 — Wander Rate runs backwards: a higher value is slower

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** life-modulators | **At:** `plugins/seraphis/src/processor/processor.cpp:2421-2425`

**Problem.** The parameter named Wander Rate is passed unchanged to BrownianDrift::setSmoothness, where 1 means the slowest walk (30 s) and 0 the fastest (0.2 s).

**Consequence.** Turning the rate up slows the stereo wander; only the tooltip says so, and the host's automation lane shows just the name and a percentage.

**Evidence.** 'widthDrift_.setSmoothness(wanderRate);' and effects_params.h 'STR16("Wander Rate")'.

**Suggested fix.** Rename the parameter title and the label to Wander Smoothness; keep the ID and the stored value.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-105 — Spectral Diffusion adds a noise band around every partial, because all phases are redrawn for each 23 ms frame

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:4386-4391`

**Problem.** New independent phases every 5.8 ms leave the frame magnitudes alone but not the spectrum of the overlapped output.

**Consequence.** A steady 110 Hz tone gets noise at -13 dB at amount 0.25 and -6 dB at 0.5, and at 1.0 it is only noise about 39 Hz (RMS) wide, so low notes lose their pitch.

**Evidence.** Code: `spec.setPhase(b, spec.getPhase(b) + (amount * rng.nextFloat() * kPi));`; measured energy more than 2 Hz from the tone: -70.6, -13.1, -6.1, -0.2 dB at amount 0, 0.25, 0.5, 1.

**Suggested fix.** Let each bin's phase offset wander slowly (a one-pole filtered random value with a time constant of 0.3 to 1 s) instead of redrawing it, and measure the make-up table again; the redraw is a documented choice, so ask first.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-106 — At small sizes the top octave decays 2 to 4 times faster than the Decay setting even with Damping at 0

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-aether | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:4334-4347`

**Problem.** The cubic Hermite read inside each loop loses on average 0.12 dB at 8 kHz and 0.54 dB at 12 kHz per pass, and the gain per line does not count it.

**Consequence.** Long, bright, small spaces go dull sooner than the knobs say.

**Evidence.** Code: `return Interpolation::cubicHermiteInterpolate(ym1, y0, y1, y2, frac);`; measured with Decay 10 s, Damping 0, Size 0.07: T60 9.5 s at 1 kHz, 5.3 s at 8 kHz, 2.5 s at 12 kHz.

**Suggested fix.** Use a longer interpolator (6 or 8 point) for the in-loop read, or accept it and say so in the comment.

**Sources.** J. O. Smith, Physical Audio Signal Processing, 2010, online section 'Delay-Line Damping Filter Design', eq. 3.9: the total loss per pass of line i should be 60 * M_i * T / t60 dB at every frequency.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-107 — The freeze drone is about 7 dB louder than the grain layer it replaces

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-atmosphere | **At:** `dsp/include/krate/dsp/systems/atmosphere_engine.h:2810-2815`

**Problem.** Freeze Mix crossfades a drone at the input level with a grain bed that sits 7 dB lower (pan law 3 dB, Hann mean power 4.3 dB).

**Consequence.** Raising Freeze Mix also raises the level of the layer.

**Evidence.** Measured RMS per channel relative to the input: grain bed -6.8 dB at the defaults, drone 0.0 dB ('freezeL_[i] * mix' has no trim).

**Suggested fix.** atmosphere_engine.h, finishChunk(): scale the drone by 0.45 (-7 dB) and raise Atmos Level in the preset Ghost Choir to match.

**Sources.** Measurement only; the mean power 3/8 of a Hann window is textbook material (J. O. Smith, Spectral Audio Signal Processing, 2011).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-108 — The Metal Plate mode table is not the free circular plate it names, and its upper 24 modes are evenly spaced

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:773-782`

**Problem.** The eight 'published' ratios miss the modes at 3.90, 6.28 and 7.32 and hold one at 5.98 that a free plate does not have, and the tail repeats one fixed step of 1.7309.

**Consequence.** The plate has 32 instead of 43 modes in its range and no close pairs, which are what make metal sound rough; it is masked today because the upper modes are hardly excited.

**Evidence.** Solving the free-edge Kirchhoff plate (Poisson ratio 0.33) gives 1, 1.723, 2.327, 3.898, 4.091, 6.283, 6.698, 7.318, 8.896, 10.057, 11.376; the code has 1, 1.73, 2.328, 4.061, 5.98, 6.71, 9.011, 11.2.

**Suggested fix.** Replace kPlateRatios by the first 32 computed free-plate ratios in continuous_body.h (WoodenHull in Vorago shares the table).

**Sources.** A.W. Leissa, Vibration of Plates, NASA SP-160, 1969, free circular plate (not opened; taken from the source list of specs/membrum-audit/report.md; the roots were computed here from the free-edge equations); M. Aramaki and others, 'Controlling the Perceived Material in an Impact Sound Synthesizer', IEEE TASLP 19(2), 2011, section IV-A (read): roughness separates metal from glass

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-109 — Glass is damped like metal at the default Resonance

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-body | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:904-915`

**Problem.** Low-frequency damping of Glass is only 1.7 times that of Metal Plate, against 6.7 times between the published reference sounds.

**Consequence.** The ring after note-off is in the range that listeners call metal; only the sparser mode table tells the two materials apart.

**Evidence.** b1 0.50 against 0.30, both times 3.02 at Resonance 0.7: 1.51 and 0.91 per second, so the published alpha_G is 0.41 for Glass, where the reference has 2.5 for glass and 0.6 for metal; measured decay (T60) at C4 4.5 s against 7.7 s.

**Suggested fix.** Raise b1 of kMaterialProfiles[Glass] in continuous_body.h towards 1.0 to 1.5, if the owner wants drinking glass rather than a singing wine glass.

**Sources.** M. Aramaki, M. Besson, R. Kronland-Martinet, S. Ystad, 'Controlling the Perceived Material in an Impact Sound Synthesizer', IEEE TASLP 19(2), 2011, eq. 4, Table II and Fig. 7 (read); the paper adds that real glass covers a wide range of damping

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-110 — The Vowel and Choir formants are fixed to harmonic numbers, so they move with the played note

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-cloud | **At:** `dsp/include/krate/dsp/processors/spectral_state.h:385`

**Problem.** Formants are resonances at fixed frequencies, but the Vowel peaks sit at harmonics 2, 5 and 14 for every note.

**Consequence.** The Vowel peaks are at 262 / 654 / 1831 Hz on C3 and 1047 / 2616 / 7325 Hz on C5, two octaves of formant shift, so the vowel colour changes along the keyboard.

**Evidence.** 'inline constexpr std::array<float, 3> kVowelCentres{2.0f, 5.0f, 14.0f};' used with n in makeFactoryState (spectral_state.cpp).

**Suggested fix.** Either accept it as the nature of a ratio table and say so in the manual, or weight the amplitudes of these two spectra per note with a fixed-frequency envelope in SeraphisVoice.

**Sources.** M. Caetano and X. Rodet, 'Sound morphing by feature interpolation', ICASSP 2011, spectral modelling section and Fig. 6b: the spectral envelope controls the shape independently of the partial frequencies; read directly. No published formant table could be opened.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-111 — The Inharmonicity knob is linear over 0 to 0.1, so the audible threshold lies far inside its first percent

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-cloud | **At:** `plugins/seraphis/src/parameters/cloud_params.h:163-169`

**Problem.** The knob maps linearly to B, while the published just-noticeable B at C4 (261.6 Hz) is exp(2.54*ln(261.6)-24.6) = 2.9e-5.

**Consequence.** One percent of knob travel (B 0.001) is already about 35 times the audible threshold at C4, so fine string-like settings are hard to reach.

**Evidence.** 'kCloudInharmonicityMin + value * (kCloudInharmonicityMax - kCloudInharmonicityMin)' with a maximum of 0.1.

**Suggested fix.** Use a power or log-like taper in cloud_params.h, for the store, display and load directions, with a migration for stored values and presets.

**Sources.** J. O. Smith, Physical Audio Signal Processing (online book, CCRMA, Stanford), section 'Dispersion Filter-Design': B_thresh = exp[2.54*log(f0) - 24.6], after Jarvelainen and others 1999; Smith read directly, Jarvelainen second-hand

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-112 — Aether Mod Depth, Mod Smoothness and Dimensionality change nothing audible on a held note

**Severity:** low | **Verdict:** PLAUSIBLE | **Hunter:** measured | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:1529`

**Problem.** The excursion is 0.5 % of the line length, on half of the lines, and the default walk needs about 18 s to develop.

**Consequence.** Three reverb knobs appear dead on a sustained pad.

**Evidence.** kModExcursionFraction = 0.005f; full sweeps at Mix 70 %: fine spectrum 0.28, 0.32 and 0.71 dB against a seed spread of about 1.6 dB.

**Suggested fix.** Raise kModExcursionFraction for Seraphis to about 0.02 by ear, once the 64-sample delay-length steps are fixed.

**Raised from low.** Three exposed reverb controls are measured to do nothing audible on a held note, the normal use of this synth: dead features.

**Verification.** Round 1, plausible: The knobs are wired (seraphis_engine_config.h:139-143), the excursion is 0.5 % on the upper half of the lines by documented choice (aether_reverb.h:1529, :3340-3353, header note FR-072), and the values 0.28/0.32/0.71 dB against a seed spread near 1.6 dB match audit_audibility-fine.csv. The excursion does not explain Dimensionality, which morphs the feedback matrix (aether_reverb.h:3497-3503) and reads about 1 dB worst per step in the params CSV, so the stated cause and fix do not cover it. The probe holds 14 s against a drift tau near 18 s and compares 1 s band and balance features with a seed-spread bar, so subtlety is shown but inaudibility on a sustained pad is not settled.

#### SER-113 — Two thirds of the Position knob are dead at the default of two states

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** morph-entropy | **At:** `plugins/seraphis/src/parameters/morph_params.h:62-63`

**Problem.** Position always spans 0 to 3, while the engine limits it to state count minus 1.

**Consequence.** With two states everything above 1.00 sounds the same, yet the display goes on to 3.00.

**Evidence.** kMorphPositionMax = kMaxStates - 1 = 3; setTargetPosition() clamps to numStates_ - 1 = 1.

**Suggested fix.** Show the limited position in formatMorphParam(), or dim the unused part of the knob in the editor.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-114 — Shimmer gets much quieter than the other spectra on high notes

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** morph-entropy | **At:** `dsp/include/krate/dsp/systems/harmonic_cloud.h:1834-1844`

**Problem.** The level normaliser counts partials that lie above the band limit and are silent.

**Consequence.** A morph into Shimmer above C6 loses level as well as changing colour.

**Evidence.** Measured cloud level at 48 kHz: Shimmer -6.0 dB at C1, -9.1 dB at C6, -12.4 dB at C7; Sine Stack -6.0, -6.2 and -6.5 dB.

**Suggested fix.** currentNormGainTarget(): weight each amplitude with its anti-alias gain, with the 12 dB boost this needs limited by kMaxNormGain.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-115 — The staging ring can drop the newest edit or load: the consumer clears the handoff unconditionally

**Severity:** low | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/seraphis/src/processor/processor.cpp:3785-3792`

**Problem.** consumeSpectralSlotHandoff loads the published index and later stores -1, so a buffer published between the two is never consumed.

**Consequence.** Very rarely, the last of two edits or loads inside one block is saved and displayed but not heard until the next edit.

**Evidence.** `const int handoff = spectralSlotsHandoff_.load(std::memory_order_acquire);` ... `spectralSlotsHandoff_.store(-1, std::memory_order_release);`. Stress run with 16-sample blocks back to back (3.05 million blocks in 80 s): in 13 of 168,919 rounds of two edits, the audio slots still differed from the mirror four blocks later with no handoff outstanding.

**Suggested fix.** consumeSpectralSlotHandoff: after storing spectralSlotsConsuming_, clear with compare_exchange_strong(handoff, -1, acq_rel); if it fails, store -1 in spectralSlotsConsuming_ and return, so the next call takes the newer buffer. Publish with exchange(w, acq_rel) in setState and stageSlotEdit.

**Raised from low.** A real thread race, reproduced in a stress run: saved and displayed spectrum differ from the heard one until the next edit.

**Verification.** Round 1, confirmed: consumeSpectralSlotHandoff loads the index, then unconditionally stores -1 (processor.cpp:3785-3792), and pickStagingBuffer excludes the still-published buffer (:3947-3958), so a publish by setState (:1957) or stageSlotEdit (:4020) between the two goes to another buffer and is erased. getState then reads the message-thread mirror (:2043-2053), so the saved state holds it while the audio does not. The window is a couple of instructions and any later edit restages all four slots (:4014), so it is very rare in real use.

#### SER-117 — A partial's mask can be toggled only once while no cloud frame arrives

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** threading | **At:** `plugins/seraphis/src/ui/cloud_view.cpp:550-551`

**Problem.** The click computes the new mask from the last received cloud frame, and the controller does not update that frame when it sends the edit.

**Consequence.** While the host suspends process(), a second click on the same partial sends "masked" again, so it cannot be unmasked and the view shows no change.

**Evidence.** `const bool masked = (currentFrame().maskBits & bit) != 0ull; send(3u, ..., masked ? 0.0f : 1.0f, 0.0f);`; send() only calls controller_->sendEditMessage.

**Suggested fix.** On a kind 3 edit, also set or clear the bit in the controller's cachedCloudFrame_.maskBits, as setComponentState does for a load.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-F102 — A zero-length note leaves its bloom resonators driven until its voice slot plays again

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:1254-1288`

**Problem.** For a note-on and note-off at the same sample, steps 4 and 5 raise the bloom note-on and note-off bits in the same control step, and Processor::deliverBloomEvents sends the off first.

**Consequence.** At Richness 100 % and Polyphony 8 the silent note keeps all 32 resonators, and the next 7 notes get no bloom.

**Evidence.** Engine alone: first chunk after noteOn(60)+noteOff(60) gives noteOnMask 1 and noteOffMask 1, slot state Idle; real Processor: 32 driven resonators after the note in all 6 envelope settings tried, 0 for lengths of 1 to 32 samples.

**Suggested fix.** seraphis_engine.h, runPostRenderControlStep step 5: when a slot retires, also clear its bloomOnPending_ and bloomOnMask_ bits (the endBloomNote helper of the polyphony finding); with it the count is 0 in all 6 settings.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-F204 — Loading a preset with fewer voices turns the still ringing old chord up

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:459`

**Problem.** setPolyphony raises the sum gain for the new voice count at once, while the voices it releases still ring.

**Consequence.** A load from Polyphony 8 to 1 over a 4-note chord gets about 7 dB louder for about 2 s.

**Evidence.** `sumGain_.setTarget(sumGainForPolyphony(polyphony_));` Blue Hour with only Polyphony 8 to 1: -22.3 dBFS before the load, -15.4 dBFS 0.1 s after it.

**Suggested fix.** seraphis_engine.h: take the sum gain from the larger of polyphony_ and the number of voices that are not finished, and lower that count as they finish.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### SER-F301 — Loud dark chords get a broadband buzz at 1 to 8 kHz because the limiter runs without look-ahead

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `dsp/include/krate/dsp/systems/seraphis_engine.h:352-353`

**Problem.** The engine prepares TruePeakLimiter with its ceiling only, so the zero-look-ahead path runs: on every new peak the gain drops within one sample (true_peak_limiter.h processChunk: 'if (required < currentGain_) currentGain_ = required;') and the 80 ms release lifts it again before the next peak. The signal is clipped a little at each crest of a low note or beat. The limiter has an opt-in look-ahead for exactly this. Profundum (64 samples at 44.1 kHz) and Membrum (1 ms) use it, Seraphis does not. Seraphis already reports about 23 ms of latency for the reverb, so 1.45 ms more costs the player nothing noticeable.

**Consequence.** The limiter works more often than the audit assumed: at the default Master Gain and velocity 1, four low notes on Temple Rim or Orbit Study, or eight notes on any of the five loudest presets, already give 2 to 5 dB of gain reduction. On sounds with little treble of their own, the gain steps add a faint, rough buzz that the patch does not contain. It is clearest with Master Gain at maximum (+6 dB) and only in the loudest moments at the default gain. Bright presets mask it. No pumping was found: level modulation at 0.5 to 10 Hz is about the same or smaller after the limiter.

**Evidence.** Code: 'limiter_.setCeilingDb(TruePeakLimiter::kDefaultCeilingDb); limiter_.prepare(sr, kMaxBlockSamples);' with no setLookahead call. Measured with the real Processor at 48 kHz, 20 s held, velocity 1, pre-output tap replayed through the same tape and limiter classes (replay equals the plugin output). REACH at Master Gain 1, deepest reduction / share of samples above 1 dB: 4 low notes Temple Rim 3.4 dB / 5.6 %, Orbit Study 4.0 / 4.6 %; 8 middle notes Warm Static 3.5 / 18 %, Quiet Machine 4.1 / 14 %; Bloom Send at maximum with 8 middle notes, Temple Rim 9.4 / 47 %. At Master Gain 2, 8 notes on four of the five presets sit in reduction for 84 to 99 % of the time, 6 to 10 dB deep. Default patch: at most 0.7 dB at Master Gain 1, 5 to 6 dB at Master Gain 2 on low chords (3 dB with 16 middle notes, none with fewer). QUALITY, limiter input to output, Quiet Machine with notes 28 to 45 at Master Gain 2, median level of the 2 to 4 kHz band: -76 to -60 dBFS (+16 dB), 1 to 2 kHz: -59 to -51 dBFS, while the limiter turns the whole signal down. With 1.5 ms look-ahead the same bands read -73 and -59 dBFS. Same chord at Master Gain 1, loudest tenth of the windows: 2 to 4 kHz -75 to -66 dBFS, with look-ahead -75. Spiral Arms, same chord, Master Gain 2, 4 to 8 kHz: -71 to -67 dBFS, with look-ahead -73. Reference, limiter alone, sine 6 dB over the ceiling: harmonics at 110 Hz -40 dB, at 220 Hz -46 dB, at 440 Hz -53 dB; with 1.5 ms look-ahead -50, -77 and -164 dB. At 55 Hz 3 / 6 / 12 dB over: 1.0 / 1.9 / 3.2 % distortion, with 1.5 ms 0.7 / 1.2 / 1.5 %, so very low pure tones gain less.

**Suggested fix.** 1) dsp/include/krate/dsp/systems/seraphis_engine.h: add 'static constexpr double kLimiterLookaheadMs = 64.0 * 1000.0 / 44100.0;' (the value of profundum_engine.h:114) and call 'limiter_.setLookaheadMs(kLimiterLookaheadMs);' in prepare() between setCeilingDb and limiter_.prepare (the setting only takes effect in prepare, which allocates the delay there, never in process). Add 'static std::size_t outputLatencySamplesAt(double fs)' that returns TruePeakLimiter::lookaheadSamplesForMs(kLimiterLookaheadMs, fs). 2) plugins/seraphis/src/processor/processor.cpp, Processor::getLatencySamples(): return reverb_->getLatencySamples() plus SeraphisEngine::outputLatencySamplesAt(the current sample rate); keep the 0 for a null reverb_ and update the comment above it. 3) Tests that assume a sample-aligned output stage must shift by that latency, not loosen a bar: processor_bus_test.cpp:147 (the baseline is now the reverb latency plus the look-ahead) and the tap-against-output comparisons and latency constants in effects_chain_test.cpp. The 44.1 kHz reference fingerprint changes by the delay. Keep the ceiling, the 80 ms release and the limiter as the last stage.

**Failing test.** TEST_CASE("SeraphisEngine_LimiterAddsNoBuzzToALowTone") in dsp/tests/unit/systems/seraphis_engine_test.cpp: prepare the engine at 48 kHz, setOutputSaturation(0.0f) so that the tape stage adds nothing, feed 5 s of a 220 Hz sine of amplitude 1.7783 (6 dB over the ceiling) in both channels through processOutputStage in 512-sample blocks. Over the last 4 s, take the power of harmonics 2 to 15 relative to the fundamental with a single-bin DFT (exact periods) and require it below -65 dB. Today it reads -46.2 dB; with the fix it reads -75.9 dB. Also require every output sample to stay at or below the ceiling. In plugins/seraphis/tests/unit/processor_bus_test.cpp assert that getLatencySamples() equals the reverb latency plus the look-ahead at 44.1, 48 and 96 kHz.

**Verification.** Round 1, confirmed: seraphis_engine.h:352-353 prepares the limiter with its ceiling only, so true_peak_limiter.h processChunk takes the zero-look-ahead path (instant attack, 80 ms release), and neither that code nor phase7 spec FR-054 (spec.md:1130) records a decision against look-ahead, which profundum_engine.h:200 enables. My own limiter-only probe at 48 kHz confirms the distortion: 220 Hz 6 dB over gives harmonics at -46 dB against -76 dB with 1.45 ms look-ahead, and a dark four-note chord 3 dB / 6 dB over gets 1-2 kHz residue at -67 / -55 dBFS (rms about -12 / -10) against -88 / -68 with look-ahead, while below about 110 Hz the proposed fix helps only 2-10 dB. It exists only while the limiter reduces gain: the stored probes show no reduction on the default patch up to 16 notes at default Master Gain, and the preset and Master Gain reach figures have no probe in specs/seraphis-audit/probes and were not re-measured here, so it is a minor, loud-chord quality defect.

## Appendix A — Refuted findings

| ID | Title | File | Why |
|---|---|---|---|
| SER-077 | Bloom's Aether Width row is dead at the default Aether Width of 100 % | dsp/include/krate/dsp/systems/seraphis_macro_matrix.h:337-342 | Round 1, refuted: The arithmetic is right (base is the Aether Width parameter, processor.cpp:3496, and aether_reverb.h:2540 clamps to 1), but seraphis_macro_matrix.h:329-342 documents this exact saturation at the default as deliberate: the row keeps FR-062's normative sign and acts when the user sets width below 100 %. |
| SER-118 | Notes above MIDI 107 all sound at 4000 Hz | dsp/include/krate/dsp/systems/harmonic_cloud.h:405 | Round 1, refuted: The clamp is real (harmonic_cloud.h:186, :405; seraphis_voice.h:543), so MIDI 108-127 give a 4000 Hz cloud (C8 about 79 cents flat). It is a documented decision: specs/seraphis-phase2-harmonic-cloud/spec.md FR-013 sets the 20-4000 Hz range, and specs/seraphis-phase7-voice-engine/spec.md:2011-2018 (edge case 12) names this case as accepted and not repaired. Only keys from C8 upward are affected. |

## Appendix B — Gaps the critic named

- **Bloom note lifecycle between engine and reverb: lost note-offs** (dsp/include/krate/dsp/systems/seraphis_engine.h (setPolyphony 431-458, control-grid steps 4 and 5 at 1240-1291, dispatch 1535-1585, clearRunState 1288-1335); plugins/seraphis/src/processor/processor.cpp (deliverBloomEvents 2670-2697, its calls at 1565, 1576, 1613); dsp/include/krate/dsp/effects/aether_reverb.h (bloomNoteOn 2674, bloomNoteOff 2755, acquireBloomSlot, releaseBloomVoice 3741, updateBloom)): From reading, not rendered: a polyphony decrease idles the allocator slot at once, and a voice that rings out as an orphan only loses its orphanTail_ bit. bloomOffMask_ is raised only for slots the allocator still calls Releasing, so the reverb never hears that this note ended. Its resonators would stay driven: the reverb keeps emphasising the partials of a dead note, and they hold slots of the 32-slot pool, so later notes get little or no bloom (makes SER-002 worse) until the same voice index plays again, which a lower polyphony can rule out. The aether hunter listed bloom after a steal and after a polyphony change as not rendered; the voices hunter left the bloom events out.
- **Changing preset while notes, tails or freezes still sound** (plugins/seraphis/src/processor/processor.cpp (pushAllSurfaces and its comment from about 3843, retargetParamSmoothers 4213-4222, pushGlobalParams, the aether, effects and voice pushes, composed freeze 2392-2425, updateEffectsBypassState 3112); plugins/seraphis/src/engine/seraphis_engine_config.h (applyAetherParams, applyVoiceParams); plugins/seraphis/tests/integration/preset_load_test.cpp and param_continuity_test.cpp (what is not tested)): Browsing presets over a held chord or a long reverb tail is the most common action on this instrument. A load sets snapParamSmoothers_, so every class-B smoother jumps to its target in one step instead of ramping, and the whole voice, reverb and effects surface is pushed at once into sounding voices. The load tests only check values; the click test covers automation of single parameters, not a load. Hunters noted single cases in passing (Tilt burst, SER-063; a frozen send keeps the old spectrum, read but not measured). Nobody rendered a preset change under sound, so clicks, level bursts and states that carry over from the old preset are unmeasured.
- **Loud playing through the output stage: tape stage and zero-look-ahead limiter under real gain reduction** (dsp/include/krate/dsp/systems/seraphis_engine.h (sum gain 1127, voice sum, processOutputStage about 612-632, limiter setup 336-353); dsp/include/krate/dsp/processors/true_peak_limiter.h (processChunk 241-325, setReleaseMs, kDefaultReleaseMs 60); dsp/include/krate/dsp/processors/tape_saturator.h (simple model only); plugins/seraphis/src/processor/processor.cpp (renderSlice 2537-2545 and 2633)): Seraphis runs the limiter without look-ahead: the gain drops within one sample on each new peak and recovers with a fixed 80 ms release. On low notes and beating chords this can distort the waveform or pump. Nearly all level measurements so far left the limiter idle: the default patch with 1 to 16 notes peaks at -4.3 dBFS or lower, and of the presets at velocity 0.8 only Warm Static with 6 notes went over the ceiling (0.3 dB). The voices hunter listed extreme settings as not checked. Master Gain 2, 16 voices, high Resonance, Bloom and the bursts already found in the body (SER-012, SER-014, 18 to 24 dB) put the sound there.
