# Vorago audit — 2027-01-01

Plugin version 1.1.5. Fix plan: [fix-plan.md](fix-plan.md).

## 1. Summary

Vorago has no critical finding, but 15 high and 48 medium ones, all confirmed, plus 25 low, of which 21 are confirmed and 4 plausible; another 21 low are unverified. Several basics of playing it do not work as the controls say: pitch, velocity, envelopes, held notes and several knobs.

**Pitch and bass**
- Every note is sharp, by 13 cents in the default patch and up to 71 in factory presets (VOR-013).
- Bloom children sound at unrelated pitches (VOR-001).
- The sub stays on a released note for up to a minute, then jumps (VOR-021), and with Sub Tracking under 100 % drones without any note (VOR-022).

**Playing and envelopes**
- Velocity does nothing (VOR-024).
- Releasing during the attack gets louder (VOR-023); late retriggers jump to full level (VOR-075); Growth swells only once per voice (VOR-026).
- A seed change, preset load or envelope-mode change can silence a held note (VOR-018, VOR-019).
- With all voices held, only the last key of a new chord sounds (VOR-009).

**Level and stereo**
- Neighbouring keys differ by up to 17 dB (VOR-012); the default patch and 9 presets nearly cancel in mono (VOR-014).
- Noise types differ by up to 58 dB (VOR-016); factory presets by 30 dB (VOR-065).

**Controls that do little, nothing or the wrong thing**
- Ecology Mix is mostly inaudible and nearly silences the voice at 100 % (VOR-010); Loop Gain has no audible effect (VOR-049).
- Bloom Depth and Cloud Mutation are overridden by the ecosystem; 0 is not off (VOR-006).
- Also: Darkness (VOR-062), Body Damping (VOR-063), noise Type on most slots (VOR-008), Envelope Release (VOR-025).

**Clicks, jumps and reverb**
- Tilt moves change bloom children by up to 50 dB (VOR-002).
- Space Freeze off zips and leaves noise (VOR-005); a project loaded with Freeze on has no late reverb (VOR-036).
- Body Mix, Pressure and removing the last sub tone click or burst (VOR-F101, VOR-F102, VOR-F103).

**CPU peaks**
Seed or preset changes and voice steals can overrun a 64-sample block (VOR-F201, VOR-F202).

**Not looked at:** No listening test was made and no editor was run. Many measurements used single DSP classes or one voice, not the full plugin, mostly at one sample rate. CPU peaks were timed on one Linux virtual machine. The reverb core was read only in part, and many unit tests were not read case by case. The 21 unverified findings, all low (among them VOR-084 to VOR-086, VOR-092, VOR-107, VOR-F104), have had no second check.

## 2. Statistics

| Severity | CONFIRMED | PLAUSIBLE | UNVERIFIED | Total |
|---|---|---|---|---|
| critical | 0 | 0 | 0 | 0 |
| high | 15 | 0 | 0 | 15 |
| medium | 48 | 0 | 0 | 48 |
| low | 21 | 4 | 21 | 46 |

Refuted: 5. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).

## 3. Scope

The parts Vorago shares with Seraphis (harmonic cloud, body, atmosphere, reverb core, life modulators) belong to the Seraphis audit (`specs/seraphis-audit/`). Effects ruled engine-limited in Phase 13d were not reported again. Left out because a permanent check guards it: allocation in `process()`, the state and preset paths, block size and sample rate (the rows in `plugins/vorago/tests/block_rate_baseline.txt` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.

```text

bloom-cloud
  read: dsp/include/krate/dsp/systems/bloom_engine.h, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/systems/harmonic_cloud.h, plugins/vorago/src/parameters/bloom_params.h, plugins/vorago/src/parameters/cloud_params.h
  not checked: Audibility was judged from the cloud's partial amplitudes, not from the voice output after bodies, resonance network and cavern.; Beating between a child and a neighbouring partial in the sounding (stretched) domain: the 24 cent spacing test compares engine ratios, which the pitch finding makes meaningless today.; Children above Nyquist at high notes: only read (the cloud's anti-alias fade applies per slot), not measured.; The distribution of the time until the first bloom at default settings: the long render was stopped for time.; Level and pitch of children during a legato retrigger of a voice that still sounds: read only.
cavern
  read: dsp/include/krate/dsp/effects/cavern_verb.h, dsp/include/krate/dsp/effects/aether_reverb.h, plugins/vorago/src/parameters/space_params.h, plugins/vorago/src/processor/processor.cpp, plugins/vorago/src/processor/tail_estimate.h, plugins/vorago/src/engine/vorago_engine_config.h, dsp/include/krate/dsp/systems/vorago_macro_matrix.h, dsp/include/krate/dsp/core/rate_reference.h, dsp/include/krate/dsp/processors/brownian_drift.h, tools/vorago_preset_defs.h
  not checked: The tail of the whole instrument (bodies and ecology ringing after the envelope) against getTailSamples; only the formula Release + Decay + 30 s was read, and the cavern alone stays below it.; aether_reverb.h was read only where the cavern calls it: the spectral diffusion (Fog) and the diffusion network (Density) were not analysed.; The Breath and bass-decay numbers come from CavernVerb alone with the default seed offset, not from the full plugin or from listening.
compromises
  read: specs/vorago-phase*/compliance.md (grep and selected rows), specs/Vorago-roadmap.md (selected sections), specs/vorago-phase13d-engine-ceilings/artifacts/t063_reread.md and sweep6b_aggregate.log (selected lines), dsp/include/krate/dsp/systems/vorago_voice.h (selected ranges), dsp/include/krate/dsp/systems/vorago_engine.h (selected ranges), dsp/tests/unit/systems/vorago_macro_test.cpp (SweepAxes assertions), plugins/vorago/src/parameters/events_params.h and life_params.h (selected ranges)
  not checked: Judged settled or excluded (ruled/known, not audible, or CPU/test-only): P3 SC-004, P2 FR-067/FR-056, P9 FR-082, P10 SC-008 Gravity/Pressure/Mass/Depth, SC-016, SC-004b, SC-005, SC-015, P11 sustain/seed deferral, P13b Gate 2, P13c M2/M10/E3/E4/E5/D4.x/D10.1/D3.3 and B-14 default ghost off (ruled voicing), P13d E1/M4/M5/E6.hi/E7.hi/Movement rho, P14 FR-011a/FR-013/FR-033/FR-037/SC-012 remainder (Choir of Absence seed-13 take only, not the stored seed; D6.2/D6.3/D7.2/D11 state-only claim rows); No renders or tests were run; figures come from the phases' logs, and later DSP changes (for example the allpass fix c71fa245) may have moved them; P14 audition (SC-020) and push-dependent rows (SC-013/019/023, FR-025)
ecosystem-events
  read: dsp/include/krate/dsp/systems/ecosystem_engine.h, dsp/include/krate/dsp/processors/slow_event_scheduler.h, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/systems/vorago_engine.h, dsp/include/krate/dsp/processors/breathing_modulator.h, dsp/include/krate/dsp/processors/tidal_modulator.h, plugins/vorago/src/parameters/ecosystem_params.h, plugins/vorago/src/parameters/events_params.h, plugins/vorago/src/parameters/life_params.h, tools/vorago_preset_defs.h
  not checked: Long-run colony health was measured, no defect: 8 h on three seeds (one voice each) and 4 h on four Sync / Self Affinity corners kept the total energy within 4e-14 of 1, with 0 pool violations, 0 non-finite repairs, no dead or frozen agent and no kind above 41 % of the energy. The other 13 seeds and voices 2 to 6 were not run.; The findings were measured on the DSP classes directly, not through the plugin's Processor or by listening; the proposed fixes were not built or rendered.; The audible size of the noise, peak level, wander, loop gain and coupling lever spans was not measured, only their ranges, indices and clamping.; Live Seed changes while a voice sounds were read in the code only.; Process note for whoever runs this stage: at about 18:55 this hunter ran 'pkill -x probe', which matches by name. Another agent's process named 'probe' (verify-SER-053-4 and verify-SER-032 had one built at 18:49 to 18:51) may have been stopped; if one of them reported a probe that ended early, rerun it.
editor-wiring
  read: plugins/vorago/resources/editor.uidesc, plugins/vorago/src/controller/controller.cpp, plugins/vorago/src/ui/ecosystem_view.cpp, plugins/vorago/src/ui/ecosystem_view.h, plugins/vorago/src/ui/panel_sub_controller.cpp, plugins/vorago/src/ui/panel_sub_controller.h, plugins/vorago/src/plugin_ids.h, plugins/vorago/src/processor/ecosystem_frame.h, plugins/vorago/src/processor/ecosystem_frame_builder.h
  not checked: No editor was run: rendering, popup placement and overlap were judged from the uidesc only; controller.h and editor_views.h were not read; Macro knob tooltips were not checked against the macro matrix; Controls at ecology mix 0 and damper depth 0 were not traced in the DSP (macros can lift both, so not reported)
engine-ghosts
  read: dsp/include/krate/dsp/systems/vorago_engine.h, dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/systems/atmosphere_engine.h, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/processors/true_peak_limiter.h, plugins/vorago/src/processor/processor.cpp, plugins/vorago/src/processor/sustain_latch.h, plugins/vorago/src/processor/tail_estimate.h, plugins/shared/src/midi/sustain_latch.h, plugins/vorago/src/parameters/ghost_params.h, plugins/vorago/src/parameters/global_params.h, tools/vorago_preset_defs.h
  not checked: Limiter use was measured for 14 of the 43 factory presets and for the default patch, with one and four notes; how much the tape saturator alone shapes the sound was not measured separately.; ghost_params.h and global_params.h were only searched for their registrations, ranges and defaults, not read in full.; The longest 64-sample slice was timed on a loaded machine and with the default patch only (four voices: typical 410 us, every eighth slice 650 to 674 us, of 1333 us available); not with six voices, 64 grains and a steal in the same slice.; The reverse-grain read loop (renderGrainSpan) was not read line by line; only the birth and admission arithmetic was.; Pumping between sub, rumble and limiter was seen only through the limiter figures, not analysed.
feedback-ecology
  read: dsp/include/krate/dsp/systems/feedback_ecology.h, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/systems/vorago_engine.h, dsp/include/krate/dsp/systems/vorago_macro_matrix.h, dsp/include/krate/dsp/primitives/crossfading_delay_line.h, plugins/vorago/src/parameters/ecology_params.h
  not checked: Mono sum and stereo width of the wet path: the loops are mono by design; only the side to mid ratio at the voice output was read, and it did not change with the mix.; Clicks when a filter mode menu or a loop wake changes while a note sounds: read in the code (smoothed mix, 50 ms gate, read mute after sleep), not measured.; All macros at their worst together through the whole engine: boundedness was measured on a bare FeedbackEcology and on one voice at loop gain 0.9 and mix 1 (no clamp engagement, tails end within 17 to 27 s), not with the ecosystem levers at full.; The loop state kept across a voice steal: read in the code, not measured. A change of sample rate goes through prepare(), which clears everything.
followup-1
  read: plugins/vorago/src/processor/processor.cpp (push functions), plugins/vorago/src/processor/processor.h (automation policy), plugins/vorago/src/parameters/component_state.h, plugins/vorago/tests/integration/continuity_test.cpp, plugins/vorago/tests/vorago_test_fixture.h, dsp/include/krate/dsp/systems/vorago_engine.h (applyVoiceParams, sub, smear, ghost and output stage), dsp/include/krate/dsp/systems/vorago_voice.h (setters, lines 1246-1740), dsp/include/krate/dsp/systems/vorago_macro_matrix.h (Pressure and Fog rows), dsp/include/krate/dsp/systems/resonance_drift_network.h (anchor setters), dsp/include/krate/dsp/systems/feedback_ecology.h (setLoopFilterMode), dsp/include/krate/dsp/systems/subharmonic_engine.h (setters, control step, render loop), dsp/include/krate/dsp/systems/continuous_body.h (setMaterial, setMix, renderSub, control step), dsp/include/krate/dsp/effects/cavern_verb.h (setters, absorption, render loop), dsp/include/krate/dsp/effects/aether_reverb.h (size breath, density and dimensionality setters, geometry), dsp/include/krate/dsp/processors/tape_saturator.h (setters, process), dsp/include/krate/dsp/processors/spectral_smear.h (setters)
  not checked: Measured, no click found in the default patch and in Weighted Deep: Resonance Anchor Mode and Octave Lock, each loop filter menu, noise models and types one slot at a time, Smear Amount, Tilt and Decoherence, Ghost level, each body material. In the default patch only: all six filter menus at once at Ecology Mix 0.6, all four noise models at once, both body materials at once and again after 30 ms and 200 ms.; Measured and out of scope: a jump of Space Breath is the loudest hit of all (default patch 0 to 1: sample step 18x, -44.7 dBFS above 800 Hz; 0.5 to 0.7, the load of Cathedral Void, -49 dBFS). The cause is the unsmoothed depth in aether_reverb.h:3337, already reported as SER-F203. Vorago exposes the full range as a parameter and several presets change it, so that fix should be checked in Vorago too.; Measured and out of scope: full-range steps of Space Density (up to 4.5x, -56 to -65 dBFS above 800 Hz), Space Decay up (2.2x) and Space Fog (2.7x, -74 dBFS) tick inside AetherReverb, which Seraphis drives with the same parameters. The code line in the diffuser was not traced.; Measured and out of scope: a load of Strung Abyss gives a bright burst for about 2 s (-20 dBFS above 800 Hz). It needs the change of Body Material A to index 1 together with the brighter cloud of the preset, and fits SER-013 (the new material starts with the gain learned on the old one); the cause was not traced further.; Preset loads were measured from the default patch and from Weighted Deep to all 43 presets, not between every pair. A load that also changes the Seed ticks as VOR-018 and VOR-070 describe.; List parameters with more than four entries were stepped to the next entry and half way round the list, not over every pair. Noise types were not stepped on slots that use another model than Direct.; One note, one voice, 48 kHz only; chords and released voices during a change were not rendered. No listening test: a hit is a sample step and high-frequency energy against the same render without the change.
followup-2
  read: dsp/include/krate/dsp/systems/vorago_engine.h (prepare, reset, setSeed, rewindIdleVoices, noteOn, dispatch, processStereoBlock, both control steps, processOutputStage), dsp/include/krate/dsp/systems/vorago_voice.h (clearing paths, noteOn, setSeed, applySeeds, renderOneChunk, advanceOneChunkLifeOnly), dsp/include/krate/dsp/systems/ecosystem_engine.h (prepare, reset, setSeed, processChunk), dsp/include/krate/dsp/processors/spectral_smear.h (prepare, pumpChunk), dsp/include/krate/dsp/effects/cavern_verb.h (prepare, processStereoBlock, reseed, rebuildMatrixFromSeed), dsp/include/krate/dsp/effects/aether_reverb.h (rebuildMatrixFromSeed, MatrixMorph::build, runSpectralStage), dsp/include/krate/dsp/systems/atmosphere_engine.h (pumpBlur), dsp/include/krate/dsp/systems/noise_organism.h (reset, setSeed), dsp/include/krate/dsp/systems/continuous_body.h (reset, clearCloudState), dsp/include/krate/dsp/systems/feedback_ecology.h (silenceAudio, clearLoopAudio), plugins/vorago/src/processor/processor.cpp (setupProcessing, process, push step, pushAllSurfaces, pushEngParams, renderSlice), plugins/vorago/src/engine/vorago_engine_config.h, plugins/vorago/tests/integration/processor_cpu_test.cpp (header, fixtures, arm P setup)
  not checked: 64 ghost grains: not reachable from the plugin. There is no Ghost density parameter; the density is 0.30 plus at most 1.2 grains per second times 12 s, about 18 grains, and the arms used that product path with Peak Level, Blur, Reverse Probability and Event Triggers at maximum. The ghost transform with Freeze (2048) is switched off in the engine configuration.; 192 kHz: measured, but on this 2.1 GHz core the default patch with 4 notes already needs 108 to 110 % of real time on average, which is out of scope; the same slots stand out there (245 % in the slowest of every 32).; A faster desktop core, Windows and macOS: all numbers come from one Linux virtual machine (Intel Xeon 2.10 GHz, 4 cores, GCC -O3). No other build or render of this audit was seen, but the shared host adds noise, so single runs scatter above the minimum values given.; The factory presets one by one, and the ecosystem frame that is published for an open editor with a connected controller: forcing it in every call changed the default arm at 48 kHz / 64 by less than 1 %.
lit-feedback-ecosystem
  read: dsp/include/krate/dsp/systems/feedback_ecology.h, dsp/include/krate/dsp/systems/ecosystem_engine.h, dsp/include/krate/dsp/systems/vorago_voice.h (prepare defaults, identity lanes, lever constants), dsp/include/krate/dsp/processors/envelope_follower.h (RMS mode), Checked, no defect: the 0.95 row sum is a sufficient stability bound with these unity-peak filters and the saturator (Smith, PASP, Stability of Nonlinear Feedback Loops), Checked, no defect: the governor does not hunt; steady sines near 210, 300, 425 and 600 Hz at -60 to -20 dBFS and own gain 0.72 or 0.90 give a level swing of 0.04 dB or less after 20 s, the 600 Hz series was stopped before -20 dBFS and before own gain 0.90, Checked, no defect: the energy model reaches neither known end state in 2 h runs with 3 seeds; no agent held more than 9 % of the budget, and the output of every agent kept a variation coefficient of 0.27 to 0.71
  not checked: Delay changes by crossfade against gliding: only the code was read; the audible dropouts are already in feedback-ecology.json. Of Smith's Time-Varying Delay Effects only the overview page was read.; Governor behaviour with beating partials, with wander on, and for loops at 850 and 1200 Hz; Literature on conserved-energy agent models and on Kuramoto coupling: no paper was opened, the end states were only measured; The energy model with non-default Ecosystem Sync and Self Affinity, and runs longer than 2 h; Whether the reversed feedback lever is audible in the full plugin mix; it was measured in the component and in the voice's applied gains
lit-noise-resonance
  read: dsp/include/krate/dsp/systems/noise_organism.h, dsp/include/krate/dsp/processors/stochastic_filter.h, dsp/include/krate/dsp/processors/noise_generator.h, dsp/include/krate/dsp/systems/resonance_drift_network.h, dsp/include/krate/dsp/processors/resonator_bank.h, dsp/include/krate/dsp/processors/brownian_drift.h, dsp/include/krate/dsp/systems/timevar_comb_bank.h, dsp/include/krate/dsp/systems/vorago_voice.h, plugins/vorago/src/parameters/noise_params.h
  not checked: Exact simulation of a mean-reverting random walk: D. T. Gillespie, Physical Review E 54, 1996, host zenodo.org is blocked; the walk in brownian_drift.h was read but not compared with the paper; Random Walks and Diffusion, MIT course 18.366, host ocw.mit.edu is blocked; arXiv lecture notes were used instead; Energy and jumps of the direct-form resonators while their coefficients move: only compared with section 7.3 and table 3 of Smith's tutorial on paper, not measured in the drift network; The wind and dust measurements were made on NoiseOrganism alone, not through the whole Vorago voice; the fixes were prototyped through its public setters, not in the source
lit-papers
  read: dsp/include/krate/dsp/processors/spectral_smear.h (the magnitude and phase passes, the geometry and the setters), dsp/include/krate/dsp/processors/brownian_drift.h, dsp/include/krate/dsp/processors/stochastic_filter.h (only the walk and its step scale), dsp/include/krate/dsp/systems/noise_organism.h (only setWanderRate and the lane mapping), dsp/include/krate/dsp/systems/resonance_drift_network.h (only setWanderRate), dsp/include/krate/dsp/systems/subharmonic_engine.h (constants and renderChunk), dsp/include/krate/dsp/systems/vorago_engine.h (only the sub level setters), specs/vorago-phase2-noise-organism/spec.md (only FR-069), specs/vorago-audit/work/hunt/compromises.json, lit-smear-cavern.json, lit-sub-bloom.json, lit-noise-resonance.json
  not checked: J. Laroche and M. Dolson, Improved phase vocoder time-scale modification of audio, IEEE Trans. Speech and Audio Processing 7(3), 1999: the file that was supplied is their WASPAA 1999 paper on pitch shifting, which cites this one but does not print its phase propagation formula.; D. T. Gillespie, Physical Review E 54, 1996: not reachable. The exact update was derived and measured instead. In the MIT 18.366 notes (lectures 1, 2, 8, 9, 10, 13 and 16 of 2005, lecture 9 of 2006, and two older files) a text search found no Ornstein-Uhlenbeck section; only the square-root scaling in 2005 lecture 2, section 2, was used.; The hearing thresholds were read off Figures 10 and 19 of Moller and Pedersen 2004 by pixel position (about 1 dB accurate); the paper prints no table and ISO 226 itself was not opened.; No source that was read gives a minimum level of added harmonics for bass on small speakers; Larsen and Aarts set it by ear. The levels proposed for the sub fix are calculated from thresholds and equal-loudness contours and need a listening check.; The sub harmonics were prototyped only by switching the f/2 tone to the existing triangle and square waves, not as the separate harmonic tones that are proposed; masking by the note's own partials was not modelled.; The smear variants were measured on SpectralSmear alone with synthetic tones at 44.1 kHz, not in the whole engine.; Not reported because decided in specs/vorago-phase2-noise-organism/spec.md FR-069: Noise Wander Rate does not change the noise cutoff and resonance lanes below 0.033 Hz or above 5 Hz (measured: identical cutoff paths at 0.01, 0.02 and 0.0333 Hz, and at 5, 20 and 100 Hz).
lit-smear-cavern
  read: dsp/include/krate/dsp/processors/spectral_smear.h, dsp/include/krate/dsp/effects/cavern_verb.h, dsp/include/krate/dsp/effects/aether_reverb.h (only the decay and damper coefficients, lines 3436-3495), dsp/include/krate/dsp/systems/vorago_engine.h (only processStereoBlock), plugins/vorago/src/parameters/smear_params.h
  not checked: J. Laroche and M. Dolson 1999, full text: the host labrosa.ee.columbia.edu is blocked from this container; only the abstract and a second-hand summary were read.; Badeau 2019 (stochastic reverberation) was downloaded but not compared with the early stage; of Fagerstrom 2024 only the introduction was searched.; The low resonances of stone chambers (Hypogeum: 37 to 92.5 Hz) were not compared by measurement with the engine's response; the engine has no stage of its own for them, which is a design choice and not reported.; Checked and right: the makeup table agrees with sqrt(c^2 + (1 - c^2) / 4), c = sin(pi d) / (pi d), at every knot; steady tones keep their level; the moving dampers never add energy and shorten the 4 kHz decay by 0 to 30 % at full depth; early gains fall 13.9 dB from first to last tap against 11.3 dB for 1 / distance.; Early reflections were compared from the code and by calculation only, with no impulse response rendered; the page Early_Reflections.html was downloaded but not used.
lit-sub-bloom
  read: dsp/include/krate/dsp/systems/subharmonic_engine.h, dsp/include/krate/dsp/processors/sub_oscillator.h, dsp/include/krate/dsp/systems/bloom_engine.h, dsp/include/krate/dsp/systems/vorago_macro_matrix.h (Darkness, Weight, Mass and Pressure rows), dsp/include/krate/dsp/systems/vorago_voice.h (updateSpectrumTarget, applyIdentityLanes, tilt and richness setters), dsp/include/krate/dsp/systems/vorago_engine.h (sub level setters, lowest-note selection), dsp/include/krate/dsp/systems/harmonic_cloud.h (recalculateAmplitudes), tools/vorago_preset_defs.h (the sub, Weight, Mass and Richness entries)
  not checked: From which level an added octave below or fifth below moves the heard pitch: none of the sources that were read gives a level threshold, so there is no number to compare the -18, -24 and -30 dB defaults with.; Hearing thresholds below 40 Hz: H. Moller and C. S. Pedersen, Hearing at low and infrasonic frequencies, Noise and Health 6(23), 2004, host vbn.aau.dk is blocked here.; How strong harmonics must be for bass on small speakers: R. M. Aarts papers, host www.sps.tue.nl is blocked here; the AES library copy is for members.; A fifth below against a chord: read in the code only (2f/3 of the lowest sounding note, whatever the chord is); no listening study was compared.; Roughness and critical-band papers (Plomp and Levelt 1965) were not opened, so the beating in the bloom finding is given as a rate and not as a roughness value.; Already reported by other agents and not repeated: child pitch stretched by slot, child level against tilt, sub that stays on a released note, sub with tracking under 100 %, sub through the smear.; Checked, no defect found: the sine dividers are phase locked and showed no reset noise above -100 dB at the few frequencies measured; no voice partial lies on a divided tone, because the sub follows the lowest sounding note.
macros-parameters
  read: plugins/vorago/src/plugin_ids.h, plugins/vorago/src/parameters/ (packs, mapping, routes; load/save bodies skimmed), plugins/vorago/src/engine/vorago_engine_config.h, plugins/vorago/src/processor/processor.cpp (route table and push functions), plugins/vorago/src/controller/controller.cpp (registration, formatting, MIDI mapping), dsp/include/krate/dsp/systems/vorago_macro_matrix.h, dsp/include/krate/dsp/systems/vorago_voice.h (setters), dsp/include/krate/dsp/systems/vorago_engine.h (setters), dsp/include/krate/dsp/systems/noise_organism.h (model and slot configuration), dsp/include/krate/dsp/effects/cavern_verb.h (setters)
  not checked: tools/vorago_preset_defs.h values preset by preset (only spot-checked); plugins/vorago/src/parameters/component_state.h (state path is out of scope); audible size of parameters by rendering (no renders run)
measured
  read: specs/vorago-audit/probes/audit_accuracy-results.txt, specs/vorago-audit/probes/audit_audibility-results.txt, specs/vorago-audit/probes/audit_accuracy.cpp.txt, specs/vorago-audit/probes/audit_audibility.cpp.txt, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/systems/vorago_engine.h, dsp/include/krate/dsp/systems/vorago_macro_matrix.h, dsp/include/krate/dsp/systems/continuous_body.h, dsp/include/krate/dsp/systems/harmonic_cloud.h, dsp/include/krate/dsp/systems/bloom_engine.h, dsp/include/krate/dsp/effects/cavern_verb.h, tools/vorago_preset_defs.h
  not checked: Not repeated here, because another hunter already reported the same cause and the probe only confirms it. voice-body.json: velocity has no effect (F7: 0.00 dB between velocity 1 and 0.3 at Body Mix 1, 10.48 dB at Body Mix 0), release ends at 8 s (F7: -283 dB half way through a 20 s release), Body Mix moves the level by 17.8 dB. sub-smear.json: sub stays on a released low note (D4: 10.3 to 12.0 s, then a pitch step within 1 of 47 periods), sub sounds without notes at Tracking below 1 (D3: -35.1 and -41.1 dBFS before the first note).; Same, noise.json: 58.6 dB between the 12 noise types (B1), Comb Freq dead above 1000 Hz (B2: 0.0000 dB difference up to 19845 Hz). lit-noise-resonance.json: Filtered Wind. ecosystem-events.json: Event Rate waits out the old interval (five settings bit-identical over 48 s), Bloom Depth swamped by the colony. feedback-ecology.json: Ecology Mix and Loop Gain, Feedback Mire and Feeding Loops near silence (-40 dBFS only after 66 s and 39 s at note 36). macros-parameters.json: Life macro clamped (spectrum change 0.2 dB).; Bloom settings that are bit-identical over 24 s (17 presets) or 180 s (Bloom Colony, Crowded Dark): blooms come minutes apart and one fixed seed was rendered, so this is no proof of a defect; no render long enough to judge them was made.; The 9.8 to 13.9 dB level swings over 120 s with Resonance Mix 0.5 and the ecosystem on (C3): the cause was not isolated; slow movement is intended, and resonance.json covers the clipping of the network.; Judged to be no defect: sub tones weakened by the 18 Hz high-pass and the 120 Hz low-pass, attacks of 8 to 25 s, click ratios below the bar, level loss of Pressure and Mass through their own rows, Drift Depth / Mutation / Stereo Spread (the probe's features cannot see them), Saturation at low level.; The suggested fixes were not built or rendered. Only the cloud-mix values of the first finding were measured, on one body outside the voice.
noise
  read: dsp/include/krate/dsp/systems/noise_organism.h, dsp/include/krate/dsp/processors/stochastic_filter.h, dsp/include/krate/dsp/processors/noise_generator.h, dsp/include/krate/dsp/processors/resonator_bank.h, dsp/include/krate/dsp/systems/timevar_comb_bank.h, dsp/include/krate/dsp/systems/vorago_voice.h, plugins/vorago/src/parameters/noise_params.h
  not checked: All measurements are at 44.1 kHz on NoiseOrganism or a single VoragoVoice; nothing was rendered through the full plugin or with the factory presets.; Independence of the four slots and of the voices was read in the seed code only (a separate salt per slot and lane), not measured.; The start of a slot that wakes after sleeping was read only: its resonators and combs freeze with their old ring and resume under a 50 ms fade.; High Noise Wander Rate settings (1 to 100 Hz) were not rendered.; Comb loop gain was rendered up to the 0.9 cap with the default tuning only: the level rises by 6 to 8 dB and stays bounded.
process-threads
  read: plugins/vorago/src/processor/processor.cpp, plugins/vorago/src/processor/processor.h, plugins/vorago/src/processor/ecosystem_frame.h, plugins/vorago/src/processor/ecosystem_frame_builder.h (end of the file), plugins/vorago/src/processor/sustain_latch.h, plugins/vorago/src/processor/tail_estimate.h, plugins/vorago/src/controller/controller.cpp (state, MIDI mapping, frame receiver, notify), plugins/vorago/src/parameters/global_params.h, plugins/shared/src/midi/sustain_latch.h, plugins/shared/src/processor/block_slicer.h, plugins/shared/src/processor/block_automation.h, dsp/include/krate/dsp/systems/vorago_engine.h (lifecycle, polyphony, seed, notes, setters, render loop, control steps, dispatch), dsp/include/krate/dsp/systems/vorago_voice.h (notes, envelope, clearing paths, envelope part of the render), dsp/include/krate/dsp/effects/cavern_verb.h (reset, reseed, control step), extern/vst3sdk/public.sdk/source/vst/utility/dataexchange.cpp (open, close, lock)
  not checked: getTailSamples was read, not measured against a rendered tail; FFT or malloc-family allocation reachable from process(): only a search of the sources for pffft and malloc calls, no runtime trace; Clicks from preset loads that change body materials, noise models or the reverb matrix while sounding: only the seed and the envelope mode were measured; A new sample rate while sounding was read (setupProcessing rebuilds the engine), not rendered; connect() while the processor is already active leaves the new DataExchange handler unopened until the next setActive(true); no host was found that does this, so it is not reported; Outside this area, measured in passing, for the voice hunter: a note-off after 8 s of the default 20 s attack raises the envelope from 0.023 to 0.359 within 10 ms (the u^4 shaping of stage 0 stops at release), and a key struck again during its release reaches the sustain level 0.763 within 10 ms instead of using the attack time
resonance
  read: dsp/include/krate/dsp/systems/resonance_drift_network.h, dsp/include/krate/dsp/processors/resonator_bank.h, dsp/include/krate/dsp/processors/brownian_drift.h, dsp/include/krate/dsp/primitives/biquad.h, dsp/include/krate/dsp/systems/vorago_voice.h, dsp/include/krate/dsp/systems/vorago_macro_matrix.h, plugins/vorago/src/parameters/resonance_params.h
  not checked: Energy left in the filter state during a fast, wide retune of a ringing peak at high Q: judged from the code only, not measured; Realised wander rate against the displayed Hz: the time constant 1/rate was checked in the code, the spectrum of the walk was not measured; Mono sum of the stereo output: only the left/right balance was measured (up to 3.3 dB in the default patch); Clamp counts for holds longer than 60 s, for chords and for stolen voices
sub-smear
  read: dsp/include/krate/dsp/systems/subharmonic_engine.h, dsp/include/krate/dsp/processors/sub_oscillator.h, dsp/include/krate/dsp/processors/spectral_smear.h, dsp/include/krate/dsp/systems/vorago_engine.h (sub, smear, render loop, control step, setters), plugins/vorago/src/parameters/sub_params.h, plugins/vorago/src/parameters/smear_params.h, dsp/include/krate/dsp/processors/envelope_follower.h (RMS path)
  not checked: The real latency of the cavern reverb; only the smear's share was measured (amount 0 and decoherence 0 give the input, late by exactly getLatencySamples(), error -138 dB at 44.1, 48 and 96 kHz).; What is left of the fifth after the tape saturation, and DC, were read in the code but not measured.; Voice stealing at full polyphony was not rendered; the note selection was measured with a release and with an added lower note.; Spectral effect of Smear Tilt on a full drone; only its tail length was measured.; Attack time of a new note through the smear at high Amount.; All renders ran on VoragoEngine, not through the plugin's Processor or the factory presets.
voice-body
  read: dsp/include/krate/dsp/systems/vorago_voice.h, plugins/vorago/src/parameters/envelope_params.h, plugins/vorago/src/parameters/body_params.h, dsp/include/krate/dsp/processors/multi_stage_envelope.h, dsp/include/krate/dsp/processors/growth_envelope.h, dsp/include/krate/dsp/systems/continuous_body.h, dsp/include/krate/dsp/systems/harmonic_cloud.h, dsp/include/krate/dsp/systems/vorago_engine.h, plugins/vorago/src/processor/processor.cpp
  not checked: Body blend: the level was measured at 0, 0.5 and 1 for three material pairs on one note (no notch or bump over 1 dB); phase cancellation of single partials was not checked.; Dark materials: level, first two mode frequencies and decay time were read at 41 and 131 Hz only (levels within 1.5 dB at 41 Hz, 4 dB at 131 Hz); spectra and 27.5 Hz were not checked.; Material change while ringing: RMS and peak in 0.5 s steps only, no search for clicks.; Reset against fresh: reset() differs from a fresh voice by 4e-7, prepare() by 0, the two RT-safe paths by up to 0.004 (peak, default patch); the cause of the last was not traced.; All measurements are on one VoragoVoice; the engine path was read, not rendered.
weak-tests
  read: dsp/tests/unit/systems/vorago_engine_test.cpp, dsp/tests/unit/systems/vorago_voice_test.cpp, dsp/tests/unit/systems/vorago_macro_test.cpp, dsp/tests/unit/effects/cavern_verb_freeze_test.cpp, plugins/vorago/tests/integration/processor_audio_test.cpp, plugins/vorago/tests/integration/soak_test.cpp, plugins/vorago/tests/integration/preset_sweep_test.cpp, plugins/vorago/tests/integration/ecosystem_frame_test.cpp, plugins/vorago/tests/unit/midi_event_test.cpp, dsp/include/krate/dsp/systems/vorago_engine.h, dsp/include/krate/dsp/systems/vorago_voice.h
  not checked: Only pattern searches and excerpts were read; the noise, resonance, ecology, bloom, ecosystem, subharmonic, smear, cavern and scheduler unit tests were not read case by case; Ghost behaviour after a chord change: a grep for "chord" in the engine and ghost tests found no test, not reported; Freeze over minutes and freeze on at project load: only the 60 s cavern freeze case was looked at; Macro direction: the sweep is in a [long] case (VoragoMacro_SweepAxes); the other macro tests were not read; No test was built or executed and no mutation run was made

```

## 4. Measurements

- [audit_accuracy-0-harness.csv](probes/audit_accuracy-0-harness.csv)
- [audit_accuracy-A1-note.csv](probes/audit_accuracy-A1-note.csv)
- [audit_accuracy-A2-default-low.csv](probes/audit_accuracy-A2-default-low.csv)
- [audit_accuracy-A3-default-high.csv](probes/audit_accuracy-A3-default-high.csv)
- [audit_accuracy-A4-keyboard.csv](probes/audit_accuracy-A4-keyboard.csv)
- [audit_accuracy-A5-keyboard.csv](probes/audit_accuracy-A5-keyboard.csv)
- [audit_accuracy-A6-body-time.csv](probes/audit_accuracy-A6-body-time.csv)
- [audit_accuracy-B1-noise.csv](probes/audit_accuracy-B1-noise.csv)
- [audit_accuracy-B2-comb.csv](probes/audit_accuracy-B2-comb.csv)
- [audit_accuracy-B3-noise-plugin.csv](probes/audit_accuracy-B3-noise-plugin.csv)
- [audit_accuracy-C1-resonance.csv](probes/audit_accuracy-C1-resonance.csv)
- [audit_accuracy-C2-resonance.csv](probes/audit_accuracy-C2-resonance.csv)
- [audit_accuracy-C3-resonance-eco.csv](probes/audit_accuracy-C3-resonance-eco.csv)
- [audit_accuracy-C4-ecology.csv](probes/audit_accuracy-C4-ecology.csv)
- [audit_accuracy-C5-ecology.csv](probes/audit_accuracy-C5-ecology.csv)
- [audit_accuracy-D1-sub.csv](probes/audit_accuracy-D1-sub.csv)
- [audit_accuracy-D2-sub-chord.csv](probes/audit_accuracy-D2-sub-chord.csv)
- [audit_accuracy-D3-sub-silence.csv](probes/audit_accuracy-D3-sub-silence.csv)
- [audit_accuracy-D4-sub-default.csv](probes/audit_accuracy-D4-sub-default.csv)
- [audit_accuracy-E1-smear.csv](probes/audit_accuracy-E1-smear.csv)
- [audit_accuracy-E2-smear-plugin.csv](probes/audit_accuracy-E2-smear-plugin.csv)
- [audit_accuracy-E3-cavern.csv](probes/audit_accuracy-E3-cavern.csv)
- [audit_accuracy-E4-cavern.csv](probes/audit_accuracy-E4-cavern.csv)
- [audit_accuracy-F1-load.csv](probes/audit_accuracy-F1-load.csv)
- [audit_accuracy-F2-load6.csv](probes/audit_accuracy-F2-load6.csv)
- [audit_accuracy-F3-blend.csv](probes/audit_accuracy-F3-blend.csv)
- [audit_accuracy-F4-clicks.csv](probes/audit_accuracy-F4-clicks.csv)
- [audit_accuracy-F5-tail.csv](probes/audit_accuracy-F5-tail.csv)
- [audit_accuracy-F6-ghosts.csv](probes/audit_accuracy-F6-ghosts.csv)
- [audit_accuracy-F7-velocity.csv](probes/audit_accuracy-F7-velocity.csv)
- [audit_accuracy-results.txt](probes/audit_accuracy-results.txt)
- [audit_accuracy.cpp.txt](probes/audit_accuracy.cpp.txt)
- [audit_audibility-A-presets.csv](probes/audit_audibility-A-presets.csv)
- [audit_audibility-B-macros.csv](probes/audit_audibility-B-macros.csv)
- [audit_audibility-C-params.csv](probes/audit_audibility-C-params.csv)
- [audit_audibility-N-nextnote.csv](probes/audit_audibility-N-nextnote.csv)
- [audit_audibility-W-wasted.csv](probes/audit_audibility-W-wasted.csv)
- [audit_audibility-results.txt](probes/audit_audibility-results.txt)
- [audit_audibility.cpp.txt](probes/audit_audibility.cpp.txt)

## 5. Findings

### High

#### VOR-001 — Bloom children sound at the wrong pitch: the cloud stretches them by their slot number, not by their parent

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2553-2621`

**Problem.** updateSpectrumTarget() hands the child ratios (parent x 1.5, x 2, or +/-24..50 cents) to HarmonicCloud::setSpectralTarget unchanged. HarmonicCloud::recalculateFrequencies then multiplies every target ratio by a law that depends on the SLOT index n: the gravity warp exp2(gravity * 0.1 * log2(n)) and the inharmonicity stretch sqrt(1 + B * n^2). A child sits in a high reserved slot (n = 13..18 at the default Richness 0.70), so it gets the stretch of partial 13..18 while its parent is partial 1..4. Vorago's defaults are B = 0.015 and gravity 0.10, so the error is there in the init sound. The same slot problem was recognised and compensated for tilt (setConsumerTiltDb), but never for pitch.

**Consequence.** No octave, fifth or near-unison child is ever heard with the shipped cloud settings. A 'fifth' above the fundamental sounds 18.4 semitones above it, and a 'detuned neighbour' of partial 2 sounds 14.8 semitones above its parent instead of 34 cents below it. The pitch also depends on which slot happened to be free. The children are the loudest partials of the voice (see the level findings), so the drone grows arbitrary, unrelated tones. Entropy (B up to 0.07) makes it worse.

**Evidence.** harmonic_cloud.h: `ratioG = targetRatio_[i] * warp;` ... `const float stretch = std::sqrt(1.0f + inharmonicity_ * n * n);` `const float f = fundamentalHz_ * ratioG * stretch;` with n = slot + 1. Measured on VoragoVoice, defaults, f0 110 Hz, seed 3, spawn rate 0.05 Hz, t = 150 s: slot 12, fifth of partial 1, engine ratio 1.500 -> 318.3 Hz = 2.894 x f0; slot 17, detuned neighbour of partial 2, ratio 1.961 -> 537.5 Hz = 2.356 x its parent; slot 14, octave of partial 4 -> 3.881 x its parent. With B = 0 and gravity = 0 the same children sit at exactly 1.500, 0.980 and 2.039 x the parent. bloom_engine_test.cpp SC-006 asserts frequency == fundamental x childRatio, but only on a bare cloud with B = 0.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, updateSpectrumTarget(): after bloom_.processChunk() and before cloud_.setSpectralTarget(), loop over t in [0, BloomEngine::kMaxChildren); skip a child whose getChildPhase(t) is Idle or whose slot s = getChildSlotIndex(t) is outside [parentCount_, count). With p = bloom_.getChildParentIndex(t) and law(i) = std::exp2(cloud_.getSpectralGravity() * HarmonicCloud::kGravityExponentRange * detail::kHarmonicCloudLog2N[i]) * std::sqrt(1 + B * (i+1)^2), B = cloud_.getInharmonicity(), write ratios_[s] = bloom_.getChildRatio(t) * law(p) / law(s). The child then keeps its interval to the SOUNDING parent at every B and gravity, also when they move while it lives. Skip the work when B == 0 and gravity == 0 (law is 1). No change in harmonic_cloud.h or bloom_engine.h (both are shared contracts). The sounding pitch of every preset with bloom changes, so renders and preset readings of the S6 bloom capability must be taken again.

**Failing test.** TEST_CASE("VoragoVoice_BloomChildKeepsItsIntervalToTheParent", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: prepare a VoragoVoice at 48 kHz with the shipped defaults (B 0.015, gravity 0.10), setBloomSpawnRateHz(0.05f), noteOn(110 Hz), render until at least 4 children live (limit 200 s; or use triggerBloom through VoragoVoiceTestHelpers::mutableBloom). For each live child assert |1200*log2((cloud().getPartialFrequencyHz(slot) / cloud().getPartialFrequencyHz(parent)) / (bloom().getChildRatio(t) / (parent+1)))| < 1 cent. Repeat with B = 0.07 and gravity = -0.5. Today it reads about 1100 cents or more.

**Verification.** Round 1, confirmed: vorago_voice.h:2591-2616 passes the bloom's output straight to HarmonicCloud::setSpectralTarget, and recalculateFrequencies (harmonic_cloud.h:1346-1368) multiplies every target ratio by exp2(gravity*0.1*log2(n)) and sqrt(1+B*n^2) with n = slot + 1; nothing compensates, while the tilt is compensated (setConsumerTiltDb, vorago_voice.h:683). The shipped defaults are B = 0.015 and gravity 0.10 (vorago_voice.h:609-610, cloud_params.h:58), and my own arithmetic reproduces the quoted number: slot 12 (n = 13) gives 1.5 * 1.026 * 1.880 = 2.894 x f0, about 18.3 semitones above the sounding parent instead of 7. It is not a documented decision: phase 7 FR-020 and SC-006 (spec.md:307-309, 882) require octave, fifth and 24-50 cent relations verified through the cloud, and the phase 10 FR-011 neutrality argument covers only the parent ratios i + 1, which take the identity branch. Bloom is on in the default patch (depth 0.60, 1 event per 240 s); the probe reads a depth 1 change as a -13 dB residual over 300 s and nothing in 40 s (audit_audibility-results.txt:34), so it matters for notes held for minutes, which is this instrument's normal use; only settings with B = 0 and gravity near 0 escape it. The side claim that the children are the loudest partials was not checked and is not needed for the verdict.

#### VOR-002 — Moving the tilt while children live changes their level by up to 50 dB and collapses the drone under them

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/bloom_engine.h:1322-1348`

**Problem.** The child's target level is divided by tiltGain(slot) for the tilt at the moment of SPAWN and kept for its life (45 s + 120 s +/- 50 % + 180 s). The cloud multiplies it by the tilt of NOW at slot 13..18. When Cloud Tilt, Darkness, Age or Weight moves, the two no longer cancel: the child changes by (new tilt - old tilt) x log2(slot), 3.7 to 4.2 octaves, far more than any parent.

**Consequence.** Tilt -12 to 0 dB/oct with live children: every child jumps about 44-50 dB up against the fundamental, and the cloud's normalizer then pulls the fundamental down by 45 dB. The held note disappears and only the detuned children remain, for up to about five minutes. The other way (0 to -12) all children drop by 44-50 dB at once. The macros Darkness, Age and Weight (-6, -4, -4 dB/oct) do it in part: 15 to 25 dB.

**Evidence.** `const float target = parentAmp * childGain_ * smoothedDepth / tiltGain(slot);` latched in Child::target. Measured on VoragoVoice (seed 3, 110 Hz, 6 children, t = 150 s), tilt -12 -> 0, 0.5 s later: fundamental 0.34976 -> 0.00199; child in slot 12 is +3.5 dB before and +47.9 dB after, relative to its parent; slot 17 goes from +15.5 to +53.6 dB. Tilt 0 -> -12: slot 12 goes from +3.5 to -40.9 dB.

**Suggested fix.** dsp/include/krate/dsp/systems/bloom_engine.h: latch the level WITHOUT the tilt and compensate live. In accept(): target = parentAmp * childGain_ * smoothedDepth (keep the finite and >= 0 test, and also refuse when target / tiltGain(slot) is not finite). In applyOutput(): amplitudes[s] = detail::flushDenormal(ch.amplitude / tiltGain(s)), falling back to 0 if the quotient is not finite. setConsumerTiltDb is already called by VoragoVoice::setSpectralTiltDb in the same step as the cloud, so both sides use the same tilt. getChildTargetAmplitude / getChildAmplitude then report the uncompensated level: adapt the asserts in bloom_engine_test.cpp and bloom_engine_spectral_test.cpp that compare them with parentAmp * gain * depth / tiltGain(slot), and the FR-023 comments. At a constant tilt the output is the same up to float rounding.

**Failing test.** TEST_CASE("VoragoVoice_TiltMoveKeepsBloomChildLevel", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: voice with setMutation(0), setSpectralTiltDb(-12), setBloomSpawnRateHz(0.05f), noteOn(110 Hz), render until a child is in Hold (shorten the fades through VoragoVoiceTestHelpers::mutableBloom); read childDb = 20*log10(cloud().getPartialUnmutatedTargetAmplitude(slot) / same of partial 0). setSpectralTiltDb(0), render 0.5 s, read again: the change is below 1 dB (44 dB today) and partial 0 is above 0.1 (0.002 today).

**Verification.** Round 1, confirmed: bloom_engine.h:1340 divides the child target by tiltGain(slot) at spawn, :1373 latches it for the child's life and applyOutput (:1539-1584) writes it out unchanged, while harmonic_cloud.h:1528-1530 multiplies each supplied slot amplitude by the tilt of now; VoragoVoice::setSpectralTiltDb (vorago_voice.h:1257-1260) only moves the divisor of future children, so nothing compensates a live one. Phase 7 FR-023 decides the latch so that a child does not pump with its parent, and states that the child sounds at parentAmp * gain * depth after the tilt; no spec or comment accepts the residue of a later tilt move, so this is not a documented decision. Own probe, VoragoVoice at its defaults (seed 3, 110 Hz, 2 live children at t = 240 s, tilt stepped, read 1 to 3 s later): -12 -> 0 moves the slot 12 child from +3.5 to +47.9 dB against the fundamental, whose cloud target falls 0.370 -> 0.0026, and the whole voice output drops 13.9 dB (110 Hz bin -18 dB); 0 -> -12 drops the child to -40.9 dB. Smaller moves of ordinary size do it too: -10 -> -4 (Darkness released) child +22 dB, output -13.3 dB; -8 -> -4 (Age or Weight released) +15 dB, output -11.4 dB; -4 -> -2 +7.4 dB, output -7.4 dB; the same moves with Bloom Depth 0 change the output by 0.2 to 1.1 dB. Common use reaches it: at the default settings children were live at every 30 s reading from 180 s on, and Cloud Tilt, Darkness, Age and Weight all drive this target (vorago_macro_matrix.h:319-324, 354-359, 559-564). The full 44 to 50 dB needs the whole -12 to 0 travel, and the output loss is partly masked by the noise and bodies, but the level collapse is plainly audible, hence high.

#### VOR-005 — Switching Space Freeze off sweeps the read pointers through thousands of samples in 50 ms and leaves the noise in the tail

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/aether_reverb.h:4674-4677`

**Problem.** The freeze crossfade blends the DELAY LENGTH, not the signal: d = crossfade(dynamicDelay, latchedDelay_, freezeRamp). While frozen, updateGeometry() is skipped but the breath and the Size smoother go on, so at thaw the live length can be thousands of samples away from the latched one. The pointer then travels that distance in the 50 ms ramp and plays the delay content up to 8 times too fast. Input injection and feedback writing are already on, so the sweep is written back into the loop.

**Consequence.** Freeze off after a hold of a few seconds gives an audible zip upwards in the cavern, and its high-frequency rubbish stays in the tail for seconds. It also happens when Space Size or the Depth macro was moved while frozen. Freeze on is clean, because the latched length follows the live one until then.

**Evidence.** `const float d = (freezeRamp > 0.0f) ? crossfade(dynamicDelay, latchedDelay_[i], freezeRamp) : dynamicDelay;` and refreshControlState `if (!freezeTarget_) { updateGeometry(); ...`. Probe, 48 kHz, CavernVerb defaults, 110 Hz sine, freeze at 30 s: hold 10 s -> longest line 20365 to 2727 samples, read speed 8.35x; hold 5 s -> 4.86x. Energy above 600 Hz (the input has none): hold 10 s, held -72.2 dB, first 100 ms after thaw -44.0 dB, +0.5 s -45.2 dB, +2 s -54.7 dB. With the two-read crossfade below in a scratch copy of the header: -69.9, -67.4, -66.7 dB.

**Suggested fix.** aether_reverb.h, renderSlice, step 2 of the per-sample loop: read twice and blend the signals. `const float live = delayReadInterpolated(i, dynamicDelay); delRead[i] = (freezeRamp > 0.0f) ? crossfade(live, delayReadInterpolated(i, latchedDelay_[i]), freezeRamp) : live;`. The result is bit-identical at freezeRamp == 0, and for freezeRamp == 1 (skip the live read there, so a frozen engine costs nothing extra). Keep latchedDelay_ fixed until the ramp is 0, as today. Seraphis shares this line: run its freeze tests as well. The Breath finding of this file makes the jump smaller but not zero (Size can still move while frozen), so both fixes are needed.

**Failing test.** TEST_CASE("CavernVerb_ThawDoesNotSweepTheDelayLines", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_freeze_test.cpp: 48 kHz, defaults, early level 0, breath 0, size 1.0, 110 Hz sine at 0.2; render 15 s, setFreeze(true), setSize(0.0), render 3 s, setFreeze(false), render 1 s. High-pass the left output at 600 Hz (2nd order). REQUIRE RMS of the 100 ms that start 1024 samples (the latency) after the thaw <= RMS of the last second of the hold + 10 dB (measured for exactly this case: +27 dB today, +5 dB with the fix). Setting Size while frozen makes the test independent of the Breath range. If Space Size gets its own slew limit first, hold 12 s instead of 3 s, and see the test red before the fix.

**Verification.** Round 1, confirmed: The same defect, at the same line, as SER-006, which a skeptic confirmed in the Seraphis audit; not verified a second time here. Task T1.14 of specs/seraphis-audit fixes the line in aether_reverb.h with the same change (fade between two reads, not between two lengths). What is left for Vorago after that task is its own regression test on CavernVerb; if the Vorago task runs first, the Seraphis task has only its test left.

#### VOR-006 — Bloom Depth and Cloud Mutation are swamped by the colony: 0 is not off and the upper part of both knobs is clamped

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2320-2324`

**Problem.** applyIdentityLanes ADDS the Partial lane to the user's base and clamps at 1. The lane reads the strongest of 6 or 7 Partial agents, times Ecosystem Depth (default 0.85), so it never rests near 0: over 8 h its 5 % quantile is 0.47 and its median 0.72. The user's Bloom Depth is therefore never the applied depth. This is not about the route being too weak (that is ruled): it is so large that it overrides the base.

**Consequence.** At the default Ecosystem Depth, Bloom Depth 0 still plays a full bloom, and Bloom Depth 0.6 to 1.0 all sound the same. Cloud Mutation has the same dead range. Factory presets that author Bloom Depth 0 as 'off' while the colony is on (Resonant Shaft, Smeared Horizon, Singing Colony, Swarm Breath) still get child partials.

**Evidence.** bloom_.setDepth(std::clamp(bloomDepthBase_ + partialBloomLaneGain_ * partialEco, 0.0f, 1.0f)); the same expression for cloud_.setMutation. Measured, seed 1, voice 0, 48 kHz, 30 min, Ecosystem Depth 0.85: knob 0.0 -> applied mean 0.682, min 0.332; knob 0.3 -> mean 0.937, at 1.0 for 45.6 % of the time; knob 0.6 -> at 1.0 for 98.6 %; knob 1.0 -> 100 %. Rendered with Bloom Depth 0 and spawn rate 0.01 Hz, minutes 2 to 4: 5.00 live children on average at Ecosystem Depth 0.85, 0.00 at Ecosystem Depth 0.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, applyIdentityLanes: let the lane move the value inside the room the base leaves, without a clamp. Bloom: const float b = bloomDepthBase_; const float lane = std::min(1.0f, partialBloomLaneGain_ * partialEco); bloom_.setDepth(b + lane * std::min(b, 1.0f - b)); this is 0 at b = 0, 1 at b = 1, strictly rising in b for lane < 1, and exactly b at lane 0. Mutation: const float m = mutationBase_; cloud_.setMutation(m + (1.0f - m) * std::min(1.0f, partialMutationLaneGain_ * partialEco)); no clamp, still colony-driven at 0, 0.745 instead of 0.85 at the default base and a 0.70 lane. Both change the default sound, so the user must confirm the law, and the preset claims on bloom and mutation must be re-read.

**Failing test.** TEST_CASE "VoragoVoice_BloomDepthKnobSurvivesTheColony" in dsp/tests/unit/systems/vorago_voice_test.cpp, tags [systems][vorago]: prepare a voice at 48 kHz with seed 1 and the default Ecosystem Depth 0.85; for Bloom Depth 0.0, 0.6 and 1.0 run advanceLifeOnly(64) for 10 simulated minutes and average bloom().getDepth() every 0.1 s. Assert the maximum at knob 0.0 is exactly 0.0f, and mean(1.0) - mean(0.6) >= 0.05. Today the mean at knob 0.0 is about 0.68 and the difference between 0.6 and 1.0 is below 0.01.

**Also reported as.** bloom-cloud: Bloom Depth 0 does not switch bloom off: the ecosystem adds about 0.7 to the knob, and the upper half of the knob is pinned at 1. applyIdentityLanes() writes depth = clamp(bloomDepthBase_ + 1.0 * partialEco, 0, 1) every control chunk, where partialEco = ecosystem depth (0.85 by default) x agent output. The ecosystem term is an unscaled sum, as large as the whole range of the knob. Event schedulers also call triggerBloom() whatever the Spawn Rate is. So neither Bloom Depth 0 % nor Spawn Rate 0 Hz, nor both, stops the bloom as long as Ecosystem Depth is above 0. Fix proposed there: dsp/include/krate/dsp/systems/vorago_voice.h, applyIdentityLanes(): make the ecosystem scale the knob instead of adding to it: bloom_.setDepth(std::clamp(bloomDepthBase_ * (1.0f + partialBloomLaneGain_ * partialEco), 0.0f, 1.0f)). Depth 0 is then exactly off (the gate in BloomEngine::controlStep discards every trigger), and the default 0.60 with eco 0.69 still lands at about 1.0, so the init sound stays. installIdentityNeutral() uses the same function and needs no change. Update the comment above applyIdentityLanes (it describes a sum) and any test of the FR-020 sum for the bloom destination. This is a different defect from the ruled weakness of the route: here the route is too strong at low knob values.; bloom-cloud: Cloud Mutation 0 still mutates: the ecosystem adds the same 0.6 to 0.7 as it does to Bloom Depth. cloud_.setMutation() gets clamp(mutationBase_ + 1.0 * partialEco, 0, 1) every chunk. The lane is the same one that averages 0.61 to 0.70 at the default Ecosystem Depth, so the default 15 % sounds as about 80 %, and 0 % as about 65 %. Fix proposed there: vorago_voice.h applyIdentityLanes(): let the lane move the value through the remaining range in proportion to the knob, for example mutationBase_ * (1 + lane), or reduce the lane for this destination. At the default 0.15 this changes the init sound, so the law needs a user decision.

**Verification.** Round 1, confirmed: vorago_voice.h:2320-2324 writes clamp(base + 1.0 * partialEco, 0, 1) to mutation and bloom depth every control chunk, with partialEco = ecosystem depth x the strongest Partial agent (vorago_voice.h:2212) and default depth 0.85 (ecosystem_params.h:54); nothing downstream restores the knob, since BloomEngine only tests and scales by this applied depth (bloom_engine.h:949-981, 1340). Own probe, 30 min, seeds 1 / 2 / 7, Ecosystem Depth 0.85: Bloom Depth 0 applies a mean of 0.70 to 0.73 (min 0.33 to 0.35), 0.3 is at the clamp 51 to 70 % of the time, 0.6 for 98.5 to 100 %; mutation averages 0.85 to 0.88 from a base of 0.15. Voice renders of 5 min (seed 1): Bloom Depth 0.6 and 1.0 are bit-identical at the default spawn rate, against a residual of -17.7 dB at Ecosystem Depth 0 and 0.01 Hz, and Bloom Depth 0 still has 1.1 to 2.3 live children on average (0.44 at spawn rate 0, from scheduler triggers). The sum is a documented law (phase 10 FR-020, comment at 2281-2286) kept by phase 13b FR-016, and 13c B-5 even records that the lane saturates both values, but no text accepts a dead knob or a 0 that is not off, and the preset defs write 'off' beside Bloom Depth 0 with the colony at 1.0 (vorago_preset_defs.h:1122-1127, 1154-1164). Limits: the finding's 5.00 children is higher than my 2.32 over 0 to 5 min, 0 against 0.6 does still differ (residual -12 to -13 dB), and changing the law needs a user ruling.

#### VOR-010 — Ecology Mix is inaudible over most of its range and nearly silences the voice at 100 %

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** feedback-ecology | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:650-654`

**Problem.** VoragoVoice installs only mix, a +30 dB wet makeup and loop gain, and leaves two component defaults that hold the loops far below the drone. (1) The governor threshold stays at kDefaultGovernorThresholdDb = -52 dB, measured for a broadband noise drive, so on a drone the sum of the six loops is held near -52 to -45 dBFS. (2) Each loop ends in a fixed resonator of Q about 100 at 1200/850/600/425/300/210 Hz, which most partials of a note miss. After 1/sqrt(6) and +30 dB the wet is around -30 dBFS, while FeedbackEcology::renderChunk crossfades linearly, outL = (1 - m) * dry + m * wet, so the knob removes the drone and puts almost nothing in its place. The level normaliser of the two bodies hides the loss of dry until the dry is nearly gone, then runs out of range.

**Consequence.** The knob the editor describes as 'Level of the ecology feedback loops' changes nothing audible at the default 15 % or at the 50 % that the Pressure macro reaches, and at 100 % a held note drops by 12 to 36 dB on most keys. The ecosystem's Feedback lane, the loop events and the ecology half of Pressure are inaudible for the same reason.

**Evidence.** Probe on VoragoVoice, 48 kHz, seed 1, fast attack, velocity 0.8, RMS over 10 to 25 s, output at mix 0 / 0.15 / 0.5 / 1.0: A1 -21.0 / -21.0 / -21.0 / -54.5 dBFS; C2 -21.6 / -21.6 / -21.6 / -34.0; D#2 -21.8 / -21.8 / -21.8 / -53.3; E2 -14.3 / -14.3 / -14.3 / -43.7. Residual against mix 0: -43 to -59 dB at mix 0.15, -28 to -43 dB at mix 0.5 (eight keys, A1 to G2). Loop bus -52 to -45 dBFS. Code: `static constexpr float kDefaultGovernorThresholdDb = -52.0f;`, `ecology_.setWetGain(kEcologyWetMakeupDb);` and no call of setGovernorThresholdDb, setLoopResonanceHz or setLoopResonanceRt60 in vorago_voice.h. tools/vorago_preset_defs.h:514 records the same: 'mix 1.0 rendered SILENCE, peak 0.0004'.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h. In prepare(), at the 'Feedback ecology' block after ecology_.setWetGain(kEcologyWetMakeupDb), add ecology_.setGovernorThresholdDb(-24.0f) and, for every loop, ecology_.setLoopResonanceRt60(l, 0.1f) (new constants kEcologyGovernorThresholdDb and kEcologyResonanceRt60). In noteOn(), for every loop l, compute f0 = the clamped note frequency, k = max(1, round(FeedbackEcology::kDefaultLoopResonanceHz[l] / f0)) and call ecology_.setLoopResonanceHz(l, k * f0), only when the value differs from getLoopResonanceHz(l), because a retune is a stepped swap. Leave the component defaults alone (its own tests use them) and keep the makeup at 30 dB. Measured with exactly these three changes: output at mix 1.0 and loop gain 0.9 is -22.9 (A1), -23.0 (D#2), -22.7 dBFS (F#2) against -20.8 / -22.2 / -20.8 at mix 0; residual at mix 0.5 is -16.1 / -10.1 / -8.6 dB; no output clamp engagement. This changes the sound of every preset with a high Ecology Mix (Feedback Mire 0.95, the 0.90 rows), so those need a listening check and the block-rate reference fingerprints change.

**Failing test.** VoragoVoice_EcologyMixIsAudibleAndKeepsLevel in dsp/tests/unit/systems/vorago_voice_test.cpp ([systems][vorago]): for MIDI 33, 39 and 42 build a voice with makeFastAttackVoice(1), render 20 s at mix 0, 0.5 and 1.0 and take the left RMS over 10 to 20 s. Assert that the RMS of (mix 0.5 minus mix 0) is above -20 dB relative to mix 0 (today -44, -34, -26 dB), that the level at mix 1.0 is within 6 dB of mix 0 (today about 33 dB lower at 33 and 39), and that ecology().getClampEngagementCount() is 0.

**Verification.** Round 1, confirmed: Traced: VoragoVoice::prepare (vorago_voice.h:651-661) sets only loop count, mix, +30 dB wet gain, loop gain and ring coupling, so the -52 dB governor threshold (feedback_ecology.h:282, derived at :299-353 from a white-noise drive) and the Q of about 100 resonators at fixed centres (:394-410) stay, and FeedbackEcology::renderChunk (:2108 on) blends the narrow wet against the dry. An own probe on VoragoVoice (48 kHz, default body mix 1, velocity 0.8, seed 1, RMS 10-25 s, best-fit gain removed from the residual) reproduces it: for notes 28 to 50 the residual is -43 to -59 dB at mix 0.15 and -27 to -44 dB at 0.5 with the level unchanged within 0.1 dB, and at mix 1.0 the level falls from -21.0 to -54.5 (A1), -21.6 to -34.0 (C2), -21.8 to -53.3 (D#2), -22.1 to -58.1 (A2) and -22.0 to -47.8 dBFS (A3); loop gain 0.9 changes none of it. It is not ruled: phase 13c ruling B-9 (specs/vorago-phase13c-capability-audibility/spec.md:987) chose the 30 dB makeup on one preset at mix 0.95, and the vorago_preset_defs.h:514 comment blames the loop gates for the silence at 1.0. Limits of the claim: the loss at 1.0 depends on the key (F#2, D3 and A4 stay within 1 dB because a partial hits a resonator), the knob does become audible above about 0.75 to 0.9 and on high notes (A4 residual -19.5 dB at 0.5), and with Body Mix 0.3 it acts as a level cut instead (audit_audibility-C-params.csv:231-235, -5.9 dB at 0.5, -18.6 dB at 1.0). High stands because default and mid settings in the drone range do nothing and the top of the knob nearly mutes many keys; the fix overlaps the B-9 ruling and changes the presets at 0.90 and 0.95, so it needs a listening check.

#### VOR-012 — Neighbouring keys differ by up to 17 dB: the hidden 20 s feedback cloud inside each body rings on some notes only

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:707-711`

**Problem.** Vorago sets the recirculating cloud of both ContinuousBody instances to mix 0.25 and decay 20 s (component default 4 s). Its two static loops of about 0.1 s then have a feedback gain near 0.96 and act as a comb with very narrow, very high teeth. A steady drone partial that falls on a tooth is raised by up to 17 dB, one between the teeth is not. The modal part itself is level to 2 dB. No parameter reaches the cloud mix, so the player cannot correct it.

**Consequence.** The same patch is loud on one key and quiet on the next: about 7 dB between C2 and C#2, 15 to 18 dB at D#4 and F#4. Loud notes swell for more than 10 s after the attack. Any control that moves the pitch a little also moves the level: the Entropy macro drops the default patch by 9.8 dB at note 36, because its inharmonicity row pushes the fundamental off the tooth.

**Evidence.** Code: `b.setCloudMix(ContinuousBody::kDefaultCloudMix);  // (unchanged) 0.25` and `b.setCloudDecaySec(20.0f);  // component 4.0`. Probe A4 / A5 (Processor, one body): spread over notes 24..84 26.6 dB for StoneChamber and 26.6 dB for SteelTank, with the same loud notes (66, 80, 78, 64), so it is not the material; note 66 -5.6 LKFS, note 68 -22.3 LKFS. The probe's own suspect text (few modes near the partials) is wrong. Own check, ContinuousBody StoneChamber fed by HarmonicCloud with Vorago's settings, RMS of seconds 16..20, every semitone 24..84: cloud mix 0: spread 1.9 dB, largest semitone step 0.2 dB; mix 0.25 decay 4 s: 12.7 and 11.3 dB; mix 0.25 decay 20 s (shipped): 19.0 and 17.6 dB; mix 0.08 decay 20 s: 9.4 and 7.8 dB. Note 36, inharmonicity 0.015 / 0.03 / 0.07 (Entropy 1): -13.3 / -18.7 / -21.0 dB.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, VoragoVoice::prepare(), body block: replace b.setCloudMix(ContinuousBody::kDefaultCloudMix) by b.setCloudMix(kBodyCloudMix) with a new constant `static constexpr float kBodyCloudMix = 0.0f;` and a comment with the numbers above. The space comes from CavernVerb. Leave continuous_body.h alone (Seraphis uses it). A small non-zero value does not help: 0.08 still gives 9.4 dB. Every preset changes in level and loses the body's own reverb, so let the user confirm by ear, then re-check the preset levels (tools/vorago_preset_defs.h, kMasterGainId) and the reference fingerprints.

**Failing test.** TEST_CASE("VoragoVoice_BodyLevelIsEvenOverTheKeyboard", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: 48 kHz, envelope stages 10 ms, ecosystem depth, noise level, resonance mix, ecology mix, bloom depth, mutation, drift and breathing at 0 or off, body mix 1. For notes 60..68 in semitones hold each note on a fresh voice for 12 s and take the RMS of seconds 10..12. REQUIRE the largest step between two semitones <= 3 dB (today about 15 dB at 62 to 63 and 17 dB at 66 to 67).

**Verification.** Round 1, confirmed: vorago_voice.h:707-711 sets both bodies to cloud mix 0.25 and decay 20 s, and nothing in plugins/vorago/src reaches either value; continuous_body.h:4161-4203 is a static loop (cascade modulation depth 0, :1244) with feedback 10^(-3*0.112/20) = 0.962 (:2252-2264), and the body's gain control acts on its input, so nothing levels the teeth. My own VoragoVoice render at 48 kHz (envelope stages 10 ms, body blend 0.35) repeats it: stripped voice, seconds 16..20, notes 62/63/66/67 give -18.1/-4.0/-1.9/-19.5 dB RMS, against -16.9/-16.9/-16.8/-16.7 with cloud mix 0. It is not masked in the full default voice (drift, noise, ecosystem and events on, seconds 20..40): 62 to 63 steps 14.3 dB, 66 to 67 steps 17.8 dB and 36 to 37 steps 7.3 dB, while cloud mix 0 stays within 0.6 dB over notes 60..68. Inharmonicity 0 / 0.015 / 0.03 / 0.07 at note 36 gives -11.9 / -13.7 / -19.1 / -20.8 dB with the cloud and -17.9 to -19.8 without it, so the Entropy level drop is mostly this comb. The phase 10 plan (plan.md:2290-2291) chooses 20 s only as 'drone scale' and does not mention the key dependence; note that the component's 4 s decay already gives steps of 7 to 11 dB, so 20 s worsens the comb and does not create it.

#### VOR-013 — Every note is sharp: Cloud Inharmonicity stretches the fundamental, 13 cents in the default patch and up to 71 cents in factory presets

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1017`

**Problem.** noteOn passes the played frequency to the cloud, which multiplies every partial n, the first included, by sqrt(1 + B * n^2). Vorago sets B = 0.015 by default and lets parameter 203 go to 0.1, and nothing compensates the first partial. The sub, the resonance anchors and the bodies are tuned to the unstretched note, so the voice also disagrees with its own parts.

**Consequence.** Vorago does not match a tuner or any other instrument in the song: default patch +12.9 cents on every key, Iron Plate (B 0.085) +71, Steam Vent (0.07) +59, Hull Resonance (0.06) +50, Feeding Loops (0.045) +38, Glass Well (0.04) +34 cents. Against a track in tune a held drone beats all the time. The Entropy macro (B up to 0.07) bends a held note up by another 46 cents.

**Evidence.** harmonic_cloud.h:1367-1368 `const float stretch = std::sqrt(1.0f + inharmonicity_ * n * n); const float f = fundamentalHz_ * ratioG * stretch;`, vorago_voice.h:609 `setInharmonicity(0.015f);`, vorago_voice.h:1017 `cloud_.setFundamentalHz(frequencyHz);`. Probe A1: fundamental off by 12.888 cents on notes 24 to 84 at B 0.015, 0.000 cents at B 0. Full default patch (A2, A3): 12.6 to 13.4 cents. Preset values from tools/vorago_preset_defs.h, cents = 600 * log2(1 + B).

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h: add a member `float noteHz_` and a private `void writeCloudFundamental() noexcept { cloud_.setFundamentalHz(noteHz_ / std::sqrt(1.0f + cloud_.getInharmonicity())); }`. In noteOn store noteHz_ = frequencyHz and call it instead of cloud_.setFundamentalHz(frequencyHz); in setInharmonicity(B) call it after cloud_.setInharmonicity(B) when noteHz_ > 0. Partial 1 then stays on the played note, the ratios between the partials do not change, and the frequency write is phase-continuous. Do not change harmonic_cloud.h (shared with Seraphis). If the bloom pitch fix (bloom-cloud.json, first finding) also changes the stretch of child slots, apply that one first and use its reference.

**Failing test.** TEST_CASE("VoragoVoice_FundamentalIsInTuneAtEveryInharmonicity", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: voice at 48 kHz, drift depth 0, ecosystem depth 0, bloom 0, body mix 0, envelope stages 10 ms. For notes 36 and 60 and B in {0, 0.015, 0.085}: noteOn, render 4 s, measure the strongest line within +-100 cents of the note with a windowed DFT over 2 s. REQUIRE an error <= 1 cent (today 12.9 at 0.015 and 70.6 at 0.085). Second case: change B from 0.015 to 0.07 on a held note, REQUIRE <= 1 cent after 1 s.

**Verification.** Round 1, confirmed: vorago_voice.h:1017 is the only frequency write to the cloud and passes the played note unchanged; harmonic_cloud.h:1367-1368 then multiplies every partial, n = 1 included, by sqrt(1 + B*n^2), on the targeted and the untargeted path alike, and nothing in the voice, engine or plugin compensates, while the bodies (vorago_voice.h:1019-1020), the resonance network (:1021) and the sub (vorago_engine.h:1811) get the unshifted note. The default B is 0.015 (vorago_voice.h:609, cloud_params.h:58, macro base vorago_macro_matrix.h:469); 600*log2(1+B) gives 12.9 cents there and 70.6, 58.6, 50.4, 38.1 and 34.0 cents for the preset values 0.085, 0.07, 0.06, 0.045 and 0.04 in tools/vorago_preset_defs.h, and Entropy at full adds 45.7 cents to the default. The stored probe agrees and its source searches around the played note: A1 reads 12.888 cents at B 0.015 and 0.000 at B 0 on eight notes, and the full default patch in A2 and A3 reads 12.6 to 13.4 cents. The law is written in specs/seraphis-phase2-harmonic-cloud/spec.md FR-051, but neither that spec nor a Vorago spec or preset comment accepts a shift of the played pitch; in the piano law f0 is the ideal string, not the sounding first partial. High because it affects every key of the default patch. Caution for the fix: the Seraphis audit has the same root cause as SER-015 / T1.1 and proposes to normalise the stretch inside harmonic_cloud.h, so only one of the two fixes may be applied, or Vorago becomes flat by the same amount.

#### VOR-014 — The default patch and 9 presets nearly cancel in mono: the early reflections put left and right in opposite phase on a third of the keys

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:1207-1221`

**Problem.** Six fixed taps go to the left and six others to the right, down to the lowest bass. For a steady low partial each side is a static comb, and the two sides often come out in opposite phase. Space Mix is 1.0 by default, and on a held note the early reflections are 15 dB louder than the late field, so this is most of what one hears. Space Width acts on the late field only and cannot correct it.

**Consequence.** On a phone, a mono club system or a mono bus the drone loses about 10 dB at note 36, and in stereo its bass has no centre. Presets over 6 dB loss: - Init -, Lightless, Erosion, Fogbound, Teeming, Singing Colony, Growth Ring, Haunted Colony, Sudden Chasm and Spore Drift.

**Evidence.** Code: `if (taps_[i].rightSide) { erR += y; } else { erL += y; }` with `taps_[i].rightSide = ((i & 1u) != 0u);`. Probe, default patch, note 36: correlation -0.87, mono loss 10.2 dB; Space Early Level 0: correlation +0.07, loss 2.7 dB, level -45.0 instead of -30.4 dB K; Space Mix 0: +0.64, 1.2 dB; Space Width 0: still -0.87. Sudden Chasm 11.6 dB, Growth Ring 11.2 dB. The 12 taps computed as a filter at the default Early Size: note 36 correlation -0.9, loss 11.6 dB, which matches; over notes 24 to 72 the loss of the fundamental is above 6 dB on 15 of 49 keys and the level varies by 12 dB (-3.6 to -15.8 dB). Early Size 80 ms and 400 ms give 16 and 15 keys.

**Suggested fix.** dsp/include/krate/dsp/effects/cavern_verb.h, tap loop: make the early reflections mono and comb-free in the bass. Split at 150 Hz with two cascaded one-poles per path (new constant kEarlyBassHz = 150): high-pass the sums erL and erR, and add to both channels the same low-passed first tap (i = 0) at gain kEarlyBassGain = 0.42, which is the power sum of one side's six taps. Invert the sign of the low band, as a 2nd-order crossover needs. Apply it before erScratchL_/erScratchR_ are written and leave erMono, the send to the late field, unchanged. Clear the filter states where the taps_[i].state values are cleared. Note 36 then keeps about the level of the average key. CavernVerb_EarlyReflectionGeometry reads the taps from an impulse and may need its window moved to the high-passed taps. The sound of the default patch changes: user confirms by ear.

**Failing test.** TEST_CASE("CavernVerb_EarlyReflectionsKeepTheBassInMono", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_test.cpp: default CavernVerb at 48 kHz, breath, damper depth and early send 0 (no late field). For the frequencies of notes 24 to 43 feed a 0.1 sine to both inputs for 2 s and take the last second. REQUIRE mean channel power over the power of (L+R)/2 <= 3 dB on every note (today 11.6 dB at note 36, 14.0 dB at note 35) and a spread of the channel power over the notes <= 6 dB.

**Verification.** Round 1, confirmed: cavern_verb.h:1190-1222 reads twelve all-positive taps from one mono line and adds even taps to the left and odd taps to the right with no bass handling, and the defaults are fully wet (Space Mix 1.0, space_params.h:203; macro base vorago_macro_matrix.h:681) with Early Level 0.80, so nothing later restores the centre. I recomputed the twelve taps with their gains and absorption poles from cavern_verb.h:218-230 and 1010-1031: at 220 ms, note 36 has correlation -0.91 and a mono loss of 11.5 dB, 15 of 49 keys lose more than 6 dB and the level spans -15.6 to -3.3 dB; 80, 250 and 300 ms give 15, 14 and 15 keys. The stored probe agrees and its formula is right (audit_audibility.cpp.txt:191-192): Init 10.2 dB at -0.87, and the same ten of 43 presets exceed 6 dB at note 36. The side rule and the independence from setWidth are documented (specs/vorago-phase9-cavern-space/spec.md FR-019, FR-020), but no text accepts a bass cancellation, and it undoes the mono compatibility required of the sub (phase 6 SC-007). Two limits: fully decorrelated channels already read 3 dB on this metric, so the excess is about 7 dB, and the effect depends on the key (median loss 3.3 dB); the proposed 150 Hz split also leaves fundamentals above about note 50 as they are.

#### VOR-016 — The 12 noise types differ by up to 58 dB in the chain Vorago really uses

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:1450-1472`

**Problem.** kSourceDriveDb makes the types equally loud as broadband noise from a bare generator. In Vorago every slot then runs through two narrow resonators at 70 and 140 Hz and a low-pass at 800 Hz, and no parameter can switch these off. Only the energy near 70 and 140 Hz survives, so dark types stay loud and bright types almost vanish. kModelTrimDb was re-measured inside the chain for the models, but the types never were.

**Consequence.** In a Direct slot, changing Type is mainly a large, unlabelled level change. Blue and Violet are silent in practice, and White, Asperity, Velvet and Vinyl Crackle are about 17 to 18 dB under Brown. The existing roster test passes only because it opens the chain first (renderCell calls configureNeutralSlot).

**Evidence.** Direct slot, default chain, level 0 dB, seed 1, 44.1 kHz, 197 s RMS in dBFS: VinylRumble -38.4, Brown -39.7, Pink -43.7, TapeHiss -44.3, Grey -47.8, RadioStatic -51.2, VinylCrackle -56.7, Velvet -57.2, White -57.7, Asperity -57.7, Blue -76.0, Violet -96.1.

**Suggested fix.** noise_organism.h: add a 13-entry table kDirectTypeTrimDb in NoiseType order, next to kModelTrimDb, holding (Brown RMS - type RMS) measured in the default chain: White 18.0, Pink 4.0, TapeHiss 4.6, VinylCrackle 17.0, Asperity 18.0, Brown 0, Blue 36.3, Violet 56.4, Grey 8.1, Velvet 17.5, VinylRumble -1.3, ModulationNoise 0, RadioStatic 11.5. In renderChunk(), for model Direct, multiply trimGain by dbToGain(kDirectTypeTrimDb[activeType]); leave the other models as they are. Because a type change then changes the trim, applyPendingSourceState() must also clear the resonators and combs when only the active type changes (see the finding on switching a slot to Metallic Hiss). If the chain of Direct slots changes (see the finding on Metallic Hiss sounding like a hum), measure this table again afterwards. NoiseOrganism_ModelRosterAndDustLevel (a) compares types in a neutral chain and must move to the default chain. Factory presets that use other types in a Direct slot will change in level, so the user has to hear them.

**Failing test.** TEST_CASE("NoiseOrganism_TypeLevelsInDefaultChain", "[noise_organism][long]") in dsp/tests/unit/systems/noise_organism_spectral_test.cpp: for each of the 12 selectable types, one Direct slot straight from prepare() with no neutral configuration, level 0 dB, 3 s settle, 60 s RMS averaged over 3 seeds. Assert that each type is within 4 dB of Brown (8 dB for VinylCrackle, which is sparse). Today Violet reads about -56 dB and Blue about -36 dB.

**Verification.** Round 1, confirmed: kSourceDriveDb (noise_organism.h:1450-1465) is measured on a bare generator, while renderChunk (2580-2614) sends every slot through 2 wet-only resonators at 70 and 140 Hz, the combs and the 800 Hz low-pass (defaults at 1870-1885), and the only trim after that is per model, 0 dB for Direct (1539); VoragoVoice never calls the resonator-count, anchor or filter setters and only adds a fixed +30 dB for the whole bus (vorago_voice.h:1825, 2671). The separate stored probe B1 (audit_accuracy.cpp.txt:591-609, 48 kHz, 60 s, seed 1) agrees with the finding: against Brown, VinylRumble +1.3, Pink -4.1, Grey -8.3, RadioStatic -11.6, White and Asperity -18.1, Velvet -18.0, VinylCrackle -17.6, Blue -37.2, Violet -57.3 dB. It is known but not accepted as a design: the test comment at noise_organism_spectral_test.cpp:340-346 names the 19 dB Brown/White gap as the reason for the neutral fixture, and the phase 14 notes (compliance.md:459-460, spec.md:1646) call Velvet, VinylCrackle and Blue near-silent as a bed and only choose other types for one preset, while FR-012 and FR-017 of phase 2 want no selectable type to be a dead slot. There is no level per slot in the plugin (one bus level, ID 300), so the user cannot compensate one slot; even at the +12 dB maximum Violet reaches only about -54 dBFS. Limits: only Direct slots are affected (one of four by default, where the bed is faint), and part of the loss of bright types is the natural result of a dark chain, so the proposed full +56 dB trim for Violet is a voicing choice.

#### VOR-018 — Seed change or preset load in the first seconds of a held note kills the note for good

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** process-threads | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:664-673`

**Problem.** Processor::pushEngParams() (processor.cpp:804-815) answers a changed seed with setSeed() plus rewindIdleVoices(). rewindIdleVoices() decides by VoragoVoice::isConfigurable(), which is `!hasSounded_ || isFinished()`. isFinished() is `quiescentChunks_ >= quiescentChunksToRetire_`; clearRunState() seeds that counter at the retire value, noteOn() does not clear it and updateLevel() only zeroes it once the output passes -90 dBFS. With the default 20 s u^4 attack a struck, held voice therefore counts as finished for the first 2 to 3 s (longer with longer attacks). The rewind calls resetForRecovery() on it, which resets its envelope to Idle, while the allocator still holds the slot as Active.

**Consequence.** The held key stays silent until it is struck again. Every step between presets with different seeds (the factory presets use all 16) within about 2 s of a note-on, or an automated Seed point there, loses the note.

**Evidence.** `if (voices_[v].isConfigurable()) { voices_[v].resetForRecovery(); }`. Probe with the real Processor at 48 kHz, default surface, note 45 held, seed index 0 -> 5 after 1 s and after 2 s: isFinished()=1 before the change, afterwards voice state Active, envelope output 0.00000, level at 20 to 25 s -200 dB; without the seed change -35.8 dB. The same result when the seed arrives through setState(). Change after 3 s: -35.9 dB, note survives.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h, rewindIdleVoices(): rewind only slots the allocator reports idle: `if (allocator_.getVoiceState(v) == VoiceState::Idle && voices_[v].isConfigurable())`. Do not change isFinished() or the quiescence counter. Checked with a patched copy of the header: the note then reaches envelope 0.838 and -36.7 dB at 20 to 25 s, for both the parameter and the setState() route.

**Failing test.** TEST_CASE("Vorago_SeedChangeKeepsHeldNoteInAttack", "[vorago][integration]") in plugins/vorago/tests/integration/seed_test.cpp: ProcessorFixture at 48 kHz, default surface; noteOn 45; render 1 s; SECTION (a) send kSeedId = 5/15 at offset 0, SECTION (b) setState() with the state of a second fixture whose seed is index 5; render 10 s more. Assert that the voice whose getVoiceState() is Active has getVoice(v).getEnvelopeOutput() > 0.01f and that the RMS of the last second is above -80 dBFS. Today the envelope is exactly 0.

**Also reported as.** engine-ghosts: A preset load or Seed change in the first seconds of a note silences the held note for good. rewindIdleVoices() is meant for silent slots, but it asks only voices_[v].isConfigurable(), which is !hasSounded_ || isFinished(). isFinished() stays true after a note-on until the voice first rises above -90 dBFS, because noteOn() does not clear quiescentChunks_. With the 20 s default attack that takes between 2 and 4 s. In that window resetForRecovery() clears the envelope of a voice whose key is down, while the allocator still has it as Active. Fix proposed there: vorago_engine.h rewindIdleVoices(): rewind only when `allocator_.getVoiceState(v) == VoiceState::Idle && voices_[v].isConfigurable()`. Slots at or above the polyphony are Idle in the allocator and keep today's rewind.

**Verification.** Round 1, confirmed: processor.cpp:804-815 answers any changed seed index, from the parameter or from a loaded state, with setSeed() and rewindIdleVoices(), and vorago_engine.h:668-672 rewinds every slot whose isConfigurable() is true without asking the allocator. noteOn() (vorago_voice.h:1005-1034) sets hasSounded_ but leaves quiescentChunks_ at the retire value seeded at :2027, and updateLevel() (:2637-2641) zeroes it only above -90 dBFS, so isFinished() stays true for a struck voice; resetForRecovery() then resets the envelope (:1967) and nothing gates it again while the slot stays Active. The documented decision (phase 12 spec B-4, header comment vorago_engine.h:648-662) covers silent slots only, and isRendering() (:1583-1585) does check the allocator, so this is an oversight. My own probe with the real Processor at 48 kHz, note 45: seed change after 1 s or 2 s gives envelope 0.00000 and about -200 dB 15 to 18 s later with the slot still Active, after 3 s the note survives (-36.5 dB), and without a change it reads -42.3 dB; 9 of 9 tried factory-preset switches 1 s after the note-on lost the note. The window is wider than the finding says: 0.15 to 16.6 s across the 43 factory presets, mostly 2 to 6 s; it applies only to a slot that was fresh or already retired when it was struck, and striking the key again brings the sound back.

#### VOR-019 — Switching the envelope mode or loading a Growth preset while a note is held mutes the note or jumps it to full level

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** process-threads | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1150-1161, 1029-1031, 2682-2691`

**Problem.** pushEngParams() (processor.cpp:818-822) hands a changed envelope mode to all voices at once, sounding ones included, and setEnvelopeMode() switches the render law at the next chunk. In Growth mode the gate is velocity x growth_ x mse_, but growth_ is triggered only in noteOn(), so a note that began in Standard is multiplied by an untriggered growth envelope, which stays at 0. In the other direction the growth factor vanishes in one chunk and the gate steps to the sustain level. Same root on reuse of a voice: growth_.trigger() starts only from Phase::Idle and nothing resets growth_ when a voice retires, so the next note on that slot starts with growth already Complete.

**Consequence.** Loading the factory Growth preset (or turning Env Mode to Growth) with a note held silences the drone until the key is struck again. Leaving Growth early in the swell jumps the excitation by 31 dB. In Growth mode a second note on a retired voice sounds at full level at once instead of swelling.

**Evidence.** `const float g = velocity_ * gGrowth * mse_.process();` and `if (envMode_ == EnvelopeMode::Growth) { growth_.trigger(); }` (noteOn only). Probe with the real Processor: Standard -> Growth after 20 s: envelope 0.76299 -> 0.00000 within one 512 block and still 0 after 130 s; level -35.3 dB -> -139 dB at +30 s -> -200 dB at +120 s. Growth -> Standard after 20 s of a growth: envelope 0.02145 -> 0.76299 in one block. Polyphony 1, second Growth note after the first retired, growth 120 s: envelope 0.76299 at 10 ms. Factory preset with Growth: tools/vorago_preset_defs.h:1267.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h: a note keeps the mode it began with. Add `EnvelopeMode noteEnvMode_ = EnvelopeMode::Standard` (also set in prepare() where envMode_ is set). Move the setStage loop of setEnvelopeMode() into `installEnvelopeMode()`, which returns if noteEnvMode_ == envMode_, else sets noteEnvMode_ = envMode_ and writes the stages for that mode. setEnvelopeMode() stores envMode_ and calls installEnvelopeMode() only when mse_.getState() == Idle. In noteOn(), before the attackStartLevel_ latch: `if (isFinished()) { mse_.reset(); growth_.reset(); }`, then inside the existing `mse_.getState() == Idle` branch call installEnvelopeMode() first. Use noteEnvMode_ instead of envMode_ in applyStage(), in noteOn()'s growth_.trigger() condition and in renderOneChunk() step 5; getEnvelopeMode() keeps returning envMode_. Checked with a patched copy of the header: the held note stays at 0.76299 (Standard -> Growth) and 0.02145 (Growth -> Standard), and the second Growth note starts at 0.00000 and reads 0.00146 after 3 s.

**Failing test.** TEST_CASE("Vorago_EnvelopeModeChangeKeepsHeldNote", "[vorago][integration]") in plugins/vorago/tests/integration/param_flow_test.cpp: ProcessorFixture at 48 kHz, stage times 500 ms. (a) Standard, noteOn 45, render 5 s, send kEnvelopeModeId = 1.0, render 2 s: getEnvelopeOutput() of the Active voice must be within 1 % of its value before the change (today 0). (b) Start in Growth (default 120 s duration), render 5 s, send 0.0, render one 512 block: the envelope must be less than 1.5 x its value before (today about 0.76). (c) Polyphony 1, Growth, duration 1 s, release 1 s: play, release, render until getVoiceState(0) == Idle (about 26 s), set duration 120 s, noteOn: after one 512 block the envelope must be below 0.05 (today 0.763).

**Also reported as.** voice-body: Switching Envelope Mode to Growth, or loading a Growth preset, mutes every held note for good. setEnvelopeMode() switches the render loop of a sounding voice at once. In Growth the gain is multiplied by growth_, which was never triggered for that note and stands at 0. The way back (Growth to Standard during the rise) jumps the gain up to the sustain level. Fix proposed there: vorago_voice.h: keep envMode_ as the set value and add noteEnvMode_, the mode the current note runs in. setEnvelopeMode() rewrites the stage times and noteEnvMode_ at once only while mse_ is Idle; otherwise it only stores envMode_, and noteOn() applies both when it starts from Idle. renderOneChunk(), applyStage(), noteOff() and noteOn() test noteEnvMode_.

**Verification.** Round 1, confirmed: processor.cpp:818-822 pushes a changed mode to the engine, vorago_engine.h:840-843 hands it to every slot with no check for a sounding voice, and vorago_voice.h:2682-2691 multiplies the gate by growth_, which is triggered only in noteOn (vorago_voice.h:1029-1031) and stays at 0 while Idle (growth_envelope.h:250-256). My own probe of VoragoVoice (48 kHz, velocity 0.8) gives Standard to Growth after 20 s: envelope 0.80 to 0.00000 within one 512 block, -137 dBFS after 30 s; Growth to Standard after 20 s: 0.019 to 0.680 in one block (+31 dB at the excitation; the bodies smooth the output, so it is a swell cut short more than a click). The slot reuse case is also real: a plain NoteOn on a retired slot calls voices_[i].noteOn without a reset (vorago_engine.h:1982-1984; only steals and orphan tails are torn down), and trigger() is a no-op from Complete (growth_envelope.h:175-180), so the second Growth note read envelope 0.68 in its first block with a 120 s duration. No guard or documented decision covers it: FR-014 (specs/vorago-phase10-voice-engine/spec.md:757-763) only defines the product of the two envelopes. Loading the factory preset Growth Ring over a held note and replaying notes in Growth mode are both ordinary use, so high stands.

#### VOR-021 — The sub stays on a released, inaudible low note for up to a minute, then jumps in pitch on its own

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** sub-smear | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:1744-1812`

**Problem.** runPreRenderControlStep picks the sub's note as the lowest frequency of every allocator slot that is not Idle. It ignores how loud the voice is. A Releasing slot only becomes Idle after its release (default 45 s, kDefaultReleaseMs) plus 10 s below the silence threshold (kQuiescentSeconds), and a new note counts from its first sample although its attack takes about 10 s. The new frequency is written in one step: there is no glide.

**Consequence.** Default settings, two notes held: release the lower one and the sub, the loudest low element, keeps the root of the dead note under the remaining note for almost a minute. Then it jumps to the other note at full level with no key pressed. Adding a lower note does the reverse: the sub jumps at once, while the new note is still silent for many seconds. The bass is in the wrong key for long parts of every chord change.

**Evidence.** Code: 'if (allocator_.getVoiceState(v) == VoiceState::Idle) { continue; } const float hz = allocator_.getVoiceFrequency(v); ... if (!sounding || hz < lowest) { lowest = hz; sounding = true; }' and 'if (sounding && lowest != lastSubFundamentalHz_) { lastSubFundamentalHz_ = lowest; sub_.setFundamentalHz(lowest); }'. Measured with VoragoEngine defaults at 44.1 kHz, ghost peak 0, seed 1234. (1) Notes 36 and 48 held 40 s, then noteOff(36): the 65.4 Hz line (fundamental of 36; the sub of 48 is not there yet) falls from -30 to -75 dBFS within 22 s, but getFundamentalHz() stays 65.4 until about 55 s after the note-off and the sub's 32.7 Hz line stays at -24 to -36 dBFS; between 54 and 56 s it jumps to 130.8 Hz. (2) Note 43 held 30 s, then noteOn(36): within the first second the old sub at 49.0 Hz is gone and the new one at 32.7 Hz is at -28.2 dBFS, while the new voice's getCurrentLevel() is 0.0000 (first second) and 0.0039 at 7 s against 0.08-0.12 of the held voice; it reaches the held voice's level only after 12 s.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h, runPreRenderControlStep(). (a) Select by audible level: first find loudest = max of voices_[v].getCurrentLevel() over the slots that are not Idle. A slot may become the sub's voice when its level >= 0.10 * loudest (-20 dB). The slot that owns the sub now keeps it until its level has been < 0.05 * loudest (-26 dB) for 1 s (count control ticks, kControlChunkSamples / fs each) or it goes Idle. Take the lowest frequency among the eligible slots. If loudest is 0 or no slot is eligible, use the lowest slot that is not Idle as today (first note after silence; the tracking gain is 0 there). Keep the owner slot and its counter as members, cleared where lastSubFundamentalHz_ is cleared. (b) Glide: keep lastSubFundamentalHz_ as the target and add a member subGlideLog2_. On each control tick move it toward log2(target) with a one-pole of 150 ms, call sub_.setFundamentalHz(std::exp2(subGlideLog2_)) until it is within 1e-4 octave, then write the exact target once and stop writing. Snap without a glide when no voice was sounding before. Keep the FR-051 rule that the value is held when no voice sounds. Add no allocation. Do not change SubharmonicEngine::setFundamentalHz, its own tests expect an immediate write.

**Failing test.** TEST_CASE("VoragoEngine_SubFollowsTheAudibleVoice", "[systems][vorago][long]") in dsp/tests/unit/systems/vorago_engine_test.cpp, same set-up as VoragoEngine_HeldSubFundamental in that file (8 kHz, atmosCaptureSeconds 1, applyFastAttack, ghost peak 0, polyphony 2). Then setEnvelopeReleaseMs(45000). Arm 1: noteOn 36 and 48, render 5 s, noteOff(36), render 64-sample chunks; once getVoice(slot of 36).getCurrentLevel() has been below 0.05 of the other voice for 2 s, subharmonic().getFundamentalHz() must be within 0.5 Hz of 130.81 (today it stays 65.41 until the slot goes Idle). Arm 2: default slow attack, hold 43 for 30 s, noteOn 36: while the new voice's level is below 0.05 of the held voice, getFundamentalHz() must stay within 0.5 Hz of 98.0 (today it is 65.41 on the next control tick). Arm 3: on the change the value must pass through at least 20 distinct values between start and target, each step at most 0.05 octave.

**Verification.** Round 1, confirmed: vorago_engine.h:1744-1754 takes the lowest frequency over every slot the allocator does not report Idle, with no level test, and :1809-1812 writes it at once; SubharmonicEngine::setFundamentalHz (subharmonic_engine.h:616-636) only rewrites the phase increments, so the change is phase-continuous but has no glide. A Releasing slot goes Idle only when isFinished() holds (vorago_engine.h:1835-1836), which needs 10 s below the silence threshold on top of the release (vorago_voice.h:301, :1049-1050, :2640), and the default release is 45 s (vorago_voice.h:343, envelope_params.h:65). The audit's own probe shows it independently: audit_accuracy-D4-sub-default.csv has the sub 700 cents under the lowest note still heard for 10.3 to 12.0 s after the released voice fell below -60 dBFS at releases of 0.2 to 8 s, and D2-sub-chord.csv shows the switch at 14.5 s after note-off for a 5 s release and a one-period pitch jump; I did not re-run the hunter's own 55 s default-release figure, but it follows from the same two constants. The sub is not masked: with the default patch it sits 4 dB (note 36) and 1 dB (note 48) below the drone in flat rms (D4), and its gain follows the sum bus, not the voice it takes its pitch from. FR-051 (specs/vorago-phase10-voice-engine/spec.md:1083-1086) asks for the lowest SOUNDING voice and only documents holding the value when no voice sounds, so an inaudible voice owning the sub is not a ruled decision; the missing glide alone would be minor, and an octave pair is harmonically harmless, but any other interval gives a wrong bass root on an ordinary chord change.

#### VOR-023 — Releasing a key during the attack makes the note jump louder (up to 60 dB) instead of fading

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1039-1042, 2690-2701`

**Problem.** In Standard mode stage 0 of the envelope runs linear (output u) and the voice bends it to u^4 (shapeAttack), but only while the envelope state is Running in stage 0. noteOff() calls mse_.gate(false); the release then starts from the envelope's own output, which is the unbent u. The applied gain steps from u^4 to u in one sample.

**Consequence.** With the default 20 s attack every note released before the attack ends gets a sudden swell: a key tapped for 2 s is silent while held and becomes audible after the release, and a key released at 10 s jumps by 18 dB and then rings with a 45 s release. A short or wrong key press gives a loud unwanted tail.

**Evidence.** Code: 'float e = mse_.process(); if (mse_.getCurrentStage() == 0 && mse_.getState() == MultiStageEnvState::Running) { e = shapeAttack(e); }' and noteOff: 'cloud_.noteOff(); mse_.gate(false);'. Measured on VoragoVoice, 48 kHz, default patch, 65.4 Hz, velocity 1: getEnvelopeOutput() in the sample before / after noteOff: at 2 s 0.00010 -> 0.09997 (+60 dB), at 5 s 0.00391 -> 0.24993 (+36 dB), at 10 s 0.0625 -> 0.4999 (+18 dB), at 15 s 0.316 -> 0.750 (+7.5 dB). Voice RMS, last second before the release -> second second after it: 2 s: -110.4 -> -28.3 dB, 5 s: -63.7 -> -28.2 dB, 10 s: -45.0 -> -26.1 dB.

**Suggested fix.** (1) dsp/include/krate/dsp/processors/multi_stage_envelope.h: append a public method 'void overrideOutput(float level) noexcept' that, for a finite level, sets output_ = std::clamp(level, 0, 1) and nothing else (comment: for an owner that reshapes a stage). (2) dsp/include/krate/dsp/systems/vorago_voice.h, noteOff(), before mse_.gate(false): 'if (envMode_ == EnvelopeMode::Standard && mse_.getState() == MultiStageEnvState::Running && mse_.getCurrentStage() == 0) { mse_.overrideOutput(shapeAttack(mse_.getOutput())); }'. shapeAttack reads getStageProgress(), which still holds the last rendered sample's value, so the release starts exactly at the gain last applied. Tried in a scratch copy: the step at 5, 10 and 15 s is 0.0 dB, and the 2 s note stays below -100 dB.

**Failing test.** TEST_CASE("VoragoVoice_NoteOffInAttackStartsFromTheShapedLevel", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: prepare at 48 kHz, setEnvelopeStageTimeMs(0, 2000), noteOn(65.4f, 1.0f); for each release time 0.2, 0.5, 1.0 and 1.5 s (a fresh voice each): render up to it in 64-sample blocks, read before = getEnvelopeOutput(), noteOff(), render one 64-sample block while tracking the largest getEnvelopeOutput(). Require after <= before * 1.001f + 1e-6f and after >= before * 0.98f - 1e-4f. Today after/before is 1000, 64, 8 and 2.4.

**Verification.** Round 1, confirmed: vorago_voice.h:2693-2696 applies u^4 (shapeAttack, :2068) only while the envelope is Running in stage 0, but noteOff (:1039-1042) calls mse_.gate(false), and enterRelease (multi_stage_envelope.h:450) leaves output_ at the linear u, so processReleasing (:365) decays from the unshaped value with no guard in the voice or in VoragoEngine::noteOff (vorago_engine.h:722). Ruling B-10 (specs/vorago-phase13c-capability-audibility/spec.md:993) decides the u^4 attack only and does not mention release; the shapeAttack comment claims continuity at u = 0 and u = 1 only. My own probe at 48 kHz on the default voice gives an envelope step of +60.0 / +36.1 / +18.1 / +7.5 dB for a release at 2 / 5 / 10 / 15 s, and the same steps at the same fractions of a 4 s attack. At the VoragoEngine output (note 36, velocity 127) the RMS before the release, then 5 to 6 s after it, goes from -115 to -40 dB (2 s) and from -71 to -35 dB (5 s), but only from -36 to -29 dB at 10 s and about 1 dB at 15 s, so the 18 dB at 10 s is the envelope gain and not the output level. Any short key press on the default patch is silent while held and swells after the release, which is audible in common use; Growth mode is not affected because it applies no shaping.

#### VOR-024 — Velocity does nothing: velocities 13 to 127 play at the same level

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2686, 2697`

**Problem.** Velocity is only a gain on the excitation, in front of the two bodies. Each ContinuousBody has an input AGC that is on by default (gain 0.25 / input RMS, limited to 0.05 - 4.0), and Vorago never switches it off or accounts for it. At Body Mix 100 % (the default) nothing bypasses the bodies, so the AGC undoes the velocity. Below about velocity 13 the AGC runs out of range and the level falls off a cliff.

**Consequence.** A player gets no dynamics at all from the keyboard on the default patch and on every preset with Body Mix 100 %. Very soft notes drop out abruptly. No spec or comment states that velocity is meant to be ignored; the code computes and applies it.

**Evidence.** Code: 'const float g = velocity_ * e; excL_[s] *= g;' before the bodies; continuous_body.h:4349-4353 'rmsGain_ = agcEnabled_ ? std::clamp(kTargetInputRms / std::max(inputRms_, kRmsFloor), kMinRmsGain, kMaxRmsGain) : 1.0f;'. No call to setInputAgcEnabled in vorago_voice.h. Measured, VoragoVoice at 48 kHz, defaults with 5 ms stages, 65.4 Hz, RMS of seconds 20-40: velocity 1.00: -15.3 dB, 0.50: -15.3 dB, 0.25: -15.3 dB, 0.10: -15.4 dB, 0.03: -44.1 dB.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h: make velocity a gain on the voice's output, behind the bodies. In renderOneChunk() step 5 drop the factor velocity_ from the gain that multiplies excL_/excR_ in both loops (Standard and Growth), and keep envOutput_ = velocity_ * (the applied envelope) so getEnvelopeOutput() and its tests stay valid. In step 8 multiply carryL_[s] and carryR_[s] by velocityGain_.process(), a new LinearRamp member configured next to blend_ in prepare() with kBlendRampMs, so a retrigger with another velocity glides. In noteOn(): snapTo(velocity_) when mse_ is Idle and isFinished(), otherwise setTarget(velocity_). In clearRunState(): snapTo(1.0f). Steps 9 (fade tail) and 10 (level detector) stay after it, so steal and retirement see the real level. Presets played at velocity 100 get 2.1 dB quieter: compare the preset loudness test, and tell the user that the factory levels move.

**Failing test.** TEST_CASE("VoragoVoice_VelocityReachesTheOutput", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: for velocity 1.0, 0.5, 0.25 and 0.1 a fresh voice (same seed, 48 kHz, stages 0-3 at 5 ms, default Body Mix), noteOn(65.4f, velocity), skip 10 s, measure the RMS of the next 10 s. Require each level relative to velocity 1.0 to be 20*log10(velocity) within 1.5 dB. Today all four are within 0.1 dB of each other.

**Verification.** Round 1, confirmed: Traced: the processor passes velocity through to VoragoVoice::noteOn (processor.cpp:950, vorago_engine.h:1961-1983, vorago_voice.h:1016), and its only audio use is the gain on excL_/excR_ in step 5 (vorago_voice.h:2686, :2697), ahead of both bodies; ContinuousBody then sets rmsGain_ = clamp(0.25 / inputRms, 0.05, 4) (continuous_body.h:4349-4353) and multiplies it into the drive (:3866), the AGC is on by default (:184), and no Vorago code calls setInputAgcEnabled. Body Mix defaults to 1.00 (body_params.h:41), so no dry path carries the velocity. The stored probe audit_accuracy-F7-velocity.csv agrees: velocity 1 against 0.3 gives 0.063 dB on the default patch and 0.001 dB on the neutral patch at mix 1, against 10.48 dB at mix 0 (law 10.46) and 4.17 dB at mix 0.5; the single-voice figures down to velocity 0.03 in the finding have no stored probe, but the cliff fits the AGC's 4.0 limit. I found no spec or comment that rules velocity out; phase 11 only notes that velocity 127 changes nothing in a limiter test (spec.md:802). The title overstates it slightly, since presets with Body Mix 0.30 to 0.60 (e.g. tools/vorago_preset_defs.h:454, :490, :681, :1654) keep part of the range, but the default patch and the many presets at 1.0 have no dynamics.

#### VOR-026 — Growth mode swells only on the first note of each voice; later notes start at full level at once

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1025-1031`

**Problem.** noteOn() calls growth_.trigger(), which only acts while the GrowthEnvelope is Idle. After one full rise its phase is Complete for good; only a reset() brings it back to Idle. Nothing resets it between notes: when a voice retires the engine calls allocator_.voiceFinished() only, and its next NoteOn is a plain voices_[i].noteOn(). Growth mode also sets all stage times to 0 ms, so the next note has no attack of any kind. A note released before the rise ended leaves growth_ Rising, and the next note continues the old curve.

**Consequence.** In Growth mode, which the factory preset Growth Ring uses (a one minute swell), the swell is heard once per voice. After that each note comes in at full level within a few samples. Whether a note swells depends on which voice it gets.

**Evidence.** Code: 'if (envMode_ == EnvelopeMode::Growth) { growth_.trigger(); // no-op while Rising }' and growth_envelope.h: 'void trigger() noexcept { if (phase_ == Phase::Idle) { phase_ = Phase::Rising; elapsed_ = 0.0; } }'. vorago_engine.h:1835 retires with 'allocator_.voiceFinished(v)' and no reset. Measured, growth 20 s, release 0.5 s, second note after isFinished() and 5 s of advanceLifeOnly: getEnvelopeOutput() at 0.02 / 1 / 5 / 10 / 20 s: note 1: 0.0000 / 0.0037 / 0.0595 / 0.4246 / 0.8500; note 2: 0.8500 at every point.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, noteOn(): inside the existing branch 'if (mse_.getState() == MultiStageEnvState::Idle)' add growth_.reset(); before growth_.trigger() runs. GrowthEnvelope::reset() keeps the duration and sets the value to 0; the stage envelope is 0 at that moment, so nothing steps. A retrigger while the envelope still runs or releases keeps the running curve, as today. Tried in a scratch copy: note 2 then reads exactly the values of note 1.

**Failing test.** TEST_CASE("VoragoVoice_GrowthSwellsOnEveryNote", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: 8 kHz, setEnvelopeMode(Growth), setGrowthDurationSeconds(4), setEnvelopeReleaseMs(100). Note 1: noteOn, record getEnvelopeOutput() after 0.02, 1, 2, 3 and 5 s, noteOff, render until the envelope state is Idle plus 1 s. Note 2: the same. Require every reading of note 2 to equal note 1 within 1e-4. Repeat with note 1 released after 2 s (before the rise ends). Today note 2 reads 0.85 at 0.02 s, note 1 about 0.

**Verification.** Round 1, confirmed: VoragoVoice::noteOn (vorago_voice.h:1029-1031) only calls growth_.trigger(), which acts in Phase::Idle alone (growth_envelope.h:175-180), and the only growth_.reset() in the voice is in clearRunState (vorago_voice.h:1969), reached by reset / resetForRecovery / resetForSteal / silence. Normal retirement calls allocator_.voiceFinished(v) only (vorago_engine.h:1832-1837), and a NoteOn on a retired slot takes the plain voices_[i].noteOn branch in dispatch(); only steals, orphan tails and recovery clear the voice, so whether a note swells does depend on the slot's history. Since setEnvelopeMode zeroes every pre-sustain stage in Growth mode, a Complete growth_ leaves velocity * 1.0 * 0.85 from the first samples (vorago_voice.h:2682-2690); the finding's note 1 readings fit the logistic curve (1 s of 20 s gives 0.0037). The no-op after completion is documented for the component and the voice comment covers only 'while Rising'; the Phase 10 FR-014 text and the Growth Ring description ('takes a full minute to open', vorago_preset_defs.h) do not sanction a swell heard once per voice. The same jump hits a same-note re-press once the stage envelope is Idle but the tail still rings; it is limited to Growth mode, but there it defeats the mode's whole purpose.

### Medium

#### VOR-003 — A Richness or Density move of two partials cuts sounding children off in milliseconds

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2556-2568`

**Problem.** updateSpectrumTarget() sets the bloom capacity to the cloud's active partial count every chunk, and the child region is the last 6 slots below the capacity. The children keep their slot numbers. When the count rises, the region moves up and a child whose slot is now below reserveBase() is no longer written, its slot becomes a parent partial again; when the count falls, a child above the new capacity is not written either. The comment of setCapacity says a live child is 'not killed'; its table entry lives on, but its sound stops. It comes back at full level when the count returns.

**Consequence.** At the default Richness 0.70 (18 partials), moving to 0.72 silences the two children in slots 12 and 13, and a move to 0.79 silences all six. Automation or a slow Density move makes long bloom tones cut off and pop back instead of their 45 s and 180 s fades. The child of partial 1 is the loudest partial of the voice, so the rest jumps up by 3.7 dB within the 20 ms of the normalizer.

**Evidence.** `if (capacity != bloom_.capacity()) { bloom_.setCapacity(capacity); }` and in BloomEngine::applyOutput `if (s < base || s >= capacity_) { continue; // FR-055 LEGACY child: never written }`. Measured (seed 3, 110 Hz, 6 children): Richness 0.70 -> 0.72, 0.2 s later: slot 12 goes from 0.519 at 318 Hz to 0.0044 at 2758 Hz, partial 1 from 0.346 to 0.530. Richness 0.70 -> 0.67: slots 16 and 17 go from 0.132 and 0.218 to 0. Back at 0.70 slot 12 is again at 0.519.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h: do not move the child region while a child lives. (1) In updateSpectrumTarget() call bloom_.setCapacity() only when bloom_.getLiveChildCount() == 0. (2) When children live and userCount > capacity, write the natural law exp2(-p * log2N[i]) with ratio i + 1 into [capacity, userCount) and pass count = userCount. (3) The cloud must keep the child slots active: while children live, write cloud_.setRichness(max(user, kCloudRichnessFloor, richness that gives the frozen capacity)), and go back to max(user, floor) at the first chunk without children. userCount < active then already engages the target, and the existing loop gives silent parents above the user's count, as it does below the floor today. Do it in one private helper that setRichness() and updateSpectrumTarget() both call.

**Failing test.** TEST_CASE("VoragoVoice_RichnessMoveKeepsLiveBloomChildren", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: default voice with setMutation(0), 6 live children in Hold (spawn rate 0.05 Hz, fades shortened through mutableBloom). For Richness 0.72, 0.79, 0.83, 0.67 and 0.55 in turn: render 0.2 s and assert for every live child that cloud().getPartialFrequencyHz(slot) is unchanged within 1 cent and that its unmutated amplitude relative to partial 0 is within 1 dB of the value before the move. Today slot 12 falls by 45 dB at 0.72.

**Verification.** Round 1, confirmed: vorago_voice.h:2556-2561 sets the bloom capacity to the cloud's active count every chunk, and bloom_engine.h:1581-1583 skips any child outside [reserveBase, capacity), while its slot gets the parent law again (vorago_voice.h:2579-2587); Density also reaches it through CloudRichness 0.70 -> 0.98 (vorago_macro_matrix.h:365-370). Phase 7 FR-055 rules only the shrink case ('temporarily inaudible'); nobody ruled the growth case, where the region moves up past live children. My own VoragoVoice render (seed 3, 110 Hz, 6 children, 160 s, spawn rate 0.05 Hz) reproduces it: Richness 0.70 -> 0.72 takes slot 13 from 0.436 at 336 Hz to 0.003 at 3139 Hz, 0.79 removes all six, 0.67 zeroes slots 16 and 17, and partial 1 goes 0.290 -> 0.375 (0.72) and 0.662 (0.79). Severity is lowered because of the output: at the default Body Mix 1.0 the children sit 32 dB or more below the fundamental, so the default patch mostly hears the fundamental rise by about 1 to 4 dB, inside its own second-to-second movement. With the body out of the path (Body Mix 0) the 336 Hz child, 2 to 7 dB below the fundamental, drops by about 47 to 50 dB within the first second, so the cut is plain with a low Body Mix (several factory presets use 0.35 to 0.60, tools/vorago_preset_defs.h:454, 490, 681, 856, 1133; not rendered here) and only when Richness or Density is moved while children live.

#### VOR-004 — Space Breath sweeps the cavern over 2.9 octaves of size every 20 s: the reverb glides in pitch and the decay collapses

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:643-648`

**Problem.** setBreath forwards the 0..1 control 1:1 as sizeBreathDepth. The engine ADDS depth * breath (+-1, 0.05 Hz) to Size before the exponential law S = 0.25 * 2^(4v). At the shipped defaults (Size 0.5 -> engine 0.775, Breath 0.5) the combined size runs from 0.275 to the clamp at 1.0, so all delay lines change length by a factor 7.5 and back every 20 s. kCavernSizeFloor = 0.55 ("the cavern is never small") is applied before the breath, so the breath takes the room far below it.

**Consequence.** At the default patch a held A2 (110 Hz) comes back from the cavern out of tune for about half of each 20 s cycle, by several semitones, and the tail glides after release. In the small phase the lines are so short that the loop losses per second multiply: Decay 60 s gives about 11 s at 110 to 250 Hz. Factory presets with Breath 0.70 to 0.80 move further.

**Evidence.** cavern_verb.h:646 `engine_.setSizeBreathDepth(ctlBreath_);`, aether_reverb.h:3338 `sizeCombined_ = std::clamp(sizeSm_.getCurrentValue() + breath, 0.0f, 1.0f);`. Probe linked to the release DSP library, 48 kHz, defaults, 110 Hz sine, early level 0: breath 0.5 -> longest line 2725..20369 samples (ratio 7.48), slope up to 0.184 samples per sample (about 292 cents in ONE pass, it adds up per pass); only 5.8 % of the late energy lies within 50 cents of the note at t = 35 s (centroid +459 cents) and 6.3 % at t = 55 s; breath 0 -> 90 to 94 % at every time. Noise-burst T60, Darkness 0.8, dampers 0: Decay 60 s, breath 0.5 -> 110 Hz 11.3 s, 250 Hz 11.3 s, 500 Hz 14.8 s; breath 0 -> 24.1, 30.8, 45.7 s; breath 0.05 -> 20.6, 23.8, 46.1 s.

**Suggested fix.** cavern_verb.h: add `static constexpr float kCavernSizeBreathMax = 0.10f;` next to kCavernSizeFloor and in CavernVerb::setBreath call `engine_.setSizeBreathDepth(ctlBreath_ * kCavernSizeBreathMax);`. Leave `engine_.setDimensionalityTideDepth(ctlBreath_)` as it is (the matrix morph does not change pitch). The default 0.5 then gives depth 0.05: line lengths move +-15 %, slope about 0.012. Measured at depth 0.10 (the new maximum): ratio 1.74, slope 0.024 (41 cents). Do not touch aether_reverb.h (Seraphis uses it). The value 0.10 changes the sound of every preset, so ask the user to confirm it by ear. Re-run the cavern_verb tests: CavernVerb_BreathDualTarget clause (i) needs motion at breath 1, which stays.

**Failing test.** TEST_CASE("CavernVerb_BreathKeepsThePitch", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_test.cpp: makeDefaultCavern at 48 kHz (Breath 0.5), skip 1 s, then process 40 s of silence one 64-sample chunk per call and read getEffectiveDelayLengthSamples(7) after each call. REQUIRE max |delta| / 64 <= 0.02 (today 0.184) and max length / min length <= 1.4 (today 7.48), and max / min > 1.05 so that the breath still moves. Repeat with setBreath(1): slope <= 0.05 (today 0.414), ratio <= 2.0 (today 16.0).

**Verification.** Round 1, confirmed: The mechanism is real: cavern_verb.h:646 forwards Breath 1:1, aether_reverb.h:3337-3339 adds depth * breath to Size before S = 0.25 * 2^(4v), and processor.cpp:878 pushes the 0.50 default. My own probe (release library, 48 kHz, 110 Hz sine) gives the longest line 2723..20349 samples (ratio 7.47) and slope 0.184, and with early level 0 only 5 to 9 % of the energy within 50 cents in the moving phases (93 to 95 % at breath 0). The stated consequence at the default patch is overstated, because that reading needs early level 0: at the shipped early level 0.80 (cavern_verb.h:259) 93 to 100 % of the wet output stays within 50 cents (99 % at breath 0), so the gliding part sits about 11 to 14 dB under the in-tune early field. The late tail alone does glide by hundreds of cents up to more than an octave after a 200 ms stop, but the default release is 45 s (envelope_params.h:65), so the in-tune early field should cover it in the plugin; I did not render that through the processor, nor re-measure the T60 figures. The spec chose a size breath (phase 9 FR-017, 'moderate' tide; cavern_verb.h:390 documents 11.73 samples per chunk) but never considers the pitch effect, so it is not a ruled decision; note that the proposed maximum depth 0.10 still moved the bare late tail by 180 to 440 cents at 1 to 3 s after the stop in most phases.

#### VOR-007 — Ghost Event Triggers fires one grain and never again while the colony is on, and never fires at Ghost Peak Level below 0.30

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:1787-1795`

**Problem.** The trigger latch watches ghostPeak_ * ghost, where ghost = max(colony lane, scheduler lane) over the voices, and re-arms only at or below kGhostTriggerFall = 0.05 * 0.60 = 0.03. The colony's Ghost lane never gets near 0 at a normal Ecosystem Depth, so after the first rise the latch stays high for good. The rise threshold is also fixed at 0.5 * kGhostBurstPeak = 0.30 although ghostPeak_ is a user parameter (1400), so with Ghost Peak Level under 0.30 no event can reach it.

**Consequence.** Parameter 1403 does nothing beyond one grain at the start. Both factory presets that switch it on, Choir of Absence and Haunted Colony (Ecosystem Depth 1.0, peak 1.0), never get their event grains.

**Evidence.** if (!ghostTriggerHigh_ && gated >= kGhostTriggerRise) { ... triggerGrain(); } else if (ghostTriggerHigh_ && gated <= kGhostTriggerFall). Engine render, seed 1, one held note, 10 min, triggers on: Ecosystem Depth 0, peak 0.6, event rate 10: 28 ghost events, 25 latch rises. Ecosystem Depth 0.85, same settings: 28 events, 1 rise, ghost request never below 0.422. Depth 1.0, peak 1.0, rate 2 (the Choir of Absence values): 7 events, 1 rise. Depth 0, peak 0.25, rate 10: 28 events, 0 rises.

**Suggested fix.** Latch on the scheduler lane alone, independent of the peak level. vorago_voice.h: add float ghostSchedLane_ = 0.0f with a getter getGhostSchedLane(), write ghostSchedLane_ = lanes.sched[kGhost][0] in applyIdentityLanes beside ghostEcoLane_, clear it in clearRunState. vorago_engine.h, runPreRenderControlStep: take the maximum of getGhostSchedLane() over the rendering voices as ghostSched; replace the gated comparison by ghostPeak_ > 0.0f && ghostSched >= 0.5f for the rise and ghostSched <= 0.05f for the re-arm. At Ecosystem Depth 0 and peak 0.60 this is the same predicate as today, so the existing ghost-extension tests keep their meaning.

**Failing test.** TEST_CASE "VoragoEngine_GhostTriggersRearmWithColonyOn" in dsp/tests/unit/systems/vorago_ghost_ext_test.cpp, tags [vorago][ghost]: engine at 48 kHz, seed 1, polyphony 1, setGhostPeakLevel(0.6f), setGhostEventTriggers(true), every voice at setEcosystemDepth(0.85f) and setEventRateScale(10.0f) through the file's existing const_cast route, one held note, 4 minutes. Count the rising edges of isGhostTriggerLatchHigh() and the scheduler events whose getActiveTarget() is GhostBurst and whose getActiveDepth() >= 0.55. Assert at least 2 such events exist and rises >= that count minus 1 (two schedulers can overlap). A second section repeats it with Ghost Peak Level 0.25 and Ecosystem Depth 0. Today the first section reads 1 rise and the second 0.

**Also reported as.** engine-ghosts: Ghost Event Triggers does nothing in the two presets that switch it on: no triggered grain is born in four minutes. The trigger latch watches ghostPeak_ * ghost, where ghost = max(ecosystem lane, scheduler lane). It fires on a crossing of 0.30 and re-arms only at or below 0.03. In a patch with Ecosystem Depth up, the ecosystem lane alone holds the value far above 0.03, so the latch goes high in the first control steps and never re-arms; the scheduler's ghost events ride on top and are never seen. The single trigger comes at note start, when the capture ring is still empty, so tryBirthGrain refuses it (skipRingCold_) and the request is used up. Fix proposed there: Trigger on the event itself, not on the summed level. vorago_voice.h: in applyIdentityLanes() next to ghostEcoLane_ store ghostSchedLane_ = lanes.sched[kGhost][0] (clear it in clearRunState next to ghostEcoLane_) and add getGhostSchedLane(). vorago_engine.h runPreRenderControlStep(): take the maximum of getGhostSchedLane() over the rendering voices and run the same latch on that value with rise 0.5 and fall 0.05; call triggerGrain() on the rise only while ghostPeak_ > 0. The scheduler lane returns to 0 between events, so the latch re-arms. Leave the setLevel and density writes as they are. PRESET-IMPACT: the two presets gain grains; re-measure their level.; engine-ghosts: Ghost Event Triggers On is dead whenever Ghost Peak Level is under 30 %. kGhostTriggerRise is an absolute 0.30 compared with ghostPeak_ * ghost, and ghost is at most 1. With Ghost Peak Level under 0.30 the product can never reach the threshold. The constant was sized for the old default peak of 0.60; the default is now 0, and most factory presets that use ghosts sit between 0.05 and 0.25, because the tap carries +21 dB of makeup. Fix proposed there: vorago_engine.h runPreRenderControlStep(): compare the request before it is scaled by ghostPeak_ (rise 0.5, fall 0.05) and require only ghostPeak_ > 0. This is the same edit as the finding about the two presets with triggers on.

**Verification.** Round 1, confirmed: vorago_engine.h:1787-1795 latches on ghostPeak_ * max(eco lane, scheduler lane) (vorago_voice.h:2326) with fixed thresholds 0.30 / 0.03 (vorago_engine.h:300-301), and the FR-031 comment claims the hysteresis band copes with the continuous ecosystem term, which it does not: the only test that counts triggers sets Ecosystem Depth 0 (vorago_ghost_ext_test.cpp:289). My own engine render (16 kHz, one note, seed 1, 10 min) gave 13 rises at depth 0 / peak 0.6 / rate 10, but 1 rise at the default depth 0.85 (request never below 0.403), 1 rise even at depth 0.15 / peak 1.0 (minimum 0.071), and at the Choir of Absence values (depth 1, peak 1, rate 2) 1 rise at 0.00 s with no triggered grain born (ring cold); a 4 min render at depth 0 / peak 0.25 / rate 10 gave 0 rises over about 5 events. So parameter 1403 is dead at the default Ecosystem Depth and in both presets that switch it on (vorago_preset_defs.h:675, 1227), and the peak below 0.30 clause also holds. Medium, not high: the switch is off by default, a triggered grain is an ordinary grain (phase 10a FR-021), and those presets already get about 700 density grains in 10 min against the 7 events the finding counts, so the missing sound is about 1 % of the grains.

#### VOR-008 — Noise slot Type menus stay live but do nothing on every model except Direct (3 of 4 slots by default)

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:244-273`

**Problem.** All four 'Slot N Type' menus are always enabled, but NoiseOrganism::effectiveNoiseType pins the type for FilteredWind (Brown), GranularDust (Velvet) and MetallicHiss (Blue/Violet); only a Direct slot uses the requested type. Default models are {1,2,0,3}, so only slot 3's menu acts.

**Consequence.** In the default patch a user picks White, Radio Static etc. for slot 1, 2 or 4 and hears no change; nothing says why.

**Evidence.** noise_organism.h:1228-1243 'case FilteredWind: return NoiseType::Brown; case GranularDust: return NoiseType::Velvet; case MetallicHiss: return hissViolet ? NoiseType::Violet : NoiseType::Blue; ... return requested'; noise_params.h 'kDefaultModel{1, 2, 0, 3}'; a grep of vorago_voice.h / vorago_engine.h finds no setDustCarrierColor call.

**Suggested fix.** controller.cpp, editor_views.h, panel_sub_controller.cpp: keep per-window ViewSlots for the four Type COptionMenus (tags 320-323, captured in verifyView), observe the four model parameters (310-313) the way the anchor parameter is observed (addDependent at firstOpen, removed at lastClose), and in every window make a menu inert (setMouseEnabled(false), lower alpha, tooltip 'Type applies to the Direct model only') while its slot's model index is not 0; also apply on window open. Interaction to keep: no parameter write or performEdit; the stored type survives and applies again on Direct; host automation and preset loads update all open windows; no raw view pointers (editor-window lint).

**Failing test.** TEST_CASE 'Vorago_NoiseTypeMenuInertUnlessDirect', plugins/vorago/tests/unit/controller/noise_type_inert_test.cpp (add to vorago_tests): open the editor headless; with default models assert the Type menus of slots 0, 1 and 3 are mouse-disabled and slot 2 enabled; set kNoiseSlot0ModelId to Direct and assert slot 0's menu becomes enabled with its value unchanged.

**Also reported as.** macros-parameters: Noise Type menus do nothing on a slot whose model is not Direct (3 of 4 slots by default). effectiveNoiseType ignores the requested type for FilteredWind (Brown), GranularDust (Velvet) and MetallicHiss (Blue/Violet). The plugin defaults are FilteredWind, GranularDust, Direct, MetallicHiss, and the editor shows an enabled 'Noise slot N colour type' menu for all four with no hint and no dimming. Fix proposed there: plugins/vorago/src/controller (EditorViews, per window) and resources/editor.uidesc: dim and disable each slot's Type menu while its Model is not Direct, and say 'Direct model only' in the tooltip.; noise: The Type menu does nothing unless the slot's model is Direct. Filtered Wind, Granular Dust and Metallic Hiss ignore the chosen type, and the controller has no code that disables the Type menu for them. Fix proposed there: Vorago controller: grey out a slot's Type menu in every editor window while its model is not Direct.

**Verification.** Round 1, confirmed: Traced: VoragoEngine::applyVoiceParams (vorago_engine.h:904-906) forwards model and type to NoiseOrganism, where effectiveNoiseType (noise_organism.h:1228-1243) pins Brown / Velvet / Blue-Violet for the three composed models, and requestSourceState (:1728-1745) then returns early and only remembers the requested type. The plugin defaults are models {1, 2, 0, 3} (noise_params.h:101), so only slot 3's Type menu is audible in the default patch; the four menus at editor.uidesc:242, 252, 262 and 272 are plain enabled COptionMenus with the tooltip 'Noise slot N colour type', and neither the controller nor the UI code touches them (no kNoise or setMouseEnabled hit); the manual template does not mention the limit either. The DSP side is deliberate and documented (specs/vorago-phase12-parameters/spec.md:1000-1001: 'on other models it is stored and persisted but inaudible until the model changes'), but that note does not rule on the display, while the sibling Gravity / anchor-mode inertness was surfaced in Phase 13 (controller.cpp:413-425). The audio is right and no value is lost: this is a silent UI trap, not an audible or host-visible defect, so medium rather than high. The fix should weigh the Phase 13 ruling for Gravity (FR-080: label and tooltip only, no dimming or mouse-enable change) before it disables the menus.

#### VOR-009 — With all voices held, every new note steals the previous new note: of a new chord only the last key sounds

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** engine-ghosts | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:782-819`

**Problem.** selectStealVictim pass 2 takes the Active voice with the lowest getCurrentLevel(). Vorago's default attack is 20 s, so a note that was just struck has a level near 0 and is always the quietest Active voice. The next note therefore steals the note struck just before it, not the oldest or the quietest settled one. The rule only works when a Releasing voice exists (passes 0 and 1); with keys or the sustain pedal held there is none.

**Consequence.** Default patch, polyphony 4, four notes held, then a chord of three added: one old note and the first two new notes disappear while their keys are still down; only the last chord note remains. A strummed chord of six keys keeps notes 1 to 3 and note 6. The lost notes never come back, because nothing re-allocates a held key.

**Evidence.** Code: `const bool better = !found || level < bestLevel || (level == bestLevel && serials[i] < serials[victim]);`. Measured on the real Processor, default patch, 48 kHz: 36/43/48/55 held for 25 s, then 60, 64, 67 struck 100 ms apart: slot 1 goes n43 -> n60 -> n64 -> n67, lastStolen = 1 three times, and two seconds later the pool is 36, 67, 48, 55. Strum of 36 43 48 55 60 64 at 150 ms: the pool ends as 36, 43, 48, 64 (slot 3 stolen twice).

**Suggested fix.** vorago_engine.h: protect voices that are still rising. Add to VoragoVoice a const getter isRising() (Standard mode: mse_.getState() == MultiStageEnvState::Running && mse_.getCurrentStage() == 0; Growth mode: the growth envelope has not reached its end). Give selectStealVictim a fourth span `std::span<const std::uint8_t> rising`, filled in freeChosenVictimSlot(). Split pass 2: first Active voices that are not rising, lowest level, tie to the lower serial (as today); only if none exists, Active rising voices by the LOWEST SERIAL (oldest allocation), never by level. Passes 0 and 1 stay. Update the victim table of VoragoEngine_StealPolicy for the new argument; its existing rows keep their expected victims with rising = false. The roadmap rule 'quietest steal' stays true for settled voices; the protection of rising voices is an addition the user should confirm.

**Failing test.** TEST_CASE("VoragoEngine_StealKeepsNewChord", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: default envelope, setPolyphony(4); noteOn 36, 43, 48, 55; render 25 s; noteOn 60, 64, 67 with 100 ms rendered after each. Record getLastStolenVoiceIndex() after each of the three: assert the three indices are pairwise different and that the slots that took 60, 64 and 67 each still have the getVoiceAllocationSerial() recorded at their note-on. Today all three indices are the same.

**Verification.** Round 1, confirmed: Traced: noteOn (vorago_engine.h:706-710) calls freeChosenVictimSlot, which feeds getCurrentLevel() to selectStealVictim; with no Releasing voice, pass 2 (:793-819) takes the lowest level, and a stolen slot restarts at level_ = 0 (vorago_voice.h:2001) under a 20 s attack (:341), so it is the next victim again. Reproduced with my own engine harness (defaults, 48 kHz, polyphony 4, 36/43/48/55 held 25 s, then 60, 64, 67): lastStolen = 3, 3, 3 with the new notes 100 ms apart, 3 s apart and with no render between them, and only 67 survives; a 150 ms strum of six keys ends as 36, 43, 48, 64 (the finding's run hit slot 1, the slot differs, the mechanism does not). Quietest-steal is a documented rule (specs/vorago-phase10-voice-engine/spec.md FR-044, SC-012), but neither the spec nor the header comment considers a voice that is still rising, and the wired test (vorago_engine_test.cpp, VoragoEngine_StealPolicy) only shows successive steals taking different slots because nothing has rendered and all levels tie at 0. Medium, not high: it needs more keys or pedalled notes held than the polyphony (default 4) on an instrument meant for one or two held notes, released voices are always taken first (passes 0 and 1), and some held note must be lost anyway; the defect is which one. The fix changes a specified rule, so the user should confirm it.

#### VOR-011 — Filtered Wind is a 70 / 140 Hz hum that gets quieter when its band moves up, the reverse of the published wind model

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** lit-noise-resonance | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:2055-2063`

**Problem.** The published model builds wind from moving noise bands whose level and centre frequency rise together with the wind speed (A = Ai * WindSpeed * (1 + b(t)), F = Ci * A + Fi). Here brown noise first passes two fixed narrow resonators (70 and 140 Hz, Q about 48 and 95), which leave only two lines. The moving band-pass at 800 Hz comes after them, so it has no band to move: it only turns the two lines down when it goes up. The header's trim comment notes that the band-pass sits above its content, but gives no reason why the resonators should stay in this model.

**Consequence.** The default model of slot 1 does not sound like wind. It is a low hum close to the other slots. The movement that should make it brighter and louder makes it quieter without changing its colour, with level swings of 11 to 13 dB between 10 s windows.

**Evidence.** renderChunk: 'if (s.numResonators > 0) { s.resonators.processBlock(...) }' runs for every model and Vorago never calls setNumResonators (default 2); then 's.filter.setBaseFilterType(wind ? SVFMode::Bandpass : SVFMode::Lowpass)'. Measured on one Wind slot, default chain, 48 kHz, 2 seeds, 180 s: 98 % of the power in 20-200 Hz, 0.7 % in 300-4000 Hz, 90 % of the power inside 29 Hz of bandwidth; the cutoff moved over about 2 octaves while the 5 s spectral centroid stayed in 110-137 Hz; correlation between log2(cutoff) and level -0.85 / -0.89, slope -5.5 / -4.8 dB per octave. Prototype of the fix below through the public setters plus an outside gain: 80 % of the power in 300-4000 Hz, centroid 371-1420 Hz following the cutoff with r = 1.00, level slope +4.0 dB per octave.

**Suggested fix.** noise_organism.h. (1) Add a static helper effectiveResonators(const Slot& s) that returns 0 for FilteredWind and s.numResonators otherwise. Use it in applySlotConfiguration() (the setEnabled and setFrequency loops), in updateResonatorControl() and in renderChunk()'s 'if (s.numResonators > 0)'. Keep the combs, because Vorago has knobs for them. The Metallic Hiss finding in noise.json needs the same helper: make one helper for both. (2) Couple level to cutoff: brown noise through a constant-Q band-pass loses 3 dB per octave, so add a per-slot gain windGain = clamp(appliedCutoffHz / filterBaseCutoffHz, 0.25, 4) for FilteredWind, computed in updateFilterControl() and 1.0 for the other models, smoothed per sample with a 10 ms one-pole, and multiplied beside trimGain in the last loop of renderChunk(). (3) Change kModelTrimDb[FilteredWind] from 9.4889 to about -9.1 dB (the prototype with the combs kept reads -21.0 dBFS against -39.6 dBFS for Direct); measure it again with NoiseOrganism_MeasureSourceDrive part 2. Without the new trim the slot would be about 19 dB too loud. Optional second step: two or three band-passes at different base frequencies on one delayed lane, as in the paper. Slot 1 is Wind by default, so every factory preset changes and the user must approve the sound by ear.

**Failing test.** TEST_CASE("NoiseOrganism_WindBandMovesWithItsLevel", "[systems][noise-organism]") in dsp/tests/unit/systems/noise_organism_spectral_test.cpp: one awake FilteredWind slot at defaults, 48 kHz, 2 seeds, 120 s, 5 s windows. Assert (a) at least 50 % of the power lies in 300-4000 Hz (today 0.7 %), (b) the correlation between the window mean of log2(getFilterCurrentCutoff(0)) and the window level in dB is above +0.5 (today -0.85), (c) the largest window centroid is at least 1.5 times the smallest (today about 1.2).

**Sources.** Charles Verron and George Drettakis, Procedural audio modeling for particle-based environmental effects, 133rd AES Convention, 2012, section 3.3 (equations for X5(f), A(t), F(t) and the processWind pseudo-code); full text read: https://hal.science/hal-00759818v1/document; Julius O. Smith III, Introduction to Digital Filters, section 'Constant Peak-Gain Resonator' (noise power of a resonator follows its bandwidth); read: https://ccrma.stanford.edu/~jos/filters/Constant_Peak_Gain_Resonator.html

**Verification.** Round 1, confirmed: The code does this: numResonators defaults to 2 (noise_organism.h:1143, :1870), vorago_voice.h never calls setNumResonators and puts FilteredWind in slot 0 (:624), and renderChunk runs the 70/140 Hz resonators (:2580) before the 800 Hz band-pass (:2055-2063) for every model. My own render of one slot at the defaults (48 kHz, 3 seeds, about 180 s) gives 98 % of the power in 20-200 Hz and 0.7-0.8 % in 300-4000 Hz, level against log2(cutoff) r = -0.78 to -0.93 at -5.9 to -6.7 dB per octave, and 13-17 dB of swing between 2.7 s windows; with 0 resonators 75-78 % lies in 300-4000 Hz, but the level slope is still negative (-2.4 to -2.7 dB per octave), so the resonators explain the missing wind band and only about half of the inverse level. The resonator, comb, filter order for every slot is a written decision (specs/vorago-phase2-noise-organism/spec.md FR-050, FR-051) and the trim comment knows that the resonators leave 2-3 lines (noise_organism.h:1512-1515), but neither accepts that the wind model then has no wind band, so this is not a ruled exception. Medium, not high: it is a voicing shortfall of a correctly running, documented chain, in a slot that is a -18 dB bed by default, not wrong or unsafe audio; it matters most in presets sold as wind (Abyssal Wind, tools/vorago_preset_defs.h:1667). I could not open the cited paper (access denied), so the comparison with the published model is not checked; the verdict rests on the code and the render.

#### VOR-015 — Switching a sounding noise slot to Metallic Hiss plays the old model's ring +32 dB too loud for about a second

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:1783-1800`

**Problem.** The model swap ducks the slot gate to zero, then changes the model and opens the gate again 25 ms later, but it never clears the resonators and combs. They still ring with the old model's signal (resonator RT60 is 1.5 s, so 25 ms removes only 1 dB). The per-model trim changes at the same instant, and Metallic Hiss has a trim of +32.1 dB, so the old Brown or Dust ring is played 32 to 39 dB louder than it was.

**Consequence.** Picking Metallic Hiss in the model menu, or loading a preset that changes a slot to it while a note is held, gives a loud low burst for about 1 s. The bus then adds 30 dB of make-up, so the burst drives the body stages and the whole voice ducks by up to 6 dB for over a second, even at the default Noise Level of -18 dB.

**Evidence.** applyPendingSourceState() only calls applySlotConfiguration(slotIndex); kModelTrimDb{0.0, 9.4889, -6.8624, 32.1094}. Measured on the organism, 44.1 kHz, slot level 0 dB, mean of 4 seeds: Direct to Metallic: old -40.1 dBFS, new -42.6 dBFS, loudest 100 ms -8.3 dBFS (+34.3 dB); Dust to Metallic: loudest 100 ms -0.2 dBFS (+42.2 dB), peak +6.5 dBFS; more than 6 dB over the new level until 1.0 s. Measured on VoragoVoice (noise -18 dB, wake 1, slot 3 Direct to Metallic, 250 ms RMS): -28.3 dBFS against -22.6 dBFS without the change.

**Suggested fix.** noise_organism.h, NoiseOrganism::applyPendingSourceState(): at the top, before the model is overwritten, add: if (s.pendingModel != s.model) { for (std::size_t i = 0; i < kMaxResonatorsPerSource; ++i) { s.resonators.resetResonatorState(i); } s.combs.reset(); }. Use resetResonatorState, not ResonatorBank::reset(), which also wipes the configuration. The gate reads exactly 0 on this sample, so nothing clicks. Neither call allocates. Do not clear them on a pure type change, where the trim stays the same. Verified on a patched copy of the header: Direct to Metallic drops from +34.3 to +2.7 dB, Dust to Metallic from +42.2 to +2.7 dB, and the voice no longer dips (-22.3 dBFS).

**Failing test.** TEST_CASE("NoiseOrganism_ModelChangeDoesNotBurst", "[noise_organism]") in dsp/tests/unit/systems/noise_organism_test.cpp: one source, default chain (2 resonators, 2 combs; do not use the neutral fixture), level 0 dB, seeds 1 to 4, all 12 ordered model pairs. Render 8 s, call setSourceModel, render 8 s more. Assert that the loudest 100 ms RMS in the first second after the change is at most 10 dB above the louder of the old steady RMS (3 to 8 s) and the new steady RMS (last 5 s). Today Direct to Metallic reads about +32 dB and Dust to Metallic about +40 dB.

**Verification.** Round 1, confirmed: noise_organism.h:1783-1800 swaps the model at gate 0 and only calls applySlotConfiguration (1941-2039), which rewrites resonator, comb and filter settings but clears no filter or delay state; the trim follows s.model from the next chunk (2612), so the old ring is scaled by +32.1 dB (kModelTrimDb, 1539-1543), and the comment at 2604-2611 only covers the tail of the swap chunk. The path is used: processor.cpp:754 -> vorago_engine.h:905 -> vorago_voice.h:1293, and FR-013 documents the duck but says nothing about the ring. My own probe (organism alone, 44.1 kHz, 4 seeds, loudest 100 ms against the louder steady level) reads Direct to Metallic +31.4 dB, Wind +33.9 dB, Dust +40.4 dB, while the nine other pairs stay within +7.6 dB. In a whole VoragoVoice with its own defaults (noise -18 dB, wake base 0.35) the burst does not come out as +32 dB: the 100 ms level mostly dips by about 4 to 12 dB for 0.25 to 1 s and is back within 1 to 1.5 s, with one run of six about 4 dB louder (up to 7.5 dB louder at wake 1). I did not trace which downstream stage causes the dip. Medium, not high: it is clearly audible, but it is a one-second, bounded transient that needs a change to one of the four models on a sounding slot.

#### VOR-017 — Metallic Hiss has no hiss: 97 % of its energy is a hum below 200 Hz

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:1995-2066`

**Problem.** All four models share one chain: two resonators at 70 and 140 Hz with a Q of about 48 and 95, then the combs, then a filter at 800 Hz. Vorago never changes the resonator count, the anchors or the cutoff, and has no parameter for them. Blue noise is cut to two narrow low lines before it reaches the combs, and the +32 dB model trim only makes that hum loud.

**Consequence.** Metallic Hiss sounds like a low hum close to Direct and Granular Dust, not like metallic hiss. The combs have almost nothing to work on, so Comb Freq, Spread and Feedback mostly change the level. The hum sits at 70 and 140 Hz whatever note is played.

**Evidence.** for (i) setEnabled(i, i < s.numResonators) and s.filter.setBaseCutoff(s.filterBaseCutoffHz) run for every model; defaults numResonators = 2, anchorHz {70, 140, 260, 500}, filterBaseCutoffHz = 800. Measured share of power by band, default chain: Metallic Hiss 20-200 Hz -0.1 dB, 0.5-2 kHz -20.8 dB, 2-6 kHz -33.9 dB, above 6 kHz -54.2 dB. Direct, Wind and Dust also have -0.1 dB or more in 20-200 Hz. The same Metallic Hiss slot without resonators and with an 8 kHz cutoff: 20-200 Hz -32.7 dB, 2-6 kHz -3.8 dB, above 6 kHz -2.8 dB.

**Suggested fix.** noise_organism.h: give MetallicHiss its own chain. Add a helper effectiveResonators(s) that returns 0 for MetallicHiss and s.numResonators otherwise, and use it in applySlotConfiguration(), updateResonatorControl() and the 'if (s.numResonators > 0)' test in renderChunk(). Add kMetallicCutoffHz = 8000 and use it in place of filterBaseCutoffHz for MetallicHiss in applySlotConfiguration() and updateFilterControl(), unless setFilterBaseCutoff() was called for the slot (a user-set flag like combFeedbackUserSet). Then measure kModelTrimDb[MetallicHiss] again with NoiseOrganism_MeasureSourceDrive part 2: with the old trim of +32.1 dB the new chain reads +2.5 dBFS against -39.7 dBFS for Direct, so the new value is near -10 dB. Without the new trim the slot would be about 42 dB too loud. This changes the sound of every factory preset with a Metallic Hiss slot, and slot 4 is one by default, so the user has to approve the result by ear. Ask in the same ruling whether Direct should keep the resonators, because they also hide the colour of its types.

**Failing test.** TEST_CASE("NoiseOrganism_MetallicHissIsBright", "[noise_organism]") in dsp/tests/unit/systems/noise_organism_spectral_test.cpp: one MetallicHiss slot straight from prepare(), feedback 0.75, 3 s settle, 20 s averaged spectrum (16384-point Hann). Assert that the power above 2 kHz is at least -10 dB of the total and the power in 20-200 Hz at most -10 dB. Today they read about -34 dB and -0.1 dB. Also assert that the slot RMS is within 3 dB of a Brown Direct slot.

**Verification.** Round 1, confirmed: Traced: applySlotConfiguration enables the two resonators (70 / 140 Hz, 1.5 s decay) and sets the 800 Hz low-pass for every model (noise_organism.h:1995-2005, 2055-2058), renderChunk always runs them (2580-2581), and setNumResonators, setResonatorAnchor and setFilterBaseCutoff have no caller in dsp/include or plugins/vorago/src. An own probe at the chain defaults (48 kHz, 40 s) gives Metallic Hiss 20-200 Hz -0.2 dB, 0.5-2 kHz -18.2 dB, 2-6 kHz -33.6 dB, above 6 kHz -54.8 dB; a 2 kHz comb at feedback 0.9 still leaves 2-6 kHz at -34.5 dB, so no comb setting brings the hiss back. It is not a documented decision: FR-040 of the phase 2 spec calls the model 'bright noise through an inharmonically tuned, wandering comb bank', and the comments at 1539-1552 only explain the +32.1 dB trim as compensation for blue noise having almost no energy at the anchors. Partly overstated: its 0.5-2 kHz share is about 22 dB above Direct Brown (-40.2 dB) and the ear discounts 70 Hz strongly, so it is a hum plus a dull mid murmur, not the same as Direct or Dust. Medium, not high: the signal is healthy and level-matched, and four hiss slots at full wake and -18 dB read -31.8 LKFS against -16.5 LKFS for the cloud (audit_accuracy-B3), so the default patch hardly shows it; it matters when the model is chosen and turned up, as in the factory preset Steam Vent (vorago_preset_defs.h:1730-1746). The replacement trim must be measured again: without resonators and at 8 kHz the slot read 49 dB louder in this probe, not 42.

#### VOR-020 — The resonance network hard-clips at +/-4 for long stretches in factory presets, and now and then in the default patch

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** resonance | **At:** `dsp/include/krate/dsp/systems/resonance_drift_network.h:1896-1910`

**Problem.** kDefaultWetGainDb = +34.5 dB was calibrated on white noise, where a narrow peak passes little energy. In the voice the network is fed by the harmonic cloud: when a peak meets a partial, the bandpass passes it at full level (0 dB peak gain), so the trim acts almost in full (34.5 - 10.8 dB for 1/sqrt(12) + peak level). On top, vorago_voice.h moves the peak level from -9 up to +9 dB (kPeakLevelLeverSpanDb = 18) and the wake from 0.45 to 1, and the stone end of Gravity rounds the ratios 6, 7.02, 8 and 9.98 to the same octave (8x), which stacks four peaks on one partial. Nothing limits the sum except the hard clamp, which the spec calls a last resort that must never engage (specs/vorago-phase3-resonance-drift/spec.md FR-018: 'a non-zero count is a diagnosis, not a pass').

**Consequence.** The drone is hard-clipped inside the voice, before the ecology and the bodies, so the limiter and the tape stage cannot undo it. Stone Gravity on one held note gets audible buzz: against the same render without the clamp, on note 55 the 2-4 kHz band rises 7 dB and 4-8 kHz 13 dB, and the difference signal is about 15 dB below the signal in the strongest bands and as loud as the clean signal at 1-2 kHz. The network level also swings with every meeting of a peak and a partial (about 19 dB between 1 s windows in the default patch).

**Evidence.** Code: 'const float l = (1.0f - m) * dryL + m * (wetL * scale);' then 'clampCount(l, engagements)' with kOutputClamp = 4.0f. Measured with the real Processor at 48 kHz, one note, velocity 100, first 40 s, clamped channel samples out of 3.85 million: Erosion note 36 1,004,325 (unclamped peak 34.7), Fogbound note 36 591,806 (peak 13.7), Stone Gravity note 36 186,104 (peak 9.3) and note 55 181,989, Colony Pulse 22,654, Weighted Deep 21,633, Drifting Strata 901, Choir of Absence 33, Dead Air 17; none in the other 34 presets read (42 of 43 were read). Default patch note 36, 60 s: 11,124 (peak 6.15). Default with Resonance Mix 1, note 36, seconds 30 to 60: 410,065. Stone Gravity note 55, left output with clamp against without clamp, dB per band: 120-250 Hz -23.5 / -22.5 (difference signal -37.9), 1-2 kHz -36.7 / -39.7 (difference -38.9), 2-4 kHz -50.3 / -57.2, 4-8 kHz -63.1 / -76.0, 8-16 kHz -76.7 / -102.1. In the default patch, Fogbound, Weighted Deep and Colony Pulse the difference signal stays 34 dB or more below the signal, so there the clipping is masked; in Erosion it is 8 to 17 dB below.

**Suggested fix.** dsp/include/krate/dsp/systems/resonance_drift_network.h, renderChunk(): add a slow stereo-linked peak governor on the wet sum between 'const float scale = wetScaleRamp_.process();' and the mix crossfade, and keep the +/-4 clamp after it as the safety. Per sample: pk = max(|wetL|, |wetR|) * scale; govEnv_ += (pk > govEnv_ ? govAttack_ : govRelease_) * (pk - govEnv_); g = govEnv_ > kWetGovernorCeiling ? kWetGovernorCeiling / govEnv_ : 1.0f; wetL *= g; wetR *= g. Coefficients from the sample rate in prepare() (1 - exp(-1 / (tau * fs)), attack tau 5 ms, release tau 2 s), govEnv_ = 0 in prepare(), reset() and clearAudioState(), and govEnv_ = 0 in the non-finite branch. Below the ceiling g is exactly 1, so quiet renders stay bit-equal. Trial with ceiling 2.0: 0 clamp engagements in Erosion, Stone Gravity note 55 (peak 2.38) and the default patch (peak 1.63, 60 s). It also lowers the loudest moments (Stone Gravity note 55 loudest second -12.8 to -21.9 dBFS), so start at 3.0, check the counts, and have the preset loudness of Erosion, Fogbound and Stone Gravity checked afterwards. Do not just lower kDefaultWetGainDb: ResonanceDriftNetwork_WetGainTrim pins it to the noise case.

**Failing test.** TEST_CASE "Vorago_ResonanceNetwork_PresetsNeverHitTheClamp" in plugins/vorago/tests/integration/preset_sweep_test.cpp. For the presets Stone Gravity, Erosion and Fogbound (VoragoTest::buildPresetComponentState, then VoragoTest::renderPreset with a RenderSpec of sr 48000, notes {55} for Stone Gravity and {36} for the other two, end 40 s) use the RenderSpec::blockObserver to read engine.getVoice(v).resonance().getClampEngagementCount() for every voice after each block and keep the maximum. Require the maximum == 0 and, as a non-vacuity check, a non-silent output. Today the counts are about 182,000, 1,004,000 and 592,000. Tag [long] if it costs more than 15 s.

**Verification.** Round 1, confirmed: Confirmed on unmodified headers: my own harness (real Processor, 48 kHz, one note, 40 s, default patch 60 s) read getClampEngagementCount() and got exactly the quoted counts: Erosion note 36 1,004,325, Fogbound 591,806, Stone Gravity 186,104 (note 36) and 181,989 (note 55), default patch 11,124; the clamp is the last step of renderChunk (resonance_drift_network.h, clampCount at 1949-1959) and nothing before it limits the sum. The mechanism holds: +34.5 dB is calibrated on white noise only (resonance_drift_network.h:155-233), the voice adds the 18 dB level lever (vorago_voice.h:1792, 2346-2350), the octave lock rounds log2 of the ratios (resonance_drift_network.h:1446-1451), and phase 3 FR-018 demands zero engagements, so it is not a documented decision. The impact is narrower than the title: with against without the clamp (the hunter's instrumented binary, whose header diff I checked), Stone Gravity gains 6 to 7 dB at 2-4 kHz and 9 to 13 dB at 4-8 kHz on notes 48 and 55 (2-4 kHz at -50 to -55 dB, strongest band -18 to -23 dB). In the other cases I rendered the dark bodies mask it: Erosion and Fogbound change their strongest bands by 0.1 to 0.8 dB and the content Erosion gains above 500 Hz stays below about -98 dB, and the default patch, also with Resonance Mix 0.9 to 1 or Gravity 1, has a difference signal 27 dB or more below the signal in its strongest band. So the clipping is real and breaks the spec, but it is clearly audible in one factory preset, which makes it medium.

#### VOR-022 — With Sub Tracking under 100 % the sub drones forever, before the first note and after the last

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** sub-smear | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:968-974`

**Problem.** The tracking law has a fixed floor of (1 - tracking) that does not depend on any voice being active, and the three sub oscillators run all the time. Vorago passes parameter 601 straight to it and has no gate of its own. The engine's author knew of the floor and only moved the default to 1.0; the knob still reaches every lower value.

**Consequence.** Turning or automating the Sub Tracking knob below 100 % gives a steady low tone that never stops: on a fresh instance with no note (27.5 Hz from the 55 Hz default fundamental) and after every note-off. Only raising the knob again silences it, and the host is told of a finite tail. The knob's tooltip, 'How closely the sub follows the played pitch', gives no hint that it controls level.

**Evidence.** subharmonic_engine.h:1114 'trackGainRamp_.setTarget((1.0f - trackingAmount_) + trackingAmount_ * trackedEnvNorm_);' and vorago_engine.h:973 'sub_.setTrackingAmount(subTracking_);'. vorago_macro_matrix.h:742-746 says 'a static (1 - a) sub floor never went silent after note-off'. Measured, engine default patch, no note ever played, output of processStereoBlock after 3 s: tracking 1.0 -> digital silence, 0.9 -> -43.2 dBFS, 0.5 -> -29.3 dBFS, 0.0 -> -23.2 dBFS RMS (a held default note is about -23 dBFS).

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h. Gate the sub on voice presence in the engine, not in SubharmonicEngine (its tests SubharmonicEngine_TrackingLaw, _Dormancy and _SubToMainRouting require the component to run freely at tracking 0). In runPreRenderControlStep(), take level = max of voices_[v].getCurrentLevel() over the slots for which isRendering(v) is true (0 when none). presence = clamp(level / 0.01f, 0, 1), so it is 1 from -40 dBFS upward and falls with the voice below that. When subTracking_ < 1.0f write sub_.setWetGainDb(presence >= 1 ? 0.0f : max(-60.0f, 20*log10(max(presence, 1e-3f)))); when subTracking_ == 1.0f write 0 dB. setWetGainDb has an exact zero at -60 dB and a 50 ms per-sample ramp, and Vorago uses it nowhere else. Write only when the value changed by more than 0.1 dB or reached 0 or -60, because each write re-arms the ramp. prepare() and reset() must start from the no-voice state: call setWetGainDb(-60) before sub_.reset() when subTracking_ < 1. At tracking 1.0 the render stays bit-identical. Also correct the tooltip of SubTracking in plugins/vorago/resources/editor.uidesc:340 to say that it sets how closely the sub's level follows the drone's level.

**Failing test.** TEST_CASE("VoragoEngine_SubEndsWithTheVoices", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp, 8 kHz, atmosCaptureSeconds 1, ghost peak 0. For tracking 0.0, 0.5 and 0.9 set before prepare(): (a) render 2 s without a note: peak of the second half must be < 1e-5 (today about 0.1 at tracking 0); (b) applyFastAttack, setEnvelopeReleaseMs(100), noteOn 36, render 3 s: at tracking 0 the sub must be present (subharmonic().getToneCurrentGain(0) > 0 and output RMS > -40 dBFS); (c) noteOff and render until getActiveVoiceCount() == 0, at most 40 s, plus 1 s: the peak of the last 0.5 s must be < 1e-5.

**Verification.** Round 1, confirmed: Traced: updateControl sets the gain ramp to (1 - a) + a * env (subharmonic_engine.h:1113-1114), the oscillators always advance and the gain is applied after the saturator (:1204-1212, :1230, :1267), VoragoEngine calls sub_.processBlock on every slice with no voice condition (vorago_engine.h:1410) and only holds the last pitch when nothing sounds (:1797-1811), and Processor::getTailSamples ignores 601 (processor.cpp:640-662). Nothing downstream gates it: probe D3 (audit_accuracy-D3-sub-silence.csv), which runs the whole plugin at the default full cavern mix, reads -41.1 / -35.1 dBFS before any note and -40.2 / -34.2 dBFS 42 s after note-off at tracking 0.5 / 0, against -300 at 1.0 and a told tail of 30.7 s; the -23 to -43 dBFS engine figures in the finding have no stored probe, but fit the tone levels of -18, -24 and -30 dB. The best counter-argument is that the phase 6 spec calls free-running at 0 a legitimate patch and not a defect (specs/vorago-phase6-subharmonic/spec.md:587-592, :1449-1452); that is a ruling on the component, while phase 10 Q-Q (specs/vorago-phase10-voice-engine/spec.md:290-294) treated the same floor in the instrument as wrong and only moved the default to 1.0, and the tooltip (editor.uidesc:340) speaks of pitch. Medium, not high: the default is silent, tools/vorago_preset_defs.h never sets the parameter, turning the knob back ends the tone, and on a fresh instance it sits at 14 to 37 Hz, hard to hear at 0.9 to 0.5; after notes from about C3 up it is plainly audible, so it is a real trap on a front-panel knob.

#### VOR-025 — Envelope Release does not control the tone: the note always ends after 8 s, and the noise stays at full level instead

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:614, 1039-1042`

**Problem.** Two things override the Release time (0 to 120 s, default 45 s). (a) noteOff() also gates the harmonic cloud, whose own partial envelopes fall linearly to zero in a fixed 8 s (setDecayTimeSec(8.0f)), whatever the release is. So the envelope is not the only gate. (b) The bodies' input AGC raises its gain by up to 12 dB as the excitation falls, and cancels the part of the release that is left.

**Consequence.** With the default 45 s or a 120 s release the pitched drone is gone about 10 s after the key is released, and only the noise bed goes on, held up near the full level of the note for half a minute. The Release knob above 8 s changes the noise only and never the tone.

**Evidence.** Code: 'cloud_.setDecayTimeSec(8.0f);' and 'cloud_.noteOff(); mse_.gate(false);'; harmonic_cloud.h advanceEnvelope: 'envValue_[index] -= dt / decaySec'. Measured against a held twin with the same seed, 48 kHz, release 120 s, 65.4 Hz, each value the mean of 5 s. Without the noise bed: after 20 s the envelope is at -13.3 dB, the voice at -38.5 dB; after 25 s -16.7 dB against -59.9 dB. With the default noise: after 25 s envelope -16.7 dB, voice -2.3 dB; after 35 s envelope -23.3 dB, voice -0.1 dB. The amplitude of partial 1 is 0.00 at 8 s for releases of 1, 5, 45 and 120 s alike.

**Suggested fix.** (1) dsp/include/krate/dsp/systems/vorago_voice.h: remove cloud_.noteOff() from noteOff() and call it once when the envelope has ended: new member bool cloudGateOpen_ (false in clearRunState, true in noteOn); in renderOneChunk() between step 5 and step 6: 'if (cloudGateOpen_ && mse_.getState() == MultiStageEnvState::Idle) { cloud_.noteOff(); cloudGateOpen_ = false; }'. (2) dsp/include/krate/dsp/systems/continuous_body.h, append-only: bool agcRiseHold_ = false with setter setInputAgcRiseHold(bool); in controlStep() after rmsGain_ is computed: 'if (agcRiseHold_) { rmsGain_ = std::min(rmsGain_, previousRmsGain); }' (previousRmsGain read before the assignment). Default false, so Seraphis is unchanged; clear it in reset(). The voice sets it to true on both bodies in noteOff() and to false in noteOn(). Tried in a scratch copy: without noise the released voice reads -3.3 / -6.5 / -11.0 / -17.4 dB at 5 / 10 / 15 / 20 s against an envelope of -3.3 / -6.7 / -10.0 / -13.3 dB, and with noise -3.2 / -6.2 / -11.8 / -17.9 dB. Update the comment on noteOff() and any test that expects the cloud to be gated at note-off. Tails get longer, so re-check tail length and the voice-steal tests.

**Failing test.** TEST_CASE("VoragoVoice_ReleaseTimeGovernsTheTail", "[systems][vorago][long]") in dsp/tests/unit/systems/vorago_voice_test.cpp: two voices with the same seed, 48 kHz, stages 0-3 at 5 ms, setEnvelopeReleaseMs(120000); arm A noise level -96 dB, arm B default noise. Play 20 s, noteOff on one of them, then compare the RMS of both over 5 s windows. Require (released - held) in dB to be within 8 dB of 20*log10(released.getEnvelopeOutput() / 0.85) for the windows that end at 10, 15, 20 and 25 s. Today arm A is 25 dB too low at 20 s and arm B 14 dB too high at 25 s.

**Verification.** Round 1, confirmed: vorago_voice.h:1039-1042 gates the cloud as well as the envelope, the cloud release is a fixed linear 8 s ramp (vorago_voice.h:614, harmonic_cloud.h:1671-1678) that no Vorago parameter reaches, and the body AGC rises up to 4x as its input falls (continuous_body.h:323-326, 4350-4353). The comment at vorago_voice.h:1034-1038 calls the double gate deliberate, but FR-013 of the phase 10 spec (spec.md:743) says noteOff() releases the envelope only, so it is not a ruled decision. My own probe (seed 7, 48 kHz, 65.4 Hz, 5 s windows against a held twin) reproduces it at a 120 s release: without noise -34.0 dB at 20 s and -55.0 dB at 25 s against an envelope of -13.3 and -16.7 dB; with the default noise -4.5 dB at 25 s and -2.7 dB at 30 s against -16.7 and -20.0 dB. The consequence is overstated for the default 45 s: without noise the voice reads -1.7 / -16.3 / -36.7 dB at 10 / 15 / 20 s against an envelope of -17.8 / -26.7 / -35.6 dB, so the tone is not gone after 10 s and roughly keeps up with the envelope to 20 s, and the noise arm is at -10.9 dB at 15 s and -23.6 dB at 25 s, not near full level for half a minute. The release times set explicitly in tools/vorago_preset_defs.h (:590, :650, :1031, :1607) are 20 to 40 s, so the strong defect (tone cut short, noise held up) is confined to releases well above the default, hence medium.

#### VOR-027 — Bloom-off tests switch the ecosystem off, so nothing sees that Bloom Depth 0 still blooms at default settings

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/vorago_voice_test.cpp:4330-4340`

**Problem.** The "bloom off" twin in VoragoVoice_BloomChildrenAudible also calls setEcosystemDepth(0) and setMutation(0), a state the user does not get by turning Bloom Depth to 0. In the shipped path the voice adds the ecosystem Partial lane on top of both bases, and no test seen asserts that base 0 means off with the colony running.

**Consequence.** Bloom Depth 0 and Cloud Mutation 0 do not switch the effect off, and the suite is green.

**Evidence.** Test: 'off->setBloomDepth(0.0f); ... v->setMutation(0.0f); v->setEcosystemDepth(0.0f);'. Code, vorago_voice.h:2321-2324: 'cloud_.setMutation(std::clamp(mutationBase_ + partialMutationLaneGain_ * partialEco, 0.0f, 1.0f)); bloom_.setDepth(std::clamp(bloomDepthBase_ + partialBloomLaneGain_ * partialEco, 0.0f, 1.0f));'

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, the block at lines 2321-2324: when bloomDepthBase_ is 0 call bloom_.setDepth(0.0f), and when mutationBase_ is 0 call cloud_.setMutation(0.0f); otherwise keep the sum. To stay continuous near 0, scale each lane term by std::min(1.0f, base / 0.1f). Do not change the ecosystem engine.

**Failing test.** TEST_CASE("VoragoVoice_ZeroDepthStaysOffWithTheColony", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: makeFastAttackVoice, setBloomDepth(0), setMutation(0), leave the ecosystem depth at its default, noteOn, render 60 s in chunks; at every chunk assert v->bloom().getDepth() == 0.0f and v->cloud().getMutation() == 0.0f.

**Verification.** Round 1, confirmed: vorago_voice.h:2320-2324 writes clamp(base + partialEco) to both setters every control step, and vorago_voice_test.cpp:4330-4340 (like the twin at :4208-4215, whose comment says depth 0 is needed to keep the bases) silences the lane with setEcosystemDepth(0); the only test that runs the sum, vorago_ecosystem_lever_test.cpp:1373-1407, asserts the additive formula with injected lanes, so no test I found covers base 0 with the colony running. Own probe (VoragoVoice, fast attack, 55 Hz, 300 s, setBloomDepth(0), setMutation(0), default ecosystem depth 0.85): applied bloom depth mean 0.63 to 0.71, minimum 0.35, never 0 in 225,000 chunks, mutation the same; seeds 1 and 2 had on average 0.69 and 2.18 live children, the loudest child on average 7.4 and 4.3 dB under the loudest parent, seed 3 had none; with ecosystem depth 0 both values stay exactly 0. The sum itself is documented (vorago_voice.h:2279-2285 and phase 13b FR-016 call the lane additive), so those two tests are right to isolate it, but no text I read accepts that 0 is not off, and the factory definitions write Bloom Depth 0 as 'off' (tools/vorago_preset_defs.h:462, 1127, 1164). The audible defect is the one already reported as VOR-006 (high); what this finding adds is the missing test, hence medium. Its fix must be merged with the one for VOR-006, because a hard zero or a base / 0.1 scale changes the formula that the lever tests pin.

#### VOR-028 — The only sub-fundamental test locks in an instant pitch jump and never looks at which voice is audible

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/vorago_engine_test.cpp:1115-1200`

**Problem.** VoragoEngine_HeldSubFundamental holds one note, releases it and then requires a lower new note to move the sub within one 64-sample chunk, while that new voice is still inaudible. No case holds two notes and releases the lower one, so the sub staying on a released, inaudible note is untested.

**Consequence.** With the default long release and slow attack the bass sits on the wrong root through chord changes and then jumps, and the suite is green.

**Evidence.** 'engine->noteOn(12u, 100u); engine->processStereoBlock(l.data(), r.data(), kChunk); ... REQUIRE(std::fabs(moved - 16.352f) < 0.5f);'. vorago_engine.h runPreRenderControlStep picks the lowest non-Idle slot without reading its level: 'if (sounding && lowest != lastSubFundamentalHz_) { ... sub_.setFundamentalHz(lowest); }'

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h, runPreRenderControlStep(): choose the sub note only among voices whose getCurrentLevel() is at least 0.1 of the loudest non-Idle voice (fall back to the lowest non-Idle slot when all are 0), and glide to it in log2 frequency with about 150 ms instead of one step; keep the hold-last-value rule when nothing sounds. Change the last block of VoragoEngine_HeldSubFundamental to render until the new voice is audible before requiring 16.352 Hz.

**Failing test.** TEST_CASE("VoragoEngine_SubFollowsTheAudibleVoice", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp, set up as VoragoEngine_HeldSubFundamental with polyphony 2 and a 45 s release: noteOn 36 and 48, render 5 s, noteOff 36, render until voice 36 getCurrentLevel() has been below 0.05 of the other for 2 s; assert subharmonic().getFundamentalHz() is within 0.5 Hz of 130.81.

**Verification.** Round 1, confirmed: The gap is real. VoragoEngine_HeldSubFundamental (dsp/tests/unit/systems/vorago_engine_test.cpp:1115-1198) is the only engine or plugin test that reads the engine sub fundamental (getFundamentalHz at :1145, :1179, :1194), and it holds one note, releases it, waits 11 s and plays a lower one; no case reads the sub while a released lower note sits under a held one, so the level-blind choice at vorago_engine.h:1744-1755 and the one-step write at :1809-1812 pass unseen. The last assertion (:1192-1198) does demand 16.35 Hz after one 64-sample chunk, so an unconditional glide would turn it red. That half is overstated, though: after an 11 s gap with the fast-attack fixture nothing else is audible, an immediate write there is what SC-031 and FR-051 intend (specs/vorago-phase10-voice-engine/spec.md:1083-1086, 2151-2156), and the fix proposed in VOR-021 (snap when nothing was sounding) need not conflict with it if the released slot has retired. The audible consequence belongs to VOR-021, which already names the same missing test; on its own this is a coverage gap and a trap for the fix, not an audible defect, so medium instead of high.

#### VOR-029 — No test renders a silent instrument with Sub Tracking below 100 %, where the sub has a gain floor with no note

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/vorago_engine_test.cpp:3187-3188`

**Problem.** setSubTrackingAmount appears in the engine tests only in the setter-contract and random-configuration cases; none renders with no note, or after all voices end, at tracking below 1 and asserts silence.

**Consequence.** The sub gain floor of 1 - tracking is not gated by any voice, so it sounds before the first note and after the last, and no test would fail.

**Evidence.** subharmonic_engine.h:1114: 'trackGainRamp_.setTarget((1.0f - trackingAmount_) + trackingAmount_ * trackedEnvNorm_);' and :461 'trackGainRamp_.snapTo(1.0f - trackingAmount_);'

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h: gate the sub in the engine, not in SubharmonicEngine. Keep a smoothed gate (about 1 s) that is 1 while any slot is not Idle and 0 otherwise, and while its target is 0 push sub_.setTrackingAmount(1.0f), restoring subTracking_ when a voice is active.

**Failing test.** TEST_CASE("VoragoEngine_NoSubWithoutAVoice", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: prepared engine, setSubTrackingAmount(0.5f), no note, render 5 s; assert the peak of both channels is below 1.0e-5f.

**Verification.** Round 1, confirmed: The gap is real: in the engine tests setSubTrackingAmount appears only in the random sentinel (dsp/tests/unit/systems/vorago_engine_test.cpp:2579), which plays notes and asserts only finite, bounded and recovered output (peak <= 1.0), in the setter table (:3187) and in the longrun random draw (vorago_engine_longrun_test.cpp:637); the plugin tests only read the parameter or getter back. The one case that asserts an exactly silent engine with no note, the smear latency case, first sets the sub tones to -60 dB (:1020) because its author measured a steady 55 Hz hum of -30.6 dBFS at tracking 0.60 (:1007-1019), so the floor was seen and worked around, not pinned. The untested behaviour exists: the gain target is (1 - a) + a * env (subharmonic_engine.h:1114) and vorago_engine.h:1410 runs the sub on every slice with no voice condition; probe D3 (audit_accuracy-D3-sub-silence.csv) reads -41.1 / -35.1 dBFS before the first note and -40.2 / -34.2 dBFS 42 s after note-off at tracking 0.5 / 0. The phase 6 spec (FR-033) calls free-running a legitimate patch, but that rules on the component; phase 10 Q-Q treated the floor in the instrument as wrong. Medium, not high: this is the test half of VOR-022 (same cause and same fix, so one task), and the shipped default of 1.0 is silent (-300 dBFS in D3).

#### VOR-030 — Child level ignores the parent's tilt: under a dark tilt children are up to 27 dB louder than the partial they grow from

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/bloom_engine.h:1411-1427`

**Problem.** The parent scan reads the amplitudes before the tilt (the voice supplies only n^-p). The child's own slot tilt is cancelled, but the parent's tilt is never applied, so a child sounds at parent level without tilt x gain x depth. The ranking of the strongest parents also ignores the tilt, so it is always partials 1 to 4.

**Consequence.** The child-to-parent ratio is +3.5 dB for partial 1 at any tilt, but for a child of partial 4 it is +11.5 dB at the default tilt -4, +27.5 dB at -12 and -12.5 dB at +8. A dark cloud, or Darkness, does not darken the children: they become the loudest upper partials. Under a bright tilt they are hard to hear.

**Evidence.** `const float a = amplitudes[i];` ... `insertDescending(i, a, r);` and target = parentAmp * childGain_ * smoothedDepth / tiltGain(slot). Measured (seed 3, t = 150 s, child of partial 4 in slot 15): amplitude 0.0927 against parent 0.0039 at tilt -12; 0.0918 against 0.0244 at -4; 0.0433 against 0.1821 at +8.

**Suggested fix.** bloom_engine.h runEvent(): use a * tiltGain(i) for the rank and for the latched parentAmp, so 'gain x parent' refers to what the cloud sounds. Needs a listening check and perhaps a user decision: the child gain 1.5 was ruled with the present law at tilt -4, where children of partials 2 to 4 would become 4 to 8 dB quieter.

**Failing test.** TEST_CASE("BloomEngine_ChildLevelFollowsTheSoundingParent", "[bloom_engine]") in dsp/tests/unit/systems/bloom_engine_test.cpp: cloud and engine at tilt -12, 0 and +8, gain 1, depth 1, single child per event; the cloud's amplitude at the child slot equals that at the parent slot within 0.5 dB at every tilt.

**Verification.** Round 1, confirmed: The voice supplies untilted exp2(-p*log2 n) amplitudes (vorago_voice.h:2575-2583) and the latch divides only by the child slot's tilt (bloom_engine.h:1340), so child over parent is gain*depth/tiltGain(parent): for partial 4 at depth 1, 11.5 dB at tilt -4 and 27.5 dB at -12. Phase-13c spec.md:934 ruled gain 1.5 as 3.5 dB above the parent 'before tilt', so the default-tilt level was accepted by ear and measurement and any fix needs a user decision; the dependence on the Tilt control and macros is not covered by that ruling.

#### VOR-031 — With Richness between about 0.52 and 0.62 the top partials vanish at the first bloom and never come back

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2600-2608`

**Problem.** Below the capacity floor of 14 the voice restores the user's partials above the parent region only when count < userCount. Once a child has lived, BloomEngine stays engaged and returns count = 14 with zeros in slots 8..13, so for a user count of 9 to 13 the condition is never true again. The comment says that this padded case gets the natural law; the code does not do it.

**Consequence.** At Richness 0.55 (10 partials, used by 8 factory presets or more) partials 9 and 10 go silent within milliseconds when the first child spawns, and stay silent after all children have died, until the voice is stolen or reset. At the default tilt they are weak; at tilt +8 dB, as in the preset with 0.55 and +8 at vorago_preset_defs.h:830-832, they are as strong as their neighbours.

**Evidence.** `if (live == 0u && count < userCount)` with `for (std::size_t i = count; i < userCount; ++i)`. Measured at Richness 0.55, tilt +8, partials 9 and 10: 0.174 and 0.169 at t = 5 s; 0 and 0 with the first child at t = 8 s; still 0 and 0 at t = 430 s with no child alive.

**Suggested fix.** vorago_voice.h updateSpectrumTarget(): with live == 0 fill from parentCount_, not from count: for (i = parentCount_; i < userCount; ++i) write the natural law, then count = std::max(count, userCount).

**Failing test.** TEST_CASE("VoragoVoice_LowRichnessSpectrumReturnsAfterTheLastChild", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_spectral_target_neutral_test.cpp: Richness 0.55, mutation 0, one triggered child with 1 s fades and 0 s hold; after its death cloud().getPartialUnmutatedTargetAmplitude(8) and (9) equal their values from before the child within 1 %.

**Verification.** Round 1, confirmed: For 9 to 13 user partials the capacity is 14 and the parent region 8; once engaged the bloom returns capacity with zeros in the region (bloom_engine.h:1541-1587), so count < userCount at vorago_voice.h:2601 is never true again while wantTarget stays true through userCount < active. The comment at vorago_voice.h:2595-2598 says this padded case gets the natural law, which the code does not do; the latch clears only on a bloom reset (vorago_voice.h:1962). Richness 0.55 is used by many factory presets, and the loss is small at dark tilt and clear at bright tilt.

#### VOR-033 — A new note on a retired voice starts with the full-level children of the previous note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1005-1032`

**Problem.** Only a steal or a reset clears the bloom. A voice that has rung out and is used again goes through the plain noteOn(), and while it was idle advanceOneChunkLifeOnly() did not run the bloom, so its children are frozen in the middle of their life. BloomTrigger events during the idle time also stay armed, because triggerBloom() is called from publishIdentity() and only a bloom step consumes it, so a spawn event fires in the first chunk of the next note.

**Consequence.** After a pause of any length the next note on that voice begins with up to six children, transposed to the new pitch and at full level, instead of a plain cloud that blooms slowly. The same note therefore starts differently on a used voice than on a fresh or a stolen one.

**Evidence.** vorago_engine.h dispatch(): `} else { voices_[i].noteOn(e.frequency, velocity); }` and noteOn() has no bloom_ call. Measured: 100 s note, release, isFinished() true at t = 153 s with 6 children; noteOn(82.4 Hz) and 0.1 s later: 6 live children, slot 12 at 0.5197 against 0.3465 for the fundamental.

**Suggested fix.** vorago_voice.h noteOn(): if hasSounded_ was already true and isFinished() is true on entry, call bloom_.reset() and cloud_.clearSpectralTarget() and set targetActive_ = false before cloud_.noteOn(). Keep the children on a retrigger of a voice that still sounds. For a first note, clear the armed trigger in the same place (bloom_.reset() is allocation-free).

**Failing test.** TEST_CASE("VoragoVoice_NewNoteAfterRetirementHasNoOldChildren", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: note with live children, noteOff, render until isFinished(), setBloomSpawnRateHz(0), noteOn at another pitch, render one chunk: bloom().getLiveChildCount() == 0 and cloud().hasSpectralTarget() is false.

**Verification.** Round 1, confirmed: noteOn() (vorago_voice.h:1005-1036) touches neither bloom_ nor the spectral target, advanceOneChunkLifeOnly() (:2783-2802) never runs the bloom or updateSpectrumTarget(), and a naturally retired slot takes the plain noteOn path (vorago_engine.h:1983; runPostRenderControlStep resets nothing). Children live at retirement are therefore frozen and resume, and a BloomTrigger raised while idle stays armed (:2259, bloom_engine.h:668,972). The Phase 10 'never starts cold' ruling names ecosystem, schedulers and modulators, not bloom; the level figures are the finder's and were not re-run.

#### VOR-036 — A project that is loaded with Space Freeze on has no late reverb at all

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:928-947`

**Problem.** prepare() and reset() re-apply setFreeze(ctlFreeze_) to an engine whose delay lines were just cleared. The freeze closes the input within 50 ms, so the engine holds silence for ever.

**Consequence.** Save with Freeze on and reopen, change the sample rate, or let the host switch the plugin off and on before a bounce: only the early reflections are heard until the user toggles Freeze.

**Evidence.** `setFreeze(ctlFreeze_);` in applyAllControls(), called by prepare() and reset(). Measured with a noise input, early level 0: late field after 18 s -28.0 dB with Freeze off and -162.0 dB when Freeze was on before the first block.

**Suggested fix.** cavern_verb.h: when setFreeze(true) arrives while nothing was rendered since prepare() / reset() (`prepared_ && !anySamplesProcessed_`), keep ctlFreeze_ but do not forward it; set a pending flag. runControlStep() forwards it once the input was above -80 dBFS for a fill time (for example min(Decay, 10 s)). A freeze switched on later stays immediate. The fill time needs a user ruling.

**Failing test.** TEST_CASE("CavernVerb_FreezeFromLoadFillsFirst", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_freeze_test.cpp: prepare, setFreeze(true), early level 0, 20 s of noise at 0.3, then 2 s of silence; REQUIRE the RMS of the last second > -60 dB (today about -162 dB) and isFrozen().

**Verification.** Round 1, confirmed: applyAllControls re-issues setFreeze on a cleared engine (cavern_verb.h:944, from prepare and reset), and after a state load the processor pushes freeze before the first render (processor.cpp:894-897), so the input closes before the 60 ms or later early reflections arrive. My probe: after 20 s of noise the late field was silent with freeze set before the first block and -33 dB without. Only projects or presets with Space Freeze on are hit, the early reflections still sound, and toggling Freeze recovers.

#### VOR-039 — An Event Rate change waits out the old interval, and every load starts on intervals drawn at 1x

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2447-2454`

**Problem.** applyEventRateScale only stores new ranges, which the scheduler reads at its next onset. prepare() sets scale 1.0 and then reset() draws the first wait of both schedulers from 20-90 s and 180-600 s; the saved rate or the Life macro arrives afterwards and cannot shorten that wait. This breaks the scheduler's own binding rule (slow_event_scheduler.h, CONFIGURATION-ORDERING RULE: configure before prepare(), or call reset() after).

**Consequence.** At Event Rate 10x (or Life at 1) the first events come after up to 90 s and 10 min instead of 2-9 s and 18-60 s, after every load, sample-rate change or offline render. Turning the knob up during a long wait changes nothing for up to 10 minutes.

**Evidence.** prepare(): setEventRateScale(1.0f); applyEventRateScale(); ... reset(). Measured with setEventRateScale(10) right after prepare, seed 0x2F922331: first fast event at 67.8 s, first slow event at 572.6 s, later intervals with a median of 5.6 s and 38.3 s. At 0.1x the first events come at 87.1 s and 403.0 s, before the 200 s and 600 s minimum.

**Suggested fix.** slow_event_scheduler.h: add void rescalePendingWait(double ratio) noexcept that scales only the idle time still ahead: from = std::max(elapsedSamples_, releaseEndSamples_); if (periodSamples_ > from) periodSamples_ = from + (periodSamples_ - from) * ratio; periodSeconds_ = periodSamples_ / sampleRate_. vorago_voice.h, setEventRateScale: when the clamped value differs from eventRateScale_, call it on both schedulers with old / new before storing. A running swell is not touched.

**Failing test.** TEST_CASE "VoragoVoice_EventRateAppliesToThePendingWait" in dsp/tests/unit/systems/vorago_voice_test.cpp: for 8 seeds prepare at 48 kHz, setEventRateScale(10.0f), advanceLifeOnly for 61 s; assert scheduler(0) started an event within 9.1 s and scheduler(1) within 60.1 s.

**Verification.** Round 1, confirmed: setupProcessing runs engine prepare() (processor.cpp:203), which draws both first waits at scale 1, and the saved rate arrives only afterwards (:239, and the push in the first call); setIntervalRange (slow_event_scheduler.h:238-242) stores bounds read only at the next drawCycle, and setActive(true) resets nothing. This breaks the scheduler's CONFIGURATION-ORDERING RULE; the comment at vorago_voice.h:2440-2446 justifies only not truncating a running period on a live change. A later deactivate/reactivate redraws at the new range, so the delay applies to a fresh load, re-prepare or offline render.

#### VOR-047 — Choir of Absence: a four-note chord holds the limiter down all the time, up to 7 dB, because of the ghost tap

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** engine-ghosts | **At:** `tools/vorago_preset_defs.h:672-687`

**Problem.** The preset runs the ghost tap at peak level 1.0 with the engine's +21 dB makeup, and its ecosystem lane holds the gate open (0.44 to 1.0) instead of in bursts, so the tap is a constant layer louder than the drone. The master gain of -5.1 dB leaves room for one note, not for a chord.

**Consequence.** Any chord in this preset is limited without pause; the slow swells of ghost and drone are flattened and modulate each other.

**Evidence.** Measured at velocity 0.8, 48 kHz, shipped preset: one note -14.7 dB rms, peak -2.63 dBFS, limiter idle. Four notes: -7.4 dB rms, peak -0.30 dBFS, limiter gain below -0.5 dB in 100 % of the time, below -3 dB in 36 %, minimum -7.0 dB. The same chord with Ghost Peak Level 0: -15.0 dB rms, peak -5.16 dBFS, limiter idle. Of the 14 presets measured this way only this one is limited for more than 4 % of the time.

**Suggested fix.** tools/vorago_preset_defs.h, Choir of Absence: lower kGhostPeakLevelId (1.0 -> about 0.45, -7 dB) or kMasterGainId by about 7 dB so that four notes at velocity 0.8 stay under the ceiling; regenerate the preset with the generator. The user ruled the present master gain on a one-note measurement, so this needs a ruling.

**Failing test.** TEST_CASE("Vorago_PresetChordStaysOffTheLimiter", "[vorago][integration][long]") in plugins/vorago/tests/integration/preset_sweep_test.cpp: load the preset, hold 36, 43, 48, 55 at velocity 0.8 for 50 s, and assert that the output of the last 8 s has fewer than 5 % of its 64-sample blocks with a peak above -0.5 dBFS.

**Verification.** Round 1, confirmed: I reran the hunter's probe on the shipped preset through the real Processor: one note -14.7 dB rms with the limiter idle, notes 36/43/48/55 -7.4 dB rms with limiter gain below -0.5 dB 100 % of the time, below -3 dB 36 %, minimum -7.0 dB; its lim.txt shows no limiting with Ghost Peak Level 0. The preset sets ghost peak 1.0 and master -5.1 dB (tools/vorago_preset_defs.h:672-687), and that level ruling was made on a sweep of one held note. It is confined to one preset and a chord wider than the usual one or two notes (the audibility probe shows two notes only touching the ceiling).

#### VOR-048 — At high Ecology Mix the level of a note depends on the key by more than 30 dB

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** feedback-ecology | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1005-1034`

**Problem.** noteOn() retunes the cloud, the bodies and the resonance network but not the ecology: setLoopResonanceHz is never called, so the six resonators stay at 1200, 850, 600, 425, 300 and 210 Hz with bandwidths of 2 to 12 Hz. A note is carried only when one of its partials happens to fall inside one of these narrow bands.

**Consequence.** A patch with the ecology in front plays one key at full level and its neighbours almost silent, and it rings at the same fixed pitches whatever note is held.

**Evidence.** Same probe, mix 1.0, loop gain 0.72, left RMS 10 to 25 s: A1 -54.5, A#1 -46.3, C2 -34.0, C#2 -43.5, D#2 -53.3, E2 -43.7, F#2 -20.8, G2 -55.2 dBFS. F#2 is 92.5 Hz, so its 13th partial (1202.5 Hz) sits on the 1200 Hz loop; G2 is one semitone higher and 34 dB lower.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h, noteOn(): tune each loop to the partial of the played note nearest its default centre, setLoopResonanceHz(l, max(1, round(default[l] / f0)) * f0), written only when it changes. It needs the governor threshold and resonator RT60 changes of the Ecology Mix finding as well: tuning alone, with the shipped -52 dB threshold, still measured -54 to -59 dBFS at mix 1.0. With all three the spread over A1, D#2 and F#2 is 0.3 dB.

**Failing test.** VoragoVoice_EcologyLevelIsEvenAcrossKeys in dsp/tests/unit/systems/vorago_voice_test.cpp: at mix 1.0, MIDI 39, 42 and 43, 20 s each, asserts that max minus min of the RMS over 10 to 20 s is below 6 dB (today 34 dB between 42 and 43).

**Verification.** Round 1, confirmed: noteOn retunes only the cloud, bodies and resonance network (vorago_voice.h:1019-1022) and nothing in the voice, engine or plugin calls setLoopResonanceHz, so the loops stay on the fixed centres of feedback_ecology.h:257-258. My render at Ecology Mix 1.0, otherwise default, gave RMS over 10-25 s of -46.5, -52.6, -49.4, -53.2, -21.5 and -60.0 dBFS for MIDI 38-43, a 38.5 dB spread between keys. I found no spec or comment that makes this key dependence intended; it needs a high Ecology Mix (default 0.15).

#### VOR-049 — Loop Gain has no audible effect on a held note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** feedback-ecology | **At:** `dsp/include/krate/dsp/systems/feedback_ecology.h:2250`

**Problem.** The governor gain multiplies the signal that is fed back (`y = fastTanh(b * govGain)` goes to prevY_), so at the -52 dB threshold a held note runs the loops at 0.12 to 0.58 of the set gain. The fixed Q 100 resonator attenuates every partial that is not on its centre a second time on each trip. The effective round trip gain of such a partial is a few percent, whatever the knob says.

**Consequence.** Parameter 501 from 0 to 90 %, the loop gain row of the Pressure macro and the ecosystem's 0.18 loop gain lever do nothing that can be heard while a note is held; the loops act as plain narrow filters and not as feedback.

**Evidence.** VoragoVoice at mix 0.15, loop gain 0 / 0.72 / 0.9: loop bus -52.1 / -52.1 / -52.1 dBFS at A1 and -51.7 / -51.7 / -51.7 at E2. Residual of 0.9 against 0: -88.3 and -87.8 dB relative to the output. At mix 0.5 the residual of 0.72 against 0 is -60 to -75 dB over eight keys. Governor gain in these runs 0.34 and 0.49.

**Suggested fix.** The three voice changes of the Ecology Mix finding (governor threshold -24 dB, resonators tuned to the note, RT60 0.1 s, all in vorago_voice.h) bring the residual of 0.72 against 0 at mix 0.5 up to -34.2, -28.8 and -25.5 dB (A1, D#2, F#2). That is a first step; whether the knob then does enough is a listening decision.

**Failing test.** VoragoVoice_LoopGainChangesTheDrone in dsp/tests/unit/systems/vorago_voice_test.cpp: mix 0.5, MIDI 33, 39 and 42, loop gain 0 against 0.72, 20 s; asserts a residual above -40 dB relative to the output over 10 to 20 s (today -74, -58 and -58 dB).

**Verification.** Round 1, confirmed: feedback_ecology.h:2250 feeds back fastTanh(b * govGain), and vorago_voice.h:650-654 leaves the -52 dB governor threshold and the Q of about 100 resonators in place. My VoragoVoice probe (MIDI 33, 39, 42, loop gain 0 / 0.72 / 0.9) got identical output and loop-bus levels, with the residual of 0.72 against 0 at -74 to -89 dB at mix 0.15 and -58 to -74 dB at mix 0.5; at mix 1.0 the level moves by at most 0.25 dB. It shares its root cause and fix with VOR-010.

#### VOR-050 — The six loop filter menus act as a level trim of about 0, -3 or -12 dB, hidden under the drone

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** feedback-ecology | **At:** `dsp/include/krate/dsp/systems/feedback_ecology.h:223-224`

**Problem.** Each loop's filter is followed by a Q 100 band-pass fixed one octave below the filter cutoff (cutoffs 2400 to 420 Hz, resonators 1200 to 210 Hz). Only a few hertz around that centre leave the loop, so the filter type cannot shape a spectrum. At half the cutoff and Q 0.707 the second-order responses are 0.97 (lowpass), 0.69 (bandpass) and 0.24 (highpass).

**Consequence.** The user picks Lowpass, Bandpass or Highpass in six menus and hears no difference; the manual promises that mixing them changes the character. Highpass only turns its loop down.

**Evidence.** VoragoVoice at mix 0.15 with all six loops switched: loop bus LP -52.1, BP -53.5, HP -57.6 dBFS at A1 and -51.7 / -51.8 / -56.2 at E2. Output level identical to 0.1 dB; residual against Lowpass between -50.9 and -57.3 dB relative to the output. Tables: kDefaultLoopCutoffHz {2400, 1700, 1200, 850, 600, 420}, kDefaultLoopResonanceHz {1200, 850, 600, 425, 300, 210}.

**Suggested fix.** In dsp/include/krate/dsp/systems/vorago_voice.h shorten the ecology resonators to RT60 0.1 s and raise the governor threshold to -24 dB, as in the Ecology Mix finding. Measured at mix 0.5, the residual of all Highpass against all Lowpass rises from -42.9 / -32.0 / -21.3 dB to -15.4 / -9.7 / -8.5 dB (A1, D#2, F#2).

**Failing test.** VoragoVoice_LoopFilterModesAreAudible in dsp/tests/unit/systems/vorago_voice_test.cpp: mix 0.5, MIDI 33 and 39, all loops Lowpass against all Highpass; asserts a residual above -20 dB relative to the output over 10 to 20 s (today -42.9 and -32.0 dB).

**Verification.** Round 1, confirmed: Each loop ends in a fixed narrow resonator one octave below its cutoff (feedback_ecology.h:223-224, :255-257), so the SVF mode acts there mainly as one gain figure. My probe with all six loops switched gave loop bus LP/BP/HP of -52.3/-53.3/-55.8 dBFS at A1, output unchanged within 0.1 dB, and residuals against Lowpass of -47 to -58 dB at mix 0.15 and -21 to -43 dB at mix 0.5. The limit is high Ecology Mix: at mix 1.0 the menus change the level by up to about 20 dB on some keys, so they are not hidden there.

#### VOR-051 — Delay wander punches dropouts of up to 20 dB into loops 3 and 6

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** feedback-ecology | **At:** `dsp/include/krate/dsp/systems/feedback_ecology.h:2402-2405`

**Problem.** The delay line moves by a 20 ms crossfade between two taps about 2.27 ms apart. At the 210 Hz centre of loop 6 that step is 0.48 of a period, at the 600 Hz centre of loop 3 it is 1.36 periods, so the new tap arrives in or near opposite phase. The narrow resonator behind the delay has to ring down and build up again with the other sign, which makes a dip on nearly every step.

**Consequence.** A partial carried by loop 6 drops out every 5 to 6 seconds instead of drifting smoothly. It is masked today because the loops are so quiet, except in patches with a very high Ecology Mix; it becomes plain once the loop level is repaired.

**Evidence.** FeedbackEcology at its defaults, mix 1, a steady sine on each loop's centre, 40 ms RMS windows over 290 s: 210 Hz median -22.4, minimum -42.5 dB, 53 dips of more than 6 dB for 55 crossfades; 600 Hz minimum -33.8 dB, 15 dips for 28 crossfades; the other four centres have no such dip. With wander off the level is constant.

**Suggested fix.** dsp/include/krate/dsp/systems/feedback_ecology.h, mapLaneTargets(): after the wander term, quantise the displacement to whole periods of the loop's resonance: per = 1000 / L.resonanceHz; L.targetDelayMs = clamp(L.baseDelayMs + per * round((L.targetDelayMs - L.baseDelayMs) / per), kMinDelayMs, kMaxDelayMs). The two taps are then in phase at the resonance. Measured on a patched copy: 0 dips on all six loops, minimum within 0.4 dB of the median. The crossfade count of the lower loops rises (for example 27 to 223 on loop 4), so tests that count crossfades need a look.

**Failing test.** FeedbackEcology_WanderKeepsResonantLevel in dsp/tests/unit/systems/feedback_ecology_test.cpp: default object at mix 1, a 0.05 sine at kDefaultLoopResonanceHz[5] for 120 s, 40 ms RMS windows after 10 s; asserts that no window is more than 6 dB below the median.

**Verification.** Round 1, confirmed: mapLaneTargets (feedback_ecology.h:2402-2405) moves the delay with no regard to the resonator period, and the delay line crossfades between the two taps ahead of the Q of about 100 resonator. My probe (defaults, mix 1, sine on each centre, 120 s) reproduced it: loop 6 median -52.5, minimum -72.5 dB with 20 dips for 22 crossfades, loop 3 minimum -62.3 dB with 5 dips, and no dips with wander off. It affects one partial in one or two loops and is audible only at high Ecology Mix today.

#### VOR-052 — The colony's feedback lever works backwards: the more energy a feedback agent has, the lower the real loop gain

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-feedback-ecosystem | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2364-2375`

**Problem.** A feedback agent raises two things at once: the loop's own gain (0.72 to 0.90) and the coupling into the next loop (0.06 to 0.36). FeedbackEcology::normaliseRows then scales the whole row down to a sum of 0.95, own gain included. From a lane value of about 0.14 up the added coupling takes more own gain away than the lever adds. The coupling itself brings nothing back: the neighbour loops' Q 100 resonators are half an octave apart. In the published analysis of coupled delay loops the coefficients enter the stability polynomial only through principal minors, that is through closed cycles. In this ring every cycle other than a loop's own one is a product of couplings that pass far off resonance, so the decay of a loop follows its own gain alone, and the scaling lowers exactly that.

**Consequence.** A rich agent is meant to make its loop sustain longer, but it makes it ring shorter. At full lever the loops' 40 dB decay is 3.5 s, against 4.0 s with no agent and 6.0 s for the same own gain without the coupling. Over 6 simulated hours (3 seeds, default depth) the applied own gain is below its resting value 59 % of the time and its correlation with the lever is -0.54. This also explains why larger lever spans changed nothing in Phase 13d (specs/vorago-phase13d-engine-ceilings/tasks.md, T030).

**Evidence.** vorago_voice.h:2366 `loopGainOffset_[l] = loopGainLeverSpan_ * x;` and :2369 `const float c = std::clamp(kRingCouplingBase + couplingLeverSpan_ * x, ...)`; feedback_ecology.h:1823-1825 `const float scale = (g > kMaxTotalLoopGain) ? (kMaxTotalLoopGain / g) : 1.0f; appliedOwnFb_[i] = own * scale;`. Measured in a real VoragoVoice with an injected feedback lane, set gain / applied own gain of loop 1: lane 0.00: 0.720 / 0.720; 0.10: 0.756 / 0.756; 0.177: 0.784 / 0.752; 0.25: 0.810 / 0.726; 0.35: 0.846 / 0.695; 0.50 to 0.85: 0.900 / 0.658. The component's default reverse coupling of 0.04 is also in each row sum (0.90 + 0.36 + 0.04 = 1.30).

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_voice.h: set kCouplingLeverSpan (line 1809) from 0.30f to 0.0f, so the ring stays at kRingCouplingBase and the lever moves only the own gain. The row sum is then at most 0.90 + 0.06 + 0.04 = 1.00 and the applied own gain rises without a reversal from 0.72 to 0.855. Update the default that VoragoVoice_CeilingLeverNeutral expects (getCouplingLeverSpan() == 0.30f) in dsp/tests/unit/systems/vorago_ecosystem_lever_test.cpp. Do not raise kMaxTotalLoopGain. Alternative if the coupling lever must stay: in FeedbackEcology::normaliseRows keep `own` unscaled and scale only the incoming couplings into the remaining budget kMaxTotalLoopGain - own; the row sum bound still holds, but the FR-035 test that expects 0.251471 in feedback_ecology_test.cpp then needs a new value.

**Failing test.** TEST_CASE VoragoVoice_FeedbackLeverRaisesAppliedLoopGain in dsp/tests/unit/systems/vorago_ecosystem_lever_test.cpp: for uniform injected lanes 0, 0.1, 0.25, 0.35, 0.5 and 0.85 (Probe::injectEco) play a note, render 1 s with processStereoBlock, read ecology().getLoopAppliedOwnFeedback(l) for all loops; assert that it never falls from one lane value to the next (margin 1e-4) and that at 0.5 it is at least 0.10 above the value at lane 0. Today it falls from 0.756 to 0.658.

**Sources.** S. J. Schlecht, E. A. P. Habets, On Lossless Feedback Delay Networks, 2016, arXiv:1606.07729, Theorem 2, eq. (17)-(18): the characteristic polynomial depends on the feedback matrix only through its principal minors (full text opened, section III read). The step from there to this ring with filters is our own.

**Verification.** Round 1, confirmed: The lever raises own gain to 0.72+0.18x (vorago_voice.h:2366) and ring coupling to 0.06+0.30x (2369), and FeedbackEcology scales the whole row including own gain to 0.95 (feedback_ecology.h:1822-1828). With the 0.04 reverse coupling the row is 0.82+0.48x, so above x of about 0.27 the applied own gain falls, from about 0.75 to 0.658 at x=1, below the resting 0.72 beyond x of about 0.54. The arithmetic matches the finding's table; I did not re-measure the 40 dB decay times.

#### VOR-053 — The coupling between the feedback loops cannot carry sound at any allowed setting, so the six loops never interact

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-feedback-ecosystem | **At:** `dsp/include/krate/dsp/systems/feedback_ecology.h:257-261`

**Problem.** Each loop ends in a resonator of up to Q 100, and the default centres are half an octave apart (1200, 850, 600, 425, 300, 210 Hz). What loop i sends into loop i+1 lies far outside that loop's few hertz of bandwidth and is cut by about 37 dB before the coupling factor is applied. Published work on coupled delayed-feedback oscillators finds mutual influence between nearly identical systems whose coupling is comparable with their own feedback; here the systems are detuned by about 70 half bandwidths and the coupling is at most 0.5. The round trip gain is below 1, so no loop oscillates on its own either, and there is nothing that could lock or drift against a neighbour.

**Consequence.** The feedback ecology is six independent ringing filters. No locking occurs, but also none of the slow exchange between loops that the coupling matrix, its smoothing and the colony's coupling lever exist for.

**Evidence.** `kDefaultLoopResonanceHz = {1200.0f, 850.0f, 600.0f, 425.0f, 300.0f, 210.0f}`; the voice never calls setLoopResonanceHz or setLoopResonanceRt60. Measured with noise into loop 0 only, tap levels of loops 1 and 2 relative to loop 0: -64.0 and -132.8 dB at coupling 0.06, -49.9 and -104.6 dB at 0.36. With all loops driven at -40 or -12 dBFS, moving the coupling from 0.00 to 0.06 changes the output by 0.00 dB.

**Suggested fix.** Needs a user ruling on the sound. In VoragoVoice::prepare (vorago_voice.h, 'Feedback ecology' block) either set the resonators wider with ecology_.setLoopResonanceRt60 so that neighbours overlap (Q of about 5 cuts a neighbour by about 11 dB instead of 37 dB), or tune pairs of loops within a few hertz of each other with setLoopResonanceHz, so that energy moves slowly between them. If neither is wanted, set the ring coupling and its lever to 0 and drop the claim of an interacting network.

**Failing test.** TEST_CASE VoragoVoice_EcologyLoopsInteract in dsp/tests/unit/systems/vorago_voice_test.cpp: configure a FeedbackEcology with the resonance settings read back from a prepared VoragoVoice, input gain 1 on loop 0 and 0 on the others, ring coupling at VoragoVoice's highest value, 30 s of noise; assert that the tap of loop 1 is above -30 dB relative to loop 0. Today it reads -49.9 dB.

**Sources.** T. E. Murphy et al., Complex Dynamics and Synchronization of Delayed-Feedback Nonlinear Oscillators, 2009, arXiv:0908.0936, section 4 and figure 8: two nominally matched systems synchronise for a limited range of kappa1 + kappa2 centred on 1 (full text opened, section 4 read); S. J. Schlecht, E. A. P. Habets, On Lossless Feedback Delay Networks, 2016, arXiv:1606.07729, Theorem 2, eq. (17)-(18) (full text opened, section III read)

**Verification.** Round 1, confirmed: vorago_voice.h:655-661 installs only a 0.06 ring coupling between resonators that stay half an octave apart, and my probe with noise into loop 0 read loop 1 at -59.5 dB (coupling 0.06) to -43.8 dB (0.5) relative to loop 0, with the output moving 0.001 dB from 0 to 0.06 when all loops are driven. The weakness was noted (Vorago-roadmap.md:280-281, phase 10 spec.md:808-811, which asked for an audible voicing or a recorded reason), and the recorded answer of 3x coupling (0.12, later 0.06) does not deliver it. It is not silent-by-ruling, though widening or retuning the resonators is a sound decision for the user.

#### VOR-055 — The noise filter's own random walk stands still: at the default rate it moves 0.07 octave in 10 minutes instead of 2

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-noise-resonance | **At:** `dsp/include/krate/dsp/processors/stochastic_filter.h:672-687`

**Problem.** The spread of a random walk grows with the square root of time, so a walk that should cross its range in 1 / rate seconds needs a step proportional to sqrt(rate * dt). The code uses a step proportional to rate * dt. The time to cross the range then grows with 1 / rate squared and depends on the update interval: the spread after one second is 0.031 * rate, which gives about 300 s at 1 Hz and about 4 days at 0.03 Hz to reach a spread of 0.55.

**Consequence.** Vorago is the only user of this class and runs it at 0.03 Hz. The second layer of filter movement (1 octave, 2 octaves for Wind) is absent at the default Noise Wander Rate and below. It only wakes up when the knob is near 1 Hz. The outer cutoff lane still moves the filter, so the loss is missing variety, not a static sound.

**Evidence.** 'const float stepSize = 2.0f * changeRateHz_ * walkStepScale_; const float delta = rng_.nextFloat() * stepSize;' with walkStepScale_ = 32 / 44100. Measured over 24 seeds, mean of the largest |walk| within 10 minutes: 0.012 at 0.01 Hz, 0.036 at 0.03 Hz, 0.119 at 0.1 Hz, 0.88 at 1 Hz. 0.036 times 2 octaves is 0.07 octave.

**Suggested fix.** stochastic_filter.h: in prepare() set walkStepScale_ = sqrt(kControlRateInterval / sampleRate_) for every rate (this keeps the spread the same in time at every sample rate without the 44.1 kHz branch), and in calculateWalkValue() use stepSize = std::sqrt(changeRateHz_) * walkStepScale_. nextFloat() is uniform in [-1, 1] with variance 1/3, so the spread after 1 / rate seconds is 0.58, the value of an even spread over the range. Replace the clamp at +/-1 by a reflection (if v > 1 then v = 2 - v, if v < -1 then v = -2 - v, then clamp) so that the value does not stick at the ends. Set the member default of walkStepScale_ to match, and correct the comment and expected44 in walkSpreadAt's tests in stochastic_filter_test.cpp, which must use a change rate near 0.003 Hz to stay clear of the bounds in 30 s. Do it after the Filtered Wind fix, because with the present chain a 2 octave wider sweep only adds more level swing. It changes the Vorago reference render. PAPER CHECK (MIT course 18.366, lecture 2, 2005, section 2: a walk grows with the square root of time): confirmed. Largest excursion in 600 s at 0.03 Hz is 0.03 today and 1.00 with sqrt(rate * dt) and reflection, equal at update rates of 1, 44.1 and 192 kHz. brownian_drift.h already uses the exact update and is right.

**Failing test.** TEST_CASE("StochasticFilter Walk covers its range within a few change periods", "[processors][stochastic]") in dsp/tests/unit/processors/stochastic_filter_test.cpp: prepare at 1000 Hz, Walk mode, change rate 0.03 Hz, 24 seeds, 600 s (20 periods) of silence. Assert that the mean over the seeds of the largest |getModulationValue()| is at least 0.8 (today 0.036) and that no value leaves [-1, 1].

**Sources.** Matthew Lorig, An Introduction to Applied Probability and Stochastic Processes, open lecture notes, arXiv:2611.10948, 2026, section 7.1.2 (the scaled random walk has steps of 1 / sqrt(n) and variance t); section read: https://arxiv.org/pdf/2611.10948

**Verification.** Round 1, confirmed: stochastic_filter.h:677-684 takes a uniform step proportional to rate*dt, so at 0.03 Hz the standard deviation after 600 s is about 0.023 of full scale, against an octave range of 1 or 2 (noise_organism.h:2063). Vorago sets the rate to 0.03 Hz (vorago_voice.h:632), and the 44.1 kHz branch only preserves the old step, not a documented choice of near-stillness. The separate cutoffLane (noise_organism.h:2248) still moves the filter, so the loss is variety rather than a static sound.

#### VOR-056 — The smear remembers how loud a bin was but not its frequency: the tail of a stopped partial is about 19 dB too weak and sounds at wrong pitches

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-smear-cavern | **At:** `dsp/include/krate/dsp/processors/spectral_smear.h:1020-1028`

**Problem.** smearMagnitudes() holds the magnitude of each bin for up to 10 s, but every frame is synthesised with the phase of the newest input frame. While a partial sounds this is right. When it stops, the held magnitude gets the phase of whatever is left in the bin: the sidelobe of another partial, or 0 when the input is digital silence. In a phase vocoder a bin keeps its pitch only if its phase advances by its own instantaneous frequency times the hop. Here it advances by the frequency of the other partial, so the held energy lands at f_other + m * 86.13 Hz (44100 / 512), or at exact multiples of 86.13 Hz after silence, and most of it cancels in the overlap-add.

**Consequence.** Smear Amount and the Fog macro give much less tail than their 3 s to 0.25 s time constants say, and what is left is out of tune with the drone: after a note change, side tones about 18 dB under the new note at Amount 100 %. In the whole engine the sub (still sounding) and the slow release cover the wrong pitches (they are about 28 dB under the mix), so what the listener notices is that the fog hardly lingers. With Decoherence up, the error is masked by the random phase.

**Evidence.** Code: 'spectrum.setMagnitude(k, m + amount * (state[k] - m));  // FR-021'; nothing writes the phase except decohere(). Probe, 44.1 kHz, six harmonics of 110 Hz, 1 s fade to silence, Amount 1, Decoherence 0, read 0.1 to 0.7 s after the end: level -23.9 dB against the steady tone (the one-pole law predicts about -5 dB), strongest peaks 258.5, 172.5, 430.5, 86.0, 344.5 Hz, nothing at 110 or 220 Hz. Crossfade from 110 to 164.8 Hz: new tone -32.2 dB, side tones at 251.0 Hz -49.9 dB and 78.5 Hz -52.2 dB (164.8 +- 86.1). Full VoragoEngine, note 45, sub off, release 500 ms: the 110 Hz partial falls 12 dB per second with Amount 0 and still 11 to 14 dB per second with Amount 1 from the second second on; tau = 1.6 s at 110 Hz means 5.4 dB per second. With the fix below in a scratch copy: -5.0 dB, peaks exactly at 110, 220, 330, 440 Hz; the old note stays at 110 Hz after the change.

**Suggested fix.** spectral_smear.h: add two per-channel tables of numBins_ floats, lastPhase_ and phaseInc_, allocated in prepare() and cleared in prepare(), reset() and handlePoison(). In smearMagnitudes(), in all three branches, with phi = spectrum.getPhase(k) and e = 2*pi*k*hopSize_/fftSize_: if m >= 0.5 * state[k] (the partial is present) store phaseInc_ = e + wrap(phi - lastPhase_ - e) and lastPhase_ = phi, and leave the phase alone. If m < 0.5 * state[k] and amount > 0, set lastPhase_ = wrap(lastPhase_ + phaseInc_) and call spectrum.setPhase(k, lastPhase_) for k in 1 .. numBins_ - 2. Amount 0 must stay an exact identity (track only, write nothing), and the priming frame sets lastPhase_ = phi and phaseInc_ = e. decohere() then works on top as today. Precompute e in a table or wrap it per bin to keep float accuracy. Add the new tables to allocatedBytes_; the test bound of 128 KiB at fftSize 4096 (spectral_smear_test.cpp:453) and the exact byte table at :441 have no room for them, so the new footprint needs a decision. Consider a short blend around the 0.5 threshold if noise input shows extra roughness (noise level moved only from -1.6 to -1.9 dB). PAPER CHECK (Laroche and Dolson, WASPAA 1999, sections 3.1 and 3.5: a peak must advance by its frequency times the hop): keep this fix. Prototype, six harmonics of 110 Hz after a 1 s fade: tail -24.0 dB with 0 % on pitch today, -5.0 dB with 100 % on pitch with it. The peak regions of section 3.2 were worse on abrupt 55 Hz stops (-10.3 against -4.5 dB), so stay per bin. Caveat: in a crossfade from 110 to 164.8 Hz the off-pitch rest rises from -22.4 to -17.4 dB; adding max(0, out - m) as a second phasor at the held phase brings it to -20.1 dB.

**Failing test.** SpectralSmear_TailKeepsPitchAndLevel in dsp/tests/unit/processors/spectral_smear_spectral_test.cpp: six harmonics of 110 Hz for 5 s, 1 s linear fade to digital silence, Amount 1, Decoherence 0, 44.1 kHz. In a 0.6 s Hann window that starts 4096 samples after the fade: RMS within 10 dB of the steady level, the amplitude at 110 Hz at least 20 dB above the amplitudes at 86.13, 172.27 and 258.4 Hz.

**Sources.** Julius O. Smith III, Spectral Audio Signal Processing, W3K Publishing, 2011, section Phase Vocoder (https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html): the signal is rebuilt from its amplitude spectrum and its phase derivative (instantaneous frequency), and the phase fine-tunes each component inside its channel.; J. Laroche and M. Dolson, Improved phase vocoder time-scale modification of audio, IEEE Trans. Speech and Audio Processing 7(3), 1999, pp. 323-332: only the abstract and a second-hand summary were read (synthesis phase = previous phase + hop times instantaneous frequency).; J. Laroche, M. Dolson, New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects, WASPAA 1999, sections 3.1, 3.2 and 3.5; read directly

**Verification.** Round 1, confirmed: smearMagnitudes (spectral_smear.h:945-1030) writes only magnitudes, so a held bin takes the phase of the newest input frame; only decohere() (:1125-1139) writes phase. My probe gives a tail of -23.9 dB, no energy at 110 Hz and peaks at multiples of 86.13 Hz, while phase-4 spec.md:1058 expects the post-onset tail to track tau. The effect scales with Smear Amount (default 0.20) and is partly covered in the engine by the sub and slow releases.

#### VOR-057 — Bloom never grows an octave, even into empty space: silent partials block it, so most children only beat against a partial that already sounds

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-sub-bloom | **At:** `dsp/include/krate/dsp/systems/bloom_engine.h:1433-1439`

**Problem.** The list of ratios that a child must stay 24 cents away from contains every slot below scanEnd with a finite, positive ratio. The amplitude is not tested, although the parent scan a few lines above does skip silent slots. Vorago always passes at least 8 parent slots with the ratios 1 to 8 and sets the slots above the user's partial count to amplitude 0 (vorago_voice.h updateSpectrumTarget). So with a low Richness the octave of a sounding partial is refused because a partial that nobody hears is registered there. In gongs the strongest energy transfer goes to a mode near twice the frequency, and in plates the new partials appear above the ones that sound.

**Consequence.** Low Richness settings (0.10, 0.30, 0.40 and 0.45 in factory presets, one of them commented 'sparse, so the buds stand out') are the only ones where an octave child could be a really new partial, and it never happens. 59 to 66 % of the children land 24 to 50 cents beside a sounding partial, where the ear hears slow beating (0.8 to 1.6 Hz at 55 Hz) and not a new partial. The exact octaves above Richness 0.55 stay blocked by sounding partials; that part is documented (spec Q2, FR-026) and is not this finding.

**Evidence.** Code: `if (!detail::isFinite(r) || r <= 0.0f) { continue; } pushOccupied(std::log2(r));`. Measured with the real BloomEngine, 20,000 seeds, 2 children per event, Vorago's amplitude law: exact octaves 0 of 39,891 children at Richness 0.40 (5 partials), 0 of 39,907 at 0.30, 0 of 39,766 at 0.10. With an amplitude test added to the line above: 22.4 %, 29.1 % and 19.6 % exact octaves; children above the highest sounding partial go from 2.9 % to 33.1 % at Richness 0.40; children within 50 cents of a sounding partial go from 64.2 % to 43.9 %. Richness 0.70 (the default) does not change at all.

**Suggested fix.** dsp/include/krate/dsp/systems/bloom_engine.h, BloomEngine::runEvent, the loop that builds the spacing set (line 1433): also skip a slot with `!detail::isFinite(amplitudes[i]) || amplitudes[i] <= kSilentParentAmplitude`, the same test as the parent scan. Live children are still pushed by the second loop. Update the comment of fillWellSpacedParents in bloom_engine_test.cpp, which says that silent slots are part of the occupancy set. Accepted side effect: when Richness is raised later, a parent can appear on the pitch of a living child until that child fades out.

**Failing test.** TEST_CASE("BloomEngine_SilentPartialDoesNotBlockAnOctave", "[bloom_engine]") in dsp/tests/unit/systems/bloom_engine_test.cpp: capacity 14, 6 child slots, 8 parent slots with ratios 1 to 8, amplitudes n^-2 for n <= 3 and 0 above, relation weights octave 1, fifth 0, neighbour 0; one event for each of 200 seeds. Assert that at least one child is not a fallback and has the ratio 4 or 6 exactly. Today every child is a fallback.

**Sources.** O. Thomas, C. Vergez, C. Touze, Nonlinear phenomena in musical acoustics (handbook chapter, preprint HAL hal-04963751), section 3, Eq. (3) and the text on internal resonance (omega2 close to 2 omega1, 'strong transfer of energy'), and section 5.1 (energy flux from low to high frequencies, higher frequencies appear after a short delay). Read in the preprint.; S. Poirot, S. Bilbao, R. Kronland-Martinet, A Simplified and Controllable Model of Mode Coupling for Addressing Nonlinear Phenomena in Sound Synthesis Processes (preprint, HAL hal-04355480), section 3.2 Eq. (9) and section 7.1 Eq. (33): transfers 'allow the progressive appearance of higher frequency components'. Read in the preprint.

**Verification.** Round 1, confirmed: bloom_engine.h:1433-1439 adds every finite positive ratio below reserveBase() to the spacing set with no amplitude test, although the parent scan at :1418 skips silent slots, and vorago_voice.h:2578-2586 passes slots at and above N(Richness) with amplitude 0. My own BloomEngine probe (5,000 seeds, Vorago's amplitude law) got 0.0 % exact octaves at Richness 0.1, 0.3 and 0.4 and 59 to 66 % of children within 50 cents of a sounding partial. Phase 7 FR-022 ('any partial already present in the array') and the comment at bloom_engine_test.cpp:1711-1713 count silent slots, but nothing argues for refusing a pitch nobody hears; children still spawn above the spectrum at Richness 0.1 and 0.3 (22 to 32 %), so the effect is on the variety of the buds at low Richness only.

#### VOR-060 — Host text entry for continuous parameters is read as a normalized value

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** macros-parameters | **At:** `plugins/vorago/src/controller/controller.cpp:185-193`

**Problem.** The controller overrides getParamStringByValue with plain-unit strings (s, Hz, dB, %) but not getParamValueByString, and every continuous parameter is a base Vst::Parameter, whose fromString scans the typed number straight into the normalized value.

**Consequence.** Typing a value in a host's generic editor or automation lane gives a wrong setting: '20' for Space Decay becomes normalized 20 (the maximum, 60 s) and '-18' for Noise Level becomes the minimum.

**Evidence.** vstparameters.cpp: Parameter::fromString { return wrapper.scanFloat (normValue); }; grep getParamValueByString in plugins/vorago/src: no hit

**Suggested fix.** plugins/vorago/src/controller/controller.cpp: override getParamValueByString, parse the number per ID and convert it with the pack's ToNormalized helper (the inverse of each formatter); leave list parameters to the base.

**Failing test.** TEST_CASE 'Vorago controller: getParamValueByString inverts getParamStringByValue' in plugins/vorago/tests/unit/controller: for every continuous ID at n = 0.25 and 0.75, format, parse back and require the result within the display rounding of n.

**Verification.** Round 1, confirmed: Vorago overrides getParamStringByValue with plain units (controller.cpp:185-205) and has no getParamValueByString, and no RangeParameter is used in plugins/vorago/src. The SDK therefore calls Parameter::fromString (vstparameters.cpp:105-109), which returns the typed number as the normalized value, so typed plain values land at an end of the range. It affects only hosts with text entry on parameters.

#### VOR-062 — The Darkness macro makes no audible change in the default patch and in both tested presets

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_macro_matrix.h:319-336`

**Problem.** The macro's rows darken the cloud tilt, the cavern's loop damping and the smear tilt. At Body Mix 1 the bodies already leave everything above 150 Hz about 40 dB below the fundamental, and the cavern row acts on a late field that is masked. So all three rows work on parts of the sound nobody hears.

**Consequence.** The first macro of a dark-ambient instrument does nothing at any position for a player who starts from the default patch.

**Evidence.** Rows: CloudSpectralTiltDb -4 to -10 dB, CavernDarkness 0.8 to 1.0, SmearTilt 0 to -0.5. Macro 0 to 1, note 36, 30 s: long-term spectrum changes by 0.2 dB (default), 0.2 dB (Wind Through Basalt) and 0.1 dB (Tectonic Floor), centroid stays at 61 / 58 / 46 Hz, level +0.2 / +0.4 / +0.1 dB. Energy above 150 Hz in the default patch: -40.4 dB; with Body Mix 0: -21.5 dB.

**Suggested fix.** VoragoMacroMatrix::kRows: give Darkness a row that acts behind the bodies, on sound that is heard. Candidate: BodyMix lowered by a base change to about 0.6 in the default patch, so that there is a spectrum to darken, and a Darkness row that returns it to 1. Any new default changes the sound and needs the user's ruling; the alternative is a low-pass on the voice sum driven by Darkness.

**Failing test.** TEST_CASE("VoragoProcessor_DarknessMacroIsAudible", "[vorago][macros]") in plugins/vorago/tests/integration/processor_audio_test.cpp: default patch with 1 s stages, note 36, 20 s, Darkness 0 against 1, same seed. REQUIRE a mean difference of the third-octave spectrum (bands within 40 dB of the loudest) >= 2 dB (today about 0.2 dB).

**Verification.** Round 1, confirmed: The three Darkness rows are as stated (vorago_macro_matrix.h:319-336), and specs/vorago-audit/probes/audit_audibility-B-macros.csv shows a long-term spectrum change of only 0.23, 0.18 and 0.09 dB from Darkness 0 to 1 for the default patch and the two presets, with the centroid unchanged. Energy above 150 Hz is about -40 dB on those surfaces. No user ruling covers Darkness; the result is measured on these three patches, not on every patch.

#### VOR-063 — Body Damping does nothing at drone pitches, and three presets store it without effect

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1489-1496`

**Problem.** Vorago passes the knob straight to ContinuousBody, where for every modal material it only scales the loss term b3 * f^2. At 65 Hz this term is about a thousandth of the constant loss b1, and even full damping (33 times b3) adds at most 8 per cent. The knob starts to matter above several hundred Hz, where Vorago has almost no signal.

**Consequence.** The knob is inaudible from 0 to 100 %. The body rows of the Age and Weight macros are empty too. Tectonic Floor, Entropic Hum and Steam Vent store values that are not heard.

**Evidence.** continuous_body.h:2380 `return p.damping.b3 * (1.0f + (kDampingB3Scale * damping_));` with kDampingB3Scale 32, b1 0.45 to 1.6 and b3 8e-8 to 9e-7 for the dark modal materials, decay rate b1 + b3 * f^2. Full travel at note 36: level 0.1 dB, spectrum 0.03 dB, residual -39.7 dB. Presets with the value back at default: Tectonic Floor -57.5 dB, Entropic Hum -55.2 dB, Steam Vent -40.4 dB.

**Suggested fix.** vorago_voice.h: let Body Damping also shorten the bodies' ring. Keep bodyResonanceBase_ and bodyDampingBase_ and pass setResonance(bodyResonanceBase_ * (1 - 0.6 * max(0, damping - 0.25) / 0.75)) to both bodies from setBodyDamping and setBodyResonance, so the default 0.25 stays unchanged. getBodyResonance() returns the base.

**Failing test.** TEST_CASE("VoragoVoice_BodyDampingShortensTheRing", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: body mix 1, note 36, damping 0.25 against 1, short release; REQUIRE the time to fall 30 dB after the envelope has ended to be at least 30 % shorter at damping 1.

**Verification.** Round 1, confirmed: setBodyDamping only forwards to ContinuousBody::setDamping (vorago_voice.h:1489-1496), which for modal materials only scales b3 (continuous_body.h:2377-2380), negligible against b1 at drone frequencies. My note-36 render at body mix 1, damping 0.25 against 1.0, gave the same held level (-24.30 / -24.28 dB), an identical release tail and a residual of -45.5 dB. The law is the shared component's, but Vorago exposes it as a knob and macro target that has no audible effect at drone pitches.

#### VOR-065 — Factory presets differ by 30 dB in loudness at the same key

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/vorago_preset_defs.h:861`

**Problem.** The Master Gain of a preset is only lowered where a render came near the peak limit; nothing aligns the loudness of the bank. Most presets leave it at the default.

**Consequence.** Stepping through the browser goes from nearly silent to very loud. Loud, note 36, LKFS: Stone Gravity -10.9, Dead Air -11.7, Monolith -15.0, Singing Colony -15.2. Quiet: Endless Descent -40.5, Cathedral Void -37.6, Glass Well -35.1, Lightless -32.2.

**Evidence.** Seconds 20 to 30 of a held note 36, bank median -26.4 LKFS; only presets that reached their level before 20 s are named. Notes 36 + 43: Stone Gravity -8.6, Endless Descent -36.2. Line 861 is one of the re-levels made against a peak, `{kMasterGainId, 0.47203044}, // 0 -> -0.5 dB`. Feedback Mire (-57.4) and Feeding Loops (-67.1) are far lower for another reason: their Ecology Mix of 0.9 to 0.95 (feedback-ecology.json, first finding).

**Suggested fix.** After the sound fixes of this audit, level the bank in tools/vorago_preset_defs.h: set kMasterGainId per preset so that seconds 30 to 60 of note 36 read -22 LKFS +- 4 dB, within the peak limit already in use. Master Gain can add only 6 dB, so for quiet presets also raise the source that is turned down. Regenerate the presets with tools/vorago_preset_generator.cpp.

**Failing test.** TEST_CASE("Vorago_FactoryPresetLoudness", "[vorago][presets][long]") in plugins/vorago/tests/integration/preset_sweep_test.cpp: render every factory preset through the Processor, note 36 for 60 s, K-weighted level of the last 30 s; REQUIRE every preset within 6 dB of the bank median.

**Verification.** Round 1, confirmed: audit_audibility-A-presets.csv has klate from -10.9 (Stone Gravity) to -42 LKFS, excluding the two near-silent presets, and only four presets set Master Gain (vorago_preset_defs.h:468, 687, 861, 1134); I found no loudness-levelling rule in the phase specs. Because the presets swell for minutes I rendered six again at 170-180 s: Dead Air -12.7, Stone Gravity -14.6, Glass Well -26.0, Lightless -28.0, Endless Descent -36.5, Cathedral Void -36.6 K-weighted. The spread is therefore about 24 dB once settled rather than 30, still plainly audible when stepping through the browser.

#### VOR-066 — The Comb Freq knob does nothing above 1000 Hz but displays up to 19845 Hz

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `plugins/vorago/src/parameters/noise_params.h:54`

**Problem.** The parameter runs from 20 to 19845 Hz, but the organism and the comb bank both clamp the comb delay to at least 1 ms, which is 1000 Hz. Everything above 1000 Hz gives the same comb. Spread also collapses there, because both combs sit on the same 1 ms delay; at 100 % spread this starts at 707 Hz.

**Consequence.** The upper 43 % of the knob's travel (log scale) has no effect while the display shows a rising frequency. The Spread knob is dead there too.

**Evidence.** kNoiseCombMaxHz = 19845.0 against s.combBaseDelayMs[n] = std::clamp(1000.0f / hz, 1.0f, config_.maxCombDelayMs) in noise_organism.h:1697. Measured comb pairs: 300 Hz at 35 % gives 300.0 / 348.6 Hz; 1000, 2000, 6000 and 19845 Hz at 0, 35 and 100 % all give 1000.0 / 1000.0 Hz. Renders at 1000 and 5000 Hz have the same level and band figures.

**Suggested fix.** noise_params.h: set kNoiseCombMaxHz = 1000.0, which is TimeVaryingCombBank::kMaxFundamental, and static_assert it against that constant. loadNoiseParams() already clamps the stored Hz, so old states above 1000 Hz load with the sound they have today. Recompute the normalized comb values in tools/vorago_preset_defs.h and param_table_expected.h so that each keeps its Hz. Recorded host automation of these four parameters changes meaning, so mention it in the changelog. Lowering the 1 ms floor instead would change the shared comb bank.

**Failing test.** TEST_CASE("Vorago noise comb frequency is live over the whole range") in plugins/vorago/tests/unit/param_denorm_test.cpp: for normalized 0.5, 0.7, 0.9 and 1.0, denormalize kNoiseSlot0CombFundamentalId, push the Hz value into a NoiseOrganism with wander off and spread 0, render 64 samples, and assert that 1000 / getCombCurrentDelayMs(0, 0) is within 1 % of the displayed Hz. Today it fails from 0.6 upwards.

**Verification.** Round 1, confirmed: The parameter maps to 20-19845 Hz (noise_params.h:54,155-162) but noise_organism.h:1697-1698 clamps 1000/hz to at least 1 ms, and the comb bank clamps the same (timevar_comb_bank.h:533), so every comb at or above 1000 Hz gets the same base delay and Spread does nothing there. That is ln(992.25/50)/ln(992.25), about 43% of the knob travel. The phase-12 spec (C-6) chose 19845 from the resonator ceiling and does not account for this floor.

#### VOR-069 — The ecosystem's noise lever sits at its maximum, so Noise Level plays 11 dB high and its top 12 dB is dead

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1881-1886, 2334-2339`

**Problem.** The voice adds up to +12 dB from the ecosystem to the Noise Level and clamps the sum to +12 dB. At the default ecosystem depth of 0.85 this offset averaged +11.4 dB over a 30 s window, so it works as a fixed boost instead of a movement.

**Consequence.** A Noise Level of -18 dB plays at about -6.6 dB, and 0, +6 and +12 dB sound the same. Above about -6 dB more noise does not make the noise part of the mix louder either: the whole voice gets 2 to 3 dB quieter.

**Evidence.** const float t = std::clamp(noiseLevelBaseDb_ + noiseLevelOffsetDb_[s], -96.0f, 12.0f); kNoiseLevelLeverSpanDb = 12.0f. Measured 20 to 50 s after the note, depth 0.85, wake 1, mean level written to slot 3: knob -18 gives -6.6 dB, -6 gives 5.4 dB, 0 gives 11.4 dB, +6 and +12 give 12.0 dB. Voice RMS at knob -96 / -18 / 0 / +6 / +12 dB: -19.80 / -20.62 / -22.20 / -22.17 / -22.08 dBFS. At depth 0 the written level equals the knob.

**Suggested fix.** vorago_voice.h, applyIdentityLanes(): make the noise offset swing around the knob, for example kNoiseLevelLeverSpanDb * (shapeLeverInput(...) - slow average), where the average is a one-pole of about 30 s per slot that reset() clears. The knob then shows the mean level and the lever keeps its movement. To keep the presets' loudness, add about 11 dB to their stored Noise Level where the depth is high. The user has to choose between this and a documented fixed boost.

**Failing test.** TEST_CASE("VoragoVoice_NoiseLevelKnobIsLiveAtDefaultDepth", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: default VoragoVoice, note 55 Hz, 50 s. Average noise().getSourceLevel(2) from 20 to 50 s for setNoiseLevelDb(0) and setNoiseLevelDb(12). Assert a difference of at least 6 dB, and that the average for -18 dB is within 4 dB of -18. Today the difference is 0.6 dB and the average is -6.6 dB.

**Verification.** Round 1, confirmed: vorago_voice.h:2335-2338 adds 0..+12 dB of ecosystem lever to the base and :1882 clamps to +12 dB; the lever is deliberate (13b/13c spans raised to caps), but losing the knob's range is not a recorded decision. My own VoragoVoice probe at defaults reproduces the mean written level (-18 gives -6.55, 0 gives +11.45, +6 and +12 both give 12.00 dB) and voice RMS falling from -20.1 to -22.3 dB as the knob rises from -18 to 0 dB.

#### VOR-070 — A seed change while sounding puts a click into the cavern reverb

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** process-threads | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:961-967`

**Problem.** pushEngParams() calls cavern_->setSeed() on a live reseed. CavernVerb::reseed() reaches AetherReverb::reseedStreams(), which reset()s the delay drift, breath and tide walks, so their values snap to the start value under a ringing field. The user's ruling Q6 accepts an audible re-organisation of the drone, not a click.

**Consequence.** A tick in the output at every preset change or Seed step with a different seed while a note sounds.

**Evidence.** `void setSeed(std::uint32_t seed) noexcept { seed_ = seed; reseed(); }`. Probe with the real Processor, drone at -35 dBFS: the largest second difference is 0.00002 in the 4 s before, and 0.0016, 0.0025 and 0.0048 after a change to seed 5, 9 and 13 (80 to 240 times). Each of the four reseed calls alone: cavern_->setSeed() gives 0.00237 and 0.00484, 1943 samples after the change; engine setSeed(), rewindIdleVoices() and rebuildMatrixFromSeed() leave it at 0.00001.

**Suggested fix.** Add to CavernVerb (and AetherReverb) a live variant of setSeed() that stores the seed and re-seeds every random generator without the reset() calls on damper_, drift_, breath_ and tide_, so the walks go on from their current value. In Processor::pushEngParams() (plugins/vorago/src/processor/processor.cpp:804-815) call it when engine_->getRenderingVoiceCount() > 0, and keep today's setSeed() when nothing sounds, so a silent instance still equals a fresh one (SC-014 (4)).

**Failing test.** TEST_CASE("Vorago_SeedChangeWhileSoundingHasNoClick", "[vorago][integration]") in plugins/vorago/tests/integration/seed_test.cpp: 48 kHz, stage times 500 ms, noteOn 45, render 20 s, send kSeedId = 13/15, render 0.5 s; assert that max |x[i] - 2x[i-1] + x[i-2]| after the change is below 4 x the maximum of the 4 s before (today about 240 x).

**Verification.** Round 1, confirmed: processor.cpp:813 calls CavernVerb::setSeed live, and reseed() resets the dampers and, through aether_reverb.h:3280-3292, the breath, tide and drift walks (cavern_verb.h:961-967). My probe on a held 98 Hz sine gave a second difference 60 to 290 times the prior maximum after setSeed alone. The AetherReverb comment (aether_reverb.h:2560-2568) accepts a drift discontinuity, but Vorago's Q6 ruling accepts an audible re-organisation, not a tick, and it occurs only on a seed change while sounding.

#### VOR-073 — Decoherence smears the sub and the whole low end: stereo bass and a flutter of 10 dB and more

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** sub-smear | **At:** `dsp/include/krate/dsp/processors/spectral_smear.h:1125-1139`

**Problem.** The sub is added as one mono signal and then goes through the smear, which adds an independent random phase per frame and per channel to every bin from 1 up. Nothing exempts the low bins, so the mono bass is lost one stage after it is made.

**Consequence.** A sub line becomes partly uncorrelated between left and right and its level flutters from frame to frame. At the default 0.20 it is mild; with the Entropy or Fog macro up, or Decoherence at 1 as in the preset Smeared Horizon, the bass is as loud in the side as in the middle and swings by 9 to 14 dB many times per second, which is a wobble on speakers and a loss of about 3 dB in mono.

**Evidence.** Code: 'for (std::size_t k = 1; k + 1 < numBins_; ++k) { spectrum.setPhase(k, spectrum.getPhase(k) + amount * kPi * rng.nextFloat()); }' with rng_[ch]; order in vorago_engine.h:1410-1412 is sub_.processBlock, then smear_.processBlock. Measured with identical L/R sines through SpectralSmear (2048, 44.1 kHz), side/mid and swing of short-term RMS: 41.2 Hz d=0.2: -17.6 dB, 1.0 dB; d=0.5: -8.1 dB, 5.9 dB; d=0.75: -2.5 dB, 9.8 dB; d=1: -0.2 dB, 8.9 dB; 32.7 Hz d=1: 0 dB, 14.3 dB.

**Suggested fix.** spectral_smear.h, decohere(): use amount_k = amount * w_k, with w_k = 0 below 90 Hz, 1 above 180 Hz and a smoothstep in log frequency between (table of numBins_ filled in prepare()). Still draw one random number per bin so the stream is unchanged. The makeup gain must become per bin: multiply each bin's magnitude by coherenceMakeup(amount_k) in decohere() and drop the time-domain gain in writeHopToFifo(), or the low end gets up to +6 dB too loud. Make the corner a prepare-time config field that Vorago sets, default off, so the component's own tests keep their meaning.

**Failing test.** SpectralSmear_LowEndStaysMono in dsp/tests/unit/processors/spectral_smear_test.cpp: identical 41.2 Hz sines in L and R, decoherence 1, corner on: side/mid below -40 dB and short-term RMS swing below 0.5 dB, level within 0.5 dB of the input; a 1 kHz sine keeps side/mid above -3 dB.

**Verification.** Round 1, confirmed: decohere() perturbs every bin from 1 up with a per-channel stream (spectral_smear.h:1135-1138), and the engine runs the sub before the smear (vorago_engine.h:1410-1412). My probe on mono 41.2 Hz gives side/mid -17.7 / -8.1 / +0.1 dB and 100 ms swing 0.7 / 3.7 / 7.3 dB at decoherence 0.2 / 0.5 / 1. The stage order and stereo decorrelation are specified, but no spec says the bass should lose mono coherence; it is mild at the default and large only when Decoherence is raised.

#### VOR-075 — Playing the same key again late in its release jumps to full level in 20 ms and skips the attack

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1020-1028`

**Problem.** The envelope is in Legato mode: a gate during Releasing goes straight to Sustaining, which glides to the sustain level with the 5 ms sustain smoother (kSustainSmoothTimeMs), however far the release has come. The comment argues against a restart of the attack, but a restart from the current level would not drop the note.

**Consequence.** With a 20 s attack and a 45 s release, the same key gives an instant onset at 35 s after the release and a full 20 s fade-in from silence at 44 s. The instrument never shows which of the two comes.

**Evidence.** multi_stage_envelope.h:113-120 'state_ = MultiStageEnvState::Sustaining; currentStage_ = sustainPoint_;'. Measured, default envelope, note held 61 s, released, played again: after 20 s the envelope goes 0.0140 -> 0.8500 within 20 ms and the voice from -36.2 dB to -15.7 dB in 1.5 s; after 35 s 0.0006 -> 0.8500 and -76.3 -> -15.4 dB; after 44 s the envelope is Idle and the attack starts from 0 (-93 dB after 1.5 s).

**Suggested fix.** vorago_voice.h noteOn(): when mse_ is Releasing, set attackStartLevel_ = mse_.getOutput(), then call mse_.setRetriggerMode(RetriggerMode::Hard), mse_.gate(true), mse_.setRetriggerMode(RetriggerMode::Legato). Stage 0 then rises from the current level (enterStage uses output_ and shapeAttack uses e0). A gate while Running or Sustaining stays Legato. A design choice: ask the user first.

**Failing test.** TEST_CASE("VoragoVoice_RetriggerInReleaseRisesFromTheCurrentLevel", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: attack 2 s, release 4 s; release, wait until getEnvelopeOutput() < 0.05, noteOn, render 20 ms: the output must be < 0.06 and must not fall, and it must reach stage level 1.0 after 2 s.

**Verification.** Round 1, confirmed: multi_stage_envelope.h:111-119 sends a Legato gate in Releasing straight to Sustaining, and voice_allocator.h:238-243 and :830-838 reuse the releasing voice for the same key. My probe reproduces env 0.0006 to 0.85 within 20 ms (RMS -62.6 to -10.7 dB) at 35 s, while at 44 s the envelope is Idle and the full attack runs. Legato is documented (phase-10 plan.md:1341) only as avoiding an attack restart, not as a jump to full level.

#### VOR-076 — Turning Body Mix down raises the voice by 15 dB, into the limiter

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:1511-1518`

**Problem.** The body's wet signal is levelled by its AGC, the dry signal is the raw excitation bus behind the 34.5 dB wet gain of the resonance network and the 30 dB make-up of the ecology. The equal-power mix joins them without any level match.

**Consequence.** Body Mix works as a loudness control: at 50 % a single voice is 12 dB louder than at 100 %, at 0 % its peaks are 10 dB over full scale, so the limiter at the end works all the time. Six preset rows in tools/vorago_preset_defs.h set Body Mix between 35 and 60 %.

**Evidence.** continuous_body.h:4126 'outLeft[s] = substituteNonFinite((dryGain * substituteNonFinite(inLeft[s]))'. Measured, one voice, defaults with 5 ms stages, 65.4 Hz, velocity 1, seconds 15-30: mix 1.00: -14.5 dB RMS, peak -5.9 dBFS; 0.75: -7.2 dB; 0.50: -2.2 dB, peak +8.0; 0.25: +0.1 dB; 0.00: +0.9 dB, peak +10.7 dBFS.

**Suggested fix.** continuous_body.h: append setDryTrimDb(float) (default 0 dB, Seraphis unchanged) that scales dryGain in renderSub(); vorago_voice.h prepare() sets about -15 dB on both bodies from a named constant that a measurement over notes 24-60 fixes. The presets with Body Mix below 100 % change in level and need a loudness check.

**Failing test.** TEST_CASE("VoragoVoice_BodyMixKeepsTheLevel", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: RMS over 10 s at Body Mix 0, 0.5 and 1 for notes 36 and 48; all within 4 dB of mix 1.

**Verification.** Round 1, confirmed: continuous_body.h:4126 crossfades the raw excitation bus against the levelled body output with no level match, and vorago_voice.h:1511-1518 only forwards the mix. My probe reproduces -14.1 dB RMS at mix 1, -2.5 dB (peak +7.8 dBFS) at 0.5 and +0.4 dB (peak +10.6) at 0 for one voice before the engine sum gain; factory presets use 0.30 to 0.60.

#### VOR-087 — Below Event Rate 0.30x the slow scheduler is a fixed 600 s metronome

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2451-2452`

**Problem.** 180-600 s divided by a scale of 0.30 or less lies wholly at or above the scheduler's 600 s ceiling, so both bounds collapse to 600 s.

**Consequence.** From 0.10x to 0.30x the knob no longer changes the slow events, and their spacing loses all randomness (Teeming ships at 0.14x).

**Evidence.** kMaxIntervalSeconds = 600.0f; measured at 0.1x over 8 h: 47 slow intervals, minimum 600.0 s, median 600.0 s, maximum 600.0 s.

**Suggested fix.** slow_event_scheduler.h: raise kMaxIntervalSeconds to 6000.0f, which covers 600 s / 0.1, and update the edge-case test that pins 600.

**Raised from low.** From 0.10x to 0.30x the Event Rate knob does not change the slow events and they become a fixed 600 s period with no randomness; a factory preset (Teeming, 0.14x) sits in this range.

**Verification.** Round 1, confirmed: applyEventRateScale divides 180-600 s by the scale (vorago_voice.h:2447-2452) and setIntervalRange clamps both bounds to 600 s (slow_event_scheduler.h:155, 238-241), so at 0.30x or less both collapse to 600 s; Event Rate reaches 0.1. The comment at vorago_voice.h:720 notes 600 s as the ceiling for scale 1 only, not this collapse. It affects the slow scheduler's period only: the fast scheduler (20-90 s) still follows the knob, and event envelopes and targets stay random.

#### VOR-091 — Lowering Polyphony while notes ring makes the released voices swell

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** engine-ghosts | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:616`

**Problem.** The sum gain 1/sqrt(polyphony) moves to its new value in 100 ms while the voices that were cut off still ring for their full release.

**Consequence.** Polyphony 6 to 1 with six notes held: the output rises from -23.1 to -18.5 dB rms within 0.4 s, just when notes are being dropped.

**Evidence.** `sumGain_.setTarget(sumGainForPolyphony(polyphony_));` with kSumGainSmoothMs = 100.0f; measured on the default patch after 45 s.

**Suggested fix.** vorago_engine.h setPolyphony(): while orphanTail_ is not 0, hold the old lower gain and move the target when the last orphan has finished.

**Raised from low.** Wrong level: lowering Polyphony with notes ringing raises the output by about 4.6 dB within 0.4 s.

**Verification.** Round 1, confirmed: setPolyphony releases the cut voices with noteOff and retargets the sum gain to 1/sqrt(N) at once (vorago_engine.h:603-616, 100 ms smoother at :257), and the one gain multiplies the whole voice bus including the orphan tails (:1376-1379), so 6 to 1 raises them by up to 7.8 dB. Spec FR-043 asks only for a ramp to avoid a click and does not consider the swell. It needs Polyphony to be lowered while notes sound, an uncommon action.

#### VOR-101 — Envelope Stage 4 Time is inaudible

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:337-341`

**Problem.** Stage 4 only moves the level from 0.92 to 0.85 (0.7 dB), and the bodies' automatic gain then removes that.

**Consequence.** The knob does nothing a listener can hear; Stage 2 and 3 are close to it.

**Evidence.** kDefaultStageLevels{1.00f, 0.80f, 0.92f, 0.85f, ...}; full travel of Stage 4 Time: level 0.1 dB, residual -43.5 dB.

**Suggested fix.** vorago_voice.h: apply the envelope behind the bodies (see the velocity finding in voice-body.json) and widen the fixed stage levels, for example 1.0 / 0.6 / 0.85 / 0.7.

**Raised from low.** Dead control: full travel of Envelope Stage 4 Time changes the level by 0.1 dB.

**Verification.** Round 1, confirmed: Stage 4 Time is stage index 3 (envelope_params.h:64, 160-161), which only moves the level from 0.92 to 0.85, or 0.7 dB (vorago_voice.h:337-341), over up to 120 s, starting 95 s into a default note. The probe shortens the other stages to 1 s so the stage is reached (audit_audibility.cpp.txt:505-506) and reads levMove 0.0, resid -43.5 dB (results line 811). The stage levels are a spec choice (FR-014), but nothing documents that the exposed knob is inaudible; the share of the body AGC in hiding it was not isolated.

#### VOR-106 — A sub tone set to -60 dB (off) becomes audible when Sub Level Offset is raised

**Severity:** medium (reported as low) | **Verdict:** CONFIRMED | **Hunter:** sub-smear | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:962`

**Problem.** The offset is added in dB before the component checks for the exact fader bottom, so a base of -60 no longer means off.

**Consequence.** With the offset at +24 dB a tone the user turned off plays at -36 dB.

**Evidence.** 'sub_.setToneLevelDb(tone, subToneBaseDb_[tone] + subToneOffsetDb_);' against 'return (db <= kMinToneLevelDb) ? 0.0f : dbToGain(db);' (subharmonic_engine.h:978).

**Suggested fix.** In setSubToneLevelDb and applySubToneLevels pass kMinToneLevelDb unchanged when the base is at or below it.

**Also reported as.** macros-parameters: A sub tone set to -60 dB (off) comes back when an offset or macro is positive. The offset (parameter 600, Weight, Mass) is added to the base before the component's mute test at <= -60 dB. Fix proposed there: Keep a base at kMinToneLevelDb muted whatever the offset.

**Raised from low.** Trap: a sub tone the user turned off (-60 dB) sounds again when Weight, Mass or Sub Level Offset adds a positive offset.

**Verification.** Round 1, confirmed: setSubToneLevelDb and applySubToneLevels pass base plus offset (vorago_engine.h:962, 1605-1608), while the exact mute applies only when the clamped sum is at or below -60 dB (subharmonic_engine.h:643, 978), so a -60 base with offset +24 plays at -36 dB; the positive Weight and Mass macro rows unmute it too (vorago_macro_matrix.h:538-546, 756-764). The phase 14 spec (line 288) notes this arithmetic when describing preset ablation but gives no ruling that a tone turned fully down should return.

#### VOR-F101 — A Body Mix change clicks: the dry and wet gains move in 64-sample stairs, heard when a preset with another mix is loaded under a held note

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/continuous_body.h:4083-4084`

**Problem.** renderSub() reads the equal-power dry and wet gains once per sub-chunk and holds them for 64 samples. mixSmoother_ has a 20 ms setting (time constant about 4 ms) and is advanced by 64 samples at a time, so the first stair is about 28 % of the whole move in one sample. Leaving mix 1, the dry gain goes from 0 to about 0.3 in that one sample. In Vorago the dry input of the body is about 15 dB louder than its wet output (VOR-076), so this stair is a step of 3 to 6 times the largest sample step of the drone. It is the same held-gain pattern that SER-100 (low) lists for Cloud Mix and the bypass in Seraphis; Body Mix was not measured there, and Vorago makes it loud.

**Consequence.** A clear click when Body Mix jumps (host automation, a click on the knob) or when a preset with another Body Mix is loaded while a note sounds. Six factory presets store 0.30 to 0.60 (Dead Air, Resonant Shaft, Singing Colony and others), all others run at 1.0. The early reflections repeat the click.

**Evidence.** Code: `equalPowerGains(std::clamp(mixSmoother_.getCurrentValue(), kMinMix, kMaxMix), dryGain, wetGain);` outside the sample loop, `mixSmoother_.advanceSamples(kControlChunkSamples);` in the control step. Probe through the real Processor, 48 kHz, note 36 held 60 s, largest sample step compared with the same render without the change and with the settled sound after it. Default patch, mix 1.0 to 0.3: one-sample step 0.0130 (3.4x), energy above 5 kHz in a 5 ms frame -64.6 dBFS (+37 dB). Weighted Deep, mix 0 to 1: step 0.0544 (3.9x). Preset loads from the default patch: Resonant Shaft step 0.031 (4.2x), Dead Air 0.038 (4.8x); from Weighted Deep: 0.042 (6.3x) and 0.033 (3.5x). With the fix below in a scratch copy: Weighted Deep to Resonant Shaft 0.76x, to Dead Air 0.98x, to Singing Colony 1.72x -> 0.91x; default patch Body Mix max to min, energy above 5 kHz -70.4 -> -100.1 dBFS.

**Suggested fix.** continuous_body.h: add a member `float mixPrev_ = kDefaultMix;`. In controlStep(), directly before `mixSmoother_.advanceSamples(kControlChunkSamples);`, set `mixPrev_ = mixSmoother_.getCurrentValue();`. At every place that snaps mixSmoother_ (the snapToTarget() in reset, snapSmootherIfNonFinite) set mixPrev_ to the snapped value. In renderSub(): if mixPrev_ differs from the current value, compute the two equal-power gains for mixPrev_ as well, and inside the sample loop interpolate both gains linearly with t = ((sampleCounter_ % kControlChunkSamples) + s + 1) / kControlChunkSamples. Using the absolute chunk position keeps the output independent of the block size. When the two values are equal, keep today's constant-gain path, so a settled mix stays bit-identical (also mix 0, the pass-through identity). The Cloud Mix gains (SER-100) can take the same change.

**Failing test.** Vorago_BodyMixJumpIsClickFree, plugins/vorago/tests/integration/continuity_test.cpp: default patch through VoragoTest::ProcessorFixture, 48 kHz, note 36 held 30 s, then Body Mix (1003) 1.0 to 0.3 in one block. Asserts that the largest one-sample step in the 200 ms after the change is at most 1.5 times the larger of (the same window of a render without the change, the last second of a 4 s render after the change). Reads about 3.4 today, about 1.0 after the fix. Second section: setState with the component state of the factory preset Resonant Shaft under the same held note, same bar (4.2 today).

**Verification.** Round 1, confirmed: renderSub reads mixSmoother_ once, outside the sample loop (continuous_body.h:4083), and the smoother advances 64 samples per control step (4391), so the first stair is about 28 % of the move; Vorago fans Body Mix straight to both bodies (vorago_voice.h setBodyMix) with nothing smoothing ahead of it. My probe of ContinuousBody alone, mix 1.0 to 0.3 on a 65 Hz sine, shows a one-sample step of 0.030 against 0.0001 before, then smaller stairs every 64 samples; I did not re-run the plugin-level ratios or preset figures. The code and fix sit in the shared continuous_body.h (Seraphis audit territory, same pattern as SER-100), though Vorago's loud dry path makes it matter here.

#### VOR-F102 — Pressure jumps burst: the output drive and its make-up gain ramp along curves that do not cancel, up to +8 dB for a few milliseconds

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:1254-1266, 1456-1462`

**Problem.** setOutputDriveDb() sends the gain d to the drive smoothers of the tape saturators and 1/d to makeupSm_. Both are one-pole ramps in linear gain with the same 5 ms. The product of a ramp from 1 to 8 and a ramp from 1 to 1/8 is not 1: half way it is 4.5 x 0.56 = 2.5, which is +8 dB. The comment calls the drive makeup-compensated, but this only holds when both ramps have settled.

**Consequence.** A loud tick in the output stage, after the reverb, when Pressure (macro 106) or channel pressure (ID 5) jumps by a large amount in either direction, and on every load of or away from the factory preset Pressure Front (Pressure 1.0) under a held note. Small steps are harmless: a jump to 0.25 gives no larger sample step than the drone itself, which is why the 1/64 steps of continuity_test.cpp pass.

**Evidence.** Code: `makeupSm_.setTarget(dbToGain(-outputDriveDb_));`, `satL_.setDrive(outputDriveDb_);` (driveSmoother_ target dbToGain(+dB), same kDefaultSmoothingMs), and `const float g = makeupSm_.process(); l[done + i] *= g;`. The matrix row Pressure -> OutputDriveDb has amount 18 dB. Real Processor, 48 kHz, note 36 held 60 s. Default patch, Pressure 0 to 1: largest sample step 0.0087 = 11.2x the drone's, energy above 800 Hz -44.4 dBFS (+57 dB) for a drone at -26 dBFS; the 1 ms level rises from -27 to -19 dBFS. Pressure 1 to 0: 6.6x. Channel pressure 0 to 1: 8.7x. Loud preset Weighted Deep, Pressure 0 to 1: step 0.0252 = 6.6x, -35.0 dBFS above 800 Hz. Preset load Weighted Deep to Pressure Front: 7.4x, -34.6 dBFS. With the reciprocal make-up below in a scratch copy, default patch: 0 to 1 gives 2.05x and -62.3 dBFS, 1 to 0 gives 1.15x and -81.0 dBFS, channel pressure 1.7x and 1.1x; Weighted Deep to Pressure Front 2.8x and -48.3 dBFS.

**Suggested fix.** vorago_engine.h: let makeupSm_ follow the drive gain itself and divide by it. Change all three writes (prepare() snapTo, setOutputDriveDb() setTarget and snapTo) from dbToGain(-outputDriveDb_) to dbToGain(outputDriveDb_), and in processOutputStage() use `const float g = 1.0f / makeupSm_.process();`. Settings and smoothing time are those of the saturator's driveSmoother_, so the product is 1 at every sample; the 0 dB short-circuit stays as it is. This removes the burst; what is left is the corner at the start of the 5 ms ramp of an 18 dB drive move into the tanh. To bring that down too, smooth the dB value of the drive in the engine first (a one-pole of about 30 ms, advanced per 64-sample slice, feeding setDrive and makeupSm_). Correct the comment above setOutputDriveDb().

**Failing test.** VoragoEngine_OutputDriveMakeupCancelsWhileRamping, dsp/tests/unit/systems/vorago_engine_test.cpp: call processOutputStage() on a 110 Hz sine at -40 dBFS with output saturation 0, settle, then setOutputDriveDb(18) and render 50 ms. Asserts that the output stays within 0.2 dB of the same render without the drive change, compared sample by sample as a difference below -70 dBFS (today the envelope overshoots by about 8 dB for a few ms). Repeat for 18 to 0 dB. Second test Vorago_PressureJumpIsClickFree, plugins/vorago/tests/integration/continuity_test.cpp: default patch, note 36 held 30 s, macro 106 from 0 to 1 in one block; the largest sample step in the next 200 ms is at most 2.5 times that of the render without the change (11.2 today, 2.05 with the reciprocal make-up alone).

**Verification.** Round 1, confirmed: setOutputDriveDb ramps the saturator drive gain and a separate makeup smoother toward reciprocal targets with the same 5 ms one-pole in linear gain (vorago_engine.h:1258-1265, tape_saturator.h:241), so their product is not 1 during the ramp, and the macro matrix adds no smoothing. My probe through VoragoEngine::processOutputStage at output saturation 0 shows the envelope overshooting by 6.9 dB (0 to 18 dB) and 9.0 dB (18 to 0 dB) for a few ms. It needs a large single-step jump of Pressure or channel pressure, or a preset load under a held note.

#### VOR-F103 — Turning the last sub tone off ends in a click: the sub chain is cut while its filters still ring

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/subharmonic_engine.h:1146-1169`

**Problem.** When the level ramps of all three sub tones have reached 0 (50 ms), the next control step resets the low-pass and the 18 Hz high-pass and skips the whole chain. The ramps end at 0, but the output of the two filters does not: the 18 Hz high-pass still rings for a long time after a loud sub stops. That remaining signal is cut to 0 in one sample. The comment says dormancy is reached only when nothing is left to hear; it checks the input of the filters, not their output.

**Consequence.** A click about 50 ms after Sub Div2, Div4 or Fifth Below is switched to its minimum in one step while the other two are already off, or when all three go off together. It needs a raised sub level; with the three default levels (-18, -24, -30 dB) the step is too small to hear.

**Evidence.** Code: `const bool dormant = allTonesDormant(); if (chainActive_ && dormant) { lowpass_.reset(); saturator_.reset(); blocker_.reset(); chainActive_ = false;`. Real Processor, default patch, 48 kHz, note 36 held 60 s, Div4 and Fifth at minimum, Div2 from maximum to minimum: one-sample step 0.0183 = 6.7x the largest step of the render without the change, energy above 5 kHz -61.6 dBFS (+64 dB), 188 ms after the change (50 ms ramp + latency + first reflection). Div2 from -6 dB: 4.9x. Fifth alone from maximum: 2.8x. All three from maximum: 3.0x. With the fix below in a scratch copy: 0.89x, 1.00x, 0.98x, 0.91x and no added high-frequency energy.

**Suggested fix.** subharmonic_engine.h: keep the chain running until its output has died away. Add a member `float chainPeak_ = 0.0f;`, update it in renderChunk() right after the high-pass and the finite check with `chainPeak_ = std::max(chainPeak_, std::fabs(y));`, and in updateControl() sleep only when `chainActive_ && dormant && chainPeak_ < 1.0e-5f`; set chainPeak_ to 0 after the test in every control step and in reset() / prepare(). isToneDormant() and the wake path stay as they are. The control step stays on the 64-sample grid, so the result does not depend on the block size. SubharmonicEngine_Dormancy waits 200 ms for the bit-identical pass-through: its pre-roll must cover the ring of the high-pass too (use 1 s), the identity itself stays exact.

**Failing test.** SubharmonicEngine_SleepEdgeIsClickFree, dsp/tests/unit/systems/subharmonic_engine_test.cpp: 48 kHz, tracking 0, fundamental 65.4 Hz, silent input, tones 1 and 2 at kMinToneLevelDb, tone 0 at 0 dB for 1 s, then tone 0 to kMinToneLevelDb. Asserts that in the 300 ms after the call no one-sample step of the sub output is larger than 1.1 times the largest step in the 300 ms before it, and that from 50 ms after the call (ramp finished) the largest second difference is at most that of the steady tone. Today the sleep edge cuts the ringing high-pass output to 0 in one sample. Plugin check in the same form: Vorago_SubOffIsClickFree in plugins/vorago/tests/integration/continuity_test.cpp, 610 from 1 to 0 with 611 and 612 at 0, bar 1.5 (6.7 today).

**Verification.** Round 1, confirmed: When all three level ramps reach 0, updateControl resets lowpass_ and blocker_ and renderChunk then skips the chain (subharmonic_engine.h:1146-1169, 1254), checking the ramps but not the filter output, which is still ringing. My probe of SubharmonicEngine (tone 0 from 0 dB to -60, others off) shows the sub output cut from 0.058 to 0 in one sample about 50.7 ms after the change, against a steady largest step of 0.0028. It is limited to a single-step drop of a raised sub level with no other tone left on; the plugin-level ratios (smear and cavern after it) I did not re-measure.

#### VOR-F201 — A seed change or a preset change resets every idle voice inside one process() call: 70 % of a 64-sample block at 48 kHz, over 200 % at 96 kHz

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:664-673`

**Problem.** Processor::pushEngParams (processor.cpp:799-814) runs engine_->setSeed(), rewindIdleVoices(), cavern_->setSeed() and rebuildMatrixFromSeed() in the one call that delivers the new seed. rewindIdleVoices() loops over all six slots and calls resetForRecovery() on each idle one. That is not a constant-time reset: VoragoVoice::clearRunState() wipes the comb delay lines of all four noise slots and the comb, waveguide and cloud delay lines of both bodies, in memory that is out of the cache. The factory presets store different seeds, so loading one takes this path. The non-finite recovery next door is already limited to kResetsPerControlChunk = 1 per 64 samples for this reason; the rewind is not.

**Consequence.** Changing the preset or the Seed knob while nothing or one chord sounds gives one process() call that misses its deadline at 96 kHz with 64 or 128 samples, and uses most of the block at 48 kHz with 64 samples. The host drops out, which is heard in the reverb tail, in held notes and in the other tracks.

**Evidence.** Code: `for (std::size_t v = 0; v < kMaxVoices; ++v) { if (voices_[v].isConfigurable()) { voices_[v].resetForRecovery(); } }`. Measured with the real Processor, GCC Release -O3, Intel Xeon 2.10 GHz virtual machine with 4 cores, probe alone on one core, minimum of 9 fresh runs for the same block index. No note held, preset load: 933 us of 1333 us (70 %) at 48 kHz / 64, against 40 us in the same slot before; 1444 us of 667 us (217 %) at 96 kHz / 64; 1555 us of 1333 us (117 %) at 96 kHz / 128. Seed change alone: 960 us (72 %), 1413 us (212 %), 1528 us (115 %). Default patch with 4 held notes (2 idle slots), preset load: 895 us (67 %) at 48 kHz / 64, 1167 us (175 %) at 96 kHz / 64, against 363 and 348 us in the same slot before. Split on the bare engine with warm memory: rewindIdleVoices 596 us at 48 kHz and 1010 us at 96 kHz, engine.setSeed 38 us, cavern rebuildMatrixFromSeed 30 us, cavern setSeed 1 us.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h. Turn rewindIdleVoices() into a request: store the mask of the slots that are configurable now in a new member idleRewindPending_ and set a new counter idleRewindAge_ (samples since the request) to 0. processStereoBlock adds each slice to idleRewindAge_ while the mask is not 0. In runPreRenderControlStep(), next to the nonFinitePending_ loop, serve at most ONE pending slot per control chunk: voices_[v].resetForRecovery(), then voices_[v].advanceLifeOnly(idleRewindAge_) so that its slow processes stand where an immediate rewind would have put them (at most 6 chunks, 8 ms at 48 kHz), then clear the bit. In dispatch(), before a note-on or steal touches a slot with its bit set, serve that slot at once, so that no note starts on the old seed. While its bit is set a slot need not run advanceLifeOnly in the voice loop. Clear mask and age in prepare() and clearRunState(); a second request replaces the first. Nothing becomes audible later, because only silent slots are deferred. Keep the processor.cpp order as it is. Update the rewindIdleVoices comment.

**Failing test.** TEST_CASE("Vorago_SeedChangeDoesNotSpikeOneBlock", "[vorago][.perf][performance]") in plugins/vorago/tests/integration/processor_cpu_test.cpp: real Processor at 96 kHz with 64-sample calls, default patch, 4 held notes, 3 s warm-up, every process() call timed alone; kSeedId goes to another index in one fixed call. Repeat with 9 fresh processors and keep the minimum per block index. Assert that the call with the seed change costs at most 1.3 times the slowest ordinary call of the 64 calls before it. Today about 1223 us against about 615 us, a ratio of 2. Also assert in dsp/tests/unit/systems/vorago_engine_test.cpp that a seed change on a silent engine, followed by one second of silence and a note, renders bit-equal to the same script with the immediate rewind (guards the age catch-up).

**Verification.** Round 1, confirmed: processor.cpp:804-814 calls setSeed and rewindIdleVoices in the process() call that sees a new seed, and vorago_engine.h:664-673 runs resetForRecovery, which does the full clearRunState (vorago_voice.h:833-836), on every idle slot with no per-chunk limit, unlike the limit at vorago_engine.h:1716. Factory presets store different kSeedId values (tools/vorago_preset_defs.h:435-806), so a preset load takes this path. My bare-engine -O3 probe with warm memory on a 4-core VM read 562 us (48 kHz) and 956 us (96 kHz) for only two idle slots against budgets of 1333 and 667 us; it is a one-off glitch on a preset or seed change at small buffers.

#### VOR-F202 — A steal wipes the voice's delay lines twice in one call: one stolen note overruns a 64-sample block at 96 kHz, a stolen chord takes 70 % of it at 48 kHz

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:844-863`

**Problem.** VoragoEngine::teardownAndStart calls silence() and then resetForSteal(), and both run the whole of clearRunState(true). The comment calls that `a few hundred nanoseconds twice`, but only the feedback ecology has a constant-time clear. NoiseOrganism::reset() still zero-fills the comb delay lines of all four slots, also of slots that use no comb model, and ContinuousBody::reset() zero-fills the comb, waveguide and cloud delay lines of both bodies. The cost grows with the sample rate while the block gets shorter, and a chord that steals several voices pays it for every voice in the same call.

**Consequence.** With all voices held, a new note at 96 kHz / 64 samples misses the deadline of that block, and a chord change misses it by more than a factor of 2: a dropout on the note the player just struck. At 48 kHz / 64 a chord change uses 70 to 90 % of the block.

**Evidence.** Comment at vorago_voice.h:846-851: `At clearLoopAudio()'s O(1) that is a few hundred nanoseconds twice`. Measured per call: silence() 140 us with cold memory plus resetForSteal() 36 us at 48 kHz; 178 us plus 73 us at 96 kHz. Cold parts at 48 kHz: noise comb lines 49 us, body comb lines 26 us, body cloud lines 18 us, waveguides 6 us. Real Processor, GCC Release, Xeon 2.10 GHz, minimum of 9 runs, default patch, 4 held notes, 64 samples: one steal 557 us of 1333 us (42 %) at 48 kHz and 736 us of 667 us (110 %) at 96 kHz, against 361 and 369 us in the same slot before; a six-note chord over the 4 held voices 969 us (73 %) and 1466 us (220 %). Six voices with Ghosts, Smear, Richness and Ecosystem Depth at maximum (minimum of 7 runs): a stolen six-note chord 1165 to 1205 us (87 to 90 %) at 48 kHz / 64 and 2157 to 2201 us of 1333 us (162 to 165 %) at 96 kHz / 128.

**Suggested fix.** Three steps, measure after each. (1) dsp/include/krate/dsp/systems/vorago_engine.h, teardownAndStart: delete the voices_[i].resetForSteal() call. silence() has just run the same clearRunState(true), which is idempotent and does not touch the fade tail, so the output stays bit-equal; correct the comments at resetForSteal() and silence(). Saves 36 us at 48 kHz and 73 us at 96 kHz per steal. (2) Make the remaining clears independent of the buffer length on the real-time path, with the pattern of FeedbackEcology::clearLoopAudio (feedback_ecology.h:2463): reset the filters, snap the delay, and mute the reads of the line for ceil(delay) + 1 samples instead of filling it. Add such a silenceAudio() to TimeVaryingCombBank and use it from clearRunState(true) through NoiseOrganism and ContinuousBody; keep reset() with the full wipe for the control thread. Smaller first version: in NoiseOrganism skip the comb wipe of a slot whose combs have not run since their last reset (one bool per slot). (3) Only if a chord still exceeds the test bar: in VoragoEngine::dispatch run at most one teardown per control chunk and hold the other stolen note-ons (slot, frequency, velocity) for the next chunks, at most 5 chunks or 7 ms at 48 kHz; a note-off for a held slot cancels it.

**Failing test.** TEST_CASE("Vorago_StealDoesNotSpikeOneBlock", "[vorago][.perf][performance]") in plugins/vorago/tests/integration/processor_cpu_test.cpp: real Processor at 96 kHz with 64-sample calls, default patch, 4 held notes, 3 s warm-up, every call timed alone, minimum per block index over 9 fresh processors; then a four-note chord of new pitches in one call. Assert that this call costs at most 1.5 times the slowest ordinary call of the 64 calls before it (a six-note chord is at about 2.4 today). For step 1 also TEST_CASE("VoragoEngine_StealRendersTheSameWithOneClear", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: 2 s after a steal is bit-equal to a voice pair driven by hand with silence(), resetForSteal(), noteOn().

**Verification.** Round 1, confirmed: teardownAndStart (vorago_engine.h:1940-1943) calls silence() and then resetForSteal(), and both run clearRunState(true) (vorago_voice.h:844-857), which resets noise_ (comb lines of all four slots, noise_organism.h:318-321) and both bodies (continuous_body.h:1312-1324); the 'few hundred nanoseconds' comment at vorago_voice.h:849 is false. My bare-engine probe with warm memory read 165 us per steal at 48 kHz and 293 us at 96 kHz, and 741 us for four steals at 96 kHz against a 667 us block. It needs all voices held or still ringing and a small buffer, so a dropout is conditional.

### Low

#### VOR-034 — Space Decay is not reached in the bass: the 40 Hz loop high-pass cuts Decay 60 s to 24 s at 110 Hz

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:378-400`

**Problem.** CavernVerb takes the DC blocker of the owned engine as it is: R = 1 - 250 / sr, a 40 Hz first-order high-pass in EVERY delay line, applied once per pass. The Jot gains do not make up for it. The size of that corner is explained by shimmer stability, and Vorago never builds the shimmer.

**Consequence.** The low end of a drone dies 2 to 3 times faster than the knob says and faster than the mids, so a dark, bass-heavy cavern thins out from below.

**Evidence.** aether_reverb.h:1853 `dcBlockR_ = 1.0f - (250.0f / static_cast<float>(sampleRate_));`; the loss is 0.5 dB per pass at 110 Hz. Noise-burst T60 at 48 kHz, Size 0.5, Darkness 0.8, Breath 0, dampers 0: Decay 20 s -> 55 Hz 14.0, 110 Hz 12.7, 165 Hz 12.4, 500 Hz 17.6 s; Decay 60 s -> 29.0, 24.1, 21.6, 45.7 s. The same with 31.4 instead of 250 (5 Hz corner) in a scratch copy: Decay 20 s -> 18.0, 19.5, 19.6, 19.3 s; Decay 60 s -> 45.1, 55.4, 57.2, 58.3 s.

**Suggested fix.** aether_reverb.h PrepareConfig: append `float loopDcBlockRadPerSec = 250.0f;` (default = today, Seraphis unchanged) and use it at line 1853, clamped to [10, 1000]; dcBlockGain_ keeps its formula. cavern_verb.h prepare(), beside `ac.glideGeometryPerSample = true;`: set `ac.loopDcBlockRadPerSec = 31.4f;` (5 Hz). More bass energy builds up in the late field, so check the preset loudness tests and let the user listen.

**Failing test.** TEST_CASE("CavernVerb_DecayHonouredInTheBass", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_test.cpp: 48 kHz, Decay 20 s, Breath 0, damper depth 0, Fog 0, early level 0, 6 s noise burst, then 16 s of tail; REQUIRE the T60 of bandT60OfMono(mono, 125.0) over the tail >= 0.8 * 20 s (today about 12.7 s) and <= 1.1 * 20 s.

**Verification.** Round 1, confirmed: aether_reverb.h:1853 puts the R = 1 - 250/sr high-pass in every line and cavern_verb.h:377-400 takes it unchanged with shimmer off. My CavernVerb probe at 48 kHz (Breath 0, dampers 0, early level 0) gave T60 at 110 Hz of 13.7 s for Decay 20 and 29.1 s for Decay 60, against 17.7 and 46.4 s at 500 Hz. The loss is real but smaller than the '2 to 3 times' claim, affects only the tail, and the constant is a documented choice of the shared engine (seraphis-phase6 spec.md FR-016, lines 1715-1725), whose shimmer reason does not apply to Vorago.

#### VOR-035 — A change of Early Size (and of Space Size) plays the audio backwards for a moment: the smoothers are 300 ms for up to 220 ms of travel

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:1042-1053`

**Problem.** The tap delays follow a 300 ms one-pole. Its time constant is 60 ms, so for a step from 80 to 300 ms the last tap moves at 3.6 samples per sample. Delay taps that move pitch-shift the signal; above 1 they read backwards. setSize has the same travel through the engine smoother.

**Consequence.** Turning Early Size or Size, stepped automation or a preset change during a held note gives a pitch swoop of about a quarter second, and through Early Send it goes into the long tail.

**Evidence.** `erSizeSm_.advanceSamples(kControlChunkSamples);` with `kEarlySizeSmoothingMs = 300.0f`. Measured at 48 kHz: Early Size 80 -> 300 ms: slope up to 3.63 (read speed -2.63x), more than a semitone off for 247 ms; Space Size 0.5 -> 1.0: slope 2.35 (read speed -1.35x), 259 ms.

**Suggested fix.** cavern_verb.h, refreshControlState(): limit the step of the smoothed size per chunk, `nextMs = prevMs + clamp(smoothed - prevMs, -maxStep, maxStep)` with maxStep = 0.03 * chunk duration in ms (0.5 semitone at the last tap; 80 -> 300 ms takes about 7 s). Snap as today when nothing was rendered yet. For Space Size, keep a slewed copy of ctlSize_ in CavernVerb, move it by at most 0.05 per second in runControlStep() and pass that copy to engine_.setSize().

**Failing test.** TEST_CASE("CavernVerb_EarlySizeMoveIsSlow", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_test.cpp: render 1 s at Early Size 80 ms, set 300 ms, render 10 s one chunk per call; REQUIRE max |delta getEarlyTapDelaySamples(11)| / 64 <= 0.06 (today 3.63) and the final delay within 1 % of 300 ms. Second section: setSize(0.5) -> 1.0 with Breath 0, the same limit 0.1 for getEffectiveDelayLengthSamples(7) (today 2.35).

**Verification.** Round 1, confirmed: refreshControlState (cavern_verb.h:1042-1053) lets the tap delays follow a 300 ms one-pole with no rate limit. My probe reproduced a maximum slope of 3.63 for Early Size 80 to 300 ms and 2.35 for Size 0.5 to 1.0, above one semitone for about 250 ms. It needs a large step on a moving size control during sound, and a Doppler glide on size changes is common reverb behaviour and the 300 ms was chosen to match the engine's Size smoother (cavern_verb.h:267), though reading backwards is rougher than intended.

#### VOR-037 — Phase 13c FR-023 / D13.2: the Event Rate control's fast side is nearly inaudible

**Severity:** low (reported as medium) | **Verdict:** PLAUSIBLE | **Hunter:** compromises | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2300-2318`

**Problem.** Phase 13c rostered D13.2 (event rate scale >= 3.0 must read d >= 1.5 against reverting it to 1x). It was surfaced (B-13/B-16), not met, and Phase 13d ruled only E6.hi/E7.hi, E1, M4, M5 as engine-limited, so D13.2 stays failed. The slow side D13.1 is also short (1.375 in sweep 6).

**Consequence.** Turning Event Rate up from 1x to 3x or more makes almost no audible difference on the preset meant to showcase it.

**Evidence.** final_E67.log (13d tree): 'D13.2 event rate scale >= 3.0: d 0.1886 bar 1.5 state ok conjunct ok' (a reseed reads about 4.0). Code: scheduler values reach the wake surfaces only through combineWake(base, eco, sched) = max of the three, e.g. combineWake(noiseWakeBase_[s], lanes.eco[kNoise][s], lanes.sched[kNoise][s]), with noise base 0.35 and ecosystem lanes alongside. That this max() masking is the cause is an inference from the code, not from a render.

**Suggested fix.** vorago_voice.h applyIdentityLanes: first measure how often sched exceeds max(base, eco); if it is mostly masked, add the scheduled event into the headroom, w = m + sched*(1-m) with m = max(base, eco), and re-measure D13.2.

**Failing test.** VoragoVoice_EventRateAudible (dsp/tests/unit/systems/vorago_voice_longrun_test.cpp): render the Colony Pulse surface at event rate 3x and 1x with one seed and assert the descriptor distance is at least 1.5.

**Verification.** Round 1, plausible: The number is real (phase13d artifacts/final_E67.log:10, d 0.1886 against bar 1.5) and D13.2 stayed surfaced, and the max combine is at vorago_voice.h:1140, but it is the documented FR-023 rule. The named cause is unmeasured and doubtful, since scheduler depth 0.4-1.0 is above the noise base 0.35; the VOR-039 delay (first waits drawn at 1x after a load) could equally explain the small distance, and I could not settle which.

#### VOR-041 — Breathing Depth clips above about one third: the gravity swing turns into a near square wave

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2434-2435`

**Problem.** The breath lane is 3.0 * depth * shape, and the sum with the gravity base is clamped to +/-1. Every Breathing Depth above 0.333 runs into the clamp even with Gravity at 0; a Gravity base away from 0 clips one side sooner. The comment says the lane stays linear in its depth, but the value the resonators read does not.

**Consequence.** The upper two thirds of the knob add no swing. They only make the peaks jump between the two extremes and rest there. Presets at 0.50 to 0.85 (Slow Bloom 0.85, Smeared Horizon 0.70) sit in that region.

**Evidence.** breathGravityLane_ = kBreathGravityLaneGain * breath_.getCurrentValue(); resonance_.setGravity(std::clamp(gravityBase_ + breathGravityLane_, -1.0f, 1.0f)). Measured share of time with |lane| >= 1: 0 % at depth 0.30, 21.8 % at 0.35, 55.2 % at 0.50, 69.6 % at 0.70, 79.2 % at 1.00.

**Suggested fix.** vorago_voice.h: keep the ruled swing of 0.90 at depth 0.30 but let it approach 1 smoothly. Store breathingDepthUser_ in setBreathingDepth, call breath_.setDepth(1.0f - std::pow(1.0f - d, 6.4557f)), which gives 0, 0.90 and 1.0 at d = 0, 0.30 and 1, set kBreathGravityLaneGain to 1.0f, and return the stored value from getBreathingDepth(). The gain 3.0 was a user ruling (13c B-12), so confirm the curve.

**Failing test.** TEST_CASE "VoragoVoice_BreathingDepthDoesNotClip" in dsp/tests/unit/systems/vorago_voice_test.cpp: at depths 0.5, 0.7 and 1.0 run 10 simulated minutes of advanceLifeOnly and assert resonance gravity reads |g| >= 0.9999 for less than 15 % of the control steps, and that the swing at 0.30 is still 0.90 within 0.01.

**Verification.** Round 1, confirmed: publishLifeLanes() clamps gravityBase_ + 3.0*breath to +/-1 (vorago_voice.h:2434-2435) and the breath output is depth times a bipolar shape (breathing_modulator.h), so any depth above 1/3 rails; my recomputation of the shape gives 0/21.8/55.2/69.6/79.2 % of the cycle clipped at depth 0.30/0.35/0.5/0.7/1.0, matching the finding. Gain 3.0 with the clamped sum was a user ruling (phase13c spec.md:1022-1028, B-12), so this is a knob-range defect, not lost audibility: higher depth still changes dwell time at the rails.

#### VOR-042 — Most loop-wake events and about half of the ghost events are hidden behind the colony lane

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** ecosystem-events | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2313-2318`

**Problem.** A scheduled event and the colony are combined with max(). The loop lane is 2.5 times the colony output and sits at the clamp 1.0 for almost half of the time; the ghost lane rarely falls below 0.43. An event with a drawn depth between 0.4 and 1.0 on such a slot changes nothing.

**Consequence.** Two of the five event families mostly do nothing at the default Ecosystem Depth, so the audible event rate is well below the one the Event Rate knob promises.

**Evidence.** combineWake(loopWakeBase_[l], std::min(1.0f, kLoopWakeLaneGain * lanes.eco[kFeedback][l]), lanes.sched[kFeedback][l]). 8 h, seed 1, averaged over the slots a family can draw: events whose depth is not above max(base, colony lane) at full swell: loop 81.5 of 121 (67 %), ghost 67 of 142 (47 %), noise 24.8 of 106 (23 %), peak 12 of 107 (11 %). Seed 0x2F922331 at 10x: loop 71 %, ghost 46 %. Loop lane at 1.0 for 45.9 % of slot time.

**Suggested fix.** vorago_voice.h: in combineWake let the event use the room that is left: const float held = std::max(base, eco); return held + (1.0f - held) * sched; it is still never below either input and exactly the base at 0 / 0. In gatherSchedulerLanes draw the slot among the slots of the family whose colony lane is below the family's mean, so a loop event does not land on a loop already at 1.0. The max rule is FR-023 and the 2.5 gain a ruled rung, so the user must confirm.

**Failing test.** TEST_CASE "VoragoVoice_EventRaisesTheWakeItTargets" in dsp/tests/unit/systems/vorago_voice_test.cpp: assert combineWake(0.45f, 0.70f, 0.60f) > 0.70f, combineWake(b, 0, 0) == b and the result <= 1 over a grid of inputs.

**Verification.** Round 1, confirmed: combineWake is max(base, eco, sched) (vorago_voice.h:1136-1139) and the loop lane is fed min(1, 2.5*eco) (2315-2318), so an event no deeper than the held value changes nothing; my 30 min default render at note 36 had loop wake at 1.0 for 28-55 % of the time and the ghost request at 0.4 or more for about 97 %. The max rule is a documented decision (FR-023, spec phase10:898) and the 2.5 gain is ruled, so this is a side effect of ruled choices that lowers the audible event rate rather than a coding error. The finding's exact per-family percentages were not reproduced.

#### VOR-043 — Growth knob is dead in the default Standard mode and the four Stage knobs are dead in Growth mode, all left live

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:338-350`

**Problem.** Standard mode never reads the growth envelope; Growth mode writes 0 ms to every pre-sustain stage (sustain point 4, i.e. all four Stage knobs). The editor gives neither an inert state.

**Consequence.** Turning Growth in the default patch, or Stage 1-4 after choosing Growth, changes nothing audible.

**Evidence.** vorago_voice.h:1156-1158 'for (int st = 0; st < sustain; ++st) ... const float ms = (mode == EnvelopeMode::Growth) ? 0.0f : stageTimeMs_[i];'; kEnvelopeSustainPoint = 4; vorago_voice.h:2682 applies the growth gain only 'if (envMode_ == EnvelopeMode::Growth)'.

**Suggested fix.** controller.cpp: per window, observe kEnvelopeModeId (1200) and make the inactive knobs (1201-1204 in Growth, 1206 in Standard) inert with alpha, mouse-disable and tooltip text. Interaction to keep: no parameter write; stored times come back on switching mode; Release stays live in both modes.

**Also reported as.** macros-parameters: Envelope time controls are inert in the other envelope mode. Growth mode zeroes the four stage times and Standard mode does not use Growth Duration. Fix proposed there: Dim the controls of the inactive mode.

**Verification.** Round 1, confirmed: vorago_voice.h:1156-1159 zeroes stages 0-3 (sustain point 4) in Growth mode, and growth_ is triggered and applied only in Growth (:1029, :2682), while editor.uidesc:322-334 keeps all five knobs live and the controller has no mode-dependent state. The engine behaviour is documented (stored, not applied) and the controls are labelled by stage and Growth, so this is a missing UI affordance.

#### VOR-044 — Resonance page 'Res Grav' knob is inert in Free and Keyed anchor modes but only the Gravity macro says so

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/vorago/src/controller/controller.cpp:401-424`

**Problem.** ResonanceDriftNetwork reads gravity_ only in AnchorMode::Hybrid. The controller relabels the macro Gravity '(inert)' in the other modes but leaves ResonanceGravity (tag 400), beside the Anchor menu, unchanged.

**Consequence.** With Anchor set to Free or Keyed the user turns Res Grav and nothing happens.

**Evidence.** resonance_drift_network.h:1458-1482 'case AnchorMode::Free: break; case AnchorMode::Keyed: log2Hz = noteLog2 + ratioL2; case AnchorMode::Hybrid: ... gravity_'; refreshGravityDisplay touches only gravityKnob (tag 104) and gravityLabel.

**Suggested fix.** controller.cpp refreshGravityDisplay and panel_sub_controller.cpp verifyView: also capture the tag-400 knob and its 'Res Grav' label per window and apply the same inert tooltip and label. Interaction to keep: display only, no parameter write, every window follows the anchor parameter.

**Verification.** Round 1, confirmed: gravity_ is read only in the Hybrid branch of recomputeAnchors (resonance_drift_network.h:1459-1482), while refreshGravityDisplay (controller.cpp:416-426) relabels only the macro knob, not the ResonanceGravity knob (editor.uidesc:282-283). Spec FR-080 names only the macro knob, so the page knob was not covered rather than ruled out. Impact is a missing UI hint in the two non-default anchor modes; the Anchor menu sits on the same page and there is no audio fault.

#### VOR-045 — Smear Tilt tooltip states the direction backwards

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:374`

**Problem.** The tooltip says negative weights the smear toward low bands and positive toward high; the DSP lengthens the lows at positive tilt and favours the highs at negative.

**Consequence.** A user who wants smeared bass turns the knob the wrong way.

**Evidence.** uidesc 'Weights the smear toward low (negative) or high (positive) bands'; spectral_smear.h:599-607 'tilt = +1, tau(20 Hz) = 3.0 * 50^0.75 = 56.4 s' (clamped to 10 s) and 'At tilt = -1 ... tau_t(20 Hz) = 0.160 s and tau_t(20 kHz) = 2.364 s'.

**Suggested fix.** editor.uidesc SmearTilt tooltip: 'Weights the smear toward high (negative) or low (positive) bands'. Interaction to keep: tooltip only, the DSP sign stays (the macro matrix and presets depend on it).

**Verification.** Round 1, confirmed: The tilt law is tau_t(f) = tau_0(f) * (pivot/f)^(0.75 t) (spectral_smear.h:585-604 and the pole tables at :685), so positive tilt lengthens the lows, and vorago_engine.h:1013-1018 passes the sign through unchanged. The tooltip at editor.uidesc:352 states the reverse; only the tooltip is wrong.

#### VOR-046 — Noise Wake tooltip says the opposite of what the knob does

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:237`

**Problem.** The knob is a floor on each slot's wake gate, max(base, ecosystem, scheduler), so raising it makes the noise follow the drone's activity less, not more strongly.

**Consequence.** A user raising Wake to make the noise react to the drone instead holds it constantly awake.

**Evidence.** uidesc 'How strongly the noise follows the energy of the drone'; vorago_voice.h:1136-1139 'return std::max({base, eco, sched});' and :2302 'combineWake(noiseWakeBase_[s], lanes.eco[kNoise][s], lanes.sched[kNoise][s])'.

**Suggested fix.** editor.uidesc NoiseWake tooltip: 'Minimum wake of the noise sources: higher keeps them sounding regardless of the ecosystem'. Interaction to keep: tooltip only.

**Verification.** Round 1, confirmed: NoiseWake feeds only noiseWakeBase_ (vorago_voice.h:1399-1403), and :2302 takes max(base, eco, sched) (:1136-1139), so raising the knob is a wake floor that reduces how much the ecosystem and scheduler can move the gate. The tooltip at editor.uidesc:235 says it sets how strongly the noise follows the drone's energy, which is the wrong reading.

#### VOR-054 — Granular Dust has no audible grains: it sounds like the Direct brown slot next to it

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** lit-noise-resonance | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:2478-2515`

**Problem.** Published particle sounds are separate short impacts, and noise textures are recognised mostly by the envelope of their bands. Here 100 grains per second of 40 ms each overlap four at a time, so the source is already nearly continuous noise. It then passes the 70 and 140 Hz resonators, which are about 1.5 Hz wide and ring for 1.5 s, so they cannot follow a 40 ms grain. Vorago has no parameter for density, grain length or resonator count.

**Consequence.** Slot 2 (Granular Dust) and slot 3 (Direct, brown) make the same sound in the default patch. Choosing the model on any slot changes almost nothing, although it costs a pool of 24 grains.

**Evidence.** Defaults 's.dustGrainMsRequested = 40.0f; s.dustDensityRequested = 100.0f;' and 'std::clamp(slot.dustDensityRequested, 100.0f, 20000.0f)'. Measured at 48 kHz, 2 seeds, 180 s, Dust against Direct brown: level -39.3 / -39.6 dBFS, power in 20-200 Hz 99.9 / 99.8 %, kurtosis of the 5 ms envelope 3.7 / 3.1, 99th percentile over median of that envelope 8.3 / 7.1 dB. The same slot without resonators, with 8 ms grains and a 3 kHz cutoff: kurtosis 9.4 to 12.0, 99th percentile over median 14 dB.

**Suggested fix.** noise_organism.h. Let the effectiveResonators() helper of the Filtered Wind finding return 0 for GranularDust as well. In updateControl / applySlotConfiguration use 3000 Hz instead of filterBaseCutoffHz for GranularDust unless setFilterBaseCutoff() was called for that slot (a user-set flag like combFeedbackUserSet). Change the default dustGrainMsRequested from 40 to 8 ms in the Slot initialiser and in applyDefaults(), which brings the mean overlap from 4 to 0.8. Measure kModelTrimDb[GranularDust] again: the prototype with the combs kept reads -24.8 dBFS at the old trim of -6.86 dB, so the new value is near -21.7 dB. Slot 2 is Dust by default, so the user must approve the sound by ear.

**Failing test.** TEST_CASE("NoiseOrganism_DustGrainsSurviveTheChain", "[systems][noise-organism]") in dsp/tests/unit/systems/noise_organism_spectral_test.cpp: one awake GranularDust slot at defaults, 48 kHz, 2 seeds, 60 s. Take the RMS of 5 ms frames, divide by a 1 s moving mean, and assert that the 99th percentile over the median is at least 11 dB (today 8.3 dB; a Direct brown slot reads 7.1 dB).

**Sources.** Charles Verron and George Drettakis, Procedural audio modeling for particle-based environmental effects, 133rd AES Convention, 2012, sections 3.1 to 3.3 (noisy impacts triggered at a rate, separate from the continuous equalised noise): https://hal.science/hal-00759818v1/document; Hyung-Suk Kim and Julius O. Smith III, Synthesis of sound textures with tonal components using summary statistics and all-pole residual modeling, DAFx-16, 2016, listening test and figure 6 (for non-tonal textures, noise with only the right spectrum was rated low in realism, noise with the right band envelopes high): https://ccrma.stanford.edu/~hskim08/files/pdf/DAFx16_soundtexture.pdf

**Verification.** Round 1, confirmed: Dust runs 100 grains/s of 40 ms (noise_organism.h:1279-1294, 1897-1898) through the same two resonators and combs as every slot. A probe of one isolated slot reproduced the numbers: Dust vs Direct brown -51.3 vs -51.4 dB, envelope kurtosis 3.7 vs 3.1, p99/median 8.2 vs 7.1 dB. The density floor and grain length are spec choices and whether the two are heard as the same is a sound-design judgment; 'choosing any model changes almost nothing' is broader than what was measured.

#### VOR-058 — On low notes Weight and Mass raise only energy below 40 Hz: nothing changes above 80 Hz, but the peak level rises by up to 9 dB

**Severity:** low (reported as medium) | **Verdict:** PLAUSIBLE | **Hunter:** lit-sub-bloom | **At:** `dsp/include/krate/dsp/systems/vorago_macro_matrix.h:541-546`

**Problem.** Weight (+9 dB) and Mass (+6 dB) add the same offset to all three sub tones, whatever their frequency. At A1 (55 Hz) the tones are at 13.75, 27.5 and 36.7 Hz. They are sines, and the sub drive stays at its 3 dB default because nothing in Vorago sets it, so almost no harmonics are made that a speaker without deep bass could play. The ear can rebuild a missing low tone only from its harmonics. Both macros were tuned on energy below 80 Hz at C3 only, where the octave below is at 65 Hz.

**Consequence.** Turning Weight up on an A1 drone is silent on most small and medium speakers, while it takes 5 dB of headroom (9 dB together with Mass) before the cavern, the tape stage and the limiter. In the preset Weighted Deep the loudest sub tone is f/4, which is 13.75 Hz at A1 and is gated off completely below 48 Hz. PAPER CHECK (Moller and Pedersen 2004, Fig. 10: thresholds 78 / 69 / 60 / 51.5 dB SPL at 20 / 25 / 31.5 / 40 Hz, about 65 at 27.5 and 91 at 13.75): this energy is inaudible only on small speakers or at low level. On full-range speakers at 75 dB SPL in total, for an A1 drone, Weight 0 to 1 lifts the 27.5 and 36.7 Hz tones from 5 to 13 dB above the threshold; the 13.75 Hz tone is never heard.

**Evidence.** Code: `.target = VoragoMacroTarget::SubToneLevelOffsetDb, .base = 0.0f, .amount = 9.0f`; applySubToneLevels(): `sub_.setToneLevelDb(t, subToneBaseDb_[t] + subToneOffsetDb_)`. VoragoEngine render, default settings, one held note, seconds 20 to 60, mono RMS in dBFS. A1: below 40 Hz -29.4 at default, -21.4 with Weight 1, -18.5 with Weight and Mass 1; above 80 Hz -39.4, -39.0, -37.3; peak -16.8, -11.8, -7.9. C3: below 80 Hz -29.2, -21.0, -18.4. SubharmonicEngine alone at 55 Hz with a 0.178 peak sine as input: the third harmonic of f/2 (82.5 Hz) is 50 dB below f/2 at default level and 33 dB below it at +9 dB.

**Suggested fix.** dsp/include/krate/dsp/systems/vorago_engine.h: in applySubToneLevels() and setSubToneLevelDb() scale only a positive subToneOffsetDb_ per tone by clamp((toneHz - 20) / 20, 0, 1), with toneHz = sub_.getToneFrequencyHz(t), and call applySubToneLevels() after sub_.setFundamentalHz(lowest) in the control step (the level ramps smooth it). This gives the headroom back. To make the macro audible on low notes it also needs harmonics, for example a triangle for f/2 (setToneWaveform) when f/2 is below 40 Hz; raising the drive does not help (12 dB gives only 21 dB below f/2 at +9 dB and lowers f/2 by 3 dB). That part changes the sound and needs the user's ear. PAPER CHECK: a ramp that fades the boost out must not remove the audible 27.5 Hz tone; use clamp((toneHz - 16) / 9, 0, 1). To be heard on small speakers, add harmonics as Larsen and Aarts 2002 do (section 2.1: made from 20-70 Hz, kept at 70-140 Hz, with a generator that is linear in amplitude, so no tanh drive): 3f/2 and 5f/2 after the saturator, from the unit sine s of the f/2 tone, as 3s - 4s^3 and 5s - 20s^3 + 16s^5, starting at -16 and -22 dB relative to f/2, scaled by the Weight / Mass boost (none at 0), fading out for f/2 from 40 to 80 Hz. These levels are a calculation, not a prototype: a listening decision for the user.

**Failing test.** TEST_CASE("VoragoMacro_WeightDoesNotRaiseInaudibleSubs", "[systems][vorago]") in dsp/tests/unit/systems/vorago_macro_test.cpp: prepare an engine, apply Weight = 1, hold MIDI note 33 for a few control chunks; assert that subharmonic().getToneLevelDb(1) (13.75 Hz) stays within 0.1 dB of its base of -24 dB, and that the same tone at note 60 (65 Hz) is at -15 dB. Today it is -15 dB at both notes.

**Sources.** J. H. E. Cartwright, D. L. Gonzalez, O. Piro, Pitch perception: A dynamical-systems perspective, PNAS 98 (2001), 4855-4859, arXiv nlin/0210065, Fig. 1c and the section 'Virtual Pitch': a tone without its fundamental keeps its pitch through its harmonics. Read in full text.; E. Larsen, R. M. Aarts, Reproducing Low-Pitched Signals through Small Loudspeakers, J. Audio Eng. Soc. 50(3), 2002: perceived bass is raised by non-linear processing and not by radiated low-frequency power. Only the abstract was read, second-hand through a search result.; H. Moller, C. S. Pedersen, Hearing at low and infrasonic frequencies, Noise and Health 6(23), 2004, Fig. 10; read directly; E. Larsen, R. M. Aarts, 2002, section 2.1 and Appendix 3; read directly

**Verification.** Round 1, plausible: The mechanism holds: one shared offset goes to all tones (vorago_engine.h:1605-1607), the tones are sines and nothing in Vorago sets the sub drive (subharmonic_engine.h:1357, 934), so at A1 the boost lands at 13.75, 27.5 and 36.7 Hz. Raising low-band energy is what the macro is specified to do (vorago_macro_matrix.h:541-546), and the finding itself concedes that 27.5 and 36.7 Hz are audible on full-range systems. Whether this is a defect depends on playback system and listening; the dB figures were not re-measured.

#### VOR-061 — On a held note the cavern's late field is 15 dB below its early reflections, so Space Darkness, Width, the dampers and the Depth macro are not heard

**Severity:** low (reported as medium) | **Verdict:** PLAUSIBLE | **Hunter:** measured | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:1294-1301`

**Problem.** The output adds the late engine at unity to the early reflections at level 0.8, with no make-up for the level the late field reaches on a steady low tone. Everything that only shapes the late field is then masked.

**Consequence.** Five Space knobs and one of the twelve macros seem dead while a note sounds, which for a drone is nearly all the time. Cathedral Void and Abyssal Wind store Depth, Darkness and Decay values that change nothing audible over 24 s.

**Evidence.** Code: `outL[k] = (dryG * dL) + (wetG * (engineOutL_[k] + erLg));`. Default patch, note 36: -30.4 dB K, with Early Level 0 -45.0 dB K. Full travel of Space Darkness: residual -45 dB, Damper Depth -54 dB, Damper Rate -52 dB, Width -22 dB, none above the seed floor or the fixed minima. Depth macro 0 to 1: long-term spectrum 1.7 dB, level 0.1 dB, all four steps under the minima; Wind Through Basalt 0.8 dB. Cathedral Void without its Depth value: residual -48 dB; Abyssal Wind without its Darkness and Decay: -49 dB.

**Suggested fix.** cavern_verb.h: add a constant late make-up (kLateMakeupGain, start at 2.8 = 9 dB) on engineOutL_ / engineOutR_ where they are mixed. Measure it on the default patch and on a wet preset so that the late field lies 3 to 6 dB under the early one. User confirms by ear, because tails get louder in every wet preset.

**Failing test.** TEST_CASE("CavernVerb_LateFieldIsHeardUnderAHeldNote", "[effects][cavern]") in dsp/tests/unit/effects/cavern_verb_test.cpp: default settings, steady sum of 65.4, 98 and 131 Hz sines for 20 s; RMS of the last 10 s with Early Level 0 and with Early Send 0. REQUIRE late minus early >= -8 dB (today about -15 dB in the default patch).

**Verification.** Round 1, plausible: The mix at cavern_verb.h:1298-1299 has no late make-up, but CavernVerb alone at its defaults puts the late field only 4 to 8 dB under the early reflections (my probe: noise -3.8, 65 Hz series -7.2, 33 Hz series -7.9, three sines -6.5 dB), not a general 15 dB, which is one plugin render of note 36 (audit_audibility-results.txt:28-31). That Darkness, Width, dampers and Depth are therefore unheard rests on coarse feature floors and on low-frequency content as much as on masking, and the early/late balance is a voicing choice for the user.

#### VOR-064 — Ten factory presets store a Ghost Peak Level that is never heard, because their Ecosystem Depth is 0

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:1757-1759`

**Problem.** The ghost level is the stored peak times a request that only the ecosystem or a scheduled ghost event raises. With Ecosystem Depth 0 the request is exactly 0 until such an event comes, minutes later at the default Event Rate. The knob gives no hint of this.

**Consequence.** Strung Abyss, Chamber Drone, Hull Ark, Column Hymn, Cavern Wall, Glass Sphere, Sudden Chasm, Dead Air, Abyssal Wind and Steam Vent sound as if the ghost layer were off. In Dead Air (0.45) and Steam Vent (0.60) the value is not small. A user who turns the knob in these presets hears nothing.

**Evidence.** Code: `atmos_.setLevel(ghostPeak_ * ghost);` and, in the voice, `ghostRequest_ = combineWake(0.0f, ecosystem lane, scheduler lane)`. Ghost section stored against default, 24 s: residual -300 dB (bit-identical) in all ten; Hull Ark also over 180 s; Abyssal Wind over 180 s -22 dB. All ten set kEcosystemDepthId 0.0 in tools/vorago_preset_defs.h.

**Suggested fix.** vorago_engine.h, runPreRenderControlStep(): when at least one voice renders, use std::max(ghost, kGhostRestRequest) with a new constant of 0.25 for the setLevel call only, not for the event trigger latch. The default patch has peak 0 and does not change. Or ask the user to keep the burst-only law, and then set the ten stored values to 0 and say so in the knob's tooltip.

**Failing test.** TEST_CASE("VoragoEngine_GhostLevelWorksWithoutTheEcosystem", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: ecosystem depth 0, one held note, 20 s, ghost peak 0 against 0.6, same seed; REQUIRE a residual above -40 dB (today bit-identical).

**Verification.** Round 1, confirmed: atmos_.setLevel(ghostPeak_ * ghost) (vorago_engine.h:1759) with ghost = max(ecosystem lane, scheduler lane) (vorago_voice.h:2326-2327), and the ten named presets store a non-zero Ghost Peak with kEcosystemDepthId 0.0 (tools/vorago_preset_defs.h:1362-1758). The ghosts are not permanently absent: scheduled GhostBurst events from the 20-90 s and 180-600 s schedulers (vorago_voice.h:281-284) still raise them, so the knob is silent for minutes rather than dead. The burst-only law itself is deliberate (FR-017), so this is a preset-content and feedback issue.

#### VOR-067 — Moving Comb Feedback, Freq or Spread snaps the comb delays back to their base and causes ticks

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/noise_organism.h:570-599, 2023-2039`

**Problem.** setCombFeedback() and setCombTuning() call applySlotConfiguration(), which writes the unwandered base delay to every comb and then snaps the smoothers. The wander holds the delay up to 12 % away, so each call makes the delay jump. The control step then walks it back at up to 24 samples per 64, until the next automation point makes it jump again. The step limiter that should prevent this is bypassed, because appliedCombDelayMs is overwritten with the base value.

**Consequence.** Turning or automating one of these knobs on a sounding slot adds ticks and a pitch wobble at the host-block rate. Filtered Wind suffers most. A feedback change should not touch the delay at all.

**Evidence.** s.combs.setCombDelay(i, s.combBaseDelayMs[i]); ... s.appliedCombDelayMs[i] = s.combBaseDelayMs[i]; ... s.combs.snapSmoothers();. Measured with a feedback change of 0.0005 every 512 samples: delay steps up to 0.44 ms. Filtered Wind: peak second difference rises from -91.9 to -67.8 dB and its energy by 7.1 dB; Direct: peak from -98.8 to -93.3 dB; Metallic Hiss: no change.

**Suggested fix.** noise_organism.h: give applySlotConfiguration() a second parameter, bool snapDelays = true, and run the setCombDelay() call and the appliedCombDelayMs write only when it is true. Pass false from setCombTuning() and setCombFeedback(), so that updateCombControl()'s 24-sample limiter glides to the new target. prepare(), reset(), setNumCombs() and the model swap keep true. Verified on a patched copy: the Filtered Wind figure stays at -91.8 dB and the largest delay step falls from 0.44 ms to 0.01 ms.

**Failing test.** TEST_CASE("NoiseOrganism_CombSettersKeepWanderedDelay", "[noise_organism]") in dsp/tests/unit/systems/noise_organism_test.cpp: render 10 s with wander on and read getCombCurrentDelayMs(0, 0) before and after setCombFeedback(0, 0.56f) plus one 64-sample block. Assert a change below 0.02 ms, over seeds 1 to 6. Repeat with setCombTuning(0, 60.0f, 0.3505f). Today the worst change is about 0.44 ms.

**Verification.** Round 1, confirmed: setCombTuning/setCombFeedback (noise_organism.h:570-599) call applySlotConfiguration, which writes the unwandered base delay to the comb and to appliedCombDelayMs and snaps (2027-2039), so the 24-sample limiter in updateCombControl (2346-2348) is bypassed; vorago_voice.h:1304-1339 forwards every changed value. A probe saw comb delay jumps up to 1.44 ms on a feedback change of 0.0005. It only happens while these knobs are moved or automated, and the measured tick is quiet (about -68 dB second difference, not re-measured).

#### VOR-068 — The noise bus is mono in practice: the decorrelation pair does nothing in the noise's own band

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** noise | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:398-418, 2669-2679`

**Problem.** The two second-order all-passes plus one sample of delay differ by only about 1.5 samples at low frequency. That is 1.7 degrees at 140 Hz and reaches 98 degrees only at 8 kHz. The noise organism has practically all its energy below 200 Hz, so left and right come out the same.

**Consequence.** The noise bed enters the voice as a centred mono signal, although this stage exists to widen it. The mono sum is safe, but only because there is no width.

**Evidence.** kNoiseApCoeffL = 0.6923878f, kNoiseApCoeffR = 0.4021921f. Organism output through these two all-passes and the one-sample delay, 40 s per model: left/right correlation 0.99973 (Direct), 0.99956 (Wind), 0.99976 (Dust), 0.99959 (Metallic); side 36.6 to 39.2 dB below mid.

**Suggested fix.** vorago_voice.h, renderOneChunk() step 4: use a pair that works from about 50 Hz to 2 kHz, for example two cascaded first-order all-passes per channel with staggered corner frequencies (left 60 and 600 Hz, right 180 and 1800 Hz), with coefficients computed from the sample rate in prepare(). Tune them so that the phase difference stays near 60 to 90 degrees over 60 to 1000 Hz, which limits the mono-sum loss to about 1.3 to 3 dB. VoragoVoice_NoiseDecorrelationMonoSum and VoragoVoice_NoiseDecorrelationFoldMatchesReferenceAcrossRates pin the present pair and must be restated. The change is audible in every preset with noise, so the user has to approve it.

**Failing test.** TEST_CASE("VoragoVoice_NoiseDecorrelationAtNoiseBand", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: run a 40 s default NoiseOrganism render through the voice's two noise branches and assert a left/right correlation of at most 0.7 and a mono-sum loss of at most 3.5 dB. Today the correlation is above 0.999.

**Verification.** Round 1, confirmed: The pair is two all-passes with coefficients 0.692 and 0.402 plus a one-sample delay (vorago_voice.h:789-798, 2669-2677), and the header's own figures only describe the phase difference near 8 kHz. Feeding each NoiseOrganism model through these branches, I measured left/right correlation 0.9996-0.9998 and side 37-40 dB below mid, so the decorrelation stage is ineffective on this material. The consequence is limited to a centred noise bed ahead of later stages that add width, with no unsafe or broken output.

#### VOR-071 — After a state load with the pedal down, the next pedal-down message is ignored

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** process-threads | **At:** `plugins/shared/src/processor/block_automation.h:438-455`

**Problem.** setState() lifts the sustain latch (latch_.releaseAll sets down_ = false) and zeroes the mirrored value, but the slicer's pedal filter keeps its own memory: dropPending() clears every field of an entry except pedalKnown and pedalDown. readQueue() then drops a new value >= 0.5 as 'not a transition'.

**Consequence.** If the host sends CC64 down again after a preset load (controller chase at transport start, a continuous pedal), sustain stays off and the note-offs release the notes, until a pedal-up arrives first.

**Evidence.** `if (e.pedalKnown && down == e.pedalDown) { continue; }`, and dropPending() sets pending, holdKnown, carried, callCarried, delivered, stepSince, forceFrom, touchedCall, count and seg only. Probe with the real Processor: pedal 1.0 -> latch down=1; setState() -> down=0; pedal 1.0 again -> down=0 and sustainPedal mirror 0.0.

**Suggested fix.** plugins/shared/src/processor/block_automation.h, BlockAutomation::dropPending(): also set `e.pedalKnown = false; e.pedalDown = false;` in the entry loop, so the first pedal point after a state load is always delivered, as `delivered = false` already does for the curve values.

**Failing test.** New SECTION in TEST_CASE("Vorago_SustainLatch") in plugins/vorago/tests/integration/sustain_test.cpp: send kSustainPedalId 1.0, setState() with the processor's own getState() bytes, render one block, send kSustainPedalId 1.0 again; assert latchForTest().isDown() is true (today false).

**Verification.** Round 1, confirmed: setState requests a latch release (processor.cpp:621-623) that sets down_=false (sustain_latch.h:64), while dropPending (block_automation.h:438-455, called at block_slicer.h:471) keeps pedalKnown/pedalDown, so the next value >= 0.5 is discarded at :532. It needs a preset load with the pedal down followed by another down value with no up between (controller chase or continuous pedal); a switch pedal recovers on its next release and press.

#### VOR-072 — Low resonance peaks run in single precision: at 192 kHz they are up to 93 cents sharp and 2 to 4.5 dB too quiet

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** resonance | **At:** `dsp/include/krate/dsp/processors/resonator_bank.h:648-680`

**Problem.** updateFilterCoefficients() computes the bandpass in float and hands it over with Biquad::setCoefficients(), which always takes the float path. Biquad::configure() would pick its double path here: detail::biquadNeedsDouble is true below 173 Hz at 48 kHz and below 691 Hz at 192 kHz for Q 12, which covers the lowest 5 (48 kHz) to 10 (192 kHz) of the 12 free anchors.

**Consequence.** At high sample rates the lowest peaks miss their anchor and lose level, and a wandering low peak moves in steps of tens of cents instead of gliding; the sub weight of a drone depends on the host rate. At 48 kHz only peaks near 20 Hz are affected, and slightly.

**Evidence.** 'filters_[index].setCoefficients(coeffs);' with float coeffs. ResonatorBank against a double reference, sine at the peak centre: 192 kHz, 20 Hz, Q 12: pole at 21.085 Hz instead of 19.983 (+93 cents), level -4.54 dB; 27 Hz, Q 17: +58 cents, -3.83 dB; 40 Hz, Q 17: -23 cents, -0.78 dB. 96 kHz, 20 Hz, Q 17: -23 cents, -0.77 dB. 48 kHz, 40 Hz: 0.3 cents, 0.00 dB.

**Suggested fix.** primitives/biquad.h: add a public Biquad::setCoefficientsPrecise(const BiquadSectionD&) that does what configure() does in its double branch (carry z1_ / z2_ into section_ when precise_ was off, set precise_, section_.setCoefficients, mirror coeffs_). processors/resonator_bank.h: in updateFilterCoefficients(), when a new flag (setPreciseLowCorners(bool), default false, so Membrum, Innexus and the other users keep their renders) is on and detail::biquadNeedsDouble(frequency, q, sampleRate) is true, compute the same formulas in double without the Q <= 30 clamp of biquadSectionD and call the new method. systems/resonance_drift_network.h: switch the flag on in prepare() and keep it through bank_.reset().

**Failing test.** TEST_CASE "ResonanceDriftNetwork_LowPeaksKeepLevelAndPitchAt192k" in dsp/tests/unit/systems/resonance_drift_network_spectral_test.cpp: one peak, wander off, mix 1, wet gain 0 dB, anchors 20, 27 and 40 Hz, Q 12 and 17, a sine at the anchor at 48, 96 and 192 kHz; after settling the output level must match the double-precision bandpass within 0.1 dB. Today 192 kHz at 20 Hz, Q 12 reads -4.54 dB.

**Verification.** Round 1, confirmed: resonator_bank.h:648-680 computes in float and calls Biquad::setCoefficients, which always leaves the double path (biquad.h:434-439). My probe against a double reference reproduces -4.56 dB and +93 cents (192 kHz, 20 Hz, Q 12), -3.76 dB (27 Hz, Q 17), at most -0.76 dB at 96 kHz and under 0.1 dB at 48 kHz. Only one to three of the 12 peaks (anchors from 40 Hz, resonance_drift_network.h:984) at 176.4/192 kHz are materially affected.

#### VOR-077 — A stolen drone is cut off in 1 ms, with a tick

**Severity:** low (reported as medium) | **Verdict:** PLAUSIBLE | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:297, 2751-2760`

**Problem.** silence() holds the last output sample and ramps it to zero in a straight line over kSilenceRampMs = 1 ms. The value was taken from Seraphis. For a bass drone without highs that is a wideband step, and the new note, with its attack of many seconds, does not cover it.

**Consequence.** With the default 4 voices and long tails, a fifth note often takes a sounding voice. The listener hears a tick and a hole.

**Evidence.** 'static constexpr float kSilenceRampMs = 1.0f;'. Measured: noise off, 65.4 Hz, sustained, drone peak -17.5 dBFS, steal through silence() + resetForSteal() + noteOn(98 Hz), 4-pole 1 kHz high-pass: peak before the steal -100 dBFS, at the steal -50.9 to -56.0 dBFS over six steal points.

**Suggested fix.** vorago_voice.h: raise kSilenceRampMs to about 20 ms and shape the weight w as 0.5 - 0.5 * cos(pi * w). Measure the same high-pass peak for 10, 20 and 40 ms first. vorago_engine_test.cpp:1825 and vorago_voice_test.cpp:2253 and 4881 use the ramp length (2253 as the literal 48).

**Failing test.** TEST_CASE("VoragoVoice_StealHasNoTick", "[systems][vorago]") in dsp/tests/unit/systems/vorago_voice_test.cpp: the set-up above, six steal points; the high-passed peak within 10 ms of the steal must be at least 20 dB below today's -51 dBFS.

**Verification.** Round 1, plausible: vorago_voice.h:297 and :2755-2761 ramp a held sample to zero over 1 ms, and my noise-off probe reproduces a high-passed transient of -52 to -64 dBFS against a -99 dBFS floor and a -17 dBFS drone peak. The 1 ms ramp is a recorded choice gated by SC-011 (phase-10 spec.md:148-153, :1848-1850), and whether the tick is heard over the default noise layer and cavern reverb was not settled.

#### VOR-078 — Nothing tests level against polyphony: the 1/sqrt(n) voice sum gain can be removed and no test would notice

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/vorago_engine_test.cpp:1778`

**Problem.** The sum gain law is mentioned only in comments of tests that keep polyphony constant; no assertion seen compares levels at two polyphony values.

**Consequence.** A wrong or missing polyphony gain changes the loudness of every patch by up to 9 dB and is not caught.

**Evidence.** A grep for sumGain in the tests finds comments only (vorago_engine_test.cpp:1778, :2039); the law is 'return 1.0f / std::sqrt(static_cast<float>(n));' in vorago_engine.h

**Suggested fix.** Add the test; no product change.

**Failing test.** TEST_CASE("VoragoEngine_SumGainFollowsPolyphony", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: two same-seed engines with smear, sub and ghost off, polyphony 1 and 4, one note each; assert RMS(poly4)/RMS(poly1) is within 2 % of 0.5.

**Verification.** Round 1, confirmed: The law is at vorago_engine.h:1575-1576; the engine tests hold polyphony constant for comparisons (vorago_engine_test.cpp:1777-1782, :2038-2043) or assert only bounds and non-silence, and the plugin tests that switch 4 and 1 voices (ecosystem_frame_test.cpp) check focus, not level. I found no level-versus-polyphony assertion, though I ran no mutation; it is a test gap with no product defect.

#### VOR-079 — No per-push test measures the pitch of a played note

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/vorago/tests/unit/midi_event_test.cpp:190-200`

**Problem.** The MIDI tests assert voice counts and slot states; spectral analysis of the plugin appears only in the hidden audit probe and a hidden preset probe.

**Consequence.** An octave or tuning error between the MIDI note and the cloud, bodies or resonance network would pass.

**Evidence.** 'REQUIRE(engine.getActiveVoiceCount() == 1u); REQUIRE(countSlots(engine, VoiceState::Active) == 1u);'; a grep for FFT/goertzel/welch over plugins/vorago/tests finds only audit_accuracy.cpp and preset_pilot_test.cpp

**Suggested fix.** Add the test; no product change.

**Failing test.** TEST_CASE("Vorago_PlayedNotePitch", "[vorago][integration]") in plugins/vorago/tests/integration/processor_audio_test.cpp: sub tones, ghost, noise, resonance, ecology and cavern mix off, drift and mutation 0; play note 57, render 12 s; assert the strongest spectral peak of the last 4 s is within 10 cents of 220 Hz.

**Verification.** Round 1, confirmed: No per-push test measures the rendered pitch against an absolute value: midi_event_test checks slots only, and the block-rate pitch rows compare each rate with the 44.1 kHz render (block_rate_probe.h:2826-2839, expectHz appears only in the detail text). The consequence is overstated, because vorago_engine_test.cpp:1145-1149 asserts MIDI 24 gives a sub fundamental of 32.703 Hz, which covers the note-to-Hz conversion. Only the routing into cloud, bodies and resonance (vorago_voice.h:1018-1021) is unpinned, and no pitch defect is shown.

#### VOR-080 — The plain default-patch level check at plugin level passes at -80 dBFS

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/vorago/tests/integration/processor_audio_test.cpp:248-284`

**Problem.** HeldNoteIsAudible requires only a last-second peak of 1e-4, and the soak reference floor is also 1e-4 RMS.

**Consequence.** The default patch could lose 40 dB or more and both tests would stay green.

**Evidence.** 'REQUIRE(std::max(peakL, peakR) >= 1.0e-4f);' and soak_test.cpp:52 'kDefaultRmsFloor = 1e-4'

**Suggested fix.** Replace the floor with a level window taken from the product target, not from the current render.

**Failing test.** Extend SECTION HeldNoteIsAudible of Vorago_ProcessorRendersHeldNote: assert the last-second RMS of each channel is between -36 and -10 dBFS.

**Verification.** Round 1, confirmed: processor_audio_test.cpp:283 requires only a last-second peak >= 1e-4 and soak_test.cpp:52/146 uses the same 1e-4 RMS floor (that case is also [long]), so a large level drop on the default patch passes both. It is a test-strength gap with no product defect, and other cases (e.g. the cavern rmsDiff > 1e-3 check) might still catch some drops. The proposed -36 dBFS window at 8 s would fail today only because of the intended slow attack: the audibility probe reads t40 = 10.3 s for the default patch.

#### VOR-081 — The per-push factory preset sweep passes a silent preset

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/vorago/tests/integration/preset_sweep_test.cpp:139-145`

**Problem.** Vorago_PresetSweep_ShortBounded asserts finite, peak under the limiter ceiling and a non-empty block list; it has no audibility floor.

**Consequence.** A change that mutes a preset passes this sweep; the peak check cannot fail behind the limiter.

**Evidence.** 'CHECK(r.finite); CHECK(r.peak <= kShortPeakCeiling); CHECK_FALSE(r.blockPowerL.empty());'

**Suggested fix.** Add an audibility floor to the same loop.

**Failing test.** In runShortBoundedSweep: for the 8 s note-36 case assert that the mean of the last second of blockPowerL and blockPowerR corresponds to at least -60 dBFS RMS.

**Verification.** Round 1, confirmed: runShortBoundedSweep checks only finite, peak ceiling and a non-empty block list (preset_sweep_test.cpp:139-145), so a silent preset passes that per-push case. The consequence is limited because Vorago_PresetSweep_LongRender requires every 10 s window to be at least -60 dBFS (preset_sweep_test.cpp:1078-1102); it is tagged [long], so a mute would be caught nightly or locally instead of per push.

#### VOR-082 — No test checks a same-note retrigger for a click or level step

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `dsp/tests/unit/systems/vorago_engine_test.cpp:621`

**Problem.** Same-note retrigger is tested for slot and steal bookkeeping and the sustain latch; a velocity change on a sounding voice is rendered for clicks only by the hidden audit case.

**Consequence.** A retrigger at a different velocity could step the level of a long drone without any test failing.

**Evidence.** vorago_voice.h noteOn writes 'velocity_ = std::clamp(...)' directly on a live voice; the retrigger renders are in audit_accuracy.cpp:1245-1247 ([.][audit-probe])

**Suggested fix.** Add the test; if it is red, smooth velocity_ over about 20 ms in VoragoVoice for a voice that is not Idle.

**Failing test.** TEST_CASE("VoragoEngine_RetriggerIsContinuous", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: fast attack, note 36 velocity 127 for 3 s, then noteOn(36, 40); assert the max sample-to-sample step in the next 4096 samples is at most 1.5 times that of the 4096 samples before.

**Verification.** Round 1, confirmed: The retrigger cases at vorago_engine_test.cpp:621 and sustain_test.cpp:448 assert only slot and latch state, and I found no non-hidden test that renders a same-note retrigger with a changed velocity for a step; the renders are in the audit probe. vorago_voice.h:1016 writes velocity_ directly and :2686/:2697 multiply it into the excitation unsmoothed, so the risk is real. This finding is a coverage gap, and the probe's cloud-and-body rows (frame jump 1.18 against a bar of 4) show no proven audible click.

#### VOR-083 — No test seen proves a released voice ends when its loops are driven to the maximum

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** weak-tests | **At:** `plugins/vorago/tests/integration/ecosystem_frame_test.cpp:1023-1035`

**Problem.** The time-to-Idle cases run at the default surface with a 200 ms release; none sets ecology, resonance and body resonance to their maxima and waits for the voice to retire.

**Consequence.** A self-sustaining loop would keep voices rendering and sounding after note-off and would not be caught.

**Evidence.** 'rig.param(::Vorago::kEnvelopeReleaseId, shortReleaseNorm());' is the only surface change of Vorago_EcosystemFrame_FocusVoice

**Suggested fix.** Add the test; no product change unless it is red.

**Failing test.** TEST_CASE("VoragoEngine_DrivenLoopsStillRetire", "[systems][vorago][long]") in dsp/tests/unit/systems/vorago_engine_test.cpp: ecology, resonance and body parameters at their maxima, 200 ms release, noteOn, 10 s, noteOff; assert getActiveVoiceCount() == 0 within 90 s.

**Verification.** Round 1, confirmed: Retirement needs the voice level below -90 dBFS for 10 s (vorago_voice.h:2636-2641), and the time-to-Idle tests found (ecosystem_frame_test.cpp:1023-1100, vorago_engine_test.cpp:2040-2085) run without driving the loops to maximum. It is a coverage gap only: the probe audit_accuracy-F5-tail.csv shows the output falling below -90 dBFS with ecology mix 1 and loop gain 0.9, and with body resonance 1, so no stuck voice is shown.

#### VOR-084 — Spawn Rate is shown in Hz but the real rate is that value times the bloom depth

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** bloom-cloud | **At:** `dsp/include/krate/dsp/systems/bloom_engine.h:960-962`

**Problem.** The spawn probability is spawnRateHz x wake x smoothed depth, while the display shows spawnRateHz alone.

**Consequence.** With the ecosystem off and Depth 25 %, a displayed 0.0100 Hz blooms every 400 s, not every 100 s.

**Evidence.** `const float gate = dormant_ ? 0.0f : wake_ * smoothedDepth;` `spawnRateHz_ * gate * kControlChunkSamples * invSampleRate_`

**Suggested fix.** controlStep(): use depth only as an on/off gate for the clock (p = rate x wake when depth > 0), since depth already scales the child level.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-085 — At high Damper Depth the dampers stick at the +-1.5 octave limit

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:1096-1105`

**Problem.** The walk has a standard deviation of 0.5 and is divided by 0.5, so depth 1 has a standard deviation of 1.5 octaves against a hard clamp at 1.5.

**Consequence.** The dampers stand still at one end for part of the time instead of wandering; the Movement macro reaches depth 0.8.

**Evidence.** `o = std::clamp(o, -kMaxDamperOctaves, kMaxDamperOctaves);`, 300 s, 8 lines: at the limit 0.0 % of the time at depth 0.35, 6.7 % at 0.70, 11.7 % at 0.80, 22.1 % at 1.0.

**Suggested fix.** publishDamperOffsets(): replace the clamp by a soft limit, kMaxDamperOctaves * tanh(o / kMaxDamperOctaves).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-086 — Phase 14 FR-015: factory preset pairs stay under the distinctness floor (recorded, not gated)

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** compromises | **At:** `tools/vorago_preset_defs.h:1`

**Problem.** The promised floor between every preset pair was re-scoped by the 2026-09-30 ruling to a record only, and 161 of 861 pairs are under it.

**Consequence.** Some factory presets, such as Wind Through Basalt and Swarm Breath, differ less than one preset does from a reseed of itself.

**Evidence.** sweep6b_aggregate.log:3668-3669: 'Pairs 861: min d 0.9499 (Wind Through Basalt vs Swarm Breath, floor 5.7356) ... pairs below floor: 161'.

**Suggested fix.** tools/vorago_preset_defs.h: re-author the closest pairs, starting with Wind Through Basalt / Swarm Breath.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-088 — Res Grav tooltip describes pitch down/up; the knob pulls toward or away from the played note's ratios

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:278`

**Problem.** Hybrid gravity interpolates from free to keyed anchors, so the sign is toward or away from the note, not down or up.

**Consequence.** The tooltip misleads about what the knob does.

**Evidence.** resonance_drift_network.h:1481 'log2Hz = p.freeLog2Hz + gravity_ * (keyedLog2 - p.freeLog2Hz);'

**Suggested fix.** editor.uidesc tooltip: 'toward (positive) or away from (negative) the played note's ratios'; keep it a text-only change.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-089 — Header Gain and Saturation sliders show no number or unit

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/vorago/resources/editor.uidesc:125-132`

**Problem.** These CSliders draw only a value bar and have no readout or popup.

**Consequence.** The master level in dB and the saturation percentage cannot be read in the editor.

**Evidence.** <view class="CSlider" control-tag="MasterGain" ... draw-value="true" .../> with no readout view.

**Suggested fix.** Add a value readout for tags 0 and 3, keeping the sliders' drag edits unchanged.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-090 — A dropped final ecosystem frame leaves the habitat showing the ended note

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** editor-wiring | **At:** `plugins/vorago/src/processor/processor.cpp:505-562`

**Problem.** The trigger state is committed before the block is obtained, and the no-voice state fires only once, so a full queue at that moment is never retried.

**Consequence.** After a UI stall the view can keep the old agents and voice count until the next note.

**Evidence.** 'frameLastStep_ = step; ... ++frameSkippedBlocks_; return;' with step 0 and agentCount 0 constant afterwards.

**Suggested fix.** publishEcosystemFrame: on a skipped block set frameResyncPending_ so the next block retries, keeping the audio thread non-blocking.

**Also reported as.** process-threads: A skipped last ecosystem frame leaves the habitat display standing. The change trackers are updated before the transport, so a frame that finds no free block is never sent again. Fix proposed there: publishEcosystemFrame(): in the skipped branch set frameResyncPending_ to true, so the next call fills again.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-092 — After a preset load the ghosts go on replaying the previous preset

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** engine-ghosts | **At:** `plugins/vorago/src/processor/processor.cpp:593-615`

**Problem.** setState() asks for a parameter push and a latch release only; the 20 s capture ring and the live 12 s grains of the ghost tap keep the old preset's sound.

**Consequence.** In a preset with ghosts up, a note played in the first 20 to 30 s after the load can be joined by fragments of the preset before it.

**Evidence.** `forcePushPending_.store(true, ...); slicer_->requestStateLoaded(); latchReleasePending_.store(true, ...);` and no call that reaches atmos_; atmosphere_engine.h reset() is called only by the engine's reset() and silence().

**Suggested fix.** On a state load, fade the ghost tap out, retire the live grains and refuse birth ages older than the load; this can wait for a user ruling.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-093 — The brown source is flat below 142 Hz, although it is documented as -6 dB per octave

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-noise-resonance | **At:** `dsp/include/krate/dsp/processors/noise_generator.h:634`

**Problem.** The leak constant of 1.12 ms puts the corner of the integrator at 142 Hz, in the middle of the range where Vorago uses it.

**Consequence.** The 70 Hz line of the default Direct slot is about 4 dB weaker against the 140 Hz line than with true brown noise, and 31 Hz lacks about 13 dB.

**Evidence.** brownPrevious_ = brownLeak_ * brownPrevious_ + (1.0f - brownLeak_) * whiteNoise; octave bands relative to 1 kHz: 31 Hz +16.9, 62 Hz +16.2, 125 Hz +14.2, 250 Hz +10.8, 500 Hz +5.7 dB, where a 1/f^2 spectrum has +30, +24, +18, +12, +6 dB.

**Suggested fix.** Give Vorago's brown sources a corner near 20 Hz through a setter of NoiseGenerator that leaves the other plugins at the present value, and measure the brown level again.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-094 — The lowest drifting resonances move in pitch steps at 96 and 192 kHz

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-noise-resonance | **At:** `dsp/include/krate/dsp/processors/resonator_bank.h:677`

**Problem.** The resonators are direct-form biquads with float coefficients, a form whose pole position is rounded coarsely when the frequency is far below the sample rate.

**Consequence.** A 20 to 30 Hz peak of the drift network (ratio 0.5 on a low note) is up to 62 cents off at 96 kHz and 214 cents at 192 kHz and drifts in steps; at 48 kHz the error is at most 14 cents.

**Evidence.** coeffs.a1 = a1 * invA0 in float; pole frequency computed from the rounded coefficients, Q 12, 20 to 30 Hz: rms error 4.9 cents at 48 kHz, 19.6 at 96 kHz, 76 at 192 kHz.

**Suggested fix.** In updateFilterCoefficients() and the filter it drives use double coefficients and states, or replace the biquad by a state-variable band-pass solved for the high-pass first.

**Sources.** Julius O. Smith III, Digital State-Variable Filters, CCRMA tutorial, 2026, section 7.2 and table 2 (direct-form error 0.27 at 20 Hz, Q 10, 192 kHz, against 3.7e-6 for the state-variable form): https://ccrma.stanford.edu/~jos/svf/svf.pdf

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-095 — With a long Space Decay the tail stays brighter than air allows, even at full Darkness

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-smear-cavern | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:617-629`

**Problem.** Darkness sets the treble decay as a fixed fraction of Decay, while air absorption is a loss per metre that limits the treble decay whatever the walls do.

**Consequence.** At Decay 60 s the 2 kHz decay is about three times the limit of real air, roughly 5 dB too much steady level there, so the largest caverns sound brighter than the smaller ones.

**Evidence.** Noise-burst T60 at 44.1 kHz, Breath 0, dampers 0, Decay 60 s: 43.5 s at 2 kHz with Darkness 0.8 and 38.9 s with Darkness 1; 12 to 16 dB per km at 2 kHz allow 60 / (0.012 to 0.016 * 343) = 14.6 to 10.9 s; at the default 20 s the 13.1 s measured fits.

**Suggested fix.** cavern_verb.h, setDarkness() and setDecaySeconds(): raise the engine damping with Decay so that 1 / T60 = 1 / T60_wall + 1 / T60_air holds near 2 kHz.

**Sources.** Julius O. Smith III, Physical Audio Signal Processing, W3K Publishing, 2010, section Air Absorption, Table B.2 (adapted from Moorer 1979; only the 1 and 2 kHz columns are used here)

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-096 — With Weight and Mass both at full, the shared sub saturator makes an off-key tone at 11/12 of the note

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-sub-bloom | **At:** `dsp/include/krate/dsp/systems/subharmonic_engine.h:1264-1266`

**Problem.** The three sub tones are summed before one tanh stage, so 2f/3 + f/2 - f/4 gives a combination tone at 11f/12, about 1.5 semitones under the note.

**Consequence.** A faint flutter at f/12 (4.6 Hz at A1) against the note itself, only at the top of both macros.

**Evidence.** `y = saturator_.processSample(y)` on the sum; measured at 55 Hz: 11f/12 at -73 dB by default, -48 dB at +9 dB, -35 dB at +15 dB (f/2 is then at -8 dB).

**Suggested fix.** SubharmonicEngine::renderChunk: saturate the 2f/3 tone apart from the two octave tones, or leave it out of the drive.

**Sources.** J. H. E. Cartwright, D. L. Gonzalez, O. Piro, Pitch perception: A dynamical-systems perspective, PNAS 98 (2001), arXiv nlin/0210065, Appendix: combination tones of passive non-linearities. Read in full text.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-097 — Formatted strings repeat the registered unit

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** macros-parameters | **At:** `plugins/vorago/src/parameters/space_params.h:225-260`

**Problem.** Formatters append 'dB', '%', 'Hz', 's', 'ms' or 'x' to strings of parameters that also register that unit.

**Consequence.** Hosts that append ParameterInfo units show it twice, such as '20.0 s s'.

**Evidence.** STR16("Space Decay"), STR16("s") with snprintf(text, sizeof(text), "%.1f s", ...)

**Suggested fix.** Drop the suffix from the formatters or the units from registration.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-098 — List values between steps are rounded differently by host display and processor

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** macros-parameters | **At:** `plugins/vorago/src/parameters/param_mapping.h:57-60`

**Problem.** indexFromNormalized rounds n*(count-1), while StringListParameter maps n by floor(n*count).

**Consequence.** An automation value between steps (11-entry material list, n = 0.09) displays entry 0 while the processor plays entry 1.

**Evidence.** static_cast<int>(std::clamp(n, 0.0, 1.0) * (count - 1) + 0.5)

**Suggested fix.** Use min(count-1, int(n*count)) in indexFromNormalized.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-099 — Ghost Blur, Reverse Probability and Event Triggers are dead at the default Ghost Peak Level

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** macros-parameters | **At:** `dsp/include/krate/dsp/systems/vorago_engine.h:1759`

**Problem.** The ghost level is ghostPeak_ * request and the Peak Level default is 0.

**Consequence.** Three controls have no effect until Peak Level or Fog is raised, and the editor does not say so.

**Evidence.** atmos_.setLevel(ghostPeak_ * ghost);  with GhostParams peakLevel{0.0f}

**Suggested fix.** Dim the three controls, or note the dependency in their tooltips.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-100 — Release tails above the polyphony limit stop following the macros and base values

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** macros-parameters | **At:** `dsp/include/krate/dsp/systems/vorago_macro_matrix.h:1073`

**Problem.** apply() writes only voices below getPolyphony(), while orphaned tails keep rendering.

**Consequence.** After polyphony is lowered, a long release ignores later macro and parameter moves.

**Evidence.** const std::size_t voiceCount = engine.getPolyphony();

**Suggested fix.** Loop to VoragoEngine::kMaxVoices.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-102 — With a short Space Decay the Darkness control cuts the mid-range decay to a fraction of the value shown

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:618-621`

**Problem.** Darkness maps to a loop damping of 0.5 to 1 that does not depend on the decay time, so at short decays it dominates from 250 Hz up.

**Consequence.** Decay 2 s at Darkness 1 rings 0.35 s at 500 Hz; at the default 20 s the error is only 16 %.

**Evidence.** Measured T60 at Decay 2 s: 250 Hz 1.29 s and 500 Hz 0.97 s at Darkness 0.5, 0.42 s and 0.35 s at Darkness 1; `engine_.setDamping(kCavernDampingFloor + ...)`.

**Suggested fix.** cavern_verb.h: reduce the damping passed on by setDarkness when ctlDecay_ is under about 8 s, and call it again from setDecaySeconds.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-103 — setState can lose a value to a pending automation value delivered during the copy

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** process-threads | **At:** `plugins/vorago/src/processor/processor.cpp:604-612`

**Problem.** The packs are copied before requestStateLoaded(), so process() can still store an old pending curve value over a field that was just loaded.

**Consequence.** In a window of microseconds one parameter keeps its old value after a preset load while the controller shows the new one.

**Evidence.** `copyComponentState(loaded.refs(), statePacks());` comes eight lines before `slicer_->requestStateLoaded();`, and the slicer drops pending values only when it sees that request.

**Suggested fix.** Processor::setState: call slicer_->requestStateLoaded() once before copyComponentState() and again after it.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-104 — getState can miss a value delivered between its two reads

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** process-threads | **At:** `plugins/vorago/src/processor/processor.cpp:626-632`

**Problem.** getState copies the packs first and reads the pending values second; a value delivered in between is in neither.

**Consequence.** A save at that moment stores the parameter's previous value.

**Evidence.** `copyComponentState(statePacks(), image.refs());` then `slicer_->readPending(...)`; endPending() clears the mirror after delivery.

**Suggested fix.** Processor::getState: collect the pending values into a fixed array first, then copy the packs, then lay the values over the copy.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-105 — After a steal or on a fresh voice the silent peaks glide from the old note instead of starting on the new one

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** resonance | **At:** `dsp/include/krate/dsp/systems/resonance_drift_network.h:1671-1676`

**Problem.** reset() snaps the peaks to the previous note, noteOn() then only marks the anchors dirty, and the slew limit (0.02 octave per 64 samples at 44.1 kHz) applies although nothing rings yet.

**Consequence.** In Keyed mode a jump of three octaves sweeps the peaks for about 0.2 s, mostly hidden by the slow attack.

**Evidence.** 'p.appliedLog2Hz = std::clamp(p.targetLog2Hz, p.appliedLog2Hz - freqSlewStepOct_, p.appliedLog2Hz + freqSlewStepOct_)' runs for every engineActive peak; vorago_engine.h:1942-1943 calls resetForSteal() and then noteOn().

**Suggested fix.** Let setNoteFrequency() re-snap the control state (snapControlState) when no sample was rendered since the last reset.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-107 — A new stage time does not reach the stage that is running

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** voice-body | **At:** `dsp/include/krate/dsp/systems/vorago_voice.h:2040-2059`

**Problem.** applyStage() uses MultiStageEnvelope::setStage(), which stores the time but never recalculates the running stage, as setStageTime() does.

**Consequence.** Shortening a 120 s attack while waiting for the note changes nothing until the next note.

**Evidence.** multi_stage_envelope.h: setStageTime() ends in 'recalcCurrentStage()', setStage() has no such call.

**Suggested fix.** In applyStage() also call mse_.setStageTime(st, ms), and take u in shapeAttack() from the linear stage output, (e - e0) / span, so the gain does not step when the total changes.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-F104 — Raising Early Absorption from 0 puts a small tick into the early reflections

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/effects/cavern_verb.h:993-999`

**Problem.** Leaving the bypass sets the twelve tap filter states to 0 while the taps carry signal, so every tap starts again from silence in one sample.

**Consequence.** A faint tick when Early Absorption leaves 0 under a held note, mostly masked in louder patches.

**Evidence.** `if (!bypass && absorptionBypass_) { for (auto& tap : taps_) { tap.state = 0.0f; } }`. Default patch, 0 to 1: sample step 1.8x the drone's, energy above 5 kHz -83.8 dBFS (+55 dB); with the fix 1.0x and -111.4 dBFS.

**Suggested fix.** updateAbsorption(): start each state from the tap's current input, `taps_[i].state = erLine_.readLinear(chunkTapDelayStart_[i]);`.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### VOR-F203 — All six ecosystem steps and the smear, ghost and cavern transforms fall into the same 64-sample slice: at 96 kHz / 64 that block takes 93 % of its time with the default patch, against 53 % for the others

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/ecosystem_engine.h:388-394, 430-446`

**Problem.** Every EcosystemEngine starts with chunkPhase_ = 0 and runs its 48-agent simulationStep() on every 8th control chunk. All six voices, the idle ones too, are prepared and advanced together, so six steps run in chunk 7 of every 8. The smear hop (every 8, 16 or 32 chunks at 48, 96 and 192 kHz) and the ghost blur and cavern diffusion hops (half that distance) are counted from the same start and end in the same chunk.

**Consequence.** The load comes in spikes. At 96 kHz / 64 samples the default patch with 4 notes stays just inside the deadline in its slowest slot, and six voices with full Ghosts, Smear, Richness and Ecosystem Depth miss it there by about 30 %, on a 2.1 GHz server core. On any machine the slowest slot, not the average, sets the smallest usable buffer.

**Evidence.** `if (++chunkPhase_ >= stepChunks_) { chunkPhase_ = 0u; simulationStep(); }` with `chunkPhase_ = 0;` in prepare() and reset(). Real Processor, GCC Release, Xeon 2.10 GHz, minimum of 5 runs per block index. 96 kHz / 64, default patch, 4 notes: median 355 us (53 % of 667 us), 99.9th percentile 654 us (98 %), mean of slot 15 of every 16 = 93 %. 96 kHz / 64, six voices with the settings above: median 545 us (82 %), 99.9th percentile 884 us (133 %). 96 kHz / 128, default: 54 % and 77 %. 48 kHz / 64: 28 % and 50 % default, 42 % and 63 % with six voices. Split of the slowest slot at 96 kHz, default patch: voices 448 us against about 300 us in the other slots (one simulationStep costs 14 to 25 us, times 6), smear hop 71 us, ghost blur hop about 28 us extra, cavern hop about 20 us extra. With the start phases 0, 1, 2, 4, 5, 6 written into the six ecosystems in a probe, the 99th percentile of the engine and cavern chain fell from 613 to 486 us (default) and from 785 to 662 us (six voices) at 96 kHz, and from 722 to 589 us (six voices) at 48 kHz, with the median 3 to 5 % higher.

**Suggested fix.** dsp/include/krate/dsp/systems/ecosystem_engine.h: add `std::size_t stepPhaseChunks = 0;` to PrepareConfig, clamp it to [0, stepChunks_ - 1], and set chunkPhase_ to it instead of 0 in prepare() and reset(). Pass it through VoragoVoiceConfig and VoragoVoice::prepare (vorago_voice.h:579-584). In VoragoEngine::prepare step 3 give voice v the phase {0, 1, 2, 4, 5, 6}[v]; voice 0 keeps phase 0, so a single note on voice 0 renders as before. The other voices see their first step up to 6 chunks (8 ms at 48 kHz) earlier, which is far below the time scale of the colony. Default 0 keeps every other user of the class unchanged. A voice reset by a steal starts its phase again from that chunk; the per-voice values still keep the voices of one stolen chord apart. The transform hops can stay where they are: moving them would change the latency or the phase draws.

**Failing test.** TEST_CASE("VoragoEngine_EcosystemStepsAreSpreadOverTheChunks", "[systems][vorago]") in dsp/tests/unit/systems/vorago_engine_test.cpp: prepare an engine with 6 voices, render 64 control chunks one at a time, and after each chunk count the voices whose ecosystem step counter moved (EcosystemEngine::getControlStepCount()). Assert at most one voice steps per chunk; today all six step in the same one. Timing companion in plugins/vorago/tests/integration/processor_cpu_test.cpp, TEST_CASE("Vorago_PeakSliceLoad", "[vorago][.perf][performance]"): 96 kHz, 64-sample calls, default patch, 4 notes, minimum per block index over 5 runs; assert 99th percentile / median <= 1.55 (today 1.79, 1.36 for the engine and cavern chain with the phases above).

**Verification.** Round 1, confirmed: Every ecosystem starts with chunkPhase_ = 0 (ecosystem_engine.h:392, 436) and idle voices advance it too (vorago_voice.h:2785), so in a fresh instance the six steps share one chunk; my engine-only probe read about 500 us in one slot of eight against about 310 us in the others at both 48 and 96 kHz. The consequence is smaller than stated: the default patch stays under the deadline, misses need 96 kHz with 64 samples plus near-maximum settings on a slow server core, and any steal or recovery reset re-zeroes that voice's phase at another chunk, so the alignment does not survive normal voice stealing. This is a load-flattening improvement rather than a defect in common use.

## Appendix A — Refuted findings

| ID | Title | File | Why |
|---|---|---|---|
| VOR-032 | The first child mutes the six top partials of the cloud at once, 45 seconds before it is heard itself | dsp/include/krate/dsp/systems/vorago_voice.h:2561-2621 | Round 1, refuted: The code does mute the unused reserved slots as soon as one child is live (bloom_engine.h:1557-1560, vorago_voice.h:2614-2616), but this is the documented design: the region [reserveBase, capacity) belongs to the bloom while a child lives (vorago_voice.h:2515-2525 and 2595-2599, specs/vorago-phase10-voice-engine/spec.md:736). The edges go through the cloud's amplitude smoother, so there is no click. The timbre step at bright tilt is a consequence of that choice and is small at the default tilt. |
| VOR-038 | Phase 13c FR-017b / D14.2: the Tidal Depth parameter is nearly inaudible | dsp/include/krate/dsp/systems/vorago_engine.h:1814-1822 | Round 1, refuted: The code is as described (the tide lane only feeds smear_ at vorago_engine.h:1821-1822) and the audit probe shows Tidal Depth to be near inaudible. This is a documented user ruling, though: B-12 in specs/vorago-phase13c-capability-audibility/spec.md:1021-1040 surfaced D14.2 after gain and rate ladders with the fog as the ceiling and the tide lane gain kept at 1.0, and phase 14 lists it in kRuledClaims (spec.md:1758). |
| VOR-040 | A stolen voice replays the same colony, events, breath and tide from second zero | dsp/include/krate/dsp/systems/vorago_voice.h:1963-1974 | Round 1, refuted: The rewind on steal is real (vorago_voice.h:844, :1927-1990; vorago_engine.h:1940-1944) but deliberate: the teardown is documented as restoring run state, and specs/vorago-phase10-voice-engine/spec.md:2200-2207 states that a voice reused after a steal replays the same trajectory and calls it intended for reproducible preset renders (FR-048). That sentence's 'at noteOn' wording predates ruling Q-M (spec.md:267-272), which concerns idle and retired slots, not the steal teardown. |
| VOR-059 | Life macro's ecosystem-depth row is clamped from Life 23 % up | dsp/include/krate/dsp/systems/vorago_macro_matrix.h:638-645 | Round 1, refuted: The clamp is real (vorago_voice.h:1546-1551, row at vorago_macro_matrix.h:638-643), but 0.65 was adopted on purpose under FR-010d so the row has travel from a low stored depth (companion 900 = 0.15), and the saturation at the 0.85 default was recorded at adoption (specs/vorago-phase13d-engine-ceilings/plan.md:820, compliance.md:7). At default depth only 0.15 of headroom exists with any amount, so the suggested 0.15 only reshapes the curve and undoes that adoption. Only the comment at vorago_macro_matrix.h:637 saying the amount shrinks to 0.15 is stale. |
| VOR-074 | With a short release the sub rings on for about ten seconds after the drone is gone | dsp/include/krate/dsp/systems/subharmonic_engine.h:244 | Round 1, refuted: The follower is not what limits the sub: its tau is about 127 ms in the squared domain (envelope_follower.h:329-345), and an engine probe with its release patched from 800 to 60 ms gave the same 4 dB/s tracking-gain fall. At note 36 with 500 ms release the drone itself is still ringing at that rate in the right channel with the subs muted (-16.8 held, -27.4 dBFS at +4 s, also 11 dB down), while only the left dies fast (-58.6 at +2 s), which is what the finding appears to have measured. At notes 31 and 48 the sub falls with the rest of the drone. |

## Appendix B — Gaps the critic named

- **live-changes** (plugins/vorago/src/processor/processor.cpp (pushVoiceParams, pushEngParams, pushCavernParams, pushMacroBases, pushAllSurfaces), dsp/include/krate/dsp/systems/vorago_engine.h (applyVoiceParams and the sub, smear and ghost setters), dsp/include/krate/dsp/systems/vorago_voice.h (setters, lines 1246-1740), dsp/include/krate/dsp/systems/resonance_drift_network.h (setAnchorMode, setOctaveLock), dsp/include/krate/dsp/systems/feedback_ecology.h (filter mode change), dsp/include/krate/dsp/effects/cavern_verb.h (setters), plugins/vorago/tests/integration/continuity_test.cpp): A drone is held for minutes while the player turns controls, steps menus and browses presets, so a click, burst, dropout or level jump on a live change is fully exposed. Each live change that a hunter did measure had a defect (VOR-005, 015, 018, 019, 035, 067, 070), but the rest was left open: process-threads did not measure clicks from preset loads that change body materials, noise models or the reverb matrix; voice-body did not search for clicks on a material change; feedback-ecology only read the filter mode change. plugins/vorago/tests/integration/continuity_test.cpp steps every parameter through the Processor, but it does not close this: continuous parameters move only 1/64 of their range per step, class C rows are checked only for finite samples and the limiter ceiling, the steps start 1 s into a 20 s attack and are judged against the largest sample step anywhere in the whole render, and no preset load is tested.
- **peak-slice-load** (dsp/include/krate/dsp/systems/vorago_engine.h (processStereoBlock, control step, noteOn and steal path, setSeed, rewindIdleVoices), dsp/include/krate/dsp/processors/spectral_smear.h (hop processing), dsp/include/krate/dsp/effects/cavern_verb.h (processStereoBlock, rebuildMatrixFromSeed), plugins/vorago/src/processor/processor.cpp (pushAllSurfaces, pushEngParams, renderSlice), plugins/vorago/src/engine/vorago_engine_config.h, plugins/vorago/tests/integration/processor_cpu_test.cpp): Dropouts at small host buffers although the average load is fine. The plugin's CPU test takes the best mean over 100 blocks at 4 voices, so it cannot see a single slow block. engine-ghosts timed 64-sample slices once, on a loaded machine with the default patch and 4 voices: 410 us typical, 650 to 674 us in every eighth slice, of 1333 us available. Six voices, 64 grains, ghost blur, a steal or a preset load in the same slice, and 96 or 192 kHz were not measured. The transforms of smear, cavern diffusion and ghosts share one start point, so their hops can fall into the same slice, and at higher rates the transforms grow while a 64-sample block gets shorter.
