# Innexus audit — 2027-01-01

Plugin version 1.1.6. Fix plan: [fix-plan.md](fix-plan.md).

## 1. Summary

Innexus does not yet resynthesise its sources faithfully in either sample or sidechain mode, and ordinary playing, freezing and reloading a project can fail. The surviving findings are 6 critical, 49 high, 78 medium and 36 low; every critical and high one is CONFIRMED.

**Wrong or unstable sound.** Partials trade places and levels from hop to hop, giving false whistles and missing harmonics (INX-001, 005). Bass, low voices and chords lose harmonics or their low end lags (INX-008, 009, 010, 011). Pitch is read wrongly: octave or deep-sub errors, jumps, sharp poly playback, chord samples transposed by octaves, noise taken as pitch (INX-014 to 019, 032). Clean tones turn noisy or dull, consonants and hits vanish, and the residual level is wrong (INX-013, 033, 050 to 053). Decays, fades and level changes cut off, burst or drop (INX-012, 020, 035, 036, 054).

**Playing notes.** Releasing any key in mono silences the note; changing Voice Mode leaves notes stuck (INX-006, 007). Poly voices share one playhead (INX-055). Note changes and releases click or jump in level (INX-056, 057, 058). The pitch wheel does nothing in a VST3 host (INX-059). Detected envelopes give slow attacks, long releases and organ-like plucks (INX-060, 128).

**Physical model.** The waveguide string ignores the played key, bend and repeated plucks (INX-004, 042, 044). The modal path clips, clicks, stops dead and moves ringing modes to other harmonics (INX-045, 046, 047, F101).

**Controls and shaping.** Freeze can mute all notes; freeze, morph and recall fail on idle-voice-0 notes (INX-027, 028). Harmonic Filter, Blend, Evolution and amplitude modulation act wrongly (INX-024, 025, 026, 029, 030). The modulator note-value menu plays other values, and Master Gain reads 6 dB high (INX-002, 040).

**Projects, files, performance.** Reopening a project overwrites the saved ADSR (INX-003). Non-ASCII sample paths fail on Windows (INX-023). One live analysis hop averaged 3.4 ms on the audit machine, too long for 64 or 128 sample buffers (INX-037).

**Tests.** Existing tests would pass despite the mono release, pitch-bend and string-tuning faults (INX-062, 063, 064).

**Not looked at.** Measurements used synthetic signals, mostly at 44.1 kHz; no real recordings. The editor was not run, nothing was tried on Windows or in a real host, and factory presets were not rendered. The physical path in sidechain mode was not measured. One follow-up on the modal resonator ran no product code, only a model. No proposed fix was built into the product. Twenty low findings are UNVERIFIED, and one medium finding is only PLAUSIBLE (INX-096, a correct pitch moved up two octaves).

## 2. Statistics

| Severity | CONFIRMED | PLAUSIBLE | UNVERIFIED | Total |
|---|---|---|---|---|
| critical | 6 | 0 | 0 | 6 |
| high | 49 | 0 | 0 | 49 |
| medium | 77 | 1 | 0 | 78 |
| low | 16 | 0 | 20 | 36 |

Refuted: 1. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).

## 3. Scope

Left out because a permanent check guards it: allocation in `process()`, the state and preset paths, block size and sample rate (the rows in `plugins/innexus/tests/block_rate_baseline.txt` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.

```text

analysis-partials
  read: plugins/innexus/src/dsp/dual_stft_config.h, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/src/dsp/live_analysis_pipeline.h, plugins/innexus/src/dsp/pre_processing_pipeline.h, dsp/include/krate/dsp/processors/partial_tracker.h, dsp/include/krate/dsp/processors/multi_source_sieve.h, dsp/include/krate/dsp/systems/harmonic_model_builder.h, dsp/include/krate/dsp/core/hungarian_algorithm.h, dsp/include/krate/dsp/primitives/stft.h (prepare, pushSamples, analyze), dsp/include/krate/dsp/primitives/spectral_utils.h (parabolicInterpolation), dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h (loadFrame, loadPolyphonicFrame, computePartialFrequency)
  not checked: spectral_buffer.h was used through the probes but not read; duplicates or gaps exactly at the 172 Hz crossover were not isolated: with the current crossover the resolution defect hides them; the suggested fixes were not built; only the long-window-only tracking they rely on was measured; the smoothing of secondary sources in polyphonic frames and a change of the primary source between frames were read but not measured; audible effect in the plugin output: all numbers are from analysis frames, not from rendered audio
analysis-pitch
  read: plugins/innexus/src/dsp/pre_processing_pipeline.h, plugins/innexus/src/dsp/analysis_decimator.h, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/src/dsp/dual_stft_config.h, dsp/include/krate/dsp/processors/yin_pitch_detector.h, dsp/include/krate/dsp/processors/multi_pitch_detector.h, dsp/include/krate/dsp/processors/subharmonic_validator.h
  not checked: Real recordings: every number comes from synthetic tones, noise and chords, run through the current SampleAnalyzer, LiveAnalysisPipeline, YinPitchDetector and MultiPitchDetector sources in a scratch program (Linux, GCC -O2, no fast-math) at 44.1 kHz.; The audible output of the processor: consequences for the sound are read from the frames and from the frame loading code, not from rendered audio.; Clipped input, and very long files (memory and analysis time).; AnalysisDecimator by measurement (read only); files at 8 to 32 kHz and above 192 kHz.; The suggested confidence formula for the multi-pitch detector and the 30 dB common-subharmonic rule are proposals that were not tried; the YIN changes (overlap scaling, 0.15 threshold, local minima) and the hysteresis change were tried in patched header copies, without the project's test suites.
editor-wiring
  read: plugins/innexus/resources/editor.uidesc, plugins/innexus/src/plugin_ids.h, plugins/innexus/src/controller/controller.cpp, plugins/innexus/src/controller/controller_view_sync.cpp, plugins/innexus/src/controller/controller_adsr.cpp, plugins/innexus/src/controller/controller_state.cpp, plugins/innexus/src/controller/controller_param_display.cpp, plugins/innexus/src/controller/editor_views.h, plugins/innexus/src/controller/modulator_sub_controller.cpp, plugins/innexus/src/controller/modulator_sub_controller.h, plugins/innexus/src/controller/sample_drop_target.h, plugins/innexus/src/controller/display_data.h, plugins/innexus/src/controller/views/harmonic_display_view.cpp, plugins/innexus/src/controller/views/confidence_indicator_view.cpp, plugins/innexus/src/controller/views/memory_slot_status_view.cpp, plugins/innexus/src/controller/views/evolution_position_view.cpp, plugins/innexus/src/controller/views/modulator_activity_view.cpp, plugins/innexus/src/parameters/innexus_params.h, plugins/innexus/src/processor/processor_params.cpp
  not checked: Nothing was run: no build, editor session or Windows path test; all findings are from code reading; Controller registrations between the Exciter Type and Sympathetic Decay parameters were only partly read; Memory Capture/Recall momentary edits were followed into the control but not through the processor's Trigger delivery; Evolution position view behaviour with evolution disabled (possible stale playhead) was not confirmed
followup-1
  read: plugins/innexus/src/processor/processor.cpp (broadcastFrameToVoices, the live frame block, the voice loop), plugins/innexus/src/processor/processor_midi.cpp (initVoiceForNoteOn), dsp/include/krate/dsp/processors/modal_resonator_bank.h (setModes, updateModes, retuneModes, computeModeCoefficients, bow weights, processSampleCore, reset), dsp/include/krate/dsp/processors/partial_tracker.h (updateLifecycles, enforcePartialCap), plugins/innexus/src/dsp/live_analysis_pipeline.cpp (mode decision, mono and poly analysis, crossfadeFrames), dsp/include/krate/dsp/processors/multi_source_sieve.h (buildPolyphonicFrame)
  not checked: NO PRODUCT CODE WAS RUN. tools/hooks/guard-test-scope.js blocked the first ninja call (a dry run) because the tree has no compiler-visible change; its rule covers every build, render and test run and only the user can lift it (KRATE_ALLOW_HEAVY_TESTS=1). I did not compile a probe by another route. All numbers marked 'model' come from a Node script with the header's formulas; slot-change rates are quoted from INX-005.; Question 1: slot changes for a decaying tone and a two-note phrase through SampleAnalyzer and LiveAnalysisPipeline, and the sorted against unsorted render of the plugin, are not measured.; Question 3, model only, no finding filed: state carried over a changed epsilon without the retuneModes correction gives at most 0.02 dB amplitude error for a 2-semitone bend and for 50-cent vibrato (440 Hz, 40 modes, 44.1 kHz), output difference -63 dB re peak; an octave jump gives 0.12 dB. Not rendered, and not at other sample rates.; Question 4: sidechain mode with Physical Model Mix 1 was read, not run; overload of the resonator with live frames and how often a live frame has 0 partials are not measured.; modal_resonator_bank_simd.cpp was not read: Innexus calls processSample, which runs the scalar processSampleCore.
followup-2
  read: plugins/innexus/src/dsp/harmonic_physics.h, plugins/innexus/src/processor/processor.cpp, plugins/innexus/src/processor/processor_midi.cpp, dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, dsp/include/krate/dsp/processors/harmonic_frame_utils.h, dsp/include/krate/dsp/processors/partial_tracker.h, plugins/innexus/tests/integration/test_harmonic_physics_integration.cpp, tools/innexus_preset_generator.cpp
  not checked: Question 2, no finding: at Stability 1.0 partials below 0.01 do stop following the sample (plucked sample: H3 +15 dB, H7 +33 dB against Stability 0 after 1.4 s; no such effect at 0.9), but the existing unit test 'Entropy=0 persists indefinitely' states infinite sustain at Stability 1 as the intent.; Question 4, no finding: every caller assigns voice_.morphedFrame anew before the physics, and eight notes into a silent sidechain at Coupling 0, 0.2 and 0.5 gave identical levels, so nothing compounds.; Question 5, no finding: in 4-voice mode a second note changes the held note by the same amount at Stability 0 and 0.7, so that change is not from the physics (INX-055, INX-058). The poly note-on loads its first frame without modulators and physics; its effect on a sample or live input with an immediate onset was not measured.; Stability by slot: the amplitude error is large per frame, but in the rendered audio it did not add to the level jumps INX-005 already causes, so it is only part of the Coupling fix.; The note-on carry-over in poly mode and in sidechain mode was read in the code, not measured.; The physical-modelling path with Coupling and the harmonic filter was not measured.
frame-pipeline
  read: plugins/innexus/src/processor/processor.cpp (485-1925, 2262-2489, setActive in part), plugins/innexus/src/processor/processor_midi.cpp (155-576), plugins/innexus/src/processor/processor_state.cpp (224-289), plugins/innexus/src/dsp/evolution_engine.h, plugins/innexus/src/dsp/harmonic_blender.h, plugins/innexus/src/dsp/harmonic_modulator.h, plugins/innexus/src/dsp/harmonic_physics.h, plugins/innexus/src/dsp/spectral_decay_envelope.h, dsp/include/krate/dsp/processors/harmonic_snapshot.h, dsp/include/krate/dsp/processors/harmonic_frame_utils.h, dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h (loadFrame and the frequency helpers), dsp/include/krate/dsp/processors/partial_tracker.h (updateLifecycles, enforcePartialCap)
  not checked: Clicks on recall from the unfrozen state and on filter changes: no crossfade is started there (only the 2 ms amplitude smoother), not measured; Harmonic physics behind the filter: Coupling can leak energy back into filtered harmonics and keeps old agent state when Stability is switched off and on; read, not measured; A second Capture or Recall trigger in the slice directly after the first; read, no host that sends this was tried; The probes ran on the prebuilt Linux libinnexus_core.a at 44.1 kHz with 128-sample blocks and injected analyses, not on a recorded WAV
july-regressions
  read: plugins/innexus/docs/audit-2026-07-implementation-plan.md, plugins/innexus/src/processor/processor.cpp, plugins/innexus/src/processor/processor_midi.cpp, plugins/innexus/src/processor/processor_messages.cpp, plugins/innexus/src/controller/controller_state.cpp, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/src/dsp/envelope_detector.h, plugins/innexus/src/dsp/harmonic_blender.h, plugins/innexus/src/dsp/harmonic_modulator.h, plugins/innexus/src/dsp/evolution_engine.h, plugins/innexus/src/dsp/spectral_decay_envelope.h, dsp/include/krate/dsp/processors/partial_tracker.h, dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, dsp/include/krate/dsp/processors/multi_pitch_detector.h, dsp/include/krate/dsp/processors/subharmonic_validator.h
  not checked: Fixed (or guarded, or premise stale): WI-1 WI-2 WI-3 WI-4 WI-5 WI-7 WI-8 WI-9 WI-10 WI-13 WI-15 WI-16 WI-17 WI-19 WI-20 WI-22 QS-1 QS-2 QS-3 QS-4 QS-6 QS-7 QS-8 QS-10 QS-11 QS-12 QS-14 QS-15 QS-16 (WI-18: optional optimisation, not measured; QS-5 folded into WI-1); Offline polyphony pass 2 uses the short window only for low fundamentals; not measured; No fix test was built or run; the WI-6 finding is from code reading, not a render
lit-partials
  read: plugins/innexus/src/dsp/dual_stft_config.h, dsp/include/krate/dsp/processors/partial_tracker.h, dsp/include/krate/dsp/processors/multi_source_sieve.h, dsp/include/krate/dsp/core/window_functions.h (Blackman-Harris only), plugins/innexus/src/dsp/sample_analyzer.cpp (analyzeOnThread), plugins/innexus/src/dsp/live_analysis_pipeline.cpp (crossfadeFrames, runPolyphonicAnalysis)
  not checked: F. Rigaud, B. David, L. Daudet, JASA 2013 (hal-00856735), and A Parametric Model of Piano Tuning, DAFx 2011 (hal-00727395): host hal-imt.archives-ouvertes.fr is blocked; measured B per piano note could not be read; EUSIPCO 2012 paper 1569585169, found in the search for piano inharmonicity: host new.eurasip.org is blocked; J. Rauhala, H.-M. Lehtonen, V. Valimaki, Fast automatic inharmonicity estimation algorithm, JASA 121(5), 2007 (DOI 10.1121/1.2719043): only a search summary seen; H. Fletcher 1964 and the full McAulay and Quatieri 1986 paper: originals not opened; the 1988 overview by the authors was read instead; Peak continuation was compared with the 1988 overview only, which refers to another paper for the matching interval; no deviation reported beyond the matcher finding in analysis-partials.json; The stiff-string and F0-error numbers come from STFT + YinPitchDetector + PartialTracker on synthetic tones, without the pre-processing and the subharmonic validator, and not from recorded instruments
lit-pitch
  read: dsp/include/krate/dsp/processors/yin_pitch_detector.h, dsp/include/krate/dsp/processors/multi_pitch_detector.h, dsp/include/krate/dsp/processors/subharmonic_validator.h, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/dsp/dual_stft_config.h, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/docs/polyphonic-f0-design-notes-2026-07.md
  not checked: All measurements use synthetic tones, vowels, chords and noise at 44.1 kHz; no real recordings were available.; Step 5 of YIN: the code interpolates d' where the paper uses the raw d for the abscissa. Measured difference about 1 cent at 1800 Hz and below 0.1 cent at 440 Hz, so not reported.; Hermes 1988 (JASA 83, subharmonic summation), the scoring reference named in subharmonic_validator.h, was not opened; the validator finding rests on measurements only.; de Cheveigne and Kawahara 2001, comparison of F0 estimators: downloaded, not read.; The suggested spectral-flatness gate and validator rule were not run inside the pipeline; the Klapuri prototype was run on one frame per chord and on one single-note pitch only.; MultiSourceSieve's assignment of partials to sources was not compared with the literature.
lit-residual
  read: dsp/include/krate/dsp/processors/residual_analyzer.h, dsp/include/krate/dsp/processors/residual_synthesizer.h, dsp/include/krate/dsp/processors/residual_types.h, dsp/include/krate/dsp/processors/spectral_coring_estimator.h, dsp/include/krate/dsp/processors/partial_tracker.h (peak picking and bandwidth, lines 340-560), dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h (bandwidth noise, lines 860-960, 1015-1060, 1176-1310), dsp/include/krate/dsp/systems/harmonic_model_builder.h (build), dsp/include/krate/dsp/primitives/stft.h (STFT::analyze, OverlapAdd), plugins/innexus/src/dsp/sample_analyzer.cpp (residual calls, lines 255-430 and 540-660), plugins/innexus/src/dsp/live_analysis_pipeline.cpp (lines 75-100, 210-345, 423-645), plugins/innexus/src/processor/processor.cpp (lines 1925-2060, 2284-2312)
  not checked: Already in resynthesis.json and not repeated here; the sources agree with these findings. Offline subtraction with the wrong phase: Serra and Smith 1990 p. 20 says that without the original phases a time domain subtraction cannot be performed, and p. 21 subtracts magnitude spectra instead. Level ripple of the residual: p. 22 advises a synthesis window of four times the hop size, the code uses two. Live residual summed instead of averaged, the 10.3 dB level loss, and the false bandwidth of low notes.; The bandwidth noise itself matches Loris by reading: same modulation formula, 500 Hz Chebyshev lowpass (order 4 here, 3 in Loris), noise power .5 so that the energy is kept. Not measured.; Serra's thesis (stanm58.pdf, 168 pages, downloaded): not opened beyond the page count, so its time domain subtraction with phase was not compared.; Fitz and Fulop on reassignment (arXiv 0903.3080): not opened; Innexus uses no reassignment.; Fitz and Haken's papers on bandwidth-enhanced modelling: not read, only their Loris 1.8 source.; Nothing was measured through the full Processor or a host; the numbers come from LiveAnalysisPipeline, SpectralCoringEstimator and ResidualSynthesizer driven directly at 44.1 kHz.
lit-resynthesis
  read: dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, dsp/include/krate/dsp/processors/harmonic_frame_utils.h, dsp/include/krate/dsp/processors/harmonic_snapshot.h, dsp/include/krate/dsp/processors/partial_tracker.h (updateLifecycles), plugins/innexus/src/dsp/harmonic_blender.h, plugins/innexus/src/dsp/spectral_decay_envelope.h, plugins/innexus/src/dsp/harmonic_modulator.h (applyAmplitudeModulation), plugins/innexus/src/processor/processor.cpp (freeze / morph, live frame, decay, frame advance, blend, modulators, broadcastFrameToVoices), plugins/innexus/src/processor/processor_midi.cpp (initVoiceForNoteOn), plugins/innexus/src/processor/innexus_voice.h (prepare)
  not checked: J. W. Gordon and J. O. Smith, 'A sine generation algorithm for VLSI applications', ICMC 1985: the original was not opened, only Smith's summary of it (CCRMA).; Linear interpolation of partial amplitudes in lerpHarmonicFrame and HarmonicBlender is a written requirement (specs/_archive_/118-musical-control-layer/spec.md, FR-011), so it is not reported. Kazazis, Depalle and McAdams (DAFx-16, equation 2) interpolate log amplitudes, and O'Reilly Regueiro (McGill thesis 2010, chapter 4) found logarithmic amplitude interpolation smoother in listening tests. A partial at 0 dB in A and -60 dB in B is at -6 dB at Morph 0.5 here, against -30 dB with the log law.; No SIMD source (harmonic_oscillator_bank_simd.cpp) was read; the no-bandwidth render path was only measured.; The measurements drive HarmonicOscillatorBank directly, not the whole Processor.
live-sidechain
  read: plugins/innexus/src/dsp/live_analysis_pipeline.h, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/src/dsp/pre_processing_pipeline.h, plugins/innexus/src/dsp/spectral_decay_envelope.h, plugins/innexus/src/processor/processor.cpp (initialize, setActive, setupProcessing, process, onParamsDelivered, nextCut, processSidechainSlice, onCell, render up to the evolution set-up and its end, setBusArrangements, syncResidualGeometry, broadcastFrameToVoices first half), plugins/innexus/src/processor/processor_midi.cpp (initVoiceForNoteOn, handleNoteOn), plugins/innexus/src/processor/innexus_voice.h (reset), plugins/shared/src/processor/process_bus.h (resolveMainOutAnyWidth, resolveInputOrSilence), dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h (loadFrame), dsp/include/krate/dsp/processors/multi_pitch_detector.h (detect, computeSalience), dsp/include/krate/dsp/systems/harmonic_model_builder.h (build, first half), plugins/innexus/resources/au-info.plist, plugins/innexus/resources/auv3/audiounitconfig.h (kSupportedNumChannels line), plugins/innexus/tests/integration/test_sidechain_signal_end.cpp (first two cases), plugins/innexus/tests/integration/test_analysis_feedback.cpp (SC-002)
  not checked: The real analysis delay in ms: no number was measured; getLatencySamples is not overridden (0 reported) and the user documentation gives no figure to compare with; Hop cost on a desktop CPU: the numbers come from a shared 2.1 GHz Xeon VM; Feedback with several voices, physical modelling or harmonic physics on: one mono voice at amounts 0.1, 0.3, 0.5, 1.0 and decays 0, 0.2, 1.0 did not run away and was silent within 8 s of the input stopping. Amount 1.0 set before the first note never sounds, because it replaces the input completely; not reported, as the mix law is explicit in the code; Latency Mode switched both ways under a ringing mono note showed level changes within about 2 dB; polyphonic input was not tried; AU and AUv3 behaviour in a real host: only the channel tables were compared, and they agree (0 in / 2 out and 2 in / 2 out)
measured
  read: specs/innexus-audit/probes/audit_accuracy-results.txt, specs/innexus-audit/probes/audit_audibility-results.txt, dsp/include/krate/dsp/systems/harmonic_model_builder.h, dsp/include/krate/dsp/systems/sympathetic_resonance.h, dsp/include/krate/dsp/processors/partial_tracker.h, dsp/include/krate/dsp/processors/residual_analyzer.h, dsp/include/krate/dsp/processors/residual_synthesizer.h, dsp/include/krate/dsp/processors/spectral_coring_estimator.h, dsp/include/krate/dsp/processors/subharmonic_validator.h, dsp/include/krate/dsp/processors/multi_pitch_detector.h, dsp/include/krate/dsp/processors/yin_pitch_detector.h, dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, dsp/include/krate/dsp/processors/bow_exciter.h, dsp/include/krate/dsp/processors/impact_exciter.h, dsp/include/krate/dsp/processors/waveguide_string.h, dsp/include/krate/dsp/processors/modal_resonator_bank.h, dsp/include/krate/dsp/primitives/spectral_utils.h, plugins/innexus/src/dsp/pre_processing_pipeline.h, plugins/innexus/src/dsp/envelope_detector.h, plugins/innexus/src/dsp/harmonic_modulator.h, plugins/innexus/src/dsp/live_analysis_pipeline.cpp, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/processor/processor.cpp, plugins/innexus/src/processor/processor_midi.cpp, plugins/innexus/src/processor/processor_params.cpp, plugins/innexus/src/processor/innexus_voice.h, plugins/innexus/src/controller/controller.cpp, plugins/innexus/src/parameters/innexus_params.h, plugins/innexus/src/state/component_state.h, tools/innexus_preset_generator.cpp
  not checked: The large files above were read at the places the measurements point to, not from end to end.; No fix was built or measured; the suggested fixes are derived from the code.; Whether the noise added to clean tones at 220 and 440 Hz comes only from the bandwidth estimate: no render with bandwidth forced to 0 exists.; Why live white noise is +20.7 dB in the analysis but +13.9 dB through the Processor.; The rows for chords (S8): the probe caps them as outside the promise of the mono path, so they were not traced to a cause.; Spurious partials between the harmonics of the tone + noise source.; Why Impact Brightness and Body Material change the sound so little (band distance 0.27 and 0.00 to 0.53): the probe's source and note may be the cause.; ADSR Release Curve: the probe measures the held level and the end of the tail, which the curve does not move, so its inert verdict proves nothing.; Sidechain-only parameters (Responsiveness, Analysis Feedback) in the preset audibility run, which used sample sources.
parameters
  read: plugins/innexus/src/plugin_ids.h, plugins/innexus/src/parameters/innexus_params.h, plugins/innexus/src/parameters/state_ranges.h, plugins/innexus/src/parameters/note_value_ui.h, plugins/innexus/src/processor/processor_params.cpp, plugins/innexus/src/controller/controller_param_display.cpp
  not checked: processor.h, component_state.h, controller.cpp registration: read only the parameter-related parts (grep and ranges); uidesc default-value and visibility of context-dependent controls were not compared one by one; DSP-side curves of physical-model parameters inside the KrateDSP classes; no test or probe was built or run
physical-path
  read: plugins/innexus/src/processor/innexus_voice.h, plugins/innexus/src/dsp/physical_model_mixer.h, plugins/innexus/src/processor/processor_midi.cpp, plugins/innexus/src/processor/processor.cpp (voice loop, per-cell physical parameters, broadcastFrameToVoices, syncLevelSmoothers), plugins/innexus/src/processor/processor_params.cpp (physical-model cases, partly), dsp/include/krate/dsp/processors/modal_resonator_bank.h (functions Innexus calls), dsp/include/krate/dsp/processors/waveguide_string.h (prepare, setters, process, closeLoop, silence, noteOn), dsp/include/krate/dsp/processors/bow_exciter.h, dsp/include/krate/dsp/processors/impact_exciter.h (trigger), dsp/include/krate/dsp/processors/body_resonance.h (lifecycle, setParams, process), dsp/include/krate/dsp/systems/sympathetic_resonance.h, specs/membrum-audit/report.md (MB-008, MB-017, MB-022, MB-035, MB-039, MB-106 opened; the other matching titles only listed)
  not checked: Physical path in sidechain mode and at sample rates other than 44.1 kHz: all measurements use injected sample analyses at 44.1 kHz.; Real WAV analyses: how often real frames gate partials, and whether a partial changes its slot between frames (which would retune a ringing mode).; Factory presets: which ones use the physical path and would change with the proposed fixes.; ImpactExciter::process, the body's FDN internals and the SIMD sympathetic kernel were not read line by line.; Body and stiffness parameter extremes over long renders.; MB-008 (retune lag) is not hit: Innexus runs the bank per sample with smoothing off. MB-022 (SVF cut at pulse end) looks fixed in today's header (the ringing_ state), by reading only. MB-039 and MB-106 concern Membrum's voice retirement, which Innexus does not use.
resynthesis
  read: dsp/include/krate/dsp/processors/residual_analyzer.h, dsp/include/krate/dsp/processors/residual_synthesizer.h, dsp/include/krate/dsp/processors/spectral_coring_estimator.h, dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, dsp/include/krate/dsp/processors/harmonic_frame_utils.h, dsp/include/krate/dsp/processors/harmonic_types.h, dsp/include/krate/dsp/processors/residual_types.h, dsp/include/krate/dsp/processors/partial_tracker.h (peak detection, matching, lifecycles), dsp/include/krate/dsp/systems/harmonic_model_builder.h, plugins/innexus/src/processor/processor.cpp (syncResidualGeometry, broadcastFrameToVoices, frame loading, sample loop), plugins/innexus/src/processor/processor_midi.cpp (note-on, pitch bend, note expression), plugins/innexus/src/processor/innexus_voice.h (prepare, transitions), plugins/innexus/src/dsp/sample_analyzer.cpp (analysis loops), plugins/innexus/src/dsp/live_analysis_pipeline.cpp (mono path, mode choice)
  not checked: The SIMD path processMcfBatchSIMD in the DSP library: only its output was measured. A 440 Hz partial drifts by 0.0000 dB in 10 minutes, a high partial near the coefficient clamp was not run for minutes.; Stability with detune, frequency modulation, pitch bend, inharmonicity and note expression together on a high partial: read only. The effective coefficient is clamped to 1.99 on the scalar stereo path and in the state rewrite, and partials at or above Nyquist get gain 0. No divergence was found by reading.; All measurements are at 44.1 kHz with synthetic signals. No real recordings were used.; The silent residual for low-confidence frames in sidechain mode (processor.cpp:1411) is read from the code, not measured.; The level step when spectral decay skips the normalisation, and the pan and detune step of partials that fade out after the partial count shrinks, were noticed but not measured.; The polyphonic bank path (loadPolyphonicFrame, setSourcePitch): Innexus does not call it.
threading
  read: plugins/innexus/src/dsp/sample_analyzer.h, plugins/innexus/src/dsp/sample_analyzer.cpp, plugins/innexus/src/dsp/sample_analysis.h, plugins/innexus/src/processor/processor.h, plugins/innexus/src/processor/processor.cpp, plugins/innexus/src/processor/processor_messages.cpp, plugins/innexus/src/processor/processor_state.cpp, plugins/innexus/src/processor/processor_midi.cpp, plugins/innexus/src/controller/controller.cpp, plugins/innexus/src/controller/controller_state.cpp, plugins/innexus/src/controller/controller_view_sync.cpp, plugins/shared/src/display/shared_display_bridge.h, plugins/shared/src/display/shared_display_bridge.cpp
  not checked: The covered processor.cpp, processor_midi.cpp, controller.cpp and sample_analyzer.cpp were read only where data crosses threads; most of Processor::render and the middle of analyzeOnThread (lines 330-560) were not read; malloc-family calls inside process() at run time: only a grep of fft.h (pffft_aligned_malloc and pffft_new_setup in its prepare path) and of the prepare() calls in live_analysis_pipeline.cpp, no run with a malloc hook; connect() or disconnect() while process() runs (dataExchange_ is a plain unique_ptr): whether a host does this was not checked; The Steinberg DataExchangeHandler fallback queue and its own threads; BlockAutomation::readPending inside the shared slicer: only its request flag was read; No run on ARM: memory orders were judged by reading. Read and found right: the pendingLoadState_ protocol, the memory-slot triple buffer, the pending ADSR message flags, currentAnalysis_, and the analyser's join in its destructor
voices-levels
  read: plugins/innexus/src/processor/processor_midi.cpp, plugins/innexus/src/processor/innexus_voice.h, plugins/innexus/src/processor/processor.cpp, plugins/innexus/src/dsp/envelope_detector.h, plugins/innexus/src/processor/processor_state.cpp, plugins/innexus/src/processor/processor_messages.cpp, plugins/innexus/src/controller/controller.cpp, plugins/shared/src/midi/midi_event_dispatcher.h, dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/primitives/adsr_envelope.h
  not checked: The table-curve and coefficient code of adsr_envelope.h below gate(): only reset(), gate() and the setters were read; Unison, round-robin and soft-steal paths of voice_allocator.h: Innexus does not use them; Factory presets were not rendered: limiter use was measured on synthetic 1/k spectra only (at velocity 1 and default levels no sample of a single note and about 1.1 % of the samples of a 4-note chord pass the 0.85 knee in stereo); Levels and limiter use with the physical model, the sympathetic resonance or a raised Residual Level; Whether a DetectedADSR message that arrives with the editor closed still shows right after reopening
weak-tests
  read: plugins/innexus/tests/integration/innexus_processor_tests.cpp, plugins/innexus/tests/integration/sample_load_e2e_tests.cpp, plugins/innexus/tests/integration/test_physical_model_output_levels.cpp, plugins/innexus/tests/integration/test_analysis_feedback.cpp, plugins/innexus/tests/integration/test_m6_pipeline_integration.cpp, plugins/innexus/tests/integration/transition_crossfade_tests.cpp, plugins/innexus/tests/integration/test_polyphonic_mpe.cpp, plugins/innexus/tests/integration/test_sidechain_signal_end.cpp, plugins/innexus/tests/integration/test_adsr_envelope.cpp, plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp, plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp, dsp/tests/unit/processors/residual_analyzer_tests.cpp
  not checked: No test was built or run; all findings come from reading the code.; Files found only through pattern search and not opened in full: state/VST/controller tests, harmonic_memory, evolution, harmonic physics, DSP tracker/builder/oscillator-bank/residual-synthesizer suites.; Octave-trap coverage beyond the SubharmonicValidator and WI-24 case names.; Feedback stability bars beyond SC-002/004/005/006.

```

## 4. Measurements

- [audit_accuracy-0_selfcheck-detail.csv](probes/audit_accuracy-0_selfcheck-detail.csv)
- [audit_accuracy-0_selfcheck.csv](probes/audit_accuracy-0_selfcheck.csv)
- [audit_accuracy-A_analysis-detail.csv](probes/audit_accuracy-A_analysis-detail.csv)
- [audit_accuracy-A_analysis.csv](probes/audit_accuracy-A_analysis.csv)
- [audit_accuracy-B2_live-detail.csv](probes/audit_accuracy-B2_live-detail.csv)
- [audit_accuracy-B2_live.csv](probes/audit_accuracy-B2_live.csv)
- [audit_accuracy-B_resynthesis-detail.csv](probes/audit_accuracy-B_resynthesis-detail.csv)
- [audit_accuracy-B_resynthesis.csv](probes/audit_accuracy-B_resynthesis.csv)
- [audit_accuracy-C1_matrix-detail.csv](probes/audit_accuracy-C1_matrix-detail.csv)
- [audit_accuracy-C1_matrix.csv](probes/audit_accuracy-C1_matrix.csv)
- [audit_accuracy-C1b_belowlimiter-detail.csv](probes/audit_accuracy-C1b_belowlimiter-detail.csv)
- [audit_accuracy-C1b_belowlimiter.csv](probes/audit_accuracy-C1b_belowlimiter.csv)
- [audit_accuracy-C2_notes-detail.csv](probes/audit_accuracy-C2_notes-detail.csv)
- [audit_accuracy-C2_notes.csv](probes/audit_accuracy-C2_notes.csv)
- [audit_accuracy-C3_clicks-detail.csv](probes/audit_accuracy-C3_clicks-detail.csv)
- [audit_accuracy-C3_clicks.csv](probes/audit_accuracy-C3_clicks.csv)
- [audit_accuracy-C4_modulators-detail.csv](probes/audit_accuracy-C4_modulators-detail.csv)
- [audit_accuracy-C4_modulators.csv](probes/audit_accuracy-C4_modulators.csv)
- [audit_accuracy-C5_feedback-detail.csv](probes/audit_accuracy-C5_feedback-detail.csv)
- [audit_accuracy-C5_feedback.csv](probes/audit_accuracy-C5_feedback.csv)
- [audit_accuracy-D_attribution-detail.csv](probes/audit_accuracy-D_attribution-detail.csv)
- [audit_accuracy-D_attribution.csv](probes/audit_accuracy-D_attribution.csv)
- [audit_accuracy-results.txt](probes/audit_accuracy-results.txt)
- [audit_accuracy.cpp.txt](probes/audit_accuracy.cpp.txt)
- [audit_audibility-params-rows.csv](probes/audit_audibility-params-rows.csv)
- [audit_audibility-params-summary.csv](probes/audit_audibility-params-summary.csv)
- [audit_audibility-presets-features.csv](probes/audit_audibility-presets-features.csv)
- [audit_audibility-presets-inert.csv](probes/audit_audibility-presets-inert.csv)
- [audit_audibility-presets-sameness.csv](probes/audit_audibility-presets-sameness.csv)
- [audit_audibility-presets-summary.csv](probes/audit_audibility-presets-summary.csv)
- [audit_audibility-recheck.csv](probes/audit_audibility-recheck.csv)
- [audit_audibility-results.txt](probes/audit_audibility-results.txt)
- [audit_audibility.cpp.txt](probes/audit_audibility.cpp.txt)

## 5. Findings

### Critical

#### INX-001 — HarmonicModelBuilder smooths amplitudes by array slot while PartialTracker reorders the slots every frame, so partials inherit each other's level

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/systems/harmonic_model_builder.h:130-169`

**Problem.** The 5-frame median buffers, the fast / slow smoothers and smoothedBandwidth_ are indexed by the position i in the partials array. That position is not a track identity: PartialTracker::updateLifecycles (partial_tracker.h:819-945) rebuilds the array every frame as matched tracks in peak order, then grace-held tracks, then births. One birth or death moves every later partial to another slot, and its smoothers then carry the previous occupant's level. A slot that was unused also keeps the state of its last occupant until reset(). The -60 dB relative gate runs on the smoothed amplitude, so it cannot remove the result.

**Consequence.** Loud false partials and dropped true ones in steady material, offline and live. A triad with no energy above 3 kHz gives partials at 6 to 20 kHz at -21 to -26 dBFS, heard as random whistles. In a steady tone with -60 dBFS hiss, weak harmonics jump up by 20 to 30 dB and strong ones drop out.

**Evidence.** Code: `medianAmps[i] = applyMedianFilter(static_cast<size_t>(i), partials[i].amplitude);` and `fastSmoothers_[idx].setTarget(medianAmps[i]);` against `auto& np = newPartials[static_cast<size_t>(newCount)]` in the tracker. Measured at 44.1 kHz through the real SampleAnalyzer: C3+E3+G3, 15 harmonics each (highest component 2940 Hz): a partial at 20204 Hz at -25.7 dBFS, and 109 of 180 frames hold a partial above 4 kHz louder than -50 dBFS; live mono 6492 Hz at -21.3 dBFS, live poly 7726 Hz at -26.7 dBFS. STFT + tracker + builder alone on the same chord: built amplitude 0.0798 at 16914 Hz while the tracker's raw amplitude of that partial printed as 0.0000000. 440 Hz tone with odd harmonics 0.2/n, even harmonics 0.002 and noise at 0.001 RMS, SampleAnalyzer: h2 true -54.0 dB, built -69.4..-25.4; h7 true -30.9 dB, more than 3 dB off in 79 of 180 frames. In the isolated chain the raw tracker amplitudes of h1..h10 stay within 5 dB.

**Suggested fix.** Give each track a stable state slot and key the builder by it. (1) harmonic_types.h, struct Partial: append `int stateSlot = -1;` (0..kMaxPartials-1, unique among live tracks; -1 = none). (2) partial_tracker.h, updateLifecycles: matched and grace-held partials copy prev.stateSlot; a birth takes the lowest slot not used by any partial already in newPartials (a std::array<bool, kMaxPartials> on the stack, no allocation); there are at most kMaxPartials partials, so one is always free. enforcePartialCap copies whole Partials and needs no change. (3) harmonic_model_builder.h, build(): `const size_t s = partials[i].stateSlot >= 0 ? size_t(partials[i].stateSlot) : size_t(i);` and use s for medianBuffer_, medianWriteIndex_, medianBufferFilled_, fastSmoothers_, slowSmoothers_ and smoothedBandwidth_. When partials[i].age == 0, first clear the state of s (median empty, both smoothers reset(), bandwidth = the raw value). MultiSourceSieve::buildPolyphonicFrame copies whole Partials, so the poly path works unchanged. Hand-built partials in existing tests keep the index fallback.

**Failing test.** TEST_CASE("SampleAnalyzer: a chord gives no partials above its highest component", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: write a 3 s 44.1 kHz WAV of 130.8 + 164.8 + 196.0 Hz, each with 15 harmonics at 0.15/n, analyse it, and for frames 60..239 assert that every partial above 4000 Hz has amplitude < 0.0005. Today it reaches 0.052. Second case in dsp/tests/unit/systems/harmonic_model_builder_tests.cpp, "HarmonicModelBuilder: smoothing follows the track, not the slot": feed two steady tracks (0.2 and 0.002, age 10, stateSlot 0 and 1) for 50 frames, swap their array positions, and assert that each built amplitude stays within 0.5 dB of its own level.

**Also reported as.** measured: Measured: the model builder smooths by array slot while the tracker reorders slots, so a constant tone comes back with wrong, moving harmonics. build() keeps its median buffer, its fast and slow smoothers and smoothedBandwidth_ per array slot i. PartialTracker::updateLifecycles rebuilds the partial array every frame (matched tracks in peak-frequency order, then grace tracks, then births), so one micro-peak that appears or disappears moves every partial above it to another slot. Each partial then takes over the amplitude history of a neighbour. Fix proposed there: In harmonic_types.h add `int trackId = -1` to Partial. In partial_tracker.h updateLifecycles() give every new track a free id in 0..kMaxPartials-1 at birth, copy it through matches and grace, release it at death, clear the ids in reset(). In HarmonicModelBuilder::build() index medianBuffers, fastSmoothers_, slowSmoothers_ and smoothedBandwidth_ by trackId (fall back to i when trackId < 0) and reset that entry when the partial's age is 0. The oscillator bank keeps its state per slot too (harmonic_oscillator_bank.h loadFrame), so also keep a track in the same output slot for its whole life, or key the bank by trackId.

**Verification.** Round 1, confirmed: harmonic_model_builder.h:130-169 keys the median, both smoothers and smoothedBandwidth_ by array position, while partial_tracker.h:819-945 rebuilds the array every hop (matched in peak order, then grace, then births) and nothing restores track identity between them (sample_analyzer.cpp:397 and :601, live_analysis_pipeline.cpp:526 and :616); the age gate does not help because moved tracks are old, and the -60 dB gate runs on the already contaminated value. I re-ran the C3+E3+G3 chord (no source energy above 2940 Hz) with my own probe: STFT + tracker + builder gives a built amplitude of 0.085 (-21 dBFS) at 18.9 kHz where the tracker's raw amplitude is 3e-8, and no raw partial above 4 kHz passes -50 dBFS in any frame against built ones in 160 of 198 frames. The real SampleAnalyzer on the same chord has a partial above 4 kHz over -50 dBFS in 93 of 180 frames, worst -28 dBFS at 5861 Hz (the finding has 109 of 180 and -25.7 dBFS; same size, exact values not reproduced). The audit's case D agrees on constant tones, 22 to 53 dB mean worst-harmonic error at 110, 880, 1760 Hz and the vowel, but about 0 dB at 220, 440 and 3520 Hz and for the missing-F0 tone, so clean tones whose slots never move are not affected. I did not re-run the 440 Hz plus hiss case or the live figures; the live path was checked by reading only.

#### INX-003 — Reopening a project overwrites the saved ADSR with the sample's detected envelope

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/processor/processor.cpp:2332-2352`

**Problem.** applyState calls loadSample(s.filePath), which starts an asynchronous analysis, and then stores the saved ADSR values. When the analysis finishes, checkForNewAnalysis unconditionally stores detectedADSR, forces adsrAmount 1.0 and raises DetectedADSR, which moves the editor knobs.

**Consequence.** Every project or preset with a sample path loses the user's ADSR Attack/Decay/Sustain/Release/Amount shortly after load; the envelope and knobs change and the next save persists the detected values.

**Evidence.** processor.cpp:2335 'adsrAttackMs_.store(adsr.attackMs, ...)', :2349 'adsrAmount_.store(1.0f, ...)', :2353 'detectedAdsrPending_.store(true, ...)'; processor_state.cpp:475-476 'if (!s.filePath.empty()) loadSample(s.filePath);' followed at :539-543 by 'adsrAttackMs_.store(s.adsrAttackMs); ... adsrAmount_.store(s.adsrAmount);'. No guard exists (grep of detectedADSR / adsrAmount_.store).

**Suggested fix.** Add a parameter to Processor::loadSample (e.g. bool adoptDetectedAdsr), stored in a std::atomic<bool> member before startAnalysis; processor_state.cpp applyState passes false, the LoadSampleFile message handler passes true. checkForNewAnalysis stores the ADSR values, Amount and detectedAdsrPending_ only when it is true. Keep: a user load or drop still auto-fills and enables the ADSR, and voice.sustainLoopStart/End are still taken from the analysis in both cases.

**Failing test.** TEST_CASE "Innexus state load keeps the saved ADSR after the sample re-analysis" in plugins/innexus/tests/integration: load a generated WAV, set Attack norm 0.8 and Amount 0.3, getState, setState into a new processor, process until the analysis is consumed, assert getAdsrAttackMs() and the amount equal the saved values.

**Also reported as.** parameters: Project reload overwrites saved ADSR with the detected envelope and forces Envelope Amount to 100%. setState restores the nine ADSR values and calls loadSample(s.filePath) (processor_state.cpp:475-476, 539-547). When that re-analysis finishes, checkForNewAnalysis unconditionally stores the detected attack/decay/sustain/release and amount=1.0, with no distinction between a user sample load and a state restore. Fix proposed there: Add std::atomic<bool> keepAdsrOnNextAnalysis_ to Processor (processor.h). In processor_state.cpp, at the loadSample(s.filePath) call in the state apply path, set it true before the call; set it false in the user file-load path (processor_messages.cpp:332 before loadSample). In checkForNewAnalysis (processor.cpp), exchange it to false; when it was true, still set voice.sustainLoopStart/End but skip the four adsr*Ms/Sustain stores, the adsrAmount_ store and detectedAdsrPending_. Make sure a state restore with an empty path leaves the flag false.; threading: Reloading a project or preset that has a sample replaces the saved envelope with the detected one. Processor::applyState (processor_state.cpp) calls loadSample(s.filePath), which starts the analysis thread, and then stores the state's nine ADSR values. When the analysis finishes, 0.5 s to several seconds later, process() takes it in checkForNewAnalysis(), which unconditionally stores the detected attack, decay, sustain and release and sets adsrAmount_ to 1.0. Nothing tells an analysis the user asked for (Load Sample: auto-populate is wanted) from one started to restore a saved state (the saved values must stay). The two writers race and the analysis practically always lands last. It also raises detectedAdsrPending_, so the controller's knobs are overwritten too. Fix proposed there: Carry the origin of the load with the result, not in a separate flag (a flag would race with an analysis already finished). Add 'bool applyDetectedAdsr = true;' to SampleAnalysis (src/dsp/sample_analysis.h). Give SampleAnalyzer::startAnalysis(filePath, bool applyDetectedAdsr = true) and pass it through analyzeOnThread, which stores it in the analysis it publishes. Give Processor::loadSample(filePath, bool applyDetectedAdsr = true) the same argument; applyState calls loadSample(s.filePath, false), the LoadSampleFile message keeps the default. In checkForNewAnalysis, always set voice.sustainLoopStart / sustainLoopEnd from the detected frames, but store the four ADSR atomics, adsrAmount_ and detectedAdsrPending_ only when result->applyDetectedAdsr is true.; voices-levels: Reloading a project replaces the saved ADSR with the detected one and forces Amount to 1. Processor::applyState restores the nine ADSR values and also calls loadSample(s.filePath). When that background analysis finishes, checkForNewAnalysis writes the detected attack, decay, sustain and release and Amount = 1 over the values just restored, with no distinction between a user load and a state load. Fix proposed there: processor.h / processor.cpp: give loadSample a second argument `bool applyDetectedEnvelope = true`, stored in a std::atomic<bool> applyDetectedEnvelope_ before startAnalysis. Processor::applyState (processor_state.cpp:476) passes false; the sample-load message in processor_messages.cpp keeps true. In checkForNewAnalysis always store sustainLoopStart / sustainLoopEnd of the voices, but write the five ADSR atomics and raise detectedAdsrPending_ only when the flag is true. No state format change.

**Verification.** Round 1, confirmed: applyState (processor_state.cpp:475-476) starts the same asynchronous analysis as the user's LoadSampleFile message (processor_messages.cpp:332), then stores the saved ADSR at :539-543; loadSample (processor.cpp:2375) carries no origin. The next process() call after the analysis completes reaches checkForNewAnalysis (processor.cpp:513-514), whose only gate is a pending state hand-off, so it runs after the restore and unconditionally stores the detected attack, decay, sustain and release, sets Amount to 1.0 (:2335-2349) and raises detectedAdsrPending_, which makes the controller set the five knobs (controller.cpp:1246). getState reads the same atomics (processor_state.cpp:413), so the next save persists the detected values. It contradicts the feature's own spec, which says all ADSR values are restored on reopening a project (specs/_archive_/124-adsr-envelope-detection/spec.md:90), so auto-populate on a user load is intended but this is not. Limits: it needs a state with a readable sample path and ADSR values that differ from the detected ones (an edited envelope, or Amount below 1); time scale and the three curves survive; traced in the source, not run.

#### INX-004 — Waveguide string is tuned to the analysed sample's F0, not to the played key: every key gives the same string pitch

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:331-334`

**Problem.** initVoiceForNoteOn passes voice.morphedFrame.f0 (the F0 measured in the source) to WaveguideString::noteOn. The played pitch, targetPitch (key plus bend), is computed at the top of the same function and is used for the oscillator bank and the modal bank, but not for the string. The MIDI note is used only when the frame has no F0.

**Consequence.** With Resonance Type = Waveguide the string plays one fixed pitch on the whole keyboard while the harmonics follow the key. The instrument is out of tune with itself on every key except the sample's own root.

**Evidence.** `float f0 = voice.morphedFrame.f0; if (f0 <= 0.0f) f0 = Krate::DSP::midiNoteToFrequency(noteNumber); voice.waveguideString.noteOn(f0, velocity);`. Measured through Processor::process (44.1 kHz, source F0 220 Hz, Impact, mix 1, harmonics 0): keys 48 / 60 / 72 (130.8 / 261.6 / 523.3 Hz) gave 219.4 / 219.4 / 219.4 Hz on Waveguide, and 130.9 / 260.9 / 525.0 Hz on Modal.

**Suggested fix.** processor_midi.cpp, initVoiceForNoteOn: replace the f0 block before waveguideString.noteOn with `voice.waveguideString.noteOn(targetPitch, velocity);` (targetPitch is already in scope, is always > 0 and includes the pitch bend).

**Failing test.** TEST_CASE("Innexus_WaveguideString_PlaysThePlayedKey") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp: inject a 200-frame analysis with f0 = 220 Hz and 8 harmonic partials; set kResonanceTypeId 1.0, kExciterTypeId 0.5, kPhysModelMixId 1.0, kHarmonicLevelId 0.0; play keys 48, 60 and 72 through Processor::process. Assert that the autocorrelation pitch of samples 8000-14000 is within 2 % of the key's frequency. Today all three read 219.4 Hz.

**Also reported as.** measured: Measured: the waveguide string always sounds at the analysed sample's pitch, never at the played key. initVoiceForNoteOn tunes the string with voice.morphedFrame.f0, the F0 of the source, and uses the key only when that is zero. The strike-position comb of the Impact exciter is computed from the same F0. Fix proposed there: processor_midi.cpp initVoiceForNoteOn: compute the target pitch of the key (note number, tuning and bend, as used for the oscillator bank) and pass it to waveguideString.noteOn() and as the f0 argument of impactExciter.trigger(). Do the same wherever the bank's pitch is changed by bend or tuning once the string has a retune call.; voices-levels: Waveguide string and impact comb are tuned to the analysed sample's pitch, not the played note. initVoiceForNoteOn passes voice.morphedFrame.f0, the fundamental of the analysed audio, to waveguideString.noteOn and impactExciter.trigger. The MIDI pitch is used only when the frame has no F0. Nothing else in the plugin ever sets the string's frequency, so pitch bend and tuning expression never reach it either. The modal bank is scaled by targetPitch / f0 and is right. Fix proposed there: processor_midi.cpp, initVoiceForNoteOn: use the already computed targetPitch (basePitch * bendRatio) for impactExciter.trigger and waveguideString.noteOn. For bends, call voice.waveguideString.setFrequency(targetPitch) where a voice's target pitch changes: handlePitchBend, onNoteExpression (kTuningTypeID) and broadcastFrameToVoices (processor.cpp, after targetPitch is computed); setFrequency is the smoothed setter in waveguide_string.h:200. Factory presets that use the waveguide will change pitch; re-check their levels.; physical-path: Impact strike-position comb is computed from the source's F0, not from the played pitch. ImpactExciter::trigger sets its comb delay to floor(position x sampleRate / f0). Innexus passes morphedFrame.f0, while the resonator it strikes is tuned to targetPitch. Fix proposed there: processor_midi.cpp, initVoiceForNoteOn: pass targetPitch to impactExciter.trigger and drop the f0 fallback.

**Verification.** Round 1, confirmed: processor_midi.cpp initVoiceForNoteOn computes targetPitch from key and bend and gives it to the oscillator bank and, through pitchRatio, to the modal bank, but for resonanceType == 1 it calls waveguideString.noteOn(voice.morphedFrame.f0, velocity), the source F0; the note number is only the f0 <= 0 fallback. WaveguideString::noteOn (waveguide_string.h:782-797) sets the loop from that value, and no setFrequency or retune call exists anywhere in plugins/innexus/src, so nothing corrects it later; processor.cpp:2031 then plays the string as physicalSample. It is not a documented decision: the spec 129 acceptance scenario asks that notes at different pitches each track their F0 within 1 cent, and the roadmap lists a new note and pitch bend as retune events. The repository probe agrees (audit_accuracy-results.txt:45, C2: with Impact, 100 % of the energy is on multiples of the injected 110 Hz at every note 24-108); I did not re-run the hunter's own 219.4 Hz measurement. The error is the full interval between key and source F0 (an octave or more across the keyboard); it needs Waveguide and mix > 0, which are not the defaults, but six factory presets in tools/innexus_preset_generator.cpp (lines 339, 372, 410, 448, 1219, 1395) use them at mix 0.4 to 0.7.

#### INX-005 — A partial changes slot from hop to hop, so oscillators and per-slot smoothers jump to another harmonic at full level

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:264`

**Problem.** HarmonicOscillatorBank (sinState_, currentAmplitude_, epsilon_ at index i) and HarmonicModelBuilder (median buffer, fast / slow smoothers and smoothedBandwidth_ at index i, harmonic_model_builder.h:132) treat index i of HarmonicFrame::partials as the identity of a partial. PartialTracker::updateLifecycles (partial_tracker.h:829) rebuilds the list every frame: matched partials are written at newCount++ in peak (ascending frequency) order, then grace partials, then births. One peak more or less below a partial moves every partial above it to another slot. harmonic_modulator.h (getFrequencyMultipliers, getPanOffsets: slot = harmonic - 1) and the Partial Count clamp in broadcastFrameToVoices also assume slot order.

**Consequence.** A noise-floor peak that lands in slot 0 or 1 inherits the smoothed amplitude of the fundamental: the analysis of a clean 880 Hz tone returns harmonic 25 at 215 Hz with the loudest amplitude of the frame. The bank then slides its loudest oscillator to harmonic 25 for one hop and back. The output is a hash of partial jumps, clearest on tones with few partials or a little background noise.

**Evidence.** Code: `auto& np = newPartials[static_cast<size_t>(newCount)];` with `for (int p = 0; p < numPeaks_ ...)` against `harmonicIndex_[i] = partial.harmonicIndex;`. Dump for 880 Hz, 10 harmonics: frame 60 `[s0 h25 215.5Hz a0.2806] [s1 h25 442.1Hz a0.1395] [s2 h1 879.1Hz a0.1254]`, frame 61 `[s0 h1 879.1Hz a0.2806]`. Measured with SampleAnalyzer (3 s WAV, float32): frames where a slot within 30 dB of the peak changed its harmonic: 880 Hz clean 172 of 212, 880 Hz with a -60 dB noise floor 204 of 212, 440 Hz 20 harmonics with noise at .001 210 of 212. SampleAnalyzer -> HarmonicOscillatorBank, energy between the harmonics relative to the harmonics: 440 Hz sine +1.2 dB, 880 Hz -7.5 dB. With a prototype of the fix below: 440 Hz sine -33.8 dB, 880 Hz -27.8 dB, slot changes 0, 8 and 31 of 212.

**Suggested fix.** dsp/include/krate/dsp/processors/partial_tracker.h, updateLifecycles(): keep each track in its slot. Write a matched partial to index prevSlot (not newCount), a partial in its grace period to index prev, and a birth to the lowest index not used in this frame; move grace and frequency history with the same index; set activeCount_ to the highest used index + 1 (unused slots stay default: frequency 0, amplitude 0, which matchTracks already treats as dead). dsp/include/krate/dsp/systems/harmonic_model_builder.h, build(), Step 1: when partials[i].age == 0 reset that slot's median buffer (medianWriteIndex_, medianBufferFilled_), fastSmoothers_[i], slowSmoothers_[i] and smoothedBandwidth_[i], so a new track does not inherit the old one's level. Both edits were prototyped and give the numbers above. Then make the slot-order consumers use harmonicIndex: HarmonicModulator::getFrequencyMultipliers / getPanOffsets (pass the frame's harmonic indices), and the Partial Count clamp in Processor::broadcastFrameToVoices (drop partials with harmonicIndex above the count instead of cutting the list). PartialTracker is used only by Innexus (sample_analyzer.cpp, live_analysis_pipeline.h). The analysis of every sample changes, so reference renders move.

**Failing test.** TEST_CASE("SampleAnalyzer: an audible partial keeps its slot from frame to frame", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: analyse 3 s of 880 Hz with 10 harmonics at .3/k; over frames 40..end-5 assert that fewer than 5 % of the frames have a slot with amplitude above .0316 x the frame maximum whose harmonicIndex differs from the same slot of the previous frame (today 172 of 212), and that no such partial has a harmonicIndex above 10. Second assertion: load the frames of a 440 Hz sine into a HarmonicOscillatorBank at 440 Hz and assert the energy between the harmonics is below -25 dB (today +1.2 dB).

**Verification.** Round 1, confirmed: PartialTracker::updateLifecycles (partial_tracker.h:820) packs matched peaks at newCount++ in peak order, then grace partials, then births, and never uses prevSlot as the output index, while peak detection keeps everything above 1e-6 (partial_tracker.h:396 ff.), so micro-peaks between harmonics shift the slots. HarmonicModelBuilder::build (harmonic_model_builder.h:132 ff.) runs its median, fast / slow smoothers and bandwidth smoother per array index with no reset on a track change, and HarmonicOscillatorBank::loadFrame (harmonic_oscillator_bank.h:264) retargets index i while keeping its phase and current amplitude; no step in SampleAnalyzer (sample_analyzer.cpp:397, 601), LiveAnalysisPipeline (live_analysis_pipeline.cpp:526) or Processor::broadcastFrameToVoices (processor.cpp:2414) re-orders by harmonicIndex, and I found no comment that documents this as intended. The independent probe audit_accuracy case D (source checked) measures, on constant tones, a slot change in 97 % (110 Hz), 77 % (880 Hz), 99 % (1760 Hz) and 99.5 % (vowel) of the frames and a mean worst-of-harmonics-1-8 builder error of 22 to 24 dB (110 Hz, vowel) and 37 dB (880 Hz), but 0 % and about 0 dB at clean 220 and 440 Hz, so it depends on the material. Case B shows the vowel coming back at 0.3 dB and 1760 Hz at -7.7 dB harmonic-to-noise at default settings; bandwidth noise and transient suppression contribute to those output figures, so they are not all due to the slots. The finding's own 440 Hz sine figure (+1.2 dB) and its prototype results were not reproduced here.

#### INX-006 — Mono mode: releasing any key releases the sounding note, so legato playing goes silent

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:529-548`

**Problem.** The mono branch of handleNoteOff never compares the released pitch with voice.midiNote. After note-on C4, note-on E4, note-off C4 (every overlapped or legato change), the voice that now plays E4 enters its release. Mono is the default voice mode.

**Consequence.** The held new note fades to silence as soon as the previous key is lifted. Any legato line or overlapping clip loses notes.

**Evidence.** `auto& voice = voices_[0]; if (!voice.active || voice.inRelease) return; voice.adsr.gate(false);` with `[[maybe_unused]] int32_t noteId` and no use of noteNumber in this branch. Measured with the real Processor: E4 held at rms 0.3547, 2 s after C4's note-off rms 0.0000000 while E4 is still held.

**Suggested fix.** processor_midi.cpp, Processor::handleNoteOff, mono branch: release only when the event belongs to the sounding note: if both voice.noteId and noteId are >= 0 compare them, else compare noteNumber with voice.midiNote; otherwise return without touching the voice. Keep sympatheticResonance_.noteOff(noteId) running for the ignored note-off. Returning to a still-held earlier key needs a held-note stack and is a separate product decision, not part of this fix.

**Failing test.** TEST_CASE "Innexus_MonoNoteOffOfAnEarlierKeyKeepsTheHeldNote" in plugins/innexus/tests/unit/processor/voice_lifecycle_test.cpp (new): mono, inject an analysis, note-on 60, 100 blocks, note-on 64, 100 blocks, note-off 60, run 2 s; assert the output rms is within 1 dB of the rms before the note-off; then note-off 64 and assert silence after the release.

**Verification.** Round 1, confirmed: The mono branch of handleNoteOff (processor_midi.cpp:529-548) releases voices_[0] without reading noteNumber or noteId, although initVoiceForNoteOn has overwritten voice.midiNote with the newer key (processor_midi.cpp:166). Nothing upstream filters it: dispatchMidiEvent and onNoteOff (processor_midi.cpp:55-58) pass every note-off straight through, and only the poly branch matches the pitch, via voiceAllocator_.noteOff. Mono is the default (processor.h:751), and with the defaults ADSR amount 0 and release 100 ms (processor.h:735, 616) the held note decays with tau 100 ms until the voice is freed at gain 1e-6, about 1.4 s later (processor.cpp:2115-2124), which agrees with the reported silence after 2 s; with ADSR amount above 0 the envelope gate closes as well, and the voice is freed when the release ends (processor.cpp:2098-2103). The code calls the mode last-note-priority (processor_midi.cpp:339, 395), I found no spec or doc that asks for release on any key, and the existing FR-054 test (innexus_processor_tests.cpp:595) never sends the first key's note-off. The reported rms figures are the hunter's own; I did not re-run them or find them in the committed probe results, so this verdict rests on the code trace.

#### INX-007 — Changing Voice Mode while notes are held leaves notes stuck forever

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:436, 524-576`

**Problem.** No code handles a voice-mode change. A mono note lives in voices_[0] but is unknown to voiceAllocator_, so after a switch to 4 or 8 voices its note-off finds no allocator voice and nothing is released. In the other direction render() and handleNoteOff only look at the first maxVoices voices: voices above it stay active and frozen, miss their note-off, and sound again when the mode goes back. setVoiceCount returns NoteOff events for the dropped voices, which handleNoteOn discards while the allocator already marks them Idle. A preset load changes voiceMode_ the same way (Processor::applyState).

**Consequence.** Stuck notes: hold a key, change Voice Mode (or load a preset with another mode), release the key, and the note sounds forever. Switching 8 Voices to Mono and back resurrects a chord that was released long ago.

**Evidence.** `(void)voiceAllocator_.setVoiceCount(static_cast<size_t>(maxVoices));` and `auto events = voiceAllocator_.noteOff(static_cast<uint8_t>(noteNumber));`. Measured: mono note, switch to 8 voices, note-off, 5.8 s later rms 0.355. Chord in 8 voices, switch to Mono, all keys released, 2.9 s of silence (rms 0.000000), switch back to 8 voices: rms 0.353 with no key down.

**Suggested fix.** Add a member `int lastVoiceCount_ = 1` and `void syncVoiceMode()` to Processor (processor.h, processor_midi.cpp), called at the start of handleNoteOn, handleNoteOff, handlePitchBend and Processor::render, and reset in setActive. When the count changed: put every active voice that is not already releasing into release with the same code as a note-off (factor the adsr.gate(false) / inRelease / inAdsrRelease block of handleNoteOff into `releaseVoice(InnexusVoice&)`), then voiceAllocator_.reset() and setVoiceCount(newCount). Make the per-voice loops in render(), broadcastFrameToVoices(), findVoiceByNoteId() and handlePitchBend() run over all voices_ (they already skip inactive ones) so the releasing voices above the new count finish; the voice count then limits allocation only. In the allocator's NoteOn event, start the steal transition when voice.active is still true. Consequence to state in the change: held notes end at a mode change.

**Failing test.** TEST_CASE "Innexus_VoiceModeChangeWithHeldNotesLeavesNoStuckNote" in plugins/innexus/tests/unit/processor/voice_lifecycle_test.cpp (new), for the pairs Mono->4, Mono->8, 8->4, 8->Mono, 8->Mono->8 and 8->4->8: hold notes 60 64 67 71 74, change kVoiceModeId, send all note-offs, go back to the first mode where listed, run 3 s, assert the last 4096 samples are below 1e-5.

**Also reported as.** measured: Measured: a note held while Voice Mode changes from Mono to 4 or 8 Voices sounds forever. handleNoteOff in poly mode only acts on what voiceAllocator_.noteOff(noteNumber) returns. A note started in mono was never given to the allocator, so its note-off finds nothing and voice 0 is never released. The other direction is broken too: after poly to mono only voice 0 is rendered, so voices 1-7 are cut in one sample and stay active but unprocessed. Fix proposed there: processor.cpp: remember the voice mode of the previous block. When it differs, before events are handled, put every active voice into release (the same code path as a note-off), call voiceAllocator_.reset(), and keep rendering all voices that are still active, whatever the mode, until their release ends (loop over kMaxVoices and skip inactive ones instead of stopping at maxVoices). In handleNoteOff's poly branch also release any active, unreleased voice whose midiNote equals noteNumber and that the allocator does not know.

**Verification.** Round 1, confirmed: A mono note-on starts voices_[0] without calling voiceAllocator_ (processor_midi.cpp:393-431), and the poly branch of handleNoteOff only releases what voiceAllocator_.noteOff returns (processor_midi.cpp:552-576), which is empty for that note, so voice 0 keeps sounding; kVoiceModeId only stores an atomic (processor_params.cpp:356-359), and a preset load does the same (processor_state.cpp:555) while consumePendingLoad releases no voice (processor_state.cpp:227-282). The probe agrees: audit_accuracy-C3_clicks.csv, Mono to 4 Voices, reads -10.97 dBFS 9.5 s after the note-off. In the other direction render() loops only over the first callMaxVoices_ voices (processor.cpp:1913) and the mono note-off touches only voices_[0] (processor_midi.cpp:529-548), so voices 1-7 stay active and sound again on the return to a poly mode. Two limits: 'forever' means until the same pitch is played again, the mode is set back to Mono and a note-off arrives, the voice is stolen, or setActive resets it; and 8 to 4 to 8 sticks only if a note-on ran setVoiceCount(4) before the note-offs, otherwise the allocator still releases voices 4-7 and only their tail is heard late. Mono is the default and many factory presets are 4 or 8 voices, so loading a preset with a key held reaches it in normal use.

### High

#### INX-002 — Modulator note-value menu has 30 entries but the processor decodes 21

**Severity:** high (reported as critical) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/processor/processor.cpp:748`

**Problem.** Mod 1/2 Note Value is a StringListParameter filled with all 30 kNoteValueDropdownStrings (stepCount 29), but the processor computes the index as round(norm*20) clamped to 20. Every menu entry except the first decodes to a different note; the controller default 10/20 = 0.5 and the processor/state default 0.5 are the 21-entry values.

**Consequence.** With Rate Sync on (the default), picking 1/8 (norm 10/29) plays 1/16 (index 7), 1/4 (13/29) plays 1/8T (index 9), 4/1D plays 1/1D. A default project shows 1/2T (norm 0.5 of 30 entries) while it plays 1/8.

**Evidence.** processor.cpp:748 'const int noteIdx = std::clamp(static_cast<int>(std::round(noteNorm * 20.0f)), 0, 20);'; note_value.h:124 'kNoteValueDropdownCount = 30'; controller.cpp:473-474 'for (... kNoteValueDropdownStrings) mod1NoteValParam->appendString(noteStr); ...defaultNormalizedValue = 10.0 / 20.0;'

**Suggested fix.** processor.cpp modRateTarget: noteIdx = clamp(round(noteNorm * (kNoteValueDropdownCount-1)), 0, kNoteValueDropdownCount-1). Make the default 10/29 in processor.h (mod1NoteValue_, mod2NoteValue_), component_state.h (mod1NoteValue, mod2NoteValue) and controller.cpp (both note params: set getInfo().defaultNormalizedValue AND call setNormalized). Keep: saved projects that never touched the menu hold exactly 0.5 and have sounded as 1/8, so readComponentState must map a stored 0.5f from version <= current to 10/29 (bump the state version to tell old from new); check factory presets / generator for stored note values. Other stored values now play what the menu showed.

**Failing test.** TEST_CASE "Innexus mod note value decodes the menu's entry" in plugins/innexus/tests/integration/test_modulator_sync.cpp: for entry 13 (1/4) send kMod1NoteValueId = 13.0/29.0 with sync on, mod enabled, 120 BPM, process, and assert the LFO phase advances at 2.0 Hz (today 3 Hz); and assert the controller's default toPlain is 10.

**Verification.** Round 1, confirmed: controller.cpp:469-474 appends all 30 kNoteValueDropdownStrings (note_value_ui.h:22-55), so the host and the knob popup (arc_knob.h:404, getParamStringByValue; modulator_sub_controller.cpp:81 puts the Rate knob on the note-value tag when synced) use norm = index/29, while processor.cpp:748 decodes round(norm*20) clamped to 20; nothing between them converts, and the intended 21 entries (plugin_ids.h:121) went stale when the shared list grew to 30. Traced: 1/8 (10/29) plays 1/16, 1/4 (13/29) plays 1/8T, 4/1D plays 1/1D, no value above 1/1D can be reached, and the default 0.5 shows as 1/2T while it plays 1/8. Two details of the finding are wrong: indices 0 and 1 both decode correctly (not only the first), and 1/8T at 120 BPM is 6 Hz, so the proposed test's 'today 3 Hz' should read 6 Hz (expected 2 Hz is right). High, not critical: the modulators are off by default (component_state.h:97) and there is no crash, stuck note or data loss, but with sync on by default every user of a synced modulator gets a tempo rate that is not the one shown.

#### INX-008 — Below about 130 Hz the short window supplies all partials above 172 Hz but cannot separate harmonics, so most harmonics of a bass or low voice sample are missing

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:247-284`

**Problem.** processDualFrame takes long-window peaks only below a fixed crossover of 4 short bins (172 Hz at 44.1 kHz) and short-window peaks above it. Whether two harmonics separate depends on their spacing, which is F0 at every frequency. The Blackman-Harris main lobe is 8 bins = 345 Hz wide at 1024 points, so for F0 below about 130 Hz the short spectrum above 172 Hz has no peak per harmonic, only beating blobs that the sieve accepts or rejects from frame to frame.

**Consequence.** Samples of bass, low guitar, cello or male voice are resynthesised with the lowest one to four harmonics, and the rest missing or flickering on and off each hop.

**Evidence.** `const float crossoverHz = kCrossoverBins * shortBinSpacing;` then `appendPeaks(shortSpectrum, shortFftSize, sampleRate, amplitudeScale_, crossoverHz, sampleRate * 0.5f, f0Est);`. Measured with SampleAnalyzer on steady tones with 40 harmonics at 0.3/n, harmonics 1-12 over frames 60-179, share that is missing (more than 20 dB low): 41.2 Hz 63 %, 55 Hz 72 %, 82.4 Hz 80 %, 98 Hz 78 %, 110 Hz 55 %, 123.5 Hz 21 %, 146.8 Hz 0 %. With the 4096-point spectrum alone through the same tracker and builder: 0 % missing and 0 % more than 3 dB off from 41.2 to 110 Hz. At a steady 110 Hz, harmonic 4 reads -17.9, +1.2, -100, -3.5, -100 dB in successive frames.

**Suggested fix.** partial_tracker.h, processDualFrame: make the crossover depend on F0. Add `static constexpr float kMinShortSpacingBins = 3.25f;` and compute `const bool shortResolves = f0Est >= kMinShortSpacingBins * shortBinSpacing; const float crossoverHz = shortResolves ? kCrossoverBins * shortBinSpacing : sampleRate * 0.5f;` so that for a voiced F0 below about 140 Hz every peak comes from the long window. The measured crossing point is between 123.5 Hz (short 21 % missing, long 3 %) and 146.8 Hz (short 0 %, long 19 %, the latter mostly the slot-smoothing defect). Apply it together with the long-window timing fix in sample_analyzer.cpp, because all partials then depend on the long frame.

**Failing test.** TEST_CASE("SampleAnalyzer: every low harmonic of a bass tone is present", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: for F0 = 41.2, 55, 82.4 and 110 Hz write a 2.5 s tone with 40 harmonics at 0.3/n (phase n*n*0.7) and assert over frames 60..179 that at least 95 % of harmonics 1-12 have a partial within 0.15*F0 of n*F0 whose amplitude is within 6 dB of 0.3/n. Today 20 to 45 % do.

**Also reported as.** lit-partials: Below about 130 Hz the 1024-point Blackman-Harris window is far shorter than the literature requires to separate harmonics, yet it supplies every partial above 172 Hz. Smith gives the main-lobe width of an L-term Blackman-Harris window as 2L bins: 8 bins, which is 345 Hz at 1024 points and 86 Hz at 4096 points (44.1 kHz). McAulay and Quatieri ask for a window of at least 2.5 pitch periods with a Hamming window (4 bins); scaled to the 8-bin lobe that is about 5 periods, so 1024 points suit F0 above about 215 Hz and 4096 points F0 above about 54 Hz. The spacing of harmonics is F0 at every frequency, but processDualFrame chooses the window by the frequency of the peak: above the fixed 172 Hz crossover it always uses the short window. Fix proposed there: dsp/include/krate/dsp/processors/partial_tracker.h, processDualFrame: choose the window by F0, not by peak frequency. Add `static constexpr float kMinShortSpacingBins = 3.25f;` and compute `const float crossoverHz = (f0Est >= kMinShortSpacingBins * shortBinSpacing) ? kCrossoverBins * shortBinSpacing : sampleRate * 0.5f;`, so a voiced F0 below about 140 Hz takes all peaks from the long window.; measured: Measured: offline analysis loses most low harmonics of bass notes. processDualFrame uses the long spectrum only below 4 short bins (172 Hz). Above it the 1024-point window must separate harmonics that are 1 to 2.5 bins apart, which it cannot. Fix proposed there: partial_tracker.h processDualFrame: make the crossover depend on F0. When the F0 is voiced and below 4 short bins, take peaks from the long spectrum over the whole band (or up to the highest frequency the long window serves); otherwise keep today's crossover.

**Verification.** Round 1, confirmed: partial_tracker.h processDualFrame sets crossoverHz = 4 short bins (172 Hz at 44.1 kHz) regardless of F0 and takes every peak above it from the 1024-point spectrum; sample_analyzer.cpp:385-390 uses this path for every voiced F0 below 172 Hz, and no later stage restores the lost harmonics (pass 2, sample_analyzer.cpp:597, is short-window only too). Harmonics 1 to 2.6 bins apart cannot give separate local maxima under a Blackman-Harris lobe 8 bins wide, so appendPeaks finds blobs that assignHarmonics (tolerance 0.06*sqrt(n)*F0) mostly rejects. It is not a documented decision: the comment at sample_analyzer.cpp:479-495 states that harmonics merge below this limit, but only to gate the noisiness check, and WI-12 raised the crossover only to rescue the fundamental. The independent probe audit_accuracy-A_analysis-detail.csv agrees for the offline path: at 40 Hz harmonics 5-15 are present in 0 % of frames, at 55 Hz harmonics 4-10 in 0 %, at 82.4 Hz harmonics 3-9 in 0-26 %, while at 220 Hz all 16 are present in 100 %. The effect is smaller near the top of the range: at 110 Hz only harmonic 2 falls below 50 % presence, but harmonics 2-8 are present in 49-88 % of frames and read 6 to 10 dB low. I did not re-run the finder's long-window-only comparison, so the proposed 3.25-bin threshold is not verified here.

#### INX-009 — Chords never use the long window: pass 2 of the offline analysis and the live polyphonic path track only the 1024-point spectrum

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:537-600`

**Problem.** When the first pass finds polyphonic material, pass 2 rebuilds only reShortStft and calls tracker.processFrame(reShortSpectrum, ...). LiveAnalysisPipeline::runPolyphonicAnalysis does the same with shortSpectrum_. Notes of a close chord are 30 to 70 Hz apart, and the short window needs about 130 Hz to separate two partials, so the chord notes merge into one peak. Chords are the material that needs the long window most.

**Consequence.** A sampled or sidechained triad loses the fundamentals of its notes and is resynthesised from beating blobs at frequencies that are not in the chord.

**Evidence.** `tracker.processFrame(reShortSpectrum, fixedF0, kShortWindowConfig.fftSize, sampleRate);` and, in live_analysis_pipeline.cpp:565-569, `tracker_.processFrame(shortSpectrum_, neutralF0, kShortWindowConfig.fftSize, sampleRate_);`. Measured with the raw tracker, voiced = false, share of frames in which the fundamental is found within 2 % in frequency and 6 dB in level: C4 E4 G4: 1024 points 3 / 17 / 4 %, 4096 points 100 / 100 / 100 %. A3 C#4 E4: 6 / 19 / 7 % against 100 / 100 / 100 %. C3 E3 G3: 8 / 27 / 3 % against 100 / 92 / 100 %. Full SampleAnalyzer on C3 E3 G3, frame 100: the strong low partials are 163.5 Hz and 369.4 Hz; 130.8 Hz is at 0.017 instead of 0.15 and 196 Hz is absent.

**Suggested fix.** sample_analyzer.cpp, pass 2 in analyzeOnThread: add a long STFT beside reShortStft (4096 points, hop 512, centred on the short frame as in the long-window timing finding) and call a tracker entry that takes long-window peaks below a crossover of about 2 kHz and short-window peaks above it. In partial_tracker.h give processDualFrame an optional last parameter `float crossoverHz = 0.0f` (0 = the automatic crossover), and pass 2000 Hz here with fixedF0 (voiced = false already turns the sieve off). live_analysis_pipeline.cpp, runPolyphonicAnalysis: when longStftActive_ and a long frame is valid, call the same entry; in Low Latency mode keep the short spectrum. Fall back to processFrame while no long frame exists yet.

**Failing test.** TEST_CASE("SampleAnalyzer: a triad keeps the fundamentals of its notes", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: write 2.5 s of 261.6 + 329.6 + 392.0 Hz, six harmonics each at 0.15/n, and assert for each note that at least 90 % of frames 60..179 hold a partial within 2 % of the fundamental and within 6 dB of 0.15. The raw tracker manages 3 to 17 % today.

**Verification.** Round 1, confirmed: Pass 2 builds only reShortStft (1024) and calls tracker.processFrame on it (plugins/innexus/src/dsp/sample_analyzer.cpp, 'PASS 2' block), and runPolyphonicAnalysis tracks only shortSpectrum_ in both latency modes (live_analysis_pipeline.cpp:565-569); nothing else brings in the long window, and no comment or design note rules this intended (hypothesis 3 of docs/polyphonic-f0-design-notes-2026-07.md is about scoring subharmonic candidates, not about separating peaks). My own probe (three notes, six harmonics at 0.15/n, frames after 60, 2 % and 6 dB) reproduces it: the raw tracker finds the C4 E4 G4 fundamentals in 2 / 18 / 3 % of frames at 1024 points and 100 / 100 / 100 % at 4096, A3 C#4 E4 in 5 / 20 / 5 % against 100 %. The full SampleAnalyzer on C4 E4 G4 does take pass 2 and keeps 5 / 6 / 0 %; the live pipeline keeps 0 to 5 % on the close triads from C3 to A3/C4 in both latency modes. Limits: C5 E5 G5 resolves mostly (raw 1024: 100 / 92 / 100 %), and pass 2 ran for only one of my five chords (A3 C#4 E4 and C3 E3 G3 stayed in pass 1), so offline the fix helps only where the separate re-analysis gate fires; in High Precision the live path ran polyphonic in only 22 to 24 % of the A3 and C4 triad frames, so the live fix has the same dependence there. Close chords in the middle register are a common, advertised use (docs/index.html:74), hence high.

#### INX-010 — Live High Precision mode computes the long spectrum but never gives it to the partial tracker, so bass sidechain input has no low partials

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:515-523`

**Problem.** runMonophonicAnalysis always calls tracker_.processFrame with shortSpectrum_. The long spectrum, which High Precision mode pays for in latency and CPU, is read only by the subharmonic validator. The peak scan starts at bin 2 (86 Hz at 1024 points), so a fundamental below that cannot be found at all, and the harmonics above it are not resolved. The offline path calls processDualFrame for the same case.

**Consequence.** A bass or low voice in the sidechain gets a correct F0 but almost none of its harmonics, in the mode meant for it. The same sound analysed from a file differs.

**Evidence.** `tracker_.processFrame(shortSpectrum_, f0, kShortWindowConfig.fftSize, sampleRate_);` with `for (size_t b = 2; b < numBins - 2; ++b)` in appendPeaks. Grep finds processDualFrame in non-test code only in sample_analyzer.cpp:387. Measured in High Precision mode, steady tones with 40 harmonics, harmonics 1-12 missing: 41.2 Hz 98 %, 55 Hz 96 %, 82.4 Hz 91 %, 98 Hz 84 %, 110 Hz 54 %. Detected F0 was right in each case (41.2, 55.0, 82.4, 98.0, 110.0).

**Suggested fix.** live_analysis_pipeline.{h,cpp}: add `bool longSpectrumValid_` (set when longStft_ has produced a frame; cleared in prepare(), reset(), on a switch into High Precision and when the noise gate closes). In prepare() compute longAmpScale_ = 2 / (4096 * Window::coherentGain(kLongWindowConfig.windowType)). In runMonophonicAnalysis, when longStftActive_ && longSpectrumValid_ && f0.voiced && f0.frequency < PartialTracker::kCrossoverBins * sampleRate_ / 1024, call tracker_.processDualFrame(shortSpectrum_, longSpectrum_, 1024, 4096, longAmpScale_, f0, sampleRate_), otherwise processFrame as today. Run the long STFT with hop 512 so the long frame is at most one hop old. This needs the F0-dependent crossover in processDualFrame to restore the harmonics above 172 Hz. Low Latency mode stays as it is.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: High Precision tracks the harmonics of a bass tone", "[innexus][live]") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: prepare at 44.1 kHz in HighPrecision, mode Mono, push 2.5 s of a 55 Hz tone with 40 harmonics at 0.3/n in blocks of 512, and assert over frames 60..179 that at least 95 % of harmonics 1-12 have a partial within 0.15*F0 and 6 dB of 0.3/n. Today 4 % do.

**Also reported as.** analysis-pitch: High Precision live analysis never uses its long spectrum for the partials: bass notes lose their first two harmonics. runMonophonicAnalysis always calls tracker_.processFrame with the 1024-point spectrum. SampleAnalyzer takes the low peaks from the 4096-point spectrum (processDualFrame) when F0 is below 4 short bins (172 Hz). The live pipeline computes the same long spectrum in High Precision mode, but uses it only for the octave check. Fix proposed there: LiveAnalysisPipeline: add a member longSpectrumValid_, false in prepare(), reset(), setLatencyMode() and on a gated hop, true when longStft_.analyze(longSpectrum_) ran. In runMonophonicAnalysis, when longStftActive_ && longSpectrumValid_ && f0.voiced && f0.frequency < PartialTracker::kCrossoverBins * sampleRate_ / 1024, call tracker_.processDualFrame(shortSpectrum_, longSpectrum_, kShortWindowConfig.fftSize, kLongWindowConfig.fftSize, longAmpScale_, f0, sampleRate_) exactly as sample_analyzer.cpp does; compute longAmpScale_ = 2 / (4096 * coherentGain) in prepare(). The long spectrum is renewed every 4th hop and reused between, as offline. Check that processDualFrame allocates nothing, because it now runs on the audio thread.; july-regressions: WI-12 fixed offline only: the live sidechain never uses the long window for tracking, so low fundamentals are lost or mistuned. The July fix added PartialTracker::processDualFrame and calls it from SampleAnalyzer for voiced F0 below 4 short bins (about 172 Hz). LiveAnalysisPipeline::runMonophonicAnalysis still calls processFrame on the 1024-point spectrum only, even in High Precision mode, which computes longSpectrum_ and uses it for octave validation alone. Fix proposed there: LiveAnalysisPipeline (live_analysis_pipeline.h/.cpp): add a longSpectrumValid_ flag (set after longStft_.analyze outside the gated drain, cleared on reset, noise gate and latency-mode change; longSpectrumReady_ is only true on the 1-in-4 hop and must not be used). In runMonophonicAnalysis, if longStftActive_ && longSpectrumValid_ && f0.voiced && f0.frequency < PartialTracker::kCrossoverBins * sampleRate_ / 1024, call tracker_.processDualFrame(shortSpectrum_, longSpectrum_, 1024, 4096, 2/(4096*coherentGain), f0, sampleRate_), as sample_analyzer.cpp:383-394 does; otherwise processFrame. No allocation.; measured: Measured: live High Precision mode tracks bass with the short window only and loses 7 of the first 8 harmonics. runMonophonicAnalysis always calls tracker_.processFrame(shortSpectrum_, ...). The long spectrum that High Precision mode computes feeds only the SubharmonicValidator. Fix proposed there: live_analysis_pipeline.cpp: keep a longSpectrumValid_ flag (set when the long STFT has produced a frame, cleared in reset and on a mode change). In runMonophonicAnalysis call tracker_.processDualFrame with both spectra when High Precision is on and the flag is set, otherwise processFrame. Combine with the F0-dependent crossover of processDualFrame.

**Verification.** Round 1, confirmed: runMonophonicAnalysis always passes shortSpectrum_ to tracker_.processFrame (plugins/innexus/src/dsp/live_analysis_pipeline.cpp:515-523); longSpectrum_ is otherwise read only by subharmonicValidator_ in runAnalysis, and the sole non-test caller of processDualFrame is plugins/innexus/src/dsp/sample_analyzer.cpp:387. appendPeaks scans from bin 2 (dsp/include/krate/dsp/processors/partial_tracker.h:413), so at 1024 points there is nothing that recovers a 41-82 Hz fundamental, and no guard elsewhere. It is not a documented decision: specs/_archive_/117-live-sidechain-mode/spec.md:46-47 promises accurate low partials down to 40 Hz with the long window serving F0 and low partials. The separate audit_accuracy probe agrees: in live High Precision partials 1-8 are all missing in most frames at 55 and 82.41 Hz with a correct F0 (0.02-0.04 cents), while offline finds partials 1-3 at 55 Hz and 1-2 at 82.41 Hz in every frame. Two limits: the offline path itself still misses 5-6 of partials 1-8 there, so wiring in processDualFrame alone restores only content below about 172 Hz, and the mode is not the default; the finding's own 98/96/91 % table is not in the probes folder, but the probe gives the same picture.

#### INX-011 — The long window in the offline analysis is two hops late, held for four hops and not centred on the short window, so low partials lag the others by 60 to 90 ms

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:337-341`

**Problem.** The long STFT is read only when shortHopCounter % 4 == 0. Its first frame is ready at sample 4096 (counter 6) but is read at counter 8, sample 5120, so each long frame is already 1024 samples old, and it is then reused for three more hops. Both windows end at the newest sample instead of sharing a centre, which adds 1536 samples. The centre of the long data is therefore 2560 to 4096 samples (58 to 93 ms) behind the centre of the short data it is merged with.

**Consequence.** In voiced material below 172 Hz, attacks and decays of the low partials trail those of the upper partials by 60 to 90 ms and move in steps of 46 ms: a plucked bass loses its punch and its fundamental hangs on after the note ends.

**Evidence.** `if (longStft.canAnalyze() && (shortHopCounter % longHopRatio == 0))` with hops 2048 and 512. Measured on a 150 Hz tone that falls by 60 dB linearly in dB from 1.000 s to 1.100 s: in the frame that ends at 1.103 s, harmonic 1 (long window) still reads -0.7 dB, its steady value, while harmonic 3 (short window) reads -26.1 dB. Harmonic 1 then goes down in steps: -6.4, -7.9, -8.9, -9.5, then -19.1 dB.

**Suggested fix.** sample_analyzer.cpp, analyzeOnThread: the whole file is available, so make one long frame per short frame with the same centre. Pre-process the complete file into one buffer first (same 512-sample blocks, so the gate decisions do not change). Prepare longStft with hop 512 instead of 2048 and feed it 1536 samples ahead of the short STFT: push 1536 zeros before the first sample so that it starts aligned, push buffer samples up to currentPos + 1536 each hop (zeros past the end of the file), and analyse one long frame for every short frame, so each long frame covers currentPos - 2560 to currentPos + 1536 and is centred at currentPos - 512, the centre of the short frame. Remove shortHopCounter and longHopRatio. Use the same alignment for a long STFT in pass 2.

**Failing test.** TEST_CASE("SampleAnalyzer: low partials end with the upper ones", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: write 2 s of a 150 Hz tone with 20 harmonics at 0.3/n, multiplied from 1.0 s on by a 60 dB fall over 0.1 s, find for harmonics 1 and 3 the first frame after 1.0 s whose amplitude is 20 dB below its value at 0.9 s, and assert that the two frames differ by at most 3. Today they are at 1.173 s and 1.103 s, 6 frames apart.

**Verification.** Round 1, confirmed: Traced: stft.h:210-247 reads the oldest unread 4096 samples, so the first long frame (ready at sample 4096, short counter 6) is only read at counter 8 (sample 5120) because of the modulo gate at plugins/innexus/src/dsp/sample_analyzer.cpp:337-341. The 1024-sample backlog never drains, and the frame is reused for three more hops, so its centre is 2560 to 4096 samples behind the short one. partial_tracker.h:248-280 takes every peak below 4 short bins (172 Hz) from that stale spectrum for voiced F0 below 172 Hz, with no compensation; dual_stft_config.h documents only the slower update rate, not the lag. Own probe on the real SampleAnalyzer: for a 150 Hz tone falling 60 dB from 1.000 s, harmonic 1 stays at -0.7 dB until the frame ending at 1.103 s, then reads -6.4, -7.9, -8.9, -9.5, -19.4 dB, while harmonic 3 is already at -34 dB at 1.068 s, which reproduces the finding. At file start it is worse: an 80 Hz pluck has no usable fundamental until the frame ending at 0.139 s, and 60 Hz none until 0.151 s (part of that delay is the 3-frame age gate and the short-window fallback). Playback normalises each frame (harmonic_oscillator_bank.h:327-349), so the level envelope differs from the raw amplitudes, but the spectral skew between low and upper partials remains and affects ordinary bass samples.

#### INX-012 — The live noise gate leaves the tracker and the model builder holding the last note, so the next note starts with a burst at the old level

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:314-336`

**Problem.** A gated hop clears only the output frames and skips runAnalysis. tracker_ keeps the partials of the last sounding hop and modelBuilder_ keeps its median buffers and smoothers, however long the silence lasts. At the next ungated hop the old tracks count as the previous frame: the unmatched ones are held for 4 grace frames with age > 3, which passes the builder's minimum-age gate, and the smoothers start from the old levels.

**Consequence.** After a loud note that stops and a pause of any length, a quieter next note opens with about 50 ms of the old note's spectrum, up to 20 dB too loud. Gated speech, drum loops and staccato playing in the sidechain trigger it.

**Evidence.** The gated branch sets `latestFrame_ = {}; latestPolyFrame_ = {}; latestResidualFrame_ = {};` and then `continue;`, with no reset of tracker_ or modelBuilder_. Measured live in High Precision, mono: 440 Hz at 0.3 for 0.5 s, 1 s of silence, then 220 Hz at 0.03. RSS of the partial amplitudes in the first frames of the second note: 0.3549, 0.1463, 0.0548, 0.0718, against a steady level of 0.0355. The same second note after silence only: 0.0000, 0.0000, 0.0000, 0.0262.

**Suggested fix.** live_analysis_pipeline.cpp, pushSamples, in the `if (gated)` branch: call tracker_.reset() and modelBuilder_.reset() on the first gated hop after an ungated one (keep a bool gatedState_ that is cleared in the ungated path, in prepare() and in reset()), and set modeSwitchFadeNew_ = 1.0f and previousModeFrame_ = {} so the mode crossfade cannot bring the old frame back either. Both resets only write fixed arrays and are real-time safe.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: a note after silence does not start with the previous note", "[innexus][live]") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: HighPrecision, mode Mono, push 0.5 s of 440 Hz (20 harmonics at 0.3/n), 1 s of zeros, 1 s of 220 Hz (20 harmonics at 0.03/n); assert that in every frame after the silence the root of the summed squared partial amplitudes is at most 0.045. Today the first such frame gives 0.355.

**Verification.** Round 1, confirmed: live_analysis_pipeline.cpp:314-336 clears only the three output frames and continues, so partial_tracker.h:872-898 holds the last note's tracks for 4 frames at the next ungated hop (age already above kMinPartialAge, harmonic_model_builder.h:177) and the builder's smoothers start from the old levels; nothing else resets them. My own probe of the pipeline (mono, 440 Hz at 0.3, 1 s of silence, 220 Hz at 0.03) gives a partial RSS of 0.266, 0.096, 0.030, 0.022 against a steady 0.035, and 0, 0, 0, 0.014 after silence only; the processor always runs Auto (setAnalysisMode has no caller), where the mode crossfade (live_analysis_pipeline.cpp:455-480) stretches it to 0.31, 0.21, 0.21, 0.21, 0.17, 0.12, 0.08. The processor does not stop it: f0Confidence is 0.72 or more from the first frame, and the amplitude condition at processor.cpp:1378 passes in Auto because globalAmplitude is crossfaded from the old frame as well. The claimed 'up to 20 dB too loud' holds for the frames but not for the output, because harmonic_oscillator_bank.h:327-346 normalises every frame to one RMS. Rendered through Processor with default settings apart from Residual Level 0, and compared with a build where the gated branch resets tracker, builder and crossfade: 10 to 40 ms after the new note starts the old spectrum sounds at about -12 to -30 dBFS where the reset build is at -56 dBFS or lower, and from 40 to 110 ms the level is up to 9 dB above the reset build (peak -4 to -8 dBFS against a steady -11) for equal-level notes in High Precision and for sources that decay with 20 or 100 ms. It happens in both latency modes, after gaps of 1 s and 7 s, and the old partials sound at the played MIDI pitch, so the artifact is a wrong timbre and an accent at the onset, not a wrong pitch.

#### INX-013 — Transient suppressor works on the waveform, not on an envelope: it clips steady harmonic tones and removes up to 11 dB of their partials

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/pre_processing_pipeline.h:203-225`

**Problem.** The detector divides the instantaneous |sample| by a 50 ms average of |x|. Every waveform with a peak-to-average ratio above 2 (saw, pulse, voice, brass, bowed or plucked string) crosses the threshold in each period, so the 10:1 ratio is a static waveshaper on steady tones. The amount is fixed at 1.0 (setTransientSuppression has no caller in plugins/innexus/src), and the result is what both STFTs analyse, offline and live, so the partial amplitudes are wrong, not only the pitch input.

**Consequence.** Bright, peaky sources are resynthesised dull with the wrong harmonic balance, dependent on the phase relation of their partials. The first 10 ms of an attack also loses 4.3 dB.

**Evidence.** Code: `float instantLevel = std::abs(sample); float slowLevel = slowEnvelope_.processSample(sample); ... if (ratio > kTransientDetectionThreshold && ...)`; `float transientSuppression_ = 1.0f;`. Measured change caused by the suppressor alone (amount 1 against 0, 110 Hz, second 1 to 1.7 of a steady tone): equal-amplitude 20-harmonic cosine pulse h1 -3.6, h2 -7.5, h4 -9.5, h8 -10.5 dB; cosine-phase 1/h saw h1 -0.9, h4 -5.3, h8 -10.5, h12 -11.7 dB; the same saw with scattered phases -2.8 to +0.8 dB. Steady sines are unchanged, which is all the existing steady-state test uses.

**Suggested fix.** plugins/innexus/src/dsp/pre_processing_pipeline.h: make the default `transientSuppression_ = 0.0f`, so the signal the STFTs analyse keeps its waveform (offline YIN already reads the raw audio and never used the suppressor). Keep the setter, and have the existing test `PreProcessingPipeline: Transient suppression attenuates impulse` call setTransientSuppression(1.0f) after prepare(). If suppression must stay on, compare two envelopes with a hold longer than the longest period (25 ms) instead of |sample| with an average.

**Failing test.** TEST_CASE("PreProcessingPipeline: a steady peaky tone keeps its harmonic amplitudes") in plugins/innexus/tests/unit/processor/pre_processing_pipeline_tests.cpp: 2 s at 44.1 kHz of sum(cos(2 pi 110 h t), h = 1..20) scaled to peak 0.5, through processBlock in 512-sample blocks; a Hann-windowed single-bin DFT over samples 44100..76867 of input and output; asserts that h = 2..12 each change by less than 1 dB (today -7.5 to -10.6 dB).

**Also reported as.** measured: Measured: transient suppression distorts steady tones by up to 10 dB per harmonic. applyTransientSuppression compares the instantaneous |x| of each sample with a 50 ms envelope and attenuates samples above 2x. Every crest of a harmonic-rich tone exceeds that, so the block is a waveshaper on steady sound, not a transient suppressor. It runs offline and live. Fix proposed there: pre_processing_pipeline.h applyTransientSuppression: detect with a fast envelope (rectified mean, about 10 ms, longer than one period of a bass note's crest pattern) against the slow envelope instead of instantaneous |x|, scaled so both read the same on a steady signal, and apply the resulting gain through a smoother of about 2 to 5 ms.

**Verification.** Round 1, confirmed: pre_processing_pipeline.h:203-225 divides each sample's |x| by a 50 ms / 50 ms rectified average and scales every sample above ratio 2 with no gain smoothing, so it is a per-sample waveshaper on any tone with a peak-to-average ratio above 2; the amount is 1.0 and no code in plugins/innexus/src calls setTransientSuppression. Its output is what the STFTs analyse offline (sample_analyzer.cpp:326-330, pass 2 at :578-580) and live (live_analysis_pipeline.cpp:276-303, which also feeds the live YIN). An independent probe with the real header (amount 1 against 0, 110 Hz) reproduced the numbers: cosine pulse h1 -3.6, h4 -9.5, h8 -10.5 dB; cosine 1/h saw h4 -5.2, h8 -10.4, h12 -11.7 dB. An ordinary sine-phase saw still loses 3.0 dB at h4 and 5.3 dB at h8, while one random-phase saw changes by only -1.6 to +1.3 dB, so the size depends on phase; audit_accuracy-D_attribution.csv agrees (vowel -10.4 dB, 110 Hz saw -5.6 dB, under 0.6 dB with the suppressor off). It is not a documented decision: FR-008 (specs/_archive_/115-innexus-m1-core-instrument/spec.md:114) asks for gain reduction on fast transient onsets, not on steady tones, but it does make suppression a MUST, so the envelope-against-envelope fix fits it better than a default of 0.

#### INX-014 — YIN difference function is not normalised for the shrinking overlap: noise is 'voiced' in Low Latency mode, low E reads as 86.5 Hz, noisy tones drop to a deep subharmonic

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/yin_pitch_detector.h:218-249, 420`

**Problem.** d(tau) is summed over N - tau terms, so it falls with the lag for any signal, and the CMNDF of white noise reaches about 0.67 at tau = N/2. When no lag is below the threshold the code takes the global minimum of the CMNDF, which is therefore biased to the longest lag, and it also accepts the last lag of the range although that is no local minimum. Voicing then only needs confidence 1 - CMNDF >= 0.3, a level that pure noise passes in the 1024-sample window.

**Consequence.** In Low Latency mode (the default, latencyMode_ 0) breath, noise and every note below 86 Hz are a confident, wrong pitch near 86.5 Hz, so the harmonic sieve and the resynthesis use a wrong F0 and the confidence freeze does not engage. In both modes a tone with moderate noise jumps to a fifth of its pitch.

**Evidence.** Code: `diffBuf_[tau] = eFull0 + eFullT - 2.0f * crossCorr;` (N - tau terms) and `for (tau = minTau; tau < maxTau; ++tau) if (cmndfBuf_[tau] < bestCmndf) {...}`. Measured: white noise, N = 1024: 1721 of 1721 frames voiced, mean confidence 0.38, F0 86.5 to 88.5 Hz. Live, Low Latency, Mono: saw at 82.4 Hz (guitar low E) gives 86.5 Hz in 171 of 171 frames with confidence 0.83 (84 cents sharp); 73.4 Hz gives 86.5 Hz with 0.49. Offline, N = 4096: saw at 220 Hz with noise at 0.75 of its RMS gives 44 Hz in 163 of 171 frames at confidence 0.70.

**Suggested fix.** YinPitchDetector: (1) in computeDifferenceFunction scale by the overlap, `diffBuf_[tau] = max(..., 0) * N / (N - tau)`; (2) in detect() consider only true local minima (cmndf[tau] <= cmndf[tau-1] and <= cmndf[tau+1], tau + 1 < maxTau) and take the first one below max(0.15, globalLocalMinimum + 0.1) instead of first-below-0.3 or the global minimum; no local minimum = makeUnvoicedEstimate(). Tried in a patched copy of the header: white noise 0 of 1721 frames voiced (mean confidence 0.04), 82.4 and 73.4 Hz in Low Latency unvoiced instead of 86.5 Hz, saw 220 + noise x0.75 correct in 100 % of raw YIN frames (0 % today), and 110 / 220 / 440 Hz clean tones unchanged. In Auto mode this needs the multi-pitch confidence finding too, because unvoiced frames go to the poly path.

**Failing test.** TEST_CASE("YIN does not prefer the longest lag") in dsp/tests/unit/processors/yin_pitch_detector_tests.cpp: window 1024 at 44.1 kHz: 200 windows of seeded white noise are all unvoiced (today all are voiced); a 20-harmonic 1/h saw at 82.4 Hz is not reported as voiced at a frequency more than 3 % off (today 86.5 Hz, 0.83); window 4096: a 220 Hz saw plus white noise at 0.75 of its RMS gives F0 within 3 % of 220 in at least 90 % of 100 windows (today 0 %).

**Verification.** Round 1, confirmed: yin_pitch_detector.h:382-394 sums d(tau) over N - tau terms without an overlap scale, the fallback at :233-241 takes the CMNDF minimum over the whole range including its last lag, and the voicing bar is only 0.3 (:478); live_analysis_pipeline.cpp:49 gives this detector 1024 samples in Low Latency, the default (processor.h:628). Own raw-YIN run at 44.1 kHz, N = 1024: white noise 401/401 frames voiced (mean confidence 0.38, median 88 Hz), 1 kHz low-passed noise 396/401, saw 82.4 Hz always 86.3 Hz at 0.84, saw 73.4 Hz always 86.3 Hz at 0.53; the audit probe agrees on the full live path (audit_accuracy-A_analysis.csv:180, +79.9 cents at 82.41 Hz, 0 unvoiced). The 80-100 Hz floor is documented, but specs/_archive_/117-live-sidechain-mode/spec.md:107 requires low confidence and a model freeze below it, and the gate at processor.cpp:1371-1383 (bar 0.3) passes these frames, so this is not intended. Two limits: the overlap scale alone cures the noise case (0/401 voiced) but not the low E (still 86.3 Hz at 0.77), whose cause is the accepted range-end lag, so both parts of the fix are needed; in Auto mode noise at 0.38 is below the 0.6 bar (live_analysis_pipeline.h:67) and goes to the poly path, so the wrong noise F0 from YIN itself matters in Mono mode. The 'moderate noise' claim is overstated: at N = 4096 a 220 Hz saw is right in 401/401 frames up to noise at 0.60 of its RMS and fails (44 Hz) only at 0.75, about 2.5 dB SNR, and white noise is never voiced there.

#### INX-015 — YIN takes the first dip below 0.3, so a tone with a strong second harmonic and weak odd harmonics is read one octave up

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/yin_pitch_detector.h:223-236`

**Problem.** confidenceThreshold_ (0.3) serves two purposes: the voicing gate and the CMNDF absolute threshold. The lag T/2 of a tone whose second harmonic dominates has a CMNDF of 0.04 to 0.28, below 0.3, so the search stops there although the true period T has a CMNDF of 0. The subharmonic validator does not repair it, because f0/2 scores less than 1.4 times f0 when the fundamental is weak.

**Consequence.** Steady notes with a weak fundamental are analysed an octave too high: the harmonic sieve then drops the fundamental and all odd harmonics, so the resynthesis keeps only the even ones, and a note whose balance changes while it sounds jumps by an octave.

**Evidence.** Code: `if (cmndfBuf_[tau] < confidenceThreshold_) {` with default `confidenceThreshold = 0.3f`. Measured with noiseless steady tones at 220 Hz (a1 = fundamental, a2 = 1): a1 0.1 / a3 0.3 gives 442.2 Hz at confidence 0.81; a1 0.2 / a3 0.3 gives 442.7 at 0.77; a1 0.3 / a3 0.1 gives 441.9 at 0.82; a1 0.4 / a3 0.1 gives 442.8 at 0.72. SampleAnalyzer returns 440 to 443 Hz for all of them, in every frame; the same at 110 and 440 Hz and in the live pipeline.

**Suggested fix.** YinPitchDetector::detect: use a separate absolute threshold constant (kCmndfAbsoluteThreshold = 0.15f) for the lag search, and keep confidenceThreshold_ only for the voicing gate in applyStabilityFeatures. With the fallback of the overlap finding (first local minimum below max(0.15, minimum + 0.1)) a patched copy returns 220.0 Hz at confidence 1.00 for a1 0.2 / a3 0.3, a1 0.3 / a3 0.1 and a1 0.4 / a3 0.1. Do both changes in one task, they are the same lines.

**Failing test.** TEST_CASE("YIN keeps the octave when the second harmonic dominates") in dsp/tests/unit/processors/yin_pitch_detector_tests.cpp: window 4096 at 44.1 kHz; tones at 110, 220 and 440 Hz with harmonic amplitudes {0.2, 1, 0.3, 0.2, 0.1}, {0.3, 1, 0.1, 0.1} and {0.4, 1, 0.1, 0.1}; asserts F0 within 1 % of the true fundamental (today one octave up; all three spectra measured at 220 Hz, the first also at 110 and 440 Hz).

**Also reported as.** lit-pitch: YIN's dip threshold is 0.3 instead of 0.1, so notes with a strong second harmonic are detected an octave too high. The first lag whose d' is below confidenceThreshold_ wins, and that constant (0.3) is also the voicing bar. In YIN the threshold is the share of aperiodic power tolerated in a period. At half the true period d' is about twice the power share of the odd harmonics, so with 0.3 half the period is accepted as soon as the odd harmonics hold less than about 15 % of the power (5 % at the published 0.1). The subharmonic validator does not repair it. Both analysers use the default. The paper finds its error rate not critical to this value on its speech database; the numbers below show that it is for the sounds listed. Fix proposed there: yin_pitch_detector.h, detect() step 4: first find the minimum of cmndfBuf_ over [minTau, maxTau), then use dipThreshold = max(kDipThreshold, minimum + kDipMargin) with new constants kDipThreshold = 0.15f and kDipMargin = 0.1f in the absolute-threshold loop. Keep confidenceThreshold_ (0.3) only for the voicing decision in applyStabilityFeatures. Keep the global-minimum fallback. Only Innexus uses this class.; measured: Measured: a tone with a strong second harmonic is analysed an octave too high, offline and live. The search takes the first lag whose normalised difference is below 0.3. With a strong second harmonic the dip at half the period is already below 0.3, so the true period, which has a deeper dip, is never compared. The subharmonic validator moves only if the octave below scores better and does not repair it. Fix proposed there: yin_pitch_detector.h: separate the two uses of 0.3. Search with a dip threshold of 0.1 first; if no dip is below it, take the global minimum (the existing fallback). Keep 0.3 for the voiced decision only.

**Verification.** Round 1, confirmed: yin_pitch_detector.h:223-237 stops at the first CMNDF valley below confidenceThreshold_ (0.3, also the voicing gate at :479); SampleAnalyzer (sample_analyzer.cpp:214, 373) and both live detectors (live_analysis_pipeline.h:225-226) use that default, and SubharmonicValidator needs f0/2 to score 1.4x f0 (subharmonic_validator.h:54, 108), which it does not for a weak fundamental. I rebuilt it with a scratch probe: amplitudes {0.2,1,0.3,0.2,0.1}, {0.3,1,0.1,0.1} and {0.4,1,0.1,0.1} at 110, 220 and 440 Hz all read one octave up (confidence 0.71 to 0.85) offline and in both live modes, while the same detector at 0.15 or 0.10 returns the true F0 at confidence 1.00; the audit's S7_h2+12dB row also shows 1205 cents in 100 % of voiced frames offline. The reach is limited: a1/a2 0.5 with a3 0.17, a1/a2 0.6 with a3 0.2, a1 = a2 and a plain saw are read correctly by YIN, so it needs a second harmonic at least about 8 dB above the fundamental and weak odd harmonics (formant-boosted vowels, overblown or low-register notes). The stated consequence is only partly right: the sieve does reject the odd harmonics (partial_tracker.h:584, 910), but tracks already born survive unindexed (:845-863), so in many of my frames h1, h3 and h5 stay at their correct level with relativeFrequency 0.5, 1.5, 2.5; harmonic_oscillator_bank.h:1322 then plays the whole sound an octave low, and only in the other frames are the odd harmonics lost. Either way the played pitch or timbre is grossly wrong, and no comment or spec documents 0.3 as a deliberate lag-search threshold.

#### INX-016 — The 2 % F0 hysteresis pins the pitch of a drifting note, then jumps 34 cents, and the jump is resynthesised

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/yin_pitch_detector.h:487-494`

**Problem.** While the raw F0 stays within 2 % (34 cents) of the held value and is not more confident by 0.001, the held value is returned. A slow drift or a vibrato is therefore a staircase of 34-cent steps. The partials are stored as relativeFrequency = frequency / f0, so the error of the held F0 goes straight into the pitch the oscillator bank plays.

**Consequence.** A sample with natural drift or vibrato is resynthesised with the pitch gliding up to 25 cents off and then snapping back by 34 cents within one 11.6 ms frame, a clearly audible pitch click that is not in the source.

**Evidence.** Code: `if (ratio < kHysteresisBand && confidence <= previousConfidence_ + kHysteresisConfidenceMargin) { finalFreq = previousGoodF0_;`, kHysteresisBand = 0.02f. Measured through SampleAnalyzer, 220 Hz, 12-harmonic saw, relativeFrequency of partial 1: a 50-cent drift in 3 s runs from -9.5 to +24.8 cents with a 34.3-cent step between two frames; a 50-cent 5 Hz vibrato runs -78.6 to +67.4 cents with a 44.4-cent step. With kHysteresisBand = 0 the drift stays within -10.3 to -5.9 cents with a largest step of 0.1, and the vibrato step falls to 14.8.

**Suggested fix.** YinPitchDetector: set kHysteresisBand to 0.0f, or to at most 0.001f (1.7 cents) if a jitter guard is wanted; the parabolic interpolation already gives a steady F0 (0.0-cent steps on a steady tone). Adapt the test `YIN frequency hysteresis prevents jitter on stable pitch (FR-016)` to assert jitter below 2 cents on a steady tone. Octave jumps are not touched by this band, so nothing else depends on it.

**Failing test.** TEST_CASE("SampleAnalyzer: a slow pitch drift has no pitch steps in the frames") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 3 s WAV, 12-harmonic 1/h tone gliding linearly 50 cents up from 220 Hz; for the partial with harmonicIndex 1 the change of 1200 log2(relativeFrequency) between consecutive frames (frame 20 to last - 5) stays below 3 cents (today 34.3).

**Also reported as.** lit-pitch: The 2 % F0 hold turns vibrato into pitch steps of up to 45 cents. A voiced frame within 2 % (35 cents) of the held F0 reports the held value unless it is more periodic than the frame that set it. Then the held value jumps to the new pitch. Partials are not held, and playback uses partial frequency / f0, so the difference is heard. YIN has no such stage: its step 6 picks the estimate with the lowest d' in the vicinity and the paper sets that against choosing on mere continuity. Fix proposed there: yin_pitch_detector.h, applyStabilityFeatures(): remove the hold for voiced frames (finalFreq = rawFrequency; drop kHysteresisBand, kHysteresisConfidenceMargin and previousConfidence_), keep the hold of the last F0 in unvoiced frames. If jitter on steady tones must be suppressed, use a median of 3 estimates. Update the two FR-016 cases in yin_pitch_detector_tests.cpp, which pin the hold; the parabolic estimate of a steady 1/h tone is already within 1 cent at 440 Hz.

**Verification.** Round 1, confirmed: applyStabilityFeatures returns the held F0 for any voiced frame within 2 % whose confidence is not 0.001 higher (dsp/include/krate/dsp/processors/yin_pitch_detector.h:487-496); the tracker then divides the unheld partial frequency by it (partial_tracker.h:851-856, 922), and the oscillator bank plays (n + deviation * inharmonicityAmount) * targetPitch (harmonic_oscillator_bank.h:1321-1322) with the amount defaulting to 1 (processor.h:617), so nothing downstream removes the error; pass 2 only replaces it for unstable (IQR over 10 %) or noisy material (sample_analyzer.cpp:446-499). I rebuilt the measurement with my own probe through SampleAnalyzer (220 Hz, 12-harmonic saw): a 50-cent drift in 3 s gives -9.5..+24.8 cents with one 34.3-cent frame step, a +-25-cent 5 Hz vibrato gives steps to 42.1 cents (23 of 232 frames over 10 cents); with the band at 0 these become 0.1 and 8.0 cents, and steady tones with noise keep a jitter of at most 0.8 cents in both builds. FR-016 of specs/_archive_/115-innexus-m1-core-instrument/spec.md:125 does ask for the 2 % band, but only to prevent jitter on stable pitches, so the pinning of moving pitches is not an accepted trade-off. Limits: a drift that stays under 34 cents from the held value gives no step, only an offset (20-cent drift: up to +10.8 cents, step 0.1), a +-10-cent vibrato has no steps, and with the band at 0 a wide vibrato still leaves steps of about 15 cents from the window mismatch between YIN and the STFT.

#### INX-017 — Auto mode plays a clean single note between about 108 and 140 Hz as polyphonic, with an F0 that jumps from frame to frame

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:446-466`

**Problem.** The multi-pitch check is skipped only below 2.5 bins (107.7 Hz). The 1024-point Blackman-Harris window has a main lobe of 8 bins, so harmonics less than about 4 bins (172 Hz) apart are not resolved, the tracked peaks lie between harmonics and the detector reports more than one F0 for a single tone. The pipeline then overrides a correct YIN value of confidence 1.00. The offline analyser uses 4 bins (kCrossoverBins) for the same limit.

**Consequence.** In the default analysis mode (Auto) a monophonic bass, guitar or male voice between A2 and C#3 on the sidechain warbles by more than a semitone at the frame rate, in both latency modes.

**Evidence.** Code: `!f0.voiced || f0.frequency > shortBinSpacing * 2.5f`. Measured, clean 20-harmonic saw, Auto: 110.0 Hz: 145 of 171 frames poly in High Precision (156 in Low Latency), 119 frames more than 20 cents off, F0 51.1 to 121.6 Hz; 123.5 Hz: 151 of 171 poly, 121.6 to 132.6 Hz; 138.6 Hz: 29 poly. With a mellow 1/h^2 spectrum at 110 Hz still 121 of 171. At 155.6 Hz and above and in Mono mode: no false frames.

**Suggested fix.** LiveAnalysisPipeline::runAnalysis: replace the 2.5f by Krate::DSP::PartialTracker::kCrossoverBins (4.0, 172 Hz at 44.1 kHz), the same limit sample_analyzer.cpp uses in dualWindowMaxF0, and keep the comment in step. Also require two consecutive frames with numDetected > 1 before the mode changes, so one frame cannot flip the path.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: Auto keeps a clean single low note monophonic") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: 2 s, 20-harmonic 1/h tone with phases 1.3 h^2 at 98, 110, 123.5, 138.6, 155.6 and 220 Hz, AnalysisMode::Auto, both latency modes; after the first 12 frames isPolyphonicActive() is false in every frame and f0 is within 20 cents of the tone (today 119 frames off at 110 Hz).

**Also reported as.** lit-pitch: Live input treats single notes between about 108 and 150 Hz as chords, and their pitch jumps. In Auto mode, which the processor never changes, more than one F0 from MultiPitchDetector on the previous frame's partials switches to the polyphonic path. The check is allowed from 2.5 bins (107.7 Hz), but the 1024-point Blackman-Harris spectrum needs 4 bins (172 Hz) to separate harmonics, which is what PartialTracker::kCrossoverBins and the offline analysis use. Below that the tracked peaks are merged blobs. Klapuri 2006 works from 46 to 93 ms frames; this spectrum is 23 ms. Fix proposed there: live_analysis_pipeline.cpp, runAnalysis(), Auto case: replace shortBinSpacing * 2.5f with shortBinSpacing * Krate::DSP::PartialTracker::kCrossoverBins, and correct the comment above it ('~2 bins').; measured: Measured: live Auto mode treats a single 110 Hz note as a chord and plays it 41 to 53 cents flat. Auto mode goes polyphonic as soon as the multi-pitch detector reports more than one F0. The guard only asks for an F0 of 2.5 short bins (107.7 Hz). Just above that, neighbouring harmonics merge in the 1024-point spectrum, the detector sees false second notes, and the accurate YIN pitch is replaced by a value from a 25-cent grid. Fix proposed there: live_analysis_pipeline.cpp runAnalysis: stay monophonic when YIN confidence is high and at least 80 % of the peak energy lies within 3 % of multiples of the YIN F0; raise the guard to 4 short bins when only the short spectrum is available; require the polyphonic verdict in 3 consecutive hops before switching and 3 to switch back.

**Verification.** Round 1, confirmed: live_analysis_pipeline.cpp:446-466 allows the multi-pitch override from 2.5 short bins (107.7 Hz) and one numDetected > 1 result switches to runPolyphonicAnalysis, which replaces the YIN F0 by a candidate-grid value; there is no confidence guard or hysteresis, while PartialTracker::kCrossoverBins (partial_tracker.h:88) and sample_analyzer.cpp:299 use 4 bins. Auto is the default (live_analysis_pipeline.h:279), no plugin source calls setAnalysisMode, and processor.cpp:799 loads the resulting frame for the voices. My own probe of the unmodified pipeline (44.1 kHz, 20-harmonic tones, 159 settled frames) gave at 110 Hz 1/h 147 poly frames in both latency modes, 134 (Low Latency) and 138 (High Precision) frames more than 20 cents off, F0 102-122 and 51-125 Hz; 1/h^2, formant-shaped and lightly noisy tones fail too, and 98, 104, 155.6 Hz and above, and every Mono run, are clean. The range reaches slightly further than the title: 146.8 Hz gave 95 poly frames in Low Latency. The audit's audit_accuracy probe agrees (110 Hz live: poly share 0.88 / 0.79, median F0 error 51 cents) and its rendered output at 110 Hz shows a largest partial detuning of 87 cents, so the consequence is audible in the default sidechain setting.

#### INX-018 — The confidence of a multi-pitch F0 is always 1.0, so in Auto and Poly mode noise is played as a certain, random pitch and the confidence freeze never engages

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/multi_pitch_detector.h:163-174`

**Problem.** confidence = bestSalience / strongestSalience, which is 1.0 for the first F0 by definition. It is a rank among the detected sources, not a measure of periodicity, but LiveAnalysisPipeline::runPolyphonicAnalysis copies it to srcF0.confidence and Processor compares it with kConfidenceThreshold = 0.3 (the YIN scale). Auto mode sends exactly the frames with a low YIN confidence to this path.

**Consequence.** Breath, consonants, pick noise and room noise on the sidechain do not freeze the last good frame; in the default Auto mode they load random harmonic frames at 1 to 2 kHz, about 86 per second. The first frames of a note, before the YIN window is filled, do the same.

**Evidence.** Code: `result.estimates[voice].confidence = bestSalience / std::max(strongestSalience, 1e-10f);` with strongestSalience = bestSalience for voice 0, and live_analysis_pipeline.cpp:611 `srcF0.confidence = multiF0.estimates[s].confidence;`. Measured with white noise at -26 dBFS: Auto: 257 of 257 frames poly with confidence 1.00, F0 1317, 1567, 1660, 1708, 1945 Hz and so on; Mono, High Precision: 0 of 257 frames reach 0.3 (mean 0.18). High Precision, Auto, 41.2 Hz saw: the first six frames are 439.5, 243, 239.5 and 85 Hz at confidence 1.00. Onset of 82.4 Hz after silence: first frame 250 Hz at 1.00.

**Suggested fix.** MultiPitchDetector::detect: keep the original peak energies, and after the loop compute explained = (energy of the peaks within 1.5 % of h * f0, h = 1..8, of any accepted F0) / (energy of all peaks); multiply every estimate's confidence by explained. In LiveAnalysisPipeline::runPolyphonicAnalysis, if explained is below kConfidenceThreshold (0.3), emit the frame with that low confidence so the processor freezes, as for a low YIN confidence. In runAnalysis, emit an f0Confidence of 0 in Auto mode while yinBufferFilled_ is false. Calibrate the 1.5 % and the 8 on the two signals of the test below.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: Auto reports noise with a low confidence and a chord with a high one") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: 3 s seeded white noise at RMS 0.05, Auto, both latency modes: at most 5 % of the frames have f0Confidence >= 0.3 (today 100 %); a sustained triad of 6-harmonic tones at 440, 554.4 and 659.3 Hz in Poly mode: at least 90 % of the frames after the first 12 have f0Confidence >= 0.35.

**Also reported as.** lit-pitch: Live noise and consonants get confidence 1.0 and a random pitch, so the confidence freeze never triggers. Two causes. Low YIN confidence selects the polyphonic path, where the confidence becomes bestSalience / strongestSalience, which is always 1 for the first source, so the aperiodicity measure is thrown away exactly when it says 'not periodic'. And YIN itself reads noise as voiced with the 1024 window: the difference sum has N - tau terms and is not normalised for it, so d' of noise falls to about 0.6 at long lags instead of staying near 1, above the 0.3 voicing bar. The paper names exactly this bias of the FFT form and says to divide each d(tau) by W - tau; that step is missing. Fix proposed there: 1) yin_pitch_detector.h, computeDifferenceFunction(): multiply diffBuf_[tau] by N / (N - tau). 2) live_analysis_pipeline.cpp, runPolyphonicAnalysis(): when YIN is unvoiced, test the short spectrum for tonality (power spectral flatness from 130 Hz to 10 kHz); above 0.17 set srcF0.confidence and srcFrame.f0Confidence to yinF0.confidence. Measured flatness: white, high-passed and low-passed noise 0.20 to 0.63; 8 chords, with and without noise at about -20 dB, 0.02 to 0.14.; measured: Measured: live white noise is reported as a voiced pitch in every frame. The first F0 found always gets confidence 1, because confidence is relative to itself. Fix proposed there: detect(): derive confidence from the share of the peak energy the F0 explains.

**Verification.** Round 1, confirmed: dsp/include/krate/dsp/processors/multi_pitch_detector.h:154-174 sets strongestSalience = bestSalience for voice 0, so the first F0 always gets confidence 1.0; plugins/innexus/src/dsp/live_analysis_pipeline.cpp:611 copies it, harmonic_model_builder.h:118 passes it on, and processor.cpp:1371-1382 compares it with the 0.3 gate, while Auto (live_analysis_pipeline.cpp:434) sends every frame with YIN confidence <= 0.6 to this path, including the empty estimate before the YIN window fills. No other guard and no comment or doc that makes it a decision was found; the minimum-salience test (multi_pitch_detector.h:149) is relative to the peak amplitude and never rejects noise. My own probe of LiveAnalysisPipeline (3 s white noise at -26 and -46 dBFS and high-passed noise, 44.1 kHz, both latency modes, Auto and Poly) gave 257 of 257 or 257 of 258 frames polyphonic at or above 0.3, mean confidence 1.00, with the F0 jumping between about 600 and 1950 Hz every hop; Mono High Precision gave 0 frames at or above 0.3 (mean 0.18). Two limits: in Mono Low Latency YIN itself also passes noise (257 of 257 frames, mean 0.38), so restoring the YIN confidence alone would not engage the freeze in the default latency mode; and the wrong onset frames occur only in High Precision (82.4 Hz saw: six frames at 95 to 97 Hz, confidence 1.00, in my probe), not in Low Latency.

#### INX-019 — Multi-pitch F0 is the lowest grid candidate inside the 3 % tolerance: 26 cents flat, so the poly resynthesis is sharp

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/multi_pitch_detector.h:150-171`

**Problem.** The salience adds the full amplitude of any peak within 3 % (51 cents) of h * f0, without a distance weight, so all 25-cent grid candidates within that range tie, and the strict > keeps the first, lowest one. The estimate is returned as it is on the grid, with no refinement from the peak frequencies. MultiSourceSieve, buildPolyphonicFrame and pass 2 of SampleAnalyzer divide the partial frequencies by it.

**Consequence.** Everything resynthesised through Poly mode, the poly frames of Auto mode and the offline re-analysis is out of tune by about a quarter of a semitone, and where two candidates are close the pitch flips by 25 cents between frames.

**Evidence.** Code: `if (salience_[c] > bestSalience) { ... bestCandidate = c; }` then `float f0 = candidates_[bestCandidate];`. Measured with exact peak lists of 1, 3 and 8 harmonics at every MIDI note 48 to 84: -26.3 cents for all of them. Live Poly, clean 220 Hz saw: F0 216.5 Hz in 166 of 171 frames, relativeFrequency 1.0119, 2.0246, 3.0393, 4.0572; 440 Hz saw: 439.5 Hz in 90 frames and 446.0 Hz in 79. Offline pass 2 triggered on a 220 Hz tone: referenceF0 216.5 Hz for the whole file.

**Suggested fix.** MultiPitchDetector::detect: after the candidate is chosen, refine it from its matched peaks: f0 = sum(w_h * a_h * f_peak / h) / sum(w_h * a_h) over the harmonics h = 1..8 found within the tolerance (the peak nearest to h * candidate, using the same harmonicWeights_), and return and cancel with the refined value. In computeSalience weight the amplitude by 1 - (dist / tolerance)^2 so that the best-centred candidate wins instead of the first one.

**Failing test.** TEST_CASE("MultiPitchDetector: a detected F0 is in tune with its peaks") in dsp/tests/unit/processors/multi_pitch_detector_tests.cpp: peak lists f * (1..8) with amplitudes 1/h, for every MIDI note 48 to 84 and a detune of 0, 7 and 13 cents; asserts that estimates[0].frequency is within 2 cents of f (today 26.3 cents flat on every note).

**Also reported as.** lit-pitch: MultiPitchDetector returns F0s about 39 cents flat, so chords and live polyphonic input play sharp. Candidates are 25 cents apart but a peak counts with its full amplitude anywhere within +-3 % (+-51 cents) of a harmonic, so about four neighbouring candidates have the same salience. The strict '>' keeps the first, which is the lowest, and the candidate frequency is returned with no refinement. Klapuri 2006 Eq. 4 makes the search range of each partial exactly one candidate step wide (Delta tau = the candidate spacing of half a sample), so its maximum has no such plateau. Fix proposed there: multi_pitch_detector.h, detect(): after the best candidate is found, refine it before it is recorded and cancelled: twice, f0 = sum(amp_p * freq_p / h) / sum(amp_p) over the peaks nearest to h * f0 within 3 %, h = 1..8 (a private noexcept helper refineF0(f0, freqs, amps, numPeaks) using the working amplitudes). Store the refined f0 in the estimate and pass it to cancelHarmonics.

**Verification.** Round 1, confirmed: multi_pitch_detector.h computeSalience adds the full peak amplitude anywhere inside 3 % (kHarmonicMatchTolerance), the candidates are 25 cents apart, the strict > in detect() keeps the lowest of the tied ones, and the raw grid value is returned. My own run of the detector with exact 1/h peak lists gives -26.3 cents for every MIDI note 48 to 84 and -26.3 to -50.3 cents (mean -38.3) when the input is swept in 7-cent steps, for 1 to 40 harmonics alike, so the finding's 26 cents is the best case, not the typical one. Nothing corrects it later: live_analysis_pipeline.cpp:585-625 feeds it to multi_source_sieve.h:218-221 and makes sources[0] the synthesised latestFrame_, sample_analyzer.cpp:532-618 divides by it in pass 2, and harmonic_oscillator_bank.h:1320-1323 plays (n + deviation * inharmonicity) * pitch, so at the default Inharmonicity of 100 % (processor.h:617) the whole series is sharp by that amount; only at 0 % is it in tune. Auto is the default mode (live_analysis_pipeline.h:279) and the audit probe has 88 % poly frames for a plain 110 Hz saw in Low Latency with a 51.3 cent F0 error (audit_accuracy-results.txt:371, :390), against 0.1 cent at 220 Hz on the mono path, so common sidechain use is affected. plugins/innexus/docs/polyphonic-f0-design-notes-2026-07.md section 4.1 warns against this detector's frequencies, but for wrong-partial picks from the flat cancellation (QS-3), not as an accepted detuning; the existing unit tests pass only because isNear allows 50 cents. I did not re-run the finding's live 220 / 440 Hz frame counts.

#### INX-020 — Offline analysis gates every 512-sample block at -50 dBFS, so a sampled decay loses all its partials in one frame

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:326, 578`

**Problem.** SampleAnalyzer calls processBlock(), which zeroes a block when its RMS is below a fixed -50 dBFS. The gate exists to keep a live input quiet; a loaded file has an intended tail. It is absolute, so a file recorded 20 dB lower loses 20 dB more. Offline YIN and the residual read the ungated audio, so F0, confidence and the residual go on as if the note still sounded.

**Consequence.** The tail of a sampled pluck, piano or bell ends abruptly when it reaches -50 dBFS RMS, and from there only the residual noise layer carries it: a pitched decay turns into noise. A quiet file has no partials at all.

**Evidence.** Code: `preProcessing.processBlock(processBuffer.data(), blockSize);` and `if (blockRMS < noiseGateThresholdLinear_) ... buffer[i] = 0.0f;`. Measured, 220 Hz tone starting at -17.4 dBFS RMS and decaying 20 dB/s for 4 s: harmonic power follows the input (-46.9 dB for -46.8, -49.2 for -49.2 at 1.63 s), then 0 partials at 1.74 s (input -51.5 dB) and to the end, while f0Confidence stays 1.00 and the residual energy continues its 20 dB/s slope. The note ends at 1.7 s of 4 s, 33 dB below its start.

**Suggested fix.** SampleAnalyzer::analyzeOnThread: call preProcessing.processBlockUngated() in both passes (lines 326 and 578). Spurious partials from a file's noise floor are held off by the model builder's track-age and -60 dB gates and by the confidence gate at playback. If a gate is still wanted, set it relative to the file: threshold = loudest block RMS - 80 dB. Call preProcessing.reset() before pass 2, whose filter state today comes from the end of the file.

**Failing test.** TEST_CASE("SampleAnalyzer: a decaying note keeps its partials below -50 dBFS") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 4 s WAV (32-bit float), 220 Hz, 10 harmonics 1/h, peak 0.5, multiplied by 10^(-t); asserts that the strongest partial of the frames at 2.0, 2.5 and 3.0 s is within 3 dB of its amplitude at 1.0 s minus 20 dB per second (today there are no partials from 1.74 s on).

**Verification.** Round 1, confirmed: sample_analyzer.cpp:326 and :578 call processBlock(), whose applyNoiseGate (pre_processing_pipeline.h:228-238) zeroes any 512-sample block below the fixed -50 dBFS default; the analyzer never changes the threshold or normalises the file, while YIN (:373), inputRms and the residual (:415) read the ungated audioData, so the gate does not even serve its stated purpose of stopping spurious pitch detections. Playback does not guard it: a frame with 0 partials and confidence 1.00 passes processor.cpp:1625 as a good frame and is loaded into the voices. Own measurement on the real SampleAnalyzer (220 Hz, 10 harmonics, 20 dB/s decay): partials follow the input to -46.0 dB at 1.65 s, then 0 partials from 1.89 s (input -51.0 dB) to the end with f0Confidence 1.00 and a continuing residual; 20 dB quieter the cut comes at 0.88 s, 40 dB quieter there are no partials at all; a -70 dBFS noise floor changes none of this. The cut is more audible than the finding's '33 dB below its start' suggests, because loadFrame (harmonic_oscillator_bank.h:327-348) normalises each frame towards RMS 0.5 with up to 20x (+26 dB) gain, so by the code partials at -50 dBFS play at roughly -24 dBFS before they stop (derived from the code, not measured: my bare oscillator-bank readings were partly at a 6 dB ceiling and are not used). The block-rate fix plan (line 1985) only notes that SampleAnalyzer keeps processBlock, which is task scope, not a ruling for the gate. The quiet-file case (whole file below -50 dBFS RMS) is rare; the truncated tail of a sampled pluck, piano or bell is common use.

#### INX-023 — Samples with non-ASCII paths fail to load on Windows

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:87-88`

**Problem.** The file selector and drop target deliver UTF-8 paths, but the analyzer opens them with the narrow drwav_open_file_and_read_pcm_frames_f32 (C runtime fopen, ANSI code page on Windows).

**Consequence.** On Windows, a sample whose folder or name has accented or non-Latin characters (including a user profile folder) does not load, silently, while the editor shows its name.

**Evidence.** sample_analyzer.cpp:87-88 'drwav_open_file_and_read_pcm_frames_f32(filePath.c_str(), ...)'; grep for drwav_open_file/wchar in the file finds no wide-path variant. Not run on Windows.

**Suggested fix.** sample_analyzer.cpp startAnalysis: under _WIN32 build a std::filesystem::path from the UTF-8 bytes (std::u8string) and call drwav_open_file_and_read_pcm_frames_f32_w(path.wstring().c_str(), ...). In controller.cpp (SampleFileLoaded), controller_state.cpp and controller_view_sync.cpp take the file name through the same u8 path conversion. Keep: the stored path bytes in the state stay UTF-8 unchanged so existing projects still load.

**Failing test.** TEST_CASE "SampleAnalyzer loads a UTF-8 non-ASCII path" in plugins/innexus/tests/unit: write a WAV to a temp file named u8"s\u00e4mple_\u97f3.wav", startAnalysis with its UTF-8 bytes, wait, assert takeResult() != nullptr (fails on Windows today).

**Verification.** Round 1, confirmed: VSTGUI gives UTF-8 on Windows for both entry points (winfileselector.cpp:277-299 and win32datapackage.cpp:71-72 through UTF8StringHelper, CP_UTF8 in win32support.h:91-95), and the bytes travel unchanged from controller.cpp:158 / sample_drop_target.h:82-90 through the LoadSampleFile message (processor_messages.cpp:327-332) or the saved state (processor_state.cpp:475-476) to sample_analyzer.cpp:87. There drwav_open_file_and_read_pcm_frames_f32 ends in fopen_s with the narrow path (dr_wav.h:5268), which the Windows C runtime reads in the process ANSI code page; a grep of plugins, dsp, tools and the CMake files finds no setlocale, no active-code-page manifest and no wide-path call, and the host owns the process locale anyway. Any non-ASCII character in the folder or name therefore opens a different, missing path unless the host itself runs with a UTF-8 code page. The failure only sets complete_ and returns (sample_analyzer.cpp:90-96), while the processor always replies SampleFileLoaded (processor_messages.cpp:335-347), so the editor shows the file as loaded. The plugin's main input is lost for every sample under such a path, with no message, which is common for non-English Windows users; macOS and Linux are not affected. Traced by reading only, not run on Windows.

#### INX-024 — The harmonic filter masks by list position, not by harmonic number

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1245-1260`

**Problem.** filterMask_ is computed once from a synthetic partial list with harmonicIndex = i + 1 and applied by slot to every frame. Real frames are not in that order: PartialTracker::updateLifecycles lists the matched peaks by frequency with no gap for a missing harmonic, then appends held and newborn partials, so slot i is not harmonic i + 1.

**Consequence.** Odd Only and Even Only keep the wrong harmonics on any sound with a missing harmonic, and Low / High Harmonics weight by rank. On a clarinet- or square-like sound Odd Only removes odd harmonics 3 and 7, and Even Only passes odd harmonics 3 and 7 instead of giving nothing.

**Evidence.** `stdPartials[i].harmonicIndex = static_cast<int>(i) + 1;` under the comment 'Since analysis partials always follow this convention'. Probe on the real Processor, frame with harmonics 1,3,5,7,9: Odd Only output h1 -7.4 dB, h3 -177 dB, h5 -13.4 dB, h7 -178 dB, h9 -16.9 dB; Even Only output h3 -7.0 dB, h7 -13.0 dB. Live analysis of a 1,3,5,7,9 tone plus light noise gave the slot order 1 3 5 6 7 8 9 11 12 13 14 15 15 16 19 18 ...

**Suggested fix.** processor.cpp: replace every `applyHarmonicMask(voice_.morphedFrame, filterMask_)` (freeze/morph block, live frame block, sample loop, evolution, blend) by a helper that calls Krate::DSP::computeHarmonicMask(currentFilterType_, frame.partials, frame.numPartials, mask) on the frame itself and then applyHarmonicMask(frame, mask). Do the same in initVoiceForNoteOn (processor_midi.cpp), which already receives currentFilterType. Keep only the currentFilterType_ / frozenFrameChanged update in the filter block and remove filterMask_ and stdPartials.

**Failing test.** TEST_CASE("M4 Filter: Odd Only and Even Only follow harmonicIndex when harmonics are missing") in plugins/innexus/tests/integration/musical_control_tests.cpp: inject an analysis whose frames hold harmonicIndex 1,3,5,7,9 in slots 0..4, play a note; with filter type 1 every partial of getVoice().morphedFrame keeps an amplitude above 0; with filter type 2 every amplitude is 0.

**Verification.** Round 1, confirmed: processor.cpp:1245-1260 computes filterMask_ only on a filter-type change, from a synthetic list with harmonicIndex = i + 1, and applyHarmonicMask (harmonic_frame_utils.h:219-225) multiplies by slot at processor.cpp:1350, 1400, 1641, 1731, 1801 and processor_midi.cpp:215, 236; nothing reorders frames before that. Real frames break the convention: PartialTracker::updateLifecycles (partial_tracker.h:830-938) packs matched peaks without gaps, then appends held and newborn partials, HarmonicModelBuilder copies slots one to one (harmonic_model_builder.h:159), and the offline second pass without sieve only rewrites harmonicIndex = round(ratio) in place (sample_analyzer.cpp:608-620). It is not a documented decision: FR-020 of specs/_archive_/118-musical-control-layer/spec.md:143 and plan.md:175 ('Filter mask index = harmonicIndex, not array position') ask for the opposite, and the existing tests only inject frames with harmonicIndex = p + 1. The consequence follows by arithmetic: harmonics 1,3,5,7,9 in slots 0..4 lose 3 and 7 entirely under Odd Only and pass 3 and 7 under Even Only, and one missing or extra peak flips the parity of every later slot; a complete, ordered harmonic series is filtered correctly. The dB figures in the finding come from a hunter probe that is not in specs/innexus-audit/probes, so I did not check them; the filter is a main control and many factory presets set it (for example Clarinet_Reed, Hollow_Organ, Reed_Buzz), so the defect is audible in common use.

#### INX-025 — Evolution and blend do not override the normal frame path: both load the oscillators every hop

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1596-1656`

**Problem.** The analysis-frame load in the sample loop (1596-1656), the live-frame load (1368-1400) and the freeze / morph load (1297-1360) never test evolution or blend. Each still broadcasts its own frame once per hop or cell, while evolution (1713) and blend (1777) broadcast theirs once per hop on an unrelated counter (evoBlendRebuildCounter_). The bank therefore alternates between two timbres inside every hop.

**Consequence.** With Evolution or Blend on, the output is amplitude- and frequency-modulated at the 86 Hz hop rate: a buzz, and the timbre is a mix of the wrong source and the slots. How much of each is heard depends on when the feature was switched on. Harmonic physics also runs twice per hop on two different frames.

**Evidence.** The comments state 'the evolution engine overrides the normal morph/freeze frame selection path (FR-022)' and 'overriding both the normal recall/freeze path and the evolution path', but the sample path runs under `if (!manualFreezeActive_ && !isSidechainMode && hopSizeInSamples > 0 && totalFrames > 0)` only. Probe: slots {h1 .05, h2 .3}, analysis {h1 .3, h2 .05}. Sidebands of h2 at +-86.13 Hz: -17.4 dBFS with evolution, -17.4 with blend, -17.5 with evolution + freeze; control with the analysis load held off: -127.6 dBFS. h1 is -13.8 instead of -21.7 dBFS.

**Suggested fix.** processor.cpp, Processor::render: after callEvolutionEnabled_ / callBlendEnabled_ are read (move that read above the morph block) compute `const bool framesFromSlots = blendEnabled || (evolutionEnabled && evolutionEngine_.getNumWaypoints() >= 2);`. When it is true, skip filter, modulators, physics and broadcastFrameToVoices in the freeze / morph block, in the live-frame block, in the decay step and in the sample loop's frame advance, but keep their state updates (currentFrameIndex, lastGoodFrame, isFrozen, morph smoother). Also skip the last-frame re-broadcast at 1659. When the flag falls from true to false, load the current normal frame once.

**Failing test.** TEST_CASE("Evolution and blend are the only frame source while they are on") in plugins/innexus/tests/integration/test_m6_pipeline_integration.cpp: capture two slots of {h1 .05, h2 .3}, inject an analysis of {h1 .3, h2 .05}, enable evolution (and, in a second section, blend with slot weight 1), render 1 s and require the level at 440 - 86.13 Hz and 440 + 86.13 Hz to be at least 60 dB below the level at 440 Hz for MIDI note 57.

**Also reported as.** july-regressions: WI-6: hop-gated Evolution/Blend rebuild runs out of phase with the normal frame load, so the voices alternate between the raw frame and the evolution/blend frame every hop. The sample-mode frame advance is not disabled when Evolution or Blend is on, and the live-frame load is not disabled when Blend is on. It broadcasts the raw analysis frame on voice_.frameSampleCounter (reset at note-on), while the evolution/blend override broadcasts on its own free-running evoBlendRebuildCounter_ (not reset at note-on). Before the July hop gate the override ran every sample and always won; now the raw frame stays in the voices until the next rebuild. Fix proposed there: Processor::render in processor.cpp: when an override will own the voices (blendEnabled, or evolutionEnabled with at least 2 waypoints so getInterpolatedFrame succeeds), the sample-mode advance and the live-frame path must still update currentFrameIndex, lastGoodFrame and freeze state but skip their broadcastFrameToVoices calls (including the last-frame residual reload at ~1665 and the live load/decay loads). The override's broadcast is then the only load. Reset evoBlendRebuildCounter_ to 0 at note-on so a new note gets the override frame on its first sample, and make sure initVoiceForNoteOn's raw frame is replaced then. If the override returns false (fewer than 2 waypoints, blend with no weight), keep the normal broadcast.

**Verification.** Round 1, confirmed: The sample-mode frame advance (plugins/innexus/src/processor/processor.cpp:1596-1656) is guarded only by manual freeze, sidechain mode and a non-empty analysis, and broadcasts the raw analysis frame every hop; the freeze / morph block (1297-1360) and the live-frame block do not test evolution or blend either, whose flags are read only later (1456-1460). Evolution (1713-1740) and blend (1777-1820) broadcast only when evoBlendRebuildCounter_ expires (1676-1692). In sample mode both counters have the same hop period, but note-on resets only frameSampleCounter (processor_midi.cpp:195), so their offset is arbitrary and constant: each hop holds the raw frame for one part and the slot frame for the other, and only an exact coincidence lets the override win. The bank's 2 ms amplitude smoothing (harmonic_oscillator_bank.h:87) is short against the 11.6 ms hop, so the switching is audible as hop-rate modulation whenever the slots differ from the playing sample; this contradicts the stated override (processor.cpp:1447-1449, 1754-1755, specs/_architecture_/innexus-plugin.md:529). Limits: the sample path stops alternating when a non-looping analysis reaches its last frame (the re-broadcast at 1665 reuses morphedFrame) or while low confidence holds the frame, and evolution needs two occupied slots; the finding's -17 dBFS sideband figures have no stored probe under specs/innexus-audit/probes and were not re-measured.

#### INX-026 — Amplitude modulation is cancelled by the oscillator bank's per-frame normalisation

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:2401-2409`

**Problem.** applyModulatorAmplitude scales the partials of voice_.morphedFrame before the load, and HarmonicOscillatorBank::loadFrame then rescales every frame to the same expected RMS (kTargetOscRms / expectedRms, smoothed by 0.3 per load). The bank undoes the modulator. With a partial range it pushes the partials outside the range up when those inside go down.

**Consequence.** The default modulator setting (target Amplitude, range 1-96) gives almost no tremolo at moderate depth and slow rates. At high depth it overshoots the unmodulated level. A modulator on harmonic 1 alone also modulates all other harmonics.

**Evidence.** harmonic_oscillator_bank.h:337 `targetNormGain = std::min(kTargetOscRms / expectedRms, kMaxNormGain);` and 348 `targetAmplitude_[i] *= normGainSmoothed_;`. Probe, constant 8-partial frame: depth 0.5 at 0.5 Hz swings 1.19 dB and at 4 Hz 3.79 dB, where 1 - depth + depth * unipolar asks for 6.02 dB. Depth 1 at 4 Hz peaks at -2.9 dBFS against -9.0 dBFS unmodulated. Range = harmonic 1 only: harmonic 2 swings 3.1 dB.

**Suggested fix.** harmonic_oscillator_bank.h: give loadFrame an optional `float referenceSumSq = -1.0f`; when it is >= 0 use it in place of the sum over targetAmplitude_ for expectedRms. processor.cpp: applyModulatorAmplitude stores the sum of squares of voice_.morphedFrame's first activePartialCount amplitudes before and after the two modulators; broadcastFrameToVoices passes the loaded frame's own sum of squares times (before / after), or the 'before' sum when 'after' is 0. handleNoteOn's mono reload passes the same value. Loads without an active amplitude modulator keep the present expression.

**Failing test.** TEST_CASE("Amplitude modulator reaches the output at its depth") in plugins/innexus/tests/integration/test_m6_pipeline_integration.cpp: constant 8-partial analysis, mod 1 on, sine, free rate 0.5 Hz, depth 0.5, range 1-96; the swing of the 25 ms output RMS over 4 s is 6.0 dB within 1 dB. Second section: range 1-1, depth 1: harmonic 2 swings less than 0.5 dB.

**Also reported as.** resynthesis: The amplitude modulator is cancelled by the bank's normalisation when it covers all partials, its default range. applyModulatorAmplitude scales the partial amplitudes of the frame before broadcastFrameToVoices calls HarmonicOscillatorBank::loadFrame, which rescales the same amplitudes to a constant RMS. The modulators default to the Amplitude target and to range 1-96, so the modulation is a common factor and the normalisation divides it out again with a lag of a few frames. Fix proposed there: Normalise on the frame before modulation. HarmonicOscillatorBank::loadFrame gets a last parameter `float normalizationSumSq = -1.0f`; when it is >= 0 use it instead of the sum over targetAmplitude_ for expectedRms. In Processor::applyModulatorAmplitude store the sum of squared amplitudes of voice_.morphedFrame, limited to the active partial count, in a member before mod1_ and mod2_ run, and pass it from broadcastFrameToVoices and from the mono reload in handleNoteOn (processor_midi.cpp:431). The harmonic filter keeps its present make-up gain because it runs earlier. Every loadFrame that uses the member follows an applyModulatorAmplitude call except the spectral-decay and last-frame reloads: in those recompute it from the frame.; measured: Measured: the amplitude modulator moves harmonics outside its range, because the bank renormalises the modulated frame. loadFrame sets its gain from the RMS of the frame after amplitude modulation. When the modulator lowers harmonics 1-4, the gain rises and lifts all others. Fix proposed there: Compute the RMS for targetNormGain from the amplitudes before modulation: pass it into loadFrame (processor.cpp broadcastFrameToVoices computes it before applyAmplitudeModulation), or apply the modulation gains in the bank after normalisation.

**Verification.** Round 1, confirmed: Every frame path scales voice_.morphedFrame in applyModulatorAmplitude (processor.cpp:2401-2409, called at 1354, 1403, 1644, 1734, 1804 and processor_midi.cpp:424) and then calls broadcastFrameToVoices, whose loadFrame (processor.cpp:2455) renormalises the already modulated amplitudes to kTargetOscRms with a 0.3-per-load smoother (harmonic_oscillator_bank.h:328-348); skipNormalization is set only during spectral decay, so nothing guards it, and no comment or doc found describes it as intended. My own recomputation of that recurrence at the 512-sample hop gives, for range 1-96 and depth 0.5, a swing of 0.5 dB at 0.5 Hz, 1.0 dB at 1 Hz and 3.2 dB at 4 Hz against the 6.02 dB that harmonic_modulator.h:172 asks for, and a peak 11.7 dB above the unmodulated level in the bank at depth 1, 4 Hz; the finding's 1.19 dB at 0.5 Hz is higher than mine, but the conclusion is the same. The stored probe confirms the leak: audit_accuracy-C4_modulators.csv, Amplitude, depth 1, 1 Hz, range 1-4 moves harmonics 5, 7 and 8 by 9.77 dB, and the C3 enable case overshoots by 3.75 dB with a peak of 0.999. 'Cancelled' is too strong for depth 1 (C4 still shows a 25.6 dB swing at 1 Hz) and the modulator is off with depth 0 by default (controller.cpp:417-439), but Amplitude is the first target and factory presets use it at depth 0.15-0.2 (tools/innexus_preset_generator.cpp:265-272, 311-316), where a slow tremolo almost disappears.

#### INX-027 — Freeze engaged while no note sounds captures an empty frame and mutes every following note

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1036-1070`

**Problem.** The freeze detection that runs before the silent return also runs when an analysis is loaded and merely no voice is active (`!anyActive || ...`). It stores default-constructed frames as the frozen state, sets previousFreezeState_, and so keeps the real capture code from ever running.

**Consequence.** Stop playing, press Freeze (or let automation set it between notes), play again: total silence until Freeze is switched off. The same happens in sidechain mode while live audio is running.

**Evidence.** `if (!anyActive || (!hasSampleAnalysis && !hasLiveFrame))` ... `manualFrozenFrame_ = {};`. Probe, analysis loaded, Freeze on, then a note: -180.0 dBFS, frozen partials 0. The same note with Freeze off: -9.0 dBFS.

**Suggested fix.** processor.cpp, Processor::render: move the three-way capture of the main freeze block (sidechain: currentLiveFrame_; sample: analysis->getFrame(voice_.currentFrameIndex) and its residual; neither: empty) into one local lambda and call it in both blocks. The early block then stores an empty frame only when there is no analysis and no live frame, which the existing test 'M4 Edge: freeze with no analysis loaded captures empty frame' still needs.

**Failing test.** TEST_CASE("M4 Freeze: engaging freeze between notes freezes the loaded analysis") in plugins/innexus/tests/integration/musical_control_tests.cpp: inject an analysis, process blocks without a note, set kFreezeId to 1, require getManualFrozenFrame().numPartials > 0, then play a note and require an output RMS above -30 dBFS.

**Also reported as.** measured: Measured: Freeze engaged before a note is played freezes silence; five factory presets are nearly inaudible. The no-voice branch consumes the rising edge of Freeze: it stores an empty manualFrozenFrame_ and sets previousFreezeState_. The next note plays the empty frame. setActive (257-259) does the opposite wrong thing: it copies the On state into previousFreezeState_ with nothing frozen, so Freeze is ignored after a re-activation. Fix proposed there: processor.cpp: when Freeze rises and no valid frame exists (no voice, or after setActive / a state load), set a member freezeCapturePending_ instead of storing an empty frame. At the first slice with an active voice and a frame with numPartials > 0 (sample: the first confident analysis frame at the playhead; sidechain: currentLiveFrame_) capture it, set manualFreezeActive_ and clear the flag. Until then play the normal path. Clear the flag when Freeze falls. setActive: set freezeCapturePending_ when freeze_ is on.

**Verification.** Round 1, confirmed: processor.cpp:1043 enters the early freeze block on `!anyActive` alone, so with an analysis or live frame present and no voice sounding a rising Freeze stores empty frames (1051-1053) and sets previousFreezeState_ (1066); the real capture at 1191-1217 then never sees the edge. The next note-on loads the normal frame, but the first reference cell replaces it with the empty frozen frame (1297-1328), and frame advancement is skipped while frozen (1597), so the note is muted until Freeze is toggled during a note or a memory slot is recalled; only Morph above 0 lets the live frame through (1331-1342). Nothing guards it: the comment at 1036-1039 and the test at musical_control_tests.cpp:1739 justify an empty capture only when there is no analysis, not when a loaded analysis is idle. The audibility probe (audit_audibility.cpp.txt:796-803, results line 10) sets Freeze before a note and reads -43.3 / -42.9 dB RMS against -11.0 / -11.1 dB without; I did not find the finding's -180 dBFS figure in the probe results, the remaining level fits the note-on frame sounding until the first cell. Results line 11 shows the same for five factory presets saved with Freeze on (36 to 77 dB quieter than with Freeze 0), so it is reached in common use; I read these numbers and did not re-run the probe.

#### INX-028 — In 4 / 8 voice mode, freeze, morph and recall do nothing when voice 0 is idle

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1297`

**Problem.** The freeze / morph / filter load is gated on voice_.active, and voice_ is voices_[0]. When voice 0 has finished and another voice plays, the frozen or recalled frame is never built or broadcast, while the frame clock is stopped because manualFreezeActive_ is true.

**Consequence.** In the poly modes only the notes that land on voice 0, or overlap it, play the frozen or recalled timbre. Every other note holds frame 0 of the sample, and Morph and the Harmonic Filter have no effect on it.

**Evidence.** `if ((cellWork || frozenFrameChanged) && manualFreezeActive_ && voice_.active)`; processor.h:749 `InnexusVoice& voice_ = (*voicesPtr_)[0];`. Probe: freeze on a frame holding only h1, release, then a second note. Mono: frozen h1 -6.0 dB, frame-0 h8 -180 dB. 4 Voices: frozen h1 -180 dB, frame-0 h8 -10.5 dB (voice 0 inactive).

**Suggested fix.** processor.cpp:1297: replace voice_.active by 'any voice is active' (the anyVoiceActive value the silent-return block already computes, kept for the whole function). broadcastFrameToVoices already skips inactive voices, and the smoother and the shared frame live in voice_ whether or not it sounds.

**Failing test.** TEST_CASE("Poly: a frozen frame reaches a note on any voice") in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: 4 Voices, analysis with frames 0-99 = h8 only and 100-599 = h1 only; note 1 to frame 120, Freeze on, note off until voice 0 is inactive, note 2; over 50-250 ms the level at note 2's h1 exceeds the level at its h8 by 40 dB.

**Verification.** Round 1, confirmed: plugins/innexus/src/processor/processor.cpp:1297 builds and broadcasts the frozen / recalled / morphed frame only if voice_.active, and voice_ is voices_[0] (processor.h:749), while processor.cpp:1597 stops the sample frame clock and processor.cpp:1368 skips the live loads during a manual freeze. A poly note-on (processor_midi.cpp:432-465) loads analysis frame 0, or the current live frame, into the new voice and never the frozen frame, and only evolution or blend (processor.cpp:1696, 1768) would overwrite it. The case is common: the allocator defaults to Oldest (voice_allocator.h:1139), which picks the idle voice with the lowest timestamp (voice_allocator.h:567-581), so after a first note on voice 0 the next separate notes go to voices 1, 2 and 3; a single line in 4 Voices gets the frozen timbre on about one note in four, in 8 Voices one in eight. The silent-return block at processor.cpp:1071 itself says voice 0 may be idle while others play, so this is a missed gate and not a decision; I found no comment or doc that makes it intended. One correction: the Harmonic Filter mask current at note-on is applied (processor_midi.cpp:235-236), so only later filter changes are lost; the hunter's probe numbers have no source in specs/innexus-audit/probes/ and were not re-run, the verdict rests on the trace.

#### INX-029 — Blend halves the pitch of partials that only one source has

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/dsp/harmonic_blender.h:136-182`

**Problem.** relativeFrequency is summed with each source's weight, but a source without that partial adds 0 and the sum is not divided by the weight that contributed. The frequency is therefore pulled toward 0 together with the amplitude, and harmonicIndex is then derived from the wrong ratio. Sources are also paired by list position, not by harmonic number, so two sources with different gaps average the frequencies of different harmonics.

**Consequence.** Blending two slots, or a slot with the live input, with different partial counts moves the upper partials to wrong, lower, non-octave pitches at half level: a dissonant extra spectrum in the middle of the sound. Different counts are the normal case for real captures.

**Evidence.** `rp.relativeFrequency += w * snap.relativeFreqs[static_cast<size_t>(p)];` with no normalisation. Probe, equal weights, 24 and 8 harmonic partials: slot 8 ratio 4.5 (harmonic 9), slot 11 ratio 6.0 (harmonic 12), slot 15 ratio 8.0 (harmonic 16), slot 23 ratio 12.0 (harmonic 24), each at amplitude 0.102. The existing FR-038 test checks only the amplitudes.

**Suggested fix.** harmonic_blender.h, HarmonicBlender::blend: collect partials by harmonic number: for each contributing source and partial take h = max(1, round(relativeFreq - inharmonicDeviation)), accumulate amplitude += w * a, freqWeight += w, and relativeFrequency += w * ratio into the entry of h (create it on first use, at most kMaxPartials entries; two partials with the same h in one source go to separate entries). At the end divide relativeFrequency by freqWeight; leave the amplitude as the weighted sum (FR-038). Do the same for liveFrame using partial.harmonicIndex.

**Failing test.** TEST_CASE("HarmonicBlender: a partial only one source has keeps its frequency") in plugins/innexus/tests/unit/processor/test_harmonic_blender.cpp: slots with 24 and 8 harmonic partials at weight 0.5 each; every output partial with amplitude above 0 has relativeFrequency equal to its harmonic number within 1e-4, and harmonic 24 is present at half of slot 0's amplitude. Second section: slot A harmonics {1,2,3}, slot B {1,3,5}: the output holds 1,2,3,5 and nothing in between.

**Verification.** Round 1, confirmed: harmonic_blender.h:136-142 and :164-170 add w * relativeFrequency per list position, a source with fewer partials adds nothing, and nothing divides by the contributing weight; lines 191-200 then derive harmonicIndex and deviation from the shrunken ratio, so harmonic 9 at equal weights becomes 5 - 0.5 = 4.5. The result is used unguarded: processor.cpp:1777-1783 copies it into voice_.morphedFrame, and harmonic_oscillator_bank.h:1319-1323 plays (harmonicIndex + deviation * amount) * pitch, with the amount defaulting to 1 (processor.h:617). It is not a documented decision: archived spec 120 FR-038 (spec.md:210) asks only for zero AMPLITUDE for a missing partial, and the sibling lerpHarmonicFrame (harmonic_frame_utils.h:65-72) substitutes the other side's harmonic ratio for exactly this case; the FR-038 test (test_harmonic_blender.cpp:243-283) checks amplitudes only. Real frames carry a tracker-dependent partial count and, when the tracker trims, a score-ranked order (partial_tracker.h:979-1019), so pairing by position also averages different harmonics. Every partial above the smaller count is scaled in frequency by the weight share of the sources that have it (an octave down at 50/50, inharmonic at other weights) at its weighted level; it needs Blend on with two contributing sources of different counts, which is the purpose of that feature, while a single contributing source is unaffected.

#### INX-030 — The harmonic filter switches off when the sidechain stops

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1415-1431`

**Problem.** When the confidence gate closes, voice_.morphedFrame is replaced by voice_.lastGoodFrame, which was stored before the filter, the modulators and the harmonic physics, and the decay then loads it as it is. The active filter is not applied again.

**Consequence.** With Odd Only, Even Only, Low or High Harmonics on a sidechain sound, the removed harmonics come back at full strength at the start of every fade-out.

**Evidence.** `voice_.lastGoodFrame = currentLiveFrame_;` (before applyHarmonicMask), then at the gate `voice_.morphedFrame = voice_.lastGoodFrame; voice_.spectralDecay.activate(voice_.morphedFrame);` with no mask. Probe, Odd Only, 8-harmonic input: h2 relative to h1 is -46.4 dB while the input plays and -18.6 dB 150-250 ms into the fade, the same as with the filter off.

**Suggested fix.** processor.cpp, Processor::render, in the `if (!wasFrozen)` branch: after `voice_.morphedFrame = voice_.lastGoodFrame;` apply the harmonic filter (the same call as the good-frame branch), then applyModulatorAmplitude and applyHarmonicPhysics, before spectralDecay.activate. Re-apply the filter to lastGoodFrame-derived data if the filter type changes during the fade, or accept the type at the gate.

**Failing test.** TEST_CASE("Sidechain signal end: the harmonic filter holds through the fade") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: Odd Only, 8-harmonic 220 Hz input, note 57, input cut; h2 relative to h1 measured 150-250 ms after the cut stays below -40 dB.

**Verification.** Round 1, confirmed: processor.cpp:1392 stores lastGoodFrame unfiltered, before applyHarmonicMask at :1400; the gate branch (:1415-1431) copies it back into morphedFrame and broadcasts it with no mask, modulators or physics, and the per-cell decay step (from :1440) and broadcastFrameToVoices (:2414) add none, nor does any comment or spec text found call it intended. An own probe on the real Processor (220 Hz, 8 harmonics at 1/h, note 57, input cut) gives the same harmonic levels in the fade for all five filter types: Odd Only h2 goes from -45.7 dB while playing to -28.8 dB 150 ms after the cut (h1 -21.4), and Even Only h1 rises from -33.7 to -21.4 dB and overtakes h2, which falls from -7.8 to -28.8, so the octave-up sound drops to the fundamental. 'Full strength' holds only relative to the other harmonics: the whole fade sits about 14 dB below the held tone because loadFrame skips normalisation while decaying (:2453-2456), a separate finding. Low Harmonics leaves harmonics 1-8 alone (mask 8/n, harmonic_frame_utils.h:185-195), so it is affected only above h8. It needs sidechain mode, a non-default filter and a note held past the input, but then it happens at every pause and the fade lasts seconds; no factory preset selects sidechain mode.

#### INX-032 — Chord samples get a wrong root pitch: the polyphony guard misses most chords and the reference F0 is often an overtone

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:445-533`

**Problem.** The guard only tests the spread of YIN's F0 and the noisiness. YIN on a chord gives a very stable common subharmonic, so the guard stays silent and the harmonic sieve runs on that subharmonic. When the guard does fire, referenceF0 is estimates[0] of MultiPitchDetector, which ranks unwhitened tracked partials with a 0.8^(h-1) weight and no F0 normalisation, so it often returns an overtone. Klapuri 2006 whitens the spectrum (Sect. 2.1, Eq. 2), weights with g = (fs/tau + alpha) / (m fs/tau + beta) (Eq. 7), cancels each partial in proportion to g (Sect. 2.4) and takes the number of sounds from Eq. 8. plugins/innexus/docs/polyphonic-f0-design-notes-2026-07.md sect. 3.2 and 4.1 already measured both failures on a real guitar chord and says never to source referenceF0 from this detector; the code still does.

**Consequence.** Playback transposes by target pitch / frame.f0, so a chord sample plays 1 octave to 2.6 octaves too high, or up to 2.6 octaves too low, and two chords of the same root land on different keys.

**Evidence.** Line 533: 'referenceF0 = multiF0.estimates[0].frequency;' and line 499: 'needsReanalysis = f0Unstable || tooNoisy;'. Measured with the real SampleAnalyzer on 8 synthetic chords x 3 timbres (1/h, 0.6^(h-1), formants), 44.1 kHz, 2 s: the sieve stayed on for 13 of 24. Analysed f0 against the lowest note: C minor (261.6 Hz) 43.6 Hz = -3103 cents; C major 386.1 Hz (+674) or 668.3 Hz (+1624); A minor (110 Hz) 54.9 Hz (-1202) or 658.8 Hz (+3099); E power chord (82.4 Hz) 41.2 Hz (-1201) or 243.2 Hz (+1874). A prototype of Klapuri's iterative estimator (one 93 ms frame, alpha 52 Hz, beta 320 Hz, d 0.89, gamma 0.70) had the true lowest note as the lowest detected F0 in 24 of 24, within 10 cents.

**Suggested fix.** plugins/innexus/src/dsp/sample_analyzer.cpp (background thread, allocation allowed): add a file-local function estimateSimultaneousF0s(const float* x, size_t n, float sampleRate) after Klapuri 2006: 4096-sample Hann frame zero-padded to 8192; 30-band critical-band whitening with nu = 0.33 (Eq. 2); salience Eq. 3-4 with g of Eq. 7 (alpha 52 Hz, beta 320 Hz), 20 partials, period grid 0.5 sample, 50-2000 Hz; cancellation steps 1-5 with d = 0.89; stop by Eq. 8 with gamma = 0.70. Merge results within 50 cents. In the post-analysis block run it on about 10 to 20 frames whose globalAmplitude is above 25 % of the peak; the file is polyphonic when most of those frames hold at least 2 distinct F0s that are not integer multiples of each other (add this as a third condition of needsReanalysis). Set referenceF0 to the median over those frames of the lowest detected F0; fall back to medianF0 when nothing is found. Do not use MultiPitchDetector there. Check that the monophonic samples named in the design notes sect. 8 stay in pass 1.

**Failing test.** TEST_CASE "SampleAnalyzer: a chord is analysed relative to its lowest note", plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: write 2 s WAVs of C4-E4-G4, C4-Eb4-G4, A2-E3-A3-C4-E4 and E2-B2-E3 (each note 1/h harmonics to 20 kHz, equal RMS 0.07, phase 0.7 h^2); assert that the f0 of the middle frame is within 50 cents of the lowest note and that getFrame(20).f0Confidence == 1.0f with constant f0 (pass 2 ran). Today C minor gives 43.6 Hz. Add a single A3 tone that must stay in pass 1 with f0 = 220 Hz within 5 cents.

**Sources.** Klapuri, Multiple Fundamental Frequency Estimation by Summing Harmonic Amplitudes, ISMIR 2006, Sect. 2.1 Eq. 2, Sect. 2.2 Eq. 3-4, Sect. 2.3 Eq. 7, Sect. 2.4 steps 1-5 and Eq. 8, Sect. 3 (parameter values); full text read

**Verification.** Round 1, confirmed: plugins/innexus/src/dsp/sample_analyzer.cpp:452-499 decides on F0 IQR and noisiness only, and the noisiness test is switched off when the median F0 is below about 172 Hz, which is exactly where YIN's common subharmonic of a chord falls; line 533 then takes estimates[0] of MultiPitchDetector as the reference. I built an independent probe on the real SampleAnalyzer (8 chords x 3 timbres, 2 s, 44.1 kHz): pass 2 ran for only 10 of 24, and 23 of 24 chords got a median f0 more than 50 cents from the lowest note, for example C minor 43.6 Hz (-3103 cents, pass 1), A minor 55.0 Hz (-1201, pass 1), G major 595.4 Hz (+1924, pass 2), while single A3, C4 and E2 tones were right within 1 cent. The audit's own accuracy probe agrees: S8_triad on 220 Hz reads 55.11 Hz offline (audit_accuracy-A_analysis.csv). Nothing downstream corrects it: partials are stored relative to f0 and the bank and the modal resonator play them at targetPitch / f0 (processor.cpp:2456-2466, processor_midi.cpp:257), so the key played is off by 1 to 2.6 octaves in 18 of 24. It is a known open limitation (docs/polyphonic-f0-design-notes-2026-07.md 3.2 and 4.1, CHANGELOG.md:196), not a ruling that it is intended, and CHANGELOG.md:254 and docs/index.html:74 advertise chord analysis; the error is mostly a constant transposition within one file, so it stays high and not critical. I did not re-read Klapuri 2006 or rerun the prototype estimator; the defect does not depend on them.

#### INX-033 — A chord on the sidechain turns into noise: the live residual removes the partials of the strongest note only

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-residual | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:631-636`

**Problem.** runPolyphonicAnalysis() splits the tracked partials over the detected notes, sets latestFrame_ to the strongest note (sources[0]) and passes that one frame to SpectralCoringEstimator. Every bin more than 3 bins away from that note's partials is counted as noise, so all partials of the other notes go into the residual. In the published method the residual is the input minus the whole deterministic part, which is the sum over all trajectories. The tracker holds the partials of all notes at that point (local copy `partials`, count `numTracked`), but they are not used. Analysis mode is Auto and nothing in the plugin changes it, so this path runs for every chord.

**Consequence.** In sidechain mode a clean two- or three-note chord is resynthesised as one note plus loud broadband noise shaped like the other notes. With a fifth, Auto switches between the two paths from hop to hop, so the noise flutters on and off. A Residual exciter drives the physical model with the same false noise.

**Evidence.** Code: `latestFrame_ = latestPolyFrame_.sources[0];` then `latestResidualFrame_ = coringEstimator_.estimateResidual(shortSpectrum_, latestFrame_);`. Measured with LiveAnalysisPipeline at 44.1 kHz on noise-free notes (8 harmonics, .1/k), residual energy relative to the energy of the whole input spectrum: C5+G5 Mono path -41.7 dB, Poly -6.0 dB, Auto -6.3 dB (98 of 218 frames on the poly path); C5 E5 G5 Auto -8.3 dB (Mono -28.4); C4 G4 Auto -7.2 dB (Mono -30.2); C4 E4 G4 Auto -7.2 dB (Mono -16.9). Rendered through ResidualSynthesizer at Residual Level 1.0, C5+G5 in Auto: noise 8.9 dB above the input, hop levels between -34.2 and +14.2 dB; single C5: -24.9 dB. About 25 dB of the absolute render level belongs to the separate sum / mean finding on the coring estimator; the 35 dB between the Mono and the Poly path does not.

**Suggested fix.** plugins/innexus/src/dsp/live_analysis_pipeline.cpp, runPolyphonicAnalysis(), last block: before the estimateResidual call build `Krate::DSP::HarmonicFrame allPartials{}; allPartials.partials = partials; allPartials.numPartials = numTracked;` (the local copy from step 4 and its count) and call `coringEstimator_.estimateResidual(shortSpectrum_, allPartials)` instead of passing latestFrame_. The estimator reads only Partial::frequency and numPartials. Nothing allocates. Keep latestFrame_ as it is. Prototyped with no other change: C5+G5 Poly -35.1 dB, Auto -38.4 dB; C5 E5 G5 -28.7 dB; C4 G4 -30.9 dB; C4 E4 G4 -31.0 dB; single C5 in Auto unchanged at -39.5 dB. Independent of the fix for the estimator's sum / mean scale, and can be combined with it.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: a clean chord leaves no residual in Poly and Auto mode", "[innexus][live][residual]") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: 3 s at 44.1 kHz of 523.25 Hz + 783.99 Hz, each with 8 harmonics of amplitude .1/k and no noise, pushed in blocks of 512, LatencyMode::LowLatency, once with AnalysisMode::Poly and once with Auto. From frame 40 on average totalEnergy^2 of consumeResidualFrame(). Reference: the same input through an STFT (1024, 512, BlackmanHarris) and a SpectralCoringEstimator with an empty HarmonicFrame, averaged the same way. Assert residual / reference is below -20 dB in both modes (today -6.0 and -6.3 dB; -35.1 and -38.4 dB with the fix), and that at least one frame had isPolyphonicActive() true.

**Sources.** Xavier Serra and Julius Smith, Spectral Modeling Synthesis: A Sound Analysis/Synthesis System Based on a Deterministic plus Stochastic Decomposition, Computer Music Journal 14(4), 1990, p. 19-20 Deterministic Synthesis (d_l(m) is the sum over all R_l trajectories present at the frame) and p. 21 Computation of the Spectral Residuals (|E_l(k)| = ||X_l(k)| - |D_l(k)||). Pages read in the scan.

**Verification.** Round 1, confirmed: live_analysis_pipeline.cpp:626 sets latestFrame_ to sources[0] and :634 passes only that frame to estimateResidual, whose loop (spectral_coring_estimator.h:76ff) counts every bin 3 or more bins from that frame's partials as residual; the full tracked list (`partials`, numTracked) is in scope and unused, and the comment 'based on primary source' gives no reason for it. Nothing in plugins/innexus/src calls setAnalysisMode, so Auto (live_analysis_pipeline.h:279) always runs, and processor.cpp:816 and :1396 send this residual to the voices while the other notes are not resynthesised (currentLivePolyFrame_ is only read for the display, processor_messages.cpp:115). My own probe at 44.1 kHz (own phases, Low Latency, Auto) gives residual / input spectrum energy of -8.9 dB for C5+G5 (74 of 217 frames poly, 20 path switches), -9.3 dB for C5 E5 G5, -8.2 dB for C4 G4 and -7.8 dB for C4 E4 G4; with the suggested fix -31.4, -29.1, -27.6 and -26.6 dB, and single C5 stays at -39.5 dB. Through ResidualSynthesizer the false noise is 6 to 7 dB above the input at Residual Level 1.0 and still only 3 to 4.5 dB below it at the default 0.3 (processor.h:622), part of that absolute level being the separate sum / mean finding. Limits: 'every chord' is too strong, because in High Precision some chords stay on or flip to the mono path (C3 G3: 0 of 217 poly frames, -8.9 dB with and without this fix), which has the same noise from its own sieve and is not cured here.

#### INX-035 — The natural fade after the input stops starts with a level drop of 7 to 26 dB in one hop

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:2451-2456`

**Problem.** While the spectral decay runs, broadcastFrameToVoices passes skipNormalization = true. HarmonicOscillatorBank::loadFrame then skips not only the update of the normalization gain but also its application, so the partials fall from the normalized level (RMS 0.5) to their raw analysis amplitudes in one load. The fade starts from the wrong level, and the lower the sidechain level, the bigger the drop.

**Consequence.** When the sidechain source stops under a held note the sound drops abruptly and a quiet tail follows, instead of the fade from the sounding level. With a -20 dBFS source the tail is 21 dB down from its first hop.

**Evidence.** Code: `v.oscillatorBank.loadFrame(v.morphedFrame, targetPitch, decaying);` and in dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:327-349 `if (!skipNormalization) { ... targetAmplitude_[i] *= normGainSmoothed_; }` with no other branch. Measured output RMS per 11.6 ms block, steady then after the input stops: scale 0.5: -17.1 -> -24.2 dB; scale 0.1: -17.1 -> -38.1 dB; scale 0.02: -25.3 -> -51.4 dB, each within two to four blocks; after that the fade itself is smooth.

**Suggested fix.** dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h: add a way to hold the gain without changing skipNormalization, which profundum_core.h:899 uses at unity gain. For example `void holdNormalizationOnNextLoad() noexcept` setting a bool that loadFrame reads and clears: when set, loadFrame skips the targetNormGain computation and the smoothing step but still runs `targetAmplitude_[i] *= normGainSmoothed_`. Then in Processor::broadcastFrameToVoices (plugins/innexus/src/processor/processor.cpp) replace the third argument: when `decaying`, call v.oscillatorBank.holdNormalizationOnNextLoad() and loadFrame(v.morphedFrame, targetPitch). Do not alter the meaning of skipNormalization = true.

**Failing test.** TEST_CASE("Sidechain signal end: the fade starts at the sounding level", "[sidechain][signal-end]") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: sidechain mode, 12-partial 220 Hz tone at scale 0.06 for 1 s, note held for the last 0.5 s, then zeros. Assert that the output RMS of blocks 4 to 8 after the stop is no more than 6 dB below the RMS of the last 8 blocks with input. Today it is about 21 dB below.

**Also reported as.** frame-pipeline: The fade after the sidechain stops starts with a level drop of up to 16 dB. While the spectral decay runs, broadcastFrameToVoices calls loadFrame with skipNormalization = true. That skips the whole block, including `targetAmplitude_[i] *= normGainSmoothed_`, so the held frame is loaded at its raw analysis amplitudes instead of at the level it was sounding at. Fix proposed there: harmonic_oscillator_bank.h, loadFrame: add an else branch to `if (!skipNormalization)` that multiplies targetAmplitude_[0..numPartials) by the held normGainSmoothed_ without updating it. Profundum (profundum_core.h:899) and Membrum (mode_inject.h:152) also pass skipNormalization = true; they never load normalised, so their gain stays at its initial 1.0 and their output does not change (confirm with their tests). The decay then starts at the sounding level and the gain does not fight it. Also scale SpectralDecayEnvelope's end test, which zeroes the frame at a raw 1e-4, or confirm that the last step (1e-4 * gain, at most -54 dBFS) is inaudible.

**Verification.** Round 1, confirmed: When a gated or low-confidence live frame arrives, processor.cpp:1409-1431 restores the raw lastGoodFrame, activates the decay, steps it once and broadcasts it; broadcastFrameToVoices (processor.cpp:2453-2456) then passes skipNormalization = true, and harmonic_oscillator_bank.h:327-349 has the multiplication by normGainSmoothed_ inside the skipped block with no else branch, so the partials go from the normalised level to the raw analysis level in one load, smoothed only by the 2 ms amplitude one-pole (line 87). The live amplitudes are true sinusoid amplitudes (live_analysis_pipeline.cpp:80-82), so the lost gain is min(0.5 / RMS, 20) (lines 97-100, 337): by my arithmetic 0 dB at -6 dBFS RMS, 6 dB at -12, 14 dB at -20, 24 dB at -30, and 26 dB at the cap. The hunter's drops of 7 and 21 dB at scales 0.5 and 0.1 differ by the 14 dB this predicts; I did not re-run that measurement (no probe for it is stored in specs/innexus-audit/probes, and a hook blocks builds here), and the remaining few dB are probably the last good frame being analysed from a partly empty window. The comments at harmonic_oscillator_bank.h:319-325 and processor.cpp:2451 and commit 1baafb7c document only that the gain must not be recomputed during the decay, not that the applied gain should be dropped, and the signal-end test I read does not expose it because its 0.8 sine needs a gain of about 0.9. It happens with default processing whenever a sidechain source below about -12 dBFS RMS stops under a held note, which largely defeats the intended 0.6 s fade; a hot source is hardly affected.

#### INX-036 — Switching to Sample mode after a sidechain fade leaves sample playback about 26 dB too quiet

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:2451-2456`

**Problem.** voice_.spectralDecay is never deactivated by an Input Source switch, by the sample-mode recovery (lines 1627-1633 clear only isFrozen) or by a note-on (initVoiceForNoteOn clears isFrozen only). broadcastFrameToVoices reads only spectralDecay.isActive() && !isFullyDecayed(), so every sample frame is loaded with skipNormalization = true. The envelope does not step in sample mode, nor once no voice sounds, so it never reaches fullyDecayed and the state has no time limit.

**Consequence.** Stop the transport while a sidechain note rings (input and note end together), switch Input Source to Sample: every note is far too quiet until the plugin is re-activated or the sidechain recovers. The same flag makes a memory recall during the fade play unnormalized.

**Evidence.** Code: `const bool decaying = voice_.spectralDecay.isActive() && !voice_.spectralDecay.isFullyDecayed();` with no test of the input source. Measured with a 10 s WAV (220 Hz, scale 0.05) loaded: sidechain note, note-off together with the input stop, 60 s idle, switch to Sample, new note: -70.0 rising to -45.1 dB. Reference with the note released before the input stopped: -44.1 rising to -19.2 dB. Difference 26 dB over the whole note. Switching during the fade with the note held: -53.6 to -48.4 dB against -37.0 to -23.3 dB, and the next note is as quiet.

**Suggested fix.** plugins/innexus/src/processor/processor.cpp: (1) in Processor::onParamsDelivered, in the `currentSource != previousInputSource_` branch, call voice_.spectralDecay.deactivate() and set voice_.isFrozen = false; (2) in broadcastFrameToVoices make `decaying` also require `voice_.isFrozen && !manualFreezeActive_` and sidechain mode (inputSource_ > 0.5f), so a stale envelope can never change another path's loads; (3) in initVoiceForNoteOn (processor_midi.cpp), next to `voice.isFrozen = false;`, call voice.spectralDecay.deactivate().

**Failing test.** TEST_CASE("Input Source: sample playback after a sidechain fade has its normal level", "[sidechain][source-switch]") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: inject a small SampleAnalysis (several voiced frames with partial amplitudes near 0.03) the way the other integration tests do. Instance A: sidechain tone 0.5 s with a note held, then zeros for 0.3 s with the note released at the start of the zeros, switch kInputSourceId to 0, 0.5 s idle, note-on, 1 s. Instance B: the same without any sidechain use. Assert that the RMS of the last 0.5 s of A is within 1 dB of B. Today A is about 26 dB lower.

**Also reported as.** frame-pipeline: Switching from sidechain to sample during the fade leaves the output about 25 dB quieter. broadcastFrameToVoices skips the level normalisation whenever voice_.spectralDecay is active, whatever supplies the frame. Only the sidechain path steps or ends the decay, so after a switch to Sample mode (or a manual freeze or recall) during the fade it stays active, and every later frame is loaded raw. A new note does not clear it either. Fix proposed there: processor.cpp: deactivate voice_.spectralDecay (and clear voice_.isFrozen) in onParamsDelivered when the source changes, when manual freeze or recall engages, and in initVoiceForNoteOn; also deactivate it where the sample loop clears isFrozen.

**Verification.** Round 1, confirmed: Traced: spectralDecay.deactivate() is called only in setActive (processor.cpp:217) and in the sidechain recovery, there only inside `if (voice_.isFrozen)` (:1384-1387); the source switch (:566-574), the sample recovery (:1627-1633), InnexusVoice::reset (innexus_voice.h:245) and note-on (processor_midi.cpp:172) leave it active, and its step (:1439-1442) needs sidechain mode, isFrozen and a render that did not return early at :1078-1095 for lack of a sounding voice. So a note that ends within the roughly 5.5 s fade leaves the flag set with no time limit, and broadcastFrameToVoices (:2453-2456) then loads every sample frame (:1652) with skipNormalization. The size follows from harmonic_oscillator_bank.h:327-348: the lost gain is min(0.5 / frame RMS, 20), so 26 dB is the cap, reached by quiet files such as the finding's 0.05-scale WAV; by the same formula a frame RMS of 0.1 loses about 14 dB and 0.2 about 8 dB, still clearly audible. The finding understates the reach: because note-on clears isFrozen, a confident and loud enough live frame at :1382 skips the deactivate, so by the code a new sidechain note played after the input has returned is also loaded raw until another freeze and recovery. Levels here are derived from the code; the finding's dB readings were not re-measured (a repository hook blocked building), and no comment or doc seen describes this as intended.

#### INX-037 — One live analysis hop costs 3.4 ms on average in a single process() call, more than a 64 or 128 sample buffer lasts

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `dsp/include/krate/dsp/processors/multi_pitch_detector.h:190-219`

**Problem.** The whole frame analysis runs in the slice that completes the hop, and most of it is MultiPitchDetector::computeSalience: for each of about 270 F0 candidates and 20 harmonics it scans every peak (up to 96), and repeats that for each of up to 8 detected voices although the peak frequencies never change inside one detect() call. In Auto mode detect() runs twice per hop when the frame takes the polyphonic path (once in runAnalysis, once in runPolyphonicAnalysis).

**Consequence.** In sidechain mode at small buffers the audio thread misses its deadline about every 11.6 ms: crackling whenever the input has a low fundamental or many partials. The average load looks acceptable, which hides it; the existing SC-003 budget case feeds a single 440 Hz sine in 512-sample blocks.

**Evidence.** Release build, Xeon 2.1 GHz, 64-sample blocks at 44.1 kHz (budget 1451 us): blocks without a hop take about 35 us; the slowest eighth, the blocks with a hop, take 3408 us on average for a 110 Hz 12-partial tone (516 of 4134 calls over budget) and 1177 us for 220 Hz. With 32-sample blocks p95 is 3519 us against 726 us. MultiPitchDetector::detect alone: 126 us for 12 peaks, 1707 us for 48, 3245 us for 96. Callgrind on the 110 Hz case: PartialTracker::matchTracks is 25 % of the pipeline's instructions, YIN 0.3 %; the salience scan, inlined in runAnalysis and runPolyphonicAnalysis, is most of the rest. Code: `for (int p = 0; p < numPeaks; ++p) { float dist = std::abs(freqs[p] - harmonicFreq); ...` inside the candidate and harmonic loops.

**Suggested fix.** dsp/include/krate/dsp/processors/multi_pitch_detector.h: in detect(), before the voice loop, compute once for every candidate c and harmonic h the index of the matched peak (the nearest within kHarmonicMatchTolerance, the lowest index on a tie, -1 for none) into a member array std::array<std::array<std::int16_t, kNumHarmonics>, kMaxCandidates>. Find it with a binary search in a frequency-sorted index of the peaks, not a full scan. computeSalience then only sums harmonicWeights_[h] * amps[index], once per voice pass. Results stay bit-identical because only the amplitudes change between passes. This removes the peak scan from all passes after the first and makes the first logarithmic in the peak count.

**Failing test.** TEST_CASE("MultiPitchDetector: detect stays within the live hop budget at 96 peaks", "[processors][multi-pitch][performance]") in dsp/tests/unit/processors/multi_pitch_detector_tests.cpp: prepare(1024, 44100), 96 seeded random peaks (60 to 18060 Hz), median of 200 detect() calls below 300 us; today 3245 us. Add a per-push case in the same file that keeps a brute-force copy of today's detect() in the test and asserts, for 200 seeded peak sets of 1 to 96 peaks, equal numDetected, frequencies and confidences, so the speed-up cannot change a result.

**Verification.** Round 1, confirmed: The brute-force scan is real (multi_pitch_detector.h:190-219, rerun per voice at :142-144), the whole frame analysis runs inside pushSamples on the audio thread (live_analysis_pipeline.cpp:336-350, called from processor.cpp:665-669), and Auto, the pipeline default (live_analysis_pipeline.h:279), runs detect() at :462 and again at :585 when the frame goes polyphonic; nothing spreads or caps the work. My own -O3 build of the pipeline, 64-sample pushes at 44.1 kHz on the same class of 2.1 GHz Xeon VM (4 cores, load average about 3.8, so somewhat inflated), gave a mean per hop in Auto / low latency of 3.6 ms for 110 Hz x 12 partials, 4.6 ms for a three-note chord, 5.6 ms for white noise, but 1.2 ms for 220 Hz x 12; detect() alone had a median of 195, 1761 and 3965 us for 12, 48 and 96 random peaks. In Mono mode the 110 Hz case costs 1.2 ms, so most of the excess comes from the multi-pitch path. Correction: the overrun of a 128-sample buffer (2.9 ms) holds on this CPU for low notes, chords and noise, not for every input, and no desktop CPU was measured, so there the misses may be limited to buffers of about 64 samples and below. The archived spec 117 SC-003 (spec.md:145) sets 5 % of a modern desktop core but measures only a 440 Hz sine averaged over 512-sample blocks; 3.6 to 4.6 ms per 11.6 ms hop is 31 to 39 % of a core here, and no guard or documented decision accepts that.

#### INX-040 — Master Gain display reads 6 dB higher than the gain applied

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `plugins/innexus/src/controller/controller_param_display.cpp:162-175`

**Problem.** formatGainAsDb shows 20*log10(norm*2), but the DSP multiplies the output by the normalized value itself (range 0..1).

**Consequence.** The editor shows +6.0 dB at unity gain and +4.1 dB at the registered default 0.8, which actually attenuates by 1.9 dB.

**Evidence.** display: `float gain = static_cast<float>(norm) * 2.0f;` ; DSP processor.cpp:1591 `masterGainSmoother_.setTarget(masterGain_.load(...))`, 2166 `sampleL *= gain;`. Registered default 0.8 (controller.cpp:257) while processor.h:615 and component_state.h:64 default to 1.0.

**Suggested fix.** controller_param_display.cpp formatGainAsDb: use gain = static_cast<float>(norm) (do not change the DSP, saved states depend on it). controller.cpp:257: register default 1.0 to match processor and state; set default-value="1.0" at editor.uidesc:206. Update any test asserting the old strings.

**Failing test.** TEST_CASE "Innexus_MasterGainDisplay_MatchesAppliedGain", plugins/innexus/tests/unit/vst/: getParamStringByValue(kMasterGainId, 1.0) == "0.0 dB", 0.5 == "-6.0 dB"; getParameterObject(kMasterGainId)->getInfo().defaultNormalizedValue == 1.0.

**Verification.** Round 1, confirmed: controller_param_display.cpp:147-157 formats 20*log10(norm*2), and getParamStringByValue routes kMasterGainId there (:178-180), while processor_params.cpp:74 stores the raw normalized value, processor.cpp:1591 makes it the smoother target and :2165-2167 multiplies the output by it; no factor 2 follows, only the soft limiter. So the knob's value text (CParamDisplay, editor.uidesc:208) and the host's text read a constant 6.02 dB too high at every setting: '+6.0 dB' is unity and '0.0 dB' (0.5) attenuates by 6 dB. The default mismatch is also real: controller.cpp:257 and editor.uidesc:206 use 0.8, processor.h:615 and component_state.h:64 use 1.0, so a reset to default lowers a fresh instance by 1.9 dB. I found no comment or Innexus spec text that documents the offset as intended; test_physical_model_output_levels.cpp:290 even calls 0.5 'unity', which the DSP does not do. The audio itself is not affected and relative dB steps read correctly, so this is a display defect, but it is visible in every session.

#### INX-042 — Repeating a key on the waveguide string gives no new pluck: with the default Residual exciter the second note is silent

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:163-334`

**Problem.** isRetrigger is true whenever the voice is still active on the same key, and that includes a voice in release. WaveguideString::noteOn, the only code that plucks the string, is skipped on a retrigger. A released voice stays active until releaseGain < 1e-6, about 13.8 time constants: 1.4 s at the default 100 ms release. Impact and Bow still excite the string, but the Residual exciter has no note-on event.

**Consequence.** With Waveguide and the default Residual exciter, a repeated key loses its attack, and the string stays silent for as long as the repeats come closer than about 1.4 s. Mono and poly both fail. With Impact or Bow the repeats are about half the level of the first note.

**Evidence.** `const bool isRetrigger = voice.active && voice.midiNote == noteNumber;` and `if (resonanceType == 1 && !isRetrigger)`. Measured: key 57 held 0.25 s and released 0.25 s, four times, default decay, source with zero residual: peaks 0.794 / 0.00045 / 0.00000 / 0.00000 (Residual), 0.789 / 0.371 / 0.349 / 0.341 (Impact), 0.792 / 0.446 / 0.446 / 0.444 (Bow). The 4-voice mode gives the same numbers.

**Suggested fix.** processor_midi.cpp, initVoiceForNoteOn: call waveguideString.noteOn(targetPitch, velocity) for every note-on with resonanceType == 1 when the exciter is Residual, and when the voice was in release (read voice.inRelease || voice.inAdsrRelease before they are cleared at the top). Keep the skip only for a held voice re-struck by Impact or Bow. noteOn clears the loop, so add the short physical fade described in the finding on cut resonator tails.

**Failing test.** TEST_CASE("Innexus_WaveguideString_RepeatedKeyPlucksAgain") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp: Waveguide, Residual exciter, mix 1, harmonics 0; play key 57 four times (0.25 s on, 0.25 s off) through Processor::process. Assert that the peak of the first 4000 samples of hits 2-4 is at least 0.5 x hit 1. Today 0.00045 / 0 / 0 against 0.794.

**Verification.** Round 1, confirmed: processor_midi.cpp:163 sets isRetrigger for any active voice on the same key, release included, and processor_midi.cpp:329-335 is the only call that plucks the string; a released voice stays active until releaseGain < 1e-6 (processor.cpp:2115-2125), and the poly allocator returns the same voice for a releasing note (voice_allocator.h:239-242). It is not a decision for the string: the preserve-state rule (FR-032) concerns the modal bank, which relies on an exciter re-trigger, while the waveguide spec (specs/_archive_/129-waveguide-string-resonance/spec.md:13) asks for a noise burst on each note-on. I re-measured through Processor::process (mono, Waveguide, mix 1, harmonic level 0, release 100 ms, key 57): Residual exciter peaks 0.794 / 0.00045 / 0.00000 at a 0.25 s gap, silent at 0.75 s, and normal again (0.791) at 1.5 s; Impact repeats 0.37 / 0.35 and Bow 0.45 peak (Bow rms is only about 0.6 dB lower). A source with a real residual does not rescue it: with residual energy 0.05 in every band the repeats peak at 0.003, about -48 dB. Limits: Waveguide and a mix above 0 are not the defaults, the oscillator bank still sounds when the harmonic level is up, and the factory waveguide presets use Impact or Bow, where the loss is at most about 7 dB of peak on the string part.

#### INX-044 — Pitch bend and per-note tuning never reach the waveguide string

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:586-608`

**Problem.** handlePitchBend changes only the oscillator bank. The modal bank follows at the next frame broadcast, but neither place touches the string, although WaveguideString::retune() exists for this. Tuning note expression has the same gap. No Innexus code calls retune() or setFrequency() on the string.

**Consequence.** On a bend, glide or MPE slide, the harmonics and the modal resonator move and the string stays on its old pitch, so the two paths clash for the rest of the note.

**Evidence.** `voice.oscillatorBank.setTargetPitch(targetPitch);` is the only retune in handlePitchBend; grep for waveguideString finds prepare, silence, the setters, noteOn, process and the getters only. Measured: key 57 on a 220 Hz source, full bend up after 0.29 s: Modal 220.5 -> 441.0 Hz, Waveguide 219.4 -> 219.4 Hz.

**Suggested fix.** processor.cpp, broadcastFrameToVoices: after modalResonator.updateModes add `if (v.activeResonanceType_ == 1 || v.crossfadeActive) v.waveguideString.retune(targetPitch);`, skipped while targetPitch is unchanged for that voice. processor_midi.cpp, handlePitchBend: make the same call after setTargetPitch, so a bend also works when no frame is broadcast. Do it after the fix that tunes noteOn to targetPitch.

**Failing test.** TEST_CASE("Innexus_WaveguideString_FollowsPitchBend") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp: Waveguide + Impact, source F0 220 Hz, key 57, decay 2.7 s; after 12800 samples call onPitchBend(1.0f) (+12 semitones). Assert that the autocorrelation pitch from 4000 samples later is within 2 % of 440 Hz. Today it reads 219.4 Hz.

**Verification.** Round 1, confirmed: handlePitchBend (processor_midi.cpp:586-608) passes the bent pitch only to oscillatorBank.setTargetPitch; onNoteExpression kTuningTypeID (:72-75) only stores expressionTuning; broadcastFrameToVoices (processor.cpp:2445-2478) applies bend + tuning to the oscillator bank and to modalResonator.updateModes, never to the string. The only pitch-setting call on waveguideString in plugins/innexus/src is noteOn at processor_midi.cpp:334 (new notes only, and from the frame's source F0, not the key), so the loop length is fixed for the whole note although WaveguideString::retune() (waveguide_string.h:1095) exists for a ringing loop. It is not a documented decision: specs/Innexus-physical-modelling-roadmap.md:1066-1073 asks for the delay length to follow pitch bend and vibrato, and the modal path does follow. The string is summed with the harmonics at processor.cpp:2046-2050, so a full bend (+/-12 semitones, processor.h:809) puts them up to 1200 cents apart, more with tuning expression. It needs Resonance Type = Waveguide and physical mix > 0 (default is Modal), which six factory presets set (tools/innexus_preset_generator.cpp, mix 0.4-0.7). The finding's 219.4 Hz bend reading has no saved probe in specs/innexus-audit/probes and I did not re-measure it; the code trace alone gives the same result.

#### INX-045 — MB-017: the Impact exciter drives the unnormalised modal bank into its soft-clip rail, so a struck note is a square wave at 0.707 x velocity

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:254-292`

**Problem.** The modal bank's input gains are the raw partial amplitudes, and its output goes through softClip(x / 0.707) * 0.707. Membrum measures each strike and sets setOutputGain so the bank stays under the rail. Innexus never calls setOutputGain or setOutputSoftClipThreshold, so an ordinary impact is many times over the threshold.

**Consequence.** With Modal + Impact the output is a flat-topped clipped tone for the first 100 ms or longer, at almost any source level. Hardness, mass, brightness and position barely change it, and velocity changes only the level.

**Evidence.** modal_resonator_bank.h: `float gain_k = amp;` and applyOutputStage `modeSum = softClip(modeSum / t) * t;`; grep finds no setOutputGain in plugins/innexus/src. Measured with the default material, key 48, partials a / n: a = 0.5: peak / velocity 0.7070 and crest 1.01 at velocity 0.8 (1.02 at 0.3); a = 0.25: 1.02; a = 0.1: 1.07; even a = 0.03 reaches 0.686. (Bow defaults stay below the rail: peak 0.8485 at velocity 0.8 is 0.637 before kBowedOutputLevel 1.6655.)

**Suggested fix.** processor_midi.cpp, initVoiceForNoteOn, after setModes / updateModes: for the Impact exciter set a per-note output gain that brings the expected strike peak to about 0.35, e.g. `voice.modalResonator.setOutputGain(kImpactHeadroom / std::max(voice.modalResonator.getInputGainSum(), eps))`, with kImpactHeadroom calibrated by one render. Set the gain back to 1.0f for Residual and Bow. The gain must not change on a held retrigger. This changes the level and tone of presets that use Impact, so it needs a user ruling before the build.

**Failing test.** TEST_CASE("Innexus_ModalImpact_StaysUnderTheClipRail") in plugins/innexus/tests/integration/test_physical_model_output_levels.cpp: Modal + Impact, default material, mix 1, harmonics 0, source partials a / n for a in {0.1, 0.25, 0.5}, key 48, velocity 0.8. Assert crest factor (peak / rms over samples 500-4410) > 1.4 and peak < 0.6 x velocity. Today the crest is 1.01-1.07 and the peak 0.707 x velocity.

**Verification.** Round 1, confirmed: processor_midi.cpp:254-292 feeds raw partial amplitudes to setModes, modal_resonator_bank.h:1768 uses them as gains, and applyOutputStage (1851-1858) clips at 0.707; no Innexus code sets the bank's output gain or threshold, and processor.cpp:2034 uses that output directly. An own render of the two real DSP classes with the voice's settings (key 48, partials a/n, velocity 0.8, decay 0.5 s) gives an unclipped peak of 15.3 for a = 0.25 and 3.1 for a = 0.05, against clipped peaks of 0.707 with crest 1.02 and 1.10; the power centroid rises from 249 to 622 Hz at a = 0.25. Nothing found documents this as intended: specs/Innexus-physical-modelling-roadmap.md:222 calls the clipper a last resort that balanced presets never hit, and the header comment at 193-200 only keeps the old default; tools/innexus_preset_generator.cpp has many Impact presets on the default Modal resonator (from line 480). The finding overstates the reach: the clip fades with pitch (a = 0.25: crest 1.17 at key 60, 1.85 at key 64, practically no clipping from key 72), and a = 0.01 is only lightly clipped. Its claim that the controls barely matter is also too strong: Mass 0 raises the crest to 1.69, and audit_audibility-results.txt:171 measures 4.1 dB and 42 % centroid change for Mass.

#### INX-046 — A new note cuts the ringing resonator to zero in one sample: loud click in mono play and on a stolen poly voice

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:254-334`

**Problem.** When a note takes over a sounding voice, only the oscillator bank gets the anti-click crossfade (beginHarmonicTransition). setModes() zeroes the modal states and WaveguideString::noteOn() resets its delay line at once, with no fade for the physical path. antiClickSamplesRemaining is counted down but applied to nothing.

**Consequence.** With Physical Model Mix above 0, every legato or overlapping note in the default Mono mode clicks with a step as large as the ringing resonator's current value.

**Evidence.** processor.cpp: `if (v.antiClickSamplesRemaining > 0) v.antiClickSamplesRemaining--;` and no other use in the voice loop; setModes: `std::memset(sinState_, 0, sizeof(sinState_));`. Measured, key 45 then 52, velocity 0.8, harmonics at the default level, decay 5 s, source partials 0.05 / n: worst step at the new note 0.566 (Modal; largest normal step 0.056) and 0.356 (Waveguide; normal 0.126).

**Suggested fix.** innexus_voice.h: add float lastPhysical_ (the last physicalSample after the body), physicalFade_ and physicalFadeStep_. In initVoiceForNoteOn, when the voice was active and its resonator is about to be cleared, set physicalFade_ = lastPhysical_ x old velocityGain / new velocityGain, and the step for a linear fade over antiClickLengthSamples. In Processor::render add the fading value to physicalSample after bodyResonance.process. Clear the members in InnexusVoice::reset and when a voice ends.

**Failing test.** TEST_CASE("Innexus_PhysicalPath_NewNoteDoesNotClick") in plugins/innexus/tests/integration/transition_crossfade_tests.cpp: Mono, Impact, mix 1, decay 5 s, source partials 0.05 / n, for Modal and Waveguide; key 45, then key 52 after 6400 + 64k samples (k = 0..7). Assert that the step |out[m] - out[m-1]| at the new note's first sample is < 1.5 x the largest step of the 2000 samples before it. Today 0.566 against 0.056 (Modal).

**Verification.** Round 1, confirmed: A different key on a sounding Mono voice runs initVoiceForNoteOn with isRetrigger false (processor_midi.cpp:156, 275-281, 326-332): setModes memsets the modal states (modal_resonator_bank.h:422) and WaveguideString::noteOn resets both delay lines. beginHarmonicTransition copies only the oscillator bank (innexus_voice.h:217-222), physicalSample goes straight to the mixer (processor.cpp:2031-2051), and antiClickSamplesRemaining is only decremented (2056-2057), so nothing fades the old ring. The separate audit_accuracy C3 probe agrees for Modal at mix 1: Modal + Impact legato has an HF click peak of -14.9 dBFS against -34.5 dBFS for the same exciter from silence, and Modal + Bow -13.0 against -69.6 dBFS. The finding is overstated in three places: Modal + Residual shows no click in that probe (-50.1 dBFS, 0.7 dB under the background), a stolen poly Modal + Impact or Bow voice is only 0.5-0.7 dB over the background, and for Waveguide the new pluck from silence is already as strong (-1.4 against -2.7 dBFS), so the probe cannot separate the cut there. The hunter's 0.566 and 0.356 steps were not re-measured. Physical Model Mix defaults to 0 (processor.h:697), but mono legato with Impact or Bow into the modal bank is ordinary use of the physical path, so high stands.

#### INX-047 — A modal resonance is killed in one sample when its analysed partial drops below the gate: the ring ends with the source instead of decaying

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:2466-2478`

**Problem.** broadcastFrameToVoices passes each frame's amplitudes to updateModes. A partial below 1e-4, or beyond the frame's numPartials, gets radius 0 and decay 1. Innexus runs the bank with setDynamicsEnabled(false), so there is no smoothing and the mode's state is zero on the next sample. HarmonicModelBuilder sets partials to exactly 0 under its relative gate or minimum age, so this happens often in real frames.

**Consequence.** The comment 'modes ring through transitions' does not hold. Whenever a tracked partial drops out, its resonance stops with a click. When a percussive or decaying sample runs out, the whole resonator stops dead, whatever Resonance Decay says.

**Evidence.** modal_resonator_bank.h: `if (amp < kAmplitudeThresholdLinear) { ... radiusTarget_[k] = 0.0f; decayTarget_[k] = 1.0f;`; harmonic_model_builder.h: `if (frame.partials[i].amplitude < gateThreshold) { frame.partials[i].amplitude = 0.0f; }`. Measured, 8 quiet partials, decay 5 s, Impact: with partials 2-8 gated at frame 20 the largest step is 0.217 against 0.016 ungated, and the rms falls from 0.178 to 0.116; with all gated, the step is 0.222 and the rms goes from 0.178 to 0.00000 (0.167 ungated).

**Suggested fix.** Plugin-local, no change to the shared header. innexus_voice.h: add std::array<float, kMaxPartials> modeRatio{} and int modeCount = 0. initVoiceForNoteOn fills them on a new note (ratio = partial frequency / frame.f0 for amplitudes >= 1e-4, else 0). broadcastFrameToVoices updates modeRatio[k] while partial k is audible. For a k < modeCount that is inaudible or missing and has modeRatio[k] > 0, pass modeFreqs[k] = modeRatio[k] * targetPitch and modeAmps[k] = 1e-4f, the bank's activity threshold, so the mode keeps its pole and gets almost no new input. Pass numPartials = max(frame.numPartials, modeCount).

**Failing test.** TEST_CASE("Innexus_ModalRing_SurvivesAGatedPartial") in plugins/innexus/tests/integration/test_physical_model_output_levels.cpp: 8 partials of amplitude 0.005 that are 0 from frame 20 on; Modal + Impact, mix 1, harmonics 0, decay norm 1, brightness 1, key 48, velocity 1. Assert that the rms of samples 12000-13500 is > 0.8 x the rms of an ungated render, and that the largest step in 9500-12000 is < 2 x the largest in 4000-9000. Today the rms is 0 and the step 0.222 against 0.016.

**Verification.** Round 1, confirmed: processor.cpp:2466-2478 passes the frame amplitudes unguarded to updateModes; modal_resonator_bank.h:1705-1710 sets radius 0 / decay 1 below 1e-4 (and :1800-1805 beyond numPartials), and with setDynamicsEnabled(false) (innexus_voice.h:152, 185) the smoothing coefficient is 0, so the mode state is 0 on the next sample. That breaks the intent in processor.cpp:2459 and FR-019 of spec 127 (modes ring through transitions); FR-016 culling covers the amplitude threshold, not stopping a mode that already rings. I ran the real SampleAnalyzer on synthetic plucks followed by silence and drove the bank with its frames (decay 2 s, impulse, confidence gate emulated): the output goes from -9.2 dB to digital zero when the source ends, against -11.6 dB and a smooth decay when the modes are kept, so the confidence freeze at processor.cpp:1624 acts too late to protect the ring. The click per single partial dropout is overstated: with 21 to 46 dropouts per sample the largest boundary step was 1.0 to 1.1 x the local step, because a partial fades before the gate; the audible defect is the resonator stopping dead at the end of the source, in Modal mode with Physical Model Mix above its default 0. The suggested fix is incomplete: keeping the last frequency per slot did not save the ring after an abrupt cut in the same probe, possibly because tracker slots take other peaks in the last frames (not traced).

#### INX-050 — The offline residual is not a residual: the harmonic subtraction uses a phase that is 90 degrees and up to half a bin off

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/residual_analyzer.h:195`

**Problem.** resynthesizeHarmonics renders amp * sin(phi + omega n) from the first sample of the segment, with phi = Partial::phase. PartialTracker sets that phase to spectrum.getPhase(b), the FFT phase of the nearest integer bin. An FFT phase is a cosine phase (90 degrees from the sine used here) and, for a peak delta bins off the bin centre, carries pi * delta of window phase. Partials taken from the 4096-point window (F0 under 4 bins, 172 Hz) carry the phase of a segment that starts up to several hops earlier. The amplitude is also the model builder's smoothed value. So the subtraction does not cancel. The unit test passes because it writes sine phases into the frame by hand.

**Consequence.** Every tonal sample gets a residual about as strong as the sample itself, with the sample's own spectrum. ResidualSynthesizer plays it as broadband noise around each partial, so a clean tone is resynthesised with constant hiss, and the Residual Level knob controls a noisy copy of the tone instead of its noise. The physical-model path is excited by the same signal.

**Evidence.** Code: `output[n] += amp * std::sin(phi + omega * static_cast<float>(n));` and partial_tracker.h `const float phase = spectrum.getPhase(b);`. Measured through SampleAnalyzer, residual energy relative to the energy of the unsubtracted segment: sine 440 Hz -0.5 dB, 1000 Hz -1.3 dB, 3000.1 Hz +4.6 dB; 20 harmonics at 164.8 Hz +1.9 dB, 220 Hz -0.7 dB, 330 Hz +3.9 dB. A clean 220 Hz tone and the same tone with noise at .01 both read -0.7 dB. With the phase corrected (+ pi/2 - pi * delta) 220 Hz gives -10.2 dB; with amplitude and phase fitted to the segment itself 164.8 Hz gives -33.9 dB, 220 Hz -32.5 dB, 440 Hz -29.9 dB.

**Suggested fix.** dsp/include/krate/dsp/processors/residual_analyzer.h, analyzeFrame(): do not use Partial::phase or Partial::amplitude for the subtraction. Copy the segment into residualBuffer_, order the partials with amplitude > 0 by descending amplitude, and for each one project the current residualBuffer_ on its frequency with the Hann window: C = sum(window[n] * r[n] * exp(-j w n)), a = 2 |C| / sum(window), theta = arg C; then subtract a * cos(theta + w n) from residualBuffer_. This needs no phase convention, works for partials from either window and ignores the smoothing. It is the offline thread, so the cost (one extra pass per partial) is acceptable. Keep the rest of the function. resynthesizeHarmonics() then has no caller and goes. Every offline residual becomes much quieter on tonal samples, so sample-based presets lose the hiss: note it as preset impact.

**Failing test.** TEST_CASE("SampleAnalyzer: a pure harmonic tone leaves no residual", "[innexus][analysis][residual]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: analyse 2 s of 220 Hz with 20 harmonics at .3/k; for frames 40..end-5 sum residualFrames[i].totalEnergy^2 and the same value from a ResidualAnalyzer (1024, 512, 44100) given the same segment (start i x 512) and an empty HarmonicFrame; assert the ratio is below -20 dB (today -0.7 dB).

**Also reported as.** measured: Measured: the offline residual still contains the tone, only 1 to 6 dB below it. resynthesizeHarmonics subtracts amp * sin(phi + omega n), but phi is the tracker's phase: a cosine phase read at the integer bin nearest the peak. It is a quarter turn off, plus up to half a bin of window phase, and the amplitude is the builder-smoothed one. The subtraction adds energy instead of removing it. Fix proposed there: residual_analyzer.h: do not use Partial::phase and Partial::amplitude for the subtraction. For each partial, loudest first, project the windowed frame onto cos and sin at partial.frequency (2x2 least squares, same window), subtract the fitted sinusoid, and go on with what is left. Buffers are allocated in prepare(). Offline only, so the cost is not critical.

**Verification.** Round 1, confirmed: residual_analyzer.h:178-198 (resynthesizeHarmonics) subtracts amp * sin(phi + omega n) from sample 0 of the segment with phi = Partial::phase, and partial_tracker.h:428 sets that phase to spectrum.getPhase(b), the FFT (cosine) phase of the integer peak bin; partial_tracker.h:840/915 copy it unchanged and no later code converts it. Both offline passes call it on exactly the 1024-sample segment of that frame (sample_analyzer.cpp:408-416 and 625-633), so nothing downstream repairs or gates the error. The probe source (audit_accuracy.cpp.txt:1418-1441) isolates the phase: a 1 kHz sine with exact frequency and amplitude leaves -103.6 dB with the true sine phase and -1.4 dB with the tracker's phase (50 degrees off). Through SampleAnalyzer, constant noise-free harmonic tones give a residual of about -0.3 to -5.5 dB re the tone (S1_220 -4.8 dB, vowel -3.3 dB); the decaying stiff-string sources read lower, about -23 dB, so 'every tonal sample' at full strength is somewhat overstated. ResidualSynthesizer shapes noise with this level (residual_synthesizer.h:322-342) and processor.cpp:1905 scales it by Residual Level, default plain 0.3 (processor.h:622), which puts the false hiss roughly 11 to 16 dB below a steady tone at the default: audible in ordinary sample mode.

#### INX-051 — Clean partials of notes between about 110 and 220 Hz are analysed as 30 to 57 % noise

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:473`

**Problem.** The bandwidth of a peak is the energy outside +-2 bins divided by the energy inside +-regionHalf bins, with regionHalf = max(3, spacing/2 - 2). The lower limit of 3 breaks the function's own rule that the region must not reach the next harmonic: at 146.8 Hz the harmonics are 3.4 bins apart, so bin +-3 is almost the centre of the next harmonic and its energy is counted as noise. HarmonicOscillatorBank turns that bandwidth into amplitude noise on the partial (ampMod = sqrt(1-bw) + noise * sqrt(2 bw)).

**Consequence.** Low male voice, cello, guitar and bass notes in that range are resynthesised rough and noisy although the source is clean, in sample mode and in the live sidechain mode, which runs the same tracker.

**Evidence.** Code: `int maxRegion = std::max(3, static_cast<int>(harmonicSpacingBins * 0.5f) - 2);`. Measured with SampleAnalyzer on a noise-free 20-harmonic tone: at 146.8 Hz harmonics 2 to 18 read bandwidth .27 to .57 (h2 .57, h3 .50, h5 .52). Amplitude-weighted mean bandwidth: 130.8 Hz .157, 146.8 Hz .192, 164.8 Hz .157, 185 Hz .103, 220 Hz .030, 261.6 Hz .001. Rendered through HarmonicOscillatorBank at 164.8 Hz, energy between the harmonics: -9.5 dB with the analysed bandwidths, -49.3 dB with the same frames and bandwidth 0.

**Suggested fix.** dsp/include/krate/dsp/processors/partial_tracker.h, appendPeaks(): when f0Estimate > 0 and harmonicSpacingBins < 6 there are no bins between the harmonics that hold only noise (the Blackman-Harris main lobe is +-4 bins wide), so set bw = 0 and skip the region sum; otherwise keep the present formula. The 6-bin limit comes from the measurement: at 6.07 bins (261.6 Hz) the false bandwidth is .001. The noise of low notes is then carried by the residual path alone.

**Failing test.** TEST_CASE("SampleAnalyzer: a clean low tone has no bandwidth", "[innexus][analysis]") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: analyse 2 s of a 20-harmonic tone (.3/k) at 130.8, 146.8, 164.8 and 185 Hz; over frames 40..end-5 assert that the amplitude-squared weighted mean of Partial::bandwidth is below .02 (today .157, .192, .157, .103).

**Also reported as.** measured: Measured: clean close harmonics are read as up to half noise and played back as noise. The bandwidth estimate looks at least 3 bins to each side of a peak, even when the next harmonic is only 2.5 to 5 bins away. The main lobe of the neighbour is counted as noise around this partial, and the oscillator bank turns bandwidth into noise modulation. Fix proposed there: partial_tracker.h appendPeaks: limit the region to bins that are at least 3 bins (the main-lobe half width of the window) away from both neighbouring peaks or harmonic positions. When no bin between this partial's own main lobe and that limit is left, set bandwidth to 0.

**Verification.** Round 1, confirmed: partial_tracker.h:473 floors regionHalf at 3 bins while the energy at +-3 bins is counted as noise (lines 478-494); with the 1024-point short window (43 Hz bins, dual_stft_config.h) harmonics at 146.8 Hz are 3.4 bins apart, so the neighbour's main lobe is what is measured. Nothing guards it: harmonic_model_builder.h:161-169 only smooths the value, sample_analyzer.cpp:619 zeroes it only in the polyphonic pass 2, live_analysis_pipeline.cpp:519 and :565 use the same tracker, and harmonic_oscillator_bank.h:1031-1041 plays it as noise. My own run of SampleAnalyzer on clean 20-harmonic 1/k tones gave weighted bandwidths .157 / .192 / .157 / .103 / .030 / .001 at 130.8 / 146.8 / 164.8 / 185 / 220 / 261.6 Hz, the finding's numbers exactly, with harmonics 2-8 at .32 to .53 for 130.8 to 164.8 Hz. Holding one analysed frame in the bank, energy more than 28 Hz from any partial is -8.9 to -11 dB re total at 130.8 to 185 Hz and below -95 dB with bandwidth set to 0; with a darker 1/k^2 tone it is -14 to -22 dB, so the size depends on the spectrum. With the real frame sequence the gain is clear at 185 Hz (-10.8 against -71 dB) but below about 150 Hz other frame-to-frame defects already leave about -4 to -6 dB with bandwidth 0, so this fix alone does not clean those notes; the title's 30 to 57 % holds for harmonics 2 and up, not for the fundamental (about 0) or near 220 Hz (.03 to .10).

#### INX-052 — The residual falls silent in every unvoiced part of a sample, which is where the noise is

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `plugins/innexus/src/processor/processor.cpp:1656`

**Problem.** In sample mode a frame with f0Confidence under the threshold (.3) only sets voice_.isFrozen = true. broadcastFrameToVoices is not called, so the residual synthesizer gets no loadFrame. Each load grants one hop of sound (residual_synthesizer.h process(): `if (grantRemaining_ == 0) { ... return 0.0f; }`), so the residual stops at the end of that hop although the analysis holds a residual frame for every hop. The sidechain branch (line 1411) has the same gap for a low-confidence live frame.

**Consequence.** Consonants, breaths, bow noise, hammer and drum hits are removed from the resynthesis while the last voiced harmonics are held. A spoken 's' becomes a held vowel with no noise. The overlap-add tail is also cut off at once. The harmonic hold is meant to bridge these parts, and the residual is the only component that can represent them.

**Evidence.** Code: `else { voice_.isFrozen = true; }` with no residual load. Measured with the real Processor: WAV with 1 s of 220 Hz tone, 1 s of white noise at .3, 1 s of tone (81 of 257 frames under the threshold, residualFrames[120].totalEnergy = 4.20), Harmonic Level 0, Residual Level 1.0. Output RMS every 8 hops: .083 .070 | .000 .000 .000 .000 .000 .000 .000 .000 .000 .000 | .068 .088. The noise second is digital silence.

**Suggested fix.** plugins/innexus/src/processor/processor.cpp, render(), frame advancement in the sample loop, the else branch that sets voice_.isFrozen: when hasSampleResidual, set voice_.morphedResidualFrame = analysis->getResidualFrame(voice_.currentFrameIndex) and load only the residual into every active voice. Add a helper `void broadcastResidualToVoices()` next to broadcastFrameToVoices with the same voice loop that copies voice_.morphedResidualFrame and calls v.residualSynth.loadFrame(v.morphedResidualFrame, brightnessSmoother_.getCurrentValue(), transientEmphasisSmoother_.getCurrentValue()); the harmonic bank keeps the held frame. Do the same in the sidechain hold branch at line 1411 for a live frame that is not gated, with currentLiveResidualFrame_.

**Failing test.** TEST_CASE("Sample mode: the residual plays through unvoiced frames", "[innexus][residual][integration]") in plugins/innexus/tests/integration/residual_integration_tests.cpp: inject a SampleAnalysis of 120 frames with a constant residual frame (totalEnergy 4, flat bands), f0Confidence 1 for frames 0-39 and 80-119 and 0 for frames 40-79; Harmonic Level 0, Residual Level 1.0; play one note and assert that the RMS over hops 45-75 is within 3 dB of the RMS over hops 10-35 (today it is 0).

**Verification.** Round 1, confirmed: The sample loop's low-confidence branch (processor.cpp:1654-1657) only sets isFrozen, and ResidualSynthesizer::process returns 0 once its one-hop grant is used (residual_synthesizer.h:177-182), although sample_analyzer.cpp:414-416 stores a residual frame for every hop, voiced or not. I re-ran the hunter's compiled probe (real Processor and SampleAnalyzer): 81 of 257 frames are low-confidence, residual energy there is 4.202, and the residual-only RMS falls from about .07-.10 to 0.000 for the noise second. No guard covers the default path: only evolution or blend rebuilds reload the residual, and the design note (specs/Innexus_harmonic_oscillator_dsp_plan.md:517-533) and the FR-052 test describe holding the harmonic frame, not muting the residual; line 435 of the same plan gives breath, bow noise and consonants to the residual. Two limits: material whose voiced F0 has an IQR over 10 % or is too noisy goes to pass 2, which sets f0Confidence = 1 (sample_analyzer.cpp:609), so much running speech escapes, and at the default Residual Level (0.3 plain) the held harmonics partly cover the gap. The sidechain claim is inexact: while the spectral decay runs, processor.cpp:1429 and 1445 reload the last good residual frame, so there the residual is stale first and silent only after the decay ends.

#### INX-053 — The live residual is about 25 dB louder than the offline one and tilted toward the treble

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/spectral_coring_estimator.h:153-155`

**Problem.** ResidualSynthesizer expects band energies and totalEnergy as RMS over the FFT bins, which is what ResidualAnalyzer writes. SpectralCoringEstimator takes the square root of the sum of squares and never divides by the number of bins. totalEnergy is too high by sqrt(number of bins, up to 513), about 27 dB, and each band grows with its width, so wide treble bands dominate the envelope.

**Consequence.** In sidechain mode the Residual Level knob works in another range than in sample mode: noise in the input comes back far louder than it went in, and brighter. Leakage of pure partials past the coring width is raised by the same factor, so a clean tone gets hiss at -31 dB.

**Evidence.** Code: `result.totalEnergy = std::sqrt(result.totalEnergy * densityScale);`. White noise of RMS .1 at 44.1 kHz, analysed and then rendered by ResidualSynthesizer: offline path -10.3 dB relative to the input, live path +14.6 dB. Level per octave band relative to the first (bands from about 215 Hz up): input flat within .2 dB, offline flat within .3 dB, live 0 / +2.5 / +5.4 / +8.1 / +11.7 / +14.3 / +13.1 dB. With a prototype of the fix: live -10.4 dB and flat within .7 dB; a 440 Hz sine drops from -30.6 to -53.1 dB.

**Suggested fix.** dsp/include/krate/dsp/processors/spectral_coring_estimator.h, estimateResidual(): count per band the bins that were accumulated (used[band]) and all in-band bins (width[band], cored ones included). After the loop: ms = used[band] > 0 ? bandEnergies[band] / used[band] * kWindowPowerMatch : 0; bandEnergies[band] = sqrt(ms); totalEnergy = sqrt(sum(ms * width[band]) / sum(width[band])). kWindowPowerMatch = .375 / .258 converts the mean square of the live Blackman-Harris window to the Hann window of ResidualAnalyzer. Remove densityScale: an RMS over bins needs no rate factor. Prototyped, it gives the numbers above. Live residual levels drop by about 25 dB, so the sidechain presets that use the residual need a ruling on their Residual Level.

**Failing test.** TEST_CASE("SpectralCoringEstimator and ResidualAnalyzer give the same residual for noise", "[processors][spectral_coring]") in dsp/tests/unit/processors/spectral_coring_estimator_tests.cpp: white noise at RMS .1, 100 frames of 1024 / 512 at 44.1 kHz; the coring side gets a Blackman-Harris STFT spectrum and the analyzer the raw segment, both with an empty HarmonicFrame; assert that the mean totalEnergy agrees within 1 dB (today about 25 dB) and that each of bands 4-14 agrees within 2 dB.

**Also reported as.** measured: Measured: the live residual is 14 to 21 dB too loud because band energies are sums, not means. estimateResidual stores sqrt(sum of bin energies) per band and in total. ResidualAnalyzer and ResidualSynthesizer expect sqrt(mean over the bins). The error grows with the number of bins in a band, so it also tilts the noise towards the treble. Fix proposed there: spectral_coring_estimator.h estimateResidual: count the bins of each band (cored ones included, as ResidualAnalyzer does), divide each band sum by its count and totalEnergy by the total count, then take the square root.

**Verification.** Round 1, confirmed: spectral_coring_estimator.h:127-155 takes sqrt(sum |X|^2) per band and in total with no bin count, while residual_analyzer.h:247 and :268 divide by the count and residual_synthesizer.h:308-323 normalises the envelope to unit RMS and uses totalEnergy / sqrt(Na), which is right only for an RMS over bins. Both live branches (live_analysis_pipeline.cpp:535 and :634) use it, and processor.cpp:2284-2311 only passes rate, FFT size and hop, so nothing compensates; the docs say 'RMS-like' and record no decision to sum. By arithmetic the excess is 10*log10(513) = 27.1 dB, less 1.6 dB for Blackman-Harris against Hann power, so about 25.5 dB when nothing is cored, and each band is raised by sqrt(its bin count), which gives the treble tilt. The audit's own white-noise rows agree in size (audit_accuracy-results.txt:2060 and :2065: offline -2.8 dB, live +20.7 dB re the true noise, 23.5 dB apart; +13.9 dB at the plugin output at Residual Level 100 %, :3270); I did not re-run the finding's -10.3 / +14.6 dB and per-octave numbers. Limit: 'louder than offline' holds for noisy input only. For clean or nearly clean tones the offline residual is itself too loud from a separate phase defect (440 Hz: offline -4.6 dB, live -19.2 dB; 20 dB SNR: 15.3 against 13.9 dB), but the live error remains and is audible at the default level of 0.3 (-10.5 dB).

#### INX-054 — The bank's level normalisation lags behind a rise, so a loud passage after a quiet one blasts into the limiter for about 200 ms

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:345`

**Problem.** loadFrame scales the partials to a fixed RMS with a gain of up to 20 that moves only 30 % of the way per frame. When the source gets louder the gain of the quiet passage is still applied to the loud frame. reset() does not clear normGainSmoothed_, so the gain also carries over from the previous note, and from a previously loaded sample.

**Consequence.** A sample with a quiet start followed by a loud part, or a loud sample loaded after a quiet one, starts with a distorted burst at the output limiter. In the other direction the first note of a quiet sample fades in over about 6 hops while the second note starts at level, so two equal notes sound different.

**Evidence.** Code: `normGainSmoothed_ += kNormSmoothCoeff * (targetNormGain - normGainSmoothed_);` with kNormSmoothCoeff = .3f and kMaxNormGain = 20. Measured with the Processor, one note at velocity 1, RMS per hop. Partial amplitudes .005 then .5 at hop 60: .066 before, then .902 .954 .908 .893 .842 .785 .759 .629 .628 .486, settling at .36; peak 1.000. An analysed WAV that rises by 40 dB: peak hop .630 against .36 settled. First note of a loud sample after a note of a quiet one: .897 .925 .859 .871 .752 .764 .613, settled .36. Quiet sample, first note .160 .239 .253 .311, second note .298 .366 .334 .375.

**Suggested fix.** dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h, loadFrame(), the normalisation block: when this is the first frame after reset() (!frameLoaded_) or targetNormGain < normGainSmoothed_, set normGainSmoothed_ = targetNormGain; otherwise keep the .3 smoothing. A falling gain needs no smoothing because targetAmplitude_ = amplitude x gain stays near the target RMS and the 2 ms amplitude smoother covers the step. Also set normGainSmoothed_ = 1.0f in reset(). Other consumers use this header (anchor_oscillator.h, harmonic_cloud.h, profundum_core.h, Membrum mode_inject.h): put the new behaviour behind an opt-in setter in the style of setContinuousFrequencyUpdates, switched on in InnexusVoice::prepare for both banks.

**Failing test.** TEST_CASE("A loud frame after a quiet one does not overshoot", "[innexus][integration]") in plugins/innexus/tests/integration/innexus_processor_tests.cpp: inject 200 frames of 10 harmonics (amplitude A/k, f0Confidence 1) with A = .005 for frames 0-59 and .5 after; Residual Level 0; play one note for 100 hops and assert that the largest per-hop RMS over hops 60-80 is at most 1.3 times the mean over hops 90-99 (today about 2.6 times).

**Verification.** Round 1, confirmed: harmonic_oscillator_bank.h:337-348 moves normGainSmoothed_ only 30 % per loadFrame towards min(0.5/rms, 20) and multiplies the new frame's amplitudes by it, so a louder frame is played with most of the quiet frame's gain; reset() (:181-231) does not touch normGainSmoothed_, only prepare() (:152) does. The used path has no guard: Processor::broadcastFrameToVoices loads every frame with normalisation unless spectral decay is active (processor.cpp:2453-2456), and a note-on calls only oscillatorBank.reset() and then loadFrame (processor_midi.cpp:203, 217, 238); the output soft limiter (processor.cpp:2169-2203, knee 0.85) is the only thing that bounds the burst. The code comment intends the smoothing against correlated steps, not the overshoot. I compiled the bank alone (10 partials A/k, 512-sample hops, 44.1 kHz): a 12 dB rise gives 1.23, 1.31, 0.99, 0.92 RMS against 0.51 settled (+8 dB), a 40 dB rise gives 1.86 (+11 dB), falling within 1 dB after about 8 to 12 hops (90 to 140 ms, so 'about 200 ms' is slightly long). It is common, not an edge case: repeating a note on a sample that decays by 20 dB/s over 90 hops gives 1.62, 1.73, 1.53 RMS at the second attack against 0.39, 0.48, 0.44 for the first; I did not re-run the finding's full-Processor numbers, but they agree with this.

#### INX-055 — All poly voices share voice 0's playhead: a later note skips the sample's attack, and some notes rewind the others

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor.cpp:1596-1665, 2414-2441`

**Problem.** In sample mode only voice_ (voices_[0]) advances through the analysis, and broadcastFrameToVoices copies its frame into every active voice. A note on voice 1..7 loads frame 0 at note-on and jumps to voice 0's current frame at the next hop (at most 11.6 ms later); its own currentFrameIndex is never read. A note that lands on voice 0 sets that index to 0 and rewinds all held notes. The sustain loop also tests only voice 0's ADSR stage, so held notes stop looping when voice 0 is released.

**Consequence.** In 4 and 8 Voices mode only the first note of a phrase plays the sample's evolution; later notes start in the middle or at the end of it, and held notes audibly restart when an unrelated note takes voice 0.

**Evidence.** `v.morphedFrame = voice_.morphedFrame;` and `voice_.frameSampleCounter++` / `voice_.adsr.getStage() == ADSRStage::Sustain`. Measured with an analysis whose first 100 frames are partial 1 and the rest partial 2: a second note played 1.7 s after the first has h1 0.0007, h2 0.3544 in its first 50-250 ms (it should be all h1). A held E4 at h1 0.0010 / h2 0.5036 turns into h1 0.1782 / h2 0.0004 when another note takes voice 0.

**Suggested fix.** processor.cpp, the frame-advancement block at the top of the sample loop and broadcastFrameToVoices: in sample mode, when evolution, blend and manual freeze are off, advance frameSampleCounter / currentFrameIndex of each active voice v, with the sustain-loop test on v.adsr and the confidence freeze on v.isFrozen / v.lastGoodFrame, build v.morphedFrame from analysis->getFrame(v.currentFrameIndex) (filter mask, modulators, physics) and load only that voice (split the per-voice body of broadcastFrameToVoices into loadFrameIntoVoice(v, ...)). Keep the broadcast for sidechain, freeze, evolution and blend, which are global by design. harmonicPhysics_ holds state, so it needs one instance per voice. Mono output must stay bit-identical.

**Failing test.** TEST_CASE "Innexus_EachPolyVoicePlaysTheSampleFromItsOwnStart" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: analysis of 400 frames, partial 1 only in frames 0-99, partial 2 only after; 8 Voices; note 69, run 1.7 s, note 64; assert that 50-250 ms after the second note-on its partial 1 is at least 20 dB above its partial 2 while note 69 stays on partial 2; then let a third note take voice 0 and assert note 64's position does not rewind.

**Also reported as.** frame-pipeline: In 4 / 8 voice mode all voices follow voice 0's frame clock, so later notes lose their attack. initVoiceForNoteOn sets the new voice's own currentFrameIndex to 0 and loads frame 0, but the sample loop advances only voice_ (voice 0) and broadcasts voice 0's frame to every active voice. One hop after note-on, a voice other than 0 jumps to wherever voice 0's clock stands, and a new note on voice 0 throws all sounding voices back to frame 0. The sustain-loop test also reads voice 0's ADSR only. Fix proposed there: processor.cpp sample loop: when voiceMode is not Mono and neither freeze, evolution nor blend supplies the frame, run the frame advance per active voice with that voice's own currentFrameIndex, frameSampleCounter, isFrozen, lastGoodFrame, sustain loop and ADSR stage, build v.morphedFrame / v.morphedResidualFrame there (filter, modulators, physics), and load only that voice. Split the body of broadcastFrameToVoices' loop into loadFrameIntoVoice(v, ...) and use it from both places. The frames of freeze, evolution, blend and sidechain stay shared. HarmonicPhysics keeps agent state, so it needs one instance per voice on this path.

**Verification.** Round 1, confirmed: Traced: voice_ is a reference to voices_[0] (processor.h:749) and the sample loop advances only voice_.frameSampleCounter / currentFrameIndex (processor.cpp:1597-1618), testing only voice_.adsr for the sustain loop (processor.cpp:1610-1615); broadcastFrameToVoices then overwrites morphedFrame and morphedResidualFrame of every active voice with voice 0's (processor.cpp:2436-2454). In poly mode initVoiceForNoteOn gives the new voice index 0 and loads frame 0 (processor_midi.cpp:193-195), but no code outside voice 0 reads that index, so voices 1-7 jump to voice 0's position at the next hop, and a note the allocator puts on voice 0 rewinds all held voices. No guard exists on the ordinary sample path, and I found no comment, doc or spec that declares a shared playhead intended; the per-voice index fields and the 'Start from first frame (FR-047)' comment point the other way. The size depends on how much the sample evolves (a static sample hides it), and Mono, the default, is unaffected, but 4 and 8 Voices are ordinary settings used by factory presets and a sample's attack is lost on every later overlapping note. I did not re-run the hunter's h1/h2 measurement; its direction matches the trace.

#### INX-056 — ADSR Amount between 0 and 1: a released note is cut off at full dry level

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor.cpp:2079-2114`

**Problem.** The voice gain is 1 - amount + amount * env. After note-off the envelope falls to 0, so the gain only falls to 1 - amount, and the voice is freed at that level when the envelope reaches Idle. The Release parameter (kReleaseTimeId) applies only when Amount is exactly 0. Moving Amount to 0 during a release raises the gain back to 1 before the cut.

**Consequence.** Every note-off with a partial ADSR Amount ends in a hard cut and a click. At Amount 0.25 the tail holds at 75 % of the note's level and then stops dead.

**Evidence.** `float adsrGain = 1.0f - smoothedAmount + smoothedAmount * envVal;` then `if (v.inAdsrRelease && v.adsr.getStage() == ADSRStage::Idle) { v.active = false; ... vL = 0.0f;`. Measured, held rms 0.3574, rms of the last 20 ms before the cut at 100 ms after note-off: Amount 0.25 0.279, 0.50 0.198, 0.75 0.118 (1.00: 0.042 over the same 20 ms, ending at 0).

**Suggested fix.** Processor::handleNoteOff / the allocator NoteOff branch: in ADSR mode also set releaseGain = 1 and call updateReleaseDecayCoeff(voice). Processor::render, per-voice ADSR gain: while v.inAdsrRelease, multiply v.releaseGain by v.releaseDecayCoeff each sample and use adsrGain = (1 - amount) * v.releaseGain + amount * envVal, also when adsrActive has gone false (amount is then 0). Free the voice when the envelope is Idle and (1 - amount) * v.releaseGain < 1e-6. Amount 1 and Amount 0 must stay bit-identical. Update getTailSamples to the longer of the two releases when Amount is between 0 and 1.

**Failing test.** TEST_CASE "Innexus_PartialAdsrAmountReleasesToSilence" in plugins/innexus/tests/integration/test_adsr_envelope.cpp: for Amount 0.1, 0.25, 0.5, 0.75 and a one-partial analysis, hold 1 s, note-off, run 3 s; assert the rms of the last 20 ms before the voice goes inactive is at least 60 dB below the held rms and no sample step in the release exceeds the largest step of the held note.

**Verification.** Round 1, confirmed: handleNoteOff (processor_midi.cpp:538-547, same branch for the poly and soft-steal paths at 471-480 and 565-574) sets only inAdsrRelease when Amount > 0, so the exponential Release at processor.cpp:2115 never runs; the gain at processor.cpp:2084 is 1 - amount + amount * env, which ends at 1 - amount, and processor.cpp:2099-2113 then resets the bank and zeroes the voice in one sample when the ADSR reaches Idle. Nothing later in the voice path fades it: the same block sets transitionSamplesRemaining = 0. The quoted numbers have no probe in specs/innexus-audit/probes, but they match the formula (0.3574 x (1 - amount) + amount x 0.042 gives 0.279 / 0.200 / 0.121), so the cut is at -2.5 dB, -6 dB and -12 dB re the held level for Amount 0.25 / 0.5 / 0.75, and still -20 dB at 0.9. The lerp itself is documented (specs/_architecture_/innexus-plugin.md:1067), the cut is not: CHANGELOG.md:328 says the ADSR release handles the full fade-out and prevents clicks at note end. It is common use: most factory presets in tools/innexus_preset_generator.cpp set a partial adsrAmount (0.4 to 0.95, e.g. lines 181, 221, 282), although a fresh sample analysis sets Amount to 1 (processor.cpp:2349); the Amount-to-0 case also holds, since no gain is applied once adsrActive is false (processor.cpp:2088-2094).

#### INX-057 — The voice-steal and retrigger crossfade is multiplied by the new note's gain, so note changes click

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:165-191, 400-404, 483-494`

**Problem.** beginHarmonicTransition keeps the old note's oscillator bank for a 20 ms crossfade, but the sum is then scaled by the voice's gains, which initVoiceForNoteOn has already replaced: adsr.reset() puts the envelope at 0, releaseGain returns to 1, velocityGain is the new one. With the ADSR on, the old note is cut in one sample. In poly mode a voice stolen or re-struck late in its release (the allocator prefers those) brings the old note back at full level. In mono with Amount 0, a new note during the release gets no transition at all (`!voice.inRelease`).

**Consequence.** Clicks on ordinary playing: each overlapping note in mono, each steal, each re-strike in the release. Loading a sample sets Amount to 1, so the worst case is the normal one.

**Evidence.** `if (!isRetrigger) voice.adsr.reset();` after `voice.beginHarmonicTransition(...)`. Measured one-sample step at the note change against the largest step of the steady tone: mono Amount 1 0.3223 vs 0.0317; poly steal Amount 1 0.1047 vs 0.0112; mono note 50 ms into a release 0.3013 vs 0.0198; mono Amount 0 in sustain 0.0315 vs 0.0317 (the only clean case). Poly re-strike 0.5 s after note-off: rms 0.0025 jumps to 0.1727 within 2 ms at velocity 0.5.

**Suggested fix.** innexus_voice.h: add `float outputGainL = 0, outputGainR = 0` (the total per-voice gain of the last sample, from harmonic level to ADSR and release, written at the end of the per-voice block in render) and `transitionGainL / R` with `bool transitionHasOwnGain`. A new beginNoteTransition(length) calls beginHarmonicTransition and captures those gains. In Processor::render, when transitionHasOwnGain is set, scale only the live bank by the fade-in and the voice's gains, and add transitionBank output * transitionGain * fade-out after all gains (the freeze, source and recovery transitions keep today's order). Use beginNoteTransition in the mono branch for every active voice (drop the !inRelease condition) and in the Steal event, before initVoiceForNoteOn. Capture a short fade-out of the residual / physical part the same way, or state it as remaining.

**Failing test.** TEST_CASE "Innexus_NoteChangeHasNoStep" in plugins/innexus/tests/integration/transition_crossfade_tests.cpp: one-partial 440 Hz analysis; sections mono legato with Amount 1, poly steal with Amount 1, mono note 50 ms into a release with Amount 0, poly re-strike 0.5 s after note-off; assert the largest sample step in the 2 ms after the new note-on is at most twice the largest step of the steady tone.

**Also reported as.** measured: Measured: striking a key again during its release clicks at -20 dBFS. The mono note-on starts the anti-click crossfade only when the voice is active and not in release. A re-strike during the release drops the old tail in one sample. Fix proposed there: Start the transition whenever voice.active, and give innexus_voice.h beginHarmonicTransition the outgoing gain of the old note (release gain x ADSR x velocity) so that the faded part starts at the level it really had.

**Verification.** Round 1, confirmed: processor.cpp:1924-1927 mixes the outgoing bank into vL/vR first, and velocityGain (2060), the ADSR gain (2086) and releaseGain (2117) then scale the sum; initVoiceForNoteOn has already replaced all three (processor_midi.cpp:165-191), so a different note with Amount 1 multiplies the old note by an envelope restarted at 0 and the 20 ms fade is lost. Amount 1 is the normal state after a sample load (processor.cpp:2349), and nothing downstream hides the step; the T4.11 ruling covers only the two-signal crossfade and its linear gains, not the note gains. In mono with Amount 0 the `!voice.inRelease` condition (processor_midi.cpp:400) skips the transition while oscillatorBank.reset() still runs; the independent probe C3 'off and on 30 ms later' (audit_accuracy-C3_clicks.csv:20-21) reads -20.19 dBFS, 69.7 dB over the background. In poly the allocator prefers releasing voices (voice_allocator.h:630) and sends Steal + NoteOn for a same-note strike, so with Amount 0 releaseGain jumps from its decayed value to 1 on the outgoing bank. Limits: a same-note re-strike with Amount 1 does not reset the ADSR (isRetrigger), so it is not cut; the hunter's one-sample step numbers are recorded only in the hunt file with no saved probe, and I did not re-run them, but their direction follows from the code.

#### INX-058 — Polyphony compensation switches in one sample: held notes jump 3 dB when another note starts or ends

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor.cpp:2137-2150`

**Problem.** The sum is divided by sqrt(activeCount), where activeCount is the integer number of active voices whatever their level, without smoothing. The gain steps in a single sample at every note-on and every voice end. A released voice counts until its gain is below 1e-6 (-120 dB), so the upward step comes long after the released note is inaudible.

**Consequence.** Playing a very soft note under a held one drops the held note by 3 dB at once; more than a second after the soft note's release the held note jumps back up. Both are audible level pumps and steps in the waveform in 4 and 8 Voices modes.

**Evidence.** `float comp = 1.0f / std::sqrt(static_cast<float>(activeCount));`. Measured: a held A4 goes from 0.5055 to 0.3574 (-3.01 dB) when a note at velocity 0.01 starts, and returns 1.374 s after that note's note-off with Release at its default of 100 ms.

**Suggested fix.** Processor::render, gain compensation: replace the integer count by the smooth energy of the voices: weight_v = square of the voice's envelope gain (releaseGain times the ADSR gain), target = 1 / sqrt(max(1, sum of weights)), and pass it through a one-pole smoother of about 20 ms (new member polyCompSmoother_, prepared in setActive, snapped to the target when a note starts from silence). Mono mode and a single voice must stay at exactly 1. Level of a sustained chord is unchanged (sum of weights = n).

**Failing test.** TEST_CASE "Innexus_PolyCompensationDoesNotStep" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: 8 Voices, hold note 69 (one-partial analysis), play note 40 at velocity 0.01, release it, run 3 s; track the 440 Hz level in 10 ms windows and assert that no two neighbouring windows differ by more than 1 dB, and that a sustained 4-note chord keeps its present rms within 0.2 dB.

**Verification.** Round 1, confirmed: Traced in the per-sample loop: every voice with v.active adds 1 to activeCount whatever its level (processor.cpp:1911-1917, 2138), and the sum is multiplied by 1/sqrt(activeCount) with no smoother (processor.cpp:2142-2146); only sympathetic resonance, the master gain smoother (which smooths the parameter, not this factor) and the limiter follow. So 1 to 2 voices steps the held note by -3.01 dB in one sample, 2 to 3 by -1.76 dB, independent of the new note's velocity. A released voice stays active until releaseGain < 1e-6 (processor.cpp:2115-2131) with coefficient exp(-1/tau) and tau = release time (processor_midi.cpp:621-623), i.e. ln(1e6) = 13.8 tau = 1.38 s at the default 100 ms, which agrees with the finding's 1.374 s (derived here, not re-measured; no stored probe covers it). The 1/sqrt(N) law itself is a documented choice (plugins/innexus/CHANGELOG.md:234, signal-flow .dot:374), but no comment or document found rules on the unsmoothed step or on counting inaudible tails. Default voice mode is Mono (plugin_ids.h:150), yet many factory presets select 4 or 8 Voices (tools/innexus_preset_generator.cpp:167, 281, 386, 407 and others), so overlapping notes there reach it in ordinary playing.

#### INX-059 — The pitch-bend wheel does nothing in a VST3 host: no IMidiMapping

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/controller/controller.h:40-131`

**Problem.** VST3 hosts deliver pitch bend as a parameter change on the id returned by IMidiMapping::getMidiControllerAssignment. Innexus implements neither that interface nor a bend parameter. Processor::onPitchBend is reached only through kLegacyMIDICCOutEvent, which the SDK reserves for output events of a plug-in; only the tests send it as input.

**Consequence.** Pitch bend, and every other MIDI controller such as the sustain pedal, is silently ignored in real hosts although the processor has a +/-12 semitone bend path.

**Evidence.** grep for getMidiControllerAssignment / IMidiMapping over plugins/*/src finds disrumpo, ruinae, vorago and profundum, not innexus. ivstevents.h:127: "This kind of event is reserved for generating MIDI CC as output event for kEvent Bus during the process call." The controller's only MIDI interfaces are INoteExpressionController and INoteExpressionPhysicalUIMapping.

**Suggested fix.** plugin_ids.h: add kPitchBendId (hidden, kIsHidden, default 0.5, not saved in the state). controller.h / .cpp: derive from Steinberg::Vst::IMidiMapping, add DEF_INTERFACE, and return kPitchBendId for bus 0 and kPitchBend (pattern: plugins/vorago/src/controller/controller.cpp:207-224). processor_params.cpp, onParam: case kPitchBendId calls handlePitchBend((value * 2 - 1) * kPitchBendRangeSemitones); choose its policy in policyOf so a bend lands at its sample offset. Mapping the sustain pedal is a feature, ask before adding it.

**Failing test.** TEST_CASE "Innexus_PitchBendReachesTheVoicesThroughMidiMapping" in plugins/innexus/tests/unit/vst/midi_mapping_test.cpp (new): query IMidiMapping on the Controller, get the id for kPitchBend on bus 0, feed value 1.0 on that id to a Processor that holds note 57, and assert the output's fundamental moves from 220 Hz to 440 Hz.

**Verification.** Round 1, confirmed: Controller (plugins/innexus/src/controller/controller.h:44-48 bases, DEF_INTERFACE block) neither derives from nor exposes IMidiMapping, no file in plugins/innexus mentions it, and there is no bend parameter. Processor::onPitchBend (processor_midi.cpp:57) has one caller, the kLegacyMIDICCOutEvent case in plugins/shared/src/midi/midi_event_dispatcher.h:139-149; ivstevents.h:127 reserves that event for plug-in output, and only the test fixture (innexus_processor_tests.cpp:248-254) sends it as input. The AU wrapper does not rescue it: auwrapper.mm:1078-1080 and AUv3Wrapper.mm:616 drop controllers when the cast to IMidiMapping fails. It is not a documented decision: MANUAL.md:120 and the 115 spec (FR-051, marked MET) promise pitch bend, +/-12 semitones (processor.h:809). The only bend that can work is per-note tuning through note expression / MPE (controller.cpp:1428), so an ordinary pitch wheel has no effect at any setting; the sustain-pedal part is a missing feature, not a promised one.

#### INX-060 — Detected attack is the time of the global maximum, so a steady sample gets an attack of seconds

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/dsp/envelope_detector.h:79-113`

**Problem.** attackMs is the index of the single loudest frame times the hop. On any sustained sound the loudest frame is a random one in the plateau, so the detected attack is the time to a 0.5 % ripple. checkForNewAnalysis then applies it with Amount = 1.

**Consequence.** Loading a sustained sample (strings, pad, voice, organ, a long wind note) often gives notes that fade in over one to several seconds although the sample starts quickly. This is the default result of the plugin's main action.

**Evidence.** `if (contour[i] > peakAmp) { peakAmp = contour[i]; peakIdx = i; }` ... `float attackMs = static_cast<float>(peakIdx) * hopTimeSec * 1000.0f;`. Measured with detect() on a 4.99 s contour with a true attack of 104 ms: no ripple 104 ms; ripple of +/-0.5 % 1904, 3587 and 4133 ms for three seeds. Through the real analyzer, a clean 2 s, 220 Hz WAV with a 50 ms attack was given 1323.5 ms.

**Suggested fix.** EnvelopeDetector::detect, step 2 / 3: after normalizing the contour by its peak, take peakIdx as the first frame that reaches 0.9 of the peak, extended to the local maximum that follows it within a few frames (so a percussive onset is unchanged), and use that index for the attack, the decay and the start of the steady-state scan. Keep peakAmp as the reference for the sustain level. A slow pad that rises to its peak late still reports its long attack, because it reaches 0.9 late.

**Failing test.** TEST_CASE "EnvelopeDetector: a rippling plateau does not move the attack" in plugins/innexus/tests/unit/processor/test_envelope_detector.cpp: contour of 430 frames with a 9-frame linear rise, plateau with deterministic +/-0.5, 1, 2 and 4 % ripple for several seeds, 18-frame fall; assert attackMs is between 80 and 160 ms in every case; the existing pad and percussive cases must stay green.

**Also reported as.** measured: Measured: a steady sample gets a detected attack of up to 2.8 s, switched on automatically. The attack is the index of the global maximum of the amplitude contour. On a sustained sound the maximum is wherever a tiny ripple peaks. The release is everything between the first steady region and the end of the file. processor.cpp 2318-2372 then stores these values and sets ADSR Amount to 1. Fix proposed there: envelope_detector.h detect(): set peakIdx to the first frame that reaches 90 % of the maximum and compute the attack from it; search the steady region from there. Release: start at the end of the last frame within 3 dB of the sustain level and end where the contour first falls 40 dB below it (or at the last frame); use the documented 100 ms default when the sound is still at sustain level at the end of the file.

**Verification.** Round 1, confirmed: envelope_detector.h:57-67 takes the index of the strict global maximum of globalAmplitude and line 86 uses it unsmoothed as the attack; the only later guard is the 1-5000 ms clamp. sample_analyzer.cpp:657 runs this for every loaded sample, processor.cpp:2334-2349 stores the result and forces Amount to 1, and processor.cpp:703-717 and 2084-2086 apply it as a linear (default curve 0) fade-in gain on every voice. I reran the real header on a 430-frame contour with a true 104 ms attack: no ripple gives 104 ms, a +/-0.1 % or +/-0.5 % ripple gives 720 to 4319 ms over six seeds; probe audit_accuracy-results.txt lines 187-1901 shows 128 to 2833 ms for constant tones through the real analyzer (S2_vowel 2833, S1_110Hz 2287). Archived spec 124 FR-002 does define attack as time to the peak frame, but the same spec (line 111) requires about 5 ms for a constant tone, so the result is not intended. The user can lower Attack or Amount by hand, and percussive samples are unaffected, so it is high, not critical.

#### INX-062 — Mono last-note-priority test never releases a key, so release-any-key silencing passes

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/innexus_processor_tests.cpp:595-625`

**Problem.** The case presses 60 then 72 and asserts only that output is > 0; it never sends a note-off and never checks which pitch sounds.

**Consequence.** In mono mode releasing any key gates the sounding note off, so legato playing goes silent, and the only note-priority test is green.

**Evidence.** test: "REQUIRE(ampAfterSecond > 0.0f);"; processor_midi.cpp:529-548: the maxVoices == 1 branch never compares noteNumber with voices_[0] before "voice.adsr.gate(false);".

**Suggested fix.** plugins/innexus/src/processor/processor_midi.cpp, Processor::handleNoteOff: in the mono branch return unless noteNumber is the sounding note (with a held-note stack if return-to-previous is wanted); extend the test.

**Failing test.** TEST_CASE("Innexus: mono note-off of a superseded key leaves the new note sounding"), innexus_processor_tests.cpp: noteOn 60, noteOn 72, noteOff 60, render 0.5 s; RMS of the last block > 0.5 x RMS before the note-off and Goertzel at 523 Hz dominates 262 Hz.

**Verification.** Round 1, confirmed: The mono branch of handleNoteOff (processor_midi.cpp:529-548) gates voices_[0] off without comparing noteNumber with voices_[0].midiNote, and mono is the default (processor.h:751). The test at innexus_processor_tests.cpp:595-625 sends no note-off and checks no pitch, so releasing a superseded key in legato playing silences the held note and the test stays green.

#### INX-063 — Pitch bend test asserts only that output is non-zero

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/innexus_processor_tests.cpp:559-593`

**Problem.** "Pitch bend shifts all partials" measures no frequency; it also injects a legacy CC output event, which a VST3 host does not use to deliver the wheel.

**Consequence.** A wheel that does nothing in a host, or bends by the wrong amount, passes.

**Evidence.** "REQUIRE(ampAfterBend > 0.0f);" and "REQUIRE(ampContinue > 0.0f);" are the only checks after the bend.

**Suggested fix.** Controller: implement IMidiMapping for the pitch wheel and route the mapped parameter in processor_params.cpp (plugins/innexus/src/controller, src/processor); make the test drive that parameter and measure frequency.

**Failing test.** TEST_CASE("Innexus: the host pitch wheel shifts the rendered pitch"), innexus_processor_tests.cpp: IMidiMapping::getMidiControllerAssignment(0, 0, kPitchBend) returns kResultTrue; writing that parameter to 0.75 on a held A4 moves the measured fundamental by the configured bend range x 0.5 semitones +/- 10 cents.

**Verification.** Round 1, confirmed: innexus_processor_tests.cpp:559-593 asserts only amplitude > 0 after injecting a kLegacyMIDICCOutEvent (line 251), an output event type that a VST3 host does not use to deliver the wheel. Nothing in plugins/innexus/src implements IMidiMapping or registers a bend parameter, so onPitchBend (processor_midi.cpp:57-62) is unreachable from a host wheel.

#### INX-064 — No processor-level test measures the pitch of the physical-model path

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_physical_model_output_levels.cpp:808-850`

**Problem.** The only waveguide-across-pitch cases ("Distortion across pitch range" and the other waveguide cases) assert NaN/Inf only; no test plays two keys and compares the string frequency.

**Consequence.** A string tuned to the analysed sample F0 instead of the played key is invisible.

**Evidence.** "REQUIRE_FALSE(m.hasNaN); REQUIRE_FALSE(m.hasInf);" (lines 845-846).

**Suggested fix.** plugins/innexus/src/processor (waveguide noteOn / frame load): pass the played note frequency including bend to WaveguideString; add the pitch test to this file.

**Failing test.** TEST_CASE("PM: the waveguide string follows the played key"), test_physical_model_output_levels.cpp: analysis F0 220 Hz, Resonance Type Waveguide, mix 1, keys 57 and 69; dominant frequency of each render is within 20 cents of 220 Hz and 440 Hz.

**Verification.** Round 1, confirmed: initVoiceForNoteOn calls waveguideString.noteOn(voice.morphedFrame.f0, velocity), using the key frequency only when that F0 is <= 0 (processor_midi.cpp:330-335), so the string follows the analysed pitch and not the played key. The pitch-range case (test_physical_model_output_levels.cpp:808-852) asserts only NaN/Inf and builds a matching analysis F0 per note; probe C2 puts 100 % of the energy on multiples of the analysis F0 at every note.

#### INX-128 — Steady-state detection rejects real plateaus and slow decays: release of seconds, 0.15 s loop, sustain 100 % for plucks

**Severity:** high (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/dsp/envelope_detector.h:150-262`

**Problem.** A 12-frame window counts as steady only below a slope of 0.0005 per frame, which a 1 % ripple exceeds. The first lucky window starts the region and the next frame ends it (`break`), so the region is about 12 frames and everything after it counts as release. A decay that never gets that flat finds no region at all and keeps the defaults sustain 1.0 and decay 100 ms.

**Consequence.** Sustained samples get a release of up to seconds and a sustain loop of about 0.15 s; a plucked sample that ends before it has decayed plays like an organ.

**Evidence.** `isSteady = (std::abs(slope) < kSlopeThreshold) && ...; else if (inSteadyState) break;`. Measured with detect(): 4.99 s plateau with a true 209 ms fall and +/-1 % ripple: release 2937, 1173 and 685 ms, loops of 12, 19 and 14 frames (without ripple 197 ms and 403 frames). Exponential decays of 2 s with time constants 1.0 and 2.0 s: D 100 ms, S 1.000, no loop; with 0.5 s: S 0.022.

**Suggested fix.** envelope_detector.h, detect(): decide the region on a coarser scale: judge the slope over a longer span (about 250 ms) against a threshold in level change per second, tolerate short gaps instead of breaking at the first non-steady window, and take the longest region. When no region exists and the contour falls after the peak, set the sustain from the level near the end and the decay from the fitted fall instead of the defaults.

**Failing test.** TEST_CASE "EnvelopeDetector: rippling plateau and truncated decay" in plugins/innexus/tests/unit/processor/test_envelope_detector.cpp: plateau with 1-4 % ripple gives a release within 100-400 ms and a loop of at least half the plateau; exp(-t/1 s) cut at 2 s gives a sustain below 0.3 and a decay above 500 ms.

**Verification.** Round 1, confirmed: envelope_detector.h:192-219 needs |slope|<0.0005 per frame on the peak-normalised contour and breaks at the first non-steady window after one steady one; processor.cpp:2331-2349 applies the result with Envelope Amount forced to 1.0 on every sample load and processor.cpp:1610 loops that region. A probe compiled against detect() gave release about 4.0-4.2 s and a 12-frame loop for a 5 s plateau with 1-4 % ripple (197 ms and 407 frames without), and D 100 ms / S 1.0 / no loop for exp decays with tau 1 and 2 s. The probe fed synthetic contours, not smoothed globalAmplitude from real WAVs.

#### INX-F101 — Each hop retunes modal mode k to whatever partial sits in list slot k, so a ringing mode is moved to another harmonic or killed when the tracker reorders the list

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `plugins/innexus/src/processor/processor.cpp:2466-2478`

**Problem.** broadcastFrameToVoices passes frame.partials[k] as mode k, and ModalResonatorBank keeps sinState_[k] / cosState_[k] over updateModes. The list position is not an identity: PartialTracker::updateLifecycles writes matched partials in peak order, then grace-held ones, then births. One extra or missing peak below a partial moves every mode above it to the neighbouring harmonic, with its stored energy. A gated partial (amplitude 0, which every birth has for its first 3 frames) that is sorted into slot j also clears the mode that rang there. Innexus runs the bank with setDynamicsEnabled(false), so the coefficients jump in one sample. initVoiceForNoteOn has the same mapping on a retrigger. The live polyphonic path reorders once more: buildPolyphonicFrame compacts the partials of source 0 on every hop.

**Consequence.** With Modal resonance and Physical Model Mix above 0 the resonator does not ring at its own modes: energy is moved between harmonics, rings are cut short, and the hops where the list moves add steps to the sound. The factory preset generator sets Physical Model Mix above 0 (0.15 to 0.9) in about 30 places.

**Evidence.** Code: `modeFreqs[static_cast<size_t>(k)] = frame.partials[static_cast<size_t>(k)].frequency * pitchRatio;` against partial_tracker.h `auto& np = newPartials[static_cast<size_t>(newCount)];` and modal_resonator_bank.h `numModes_ = numPartials;` with no state remap. How often: INX-005 measured, on the same SampleAnalyzer frames that feed this function, a slot within 30 dB of the peak changing its harmonic in 172 of 212 frames (880 Hz clean) and 210 of 212 (440 Hz + noise). Effect, from an arithmetic model of the bank's update (a Node script with the header's formulas, NOT a render of the plugin; 44.1 kHz, decay 0.5 s, brightness 0.5): 880 Hz, 10 harmonics, struck once, with 0 to 2 gated peaks below the fundamental drawn at random per hop (the pattern of the INX-005 dump): step at the first move 8.6e-3 against 1.3e-3 in fixed order at a ring of 6.5e-3 rms, and the ring is gone 0.1 s later. The same bank driven by noise: energy between the harmonics -8.5 dB re the harmonics against -14.9 dB in fixed order.

**Suggested fix.** Would upstream ordering fix it? For mono and offline frames the INX-005 fix (a track keeps its slot) removes most of it; the INX-001 variant (stateSlot, array order unchanged) does not, and neither covers the live polyphonic path, where buildPolyphonicFrame compacts the list. So do the mapping once, in the voice, and let it also carry the INX-047 hold and the Stretch / Scatter fix of this file. innexus_voice.h: add `std::array<float, Krate::DSP::kMaxPartials> modeRatio{}` and a method `void loadModalFrame(const HarmonicFrame& frame, float targetPitch, float decay, float brightness, float stretch, float scatter, bool newNote)`. It fills local modeFreqs / modeAmps (zero = unused). Pass 1: a partial with amplitude >= 1e-4 and harmonicIndex 1..kMaxPartials claims mode harmonicIndex - 1; if two claim it, the louder one wins. Pass 2: a partial that lost, or has no usable index (sieve-free chords give several partials one index), takes the unclaimed mode whose modeRatio is within 3 % of its own ratio, else the lowest unclaimed mode with modeRatio 0. Store the ratio, call setModes when newNote, else updateModes, with the count = highest used mode + 1. Clear modeRatio on newNote and in reset(). Replace the two copied loops in processor.cpp broadcastFrameToVoices and processor_midi.cpp initVoiceForNoteOn by this call. No allocation: fixed arrays only.

**Failing test.** TEST_CASE "Innexus modal resonator keeps each mode on its harmonic when the partial list is reordered", plugins/innexus/tests/unit/processor/test_physical_model.cpp: inject with testInjectAnalysis an analysis at 44.1 kHz whose even frames hold harmonics 1..10 of 220 Hz and whose odd frames hold the same ten after one extra partial in slot 0 (harmonicIndex 25, 215 Hz, amplitude 0.01); set Physical Model Mix 1, Resonance Type Modal, hold A3 for 20 hops in blocks of 64. After each block read getVoiceForTest(0).modalResonator.getEpsilonTargets(), convert with f = asin(eps / 2) * 44100 / pi, and assert that every mode that is non-zero both before and after the block moved by less than 50 cents, and that no mode of harmonics 1..10 becomes zero. Today modes 0..9 jump by an octave or less on every hop.

**Verification.** Round 1, confirmed: Traced: broadcastFrameToVoices (processor.cpp:2466-2478) and the retrigger branch of initVoiceForNoteOn (processor_midi.cpp:255-273) pass frame.partials[k] as mode k without using harmonicIndex, while PartialTracker::updateLifecycles (partial_tracker.h:820 ff.) repacks the list in peak order on every hop and buildPolyphonicFrame (multi_source_sieve.h:249) compacts it again for live chords. ModalResonatorBank::computeModeCoefficients (modal_resonator_bank.h:1628 ff.) replaces only the coefficients of index k and keeps sinState_ / cosState_; a slot whose amplitude is below the threshold (HarmonicModelBuilder zeroes partials younger than 3 frames, harmonic_model_builder.h:177) gets decay 1 and gain 0, and because kPhysicalModelDynamics is false (innexus_voice.h:152) the smoothing coefficient is 0, so the next sample clears that mode's ring. Nothing downstream re-orders, and the code comment there says modes should ring through transitions, so it is not intended. The size depends on the material: the INX-005 verdict records the audit_accuracy case D slot changes as 77 to 99.5 % of frames for 110 Hz, 880 Hz, 1760 Hz and a vowel, but 0 % for clean 220 and 440 Hz, and frozen or recalled static frames are not affected. It needs Modal resonance and Physical Model Mix above 0, which many factory presets set (about 30 set the mix, several of those use the waveguide instead). The step and the -8.5 / -14.9 dB figures come from the finder's arithmetic model, not a plugin render, and I did not reproduce them; an INX-005 fix that keeps tracks in their slots would remove most of the mono case.

### Medium

#### INX-021 — Auto mode misses a sustained major triad: it alternates between mono at the common subharmonic and single poly tones

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:434-466`

**Problem.** The common period of a 4:5:6 chord is two octaves below the root, and YIN finds it with a confidence of 0.98, above kPolyConfidenceThreshold (0.6). The multi-pitch check is then skipped because this F0 is below spectrumCanResolveF0. So neither of the two conditions for poly holds for the signal they were written for, and the mode flips whenever the confidence or the F0 of a single frame moves.

**Consequence.** In the default Auto mode a close major chord on the sidechain is played two octaves above the key in most frames and at the pitch of one chord tone in the others, switching several times per second.

**Evidence.** Code: `bool yinSuggestsPoly = (f0.confidence <= kPolyConfidenceThreshold);` and `if (prevCount > 0 && f0.voiced && spectrumCanResolveF0)`. Measured, High Precision, Auto, three 6-harmonic tones 220 / 277.2 / 329.6 Hz for 2 s: F0 55.0 Hz in 123 of 171 frames (mono), 45 poly frames at 281, 273, 324.5, 649.5 Hz; the triads on 233, 247 and 262 Hz behave the same (58.5, 62.0, 65.5 Hz in 123 frames). The offline path re-analyses the same signal without the sieve (pass 2).

**Suggested fix.** LiveAnalysisPipeline::runAnalysis, High Precision only: when YIN's F0 is below the resolution limit, test the mono hypothesis on longSpectrum_, which resolves it: compare the magnitudes at 1, 2 and 3 times F0 with the strongest harmonic up to 8 F0. If all three are more than 30 dB below it, F0 is a common subharmonic of several tones, so set multiF0SuggestsPoly = true. A real bass note, even without a fundamental, has energy at 2 or 3 F0 and stays mono. Change usePolyPath only after 4 consecutive equal decisions, except directly after reset(). Low Latency cannot see the subharmonic (floor 86 Hz) and needs no change.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: Auto analyses a sustained major triad as polyphonic") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: 2 s of three 6-harmonic 1/h tones at 220, 277.18 and 329.63 Hz, High Precision, Auto; after the first 20 frames isPolyphonicActive() is true in at least 95 % of the frames (today 45 of 171); the same test with a single 55 Hz 20-harmonic tone and with one that lacks its fundamental asserts mono in every frame after the 20th.

**Verification.** Round 1, confirmed: Traced and reproduced: in Auto (the only reachable mode, since kAnalysisModeId 502 is never registered or applied) live_analysis_pipeline.cpp:434-466 chooses poly only if YIN confidence <= 0.6 or the multi-pitch check runs, and that check is skipped for F0 <= 2.5 short bins (107.7 Hz). My own probe of the real pipeline (High Precision, 44.1 kHz, 6-harmonic triad 220/277.18/329.63 Hz, 151 frames after the first 20) gives mono at 55.1 Hz in 113 frames with confidence 0.97, 33 poly frames at scattered pitches from 104 to 668 Hz and 65 mode flips; the triads on 233 and 262 Hz and the A minor triad behave the same. The 55 Hz frames carry relativeFrequency 4.06 for the 220 Hz tone, so the two-octave shift follows. The flip is nearly periodic, every 4th frame (about 37 flips per second, more than the finding says): the 2048-sample long hop makes longSpectrumReady_ true once in 4 short hops, only then can SubharmonicValidator move F0 up by one or two octaves (:380-392), and that reopens the multi-pitch check; a fix should address this cadence too. Medium, not high: it needs sidechain input, the non-default High Precision mode and a close triad whose subharmonic falls under 107.7 Hz (triads rooted at 131, 330 (second inversion) and 440 Hz stayed poly in all frames), and choosing poly is no cure by itself, because Low Latency is poly in 144 of 151 frames on the same chord and its frame F0 still wanders from 77 to 659 Hz.

#### INX-022 — A failed sample load is shown as loaded and replaces the saved file path

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/processor/processor_messages.cpp:327-345`

**Problem.** loadedFilePath_ is set before the file is read; SampleAnalyzer only sets complete_ with no result on failure; the processor always replies SampleFileLoaded, and the controller also sets the label before sending. No failure is reported.

**Consequence.** Dropping a corrupt or unreadable file while sample A plays shows the new name although A still sounds; saving stores the bad path, so the reopened project is silent and the reference to A is lost.

**Evidence.** processor.cpp:2377 'loadedFilePath_ = filePath;'; sample_analyzer.cpp:90-95 'if (!rawData || ...) { ... complete_.store(true); return; }'; controller_view_sync.cpp:129-132 'loadedSampleFilename_ = filename; ... setSampleFilenameDisplay(filename, filePath);'; processor_state.cpp:314 's.filePath = loadedFilePath_;'

**Suggested fix.** processor_messages.cpp 'LoadSampleFile': first check the file opens as audio (drwav_init_file / _w, then uninit); if it does not, leave loadedFilePath_ and the analysis alone and reply 'SampleFileLoadFailed' with the path. Controller::notify shows '<name> (load failed)' for it; Controller::onSampleFileSelected stops updating loadedSampleFilename_/label itself and waits for the reply. Keep: a state load whose file is missing must still keep the stored path on re-save, and a successful load still shows the name in every open window and in windows opened later.

**Failing test.** TEST_CASE "Innexus failed sample load keeps the previous sample path" in plugins/innexus/tests/integration: send LoadSampleFile for a valid WAV, then for a text file named x.wav; assert the path written by getState is still the valid WAV and no SampleFileLoaded reply names x.wav.

**Verification.** Round 1, confirmed: loadSample stores loadedFilePath_ before any read (processor.cpp:2377), and SampleAnalyzer::startAnalysis on an unreadable file only sets complete_ with an empty result_ (sample_analyzer.cpp:90-95), so checkForNewAnalysis returns at the null result (processor.cpp:2323-2325) and sample A keeps sounding. The LoadSampleFile handler replies SampleFileLoaded unconditionally (processor_messages.cpp:332-345) and the controller has already set the label itself (controller_view_sync.cpp:128-132); no failure path exists in either. captureState writes the bad path (processor_state.cpp:314); only A's residual frames are saved with it, and a reopened project has an analysis with empty frames, so handleNoteOn returns early in sample mode (processor_midi.cpp:350-351): silent, with the reference to A gone. Medium rather than high because it needs a file dr_wav cannot open (corrupt, locked, unsupported such as ADPCM AIFF; the vendored 0.14 reads ordinary WAV and AIFF) followed by a save, and loading A again repairs it; the one common trigger, non-ASCII paths on Windows, is INX-023. Traced in the source, not run.

#### INX-031 — Evolution mode Random Walk does not move

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/dsp/evolution_engine.h:150-160`

**Problem.** The walk adds an independent zero-mean step of at most 0.1 * speed / fs per sample. Such steps cancel, so the spread grows with the square root of the sample count: (0.1 * speed) / sqrt(3 * 44100) per root second. The walk also starts on the clamp at 0.

**Consequence.** Choosing Random Walk gives a static sound at the first waypoint at every speed setting. Even at 10 Hz and full depth, 5 minutes reach 6.6 % of the way through the waypoints.

**Evidence.** `double step = static_cast<double>(rng_.nextFloat()) * phaseIncrement * 0.1 * walkStepScale_;`. Probe, depth 1, 300 s: furthest position 0.0007 at 0.1 Hz, 0.0066 at 1 Hz, 0.0661 at 10 Hz. Cycle at 0.1 Hz covers the full range every 10 s.

**Suggested fix.** evolution_engine.h, advance(), RandomWalk: make the speed the rate of the drift: hold a random target in [0, 1) drawn from rng_, move phase_ toward it by at most phaseIncrement per sample, and draw the next target when it is reached. This is the same in time at every sample rate, so walkStepScale_ goes. Update 'EvolutionEngine: RandomWalk spreads the same in time at every rate' (test_evolution_engine.cpp), whose analytic constant pins the present step: compare the mean travelled distance per second across rates instead.

**Failing test.** TEST_CASE("EvolutionEngine: RandomWalk drifts through the waypoints") in plugins/innexus/tests/integration/test_evolution_engine.cpp: two occupied slots, depth 1, speed 1 Hz, 30 s at 44.1 kHz; max(getPosition()) - min(getPosition()) > 0.5 and every position stays within [0, 1].

**Verification.** Round 1, confirmed: evolution_engine.h:150-160 adds an independent zero-mean step of at most 0.1 * speed / fs per sample (random.h:59-63 is uniform in [-1, 1]), and processor.cpp:1473-1475 and 1698-1703 run exactly this path with a speed of at most 10 Hz (state_ranges.h:38) and no other gain. Compiling the header and running it at 44.1 kHz, depth 1, gave a furthest position after 300 s of 0.00066 / 0.0066 / 0.066 at 0.1 / 1 / 10 Hz, and 0.017 after 10 s at 10 Hz, which matches the finding. It is not a ruled decision: the archived spec 120 FR-017 asks for a position that drifts within the depth range, data-model.md:57 only restates the formula, and block-rate task T5.34 noted that the walk barely moves but fixed only its rate dependence. Correction: the sound is static at the Morph Position offset plus wherever phase_ stood (processor.cpp:1478-1479, setMode keeps phase_), so it is the first waypoint only from a reset with Morph at 0. Medium, not high: the mode is ineffective at every setting, but it is a non-default option that needs Evolution on and two or more captured slots, and the result is a static timbre, not wrong or unsafe audio.

#### INX-034 — A held note goes permanently silent when the sidechain returns more than 20 dB quieter than before a short gap

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:1375-1382`

**Problem.** Leaving the confidence freeze needs globalAmplitude >= 10 % of the level at the freeze for as long as spectralDecay.isActive(). SpectralDecayEnvelope::isActive() stays true after the fade is fully decayed (only deactivate() clears it), so the amplitude condition never expires: a confident, steady but quieter input is refused forever.

**Consequence.** A loud phrase, a gap of a few hops, then a quiet phrase under the same held note: the instrument fades to digital silence and stays there although the input is well above the noise gate. In the poly voice modes a new note on another voice does not clear it either (voice_ is voices_[0]): the new note holds its note-on frame and no longer follows the input.

**Evidence.** Code: `const bool amplitudeOk = !voice_.spectralDecay.isActive() || currentLiveFrame_.globalAmplitude >= voice_.spectralDecay.initialAmplitude() * kDecayRecoveryAmplitudeRatio;` with kDecayRecoveryAmplitudeRatio = 0.1f. Measured on the real Processor (44.1 kHz, 512 blocks, 12-partial 220 Hz tone, Residual default, note held): input scale 0.5 for 0.5 s, 50 ms of zeros, then scale 0.03 (-24.4 dB) for 12 s. Output per second: -28.8 -36.5 -37.6 -37.2 -38.3 then -197 dB to the end, auto freeze still on. The same 0.03 input without the loud part plays at -21.6 dB; returning at 0.045 (-20.9 dB) plays at -18 dB. In 4 Voices mode, after the quiet return and a second note, the input moved from 220 to 330 Hz and getMorphedFrame().f0 stayed 220.0.

**Suggested fix.** plugins/innexus/src/processor/processor.cpp, Processor::render, the live confidence gate. Make the amplitude condition protect only the running fade, and only against short bursts: (1) amplitudeOk is true when `!spectralDecay.isActive() || spectralDecay.isFullyDecayed()`; (2) add an int member to Processor (processor.h), liveConfidentFrames_, counting consecutive loaded live frames with f0Confidence >= recoveryThreshold while voice_.isFrozen, set to 0 by any frame below the threshold (a gated frame has confidence 0), on recovery and in setActive(true); amplitudeOk is also true once it reaches 8 (about 93 ms at the 512-sample 44.1 kHz hop). A single noisy frame still cannot interrupt the fade. The hop is the same in seconds at every host rate, so the count needs no rate scaling.

**Failing test.** TEST_CASE("Sidechain signal end: a quieter input after a gap is played again", "[sidechain][signal-end]") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: sidechain mode, 12-partial 220 Hz tone (sum sin(h w)/h, scale 0.3) for 1 s with a note held from 0.5 s, 5 blocks of zeros, then the same tone at scale 0.018 for 2 s. Assert that the output RMS over the last 0.5 s is within 6 dB of a second Processor that received only the 0.018 tone with the same note, and that proc.getAutoFreezeActive() is false. Today: about -37 dB against -21.6 dB, and auto freeze still true.

**Verification.** Round 1, confirmed: processor.cpp:1378-1382 refuses recovery while spectralDecay.isActive() and globalAmplitude < 0.1 x initialAmplitude (processor.h:803); SpectralDecayEnvelope::processBlock only sets fullyDecayed_ and never clears active_ (plugins/innexus/src/dsp/spectral_decay_envelope.h), so the guard outlives the fade it was written to protect from noise, and nothing else expires it. Re-measured on the real Processor with a held note and a 200 ms gap: a return 26 dB below the loud part decays to -197 dB and stays frozen for the whole 8 s (reference -23.2 dB), at two loud levels; returns at -12, -18 and -22 dB recover normally. The poly claim holds too: processor.cpp reads voices_[0] only, and the hunter's 4 Voices probe kept f0 at 220 after the input moved to 330 Hz. Severity is medium, not high: it needs an abrupt stop from a loud level, then a return more than about 22 to 24 dB quieter but still above the -50 dB RMS gate, under the same held note, and it clears on louder input or, in mono, on the next note-on (measured -23 dB at once).

#### INX-038 — Measured: host defaults of eight parameters are not the sound of a fresh instance

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/innexus/src/controller/controller.cpp:257-259, 396-398, 431-434, 492, 635-657`

**Problem.** Release and the ADSR times register linear RangeParameter defaults, but the processor maps the normalized value logarithmically. Master Gain, Evolution Speed and the modulator rates register a default the processor does not start with.

**Consequence.** "Reset to default" in the host or a double click gives another sound than the initial one: 2 dB quieter, a release of 22 instead of 100 ms.

**Evidence.** audit_audibility default check. Master Gain: controller 0.8, processor `masterGain_{1.0f}` (1.94 dB). Release: default 100 in a linear 20..5000 range = 0.016, processor `20*pow(250, value)` = 21.8 ms. ADSR Attack / Decay / Release: 0.0018 / 0.0198 / 0.0198 into `1*pow(5000, value)`. Evolution Speed 0.009 against 0, Mod 1 and Mod 2 Rate 0.0495 against 0.

**Suggested fix.** Put the default of each parameter in one constexpr header used by controller, processor members and component_state.h. In controller.cpp register defaultNormalizedValue as the inverse of the processor's map (log(ms/20)/log(250) for Release, log(ms)/log(5000) for the ADSR times) and let the display use the same map. Choose the processor's sound of today as the default so that new instances do not change.

**Failing test.** TEST_CASE("Innexus: registered defaults equal the processor's initial state"), plugins/innexus/tests/unit/vst/innexus_vst_tests.cpp: take getState of a fresh Processor, send ParameterInfo.defaultNormalizedValue of every writable parameter, render one block, take getState again; the two byte streams decode to equal values within 1e-4.

**Also reported as.** editor-wiring: Log-mapped Release and ADSR time parameters register linear defaults. Release Time and ADSR Attack/Decay/Release are linear RangeParameters, but the processor, display strings and state map norm logarithmically, so defaultNormalizedValue is (default-min)/(max-min) instead of the log norm. Fix proposed there: controller.cpp Controller::initialize and innexus_params.h registerInnexusParams: after creating each of the four parameters set getInfo().defaultNormalizedValue to the log norm (releaseTimeToNormalized(100); log(10)/log(5000); log(100)/log(5000) twice) and call setNormalized with the same value. Update innexus_vst_tests.cpp (around line 185), which computes the default through the linear toPlain. Keep: parameter IDs, normalized-to-sound mapping and saved states unchanged.; parameters: Release Time and ADSR Attack/Decay/Release register linear defaults that the log-mapped DSP reads as other times. These are RangeParameters with a plain default (10/100/100 ms, Release Time 100 ms at parameters/innexus_params.h:105-112), so defaultNormalizedValue is the linear position, while processor, state and display use min*(max/min)^norm. Fix proposed there: In Controller::initialize (controller.cpp) for kAdsrAttackId/kAdsrDecayId/kAdsrReleaseId set getInfo().defaultNormalizedValue = log(ms)/log(5000) with ms = 10/100/100 and call setNormalized with it; in registerInnexusParams (parameters/innexus_params.h) do the same for kReleaseTimeId with releaseTimeToNormalized(100.0f).

**Verification.** Round 1, confirmed: All eight mismatches are in the code: controller.cpp:257 registers Master Gain 0.8 against masterGain_{1.0f} (processor.h:615, state/component_state.h:64), which is 1.94 dB through the linear gain at processor.cpp:2166; innexus_params.h:105-112 and the ADSR times in controller.cpp are linear RangeParameters, while processor_params.cpp:76-84 and 295-322 map the same norm exponentially, so the Release default 0.016 becomes 21.8 ms instead of 100 ms and the ADSR defaults become about 1.0 / 1.2 / 1.2 ms instead of 10 / 100 / 100 ms. Evolution Speed (0.009) and Mod 1 / 2 Rate (0.0495) are registered against processor members at 0 (processor.h:656, 662, 672). The probe does send info.defaultNormalizedValue against an untouched processor (audit_audibility.cpp.txt:805-823) and its result line 13 agrees. Nothing guards it: the SDK's vst3editor.cpp:270-287 replaces the uidesc default-value with the registered default, so a reset in the editor (the default-value modifier click, ccontrol.cpp:287) is affected as well as a host reset, and innexus_vst_tests.cpp:161-168 only checks the linear toPlain. I give medium, not high: a fresh or loaded instance is right because setComponentState sends the true values (controller_state.cpp:60-72), so the wrong value appears only on an explicit reset, and with the initial settings only Master Gain and Release are audible, since ADSR Amount, Evolution Enable and Mod Enable start at 0 and the modulator rates start tempo-synced (processor.h:655-677, 735).

#### INX-039 — Bypass parameter is stored but never applied

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `plugins/innexus/src/processor/processor_params.cpp:70-72`

**Problem.** kBypassId is registered with ParameterInfo::kIsBypass and written to bypass_, but no code in the audio path reads bypass_ (grep of processor/*.cpp finds only the params store and state save/load).

**Consequence.** The host's plug-in bypass button does nothing: the instrument keeps sounding.

**Evidence.** processor_params.cpp:71 `bypass_.store(static_cast<float>(value));` ; the only other uses are processor_state.cpp:313 and 472.

**Suggested fix.** In Processor::render (processor.cpp, master gain section near line 1591) set masterGainSmoother_.setTarget(bypass_ > 0.5f ? 0.0f : masterGain_) so bypass ramps to silence without clicks; apply the same expression at the three masterGainSmoother_.snapTo sites (lines 436, 767, 1096). Notes keep being tracked so no note sticks.

**Failing test.** TEST_CASE "Innexus_Bypass_SilencesOutput", plugins/innexus/tests/unit/processor/: processor with an injected analysis, note on, render non-silent; set kBypassId=1, render 100 ms; assert the following block's peak < 1e-5, then bypass=0 and assert sound returns.

**Verification.** Round 1, confirmed: controller.cpp:252-255 registers ID 0 as a one-step parameter with kIsBypass, which tells the host that the plug-in handles bypass itself (SDK ivsteditcontroller.h:99-102), but Processor::onParam only stores it (processor_params.cpp:70-72) and the only other uses of bypass_ in plugins/innexus/src are the state save and load (processor_state.cpp:313, 472). The master stage uses masterGain_ alone (processor.cpp:1591, 2165) and the silent early return depends only on voices, clocks and the analysis (processor.cpp:1085), so with Bypass = 1 a held note renders unchanged at full level, whatever the other settings. No guard or documented decision was found in the Innexus docs or specs; Iterum, by contrast, removed its bypass parameter so that the DAW does the bypass (iterum plugin_ids.h:55). Medium rather than high: it only shows in hosts that route their bypass button to the flagged parameter instead of bypassing the plug-in themselves, the Innexus editor places no Bypass control (editor.uidesc:44 is only the tag), and bypassing an instrument is an occasional action with track mute as a workaround; the audio stays safe and no state is lost.

#### INX-041 — Evolution and Blend overwrite the nine ADSR parameters, so the ADSR knobs do nothing and show stale values

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `plugins/innexus/src/processor/processor.cpp:1718-1727`

**Problem.** With Evolution or Blend active, every frame rebuild stores the memory-slot interpolated ADSR into the user's parameter atomics (evolution 1719-1727, blend 1788-1796); no message updates the controller.

**Consequence.** Edits of Attack/Decay/Sustain/Release/Amount/Time Scale/Curves are undone at the next rebuild, the knobs show values that are not applied, the slot values stay after the mode is switched off, and getState saves them instead of the user's settings.

**Evidence.** `adsrAttackMs_.store(evoAdsrInterp.adsrAttackMs, ...)` ... `adsrAmount_.store(evoAdsrInterp.adsrAmount, ...)`; same at 1788-1796 with blendAdsrInterp; flushControllerMessages only reports recalled and detected ADSR.

**Suggested fix.** Keep the interpolated values in separate audio-thread members (a Krate::DSP::MemorySlot evoAdsr_ plus a bool active) instead of writing the parameter atomics; in the ADSR setup in render (processor.cpp:690-715) and processor.cpp:463-475 read the override while evolution/blend is active and the atomics otherwise; leave the atomics (and getState) as the user's values.

**Failing test.** TEST_CASE "Innexus_EvolutionAdsr_DoesNotOverwriteParameters", plugins/innexus/tests/integration/: capture two slots with Amount=0.5, set Amount=0 and Attack=200 ms, enable Evolution, play a note and render 1 s; assert getAdsrAmount()==0 and getAdsrAttackMs()==200 and after disabling Evolution the same.

**Also reported as.** frame-pipeline: Evolution and blend overwrite the user's ADSR settings. Each rebuild writes the slots' interpolated ADSR values into the nine parameter atomics themselves (evolution 1719, blend 1788). The controller is not told, and nothing puts the user's values back when the feature is switched off. Fix proposed there: processor.h / processor.cpp: keep the interpolated ADSR in a separate audio-thread MemorySlot with a 'use it' flag, and let onCell read the effective values from it while evolution or blend supplies frames, and from the parameter atomics otherwise. The atomics stay the user's.

**Verification.** Round 1, confirmed: Traced by reading, no render made: once per hop while a voice sounds, processor.cpp:1719-1727 (evolution) and 1788-1796 (blend) store the slots' interpolated ADSR into the same nine atomics that onParam writes (processor_params.cpp:294 on), that the envelope setup reads (processor.cpp:692-712) and that getState saves (processor_state.cpp:409 on). An ADSR edit therefore lasts at most one hop, nothing restores the user's values when the mode goes off, and no message is raised, unlike recall (recalledAdsrPending_, processor.cpp:920), so the knobs go stale and a project saved then reloads with slot values. Part of it is intended: archived spec 124 FR-016/FR-017 and task T041 ask for the slots' ADSR to drive the envelope during morph/evolution and to be wired to the processor atomics, so 'the knobs do not shape the sound while the mode runs' is largely the design; the lost user values, the stale knobs and the changed saved state are not described there. Scope is narrower than the finding says: evolution needs at least two occupied slots (evolution_engine.h:181), blend needs an occupied slot with weight above 0 (harmonic_blender.h:225 and the slotWeightSum check; live-only blend writes nothing), nothing is written in silence after the clocks stop (processor.cpp:1084-1099), and slots captured with the current ADSR give the same values until the user edits it. Medium because both modes are opt-in and the override itself is specified, but the size can be large when it applies, for example Amount 0 by the user against Amount 1 in the slots.

#### INX-043 — Switching Resonance Type to Waveguide on a sounding voice makes the physical path silent, also for later hits of the same key

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:1551-1559`

**Problem.** The crossfade into the waveguide never starts the string. WaveguideString has a loop length only after noteOn(), and silence() sets it to 0, after which process() returns 0. A note that started on Modal never called noteOn, so the fade goes to a dead string. A new hit of the same key counts as a retrigger and skips noteOn too.

**Consequence.** Changing or automating Resonance Type from Modal to Waveguide under a held note fades the physical sound to silence after 23 ms. It stays silent with every exciter until a different key is played.

**Evidence.** The switch block sets only crossfadeActive / From / To / samples; waveguide_string.h process(): `if (!prepared_ || bridgeDelayFloat_ < static_cast<float>(kMinDelaySamples)) return 0.0f;`. Measured rms while held on modal / after the switch / same key again / other key: Residual 0.0308 / 0 / 0 / 0.259; Impact 0.549 / 0 / 0 / 0.251; Bow 0.0547 / 0 / 0 / 0.332.

**Suggested fix.** processor.cpp, Processor::render, the loop that sets v.crossfadeActive: when targetResonanceType == 1, start the string first with the voice's current pitch: `v.waveguideString.noteOn(midiNoteToFrequency(v.midiNote) * semitonesToRatio(v.pitchBendSemitones + v.expressionTuning), v.velocityGain);`. Set its stiffness, pick position, decay and brightness from the atomics before the call. In initVoiceForNoteOn, treat a retrigger whose activeResonanceType_ differs from the new resonanceType as a new note for the string.

**Failing test.** TEST_CASE("Innexus_ResonanceTypeSwitch_WaveguideSoundsOnHeldNote") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp: Modal + Bow, hold key 57 for 0.3 s, set kResonanceTypeId to 1.0, render 0.3 s. Assert that the rms of the last 4000 samples is > 0.01; then play key 57 again and assert the same. Today both are 0.

**Verification.** Round 1, confirmed: processor.cpp:1551-1559 only arms the crossfade fields; the only WaveguideString::noteOn call in the plugin is processor_midi.cpp:329-334, gated on resonanceType == 1 at note-on, and there is no retune() call, so a voice started on Modal after silence() (innexus_voice.h:269, which zeroes bridgeDelayFloat_) makes waveguide_string.h process() return 0 for any excitation: the 23 ms fade ends in a silent physical path. The same-key part is true only while the voice is still active: isRetrigger = voice.active && same note (processor_midi.cpp, top of initVoiceForNoteOn), and processor.cpp clears v.active when releaseGain < 1e-6, which is about 1.4 s after note-off at the default 100 ms release (13.8 time constants), so the finding's 'until a different key is played' is overstated, although a same-key repeat faster than that stays silent. A voice whose string was last played by an earlier Waveguide note and not silenced since would instead resume at that old note's loop length. The rms values in the finding are not in specs/innexus-audit/probes, so I rely on the code trace, not on them. Medium, not high: it needs Physical Model Mix > 0 (default 0, component_state.h:145) and a Resonance Type change under a sounding note, the harmonic oscillator path keeps sounding, and a fresh note recovers; but it makes the held-note Modal to Waveguide crossfade useless, and the existing crossfade tests miss it because they pluck the string by hand (waveguide_integration_test.cpp:184-195).

#### INX-048 — Body resonance keeps the previous note's state when a voice ends, and plays it at the start of the next note

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:2096-2134`

**Problem.** Both voice-end branches reset the oscillator bank and the residual synth, but not bodyResonance. The release envelope is applied after the body, so the body still holds the full-level ring when the voice stops being processed. initVoiceForNoteOn does not clear it either.

**Consequence.** With Body Mix above 0, the first note on a reused voice starts with a burst of the previous note's body tone, of a different pitch and with no attack. It can be louder than the note itself.

**Evidence.** Voice end: `v.oscillatorBank.reset(); v.transitionSamplesRemaining = 0; v.residualSynth.reset();`; grep finds bodyResonance.reset() only in InnexusVoice::reset. Measured, body mix 1, material 0.5: the first note's ring peaks at 0.0436; after its release and 1 s of exact silence, a second note with no excitation at all outputs a 0.0966 peak, first sample 0.0176.

**Suggested fix.** body_resonance.h: add `void clearState() noexcept`, holding the filter, crossover and FDN clearing part of reset() without restorePreparedParams(), and let reset() call it. processor_midi.cpp, initVoiceForNoteOn: record `const bool wasActive = voice.active;` before it is set, and call voice.bodyResonance.clearState() when !wasActive. Do not use reset(): it also returns Body Mix to 0, and the new note would start dry until the next parameter tick.

**Failing test.** TEST_CASE("Innexus_BodyResonance_NoTailFromThePreviousNote") in plugins/innexus/tests/unit/processor/body_resonance_integration_tests.cpp: body mix 1, mix 1, harmonics 0, release 20 ms, source with zero residual; play key 45 with Impact for 6400 samples, release, render 1 s (silent); switch to the Residual exciter and play key 45 again. Assert that the peak of the next 6400 samples is < 1e-5. Today 0.0966.

**Verification.** Round 1, confirmed: Traced: both voice-end branches (processor.cpp:2096-2134) reset the oscillator bank and the residual synth only, inactive voices are skipped (processor.cpp:1583, 1916), and initVoiceForNoteOn (processor_midi.cpp:130-345) clears the modal bank through setModes but never touches bodyResonance; the only reset is InnexusVoice::reset (innexus_voice.h:272), called from processor.cpp:219 and not per note. The body runs at processor.cpp:2039, before the release / ADSR gain, so its biquads and FDN stop at their ungated level and resume on the next note of that voice however long the silence was; I found no comment or doc that declares this intended. The impact is smaller than stated: it needs Body Mix and Physical Model Mix above 0 (Body Mix defaults to 0, component_state.h:164), the ring is at the fixed body-mode frequencies and not at the previous note's pitch, and 'louder than the note' comes from a second note with no excitation at Body Mix 1 on key 45, whose 110 Hz fundamental sits on a body mode at Size 0.5. My own simplified arithmetic model (modal path only, 1/n partials, struck notes held 0.1-0.4 s, no plugin render) puts the carried ring at about -39 to -79 dB below the note peak with the Tuned Drum, Struck Marimba, Plucked Guitar and Music Box body settings, and at -10 to -51 dB at Body Mix 1. I did not rerun the 0.0966 measurement in the plugin (a hook blocks builds), and sustained Bow notes, which keep driving the body until release, were not modelled and could carry more.

#### INX-049 — Physical Model Mix is not smoothed: each change is a step on the sounding resonator

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:1145-2047`

**Problem.** callPhysModelMix_ is read from the atomic once per 512-sample reference cell and used unchanged for every sample of that cell. Harmonic Level, Residual Level and Master Gain all have per-sample smoothers; the mix has none.

**Consequence.** Turning or automating Physical Model Mix while a note rings clicks, and a slow move gives zipper noise at 86 steps per second.

**Evidence.** `callPhysModelMix_ = physModelMix_.load(std::memory_order_relaxed);` ... `PhysicalModelMixer::process(0.0f, resContrib, physicalSample, physModelMix)`. Measured on a quiet modal ring: mix 0 -> 1 jumps from 0.00000 to -0.64225 in one sample (largest normal step 0.0556); the worst 1 -> 0 step over 8 positions is 0.707.

**Suggested fix.** processor.h: add OnePoleSmoother physModelMixSmoother_, configured in setupProcessing like harmonicLevelSmoother_. processor.cpp, syncLevelSmoothers: set its target from physModelMix_ and snap it in the `snap` branch. In render's sample loop advance it once per sample beside harmonicLevelSmoother_.process(), and pass that value to PhysicalModelMixer::process. A settled value of exactly 0 must stay exactly 0, so mix 0 stays bit-exact.

**Failing test.** TEST_CASE("Innexus_PhysModelMix_MoveDoesNotClick") in plugins/innexus/tests/integration/test_physical_model_output_levels.cpp: Modal + Impact, source partials 0.05 / n, decay 5 s, harmonics 0, key 45; ring at mix 0 for 6400 samples, set the mix to 1, render 6400; repeat from 1 to 0 at 8 positions 512 samples apart. Assert that the largest step after the change is < 2 x the largest step of the steady ring at mix 1 (0.056). Today 0.642 and 0.707.

**Verification.** Round 1, confirmed: Traced by reading: processor.cpp:1145 copies the atomic at the reference-cell tick, :1176 hands it to the sample loop and :2046 passes it to PhysicalModelMixer::process, which is a stateless linear blend (physical_model_mixer.h), so a move steps the output by delta mix x (physical - residual) x velocity and master gain; syncLevelSmoothers (:2262) covers only the two levels, brightness and transient emphasis, and nothing after the mixer hides the step. It is not intended: specs/_archive_/127-modal-resonator-bank/spec.md:106 promises that a rapid sweep of the mix 'produces smooth blending without artifacts'. I did not reproduce 0.642 and 0.707: they are not in specs/innexus-audit/probes/, the hunter's surviving probe looks only 64 samples past the change and reads 0.00000 because the tick comes later, and the build guard stopped a new probe; the size is plausible, since a 0 to 1 jump steps by the full momentary value of the ring. The committed probe is milder with the Residual exciter: audit_accuracy-results.txt:5194-5202 gives a click only 4.5 dB (0 to 1) and 3.4 dB (1 to 0) over the background, both rated ok. Medium because it is heard only while the mix moves on a sounding resonator, and a 1 s full sweep gives steps of about 0.012 x the ring (an estimated -39 dB relative to it, 86 per second); only an abrupt jump on a clean Impact ring gives the large click.

#### INX-061 — Residual SC-003 SRR test is a tautology and feeds the analyzer a phase production never supplies

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/processors/residual_analyzer_tests.cpp:336-459`

**Problem.** The 30 dB SRR is computed from a residual the test builds itself by subtracting its own true-phase sines from harmonics + noise at -30 dB, so ResidualAnalyzer takes no part in it; the companion pure-sine case hands analyzeFrame a hand-made sine-convention phase (0), not a phase from the tracker.

**Consequence.** The analyzer can subtract with the wrong phase (production passes STFT bin phase, resynthesizeHarmonics uses sin) and both tests stay green while the residual contains the harmonics.

**Evidence.** test: "residual[i] = buffer[i] - resynthHarmonics[i];" ... "REQUIRE(srr >= 30.0f);"; analyzer: "output[n] += amp * std::sin(phi + omega * static_cast<float>(n));"; tracker: "np.phase = peakPhases_[pidx];" from spectrum.getPhase(b).

**Suggested fix.** dsp/tests/unit/processors/residual_analyzer_tests.cpp: replace the recomputation with a case that obtains the HarmonicFrame from STFT -> PartialTracker -> HarmonicModelBuilder and measures only analyzeFrame output; fix ResidualAnalyzer::resynthesizeHarmonics (residual_analyzer.h:175) phase/bin handling until it passes.

**Failing test.** TEST_CASE("ResidualAnalyzer removes harmonics described by PartialTracker phases"), residual_analyzer_tests.cpp: for a 220 Hz 10-harmonic signal (no noise, several start phases) tracked by the real tracker, analyzeFrame(signal, frame).totalEnergy is at least 30 dB below analyzeFrame(signal, emptyFrame).totalEnergy.

**Verification.** Round 1, confirmed: The SRR in residual_analyzer_tests.cpp:414-446 is computed from a residual the test subtracts itself with its own zero-phase sines; the analyzer is called only afterwards and checked with totalEnergy < harmonicRMS. Production passes the tracker's STFT bin phase (partial_tracker.h:428, 840) into a sin() resynthesis (residual_analyzer.h:178-198) from sample_analyzer.cpp:414, so the test cannot see the mismatch; the accuracy probe reads -1.4 dB of cancellation with the tracker phase against -104 dB with the right one. It is a test gap over a real defect, which is rated on its own.

#### INX-066 — Resonator switching is tested with a crossfade re-implemented inside the test

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp:184-330`

**Problem.** Both "Resonance crossfade ... no click" cases build their own equal-power fade with gain matching on bare DSP objects and never call Processor; the bar is maxDelta < 2.0, and no processor test switches Resonance Type on a sounding voice.

**Consequence.** A real switch that clicks or leaves the physical path silent passes.

**Evidence.** "out = oldOut * std::cos(t * kPi / 2.0f) + newOut * gainMatch * std::sin(t * kPi / 2.0f);" ... "REQUIRE(maxDelta < 2.0f);"

**Suggested fix.** Replace with processor-level cases and fix the switch in processor.cpp so the incoming resonator is prepared and tuned (note-on state) when Resonance Type changes on a sounding voice.

**Failing test.** TEST_CASE("PM: switching Resonance Type on a held note keeps the physical path sounding"), test_physical_model_output_levels.cpp: hold a note at mix 1, switch Modal -> Waveguide, render 0.5 s, strike the key again; RMS after both is > -40 dBFS and max sample step during the switch <= 1.5 x the steady-state max step.

**Verification.** Round 1, confirmed: Both crossfade cases (waveguide_integration_test.cpp:184-330) re-implement the fade of processor.cpp:1990-2025 on bare DSP objects and never call Processor, and no processor test changes kResonanceTypeId on an already sounding voice (test_physical_model_output_levels.cpp only sets it before noteOn). The gap covers a live path: the switch at processor.cpp:1551-1560 never calls waveguideString.noteOn, which happens only at note-on (processor_midi.cpp:329-334). It is a test gap with no effect of its own, so medium (a trap) rather than high.

#### INX-067 — No click test for voice steal or note retrigger

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/transition_crossfade_tests.cpp:267-330`

**Problem.** The transition cases play three notes in 4-voice mode (no steal) and test source switch and freeze release only; the "voice steal" case in waveguide_integration_test.cpp:105-135 is a bare WaveguideString asserting hasOutput; the hard-retrigger ADSR case checks only that the first 20 samples are quieter.

**Consequence.** Clicks on stolen or retriggered notes are not measured anywhere.

**Evidence.** "constexpr int kNotes[3] = {57, 60, 64};" with voiceMode 0.5 (4 voices); waveguide steal: "if (out != 0.0f) hasOutput = true;".

**Suggested fix.** Add the cases to transition_crossfade_tests.cpp using TransitionFixture; fix the steal/retrigger crossfade in processor.cpp so the outgoing bank keeps the old note gain.

**Failing test.** TEST_CASE("Steal and retrigger add no step"), transition_crossfade_tests.cpp: 4 voices, velocities 1.0, fifth note at velocity 0.1 (and a mono retrigger 1.0 -> 0.1); max |x[n]-x[n-1]| in the 20 ms after the note-on <= 1.2 x the steady-state maximum.

**Verification.** Round 1, confirmed: transition_crossfade_tests.cpp names steal/retrigger in its header, but its two cases (lines 208-345) cover only freeze release and source switch, with three notes in 4-voice mode; the 'voice steal' case (waveguide_integration_test.cpp:105-135) is a bare WaveguideString asserting non-zero output. The hard-retrigger ADSR case checks only the first 20 samples' level (test_adsr_envelope.cpp:311-321), and the block_rate dense-mono scenario compares block sizes, not step size. This is missing coverage of a common path, not a shipped defect in itself.

#### INX-068 — No test compares resynthesis with its source beyond the fundamental

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/sample_load_e2e_tests.cpp:544-655`

**Problem.** The e2e cases assert numPartials >= 3, a loosely bounded F0 and more energy at 440 Hz than at 300 / 1000 Hz; no case compares harmonic amplitudes, residual level, or a low multi-harmonic note with the input.

**Consequence.** Missing low-note harmonics, wrong partial amplitudes and a residual at the wrong level all pass.

**Evidence.** "REQUIRE(midFrame.numPartials >= 3);" and "REQUIRE(magAt440 > magAt300 * 2.0f);"

**Suggested fix.** Add source-vs-output cases to sample_load_e2e_tests.cpp; fix the analysis in plugins/innexus/src/dsp/sample_analyzer.cpp and dsp partial_tracker / residual headers until they pass.

**Failing test.** TEST_CASE("E2E: a 82 Hz sawtooth plus noise resynthesises its harmonics and noise floor"), sample_load_e2e_tests.cpp: play the root key; harmonics 1-20 are each within 3 dB of the source relative to harmonic 1, and the between-harmonics noise power is within 3 dB of the source.

**Verification.** Round 1, confirmed: The multi-harmonic E2E case asserts numPartials >= 3, a conditional F0 window and CHECK(partial1 >= partial2) (sample_load_e2e_tests.cpp:569-595), and the tonal case only compares 440 Hz with 300/1000 Hz (lines 638-652). The other E2E and analyzer cases are pitch, plumbing, a hidden [.real] file test or a diagnostic, and none compares harmonic amplitudes or residual level with the source. It is a real verification gap, but a test gap rather than a user-visible defect.

#### INX-069 — Offline and live analysis are never run on the same signal

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp:141-170`

**Problem.** No test feeds one signal to SampleAnalyzer and LiveAnalysisPipeline and compares globalAmplitude, noisiness, partial amplitudes or residual energy; live tests check F0 and confidence, and the residual cases only >= 0 or non-silent.

**Consequence.** Sidechain mode can differ from sample mode by tens of dB in level or residual without a red test.

**Evidence.** "REQUIRE(frame.f0 == Approx(440.0f).margin(30.0f));" and "REQUIRE(residualFrame.totalEnergy >= 0.0f);" (line 503).

**Suggested fix.** Add the comparison case and align the scaling in plugins/innexus/src/dsp/live_analysis_pipeline.cpp (FFT magnitude / RMS normalisation) with sample_analyzer.cpp.

**Failing test.** TEST_CASE("Live and offline analysis agree on level and residual for one signal"), live_analysis_pipeline_tests.cpp: 220 Hz 8-harmonic tone plus -30 dB noise at 44.1 kHz; median globalAmplitude, noisiness and residual totalEnergy of the two paths agree within 2 dB, 0.1 and 3 dB.

**Verification.** Round 1, confirmed: No test TU feeds one signal to both SampleAnalyzer and LiveAnalysisPipeline: the live tests (live_analysis_pipeline_tests.cpp, live_analysis_rate_tests.cpp) use only the live path, with residual bars of > 0 or >= 0 (lines 204, 503, 748-756), and the analyzer tests use only the offline path. Only the audit probe (specs/innexus-audit/probes/audit_accuracy) compares the two, and it is not a permanent test. The tens-of-dB consequence belongs to the separate analysis findings; this one is the coverage gap.

#### INX-070 — Peak interpolation on linear magnitudes puts the partials of a clean tone up to 14 cents off pitch

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:421-440`

**Problem.** appendPeaks fits the parabola to linear magnitudes. For a Blackman-Harris window that is biased by up to 0.033 bin in frequency and -0.25 dB in level; a parabola through log magnitudes is almost exact for this window. The bias goes into relativeFrequency and inharmonicDeviation, and the oscillator bank plays it.

**Consequence.** At the default Inharmonicity of 100 %, the lowest partials of a harmonic sound are played detuned by a few to 14 cents, each by a different amount, so a 200 Hz source sounds slightly out of tune and beats.

**Evidence.** `const float interpolatedBin = parabolicInterpolation(magLeft, mag, magRight, static_cast<float>(b));`. Measured on a full-scale sine: error -0.0326 bin at offset 0.25, level -0.25 dB at offset 0.5 (both windows). Raw tracker on a 205 Hz sine: +11.6 cents. SampleAnalyzer on a 185 Hz tone: harmonic 1 at -14.0 cents, harmonic 2 at +4.6 cents. Log-magnitude parabola on the same spectra: worst 0.0032 bin and 0.032 dB.

**Suggested fix.** partial_tracker.h, appendPeaks: take l, c, r = std::log of max(magLeft, mag, magRight each, 1e-12f), delta = 0.5f*(l - r)/(l - 2*c + r), interpolatedBin = b + delta, peakAmp = std::exp(c - 0.25f*(l - r)*delta). Leave spectral_utils.h parabolicInterpolation alone, other code uses it.

**Failing test.** TEST_CASE("PartialTracker: peak frequency and level are unbiased between bins") in dsp/tests/unit/processors/partial_tracker_tests.cpp: full-scale sines at bins 40.0 to 40.5 in steps of 0.05, 1024 points, Blackman-Harris; assert a frequency error < 0.006 bin and a level error < 0.05 dB.

**Also reported as.** lit-partials: Peak interpolation fits the parabola to linear magnitudes; the published method uses log magnitudes. Smith interpolates peaks in dB, because a Gaussian window transform is exactly a parabola on a dB scale, and Abe and Smith define the QIFFT method on the log amplitude, with a zero-padded FFT. appendPeaks uses linear magnitudes and no zero padding. The Blackman-Harris lobe is close to a Gaussian, so the log form is almost unbiased even without zero padding, and the linear form is not. Fix proposed there: dsp/include/krate/dsp/processors/partial_tracker.h, appendPeaks: l, c, r = std::log(std::max(x, 1e-12f)) of magLeft, mag, magRight; delta = 0.5f*(l - r)/(l - 2*c + r); interpolatedBin = b + delta; peakAmp = std::exp(c - 0.25f*(l - r)*delta). Leave parabolicInterpolation in spectral_utils.h alone.; july-regressions: WI-14 never decided: peak interpolation still fits the parabola to linear magnitude, up to 12.5 cents off. Peak frequency is interpolated from linear bin magnitudes; the July plan's threshold for acting was a bias above 5 cents, and no decision is recorded. Fix proposed there: PartialTracker::detectPeaks (and the long-window peak scan used by processDualFrame): pass std::log(std::max(m, 1e-12f)) of the three magnitudes to parabolicInterpolation and recover the peak amplitude as exp of the log-domain peak height. Then re-run partial_tracker_tests and review Innexus analysis golden changes.; measured: Measured: partial frequencies read 5 to 9 cents flat because the peak parabola is fitted to linear magnitudes. appendPeaks passes linear magnitudes to parabolicInterpolation. A window's main lobe is close to a parabola in dB, not in linear magnitude, so the estimate is biased by up to several cents, depending on where the peak lies between bins. Fix proposed there: partial_tracker.h appendPeaks: take log(max(mag, 1e-12)) of the three bins for the bin offset and exp() of the interpolated value for the amplitude. Leave spectral_utils.h unchanged, YIN uses it too.

**Verification.** Round 1, confirmed: appendPeaks passes linear magnitudes to parabolicInterpolation (partial_tracker.h:423-424, spectral_utils.h:107-118) and matched partials take that frequency as is. The stored probe reads -5.9 cents at 220 Hz and about 0.6 with log magnitudes (audit_accuracy-results.txt); the July plan lists it as WI-14 verify-first, above its 5 cent threshold now.

#### INX-071 — A track keeps running in voiced frames when the harmonic sieve rejects its peak, so noise passes the sieve and carries a stale harmonic index

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:826-846`

**Problem.** Only births need a harmonic index. A matched peak with peakHarmonicIndex_ 0 continues and inherits the track's old index, so tracks born in unvoiced frames, or under the F0 of the previous note, stay for as long as any peak lies within 5 % of them, which in hiss at high frequencies is always the case.

**Consequence.** Noise and leftovers of the previous note are resynthesised as extra partials during voiced notes, several may share one harmonic index, and with Inharmonicity at 0 % an index-0 partial is played at 0 Hz.

**Evidence.** `np.harmonicIndex = peakHarmonicIndex_[pidx] != 0 ? peakHarmonicIndex_[pidx] : prev.harmonicIndex;`. Measured live, 220 Hz note in hiss at -25 dBFS RMS: 12 to 67 partials per voiced frame lie more than half a harmonic from their index, at -17 to -25 dB relative to the total. With hiss at -45 dBFS, in the second voiced frame of the note 25 partials have index 0, at -9.9 dB relative to the total.

**Suggested fix.** partial_tracker.h: in matchTracks, when the frame is voiced, set the cost of every peak with peakHarmonicIndex_ 0 to kForbiddenCost (pass f0.voiced in), so its track falls into the existing 4-frame grace fade and dies. Unvoiced and polyphonic frames keep today's behaviour.

**Failing test.** TEST_CASE("PartialTracker: a track the sieve rejects fades out in voiced frames") in dsp/tests/unit/processors/partial_tracker_tests.cpp: 10 unvoiced frames of a 220 Hz tone plus a steady 333 Hz sine, then 10 voiced frames with F0 = 220; assert that no active partial lies within 10 Hz of 333 Hz after the sixth voiced frame.

**Verification.** Round 1, confirmed: matchTracks gates on 5 % frequency distance and amplitude, never on peakHarmonicIndex_ (partial_tracker.h matchTracks); only births are filtered in voiced frames (line 910) and a continued rejected peak inherits the old index (842-844). With index 0 computePartialFrequency (harmonic_oscillator_bank.h:1319-1322) gives deviation*amount*pitch, so 0 Hz at Inharmonicity 0 %; the quoted noise-partial counts were not re-measured.

#### INX-074 — The offline polyphony guard counts F0 values of passages below the noise gate, so a quiet hum in the tail re-references the whole sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:437-460`

**Problem.** YIN runs on the raw audio, so gated blocks (no partials) still deliver a confident F0 of whatever is under the noise floor. voicedF0s takes every frame with f0Confidence > 0.3, without looking at its level or partial count.

**Consequence.** A clean note followed or preceded by a longer quiet passage with mains hum is re-analysed with the reference F0 of the hum and then plays more than two octaves too high.

**Evidence.** Code: `if (fr.f0 > 0.0f && fr.f0Confidence > 0.3f) voicedF0s.push_back(fr.f0);`. Measured: 1 s decaying 220 Hz note alone: pass 1, F0 220; the same note followed by 2 s of 50 Hz hum with peak 0.0005 (-66 dBFS): pass 2, F0 50.0 Hz in all 257 frames; the same with the hum first. With digital silence or noise at -80 dBFS instead the guard stays off.

**Suggested fix.** analyzeOnThread: push a frame into voicedF0s and noisyVals only if it has a partial with amplitude > 0 and its globalAmplitude is at most 40 dB below the loudest frame's. Better still, weight the median and the quartiles by globalAmplitude.

**Failing test.** TEST_CASE("SampleAnalyzer: a quiet hum after a note does not change its reference F0") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 1 s of 220 Hz, 20 harmonics, decay 0.25 s, then 2 s of a 50 Hz sine with peak 0.0005; asserts that the first 40 frames have f0 within 1 % of 220 (today 50.0).

**Verification.** Round 1, confirmed: voicedF0s takes every frame with confidence > 0.3 with no level or partial check (sample_analyzer.cpp:437-441), and YIN runs on the ungated raw audio (:373). A probe with a 1 s 220 Hz note plus 2 s of 50 Hz hum (peak 0.0005, also 0.0001), hum before or after, gave pass 2 with f0 50.0 in all 257 frames and first relativeFrequency 4.39, so the note plays over two octaves high. It needs a quiet periodic passage that is long relative to the note.

#### INX-075 — The guard reads the reference F0 from the loudest frame, but at the attack that frame has no partial amplitudes yet

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:500-535`

**Problem.** For a plucked or struck sound the loudest frame is one of the first three, where the model builder has set every partial younger than 3 frames to amplitude 0. The multi-pitch detector then sees only zeros, returns nothing, and the median YIN F0, the value the guard has just called unreliable, becomes the reference.

**Consequence.** A plucked chord gets another reference than the same chord sustained, so it plays two and a half octaves off from it.

**Evidence.** Code: `if (analysis->frames[i].globalAmplitude > bestGlobalAmp)` ... `peakAmps[i] = bestFrame.partials[i].amplitude;`. Measured, 220 / 277.2 / 329.6 Hz triad, pass 2 in both cases: sustained, referenceF0 324.5 Hz; with a 0.6 s exponential decay, 55.0 Hz.

**Suggested fix.** analyzeOnThread: choose the best frame by the energy of its partials (sum of amplitude squared) instead of globalAmplitude, which skips frames without mature partials.

**Failing test.** TEST_CASE("SampleAnalyzer: a plucked chord gets the reference F0 of the sustained chord") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: the triad above for 2 s, once steady and once with exp(-t / 0.6); asserts that frames[86].f0 of both is equal within 3 % (today 324.5 and 55.0).

**Verification.** Round 1, confirmed: The best frame is chosen by globalAmplitude (sample_analyzer.cpp:502-511), while HarmonicModelBuilder zeroes the amplitude of partials younger than 3 frames (harmonic_model_builder.h:176-180), so an attack frame gives MultiPitchDetector only zeros and the median YIN F0 stays. A probe triad with 0.6 s decay picked frame 0 and got 55.1 Hz, the sustained one picked frame 105 and got 546 Hz. The sustained value is no better, since the multi-pitch detector is documented as untrustworthy (polyphonic-f0-design-notes-2026-07.md section 4), so the proposed fix alone would not give a correct reference.

#### INX-076 — The polyphony guard treats a pitch glide or a wide vibrato of a single voice as polyphony

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:445-458`

**Problem.** The only instability measure is the interquartile range of F0 over the file, more than 10 % of the median. That is the range of a melody, a slide or a bend; it does not tell a smooth F0 path from the frame-to-frame jumps that polyphony causes.

**Consequence.** A monophonic glide loses the harmonic sieve and the per-partial bandwidth and gets one fixed F0 for the whole file, so its glide is played back, while a glide just below the limit is flattened to the played key.

**Evidence.** Code: `float iqrRatio = (q3 - q1) / std::max(medianF0, 1.0f); ... bool f0Unstable = (iqrRatio > kInstabilityThreshold);` with 0.1f. Measured, clean 20-harmonic saw: 4 semitones in 2 s: pass 2, F0 265.0 Hz for all frames; one octave in 2 s: pass 2, 273.0; 150-cent vibrato at 5.5 Hz: pass 2, 198.5 (tone centre 220); 100-cent vibrato: pass 1.

**Suggested fix.** analyzeOnThread: replace the quartile test by the share of consecutive voiced frames whose F0 differs by more than 6 %, and call the F0 unstable above 10 % of the frames. Glides and vibrato move less than that per 11.6 ms frame; two-tone YIN flips move more.

**Failing test.** TEST_CASE("SampleAnalyzer: a glide of one voice keeps its F0 track") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 2 s, 20 harmonics, 220 Hz rising 4 semitones; asserts that the F0 of the frame at 0.3 s and that at 1.8 s differ by at least 3 semitones (today both 265.0).

**Also reported as.** measured: Measured: a monophonic glide is flattened to one fixed F0 in the offline analysis. Pass 2 starts when the spread of the F0 values exceeds 10 % of the median. That is true for any glide or wide vibrato of one voice. Pass 2 then gives every frame one reference F0 with confidence 1 and no harmonic sieve. Fix proposed there: sample_analyzer.cpp: count frame-to-frame F0 jumps instead of the overall spread. Treat the sound as polyphonic only if more than about 10 % of neighbouring confident frames differ by over 1 semitone, or confidence is low in most frames.

**Verification.** Round 1, confirmed: The only instability test is IQR/median > 0.1 (sample_analyzer.cpp:450-458), which a smooth single-voice path satisfies. A probe gave pass 2 with one fixed F0 for a 4 semitone glide (243.3 Hz), a 12 semitone glide (302.3) and a 150 cent vibrato (210.5), while 1-2 semitones and 100 cents stayed in pass 1. The movement survives in relativeFrequency, but the sieve, bandwidth, F0 track and correct harmonicIndex are lost (:604-617), and no comment or doc treats glides as intended.

#### INX-077 — A sample shorter than 4096 analysis samples (93 ms) gets no pitch at all

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:369-374`

**Problem.** YIN runs only if a full 4096-sample window exists, although YinPitchDetector::detect accepts shorter input. Without it every frame has f0 0 and confidence 0, and the partials keep their frequency in Hz in relativeFrequency.

**Consequence.** A short blip, percussion hit or single-cycle style sample loads without an error, but its oscillator frequencies are note frequency times some hundreds, above Nyquist, so the harmonic part is silent.

**Evidence.** Code: `if (yinLength >= kYinWindowSize) { f0 = yin.detect(&audioData[yinStart], yinLength); }`. Measured, 440 Hz saw: 50 ms gives 3 frames and 80 ms gives 5 frames, 0 of them voiced, relativeFrequency 438.7 to 439.8; 100 ms gives 7 of 7 voiced.

**Suggested fix.** analyzeOnThread: lower the condition to `yinLength >= kShortWindowConfig.fftSize` and pass yinLength; detect() uses min(numSamples, windowSize) and limits the lag range to half of it.

**Failing test.** TEST_CASE("SampleAnalyzer: an 80 ms tone has a pitch") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 80 ms of a 440 Hz, 10-harmonic tone; asserts that every frame has f0 within 1 % of 440 and f0Confidence >= 0.3 (today 0 and 0).

**Verification.** Round 1, confirmed: YIN is skipped unless yinLength >= 4096 (sample_analyzer.cpp:371-374) although detect() accepts shorter input (yin_pitch_detector.h:193-195), and a probe gave 0 voiced frames at 50 and 80 ms and 7 of 7 at 100 ms. Unvoiced partials keep Hz in relativeFrequency (partial_tracker.h:857-860, about 439 in the probe), and sample playback also rejects confidence 0 frames at the gate (processor.cpp:1621-1625), so the harmonic part has no usable pitch. It only affects samples under about 93 ms.

#### INX-078 — Notes just above 2 kHz (C7) are reported as unpitched because a dip at the range edge ends the search

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `dsp/include/krate/dsp/processors/yin_pitch_detector.h:270-272`

**Problem.** The search begins at tau = 22. For a tone of about 2000 to 2150 Hz the first dip is at that edge; its interpolated frequency is above maxF0_, and detect() returns unvoiced instead of going on to the next period multiple, which gives a usable F0 for higher notes (2T, then octave-corrected by the validator).

**Consequence.** Samples of C7 and its neighbours are analysed with confidence 0 and do not play; live they fall back to the poly path at half the pitch, while 2.3 kHz works.

**Evidence.** Code: `if (frequency < minF0_ || frequency > maxF0_) { return applyStabilityFeatures(0.0f, 0.0f); }`. Measured offline F0 / confidence: 1900 Hz 1902 / 1.00; 2013 Hz 0 / 0.00; 2093 Hz 0 / 0.00; 2133 Hz 0 / 0.00; 2260 Hz 2260 / 1.00; 4028 and 4186 Hz 0 / 0.00.

**Suggested fix.** detect(): when the interpolated frequency is above maxF0_, continue the lag search after this valley instead of returning; give up only if no later valley qualifies.

**Failing test.** TEST_CASE("SampleAnalyzer: notes around C7 have a pitch") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 0.5 s tones {1, 0.2, 0.1} at 2013, 2093 and 2133 Hz; asserts f0Confidence >= 0.3 in frame 20 and an F0 within 1 % of the tone or of its half (today 0).

**Verification.** Round 1, confirmed: In yin_pitch_detector.h minTau is floor(fs/maxF0) = 22, so a period just under 22 gives a valley at the edge, parabolic interpolation yields a frequency above maxF0_ = 2000, and line 270 returns unvoiced without searching further; sample_analyzer.cpp:214 uses that default. Higher tones can still lock on 2T, so the gap is a narrow band just above 2 kHz. The 2000 Hz ceiling is a declared default (FR-014) and the measured F0 values were not re-run, but the mechanism follows from the code; it is an edge case.

#### INX-079 — DC removal at 40 Hz on top of the 30 Hz high-pass lowers the fundamental of bass notes by up to 4 dB in the analysed signal

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/pre_processing_pipeline.h:60`

**Problem.** The DC estimator is a one-pole low-pass at 40 Hz that is subtracted, so it is a second high-pass inside the instrument's stated F0 range (from 40 Hz). Its output is what the STFTs measure, and nothing compensates the loss.

**Consequence.** Sampled or sidechained bass is resynthesised with a weaker fundamental than the source.

**Evidence.** Code: `static constexpr float kDcEstimatorFreqHz = 40.0f;`. Measured loss of a steady sine through DC removal and high-pass: 41 Hz -4.0 dB, 55 Hz -2.2 dB, 82 Hz -1.0 dB, 110 Hz -0.6 dB.

**Suggested fix.** Set kDcEstimatorFreqHz to 5 Hz; the 30 Hz Butterworth stage still removes the DC that is left, and the estimator starts at the first sample. Check the 13 ms convergence test and adapt its time only if the combined output misses it.

**Failing test.** TEST_CASE("PreProcessingPipeline: a low E keeps its level") in plugins/innexus/tests/unit/processor/pre_processing_pipeline_tests.cpp: 2 s sine at 41.2 Hz, peak 0.1; asserts a loss of less than 2 dB after 1 s (today 4.0 dB).

**Verification.** Round 1, confirmed: removeDC subtracts a 40 Hz one-pole low-pass (pre_processing_pipeline.h:60, 268-276), a first-order high-pass in series with the 30 Hz Butterworth (:117), and both analysis paths feed the STFT from it without compensation. A probe on the real class measured -3.98 dB at 41.2 Hz, -2.24 at 55, -1.02 at 82.4 and -0.59 at 110. The header documents 40 Hz for DC convergence and '<1 dB loss at 100 Hz' (:35-39, 55-58) but says nothing about the bass fundamental.

#### INX-080 — The offline F0 window ends at the STFT frame instead of being centred on it, so F0 lags the partials by 35 ms

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:360-370`

**Problem.** YIN reads the 4096 samples before currentPos and the short STFT the last 1024 of them, so the centres are 1536 samples apart. The comment says 'centered around the current hop'. The live path cannot look ahead, but the file is complete.

**Consequence.** On vibrato and glides relativeFrequency = partial / f0 mixes two points in time, so the resynthesis contains a pitch wobble of the size of the vibrato at a wrong phase.

**Evidence.** Code: `yinStart = currentPos - kYinWindowSize;`. Measured with the F0 hysteresis switched off: a 50-cent, 5 Hz vibrato at 220 Hz leaves relativeFrequency of partial 1 moving from -48.9 to +35.9 cents.

**Suggested fix.** analyzeOnThread: centre = currentPos - 512; yinStart = clamp(centre - 2048, 0, totalSamples - 4096), for files of at least 4096 samples. Do it together with the hysteresis fix.

**Failing test.** TEST_CASE("SampleAnalyzer: F0 and partials of a vibrato are in phase") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: 3 s, 12 harmonics, 220 Hz with a 50-cent, 5 Hz vibrato; asserts that 1200 log2(relativeFrequency) of harmonic 1 spans less than 50 cents over the frames 20 to last - 5 (today 146; 85 with only the hysteresis removed).

**Also reported as.** lit-pitch: The offline YIN window ends at the frame instead of being centred on it, so F0 runs 35 ms behind the partials. The 4096-sample YIN window and the 1024-sample spectrum both end at currentPos, so their centres are 1536 samples (34.8 ms) apart. Partials are divided by, and sieved against, the F0 of 35 ms earlier. The file is fully in memory, so nothing forces the lag. YIN step 6 searches symmetrically around the analysis point, t - Tmax/2 to t + Tmax/2. Fix proposed there: sample_analyzer.cpp, pass 1: centre = currentPos - min(currentPos, kShortWindowConfig.fftSize / 2); yinStart = centre - min(centre, kYinWindowSize / 2); if totalSamples >= kYinWindowSize clamp yinStart to totalSamples - kYinWindowSize. The live path stays causal.

**Verification.** Round 1, confirmed: sample_analyzer.cpp:363-367 takes YIN from currentPos-4096..currentPos, while the 1024-sample STFT frame (hop 512) ends at currentPos, so past the first 4096 samples the F0 lags the partials by at least 1536 samples (about 35 ms), contrary to the 'centered' comment at :361. The file is fully in memory and no causality reason is documented, so on glides and vibrato the partial/F0 ratios mix two instants. The cents figures were not re-measured, and part of the residual wobble comes from YIN's long window itself.

#### INX-081 — The polyphony guard misses a fast-decaying chord whose common subharmonic is stable

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:495-499`

**Problem.** tooNoisy is switched off when the median F0 is below 172 Hz, and a chord locks YIN to exactly such a common subharmonic with a small spread, so neither check can fire. The plugin's own design notes (polyphonic-f0-design-notes-2026-07.md) record the same case for a guitar chord as open.

**Consequence.** The chord goes through the mono sieve at a pitch two octaves below its root and plays two octaves too high.

**Evidence.** Code: `const bool f0BelowResolutionLimit = (medianF0 < dualWindowMaxF0); bool tooNoisy = (...) && !f0BelowResolutionLimit;`. Measured, 220 / 277.2 / 329.6 Hz triad with a 0.3 s decay: no pass 2, F0 55.0 Hz in 143 of 171 frames, noisiness 0.72 at mid file.

**Suggested fix.** analyzeOnThread: below the resolution limit decide on the long spectrum: if the harmonics 1 to 3 of the median F0 are more than 30 dB below the strongest peak in the loudest frames, F0 is a common subharmonic and needsReanalysis is true. Use the same rule as the Auto-mode fix in the live pipeline.

**Failing test.** TEST_CASE("SampleAnalyzer: a decaying triad is re-analysed without the sieve") in plugins/innexus/tests/unit/processor/sample_analyzer_tests.cpp: the triad above with exp(-t / 0.3); asserts that frame 40 has f0 > 200 Hz (today 55), and that a single 55 Hz 20-harmonic tone keeps f0 55.

**Verification.** Round 1, confirmed: sample_analyzer.cpp:495-499 disables tooNoisy whenever median F0 < dualWindowMaxF0 (about 172 Hz), leaving only the IQR test, which a steady common subharmonic (55 Hz for a 220/277/330 triad) passes, so the mono sieve stays on and chord tones become harmonics 4 to 6, playing two octaves up. This contradicts the intent that the sieve is off for polyphonic material; docs/polyphonic-f0-design-notes-2026-07.md records an open, related miss (there via the 0.5 noisiness threshold), not a decision. The triad frame counts were not re-run.

#### INX-082 — ADSR display's Bezier mode and peak-level drag change the picture but not the sound

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/controller/controller_adsr.cpp:86-87`

**Problem.** The shared ADSRDisplay always offers the Bezier mode toggle and vertical peak dragging, but Innexus wires no bezier or peak-level parameter IDs (they stay 0 and every write is skipped).

**Consequence.** In the small and expanded editors the user can shape Bezier curves or lower the peak; the drawn envelope changes, the synth does not, and nothing is saved.

**Evidence.** controller_adsr.cpp:86-87 sets only setAdsrBaseParamId and setCurveBaseParamId; adsr_display.h:1105 'if (paramCallback_ && bezierBaseParamId_ > 0)', :990 'if (paramCallback_ && peakLevelParamId_ > 0)', :606 'drawModeToggle(context);'

**Suggested fix.** plugins/shared/src/ui/adsr_display.h: hide and ignore the mode toggle when bezierBaseParamId_ == 0 and ignore the vertical peak drag when peakLevelParamId_ == 0, both behind a flag set by Controller::wireAdsrDisplay. Keep: Ruinae and other users of the display keep Bezier and peak editing; Innexus keeps time, sustain and curve dragging with begin/end edits.

**Failing test.** TEST_CASE "Innexus ADSR display offers no unwired shaping" in plugins/innexus/tests/unit/controller: wire a display, click the mode-toggle rectangle and drag the peak vertically; assert getBezierEnabled() is false and the peak level is unchanged.

**Verification.** Round 1, confirmed: controller_adsr.cpp:86-87 wires only the ADSR and curve base IDs, while adsr_display.h draws the mode toggle unconditionally (line 606), toggles bezierEnabled_ on click (lines 624-627) and changes peakLevel_ on vertical drag (lines 986-992), with the callbacks skipped because the IDs are 0. The picture then shows a Bezier shape or a lowered peak that the synth does not apply and that is not saved. It is a misleading UI with no audio corruption.

#### INX-083 — Capture with Freeze on and Morph above 0 stores the filtered, modulated frame

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:960-968`

**Problem.** The capture takes voice_.morphedFrame, which the comment calls the pre-filter morph result, but the morph block filters, modulates and runs the physics in place on that same frame. With no active voice 0, or on a recall in the same slice, the frame is also one from before the change.

**Consequence.** The slot permanently loses the harmonics the filter removed and keeps the modulator's momentary value. On recall the filter, modulators and physics are applied a second time.

**Evidence.** `// voice_.morphedFrame contains the last-computed pre-filter morph result` / `captureFrame = voice_.morphedFrame;`. Probe, Odd Only, Morph 0.5, Freeze, Capture: normalizedAmps = 0.861 0.000 0.431 0.000 0.230 0.000 0.144 0.000.

**Suggested fix.** processor.cpp: at capture, recompute the morph from its sources (manualFrozenFrame_ / manualFrozenResidualFrame_ and the current live or analysis frame, with morphPositionSmoother_.cellEnd()) through a small helper that the morph block also uses, instead of reading voice_.morphedFrame.

**Failing test.** TEST_CASE("M5 Capture: capture during morph with a filter stores pre-filter data") in plugins/innexus/tests/integration/harmonic_memory_tests.cpp: Odd Only, Morph 0.5, Freeze on, Capture; normalizedAmps[1] and [3] are above 0.

**Verification.** Round 1, confirmed: With manual freeze and morph above 0 the capture copies voice_.morphedFrame (processor.cpp:958-967), which the morph block filters, amplitude-modulates and runs through physics in place (1346-1355), despite the block's stated pre-filter capture intent (941-943). With Odd Only the even harmonics are stored as zero in the slot. It needs Freeze, Morph above 0 and a filter, modulator or physics setting.

#### INX-084 — Harmonic filter, amplitude modulator and physics stop at the sample's last frame

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1611-1667`

**Problem.** A frame is filtered, modulated and run through the physics only when a new analysis frame is loaded. At the last frame the loop re-broadcasts the finished voice_.morphedFrame (or nothing, without a residual), and a low-confidence stretch loads nothing, so both hold the result of the last load.

**Consequence.** A note held past the end of the sample ignores filter changes, Warmth / Coupling / Stability / Entropy, and its tremolo stops at a random level, while the same modulator still moves frequency and pan.

**Evidence.** `else if (hasSampleResidual) { ... voice_.frameSampleCounter = 0; broadcastFrameToVoices(activePartialCount, true); }`. Probe, 20-frame sample: h2 -12.5 dB before and -12.5 dB 0.87 s after switching to Odd Only; tremolo on h1 at depth 1, 2 Hz: swing 0.00 dB.

**Suggested fix.** processor.cpp sample loop: at the last frame and while voice_.isFrozen, once per hop rebuild voice_.morphedFrame from voice_.lastGoodFrame (filter, modulators, physics) and broadcast it, with the residual when there is one.

**Failing test.** TEST_CASE("M4 Filter: a filter change reaches a note held past the last frame") in plugins/innexus/tests/integration/musical_control_tests.cpp: 20-frame analysis, hold 200 blocks of 128, set Odd Only, 50 blocks later harmonic 2 of getVoice().morphedFrame is 0.

**Verification.** Round 1, confirmed: In sample mode filter, modulator amplitude and physics run only when a new confident frame is loaded (processor.cpp:1623-1652); the last-frame branch only re-broadcasts the finished morphedFrame when there is residual (1659-1665), a low-confidence stretch only sets isFrozen, and the filter-change flag triggers a rebuild only under manual freeze (1297). Reach is narrower than stated: with the auto-enabled ADSR and a detected sustain region ending before the last frame, a held note loops and keeps loading frames, so this hits releases, one-shot samples, ADSR amount 0 and loop-less samples.

#### INX-085 — Freeze on a low-confidence stretch freezes a frame that was not sounding

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1196-1208`

**Problem.** Manual freeze and capture take the raw current analysis or live frame. While the confidence gate holds the last good frame, that raw frame is the rejected one. At Morph 1 the rejected frames also play, because the morph block has no gate.

**Consequence.** Pressing Freeze in a noisy or quiet passage changes the sound to an unpitched scrap, or to silence in sidechain mode, instead of holding what is heard.

**Evidence.** `manualFrozenFrame_ = analysis->getFrame(voice_.currentFrameIndex);` / `manualFrozenFrame_ = currentLiveFrame_;`. Probe, confidence 0.95 then 0.05: held h1 -6.0 dB; after Freeze h1 -180 dB and the rejected frame's h7 -17.0 dB.

**Suggested fix.** processor.cpp: when voice_.isFrozen, use voice_.lastGoodFrame (with the residual that belongs to it) as the source for freeze, capture and the live side of the morph.

**Failing test.** TEST_CASE("M4 Freeze: freeze during auto-freeze keeps the held frame") in plugins/innexus/tests/integration/musical_control_tests.cpp: confidence 0.9 for 50 frames then 0.05 with other partials; after Freeze, getManualFrozenFrame() equals frame 49.

**Also reported as.** live-sidechain: Pressing Freeze or Capture while the last frame is being held freezes an empty frame. In sidechain mode Freeze and memory Capture copy currentLiveFrame_. During the confidence freeze that is the gated, empty frame, while the sound heard comes from voice_.morphedFrame, the held frame. Fix proposed there: processor.cpp, render: in the sidechain branch of the freeze engagement (line 1196) and of the capture (line 974), use voice_.lastGoodFrame and voice_.morphedResidualFrame when `voice_.isFrozen && voice_.lastGoodFrame.f0 > 0.0f`, else the live frames as now.

**Verification.** Round 1, confirmed: Freeze engagement takes the raw currentLiveFrame_ or analysis->getFrame(currentFrameIndex) (processor.cpp:1196-1208) and capture does the same (972-983), while the confidence gate leaves lastGoodFrame/morphedFrame sounding and only sets isFrozen (1408-1411, 1654-1657). At the default morph 0 the morph block then plays that rejected or gated frame (1325-1329), so the sound changes on Freeze. It is limited to low-confidence or gated stretches.

#### INX-086 — Morph and evolution pair partials by list position, not by harmonic number

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `dsp/include/krate/dsp/processors/harmonic_frame_utils.h:45-108`

**Problem.** lerpHarmonicFrame interpolates slot i of A with slot i of B. Two analysed frames rarely hold the same harmonic in the same slot, so amplitudes of different harmonics are mixed, and harmonicIndex, which sets the pitch in the oscillator bank, switches from A's to B's at t = 0.5.

**Consequence.** Moving Morph or Evolution through the middle makes partials jump to another harmonic at full level, and a harmonic present in both frames can dip or double.

**Evidence.** `const auto& ap = a.partials[i]; const auto& bp = b.partials[i];` and `const bool bDominant = (t > 0.5f); ... rp.harmonicIndex = bp.harmonicIndex;`. One live tone gave slot orders 1 3 5 6 7 8 9 11 ... and, 8 blocks later, 1 3 5 7 9 10 11 11 ...

**Suggested fix.** harmonic_frame_utils.h, lerpHarmonicFrame: match partials by harmonicIndex as LiveAnalysisPipeline::crossfadeFrames does; interpolate matched pairs, and append unmatched ones at their own frequency with amplitude scaled by (1 - t) or t, up to kMaxPartials.

**Failing test.** TEST_CASE("lerpHarmonicFrame pairs partials by harmonic index") next to the existing harmonic_frame_utils tests in dsp/tests/unit/processors: A = {1,2,3}, B = {1,3,5}; at t = 0.5 harmonic 3 has the mean of the two amplitudes, and 2 and 5 are present at half amplitude.

**Verification.** Round 1, confirmed: harmonic_frame_utils.h:55-107 blends slot i with slot i and takes harmonicIndex from the dominant side, and the bank derives pitch from that index (harmonic_oscillator_bank.h:1319-1322). partial_tracker.h:830-930 fills slots as matched, then grace, then newborn, so slot order is not harmonic order; this path is used by frozen morph (processor.cpp:1340) and evolution (evolution_engine.h:211). It bites when partials are missing or born, or the two frames differ in content; a steady full harmonic series keeps slot = harmonic.

#### INX-087 — Partial bandwidth is lost in every snapshot and at any Morph above 0

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `dsp/include/krate/dsp/processors/harmonic_frame_utils.h:55-108`

**Problem.** lerpHarmonicFrame never writes bandwidth, and HarmonicSnapshot has no bandwidth field, so captureSnapshot and recallSnapshotToFrame drop it. The oscillator bank uses bandwidth for its noise component.

**Consequence.** In sidechain mode a breathy sound turns into pure sines the moment Morph leaves 0, and a recalled, evolving or blended snapshot never sounds like the captured one.

**Evidence.** Probe, live tone plus noise, sum of the partial bandwidths: live 12.883, frozen at Morph 0 12.973, frozen at Morph 0.02 0.000, captured and recalled 0.000. The bank reads `bandwidth_[i] = sanitizeBandwidth(partial.bandwidth);`.

**Suggested fix.** lerpHarmonicFrame: interpolate bandwidth with a missing side treated like the present one. HarmonicSnapshot: add a bandwidth array, filled in captureSnapshot, restored in recallSnapshotToFrame and blended in HarmonicBlender. The stored state and JSON formats need a version step with 0 as the default for old data.

**Failing test.** TEST_CASE("Snapshot and morph keep the partial bandwidth") in plugins/innexus/tests/integration/harmonic_memory_tests.cpp: a frame with bandwidth 0.5 gives 0.5 after captureSnapshot / recallSnapshotToFrame and after lerpHarmonicFrame with itself at t = 0.3.

**Verification.** Round 1, confirmed: lerpHarmonicFrame starts from a zeroed result and never writes bandwidth (harmonic_frame_utils.h:41-108), and HarmonicSnapshot with captureSnapshot and recallSnapshotToFrame has no bandwidth field (harmonic_snapshot.h:30-45, 75-170), while the bank synthesises noise from it. The loss occurs for captured or recalled and evolved snapshots and for 0 < Morph < 1 with freeze engaged; Morph exactly 1 copies the live frame and keeps it (processor.cpp:1330-1335), so 'any Morph above 0' is slightly overstated.

#### INX-088 — Snapshots are level-normalised but live frames are not, so blend and morph favour the snapshot

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/dsp/harmonic_blender.h:139-170`

**Problem.** The blend adds snapshot amplitudes with unit L2 norm to live amplitudes at raw analysis level. The morph between a recalled snapshot and the live or sample frame (lerpHarmonicFrame in the morph block) mixes the same two scales.

**Consequence.** At equal weights the live input is about as far below the slot as its own level is below full scale (some 18 dB for a fundamental of 0.1), so the Live weight and the middle of the Morph knob do almost nothing.

**Evidence.** `rp.amplitude += w * snap.normalizedAmps[p];` against `rp.amplitude += w * liveFrame.partials[p].amplitude;`. harmonic_model_builder.h:208 states that partial amplitudes are peak sinusoidal amplitudes, while captureSnapshot divides by sqrt(sumSquares).

**Suggested fix.** HarmonicBlender::blend: scale the live amplitudes by 1 / sqrt(sum of squares) of the live frame (0 when the sum is 0). In the morph block bring both frames to unit L2 norm before lerpHarmonicFrame; the bank normalises the result anyway.

**Failing test.** TEST_CASE("HarmonicBlender: a live frame counts by its weight, not its level") in plugins/innexus/tests/unit/processor/test_harmonic_blender.cpp: a slot with harmonic 1 only and a live frame with harmonic 2 only at amplitude 0.05, equal weights; both output amplitudes are 0.5 within 1e-4.

**Verification.** Round 1, confirmed: harmonic_blender.h:139-170 adds L2-normalised snapshot amplitudes (harmonic_snapshot.h:99-105) to live amplitudes that harmonic_model_builder.h:147-170 leaves as peak amplitudes with no normalisation. processor.cpp:1339-1342 likewise lerps a recalled L2-normalised frozen frame (set at processor.cpp:894) with the live or sample frame, and the bank's output normalisation cannot undo the ratio inside the mix. The size depends on input level (about 20 dB for an L2 norm of 0.1).

#### INX-089 — Modulator range means harmonics for Amplitude but list slots for Frequency and Pan

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/dsp/harmonic_modulator.h:190-262`

**Problem.** applyAmplitudeModulation tests the partial's harmonicIndex against the range. getFrequencyMultipliers and getPanOffsets use slot + 1 as the harmonic number, which is wrong whenever a harmonic is missing or partials were appended.

**Consequence.** The same range setting hits different partials for each target. A vibrato on harmonics 1-3 of an odd-harmonic sound moves 1, 3 and 5, and the set changes as partials are born and die.

**Evidence.** `int harmIdx = frame.partials[i].harmonicIndex;` in applyAmplitudeModulation against `const int lo = std::clamp(rangeStart_ - 1, 0, kN);` and `int harmIdx = static_cast<int>(i) + 1;`. Live slot order measured: 1 3 5 6 7 8 9 11 12 ...

**Suggested fix.** harmonic_modulator.h: give getFrequencyMultipliers and getPanOffsets the loaded frame (voice_.morphedFrame) and test its harmonicIndex per slot, or compute an in-range flag per slot at each frame load and use it in the per-sample calls to keep their cost.

**Failing test.** TEST_CASE("HarmonicModulator: the range selects harmonics for every target") in plugins/innexus/tests/unit/processor/test_harmonic_modulator.cpp: a frame with harmonicIndex {1,3,5,7}, range 3-5: only slots 1 and 2 get a multiplier other than 1 and a pan offset other than 0.

**Also reported as.** measured: Measured: the Frequency and Pan modulators use the list position, the Amplitude modulator the harmonic number. getFrequencyMultipliers and getPanOffsets treat slot i as harmonic i+1. In frames with missing harmonics the two differ. Fix proposed there: harmonic_modulator.h: pass the loaded HarmonicFrame to both functions and compare frame.partials[i].harmonicIndex with the range, as applyAmplitudeModulation does.

**Verification.** Round 1, confirmed: harmonic_modulator.h applyAmplitudeModulation tests frame.partials[i].harmonicIndex (line 177), while getFrequencyMultipliers and getPanOffsets select slot indices on the stated but false assumption that slots equal harmonics; processor.cpp:1844-1890 uses both. With missing or extra partials a restricted range hits different partials per target; the default full range hides it, and the spec wording ('partials 8-16') does not justify the inconsistency.

#### INX-091 — A note played while frozen starts with the sample's first frame

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor_midi.cpp:200-250`

**Problem.** initVoiceForNoteOn always loads analysis frame 0 (or the live frame), whatever supplies the frames. The frozen or recalled frame replaces it only at the next cell tick, up to 512 samples later at 44.1 kHz, and an evolution or blend frame only at the next rebuild.

**Consequence.** Every note under Freeze, Recall, Evolution or Blend begins with a blip of up to 12 ms of another timbre, of varying length. The impact exciter, the modal resonator and the waveguide are also set up from the wrong frame.

**Evidence.** `const auto& frame = analysis->getFrame(0); voice.morphedFrame = frame;` with no test of manualFreezeActive_. Probe, frozen frame = h1 only, frame 0 = h8 only, note 128 samples after a tick: in the first 384 samples h8 is -20.3 dB and h1 -13.5 dB; 34 ms later h8 is -149.4 dB and h1 -6.0 dB.

**Suggested fix.** processor_midi.cpp: pass initVoiceForNoteOn the frame pair to start from. handleNoteOn chooses it: blend or evolution output if on, else the morph result when manualFreezeActive_, else the live frame or frame 0. Share the choice with render through one helper.

**Failing test.** TEST_CASE("M4 Freeze: a new note starts on the frozen frame") in plugins/innexus/tests/integration/musical_control_tests.cpp: freeze a frame with h1 only, frame 0 has h8 only, note-on 100 samples into a 512 block; h8 stays below -60 dBFS over that block.

**Verification.** Round 1, confirmed: initVoiceForNoteOn loads analysis->getFrame(0) in sample mode with no check of manualFreezeActive_ (processor_midi.cpp:219-235), and the frozen frame is applied only on cellWork or frozenFrameChanged (processor.cpp:1297), neither set by a note-on, so the note sounds frame 0 until the next reference cell (up to 512 samples at 44.1 kHz). The modal modes, impact comb and waveguide pluck are also set from that frame (processor_midi.cpp:253-340).

#### INX-092 — Recall engages freeze without telling the host, so the Freeze button shows Off

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:897-903`

**Problem.** A recall sets freeze_ to 1 inside the processor only. It reports the trigger's reset through outputParameterChanges but never kFreezeId, and no controller code sets it.

**Consequence.** After Recall the plugin is frozen while Freeze shows Off. The user must switch Freeze on, which does nothing, and then off to leave. Host automation and the saved parameter value disagree too.

**Evidence.** `freeze_.store(1.0f, std::memory_order_relaxed); previousFreezeState_ = true;`, followed by an addParameterData call for kMemoryRecallId only. In the controller kFreezeId appears only in its registration.

**Suggested fix.** processor.cpp, recall block: when a slot was recalled, also add a point with value 1.0 for kFreezeId to data.outputParameterChanges at sliceBegin.

**Failing test.** TEST_CASE("M5 Recall: the host is told that freeze is on") in plugins/innexus/tests/integration/harmonic_memory_tests.cpp: recall an occupied slot with outputParameterChanges connected; it holds a kFreezeId point of 1.0. An empty slot gives none.

**Verification.** Round 1, confirmed: processor.cpp:896-903 sets manualFreezeActive_, freeze_ and previousFreezeState_, and the only output parameter point in the block is kMemoryRecallId (processor.cpp:926-935). In the controller kFreezeId appears only at its registration (controller.cpp:334), so the button stays Off; writing On then changes nothing (processor.cpp:1191) and the user must then write Off to leave the freeze.

#### INX-093 — Freeze can read On with nothing frozen after a load or a re-activation

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:256-259`

**Problem.** setActive clears manualFreezeActive_ but sets previousFreezeState_ from freeze_, so a Freeze parameter that is already On is never seen as an off-to-on step. Writing 1 again does nothing either.

**Consequence.** A project saved with Freeze on, or a host that re-activates the plugin (rate or latency change) after a Freeze or Recall, comes back unfrozen with the button lit. It takes off and on again to freeze.

**Evidence.** `manualFreezeActive_ = false; ... previousFreezeState_ = freeze_.load(std::memory_order_relaxed) > 0.5f;`. Probe: recalled, active = 1; after setActive(false) / setActive(true) and Freeze = 1 sent again, active = 0.

**Suggested fix.** processor.cpp, setActive: set previousFreezeState_ = false so that the first render with a source freezes its current frame. If freeze must not persist (FR-023, as the existing test 'recall/freeze state does not persist' reads), set freeze_ to 0 instead and report it to the host. Either way parameter and state agree.

**Failing test.** TEST_CASE("M4 Freeze: the parameter and the frozen state agree after re-activation") in plugins/innexus/tests/integration/musical_control_tests.cpp: freeze, setActive(false), setActive(true), play a note; getManualFreezeActive() equals the value of the Freeze parameter.

**Verification.** Round 1, confirmed: processor.cpp:257-259 clears manualFreezeActive_ but seeds previousFreezeState_ from freeze_, so neither freeze detector (processor.cpp:1048, 1191) sees an edge, while freeze_ is saved and restored (processor_state.cpp:344, 494). A setState before activation or a re-activation therefore leaves the parameter On and nothing frozen; a load while already active does freeze. The FR-023 test (harmonic_memory_tests.cpp:1499-1507) expects freeze off after load but never processes, and nothing documents an On parameter with no freeze.

#### INX-094 — Evolution Cycle jumps from the last waypoint to the first

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/dsp/evolution_engine.h:129-134`

**Problem.** Cycle is documented as 1->2->3->4->1, but the position maps the phase onto the N - 1 segments between the first and the last waypoint only. When the phase wraps, the frame jumps from the last slot to the first with no transition.

**Consequence.** Once per cycle the timbre steps instead of drifting: a full jump at depth 1, and from the middle of the slots at the default depth 0.5.

**Evidence.** `if (phase_ >= 1.0) phase_ -= 1.0;` with `const float scaledPos = effectivePos * static_cast<float>(numWaypoints_ - 1);`, and the enum comment `///< Wrap: 1->2->3->4->1->2->...`.

**Suggested fix.** evolution_engine.h: in Cycle mode map the phase onto N segments, the last one from waypoint N back to 1 (idxB = (idxA + 1) % N), and scale the depth so that the path still returns to its start, for example a triangle when depth < 1. Keep the present mapping for PingPong and Random Walk.

**Failing test.** TEST_CASE("EvolutionEngine: Cycle returns to the first waypoint without a jump") in plugins/innexus/tests/integration/test_evolution_engine.cpp: 3 slots, depth 1 and depth 0.5; across two cycles no partial amplitude of getInterpolatedFrame changes by more than 2 % between two successive hops at 0.1 Hz.

**Verification.** Round 1, confirmed: evolution_engine.h advance() wraps phase_ from 1 to 0 in Cycle mode while getInterpolatedFrame maps phase*depth+offset onto N-1 segments only, so the position jumps back by the whole depth with no 4->1 interpolation. specs/_archive_/120-creative-extensions/spec.md:174 lists 4->1 as an ordinary step and no test or comment declares the jump intended; the bank's per-partial smoothing removes a click but not the timbre step. Evolution is off by default.

#### INX-095 — The stiffness fit keeps YIN's F0 fixed, so an F0 error of 0.1 % invents a stretched string and a real stiff string reads as B = 0; partials above about the 20th get the wrong harmonic index or are rejected

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:540-632`

**Problem.** In f_n = n*f0*sqrt(1 + B*n^2) both f0 and B are unknown: (f_n/n)^2 = f0^2 + f0^2*B*n^2 is a line in n^2 with an intercept. estimateInharmonicity forces the line through the origin with f0 taken from YIN. (a) If YIN is flat by a relative error e, every order gives y = 2e, and the fit turns that into B of about 0.06*e; the template then runs away as B*n^3/2. (b) For a stiff string YIN locks onto a pitch above f0, because the partials are stretched, so y is negative at low orders and B is clamped to 0. The comment at kMinInharmonicity says B below 2e-5 is far under the tolerance at every index, but at n = 60 it shifts the template by 2.1 * f0 against a tolerance of 0.46 * f0. The fit also never uses orders above 8.

**Consequence.** For piano and plucked strings, and for any tone with vibrato, upper partials carry an index that is one or more too low or too high, often changing from frame to frame, and some are dropped. At Inharmonicity below 100 % those partials are played at the wrong harmonic; Stereo Spread and Detune put them on the wrong side. The partials concerned are weak (above about the 14th to 28th), so the effect is a dull or unstable top, not a wrong pitch.

**Evidence.** `return std::clamp(sumWXY / sumWXX, 0.0f, kMaxInharmonicity);` with `const float ratio = peakFreqs_[pidx] / (fn * f0);`. Measured with STFT 1024 / 512 Blackman-Harris and PartialTracker, partials at 0.3/n. Exactly harmonic 220 Hz tone, 90 partials: F0 exact 0 % wrong index; F0 -0.05 % 59 % wrong and 12 % missing (first bad n = 28); F0 -0.1 % 65 % wrong and 11 % missing (n = 22). With YinPitchDetector(4096) as the F0 source, 60 partials of 220 Hz: B = 5e-5 42 % wrong, 16 % missing; B = 1e-4 53 % and 12 % (n = 21); B = 3e-4 72 % and 7 % (n = 14), with YIN 1.1 % sharp and B estimated as 0. Harmonic tone with +-1 % vibrato at 5.5 Hz and YIN: 31 to 43 % wrong at 220 to 440 Hz. With the two-parameter fit below, in the same runs: 0 % wrong in every case, missing at most 7 %.

**Suggested fix.** dsp/include/krate/dsp/processors/partial_tracker.h: replace estimateInharmonicity(f0) by a weighted straight-line fit of two parameters, and use the fitted fundamental as the template base. `bool fitTemplate(float f0, int maxOrder, float& base, float& B) const`: over peaks with index 1 <= n <= maxOrder take x = n*n, y = (f/(n*f0))^2, w = amplitude*n*n in double; slope and intercept by weighted least squares; return false (keep the last template) with fewer than 3 points, a degenerate determinant, or sqrt(intercept) outside 0.94 to 1.06; if slope <= 0 use slope = 0 and intercept = sum(w*y)/sum(w); base = f0*sqrt(intercept), B = min(slope/intercept, kMaxInharmonicity). In mapToHarmonics start with assignHarmonics(f0, 0) and resolveHarmonicConflicts(f0, 0), then for maxOrder in {8, 12, 18, 27, 40, 96}: fit, then assignHarmonics(base, B) and resolveHarmonicConflicts(base, B). Remove the kMinInharmonicity early exit and the constants this leaves unused. Keep relativeFrequency and inharmonicDeviation relative to the detected F0 as today. This version was compiled and gave the numbers in evidence.

**Failing test.** TEST_CASE("PartialTracker: harmonic indices survive a small F0 error and a stretched string", "[dsp][partial_tracker]") in dsp/tests/unit/processors/partial_tracker_tests.cpp, built with fillRealSpectrum and the loop of the WI-13 cases (4096 points, 5 frames, amplitudes 1/n, 60 partials). Case 1: partials at n*220 Hz, reported F0 = 220*0.998. Case 2: partials at n*220*sqrt(1 + 3e-4*n*n) Hz below 20 kHz, reported F0 = 220*1.011. Assert that at least 95 % of the partials have a tracked partial with harmonicIndex == n within 0.25*220 Hz. Today about 29 % and 25 % do.

**Sources.** H. Fletcher, Normal vibration frequencies of a stiff piano string, JASA 36(1), 1964: f_n = n*f0*sqrt(1 + B*n^2); not opened, the formula is taken from the audit brief and the code comment. The linear form in n^2 is algebra from it; J. O. Smith III, Physical Audio Signal Processing, W3K Publishing, 2010, pages 'The Stiff String' and 'Stiff Piano Strings' (stiffness stretches the partial series; piano strings are audibly inharmonic); read online; F. Rigaud, B. David, L. Daudet, A parametric model and estimation techniques for the inharmonicity and tuning of the piano, JASA 133(5), 2013: F0 and B are both parameters of each note, B typically 1e-5 to 1e-2; only a search-result summary could be read

**Verification.** Round 1, confirmed: estimateInharmonicity (partial_tracker.h:611-636) is a one-parameter fit through the origin with YIN's f0, over orders 2-8, clamped at 0. By arithmetic with 1/n amplitudes, a 0.1 % flat F0 gives B of about 5.4e-5, which moves the n=28 template by about 0.6 f0 against a 0.32 f0 tolerance (:576), and a 1.1 % sharp F0 on a B=3e-4 string makes every low-order y negative. The exact percentages and YIN's error on stiff tones were not re-measured; the WI-13 notes do not accept this behaviour, and the affected partials are weak upper ones.

#### INX-096 — The subharmonic validator moves a correct F0 up by two octaves when a formant sits on the fourth harmonic

**Severity:** medium | **Verdict:** PLAUSIBLE | **Hunter:** lit-pitch | **At:** `dsp/include/krate/dsp/processors/subharmonic_validator.h:90-115`

**Problem.** Each candidate's score is a plain 1/h sum of magnitudes, so one dominant harmonic k counts fully for candidate k f0 and only 1/k for f0. A 1.4 margin cannot balance a factor of 4, and the YIN confidence is not consulted.

**Consequence.** A male 'ah' near F3 is analysed two octaves too high: three quarters of its partials are dropped and the key plays two octaves too low.

**Evidence.** 'if (scoreDblOctaveUp > bestScore * kCorrectionThreshold) {'. Measured: vowel 'a' (first formant 730 Hz) at MIDI 53 (174.6 Hz), YIN correct with a dip threshold of 0.1, the validator returns 4.00 x f0. With YIN's dip threshold corrected, all 3 remaining errors of 360 clean notes come from the validator and none is repaired by it.

**Suggested fix.** subharmonic_validator.h, validate(): return the estimate unchanged when estimate.confidence >= 0.9f. An octave-up correction must also require that the harmonics it drops are absent: skip 2 f0 or 4 f0 when the strongest dropped harmonic of f0 (not a multiple of the candidate, h <= 12) is above 10 % of the strongest kept one.

**Failing test.** TEST_CASE "SubharmonicValidator: a formant on harmonic 4 keeps the F0", dsp/tests/unit/processors/subharmonic_validator_tests.cpp: 174.6 Hz tone with a formant at 730 Hz (bandwidth 90) and 1090 Hz (110, half level), 1/f slope, 1024-point Blackman-Harris spectrum, estimate {174.6 Hz, confidence 1, voiced}; assert the returned frequency is 174.6 Hz.

**Also reported as.** analysis-pitch: The subharmonic validator overrides a certain and correct YIN F0 when the fundamental is weak. The score weights harmonics by 1/h from the candidate's own fundamental, so with a dominant second harmonic the candidate 2 f0 scores about a2 and f0 only a1 + a2/2. Above a ratio of 1.4 the octave-up is taken without looking at the odd harmonics, which prove f0. It is hidden today by YIN's own octave error on the same tones and appears when that is corrected. Fix proposed there: validate(): take the octave-up only if the odd harmonics of f0 (h = 1, 3, 5) are weak, for example the largest odd magnitude below 0.05 times the largest even one; otherwise keep the estimate.

**Verification.** Round 1, plausible: subharmonic_validator.h:90-115 overrides YIN on a 1/h magnitude sum without reading confidence or checking the dropped harmonics, so a sufficiently weak fundamental against a dominant 2nd or 4th harmonic is moved up. The headline vowel case did not reproduce in my port of harmonicScore: cascade, parallel, band-pass and Lorentzian formant models at 174.6 Hz gave at most 1.25 for 4 f0 over f0, below the 1.4 margin, with 1024 and 4096 points. It therefore needs spectra with a much weaker low end than a physical male 'ah'.

#### INX-097 — Live mode loses all noise below about 2 to 3 kHz for notes up to middle C, because coring removes every bin there

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-residual | **At:** `dsp/include/krate/dsp/processors/spectral_coring_estimator.h:101-123`

**Problem.** The estimator drops every bin within 3 bins (129 Hz) of a partial. When the harmonics are less than 6 bins (258 Hz) apart no bin is left between them, so each band that holds tracked harmonics gets energy 0. Nothing marks such a band as not measured, and ResidualSynthesizer plays it as silence. The published method subtracts the partials' magnitude spectrum and then draws a continuous envelope over the remaining points, so the gaps left by the partials do not become holes in the noise.

**Consequence.** The breath or bow noise of a voice, cello or low flute on the sidechain comes back only above the tracked harmonics, as a thin hiss without body. The missing range changes with the played pitch. Sample mode subtracts sinusoids instead and has no such hole.

**Evidence.** Code: `if (distBins < coringBandwidthBins_) { isHarmonic = true; break; }` and `if (isHarmonic) continue;`. Measured with LiveAnalysisPipeline, Mono, tone with harmonics .2/k plus white noise of RMS .01, band energy relative to the same noise analysed alone: 220 Hz: bands 3 to 8 (219 to 2800 Hz) exactly 0, band 9 (2800 to 4120 Hz) -40.1 dB, band 10 -1.0 dB; 165 Hz: bands 3 to 8 exactly 0; 110 Hz: bands 3 to 7 (up to 1857 Hz) exactly 0; 262 Hz: bands 3 to 7 exactly 0; 880 Hz, where bins are left between the harmonics: bands 3 to 5 within .5 dB, no band below -12 dB.

**Suggested fix.** spectral_coring_estimator.h, estimateResidual(): count the bins used per band and treat a band with no used bin as not measured instead of 0. In High Precision mode measure it on the 4096-point spectrum, whose 10.8 Hz bins leave room between harmonics down to about 90 Hz (live_analysis_pipeline.cpp passes longSpectrum_ when it is valid). In Low Latency mode fill the band by interpolation between the nearest measured bands. Do not simply hold the next band above: a prototype of that read 10 to 15 dB too high at 110 to 220 Hz, because the first band that has bins left also holds harmonics that the tracker did not follow. So the Low Latency part needs a limit or a ruling. Do it together with the sum / mean fix of the same function.

**Failing test.** TEST_CASE("SpectralCoringEstimator: a low note does not remove the noise between its harmonics", "[processors][spectral_coring]") in dsp/tests/unit/processors/spectral_coring_estimator_tests.cpp: white noise spectrum plus a HarmonicFrame with partials at k x 220 Hz up to 3 kHz; assert that bands 4 to 8 are above 0 and within 6 dB of the same noise with an empty frame (today exactly 0).

**Sources.** Xavier Serra and Julius Smith, Spectral Modeling Synthesis: A Sound Analysis/Synthesis System Based on a Deterministic plus Stochastic Decomposition, Computer Music Journal 14(4), 1990, p. 21 Computation of the Spectral Residuals and Approximation of the Spectral Residual (section maxima of |E_l(k)|, linearly interpolated to one envelope), Fig. 7b and 7c. Pages read in the scan.

**Verification.** Round 1, confirmed: spectral_coring_estimator.h:106-123 drops every bin closer than 3 bins to any partial, and a band with no surviving bin stays 0. At 220 Hz with 1024 points at 44.1 kHz the harmonics are 5.1 bins apart, so no bin among tracked harmonics survives, and live_analysis_pipeline.cpp:537 always cores the short spectrum. The code documents coring as a lightweight estimate but not this hole; it affects live mode for low and mid notes whenever Residual Level is above 0.

#### INX-098 — Each partial starts at a level that depends on its analysis phase: up to +2 / -4 dB at 9 kHz and -7 dB at 13 kHz, for the whole note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:275-284`

**Problem.** loadFrame seeds the magic-circle recurrence of a new note with (sin phase, cos phase), which is a point on a circle. The orbit of this recurrence is an ellipse: s^2 + c^2 + eps*s*c is constant, with eps = 2 sin(pi f / fs). The amplitude of the sine output is therefore sqrt(1 + sin(pi f / fs) * sin(2 phase)) / cos(pi f / fs). The bank corrects only the denominator (mcfCorrection in recalculateAntiAliasing). reconcileContinuity, which Innexus switches on, then keeps the wrong level through every later frame.

**Consequence.** The high partials of a note are off by a few dB in a pattern set by the analysis phases of its first frame. In sidechain mode every note gets other phases, so the treble balance changes from note to note on the same source. In sample mode the same key always has the same error, but the error grows with the partial's played frequency. Partials below about 2 kHz are off by less than 0.7 dB.

**Evidence.** Code: `float phase = partial.phase; sinState_[i] = std::sin(phase); cosState_[i] = std::cos(phase);`. Measured with the real bank, 44.1 kHz, Innexus's settings (setContinuousFrequencyUpdates(true)), one partial, level against the expected one for phase 0 / 45 / 90 / 135 degrees: 2200 Hz 0 / +0.63 / 0 / -0.74 dB; 4400 Hz 0 / +1.17 / 0 / -1.60; 8800 Hz 0 / +2.00 / 0 / -3.84; 13200 Hz 0 / +2.57 / 0 / -7.16; 15400 Hz 0 / +2.76 / 0 / -9.58. The same figures after 300 further loadFrame calls. With the prototype of the fix below all of them read 0.00 dB.

**Suggested fix.** harmonic_oscillator_bank.h, reconcileContinuity(), the branch `if (eps1 == kContinuityUnset)`: before storing eps2, put the seed on the orbit of the coefficient it will run at: `const float hc = std::sqrt(1.0f - 0.25f * eps2 * eps2); const float s0 = sinState_[i]; sinState_[i] = s0 / hc; cosState_[i] -= s0 * (0.5f * eps2) / hc;`. This was prototyped. A slot that was not in the first frame holds (0, 1) and is unchanged by it. eps2 already includes the detune and is clamped to 1.99, so hc is never 0. Profundum (profundum_core.h) also uses setContinuousFrequencyUpdates: put the change behind its own opt-in setter, switched on in InnexusVoice::prepare for oscillatorBank and transitionBank, unless Profundum's renders are shown not to move.

**Failing test.** TEST_CASE "HarmonicOscillatorBank: a partial's level does not depend on its start phase" in dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp: 44.1 kHz, the Innexus opt-ins on, one partial at 440 x 5, 440 x 20 and 440 x 30 Hz, phases 0, 45, 90 and 135 degrees, a frame loaded every 512 samples; the level of the partial after 20480 samples (windowed DFT at its frequency) is within 0.1 dB of the phase-0 level. Today the 8800 Hz row spreads over 5.8 dB.

**Sources.** J. O. Smith III, Physical Audio Signal Processing, W3K Publishing 2010 (online edition), section 'Digital Sinusoid Generators', recursion (2) MCF with eps = 2 sin(pi f T): 'The initial conditions [x1(0), x2(0)] set the initial amplitude and phase of the generated sinusoid'. It summarises Gordon and Smith 1985, 'A sine generation algorithm for VLSI applications' (ICMC), which was not read itself. The conserved quantity s^2 + c^2 + eps*s*c was derived here from recursion (2) and agrees with the measurement and with applyReferenceRateSeed in the same file.

**Verification.** Round 1, confirmed: Note-on resets the bank (processor_midi.cpp:203) and loadFrame seeds (sin phase, cos phase) (harmonic_oscillator_bank.h:275-282); the recursion conserves s^2+c^2+eps*s*c, so the sine amplitude is sqrt(1+sin(pi f/fs) sin 2phase)/cos(pi f/fs), and only the cosine is compensated (:1400). reconcileContinuity merely adopts the first coefficient and then preserves the amplitude (:1745-1775), so the error lasts the note; at 8.8 kHz and 44.1 kHz this gives +2.0 / -3.8 dB, matching the finding, and it is small below about 2 kHz.

#### INX-100 — When the sidechain bus disappears the last frame sounds forever, and every new note plays it

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:654-672`

**Problem.** processSidechainSlice pushes samples only when the bus has one channel or two non-null channels. With no bus, an inactive bus with null buffers, or a null right channel, nothing is pushed, so no gated frame is ever emitted: the confidence freeze and the fade never run and currentLiveFrame_ keeps its last pitch.

**Consequence.** A host that stops handing over the sidechain buffers while the plugin is processing leaves a held note droning at full level, and later notes play the stale frame without any input. A connected but silent bus fades out instead.

**Evidence.** Code: `if (stereoIn || monoIn) { ... liveAnalysis_.pushSamples(analysisIn, n); }` with no other branch. Measured: note held, then numInputs = 0 for 30 s: -17.0 dB in every 2 s window, auto freeze off; note released, 2 s later a new note: -17.0 dB for its whole 4 s.

**Suggested fix.** processor.cpp, processSidechainSlice and nextCut: treat a missing input as silence. When neither stereoIn nor monoIn holds, fill sidechainBuffer_ with n zeros and push it through the same resampler / pushSamples path; use the left channel alone when only the right one is null. nextCut then also cuts at the hop when resolveInputOrSilence returns null. Keep the feedback off in that case, as now.

**Failing test.** TEST_CASE("Sidechain: a bus that disappears fades out like a silent one", "[sidechain][bus]") in plugins/innexus/tests/integration/sidechain_integration_tests.cpp: tone and held note for 1 s, then numInputs = 0 for 8 s; assert the last block's RMS is below -80 dBFS and a new note-on stays below -80 dBFS for 1 s.

**Verification.** Round 1, confirmed: processor.cpp:614-619 resolves a missing sidechain to nullptr and processor.cpp:653-671 pushes samples only when stereoIn or monoIn holds, so no gated frame arrives and currentLiveFrame_ and the loaded bank keep the last pitch; initVoiceForNoteOn reloads that frame for new notes (processor_midi.cpp:207-215). The shared helper's stated convention is that a missing input behaves as silence (process_bus.h:23-26). It needs a host that withdraws the buffers without re-activating, since setActive clears the live state (processor.cpp:232-238), so it is an edge case; the measured levels were not re-run.

#### INX-101 — A note played into a silent sidechain replays the last frame heard, however old it is

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:1403-1430`

**Problem.** A note-on clears voice_.isFrozen, so the next gated frame counts as a new freeze transition: morphedFrame is reloaded from voice_.lastGoodFrame and a fresh fade starts at its full level. lastGoodFrame has no age limit, and neither it nor currentLiveFrame_ nor the live pipeline is cleared on an Input Source switch, although LiveAnalysisPipeline::reset() says it is to be called then.

**Consequence.** Notes sound with no input: each note restarts a fade of several seconds of a sound the input no longer has, also after a minute of silence or after a trip to Sample mode and back. The first note of a session into silence is silent, so the behaviour is not consistent either.

**Evidence.** Code: `if (!wasFrozen) { voice_.morphedFrame = voice_.lastGoodFrame; voice_.spectralDecay.activate(voice_.morphedFrame);` and processor_midi.cpp:172 `voice.isFrozen = false;`. Measured: note with input, note-off, 60 s of zeros, new note: -24.9 -28.4 -31.5 -33.9 dB per 0.25 s. Sidechain, to Sample, back 5 s later with zeros, new note: -21.5 -25.0 -26.3 dB per 0.1 s. Note never played before the silence: -197 dB.

**Suggested fix.** processor_midi.cpp, initVoiceForNoteOn: in the sidechain branch, when currentLiveFrame.f0 <= 0, set voice.lastGoodFrame, morphedFrame and morphedResidualFrame to {} (the sounding old note still fades through beginHarmonicTransition). processor.cpp, onParamsDelivered, in the source-changed branch: liveAnalysis_.reset(), liveResampler_.reset(), liveResamplerOut_ = 0 and currentLiveFrame_ / currentLiveResidualFrame_ / currentLivePolyFrame_ = {}. All are fills without allocation; check that with the process() allocation probe. If replaying the last frame is wanted musically, ask the user first.

**Failing test.** TEST_CASE("Sidechain: a note into silence does not replay an old frame", "[sidechain][signal-end]") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: tone with a note for 0.5 s, note-off, 10 s of zeros, note-on; assert the peak of the next 1 s is below 1e-4.

**Verification.** Round 1, confirmed: processor_midi.cpp:172 clears isFrozen and loads nothing when the live f0 is 0, so the next gated frame passes processor.cpp:1410-1430 as a new freeze transition and reactivates the spectral decay from voice_.lastGoodFrame. lastGoodFrame is reset only with the voice or overwritten by a newer live or sample frame, with no age limit, and the source switch (processor.cpp:563-575) resets neither it, currentLiveFrame_ nor liveAnalysis_. Holding the last good frame while a signal fades is intended (FR-052), but replaying it on later notes is not documented; the dB figures were not re-run.

#### INX-102 — A recalled memory slot is silent in sidechain mode until a live pitch has been played

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** live-sidechain | **At:** `plugins/innexus/src/processor/processor.cpp:847-851`

**Problem.** hasLiveFrame looks only at the live frame, voice_.lastGoodFrame and the running fade. With a recalled snapshot frozen (manualFreezeActive_) it is still false when no live pitch has sounded with a note since activation, and without a loaded sample render() takes the silent return.

**Consequence.** After a project reload in sidechain mode, recalling a stored slot and playing notes gives no sound while the input is silent, although the frozen frame is complete.

**Evidence.** Code: `if ((!anyVoiceActive && globalClocksStopped_) || (!hasSampleAnalysis && !hasLiveFrame))` writes zeros and returns; manualFreezeActive_ is not read. Measured: slot captured from live input with no note held, 1 s of zeros, recall plus note-on, 2 s of zeros: -197 dB throughout.

**Suggested fix.** processor.cpp, render: compute after the recall block `const bool hasFrozenFrame = manualFreezeActive_ && manualFrozenFrame_.numPartials > 0;` and add `&& !hasFrozenFrame` to the `!hasSampleAnalysis && !hasLiveFrame` test of both the early freeze block and the silent return.

**Failing test.** TEST_CASE("Sidechain: a recalled slot sounds without live input", "[sidechain][memory]") in plugins/innexus/tests/integration/test_sidechain_signal_end.cpp: fill slot 1 from live input with no note held, 1 s of zeros, kMemoryRecallId = 1 and a note-on; assert the RMS of the next 1 s is above -40 dBFS.

**Verification.** Round 1, confirmed: hasLiveFrame (processor.cpp:847-853) reads only the live frame, voice_.lastGoodFrame and the spectral decay, and the silent return at processor.cpp:1085 ignores manualFreezeActive_ even though recall set it at :896. The frozen frame is loaded only at :1297, after that return, and a sidechain note-on with f0 = 0 loads nothing (processor_midi.cpp:196-212). So after a reload, recalled slots stay silent until a voiced live input arrives; I did not re-run the -197 dB render.

#### INX-103 — Measured: analysis feedback never dies away while a note is held, and Feedback Decay does nothing audible

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/innexus/src/processor/processor.cpp:605-676`

**Problem.** The feedback loop multiplies by a decay below 1, but every pass goes through analysis and the oscillator bank, whose RMS normalisation restores the level. Any loop gain that stays above the noise gate therefore sustains forever.

**Consequence.** After the input stops, the sound holds at full level until the note is released, for every Decay setting. With Feedback at 1 before the note the input is fully replaced and there is silence.

**Evidence.** `fbSample = tanh(ring.read(D) * onePassGain * fbAmount * 2.0f) * 0.5f; side = side*(1-fbAmount)+fbSample`. audit_accuracy: 24 s after the input stops the level is -3.0 to +1.3 dB re before, for Decay 0 to 1, even at Feedback 0.2 (High Precision).

**Suggested fix.** Keep a loop envelope in processSidechainSlice: 1 while external input is above the gate, multiplied by onePassGain per pass after that, and apply it to the bank's output level (after normalisation) as well as to fbSample.

**Failing test.** TEST_CASE("Innexus: analysis feedback decays after the input stops"), plugins/innexus/tests/integration/test_analysis_feedback.cpp: Feedback 0.5, Decay 1, held note, input stops; level 10 s later at least 20 dB lower, and lower for Decay 1 than for Decay 0.2.

**Verification.** Round 1, confirmed: The decay is only a per-pass factor exp(-decay*D/fs) with D = 512 reference samples (processor.cpp:620-624, 423), about 0.1 dB at decay 1, and the oscillator bank renormalises each frame to a target RMS (harmonic_oscillator_bank.h:327-348). The C5 probe rows hold 0.4 to 1.3 dB re before after 24 s in High Precision at feedback 0.2 to 1.0, and Low Latency feedback 0.5 holds too, while Low Latency 0.0 and 0.2 do die. Spec 123 (US2, SC-003) requires decay to silence, so this is not intended.

#### INX-106 — Measured: the Bow exciter puts DC on the output

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/waveguide_string.h:436-497`

**Problem.** The friction force of the bow is one-signed. BowExciter leaves DC blocking to the resonator, but WaveguideString takes its output tap before its DC blocker; only the loop is blocked. At Physical Model Mix 0 the raw bow force reaches the output with no blocker at all.

**Consequence.** Lost headroom, an offset into the limiter and following effects, and thumps at note start and end.

**Evidence.** `output = softClip(junction)` is returned before dcBlocker_. audit_accuracy: DC -14.3 dB re the signal through the waveguide, -3.5 and -1.8 dB at mix 0, up to 0.047 in mono and 0.080 in 4 / 8 voices. Presets with DC: Didgeridoo, Horn_Swell, Alien_Transmission (0.056), Bowed_Glass (0.032), Bowed_Ambient, Bowed_Cello, String_Ensemble, Clarinet_Reed, Crystalline_Bed.

**Suggested fix.** Add a DC blocker (about 10 Hz) per voice on the summed physical-model signal in processor.cpp, before the voice mix, or return the DC-blocked signal from WaveguideString and block the bow force at mix 0.

**Failing test.** TEST_CASE("Innexus: Bow leaves no DC"), plugins/innexus/tests/integration/test_physical_model_output_levels.cpp: Bow with Waveguide and with Modal, mix 0 and 1; |mean| of 1 s below -50 dB re RMS.

**Verification.** Round 1, confirmed: waveguide_string.h:453-457 returns softClip(junction) and sends only the loop copy through dcBlocker_, and at mix 0 processor.cpp:1955,2046 emits the raw bow force (residualSample = excitation); no later DC blocker was found in the Innexus processor. bow_exciter.h:16 leaves DC blocking to the resonator. The probe reports held DC of 0.009 to 0.047 in mono (audit_accuracy-results.txt:3415-3478), so headroom is lost when Bow is selected.

#### INX-107 — Measured: Bow with the Modal resonator falls silent above about C5

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h:1905-1940`

**Problem.** The bowed loop injects force with one fixed gain for every mode, while the damping b1 + b3 f^2 rises with the square of the mode frequency. The sustained level of a mode is injection divided by damping, so high notes get almost nothing.

**Consequence.** The upper half of the keyboard is unusable with this combination, although the bow keeps playing.

**Evidence.** `bowWeights_[k] * excitation * kBowInjectionGain` with kBowInjectionGain = 0.01f. audit_accuracy C2: note 66 -7.5 dBFS, 72 -25.5, 78 -62.8, 84 -101.6, 108 -115.9.

**Suggested fix.** modal_resonator_bank.h: scale the bowed injection of each mode with its own (1 - R), normalised so that the level at note 60 stays as it is, with an upper limit for stability of the bow feedback. Check other users of the bowed bank (bowInjectViaInputGains_ consumers are not affected).

**Failing test.** TEST_CASE("Innexus: bowed modal level is playable over the keyboard"), plugins/innexus/tests/integration/test_physical_model_output_levels.cpp: Modal + Bow, sustained RMS of notes 48, 60, 72, 84 within 18 dB of each other.

**Verification.** Round 1, confirmed: The stored probe shows Modal+Bow at -7.5, -25.5, -62.8 and -101.6 dBFS at notes 66, 72, 78 and 84 (audit_accuracy-C2_notes.csv), and the bowed loop injects with the fixed kBowInjectionGain=0.01 (modal_resonator_bank.h:1939). The stated cause (level = injection/damping) is only partly settled: a 76 dB fall in one octave looks more like bow self-oscillation failing to start (bow_exciter.h friction loop), so the proposed (1-R) scaling must be verified by measurement.

#### INX-108 — Measured: the first memory recall while a note sounds clicks at -29 dBFS

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/innexus/src/processor/processor.cpp:885-900`

**Problem.** Recall starts the crossfade only when a frozen frame is already playing. The first recall replaces the running frame at once. The snapshot's amplitudes are also level-normalised, so the bank's smoothed normalisation gain belongs to the old frame for a moment.

**Consequence.** A click and a short level bump when a slot is recalled in performance.

**Evidence.** `if (manualFreezeActive_) { beginHarmonicTransitionOnActiveVoices(...)`. audit_accuracy C3 recall on a moving timbre: click -29.4 dBFS, 58.4 dB over the background, overshoot 5.3 dB.

**Suggested fix.** Call beginHarmonicTransitionOnActiveVoices and set manualFreezeRecoverySamplesRemaining_ on every recall with an active voice, and snap the incoming bank's normalisation gain to the recalled frame.

**Failing test.** TEST_CASE("Innexus: first memory recall is click free"), plugins/innexus/tests/integration/harmonic_memory_tests.cpp: moving timbre, recall during a held note; peak above 12 kHz below -60 dBFS.

**Verification.** Round 1, confirmed: Recall starts the crossfade only if manualFreezeActive_ is already true (processor.cpp:886-891), so the first recall swaps frames at once through :1297 while normGainSmoothed_ still carries the old frame's gain (harmonic_oscillator_bank.h:345). The C3 probe row 'captured slot 1' reads -29.37 dBFS, 58 dB over background, 5.3 dB overshoot, while the second recall reads -89.6 dBFS, which supports the mechanism.

#### INX-109 — Measured: changing the Exciter on a held note clicks at -18 to -21 dBFS

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/innexus/src/processor/processor.cpp:1934-1957`

**Problem.** The exciter is chosen per sample by a switch on the current parameter value, with no crossfade. Resonance Type has one, the exciter does not.

**Consequence.** Automation or a click on the exciter menu during a note is audible as a click.

**Evidence.** `switch (exciterType)`. audit_accuracy C3: Impact, Bow and Residual in any order give high-frequency clicks of -18.4 to -21 dBFS.

**Suggested fix.** Keep the previous exciter per voice and crossfade old and new excitation over about 5 ms when the type changes.

**Failing test.** TEST_CASE("Innexus: exciter switch on a held note is click free"), plugins/innexus/tests/unit/processor/bow_exciter_switch_test.cpp: peak above 12 kHz below -50 dBFS for each change.

**Verification.** Round 1, confirmed: The exciter is selected per sample by switch(exciterType) (processor.cpp around 1945-1960) from the block parameter (:1148), and no previous-exciter state or crossfade exists, unlike resonance type. The finding overstates the range: in C3 only Impact to Bow, Bow to Residual and Bow to Impact on Modal click (-18 to -21 dBFS, 17 dB over background), while the other changes, including all Waveguide ones, sit at or near the background. It needs the physical model engaged and an exciter change during a note.

#### INX-110 — Text entry of percent and time values is parsed as the raw parameter range, not the displayed unit

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `plugins/innexus/src/controller/controller_param_display.cpp:184-372`

**Problem.** getParamStringByValue shows percent, ms, s and log values, but getParamValueByString is not overridden, so the SDK RangeParameter::fromString parses the number in the registered plain range (mostly 0..1, linear ms for ADSR/Release).

**Consequence.** Typing '50' for a percent parameter in a host's generic editor sets 100%; typing '100' for an ADSR time sets about 1.2 ms; '2' for Resonance Decay sets 5 s.

**Evidence.** vstparameters.cpp:187-193 clamps the scanned number to getMin/getMax then normalizes linearly; no getParamValueByString exists in plugins/innexus/src.

**Suggested fix.** Add Controller::getParamValueByString (controller_param_display.cpp, declare in controller.h) with the inverse of each formatter (percent, bipolar percent, level 0..200%, log ms/s with unit suffix, Hz, multiplier, curve), falling back to EditControllerEx1.

**Failing test.** TEST_CASE "Innexus_ParamStringRoundTrip", plugins/innexus/tests/unit/vst/: for each formatted ID and norm in {0.25,0.5,0.75}, getParamValueByString(getParamStringByValue(norm)) returns norm within the display rounding.

**Verification.** Round 1, confirmed: No getParamValueByString exists in plugins/innexus/src, so RangeParameter::fromString (vstparameters.cpp:180-195) clamps the typed number to the registered plain range, whereas getParamStringByValue displays percent and log times. ADSR Attack is registered linear 1-5000 ms (controller.cpp:635-638) but applied logarithmically, so typing 100 gives about 1.2 ms, and typing 50 on a 0..1 percent parameter gives 100 percent. It affects host text entry only (the uidesc has no CTextEdit), and sibling plugins do override it.

#### INX-111 — Evolution Speed and Mod 1/2 Rate processor defaults are the range minimum, not the registered defaults

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** parameters | **At:** `plugins/innexus/src/processor/processor.h:656-672`

**Problem.** Processor and state default these normalized values to 0.0 (0.01 Hz) while the controller registers 0.1 Hz and 1.0 Hz.

**Consequence.** On a fresh instance, enabling Evolution (or unsyncing a modulator before touching Rate) runs at 0.01 Hz, a 100 s cycle, while a controller that has not been synced from component state shows 0.10 Hz or 1.0 Hz; reset-to-default disagrees with the startup value.

**Evidence.** `evolutionSpeed_{0.0f}`, `mod1Rate_{0.0f}`, `mod2Rate_{0.0f}`; component_state.h:94 `float evolutionSpeed = 0.0f;`; controller.cpp:398 `0.01, 10.0, 0.1`.

**Suggested fix.** In processor.h and state/component_state.h default evolutionSpeed to kEvolutionSpeedHzRange.toNorm(0.1f) and mod1Rate/mod2Rate to kModRateHzRange.toNorm(1.0f) (parameters/state_ranges.h).

**Failing test.** TEST_CASE "Innexus_RateDefaults_MatchRegistration", plugins/innexus/tests/unit/vst/: getState of a fresh processor parsed into ComponentState has evolutionSpeed, mod1Rate, mod2Rate equal to the controller's defaultNormalizedValue (margin 1e-6).

**Verification.** Round 1, confirmed: processor.h:656, 662, 672 and component_state.h:94, 99, 106 default these normalized values to 0.0, which is 0.01 Hz (state_ranges.h:35, 38), while the controller registers 0.1 Hz for Evolution Speed (controller.cpp:398) and a different non-minimum value for the mod rates. Enabling Evolution on a fresh instance therefore runs a 100 s cycle, and reset-to-default disagrees with the startup value. A host that syncs component state shows the true 0.01 Hz, so the UI is not lying there.

#### INX-112 — Bow keeps bowing at full force after the envelope has reached zero

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `dsp/include/krate/dsp/processors/bow_exciter.h:325-334`

**Problem.** The envelope is used as an acceleration that only adds to bowVelocity_, and nothing lowers the velocity again. release() says the ADSR ramps the velocity down, but at envelope 0 the bow holds its last speed. Decay and Sustain have no effect on the bow either.

**Consequence.** After note-off the string or modal bank is still driven at full strength, so a long release is a fading bowed tone instead of a bow that lifts and lets the body ring.

**Evidence.** `bowVelocity_ += acceleration * invSampleRate_ * rateScale; ... std::clamp(bowVelocity_, 0.0f, velocityCeiling);`. Measured: force at envelope 1 is 0.03346, and 0.03320 after 2 s at envelope 0. Voice with a 5 s release on Modal: rms 0.544 held, 0.449 after 1 s, which is the release gain (0.819) alone.

**Suggested fix.** bow_exciter.h: add an opt-in setEnvelopeScalesVelocity(bool), default off so Membrum's Friction does not change, that uses `velocityCeiling = maxVelocity_ * speed_ * envelopeValue_`. Turn it on in InnexusVoice::prepare. It changes bowed presets with sustain below 1, so ask for a ruling.

**Failing test.** TEST_CASE("Innexus_Bow_StopsWhenTheEnvelopeIsZero") in plugins/innexus/tests/unit/processor/innexus_voice_bow_test.cpp: trigger voice.bowExciter at 0.8, run 1 s at envelope 1, then 0.1 s at envelope 0 with feedback 0; assert |force| < 1 % of the held force. Today 99 %.

**Verification.** Round 1, confirmed: bow_exciter.h:329-334 only adds envelopeValue_*kMaxAcceleration to bowVelocity_ and clamps to maxVelocity_*speed_, so at envelope 0 the bow holds its speed, contrary to the release() comment at :201-207; processor.cpp:1944-1951 feeds it nothing else. With ADSR Amount 0 (the bypass default) note-off only applies releaseGain to the output (processor.cpp:2113-2119), so the resonator stays bowed through the release; with Amount above 0 the output gain follows the ADSR, but the bow force still ignores Decay, Sustain and release.

#### INX-113 — Switching the exciter to Bow on a held note gives no bow until the next note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:1942-1951`

**Problem.** BowExciter produces force only after trigger(), which is called only in initVoiceForNoteOn when the type is already Bow. The render loop switches the exciter live but never triggers the bow on sounding voices.

**Consequence.** Moving Exciter Type from Residual or Impact to Bow under a held note drops the excitation: the resonator rings out and the held note goes silent.

**Evidence.** bow_exciter.h process(): `if (!active_) { prevFeedbackVelocity_ = feedbackVelocity; return 0.0f; }`. Measured 1 s after the switch: Modal rms 0.0000000 against 0.0313 after a new note; Waveguide 0.0007 against 0.259.

**Suggested fix.** processor.cpp, Processor::render, in the per-cell block that calls setBowModeActive: when isBowExciter and !v.bowExciter.isActive(), set pressure, speed and position from the atomics and call v.bowExciter.trigger(v.velocityGain). Clear the bow (reset) in initVoiceForNoteOn for a note with another exciter, so isActive() means this note's bow.

**Failing test.** TEST_CASE("Innexus_ExciterSwitchToBow_BowsTheHeldNote") in plugins/innexus/tests/unit/processor/bow_exciter_switch_test.cpp: Modal + Impact, hold key 57 for 0.5 s, set kExciterTypeId 1.0, render 1 s; assert that the rms of the last 8000 samples is > 0.01. Today 0.

**Verification.** Round 1, confirmed: The only bowExciter.trigger() is in initVoiceForNoteOn under exciterType==Bow (processor_midi.cpp:302-308), and BowExciter::process returns 0 while !active_ (bow_exciter.h process); the live switch at processor.cpp:1936-1955 and 1565-1573 never triggers it, so a never-bowed voice gets no excitation after a mid-note switch. The consequence is overstated: only the residual/resonator path drops out (total silence needs Physical Model Mix near 100%), because the harmonic bank keeps sounding (processor.cpp mix: vL*harm + monoMix).

#### INX-114 — Resonance Decay and Resonance Brightness reach the waveguide string only at the next note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:325-328`

**Problem.** WaveguideString::setDecay and setBrightness are called only in initVoiceForNoteOn, although the string smooths both for live use. The modal bank gets the same two parameters at every frame broadcast.

**Consequence.** Moving Resonance Decay or Brightness while a string note rings does nothing; the same knobs work live on the modal resonator.

**Evidence.** `voice.waveguideString.setDecay(resonanceDecay); voice.waveguideString.setBrightness(resonanceBrightness);` are the only calls in plugins/innexus/src. Measured rms 0.4 s after decay norm 1.0 -> 0.2: Waveguide 0.063656, the same as with no change; Modal 0.000001 against 0.106834.

**Suggested fix.** processor.cpp, broadcastFrameToVoices: after modalResonator.updateModes, call v.waveguideString.setDecay(resDecay) and setBrightness(resBrightness) when the value differs from the last one sent to that voice. An unconditional call would restart the string's smoothers on every frame.

**Failing test.** TEST_CASE("Innexus_WaveguideString_DecayIsLive") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp: Waveguide + Impact at decay norm 1.0, key 57; after 8192 samples set the decay to 0.2; assert that the rms 0.4 s later is < 0.1 x that of a render without the change. Today the two are equal.

**Verification.** Round 1, confirmed: The only calls to waveguideString.setDecay and setBrightness in plugins/innexus/src are in initVoiceForNoteOn (processor_midi.cpp:327-328), while broadcastFrameToVoices passes both parameters live to the modal resonator only (processor.cpp:2481-2483). The string's setters feed smoothers meant for live change (waveguide_string.h:209-221), and no document found says they are latched per note, so both knobs do nothing on a held string note.

#### INX-115 — Resonator crossfade gain match reads an energy the modal bank never updates, and is dropped in one step at the end of the fade

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:1999-2028`

**Problem.** Innexus drives the bank with processSample(), but only process() updates controlEnergy_ and perceptualEnergy_, so both modal energies are always 0. Modal to Waveguide therefore always clamps gainMatch to 0.25. When the fade ends, the output goes from newOut x gainMatch to newOut. The bow's energy limiter also reads 0 from the modal bank and never acts.

**Consequence.** Once the string sounds after a type switch (today it is silent, see the finding on that switch), its level jumps by 12 dB at the end of the 23 ms fade. A bow on the modal bank has no force limiter.

**Evidence.** `gainMatch = std::clamp(gainMatch, 0.25f, 4.0f);` with eOld = modalResonator.getPerceptualEnergy(); the assignment `controlEnergy_ = controlAlpha_ * controlEnergy_ + ...` stands only in ModalResonatorBank::process (modal_resonator_bank.h:1016). Measured: bowed modal at pressure 1, position 0.5, speed 1 sits at rms 0.986.

**Suggested fix.** processor.cpp, the crossfade branch: remove gainMatch and keep the equal-power fade, or glide it back to 1 after the fade. For the bow, keep a per-voice follower of the modal output in InnexusVoice and pass that to bowExciter.setResonatorEnergy; this changes bowed presets, so it needs a ruling.

**Failing test.** TEST_CASE("Innexus_ResonanceTypeSwitch_NoStepAtFadeEnd") in plugins/innexus/tests/unit/processor/waveguide_integration_test.cpp, after the string is started on a switch: Modal -> Waveguide under a held Bow note; assert that the rms of the 200 samples after the fade end is within 3 dB of the 200 before it.

**Verification.** Round 1, confirmed: Innexus calls modalResonator.processSample (processor.cpp:1990, 2035), while controlEnergy_/perceptualEnergy_ are written only in ModalResonatorBank::process (modal_resonator_bank.h:1011-1019), so both modal energies stay 0: the bow limiter never acts on the modal bank, and Modal->Waveguide clamps gainMatch to 0.25 whenever the string has energy, then drops it at the fade end (processor.cpp:2005-2027). The 12 dB step needs a string that already has a delay length (set only by noteOn, processor_midi.cpp:334, e.g. Waveguide->Modal->Waveguide or a reused voice); otherwise gainMatch is 1. The bowed-modal rms figure was not re-measured.

#### INX-116 — Sympathetic resonator merge recomputes the pole but not the gain: raising Sympathetic Decay and repeating a note gives up to +20 dB

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `dsp/include/krate/dsp/systems/sympathetic_resonance.h:199-222`

**Problem.** When a new note merges into an existing resonator, coeffs_ and rSquareds_ are recomputed with the current Q, but gains_, the inverse of the peak gain for the old Q, is kept. The peak gain scales with Q, so the normalisation is off by the ratio of the two Qs.

**Consequence.** After Sympathetic Decay is turned up, the next note on a pitch that still has resonators makes the sympathetic ring up to 10 times louder than intended. After it is turned down, up to 10 times quieter.

**Evidence.** The merge branch ends with `coeffs_[midx] = coeffs.coeff; rSquareds_[midx] = coeffs.rSquared;`; gains_ is set only in the new-slot branch. Measured, 0.1 sine at 220 Hz, amount 1: fresh resonators at decay 1 peak at 0.00368; added at decay 0 and merged at decay 1, 0.03674.

**Suggested fix.** sympathetic_resonance.h, noteOn, merge branch: after the coefficients are set, add `gains_[midx] = computeResonatorPeakGainInverse(coeffs, newFreq) / std::sqrt(static_cast<float>(partialNumbers_[midx]));`.

**Failing test.** TEST_CASE("SympatheticResonance_MergeKeepsUnityPeak") in plugins/innexus/tests/unit/processor/sympathetic_resonance_integration_test.cpp: noteOn(1) at setDecay(0), setDecay(1), noteOn(2) with the same partials; drive with a 220 Hz sine for 2 s; assert that the peak is within 1 dB of a fresh instance at decay 1. Today +20 dB.

**Verification.** Round 1, confirmed: The merge branch (sympathetic_resonance.h:199-222) rewrites coeffs_ and rSquareds_ with the current userQ_ but keeps gains_, which is set only for new slots (lines 247-248); peak gain scales with Q and setDecay spans Q 100 to 1000 (called at processor.cpp:1165), so the error reaches 20 dB either way. It needs Sympathetic Decay to change while a resonator within 0.3 Hz is still ringing, including a re-triggered note. The sympathetic path is low in level (-46 to -26 dB coupling), which limits the impact.

#### INX-118 — At Physical Model Mix 0 the Impact and Bow exciters replace the residual with their raw excitation signal

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor.cpp:1936-2047`

**Problem.** The switch over exciterType writes one variable, excitation, and the dry path uses it as residualSample. With Impact or Bow the residual synthesizer is not run at all, and the raw hammer pulse or bow force takes its place in the residual slot.

**Consequence.** Changing Exciter Type with the physical model fully off removes the analysed noise part of the sound and adds a thump or a bow-force signal, scaled by Residual Level. At partial mix settings the raw exciter is heard beside the resonator.

**Evidence.** `float residualSample = excitation; ... float resContrib = residualSample * perVoiceResLevel;`, while physical_model_mixer.h promises `At mix=0: output = harmonic + residual (bit-exact current behavior)`. Measured at mix 0: Residual gives a first-50-ms peak of 0.00075 and rms 0.00037 at 0.5 s; Impact a 0.103 peak and then exactly 0; Bow rms 0.0125.

**Suggested fix.** processor.cpp, voice loop: compute `const float residualSample = hasResidual ? v.residualSynth.process(...) : 0.0f;` for every exciter type, and use it for resContrib. Use the Impact or Bow output only as the resonator's excitation. It changes presets that use those exciters below mix 1, so ask for a ruling.

**Failing test.** TEST_CASE("Innexus_MixZero_ExciterTypeIsInaudible") in plugins/innexus/tests/unit/processor/test_physical_model.cpp: mix 0, source with residual; render key 57 with each exciter type; assert that the three renders are equal. Today the peaks are 0.00075 / 0.103 / 0.035.

**Verification.** Round 1, confirmed: processor.cpp:1936-1959 sets residualSample = excitation, so with Impact or Bow residualSynth.process is not run and the raw pulse or bow force enters the dry term, which PhysicalModelMixer keeps at full weight at mix 0. Spec 127 FR-023/024 and physical_model_mixer.h:18-25 define dry as harmonic + residual; spec 128 FR-030/031 only choose what excites the resonator and document no replacement of the dry residual.

#### INX-119 — Re-striking a held key rescales the whole ringing resonator to the new velocity in one sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:182`

**Problem.** On a retrigger the resonator state is kept on purpose, but voice.velocityGain, which multiplies the finished voice output, jumps to the new velocity at once.

**Consequence.** A soft hit after a hard one on the same key drops the ringing tail instantly with a click; a hard hit after a soft one makes the old tail jump up.

**Evidence.** `voice.velocityGain = velocity;` and in render `vL *= v.velocityGain;`. Measured, key 45 at velocity 1.0 then 0.1 while ringing (Modal, Impact): the rms goes from 0.699 to 0.069, with a one-sample step of 0.636.

**Suggested fix.** innexus_voice.h and render: glide the gain that multiplies the voice from its old to its new value over antiClickLengthSamples on a retrigger; snap it for a voice that was not active.

**Failing test.** TEST_CASE("Innexus_Retrigger_VelocityChangeDoesNotClick") in plugins/innexus/tests/integration/transition_crossfade_tests.cpp: Modal + Impact, quiet partials (0.005), decay 5 s, key 45 at velocity 1.0, then 0.1 at 8 positions 64 samples apart; assert that the step at the second note-on is < 2 x the largest normal step.

**Verification.** Round 1, confirmed: processor_midi.cpp:182 writes velocityGain at once and processor.cpp:2060-2061 multiplies the finished voice by it with no smoother. The crossfade on a retrigger (innexus_voice.h:217-233, applied earlier at processor.cpp:1924) only blends the oscillator banks, so the ringing output is scaled by new/old velocity in one sample. It needs a re-strike with a different velocity while the voice is still active (held or releasing).

#### INX-120 — The balance of harmonics and residual depends on the recording level of the source

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:320-350`

**Problem.** loadFrame brings the harmonics of every frame to the same RMS (.5), but ResidualSynthesizer plays ResidualFrame::totalEnergy at its absolute level. Nothing applies the harmonic gain to the residual.

**Consequence.** The same sample recorded 20 dB lower comes back with 20 dB less noise against the same tone. In a decaying sample the residual fades against harmonics that stay at full level.

**Evidence.** `targetNormGain = std::min(kTargetOscRms / expectedRms, kMaxNormGain);` against `float energyScale = latchedFrame_.totalEnergy / std::sqrt(...)`. Measured with the Processor: partial amplitudes of .03 and .5 both settle at an output RMS of about .35, while energyScale is linear in the source level, so the balance moves by 24 dB between them.

**Suggested fix.** Expose the bank's current gain (float normalizationGain() const, returning normGainSmoothed_) and in Processor::broadcastFrameToVoices and initVoiceForNoteOn multiply totalEnergy of the copy given to residualSynth.loadFrame by it. This changes the residual level of every preset, so it needs a user ruling and a reference gain that keeps a typical sample where it is.

**Failing test.** TEST_CASE("Harmonic to residual balance does not depend on the source level", "[innexus][residual][integration]") in plugins/innexus/tests/integration/residual_integration_tests.cpp: inject one analysis and the same analysis with all amplitudes and residual energies x .1; render harmonic-only and residual-only for both; assert that the harmonic / residual RMS ratio agrees within 1 dB (today 20 dB apart).

**Verification.** Round 1, confirmed: loadFrame scales only the bank amplitudes toward a fixed 0.5 RMS (harmonic_oscillator_bank.h:320-348, gain capped at 20), while residual_synthesizer.h:322 uses totalEnergy at its absolute level; processor.cpp only multiplies by the user level, and a grep of both analysers showed no input-level normalisation. So the harmonic/residual balance moves about 1 dB per dB of source level, and no comment or doc found rules it intended.

#### INX-121 — Residual noise is resynthesised 10.3 dB below the level it was analysed at

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/residual_synthesizer.h:322`

**Problem.** energyScale = totalEnergy / sqrt(N) leaves out three constants: the power of the Hann analysis window (3/8), the variance of the uniform noise source (1/3) and the mean power of the synthesis window after overlap-add (3/4).

**Consequence.** At Residual Level 1.0 the noise of the source returns at 31 % of its amplitude, so the knob's unity is not unity.

**Evidence.** White noise through ResidualAnalyzer (no partials) and ResidualSynthesizer: -10.3 dB RMS, flat in frequency. sqrt(3/8 x 1/3 x 3/4) = .306 = -10.3 dB.

**Suggested fix.** residual_synthesizer.h, synthesizeHop(): multiply energyScale by a named constant 1 / sqrt(3/8 x 1/3 x 3/4) = 3.266. Existing presets were voiced without it, so either divide the plain range of Residual Level by the same factor at the one place where resLevel is read, or ask for a ruling.

**Failing test.** TEST_CASE("Residual analysis and synthesis keep the level of white noise", "[processors][residual]") in dsp/tests/unit/processors/residual_analyzer_tests.cpp: 2 s of white noise at RMS .1, frames of 1024 / 512 with an empty HarmonicFrame, rendered by ResidualSynthesizer; assert that the output RMS is within 1 dB of .1 (today -10.3 dB).

**Verification.** Round 1, confirmed: energyScale = totalEnergy/sqrt(N) (residual_synthesizer.h:322-323): Hann analysis gives totalEnergy^2 = 3N sigma^2/8, uniform noise has variance 1/3 (:284), and the Hann synthesis window with colaNormalization 1 (stft.h:477-495, prepared with applySynthesisWindow at residual_synthesizer.h:245) averages 0.75, so output power is 3/32 of the input, -10.3 dB. The comment at :318-321 claims the analysed PSD is reproduced, and the Residual Level maximum of 2.0 (+6 dB) cannot make it up. This applies to sample mode; live coring uses a different energy convention.

#### INX-122 — A pitch change of more than one semitone clicks, most with Stereo Spread up

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:386`

**Problem.** setTargetPitch and loadFrame start a 3 ms crossfade from crossfadeOldLevel_, one held sample value, and that value is the mean of left and right. With Stereo Spread the left and right outputs both step to their mean at the change. Innexus already runs the bank with setContinuousFrequencyUpdates(true), which keeps phase and level across a frequency change, so the crossfade only adds a 3 ms hole with a constant offset.

**Consequence.** A pitch bend that moves by more than a semitone per event, as stepped automation or a fast wheel move does, clicks at every such event.

**Evidence.** `crossfadeOldLevel_ = lastOutputSample_;` and `lastOutputSample_ = (left + right) * 0.5f;`. Measured with the Processor, 20 bends of 3 semitones, largest sample-to-sample step: Stereo Spread 1: .377 against .099 in the steady note; Stereo Spread 0: .149 against .126.

**Suggested fix.** harmonic_oscillator_bank.h, loadFrame() and setTargetPitch(): start the crossfade only when !continuousFrequencyUpdates_. For the banks that keep it, store the left and right output separately and fade each channel from its own value.

**Failing test.** TEST_CASE("A 3 semitone pitch step does not click with stereo spread", "[processors][harmonic_oscillator_bank]") in dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp: bank at 44.1 kHz with setContinuousFrequencyUpdates(true), 10 harmonics, setStereoSpread(1), render 1 s, call setTargetPitch(220 x 2^(3/12)); assert that the largest step of either channel in the next 300 samples is at most 1.3 times the largest steady step (today 3.8 times).

**Verification.** Round 1, confirmed: Innexus voices run with setContinuousFrequencyUpdates(true) (innexus_voice.h:156,176), yet setTargetPitch/loadFrame still start the crossfade (harmonic_oscillator_bank.h:381-389) from lastOutputSample_=(L+R)/2 (line 973) and apply that one value to both channels (961-966), so with spread each channel steps by about half of L-R; pitch bend reaches it directly (processor_midi.cpp:607). It needs more than 1 semitone per event; the quoted step sizes were not re-measured, and at spread 0 mainly a 3 ms held-value dip remains.

#### INX-123 — A preset without a sample does not stop a running analysis: the old sample lands on top of it

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/innexus/src/processor/processor_state.cpp:474-478`

**Problem.** applyState starts a new analysis only when the state has a file path; otherwise it just clears loadedFilePath_. An analysis still running (or finished and not yet taken) for the previous sample is neither cancelled nor dropped, so process() installs it after the preset was applied and overwrites the preset's ADSR.

**Consequence.** Load a sample, then pick a preset without one before the analysis ends (5.8 s for a 60 s file here): the preset's envelope is replaced seconds later and the previous sample becomes the sound source, while the state no longer names it, so a save cannot bring it back.

**Evidence.** 'if (!s.filePath.empty()) loadSample(s.filePath); else loadedFilePath_.clear();'. Measured: preset with attack 800, amount 0.50 and no path loaded 50 ms after loadSample of a 60 s file; later attack 5000, amount 1.00, path '' and a note peaks at 0.0832 from the old sample. None of the 54 factory presets contains a .wav or .aif path.

**Suggested fix.** src/dsp/sample_analyzer.{h,cpp}: add void discard() that does what the start of startAnalysis does (cancel(); joinThread(); complete_ = false; cancelled_ = false; drop the result). processor_state.cpp applyState: in the else branch call sampleAnalyzer_.discard() before loadedFilePath_.clear(). The analysis loops check cancelled_ every 512 samples, so the join is short. Do it with the atomic hand-over of the race finding in sample_analyzer.cpp.

**Failing test.** TEST_CASE "Innexus: a state without a sample drops the analysis still running" in plugins/innexus/tests/integration/state_load_threading_tests.cpp: on an active processor loadSample of a 10 s WAV, at once setState of a ComponentState without filePath and with attack 800 and amount 0.5, then process() with pauses for longer than a control analysis of the same file takes; assert the ADSR values are still the state's and a note-on stays silent.

**Verification.** Round 1, confirmed: applyState only clears loadedFilePath_ for a state without a path (processor_state.cpp:474-478) and never cancels the analyzer, so checkForNewAnalysis (processor.cpp:512-514, 2318-2362) later installs the old sample and overwrites the preset's attack/decay/sustain/release, forces adsrAmount to 1 and sets the sustain loop. The 'old sample becomes the source' part also happens when the analysis had already finished, since a state without residual frames deliberately leaves the analysis alone, so the real defect is the overwritten envelope. It needs a preset switch inside the analysis time.

#### INX-124 — Each further sample load leaks the whole analysis it retires

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/innexus/src/processor/processor.cpp:2358-2368`

**Problem.** checkForNewAnalysis stores the replaced analysis in the single pointer pendingDeletion_ without looking at what is already there. Only setActive and terminate free it, so from the third load within one activation the pointer to the previous retired analysis is overwritten and lost. The comment calls this theoretical; auditioning samples does it every time.

**Consequence.** Memory grows by about 20 MB per minute of sample audio on every load after the second, and is not returned when the plugin is deactivated or removed: trying out a folder of long samples can use gigabytes in one session.

**Evidence.** 'pendingDeletion_ = oldAnalysis;'. Heap in use after each of 6 loads of a 60 s file in one activation: 23.3, 43.7, 64.0, 84.4, 104.7, 125.1 MB; after setActive(false) 104.7 MB, so only one of five retired analyses was freed.

**Suggested fix.** Replace pendingDeletion_ with a lock-free list: add 'SampleAnalysis* nextRetired = nullptr;' to SampleAnalysis and 'std::atomic<SampleAnalysis*> retired_{nullptr};' to Processor. checkForNewAnalysis pushes oldAnalysis with a compare_exchange (release). cleanupPendingDeletion takes the list with exchange(nullptr, acquire) and deletes every node; the destructor does the same. Also call it at the start of Processor::loadSample. Free only under lifecycleMutex_, never in process(): getState and applyState read currentAnalysis_ under that mutex and may still be copying the retired analysis. Reset nextRetired in the copy applyState makes of the base analysis.

**Failing test.** TEST_CASE "Innexus: repeated sample loads free the analyses they replace" in plugins/innexus/tests/unit/process_allocation_test.cpp: count live SampleAnalysis objects (a test-only accessor for the length of the retired list, or a static counter), load a short WAV 5 times on an active processor and take each with process(); assert at most 2 analyses (current plus one retired) are alive after every load.

**Verification.** Round 1, confirmed: checkForNewAnalysis overwrites the single pendingDeletion_ pointer without freeing it (processor.cpp:2355-2368), and it is freed only in setActive and the destructor (processor.cpp:68, 145-165), so every sample load after the second in one activation loses a whole SampleAnalysis. The comment there accepts one extra leak on the false premise that setActive runs between loads; the state-load path (processor_state.cpp:276) is not affected.

#### INX-125 — Two threads move and reset the same unique_ptr in the analysis hand-over

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:66-80, 137-143`

**Problem.** result_ is a plain unique_ptr. process() polls isComplete() and moves result_ out in takeResult() on every call, and complete_ stays true after the first analysis. startAnalysis, on the message thread, sets complete_ to false and then calls result_.reset(). complete_ only orders the analysis thread with its readers; an audio thread that already read true is not held off, so the move and the reset can run together. If an analysis publishes its result while startAnalysis waits in joinThread, both sides can see the same non-null pointer.

**Consequence.** Loading a second sample at the moment the first analysis finishes can leave the audio thread owning an analysis the message thread has just deleted: a use after free or double delete. The window is a few instructions wide, so it is rare.

**Evidence.** 'complete_.store(false); cancelled_.store(false); result_.reset();' against 'if (!isComplete()) return nullptr; return std::move(result_);'. ThreadSanitizer, one thread loading and one polling as process() does: data race, startAnalysis line 80 against takeResult line 142. AddressSanitizer saw no crash in about 15,900 loads, of which 13,284 results were taken, so the crash itself is not reproduced.

**Suggested fix.** src/dsp/sample_analyzer.{h,cpp}: make result_ a 'std::atomic<SampleAnalysis*>'. analyzeOnThread publishes with exchange(analysis.release(), release) and deletes what it got back; takeResult returns unique_ptr(result_.exchange(nullptr, acquire)); startAnalysis, and the destructor after joinThread, delete result_.exchange(nullptr, acquire). Exactly one side then ever gets a pointer.

**Failing test.** TEST_CASE "SampleAnalyzer: a load while the audio thread takes a result hands each result to one owner" in plugins/innexus/tests/integration/state_load_threading_tests.cpp: one thread polls isComplete / takeResult, the other calls startAnalysis on a 0.05 s WAV some hundred times with varying pauses; red under ThreadSanitizer today.

**Verification.** Round 1, confirmed: startAnalysis stores complete_=false and then result_.reset() (sample_analyzer.cpp:78-80) while process() calls checkForNewAnalysis, and takeResult moves the same plain unique_ptr after an acquire load that may predate that store (:137-143, processor.cpp:2320-2323); the analysis thread can publish during joinThread (:662-663). lifecycleMutex_ and pendingLoadState_ do not exclude the audio thread from this pair, so the race is real, but the window is a few instructions and needs a second load to coincide with the first finishing.

#### INX-126 — An offline render that starts before the analysis is done is silent

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/innexus/src/processor/processor.cpp:154-164, 513-517`

**Problem.** A state load starts the sample analysis on a background thread and process() only polls for it. No code in plugins/innexus/src looks at processMode, so an offline render runs at full speed past the analysis. handleNoteOn returns when there is no analysis, so notes that start before it lands are dropped for good.

**Consequence.** A host or command line that opens a project and bounces at once, or that bounces on a fresh instance, writes silence, or a file that begins silent and differs from run to run. A bounce on an instance that has been open for some seconds is right.

**Evidence.** Measured with processMode kOffline, state with a 10 s sample, note at sample 0, 4 s rendered: peak 0.0000 straight after setState and setActive(true), 0.6010 when the analysis was waited for. The cold render took 0.001 s, the analysis 0.47 s. handleNoteOn: 'if (!isSidechainMode && (!analysis || analysis->frames.empty())) return;'. Which hosts bounce on a fresh instance was not checked.

**Suggested fix.** src/dsp/sample_analyzer: add void waitUntilDone() that joins the analysis thread without cancelling it. Processor::setActive(true): when processSetup.processMode is kOffline call sampleAnalyzer_.waitUntilDone(). Processor::loadSample: the same right after startAnalysis when the mode is kOffline. Both run on a host thread; process() never waits, and its first call then takes the finished result before it delivers the events.

**Failing test.** TEST_CASE "Innexus: an offline render waits for the state's sample" in plugins/innexus/tests/integration/state_load_threading_tests.cpp: setupProcessing with kOffline, setState with a WAV path, setActive(true), render 1 s at once with a note-on at sample 0; assert the peak is above 0.01.

**Verification.** Round 1, confirmed: Nothing in plugins/innexus/src reads processMode; loadSample only starts a background thread (processor.cpp:2375-2381), process() only polls, and handleNoteOn drops a sample-mode note while there are no analysis frames (processor_midi.cpp:350). A state load supplies at most residual frames, not harmonic frames, so an offline render that begins before the analysis finishes loses those notes; how often hosts bounce that early is unverified.

#### INX-127 — A state load takes over the display entry of another live instance with the same id

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** threading | **At:** `plugins/innexus/src/processor/processor_state.cpp:582-587`

**Problem.** Every state carries the display instance id, so a duplicated track, or one preset loaded in two instances, gives two live processors one id. applyState then calls registerInstance, which overwrites the other instance's entry, and unregisterInstance(id) without the data pointer, which erases whichever entry is there. The controller keeps the raw pointer it looked up in setComponentState and never checks it again. Disrumpo fixed the same defect with registerInstanceIfFree and the two-argument unregisterInstance.

**Consequence.** When a host restores both processors before both controllers, the first editor shows the second instance's data on the fallback path, which also runs in hosts with DataExchange while an open editor has had no sound for 330 ms. If the second instance is then removed, that editor reads freed memory every 30 ms.

**Evidence.** 'unregisterInstance(instanceId_); instanceId_ = s.instanceId; ... registerInstance(instanceId_, &sharedDisplay_);'. Measured with two processors and one state: after the first load the id maps to the first processor, after the second load to the second; after the first one's terminate() the id maps to null while the second is alive. The read of freed memory is reasoned from the code, not reproduced.

**Suggested fix.** processor_state.cpp applyState: as in plugins/disrumpo/src/processor/processor_state.cpp 249-261, adopt the stored id only when registerInstanceIfFree succeeds, then unregister the old id with the data pointer; else keep the own id. processor.cpp terminate(): unregisterInstance(instanceId_, &sharedDisplay_). The controller reads the id from the state bytes, so when the processor kept its own id it must be told: send the id in a message that Controller::notify stores. In onDisplayTimerFired look the id up at each fallback tick instead of using a kept pointer.

**Failing test.** TEST_CASE "Innexus: two instances loaded from one state keep their own display entries" in plugins/innexus/tests/unit/vst/controller_state_tests.cpp: load one state with an instance id into processors A and B; assert lookupInstance(id) still returns A's data after B's load, and that A's entry is still there after B.terminate().

**Verification.** Round 1, confirmed: processor_state.cpp:582-587 uses the overwriting registerInstance and the one-argument unregister, processor.cpp terminate (line 125) does the same, and the controller looks the raw pointer up only in setComponentState (controller_state.cpp:84-92) and reads it in the fallback (controller_view_sync.cpp:274-282); Disrumpo guards this with registerInstanceIfFree. A wrong or dangling pointer is only reachable when both processors restore before the controllers and DataExchange has not delivered since the last editor close (dataExchangeActive_ is sticky until lastClose), so it is narrow; the use-after-free is reasoned, not reproduced.

#### INX-130 — In poly mode a new note starts at the unbent pitch and jumps to the bent one a hop later

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:453-463, 594-597`

**Problem.** The poly note-on passes 0.0f as pitch bend to initVoiceForNoteOn while voice.pitchBendSemitones holds the current wheel position, which the next broadcast uses. handlePitchBend also writes only the first maxVoices voices, so after a voice-mode change the others keep an old bend.

**Consequence.** Each note played with the wheel off centre starts with up to 11.6 ms at the wrong pitch (up to an octave off) and then jumps.

**Evidence.** `0.0f, // fresh pitch bend for new voice`. Measured with bend +12 and a fresh A3 in 8 Voices: first 512 samples 0.363 at 220 Hz and 0.009 at 440 Hz; later 0.000 at 220 Hz and 0.486 at 440 Hz.

**Suggested fix.** processor_midi.cpp, handleNoteOn poly branch: pass voice.pitchBendSemitones, as the mono branch does. handlePitchBend: store the bend in all voices_, not only the first maxVoices.

**Failing test.** TEST_CASE "Innexus_PolyNoteOnStartsAtTheBentPitch" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: bend +12, note 57 in 8 Voices; assert the first 512 samples carry 440 Hz at least 20 dB above 220 Hz.

**Verification.** Round 1, confirmed: The poly branch passes 0.0f as bend (processor_midi.cpp:457) and initVoiceForNoteOn loads the bank at that pitch without clearing voice.pitchBendSemitones, which broadcastFrameToVoices (processor.cpp:2446-2451) applies at the next frame, so a bent note starts unbent and then jumps. Where no further frame loads it stays unbent until the wheel moves. handlePitchBend (processor_midi.cpp:594) also updates only the first maxVoices voices.

#### INX-131 — Tuning expression waits for the next analysis frame, and is lost while no frame loads

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:70-75`

**Problem.** onNoteExpression stores expressionTuning but does not call oscillatorBank.setTargetPitch, which handlePitchBend does. The pitch changes only when broadcastFrameToVoices runs, once per hop; in sample mode it does not run during low-confidence frames (the branch that sets isFrozen) or after the last frame of an analysis without residual frames.

**Consequence.** MPE slides move in steps of one hop (11.6 ms at a 512-sample hop) and stop responding in noisy or ended parts of the sample.

**Evidence.** `voice->expressionTuning = 240.0f * (static_cast<float>(value) - 0.5f); break;` and, in processor.cpp, `else { voice_.isFrozen = true; }` without a broadcast and `else if (hasSampleResidual)` around the last-frame reload.

**Suggested fix.** processor_midi.cpp: factor the pitch update of handlePitchBend into `applyVoicePitch(InnexusVoice&)` (base pitch, pitchBendSemitones + expressionTuning, oscillatorBank.setTargetPitch) and call it from the kTuningTypeID case as well.

**Failing test.** TEST_CASE "Innexus_TuningExpressionActsWithoutANewFrame" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: analysis without residual frames, hold a note past the last frame, send kTuningTypeID for +12 semitones, assert the fundamental has doubled 50 ms later.

**Verification.** Round 1, confirmed: onNoteExpression only stores expressionTuning (processor_midi.cpp:72-75); apart from note-on and handlePitchBend it reaches the bank only through broadcastFrameToVoices, which in sample mode runs per analysis hop and not during low-confidence frames (processor.cpp:1654-1657) or manual freeze (:1597), unless an evolution or blend rebuild broadcasts. Slides therefore step at hop rate and can stall; the past-the-last-frame case needs an analysis without residual frames (:1659) and is rare.

#### INX-132 — First note after Amount rises from 0 starts at full level before its attack

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor.cpp:692-726, 2081-2086`

**Problem.** adsrAmountSmoother of a voice runs only while that voice is active. A change of Amount while the voice is idle, including the automatic 0 to 1 after a sample load, is therefore glided at the start of its next note: for the 15 ms smoothing time the envelope is partly bypassed.

**Consequence.** The first note of each of the voices after loading a sample begins with a loud blip before the detected attack.

**Evidence.** `voice.adsrAmountSmoother.setTarget(adsrAmountTarget);` in onCell, `v.adsrAmountSmoother.process()` only inside the active-voice loop, no snap in initVoiceForNoteOn. Measured with a 501 ms attack: rms of the first 10 ms 0.0609 for the first note, 0.0040 for the second.

**Suggested fix.** Processor::handleNoteOn: when the voice is not active before the note-on, call voice.adsrAmountSmoother.snapTo(adsrAmount_.load(std::memory_order_relaxed)) before initVoiceForNoteOn. Sounding voices keep the glide.

**Failing test.** TEST_CASE "Innexus_FirstNoteAfterAmountChangeStartsFromTheEnvelope" in plugins/innexus/tests/integration/test_adsr_envelope.cpp: Amount 0 to 1 while silent, attack 500 ms, play two notes one after the other with silence between; assert the rms of their first 10 ms agrees within 1 dB.

**Verification.** Round 1, confirmed: adsrAmountSmoother is snapped only in setActive (processor.cpp:267-268), retargeted in onCell (processor.cpp:724) and advanced only for active or releasing voices (processor.cpp:2083, 2093); nothing in processor_midi.cpp or the note-on path snaps it. So after Amount goes 0 to 1 while idle (for example the auto-enable at processor.cpp:2349), each voice's first note starts at gain 1-a+a*env with a near 0 and is partly unenveloped for up to the 15 ms glide. It is audible only with a slow attack and happens once per voice per change.

#### INX-133 — Pan expression drops the level by 3 dB and folds the voice to mono when it leaves the centre

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor.cpp:2067-2077`

**Problem.** At exactly 0.5 the pan stage is bypassed with gain 1 on both channels; at any other value it uses cos / sin gains, which are 0.707 next to the centre, on the mono sum of the voice.

**Consequence.** The first pan movement of a note makes it 3 dB quieter in one step and removes its stereo spread.

**Evidence.** `if (v.expressionPan != 0.5f) { ... float panL = std::cos(angle); ... float mono = (vL + vR) * 0.5f; vL = mono * panL;`. Measured: pan 0.5 to 0.501 changes the left rms from 0.3574 to 0.2523.

**Suggested fix.** Processor::render, per-voice expression pan: use the gains as a balance on the stereo signal, normalized to 1 at the centre: vL *= sqrt(2) * cos(angle), vR *= sqrt(2) * sin(angle), and keep the exact bypass at 0.5.

**Failing test.** TEST_CASE "Innexus_PanExpressionIsContinuousAtTheCentre" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: hold a note with Stereo Spread 1, step kPanTypeID from 0.5 to 0.501, assert both channel levels change by less than 0.1 dB and the left / right difference signal stays within 0.5 dB.

**Verification.** Round 1, confirmed: processor.cpp:2068-2077 bypasses the pan stage only at exactly 0.5 and otherwise applies cos/sin gains (0.707 near the centre) to (vL+vR)/2, so the first step off centre drops both channels by 3 dB and removes the voice's stereo spread. The value comes straight from kPanTypeID note expression (processor_midi.cpp:80-81), which the controller registers (controller.cpp:868-876), and no document justifies the discontinuity. It needs a host or controller that sends per-note pan.

#### INX-139 — [!mayfail] hides failures of the display pipeline and of the sidechain signal-end fade

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_sidechain_signal_end.cpp:470-563`

**Problem.** Three cases cannot turn the run red on any platform (also test_data_exchange_pipeline.cpp:216-262, excused for macOS only).

**Consequence.** A real red in the sidechain fade or the editor display data is reported as expected.

**Evidence.** "[sidechain][signal-end][confidence][!mayfail]"

**Suggested fix.** Remove the tag, or apply it only under __APPLE__.

**Failing test.** TEST_CASE("Sidechain signal end: confidence gate holds last good frame on silence"), same file: without [!mayfail], plus first silent-block RMS >= 0.7 x steady RMS.

**Verification.** Round 1, confirmed: [!mayfail] is unconditional at test_sidechain_signal_end.cpp:471 and test_data_exchange_pipeline.cpp:219 and :240, so none of the three can turn a run red on any platform, although run-gate.js:306-312 still leaves the failures in the shard log. The data-exchange comment (:214-216) justifies it for macOS only; note that unhiding them would also need a Linux gate, since there is no run loop there.

#### INX-156 — Bow Position 0 % and 100 % silence the modal resonator

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h:1289-1300`

**Problem.** The bow weight sin((k + 1) x pi x position) is 0 for every mode at both ends of the range.

**Consequence.** A bowed modal note is silent at the two ends of Bow Position.

**Evidence.** Measured rms at positions 0 / 0.05 / 0.13 / 1: 0.000000 / 0.474 / 0.527 / 0.000000.

**Suggested fix.** processor.cpp, render: clamp the value given to modalResonator.setBowPosition to 0.02-0.98.

**Raised from low.** An end of the Bow Position range (0 % or 100 %) gives a completely silent bowed modal note (measured rms 0): an edge-case trap that looks like a dead instrument. processor_params stores 0..1 unclamped and the bank clamps only to that same range.

**Verification.** Round 1, confirmed: recomputeBowWeights (modal_resonator_bank.h:1289-1300) gives sin((k+1)*pi*position), which is 0 for every mode at 0 and about 1e-7*(k+1) at 1, and the Innexus bowed loop injects only through these weights (lines 1927-1944; processor.cpp:1572-1575 passes the raw 0..1 value and no Innexus caller enables input-gain injection). The modal path is therefore silent at both knob ends in Bow + Modal; the whole physical contribution is lost as far as Physical Model Mix uses it. A node at the bridge is physical, but specs/Innexus-physical-modelling-roadmap.md:1362 defines 1.0 as Fingerboard, which should sound.

#### INX-158 — The residual's overlap-add window makes the noise level ripple by 2.7 dB at the hop rate

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** resynthesis | **At:** `dsp/include/krate/dsp/processors/residual_synthesizer.h:245`

**Problem.** Independent noise frames are overlapped at 50 % with a Hann window, whose squares do not add up to a constant.

**Consequence.** Steady noise carries a faint flutter at 86 Hz.

**Evidence.** Power of rendered white noise in eighths of a hop: 0, -.7, -1.7, -2.7, -2.7, -1.8, -.6, 0 dB.

**Suggested fix.** ResidualSynthesizer: use a square-root Hann synthesis window (sine window), whose squares sum to 1 at 50 % overlap.

**Raised from low.** Present in every sound with a residual: the noise level is modulated by 2.7 dB at the 86 Hz hop rate because independent noise frames are Hann overlap-added at 50 %. An audible, if faint, artefact in common use.

**Verification.** Round 1, confirmed: residual_synthesizer.h:245 prepares OverlapAdd with a Hann synthesis window at hop N/2 on independent noise frames (new noise in each synthesizeHop), and stft.h:408-411 applies only that window with a constant COLA gain, so output power follows w^2(n)+w^2(n+H), ranging from 1 to 0.5 (3 dB peak to trough at fs/512, about 86 Hz at 44.1 kHz). stft.h:304 says this option must not be used at 50 % overlap, and I found no comment or spec accepting it. It is at most a faint roughness on the residual noise (amplitude modulation depth about 0.17), and mean power is also 1.25 dB below unity.

#### INX-F102 — Stretch, Scatter and the bow-position weights use the list slot as the harmonic number

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h:1719-1723`

**Problem.** computeModeCoefficients takes n = k + 1 for the stiff-string stretch, sin(k * D) for Scatter, and recomputeBowWeights takes sin((k + 1) pi p). Innexus fills slot k from a list without gaps, so slot k is harmonic k + 1 only when every harmonic is tracked and no extra peak is. A source with odd harmonics only, a missing fundamental or a spurious low peak gets the wrong n for all partials above it. Partials removed by the harmonic filter keep their slot, so those frames are right.

**Consequence.** The metallic spectrum of Stretch is too weak and wrong for hollow sounds, mode pitches move again whenever the list shifts, and Bow Position excites the wrong harmonics.

**Evidence.** Code: `const float n_k = static_cast<float>(k + 1);`, `C * std::sin(static_cast<float>(k) * kScatterD)`, `std::sin(static_cast<float>(k + 1) * std::numbers::pi_v<float> * bowPosition_)`. Computed from these formulas: Stretch 0.5, odd harmonics only: harmonic 9 is 107 cents, 15 is 258 cents and 31 is 632 cents flat of the intended stretch; one slot of shift moves harmonic 16 by 42 cents (79 at Stretch 1). Bow Position 0.13 (default), odd harmonics only: harmonic 7 gets weight 1.00 instead of 0.28, harmonic 9 gets 0.89 instead of -0.51.

**Suggested fix.** Ordering the list by harmonic number is not enough, because gaps stay closed; slot = harmonicIndex - 1 is needed. The INX-005 fix (a birth takes the lowest free slot) makes this worse, since slots then follow birth order. Fix it in the same voice method as the mode mapping finding of this file (InnexusVoice::loadModalFrame): with mode = harmonicIndex - 1 the bank's k + 1 is the harmonic number for stretch, scatter and bow weights, and the shared header does not change. Only if that mapping is not built: warp the frequencies in Innexus with n = harmonicIndex and pass stretch = scatter = 0.

**Failing test.** TEST_CASE "Innexus Stretch follows the harmonic number, not the list position", plugins/innexus/tests/unit/processor/test_physical_model.cpp: inject frames with harmonics 1, 3, 5, ... 15 of 110 Hz, Resonance Stretch 1, Physical Model Mix 1, play A2 at 44.1 kHz; assert that the modes read from getEpsilonTargets() include 15 * 110 * sqrt(1 + 0.01 * 225) Hz within 5 cents.

**Verification.** Round 1, confirmed: modal_resonator_bank.h:1721-1725 takes n = k + 1 and sin(k*D), and :1292 takes the bow weight from k + 1, while processor.cpp:2469-2474 and processor_midi.cpp:260-265 copy the frame list contiguously into k without looking at harmonicIndex. partial_tracker.h:829-944 builds that list as matched, then grace-held, then newborn partials with no gaps for missing harmonics, so any incomplete series gets the wrong n; the 107 cent figure at harmonic 9 recomputes from the formula. It matters only with Stretch or Scatter above 0, or with the Bow exciter on the modal path (bowWeights_ is used at :1917 and :1939).

#### INX-F104 — Modes dropped by a smaller partial count keep a frozen ring, which resumes at its old level when the count grows again

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/processors/modal_resonator_bank.h:1824-1831`

**Problem.** When numPartials shrinks, computeModeCoefficients clears the state only of the padding lanes up to numSimdModes_ (the next multiple of 16). States above it are left as they are and no kernel advances them. When a later updateModes raises the count, those modes run on from the old state. With numPartials 0 nothing is cleared, so all modes freeze. The tracker's own births do not show it (they enter at the end of the list with amplitude 0, which clears the mode); frames that bring in audible partials at once do.

**Consequence.** An old resonance comes back as a burst in the middle of a held note: after the live mono / poly crossfade, a change of source 0 in polyphonic sidechain mode, a morph or memory recall between sparse and dense frames, or Partial Count turned down and up.

**Evidence.** Code: `for (int k = numPartials; k < numSimdModes_; ++k) { ... sinState_[k] = 0.0f; cosState_[k] = 0.0f; }` under the comment "Everything at or above `numSimdModes_` is never read by anything and is left alone", which is not true for the next larger count. Arithmetic model of the bank (Node script with the header's formulas, not a render): 220 Hz, 32 modes, decay 0.5 s, count 32 -> 0 -> 32 for 1 s: silence, then -28.1 dB rms against -54.1 dB for the uninterrupted ring, with a step of 4.1e-2 against 4.2e-5. 110 Hz, brightness 1, count 32 -> 10 -> 32: -19.7 dB rms after the return against -34.2 dB uninterrupted. Found by search: no finding in the digest names this.

**Suggested fix.** modal_resonator_bank.h, computeModeCoefficients: read `const int previousModes = numModes_;` before `numModes_ = numPartials;`, and run the clearing loop to `std::max(numSimdModes_, previousModes)`, so a dropped mode is silent when it returns; correct the comment. The header is shared: check the Membrum, Seraphis, Vorago and Profundum reference renders, which move only if they shrink and regrow a mode set. Ordering the slots upstream does not fix it. The INX-047 fix, if it passes max(numPartials, modeCount), hides it in Innexus, but the bank stays wrong.

**Failing test.** TEST_CASE "ModalResonatorBank: a mode dropped by a smaller count comes back silent", dsp/tests/unit/processors/test_modal_resonator_bank.cpp: prepare(44100), setDynamicsEnabled(false), setModes with 32 modes of 110 Hz, one impulse through processSample, 4096 samples; updateModes with 0 partials, 4096 samples; updateModes with the 32 modes again and no input; assert that the output stays below 1e-6.

**Verification.** Round 1, confirmed: modal_resonator_bank.h:1824-1831 clears sinState_ and cosState_ only up to numSimdModes_ (the next multiple of 16), the kernel (:691, :738) advances only those lanes, and updateModes passes snapSmoothing=false and keeps the old coefficients and state above them, so a later larger count resumes the frozen ring. It needs a count drop across a 16-mode boundary and a regrowth within one note with audible amplitudes (recall or morph, mode crossfade, Partial Count 96/48); newborn zero-amplitude partials mostly damp it. The quoted dB values come from a script model with impulse excitation only, not a render, so they likely overstate the step under continuous excitation.

#### INX-F201 — Coupling refills the harmonics that the Harmonic Filter removed, and above 0.5 it inverts the Odd / Even filters

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `plugins/innexus/src/processor/processor.cpp:1349-1355`

**Problem.** Every frame path applies the harmonic filter mask first and applyHarmonicPhysics after it (1349-1355, 1399-1404, 1640-1645, 1730-1735, 1800-1805, and the note-on in processor_midi.cpp). applyCoupling then sets each slot to (1 - c) * self + c / 2 * (left + right), so a harmonic that the filter set to 0 gets the level of its two kept neighbours back, and the kept harmonics lose theirs to the removed ones.

**Consequence.** Odd Only and Even Only stop working as soon as Coupling is up. At Coupling 0.5 the removed harmonics are as loud as the kept ones, and at 1.0 Odd Only plays only even harmonics, without the fundamental. Factory presets ship this pair: Hollow Organ and Formant Shimmer (Odd Only, Coupling 0.2), Bowed Glass (Even Only, 0.75), Glass Resonance (Even Only, 0.8).

**Evidence.** Code: `if (currentFilterType_ != 0) Krate::DSP::applyHarmonicMask(voice_.morphedFrame, filterMask_);` then `applyModulatorAmplitude(...); applyHarmonicPhysics(...);`. Measured with the real Processor, a 12-harmonic 220 Hz sample, residual 0, levels of H1..H4 in dBFS. Odd Only: Coupling 0 = -12.1 / -44.2 / -15.9 / -46.8; 0.2 = -12.4 / -25.7 / -16.0 / -29.9; 0.5 = -14.8 / -16.7 / -18.1 / -19.9; 1.0 = -43.6 / -13.4 / -42.4 / -16.3. With the presets' filter, Coupling and Warmth values: Hollow Organ H2 rises from -44.2 to -25.5; Bowed Glass (Even Only) H1 rises from -43.9 to -18.6 while H2 falls from -14.0 to -22.7; Glass Resonance H1 -43.9 to -18.3, H2 -14.0 to -24.7. A prototype that applies the mask after the physics gives H2 = -43.9 for Hollow Organ and H1 = -43.7, H2 = -13.5 for Bowed Glass.

**Suggested fix.** processor.cpp, Processor::render: in the five frame paths (freeze / morph, live frame, sample loop, evolution, blend) move the harmonic filter mask from before applyModulatorAmplitude to after applyHarmonicPhysics, just before broadcastFrameToVoices. processor_midi.cpp: initVoiceForNoteOn masks the frame itself (lines 215 and 236), so in the mono note-on path restore the unfiltered frame before the modulators (when initVoiceForNoteOn loaded one: voice.morphedFrame = voice.lastGoodFrame), then modulators, physics, mask, loadFrame; never mask twice, because the Low and High masks are gains and would be squared. Then the dynamics agents hold unfiltered levels, so a filter change also acts at once at Stability 1. Use the harmonic-number mask of INX-024 if that fix is in. This changes the sound of the four presets named above, so ask the user first.

**Failing test.** TEST_CASE("Innexus: Coupling does not bring filtered harmonics back", "[innexus][physics][filter]") in plugins/innexus/tests/integration/test_harmonic_physics_integration.cpp: PhysicsTestFixture with an analysis of 16 partials of equal amplitude (harmonicIndex = slot + 1, 20 frames); set kHarmonicFilterTypeId 0.25 (Odd Only) and kCouplingId 0.5, note-on, 10 blocks; in processor.getVoice().morphedFrame every partial with an even harmonicIndex must be below 0.001 x the amplitude of harmonic 1. Repeat with 0.5 (Even Only) and kCouplingId 1.0 for the odd harmonics against harmonic 2. Today the first ratio is about 1.

**Verification.** Round 1, confirmed: All five frame paths mask first and run the physics after it (processor.cpp:1350/1355, 1400/1404, 1641/1645, 1731/1735, 1801/1805; note-on processor_midi.cpp:215/236 then 425), and nothing masks again before the oscillator bank; applyCoupling (harmonic_physics.h:177-186) gives a zeroed slot c/2 * (left + right) and leaves a kept slot only (1 - c) * self. I recomputed the kernel on a 12-harmonic 1/n series: Odd Only H2 against H1 is about -15.6 dB at Coupling 0.2 and -3.5 dB at 0.5, and at 1.0 all odd harmonics are 0; Even Only at 0.75 gives H1 3.5 dB above H2, which agrees in size with the hunter's readings (that probe is not in specs/innexus-audit/probes, so I did not check its source). The four presets do ship the pair (tools/innexus_preset_generator.cpp:261-263, 661-663, 1352/1364, 1591/1595). Against the finding: the order Filter -> Modulators -> Physics is documented (specs/_archive_/122-harmonic-physics/spec.md FR-021, specs/_architecture_/innexus-plugin.md:966) and the neighbour blend is the specified FR-006 formula, but no document accepts that it undoes the filter, and MANUAL.md:181-182 promises that Odd / Even Only 'keeps only' those harmonics. Medium, not high: it needs two non-default controls together, the output is a clean timbre with conserved energy, and a fix changes the sound of shipped presets, so it is a design trap for a user ruling.

#### INX-F202 — With Stability up, a new note starts with the harmonic levels of the last note, also after a pause or a new sample

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `plugins/innexus/src/processor/processor_midi.cpp:421-425`

**Problem.** The dynamics agents of HarmonicPhysics are reset only in setActive(true) (processor.cpp:276). A note-on restarts the analysis at frame 0 but calls applyHarmonicPhysics with the agents as the previous note left them, and no frame runs while the plugin is idle, so neither a pause nor a newly loaded sample clears them. The soft first frames of a sample are replaced by the held levels of the old note.

**Consequence.** The first note after activation differs from every later one: later notes lose the sample's own onset and carry the old spectrum for about 100 ms at Stability 0.35 to 0.7, and for more than 800 ms at 1.0. 16 factory presets set Stability (0.1 to 0.7).

**Evidence.** Code: `applyModulatorAmplitude(m1On, m2On); applyHarmonicPhysics(isSidechainMode ? ...);` with no reset; `grep harmonicPhysics_.reset` has one hit, processor.cpp:276. Measured with the real Processor: a bright sample is played for 1.5 s, released, 1 s pause, then a dull sample is loaded and played; difference to a fresh instance. First 45 ms window: H1 +16.7 dB, H2 +25.2, H3 +29.3, H5 +41.3 at Stability 0.5 (at Stability 0: +1.6, -2.4, -8.3, +6.0). At 50 ms: H1 +7.0, H2 +6.8, H3 +7.0, H8 +10.7 at 0.5. At Stability 1.0: H6 to H10 +20 to +32 dB at 200 ms and still +12 to +19 dB at 800 ms. The same plucked sample played twice at 0.5: H1 +19.6 dB in the first window and +8.1 at 50 ms, against +11.1 and +4.8 at Stability 0 (that rest is the oscillator bank's carried-over normalisation gain). A prototype with harmonicPhysics_.reset() before the call at line 425 brings the bright / dull case at 0.5 back to H1 +1.2, H2 -2.7, H3 -8.4, the same as at Stability 0. Measured in mono mode; the poly path has no reset either.

**Suggested fix.** processor_midi.cpp, the note-on handler: before initVoiceForNoteOn, compute whether any voice sounds unreleased (active && !inRelease && !inAdsrRelease). If none does, call harmonicPhysics_.reset() (mono and poly), so the first frame of the note takes HarmonicPhysics' first-frame path. Keep the agents on a legato note, where the inertia across the change is the effect. Also reset them where a new analysis becomes current (the swap in process()). If INX-055 gives every voice its own playhead, give every voice its own HarmonicPhysics and reset it at that voice's note-on. reset() allocates nothing.

**Failing test.** TEST_CASE("Innexus: Stability does not carry the last note into a new one", "[innexus][physics][note-on]") in plugins/innexus/tests/integration/test_harmonic_physics_integration.cpp: kStabilityId 0.7; fixture A plays analysis X (16 equal partials) for 60 blocks, note-off, 90 blocks, then testInjectAnalysis(Y) with one strong partial and 15 at 1/1000, note-on, 1 block; fixture B is fresh and plays only Y. Every partial amplitude of processor.getVoice().morphedFrame in A must be within 1 % of B.

**Verification.** Round 1, confirmed: The only harmonicPhysics_.reset() is in setActive (processor.cpp:276); the mono note-on applies physics to the new frame with the old agents (processor_midi.cpp:425), and firstFrame_ stays false (harmonic_physics.h:133-136, 300-316), so applyDynamics blends from the last note's levels. This contradicts the design: specs/_archive_/122-harmonic-physics/plan.md:436 lists 'Dynamics state not reset on note-on' as a HIGH risk to be fixed by resetting in the note-on handler. With Stability 0.5 the per-hop inertia is about 0.48, so a large spectral error lasts roughly 50-100 ms, and far longer near 1.0; this mainly affects sample mode (sidechain live frames keep feeding the agents), and the quoted dB figures were not re-run.

#### INX-F203 — Coupling blends neighbouring list slots, not neighbouring harmonics, so its result depends on which weak partials the tracker lists

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `plugins/innexus/src/dsp/harmonic_physics.h:180-186`

**Problem.** applyCoupling takes slot i - 1 and slot i + 1 as the neighbours and never reads harmonicIndex. Real analysis frames have gaps and change their slot order from hop to hop: an odd-harmonic sample is listed as H1, H3, H5, H7, and a ghost H2 near silence that appears for some hops moves every later harmonic by one slot.

**Consequence.** On a clarinet-like sample Coupling pushes H1 straight into H3 and leaves H2 silent, and when a ghost partial comes and goes the coupled spectrum jumps with it. The same timbre sampled at another pitch gets a different Coupling sound. The suggested fix of INX-005 (births take the lowest free slot) makes slot neighbours even less related to harmonic neighbours.

**Evidence.** Code: `const float left = (i > 0) ? temp[static_cast<size_t>(i - 1)] : 0.0f;`. Measured on SampleAnalyzer frames. Odd-harmonic 147 Hz sample, frame 60 lists H1, H3, H5, H7, H9; in the Processor's audio Coupling 0.5 raises H3 from -19 to -13 dBFS and H5 from -23.5 to -19.6, while H2 stays below -50. Clean 220 Hz version: the first 8 slots change harmonic in 112 of 146 hops; at Coupling 0.5 the slot result differs from the same frame coupled by harmonic number by more than 3 dB for H3 in 108 and for H5 in 144 of 147 hops, and at 0.2 by up to +12.9 dB for H3.

**Suggested fix.** harmonic_physics.h, applyCoupling: when the frame's partials have harmonicIndex >= 1, copy the input amplitudes into an array indexed by harmonicIndex (the largest one wins for duplicates), take left and right from harmonicIndex - 1 and + 1 (0 when that harmonic is not in the frame), write to the existing partials and keep the energy normalisation; partials with harmonicIndex 0 keep the slot rule. Index the AgentState arrays by harmonicIndex in the same change, so the dynamics do not hand one harmonic's level to another when slots move. Whether a missing harmonic should also be created by Coupling is a design choice for the user; the default is no.

**Failing test.** TEST_CASE("HarmonicPhysics Coupling follows harmonic numbers, not list slots", "[harmonic_physics][coupling]") in plugins/innexus/tests/unit/processor/test_harmonic_physics.cpp: frame A lists H1 0.8, H2 0, H3 0.1, H4 0, H5 0.05; frame B holds the same harmonics in the order H1, H3, H5, H2, H4; at Coupling 0.5 each harmonic's output amplitude must be the same in A and B within 1e-6. Today H3 differs.

**Verification.** Round 1, confirmed: applyCoupling takes slots i-1 and i+1 and never reads harmonicIndex (harmonic_physics.h:180-186), while PartialTracker packs matched peaks, then grace partials, then births (partial_tracker.h:830-930), so a list can have gaps or change order and the neighbour is not the neighbouring harmonic. The spec speaks of neighbouring harmonics (specs/_archive_/122-harmonic-physics/spec.md:30) but FR-009 (spec.md:103) bounds by list index, which assumes a gapless ordered list rather than deciding for slot adjacency. It matters only with Coupling above 0 (31 factory presets move it) on sources with missing harmonics or churning slots; the quoted dB figures were not re-run, and part of the hop-to-hop churn is INX-005.

### Low

#### INX-065 — Saturation diagnostics are WARN, so a limiter-crushed physical-model output passes

**Severity:** low (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_physical_model_output_levels.cpp:363-368, 414-417, 734-752`

**Problem.** Heavy limiting (>20 % of samples above 0.9) and crest factor < 3 dB only print a warning.

**Consequence.** A struck note flattened into a square wave by the modal soft clip or the output limiter stays green.

**Evidence.** "if (m.saturationRatio > 0.2f) { WARN(\"HIGH SATURATION (Impact+Modal): ...\") }"

**Suggested fix.** Turn the WARNs into CHECKs in this file, then fix the gain staging of the Impact exciter into ModalResonatorBank (physical path in processor.cpp / modal_resonator_bank.h).

**Failing test.** TEST_CASE("PM Output Levels: Impact exciter + modal resonator"), same file: add CHECK(m.saturationRatio <= 0.05f) and CHECK(m.crestFactorDb >= 6.0f).

**Verification.** Round 1, confirmed: Saturation and crest-factor conditions only WARN (test_physical_model_output_levels.cpp:363-368, 414-417, 736-750), so a limiter-crushed render passes. The accuracy probe shows Impact + Modal does reach the output limiter (peak 0.99 to 1.0 at mix 1, with DC and HF artefacts), but the finding did not measure that the proposed 5 % saturation and 6 dB crest bars fail; by itself this is a weak diagnostic test.

#### INX-072 — The live input RMS is taken from unscaled FFT magnitudes, so live globalAmplitude reads about 24 dB too high and noisiness is always 1

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:400-414`

**Problem.** runAnalysis computes sqrt(sum(|X|^2) / numBins) without the window or FFT-size normalisation and passes it to the model builder as inputRms, next to partial amplitudes that are normalised. The offline path passes the true RMS of the hop.

**Consequence.** Live frames, and memory slots captured from them, hold a globalAmplitude about 15 times too large and a noisiness of 1.0 for any sound, so the two sources cannot be compared or blended on those fields, and the source level sent to the display is wrong.

**Evidence.** `inputRms = std::sqrt(sumSqr / static_cast<float>(numBins));`. Measured on the same 220 Hz tone: offline globalAmplitude 0.261 and noisiness 0.07, live 4.121 and 1.00.

**Suggested fix.** live_analysis_pipeline.cpp, runAnalysis: use the RMS of the hop just staged, sqrt(sum(hopStaging_[i]^2) / 512), as the offline path does; runAnalysis is only reached with a full hop in hopStaging_. The freeze-recovery check in processor.cpp:1377-1380 compares two live levels and is not affected.

**Failing test.** TEST_CASE("LiveAnalysisPipeline: globalAmplitude is the input RMS") in plugins/innexus/tests/unit/processor/live_analysis_pipeline_tests.cpp: 1 s of a 440 Hz sine at 0.5; assert for the last frame globalAmplitude within 10 % of 0.354 and noisiness < 0.2.

**Also reported as.** july-regressions: WI-11 never decided: the live path still passes a spectral-magnitude RMS as inputRms while offline passes a time-domain RMS. Live globalAmplitude and noisiness are on a different scale from sample-mode values. Fix proposed there: In LiveAnalysisPipeline, compute the time-domain RMS of the hop and pass that.

**Verification.** Round 1, confirmed: live_analysis_pipeline.cpp:400-414 takes inputRms from STFT magnitudes without window or size normalisation and harmonic_model_builder.h:214-225 uses it for noisiness and globalAmplitude, so both are off scale (probe results show live noisiness about 1.0). No audio path reads noisiness, and the only live globalAmplitude comparison (processor.cpp:1379) is a ratio, so the effect is confined to display and snapshot metadata.

#### INX-073 — The matcher prefers shifting a whole row of tracks by one harmonic over leaving one track unmatched

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:700-766`

**Problem.** A forbidden pair costs 1e6 and an allowed pair at most 1, so the Hungarian solver always maximises the number of matches. Above about the 20th harmonic the 5 % window is wider than F0. If one track loses its peak and a new peak appears higher up, the cheapest solution moves every track in between to its neighbour's peak. At 1e6 the float potentials also have a step of 0.0625, which is coarse against costs of 0 to 1.

**Consequence.** Upper partials swap identity: age, stability and the frequency prediction of one harmonic are applied to the next, and smoothing keyed by track identity would mix their levels.

**Evidence.** `static constexpr float kForbiddenCost = 1e6f;` and `float maxDist = prevPartial.frequency * kMaxMatchDistanceFraction;`. Measured with HungarianAlgorithm<128> and the tracker's frequency cost: tracks 2100..4000 Hz and peaks 2200..4100 Hz in steps of 100 Hz, 19 of them identical: 0 tracks kept their own peak, 20 of 20 shifted by 100 Hz.

**Suggested fix.** partial_tracker.h: limit maxDist in voiced frames to min(0.05 * frequency, 0.45 * F0) (pass f0 to matchTracks), and set kForbiddenCost to 2.0f with the accept test `cost < kForbiddenCost`, so a long chain of shifts costs more than one unmatched track.

**Failing test.** TEST_CASE("PartialTracker: one lost harmonic does not shift its neighbours") in dsp/tests/unit/processors/partial_tracker_tests.cpp: 10 voiced frames of a 200 Hz series with harmonics 25-40, then the same series with 26-41; assert that the partials at harmonics 26-40 continue and that the one at harmonic 41 is a birth (age 0).

**Verification.** Round 1, confirmed: partial_tracker.h:766-775 forbids only beyond 5 % of the previous frequency at a cost of 1e6 against allowed costs of at most 1, so the solver maximises the match count and can shift a run of tracks above about harmonic 20. The consequence is small: harmonicIndex and frequency come from the new peak (updateLifecycles), so only age, stability and frequency history move between neighbours, and HarmonicModelBuilder's median and smoothers are keyed by array slot, not track identity (harmonic_model_builder.h:131-148). It also needs one track lost and a new peak gained among weak upper partials.

#### INX-090 — Blend with all weights at 0 plays the normal sound instead of silence

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** frame-pipeline | **At:** `plugins/innexus/src/processor/processor.cpp:1774-1812`

**Problem.** HarmonicBlender::blend returns false and an empty frame for a zero total weight ('FR-039: all-zero weights -> silence'), but the processor acts only on true, so the last broadcast frame and the analysis path keep sounding. In sample mode the Live weight never counts, because hasLiveSource needs sidechain mode.

**Consequence.** Fading the last weight down ends in a jump back to the full, unblended sound. Live weight alone in sample mode also gives the unblended sound.

**Evidence.** `if (rebuildEvoBlend && harmonicBlender_.blend(...)) { ... broadcastFrameToVoices(...) }` with no else. Probe, blend on, every weight 0: -9.0 dBFS, the level of the plain sample.

**Suggested fix.** processor.cpp: when blend() returns false on a rebuild sample, store the empty blendFrame / blendResidual in voice_.morphedFrame / morphedResidualFrame and broadcast them. This needs the fix that keeps the normal path from loading frames while blend is on.

**Failing test.** TEST_CASE("M6 blend: all weights at zero is silent") in plugins/innexus/tests/integration/test_m6_pipeline_integration.cpp: one occupied slot, blend on, all weights 0, residual level 0; after 200 ms the output RMS is below -80 dBFS.

**Verification.** Round 1, confirmed: harmonic_blender.h:104-106 returns false for a zero total weight, processor.cpp:1776-1808 has no else, and the sample-advance path (processor.cpp:1597-1650) is not gated on blendEnabled, so the ordinary frames keep sounding. The class documents silence (FR-039), tested only at class level. The case needs Blend on with every counted weight at exactly 0, which is also the default weight state, and the result is the ordinary sound rather than anything unsafe; the -9 dBFS figure was not re-run.

#### INX-099 — Partial amplitudes move in steps at the hop rate instead of being interpolated between frames: an 86 Hz buzz on moving partials

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** lit-resynthesis | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:889`

**Problem.** A frame is loaded every 512 samples (11.6 ms) and the amplitude target jumps to the new value at once. Only a 2 ms one-pole follows, so the amplitude settles in the first half of the hop and then stands still: a staircase. The published method for frame-based sinusoidal synthesis ramps the amplitude linearly over the whole frame. Everything that is applied per frame gets the same staircase: the amplitude modulator, the freeze / morph path and the spectral decay.

**Consequence.** A partial whose level changes carries sidebands 86 Hz away from it. They are close to inaudible on a slow decay (-53 dB at 20 dB/s) and a faint roughness on fast decays. They are clearest with a harmonic modulator on Amplitude with a partial range, where the LFO (up to 20 Hz) is sampled only 86 times a second.

**Evidence.** Code: `targetAmplitude_[i] = partial.amplitude;` per load and `currentAmplitude_[i] += ampSmoothCoeff_ * (target - currentAmplitude_[i]);` with kAmpSmoothTimeSec = 0.002f. Measured with the real bank, 44.1 kHz, steady fundamental plus a 5th harmonic at 2200 Hz with moving level; strongest line 60-120 Hz beside the 5th harmonic, today against a linear ramp between the same hop values: decay of 60 dB/s -41.8 against -79.5 dB; decay of 20 dB/s -53.3 against -99.9 dB; 5 Hz triangle modulation at full depth -35.4 against -56.4 dB. Triangle at 10 Hz -28.7 dB and at 20 Hz -21.5 dB today (-37.8 and -29.4 dB when the LFO is applied every 16 samples; part of that is the triangle's own harmonics).

**Suggested fix.** harmonic_oscillator_bank.h: add an opt-in setter setAmplitudeRampSamples(int hop). When it is set, loadFrame does not write the normalised amplitudes to targetAmplitude_ but to a ramp end, and targetAmplitude_ moves linearly from its current value to that end over `hop` samples (update the targets every 16 samples in processStereo, so processMcfBatchSIMD and the 2 ms one-pole stay as they are). The first load after reset() and a load that is flagged as an onset set the target at once, so attacks are not softened. Switch it on in InnexusVoice::prepare for both banks with the hop length in host samples (512 x rate / 44100 for the reference cell, the analysis hop for sample and live frames). Profundum and Membrum use the same header and keep today's behaviour. The sound of every preset with moving partials changes a little, so the user should approve it.

**Failing test.** TEST_CASE "HarmonicOscillatorBank: amplitudes ramp between frames" in dsp/tests/unit/processors/harmonic_oscillator_bank_tests.cpp: 44.1 kHz, a frame every 512 samples with harmonic 1 at 0.5 and harmonic 5 at 0.5 x 10^(-60 t / 20), ramp on; the strongest spectral line 60 to 120 Hz beside 2200 Hz is below -60 dB relative to the 2200 Hz line (today -41.8 dB).

**Sources.** R. J. McAulay and T. F. Quatieri, 'Speech Processing Based on a Sinusoidal Model', The Lincoln Laboratory Journal, vol. 1, no. 2, 1988, equation (26) and the text before it: amplitude A(n) = A_k + (A_k+1 - A_k) n / S over the frame; parameters used without interpolation give 'discontinuities at the frame boundaries' that 'seriously degrade the quality', so 'the parameters must be smoothly interpolated from frame to frame'.

**Verification.** Round 1, confirmed: loadFrame sets targetAmplitude_ at once (harmonic_oscillator_bank.h:267), only the 2 ms one-pole follows (:888-889), and frames are loaded once per hop (processor.cpp:1600-1655) with no inter-frame ramp. The staircase and its 86 Hz sidebands are real (an estimate gives about -41 dB at 60 dB/s decay), but at these levels they are close to inaudible except with fast amplitude modulation, and the 2 ms smoothing is a deliberate choice (:86-87).

#### INX-104 — Measured: Sympathetic Decay has no effect on the first note and never on sounding resonators

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/innexus/src/processor/processor.cpp:1083-1166`

**Problem.** sympathetic setDecay is called in the render part, after the early return for no active voice. The first note's resonators are created before it runs, and setDecay affects only resonators added later.

**Consequence.** The knob does nothing until the second note; presets that set it start with the wrong tail.

**Evidence.** sympathetic_resonance.h 166-172: setDecay only stores userQ_, "Affects newly added resonators only". Renders of the first note are bit-identical for Decay 0 to 1; the tail of the second note differs by 0.61 to 0.65 s. The setting is inert in 17 presets: Cymbal_Wash, Bowed_Ambient, Feedback_Drone, Choir_Sustain, Vocal_Drone, Gamelan_Gong, Bowed_Glass, Crystalline_Bed, Frozen_Cathedral, Ethereal_Soprano, Object_Study, Sitar_Drone, Music_Box, Evolving_Texture, Bowed_Cello, Piano_Harmonics, String_Ensemble.

**Suggested fix.** Call sympatheticResonance_.setDecay with the current value before events are handled, ahead of the no-voice return. Optionally recompute the pole radius of active resonators in setDecay so that the knob works on a sounding note.

**Failing test.** TEST_CASE("Innexus: Sympathetic Decay applies to the first note"), plugins/innexus/tests/unit/processor/sympathetic_resonance_integration_test.cpp: one note with Decay 0 and one with Decay 1 on fresh processors; the tails differ by more than 6 dB 0.5 s after note-off.

**Verification.** Round 1, confirmed: setDecay runs only at processor.cpp:1165, after the no-voice return at :1085, while noteOn computes Q from userQ_ during event handling (processor_midi.cpp:517, sympathetic_resonance.h:219-235), so the first note after activation or silence uses the default or stale Q. Ignoring sounding resonators is documented intent (sympathetic_resonance.h:167, spec 132 tasks), and from the next note the knob works, so calling it inert in 17 presets overstates it. The effect is confined to the tail of a coupling path at -46 to -26 dB.

#### INX-105 — Measured: Evolution is on in five factory presets but has nothing to evolve between

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/innexus_preset_generator.cpp:800, 1095, 1417`

**Problem.** The generator enables Evolution but never fills a memory slot, and Evolution moves only between occupied slots.

**Consequence.** Presets sold as moving textures are static.

**Evidence.** audit_audibility: Enable, Depth and Mode are bit-identical at minimum and maximum in Alien_Transmission, Horn_Swell, Vocal_Freeze, Frozen_Pad and Evolving_Texture (5 of 5). The generator's comment near line 1804 states "no occupied memory slot".

**Suggested fix.** Either write two or more contrasting harmonic snapshots into the slots of these presets, or switch Evolution off there and use the modulators for the movement. The choice is the preset author's.

**Failing test.** TEST_CASE("Innexus factory presets: Evolution on implies two occupied slots"), plugins/innexus/tests/unit/vst/factory_preset_round_trip_test.cpp.

**Verification.** Round 1, confirmed: tools/innexus_preset_generator.cpp:800, 1095, 1417, 1698, 1782 enable Evolution while copyDefinition (:1801-1828) fills no memory slot, and evolution_engine.h advance() and getInterpolatedFrame() return early below two occupied waypoints, so processor.cpp:1707-1714 never overrides the frame; the inert CSV agrees for all five presets. The claimed consequence is overstated: Evolving Texture (:1085ff) and Alien Transmission (:1380ff) each run two modulators and still move, and Evolution starts working as soon as the user captures two slots, so this is a factory-preset authoring gap rather than an engine defect.

#### INX-117 — Sympathetic resonators are stretched by the Inharmonicity amount instead of by the source's partials, so at the default they miss the played harmonics

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:502-516`

**Problem.** Inharmonicity (default 100 %) says how much of the source's measured deviation is kept. Here it is read as a string stiffness, B = amount x 0.001. At the default, a perfectly harmonic source still gets resonators stretched by 0.9, 3.5, 7.8 and 13.7 cents, outside the resonance width of the upper partials.

**Consequence.** At default settings the sympathetic resonance answers the 2nd to 4th harmonics of a harmonic source 4 to 9.5 dB too weakly. Lowering Inharmonicity makes it stronger, which has nothing to do with that control.

**Evidence.** `float B = inharmNorm * 0.001f;` with inharmonicityAmount_ default 1.0f. Measured at decay 0.5, response to harmonics 1-4 of 220 Hz: B = 0: 0.00465 / 0.00353 / 0.00289 / 0.00251; B = 0.001: 0.00454 / 0.00223 / 0.00126 / 0.00084.

**Suggested fix.** processor_midi.cpp, handleNoteOn: take the ratios from voice_.morphedFrame, or from the initialised voice's frame in poly mode: for harmonic n, ratio = n + inharmonicDeviation x inharmNorm of the partial with harmonicIndex n, else n; frequency = ratio x f0.

**Failing test.** TEST_CASE("Innexus_Sympathetic_HarmonicSourceGetsHarmonicResonators") in plugins/innexus/tests/unit/processor/sympathetic_resonance_integration_test.cpp: harmonic source, default Inharmonicity, sympathetic amount 1; assert that the resonators (getResonatorFrequency) lie within 1 cent of n x f0 for n = 1..4. It needs a test accessor for sympatheticResonance_.

**Verification.** Round 1, confirmed: processor_midi.cpp:502-517 sets B = Inharmonicity x 0.001 (default 1.0, processor.h:617) and never reads the frame partials, so harmonics 1-4 are stretched by about 0.9-13.7 cents; with Q scaled by 500/f (sympathetic_resonance.h:444) that costs several dB of response on the upper ones. The code comment documents the mapping, but specs/Innexus-physical-modelling-roadmap.md (Inharmonicity consideration) asks for the actual partial frequencies. Sympathetic Amount defaults to 0 (controller.cpp:832), so only the level of an opt-in effect changes; the dB figures were not re-measured.

#### INX-129 — Same pitch played twice: the first note-off ends the second note, because noteId is ignored

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** voices-levels | **At:** `plugins/innexus/src/processor/processor_midi.cpp:438-465, 524, 552`

**Problem.** The allocator retriggers the voice of a pitch that already sounds and the voice takes the new noteId, but handleNoteOff releases by pitch only and ignores the noteId of the event.

**Consequence.** With overlapping notes of one pitch (two MPE channels, overlapping clips, a layered sequence) the note that is still held is silenced by the older one's note-off, and the later note-off does nothing.

**Evidence.** `void Processor::handleNoteOff(int noteNumber, [[maybe_unused]] int32_t noteId)`. Measured in 8 Voices: note-on 69 id 1, note-on 69 id 2, note-off 69 id 1: rms 0.3537 falls to 0.000000 with id 2 still held.

**Suggested fix.** Processor::handleNoteOff, poly branch: when noteId >= 0, skip the release if the active voice of this pitch carries another non-negative noteId (check voices_ before calling voiceAllocator_.noteOff). Events without a noteId keep the pitch rule.

**Failing test.** TEST_CASE "Innexus_NoteOffWithAnOldNoteIdKeepsTheRetriggeredVoice" in plugins/innexus/tests/integration/test_polyphonic_mpe.cpp: the sequence above; assert the rms is unchanged after note-off id 1 and silent after note-off id 2.

**Verification.** Round 1, confirmed: handleNoteOff ignores noteId (processor_midi.cpp:524) and releases by pitch (:552), while a same-pitch note-on retriggers the single voice (voice_allocator.h:842-865) and overwrites its noteId (processor_midi.cpp:163), so the first note-off releases the note still held. It needs two overlapping notes of one pitch, and releasing on the first note-off follows the pitch-keyed same-note design common in MIDI instruments.

#### INX-135 — "Two simultaneous notes" passes when the second note is silent

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_polyphonic_mpe.cpp:98-205`

**Problem.** The only assertion on two notes is that their RMS exceeds 0.4 x the single-note RMS.

**Consequence.** A second voice that never sounds or skips its attack is not caught.

**Evidence.** "REQUIRE(twoRms > singleRms * 0.4f);"

**Suggested fix.** Measure both fundamentals with a Goertzel after the second note-on.

**Failing test.** TEST_CASE("Poly: two simultaneous notes both produce output"), test_polyphonic_mpe.cpp: magnitude at 261.6 Hz and at 329.6 Hz each > 0.3 x the single-note magnitude.

**Verification.** Round 1, confirmed: test_polyphonic_mpe.cpp:196-201 requires only twoRms > 0.4 x singleRms, which a silent second voice satisfies because twoRms then stays about equal to singleRms. The only other 4-voice use found in the tests is transition_crossfade_tests.cpp:276 (plus a random parameter change in controller_state_tests.cpp:353); this is a test gap, not a demonstrated product defect.

#### INX-136 — E2E tuning bounds are wider than a semitone

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/sample_load_e2e_tests.cpp:455-535`

**Problem.** A4 is accepted from 400 to 480 Hz and A3 from 190 to 250 Hz.

**Consequence.** A resynthesis a semitone off passes.

**Evidence.** "REQUIRE(dominant > 400.0f); REQUIRE(dominant < 480.0f);"

**Suggested fix.** Interpolate the peak and tighten to cents.

**Failing test.** TEST_CASE("E2E: Different MIDI notes produce different pitches"), same file: measured pitch within 10 cents of 440 and 220 Hz.

**Verification.** Round 1, confirmed: sample_load_e2e_tests.cpp:459-460 and 512-535 accept 400-480 Hz and 190-250 Hz with an octave ratio of 1.8-2.2, so a resynthesis a semitone sharp or flat (466/233 or 415/208 Hz) passes, and the Goertzel search steps in 1-2 Hz with no interpolation. It is a test-strength gap only, not a product defect.

#### INX-137 — Four real-sample tests return early and pass when C:/test is absent

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_sidechain_wav_quality.cpp:320-327`

**Problem.** They read WAVs from an absolute Windows path and return with only a WARN (also line 454, sample_load_e2e_tests.cpp:664, test_real_sample_noise.cpp:38).

**Consequence.** On CI and any other machine they prove nothing while counting as passed.

**Evidence.** "WARN(\"Skipping test: WAV file not found at \" << wavPath); return;"

**Suggested fix.** Generate the signals in the test or commit small fixtures, and use SKIP for the rest.

**Failing test.** TEST_CASE("Sidechain quality on a synthesised vocal tone"), test_sidechain_wav_quality.cpp: the same assertions on a generated signal.

**Verification.** Round 1, confirmed: test_sidechain_wav_quality.cpp:323-327 and :457-461 WARN and return when the C:/test WAV is absent, and both cases carry non-hidden tags (:316-317, :450-451), so they count as passed without asserting. The claim of four is overstated: sample_load_e2e_tests.cpp:662 and test_real_sample_noise.cpp:41 are tagged [.real], hidden and opt-in.

#### INX-138 — Six sympathetic-resonance integration cases are hidden on every platform because of a macOS ARM crash

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/unit/processor/sympathetic_resonance_integration_test.cpp:280-545`

**Problem.** The [.arm_crash] tag excludes bypass, note on/off, state and safety cases on Windows and Linux too.

**Consequence.** A crash or regression in these paths, including the unexplained SIGSEGV, is never seen.

**Evidence.** "// FIXME: SIGSEGV on macOS ARM CI" ... "[innexus][sympathetic][bypass][.arm_crash]"

**Suggested fix.** Unhide on non-Apple-ARM builds and find the crash with ASan.

**Failing test.** TEST_CASE("SympatheticResonance Integration: amount=0 produces unchanged output"), same file: tag without the leading dot, existing assertions.

**Verification.** Round 1, confirmed: Six cases in sympathetic_resonance_integration_test.cpp (:285, :365, :399, :443, :494, :539) carry [.arm_crash] with no platform guard, so they are hidden everywhere (comment at :281-283 names a macOS ARM SIGSEGV only). 'Never seen' is overstated: the parameter cases in the same file still run, and the per-plugin process allocation probe and preset state-path checks drive notes, every parameter and state through the real Processor.

#### INX-140 — Filtered-partials pipeline test asserts only that something sounds

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_m6_pipeline_integration.cpp:280-322`

**Problem.** "filtered partials stay silent even with modulators" never looks at the even partials.

**Consequence.** A filter that does nothing, or a modulator that revives filtered partials, passes.

**Evidence.** "REQUIRE(hasOutput);" is the only check.

**Suggested fix.** Measure even harmonics with a Goertzel.

**Failing test.** TEST_CASE("M6 pipeline order: filtered partials stay silent even with modulators (FR-049)"), same file: magnitude at 2 x and 4 x F0 is at least 40 dB below F0.

**Verification.** Round 1, confirmed: test_m6_pipeline_integration.cpp:303-321 asserts only hasOutput, so a dead filter or a modulator reviving even partials passes this case. The filter itself is guarded by musical_control_tests.cpp:930-976, which checks the mask and the zeroed even-harmonic amplitudes, so only the modulator-after-filter ordering is left unchecked.

#### INX-141 — The polyphonic fallback runs the tracker twice in one hop

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/live_analysis_pipeline.cpp:565-592`

**Problem.** When no F0 is found, runPolyphonicAnalysis calls runMonophonicAnalysis, which calls tracker_.processFrame again on the same spectrum.

**Consequence.** Track age, grace counters and frequency history advance two frames per hop, so noise tracks pass the minimum-age gate sooner.

**Evidence.** `if (multiF0.numDetected == 0) { runMonophonicAnalysis(yinF0, inputRms); return; }` after tracker_.processFrame at line 565.

**Suggested fix.** Split the model building out of runMonophonicAnalysis and call only that part from the fallback.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-142 — When all 96 slots are taken, new tracks are admitted by frequency and the ranking by energy never runs

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** analysis-partials | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:904-955`

**Problem.** updateLifecycles stops at 96 partials, so enforcePartialCap always returns early, and grace-held and very weak tracks keep strong new peaks out.

**Consequence.** In loud hiss some harmonics of a new note start a few frames late.

**Evidence.** `if (std::cmp_less_equal(activeCount_, kMaxPartials)) return;`; measured with hiss at -20 dBFS, 0 to 4 of 20 harmonics absent per frame after the onset, and 0 at -30 dBFS and below.

**Suggested fix.** Collect up to 2 * kMaxPartials candidates in updateLifecycles and let enforcePartialCap choose by its score.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-143 — Pass 2 of the offline analysis starts with the pre-processing state left at the end of the file

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** analysis-partials | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:540-580`

**Problem.** The second pass resets the tracker and the model builder but not preProcessing, whose DC estimate, high-pass and transient envelope still hold the end of the file.

**Consequence.** The first tens of milliseconds of a chord sample are filtered with the wrong start state.

**Evidence.** `tracker.reset(); modelBuilder.prepare(...)` with no preProcessing.reset() before `preProcessing.processBlock(processBuffer.data(), blockSz);`.

**Suggested fix.** Call preProcessing.reset() next to tracker.reset().

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-144 — DC offset in a file counts as noise in the polyphony guard

**Severity:** low | **Verdict:** CONFIRMED | **Hunter:** analysis-pitch | **At:** `plugins/innexus/src/dsp/sample_analyzer.cpp:356`

**Problem.** inputRms is taken from the raw audio including DC, so noisiness grows with the offset.

**Consequence.** A file whose DC offset exceeds its signal RMS is re-analysed as polyphonic and detuned to the grid F0.

**Evidence.** `rmsSum += audioData[i] * audioData[i];`; saw 220 Hz at RMS 0.0745 with DC 0.10: pass 2, F0 216.5; with DC 0.05: no pass 2.

**Suggested fix.** Subtract the file's mean from audioData once at the start of analyzeOnThread.

**Raised from low.** Wrong pitch: a file with a large DC offset is re-analysed as polyphonic and its F0 moves from 220 Hz to 216.5 Hz (about 28 cents). Edge-case input, but wrong pitch output.

**Verification.** Round 1, confirmed: sample_analyzer.cpp:354-360 (and 590-595) takes inputRms from audioData, which nothing de-means (PreProcessingPipeline removes DC only from processBuffer), and harmonic_model_builder.h:214-217 computes noisiness as 1 - partialEnergy/inputRms^2, so DC counts as noise and can pass the 0.5 gate for an F0 above the resolution limit, triggering pass 2. It needs a DC offset of about the signal RMS or more, which only a badly broken recording has; the quoted F0 216.5 measurement was not rerun.

#### INX-145 — Bezier mode toggle edits the three curve parameters without beginEdit/endEdit

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/shared/src/ui/adsr_display.h:1148-1172`

**Problem.** handleModeToggle calls paramCallback_ (performEdit) with no begin or end edit.

**Consequence.** Hosts may not record or undo the curve change made by leaving Bezier mode.

**Evidence.** adsr_display.h:628-630 returns right after handleModeToggle(), before notifyBeginEdit; :1168 'paramCallback_(curveParamId, normalized);'

**Suggested fix.** Wrap each call in beginEditCallback_/endEditCallback_ (or remove the toggle for Innexus as above).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-146 — Analysis Mode parameter is never registered or applied

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/innexus/src/plugin_ids.h:94`

**Problem.** kAnalysisModeId has no registration, no control and no onParam case, and nothing calls setAnalysisMode.

**Consequence.** Live analysis is always Auto; Mono cannot be forced although the display has a MONO/POLY badge.

**Evidence.** grep: kAnalysisModeId appears only in plugin_ids.h, policyOf (processor_params.cpp:36) and a state comment; live_analysis_pipeline.h:279 'analysisMode_ = ...::Auto'.

**Suggested fix.** Either register and wire the parameter or remove the ID's dead handling.

**Also reported as.** parameters: kAnalysisModeId is declared but neither registered nor handled. ID 502 (Mono/Poly/Auto) has only a policy case in processor_params.cpp and no registration or onParam case. Fix proposed there: Remove the ID or register and handle it.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-147 — Responsiveness knob stays live in Sample mode where it does nothing

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/innexus/resources/editor.uidesc:281-286`

**Problem.** Responsiveness only feeds the live sidechain model builder but is shown for both Input Source values.

**Consequence.** Turning it in Sample mode has no effect.

**Evidence.** processor.cpp:561 'liveAnalysis_.setResponsiveness(...)' is its only audio use.

**Suggested fix.** Hide or disable it in Sample mode in updateSectionVisibility.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-148 — WI-21 / QS-13 partly fixed: pan and frequency-multiplier loops still run over all 96 slots per sample per voice

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** july-regressions | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:654-712`

**Problem.** applyPanOffsets evaluates cos/sin and applyExternalFrequencyMultipliers multiplies for kMaxPartials, not the active partials; the cache only helps when the offsets do not change.

**Consequence.** Wasted CPU with a Pan or Frequency modulator running.

**Evidence.** `for (size_t i = 0; i < kMaxPartials; ++i)
        {
            float newPos = std::clamp(panPosition_[i] + offsets[i], -1.0f, 1.0f);`

**Suggested fix.** Bound both loops to the active and still-fading partial count.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-149 — QS-9 never decided: the modulator LFO still calls std::sin per sample

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** july-regressions | **At:** `plugins/innexus/src/dsp/harmonic_modulator.h:288`

**Problem.** The proposed recurrence was neither applied nor rejected with a measurement.

**Consequence.** Small CPU cost only.

**Evidence.** `return std::sin(Krate::DSP::kTwoPi * phase);`

**Suggested fix.** Measure, then close as not worth changing.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-150 — The polyphonic sieve matches against a rigid n*f0 series, without the stretched template of the mono sieve

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-partials | **At:** `dsp/include/krate/dsp/processors/multi_source_sieve.h:98-109`

**Problem.** assignSources tests h*f0 with a tolerance of 0.06*sqrt(h)*f0, so the partials of a stiff string leave the tolerance at h = 18 for B = 1e-4 and at h = 12 for B = 3e-4.

**Consequence.** In a live piano or guitar chord, higher partials become source 0 or go to another note, and no code renders the inharmonic list.

**Evidence.** `const float harmonicFreq = static_cast<float>(h) * f0;`; computed from f_n = n*f0*sqrt(1 + B*n^2): deviation 0.289*f0 against a tolerance of 0.255*f0 at h = 18, B = 1e-4.

**Suggested fix.** multi_source_sieve.h, assignSources: fit base and B per source from its unambiguous low harmonics with the two-parameter fit proposed for PartialTracker, then match against the stretched series.

**Sources.** H. Fletcher, Normal vibration frequencies of a stiff piano string, JASA 36(1), 1964; not opened, the formula is taken from the audit brief and the code comment

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-151 — The polyphonic sieve extrapolates the envelope downwards with the ratio inverted

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-partials | **At:** `dsp/include/krate/dsp/processors/multi_source_sieve.h:333-337`

**Problem.** With only a higher known harmonic, the stated 1/h rolloff gives upperAmp*upperH/targetH, but the code returns upperAmp*targetH/upperH.

**Consequence.** The expected level of a low harmonic is too small by (upperH/targetH)^2, which biases which note gets a shared low partial.

**Evidence.** `float ratio = static_cast<float>(upperH) / static_cast<float>(targetH); return upperAmp / ratio;`; for target 1 and upper 2 it expects 0.5*A2 instead of 2*A2.

**Suggested fix.** multi_source_sieve.h, estimateEnvelopeAt: return upperAmp * ratio.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-152 — A noisy partial loses sine level: the measured noise energy is taken out of the partial instead of being added to it

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-residual | **At:** `dsp/include/krate/dsp/processors/partial_tracker.h:491-499`

**Problem.** The tracker stores noise / (peak + noise) as bandwidth but leaves the amplitude at the sinusoidal peak, while Loris also raises the amplitude to sqrt(e + enoise) so that the sinusoidal energy stays the same.

**Consequence.** The oscillator bank scales the sine by sqrt(1 - bw), so against clean partials a partial of bandwidth .2 is 1 dB too weak and one of .5 is 3 dB too weak.

**Evidence.** `peakAmps_[idx] = peakAmp * ampScale; ... peakBandwidth_[idx] = bw;` with `ampMod = std::sqrt(1.0f - bw) + noise * std::sqrt(2.0f * bw);` in harmonic_oscillator_bank.h; the dB figures are calculated from this formula, not measured.

**Suggested fix.** appendPeaks(): divide the stored amplitude by sqrt(1 - bw) with bw limited to about .9, but only after the false bandwidth of clean low notes is fixed.

**Sources.** Kelly Fitz and Lippold Haken, Loris 1.8 source code, 2010, src/Breakpoint.C Breakpoint::addNoiseEnergy (setBandwidth((n + enoise) / (e + enoise)); setAmplitude(sqrt(e + enoise))), src/AssociateBandwidth.C associate(), and src/Oscillator.C (am = sqrt(1 - bw) + nz * sqrt(2 * bw))

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-153 — The fade after the sidechain stops decays by list position, not by frequency or harmonic number

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-resynthesis | **At:** `plugins/innexus/src/dsp/spectral_decay_envelope.h:38-43, 78`

**Problem.** The decay rate comes from the list index k, and the tracker's list has no gaps for missing harmonics and holds new and expiring partials at its end.

**Consequence.** For a source with odd harmonics only, harmonic 9 fades with a time constant of 0.30 s instead of 0.20 s, and a fix that keeps tracks in fixed slots would make the order arbitrary.

**Evidence.** `float tau = kBaseDecayTimeSec / (1.0f + static_cast<float>(k) * kHighFreqDecayRate);` and `frame.partials[idx].amplitude *= decayCoeffs_[idx];`

**Suggested fix.** SpectralDecayEnvelope::processBlock: index decayCoeffs_ with clamp(partial.harmonicIndex - 1, 0, kMaxPartials - 1), in the same change that keeps partial tracks in fixed slots.

**Sources.** J. O. Smith III, Physical Audio Signal Processing, W3K Publishing 2010 (online edition), sections 'Frequency-Dependent Damping' and 'Frequency-Dependent Losses' (Appendix C): 'In nearly all natural wave phenomena, losses increase with frequency'; the decay is a function of frequency.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-154 — Measured: partials next to Nyquist leave a faint off-grid line near 22.5 kHz

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h:1339-1363`

**Problem.** Oscillators whose coefficient is clamped to 1.99 keep sounding at the clamp frequency; the cause is suspected, not proven.

**Consequence.** Inaudible by itself, but it is energy that is not in the source.

**Evidence.** A line near 22.5 kHz at -42 to -54 dB.

**Suggested fix.** loadFrame and the epsilon update: fade a partial to zero instead of clamping its frequency.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-155 — Partial Count is not applied to the frame loaded at note-on

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** parameters | **At:** `plugins/innexus/src/processor/processor_midi.cpp:217-238`

**Problem.** Note-on loads the unclamped frame; only broadcastFrameToVoices clamps numPartials to the selected count.

**Consequence.** The first hop of a note can play more partials than selected.

**Evidence.** `voice.oscillatorBank.loadFrame(voice.morphedFrame, targetPitch);` versus processor.cpp:2447 `std::min(v.morphedFrame.numPartials, activePartialCount)`.

**Suggested fix.** Clamp morphedFrame.numPartials to getActivePartialCount() before each note-on loadFrame.

**Also reported as.** resynthesis: The first hop of a note ignores Partial Count, and in poly mode also the amplitude modulators and harmonic physics. initVoiceForNoteOn loads the whole frame; only broadcastFrameToVoices cuts it to the partial count, and only the mono branch applies modulators and physics at the note-on. Fix proposed there: processor_midi.cpp, handleNoteOn: apply the partial count limit in initVoiceForNoteOn and the modulators and physics to the new voice's frame in the poly branch.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-157 — MB-035: the waveguide is always plucked by its own noise burst, whatever the exciter

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** physical-path | **At:** `plugins/innexus/src/processor/processor_midi.cpp:329-335`

**Problem.** WaveguideString::noteOn fills the loop with a velocity-scaled noise burst also when Bow or Impact is the exciter.

**Consequence.** A bowed string starts with a pluck instead of a bowed onset.

**Evidence.** `voice.waveguideString.noteOn(f0, velocity);` runs for every exciter; a bowed string note peaks at 0.798 in its first 512 samples.

**Suggested fix.** processor_midi.cpp, initVoiceForNoteOn: pass velocity 0 to waveguideString.noteOn when the exciter is Impact or Bow, if the user rules for it.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-159 — The fallback display copy can be torn

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** threading | **At:** `plugins/innexus/src/controller/controller_view_sync.cpp:279-283`

**Problem.** The timer copies sharedDisplay_->buffer with memcpy while process() may be writing it; the counter is not checked again after the copy.

**Consequence.** On the fallback path the display can show one frame mixed from two.

**Evidence.** 'std::memcpy(&cachedDisplayData_, &sharedDisplay_->buffer, sizeof(DisplayData));' against 'std::memcpy(&sharedDisplay_.buffer, &displayDataBuffer_, sizeof(DisplayData));' in process().

**Suggested fix.** Publish the buffer through a triple buffer like slotCopies_, or a sequence counter read before and after the copy.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-160 — The fallback display is gone after the first editor close

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** threading | **At:** `plugins/innexus/src/controller/controller.cpp:1102-1107`

**Problem.** lastClose sets sharedDisplay_ to nullptr and only setComponentState sets it again, so a reopened editor has no fallback.

**Consequence.** In a host that delivers no DataExchange blocks the displays stay empty from the second time the editor opens.

**Evidence.** 'sharedDisplay_ = nullptr;' in hooks.lastClose; the only lookupInstance call is in controller_state.cpp line 88.

**Suggested fix.** Look the instance up again in hooks.firstOpen, as Disrumpo's Controller::firstWindowOpened does.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-161 — ADSR first-block test ends in REQUIRE(true)

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/integration/test_adsr_envelope.cpp:336-361`

**Problem.** It computes hasOutput and ignores it.

**Consequence.** Only a crash fails it.

**Evidence.** "REQUIRE(true);"

**Suggested fix.** Assert on a later block.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-162 — Two modulator PERF cases assert CHECK(true)

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** weak-tests | **At:** `plugins/innexus/tests/unit/processor/test_harmonic_modulator.cpp:716-768`

**Problem.** They cannot fail.

**Consequence.** Measurements only.

**Evidence.** "CHECK(true);"

**Suggested fix.** Leave hidden or delete the CHECK.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### INX-F103 — The modal path retunes a grace-held partial of the previous pitch by the new F0, so the resonator rings at a wrong interval for some hops after each pitch change

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `plugins/innexus/src/processor/processor.cpp:2466-2474`

**Problem.** The modal path takes partial.frequency * targetPitch / frame.f0. That is the partial's ratio only if its frequency was measured with this frame's F0. PartialTracker holds an unmatched partial for up to 4 frames with its old frequency and its old relativeFrequency, while frame.f0 is already the new pitch. The live mode-switch crossfade (LiveAnalysisPipeline::crossfadeFrames) also appends partials of the previous frame under the new f0. The oscillator bank uses harmonicIndex + inharmonicDeviation and stays in tune.

**Consequence.** At each note change inside a sample or a sidechain phrase, and at each mono / poly switch in Auto mode, the resonator gets modes at a foreign interval that the harmonic oscillators do not play.

**Evidence.** Code: `float pitchRatio = (frame.f0 > 0.0f) ? targetPitch / frame.f0 : 1.0f;` and `frame.partials[k].frequency * pitchRatio`; partial_tracker.h, grace branch: `np = prevPartial; np.amplitude *= 0.7f;`, with kGracePeriodFrames = 4; harmonic_model_builder.h: `frame.f0 = f0.frequency;`; harmonic_oscillator_bank.h: `(static_cast<float>(n) + deviation * inharmonicityAmount_) * targetPitch_`. Arithmetic for a phrase 220 -> 330 Hz: the held fundamental is tuned to 220 / 330 = 0.667 x the played key, 702 cents flat, for up to 4 hops of 11.6 ms.

**Suggested fix.** Ordering the slots upstream does not fix this. In both places that build modeFreqs (processor.cpp broadcastFrameToVoices, processor_midi.cpp initVoiceForNoteOn, or the shared InnexusVoice::loadModalFrame of the mapping finding): `ratio = p.harmonicIndex > 0 ? float(p.harmonicIndex) + p.inharmonicDeviation : (frame.f0 > 0 ? p.frequency / frame.f0 : 0)`, frequency = ratio * targetPitch. Do not use relativeFrequency: in an unvoiced frame the tracker stores Hz there.

**Failing test.** TEST_CASE "Innexus modal modes stay harmonic when the analysed pitch changes", plugins/innexus/tests/unit/processor/test_physical_model.cpp: inject 10 frames of 220 Hz harmonics 1..6, then 4 frames with f0 330 that hold harmonics 1..6 of 330 Hz plus a copy of the old fundamental (frequency 220, harmonicIndex 1, relativeFrequency 1, amplitude 0.1); Physical Model Mix 1, one held key at 44.1 kHz; assert that every non-zero mode from getEpsilonTargets() is within 20 cents of an integer multiple of the key's frequency. Today one mode reads 0.667 x the key.

**Verification.** Round 1, confirmed: A jump such as 220 to 330 Hz exceeds the 5 % match limit (partial_tracker.h:73), so the old partial is held with its old frequency and 0.7x amplitude (:883-897) under the new frame.f0, and processor.cpp:2466-2472 scales it by targetPitch / f0, giving 0.667x the key; crossfadeFrames (live_analysis_pipeline.cpp:161-175) appends old partials the same way. The effect needs the modal path to be audible and lasts at most the 4 grace hops (about 46 ms) at falling level, because the mode is zeroed once the partial leaves the list, so it is a brief transient.

#### INX-F204 — Turning Stability and Entropy off and on again brings back the harmonic levels from when they were switched off

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `plugins/innexus/src/dsp/harmonic_physics.h:262-263`

**Problem.** The bypass return in applyDynamics leaves the agents and firstFrame_ as they were, so they are stale when the dynamics come back.

**Consequence.** A step of Stability from 0 back up on a held, decaying note gives a short burst of the old bright spectrum.

**Evidence.** `if (stability_ == 0.0f && entropy_ == 0.0f) return;`; plucked sample, Stability 0.7 to 0 at 200 ms and back at 1200 ms, against never on: H3 +12 dB, H4 +21 dB, H6 +27 dB in the 45 ms window at 1.2 s, gone after about 150 ms; at 1.0 H3 is still about +15 dB 500 ms later.

**Suggested fix.** harmonic_physics.h, applyDynamics: set firstFrame_ = true before the bypass return, so the next active frame takes the first-frame path.

**Verification.** None: nobody checked this finding. Write its failing test first.

## Appendix A — Refuted findings

| ID | Title | File | Why |
|---|---|---|---|
| INX-134 | On a mono output one full-velocity note already drives the limiter: L + R is summed without scaling | plugins/innexus/src/processor/processor.cpp:2205-2210 | Round 1, refuted: The code does compute softLimit(sampleL+sampleR) at processor.cpp:2207, but setBusArrangements rejects every output except kStereo (processor.cpp:2234-2235), the bus is declared stereo (processor.cpp:88) and au-info.plist offers only 2 outputs, so no compliant host gets a mono Innexus instance. The sum is also the intended FR-013 behaviour with its own test (tests/integration/test_stereo_spread_integration.cpp:296), and the mono branch is only a defensive path. |

## Appendix B — Gaps the critic named

- **Modal resonator fed by real analysis frames (slot order, sidechain mode)** (plugins/innexus/src/processor/processor.cpp (broadcastFrameToVoices, 2414-2489), plugins/innexus/src/processor/processor_midi.cpp (initVoiceForNoteOn, 250-335), dsp/include/krate/dsp/processors/modal_resonator_bank.h (updateModes, computeModeCoefficients 1628-1800), dsp/include/krate/dsp/processors/modal_resonator_bank_simd.cpp): Every hop, mode k is retuned to whatever partial sits in list slot k. The tracker reorders the slots between hops (INX-001, INX-005), so a ringing mode can jump to another harmonic with its state kept and no smoothing (setDynamicsEnabled(false)). Stretch and Scatter also take the harmonic number from the slot (n = k + 1). Possible result: pitch jumps and clicks in every ring, and wrong inharmonicity. All physical-path measurements used injected frames in a fixed order at 44.1 kHz; the hunter listed real frames and sidechain mode as not checked.
- **Harmonic physics state: per-slot agents, no reset at note-on, one instance for all voices** (plugins/innexus/src/dsp/harmonic_physics.h (applyCoupling, applyDynamics, reset), plugins/innexus/src/processor/processor.cpp (276, 1355, 1404, 1645, 1735, 1805, applyHarmonicPhysics 2387), plugins/innexus/src/processor/processor_midi.cpp (408-440)): The dynamics agents are keyed by list slot, and Coupling blends neighbouring slots, not neighbouring harmonics. harmonicPhysics_.reset() has one call site (processor.cpp:276), none in the note-on path, so with Stability up a new note can start with the levels of the last one, or with agents that the energy budget shrank during a decay, and then stay wrong for many hops (inertia is at least 0.95 per hop at Stability 1). Many factory presets set Warmth, Coupling or Stability. One hunter read the file, noted stale agent state and energy leaking back into filtered harmonics as not measured, and no finding covers it.
