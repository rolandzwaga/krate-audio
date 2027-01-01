# Ruinae audit — 2027-01-01

Plugin version 1.3.2. Fix plan: [fix-plan.md](fix-plan.md).

## 1. Summary

The surviving findings show one critical and many high and medium defects: notes that never stop, and several advertised controls and modes that are silent, mono, out of tune or without effect. Most are in the arpeggiator and the DSP.

**Stuck notes and arp timing**
- The arp keeps playing after keys are up: Scale Quantize Input with an out-of-scale key (RUI-001), Latch turned off (RUI-005).
- Notes hang with Slide steps or Retrigger before Tie/Slide (RUI-003, RUI-009, RUI-028).
- A falling host tempo restarts the arp at step 0 every block (RUI-008). Swing, rate changes, ratchets and conditions misplace or drop steps (RUI-004, RUI-027, RUI-029, RUI-030).

**Oscillators silent or wrong**
- Phase knob does nothing (RUI-022); Particle Burst is silent (RUI-023).
- Phase Distortion resonant waves are mostly silence (RUI-013); Sync Reverse is badly band-limited (RUI-014).
- Spectral Morph at OSC B does not play OSC B (RUI-020).

**Effects**
- Tape delay self-oscillates at default Feedback (RUI-006).
- Chorus is mono at defaults (RUI-016); Phaser sweeps the wrong end of the spectrum (RUI-021).
- Harmonizer is out of tune or loses energy (RUI-017, RUI-018).
- Spectral delay Freeze retunes the sound (RUI-019).
- Hall reverb has weak bass decay, sparse resonances, a draining Freeze and a dead Diffusion knob (RUI-052 to RUI-055).
- Granular delay drops notes, ends in DC, stays silent under Freeze or loses Pitch (RUI-F201, F202, F203, F205).

**Filters, distortion, clicks**
- SVF shelves are wrong (RUI-011); several filters are off pitch or off voicing (RUI-012, RUI-044, RUI-045).
- Distortions alias or act as volume controls (RUI-015, RUI-046, RUI-047).
- Clicks or old audio on mode, mix, delay-type and polyphony changes (RUI-033, RUI-034, RUI-039, RUI-040, RUI-F104).

**Controls, modulation, editor, presets**
- Opening the editor rewrites muted trance-gate steps with Euclidean on (RUI-002); without an editor those parameters do not reach the sound (RUI-031).
- Typed values in the host jump to minimum or maximum (RUI-F301).
- Dead or mislabelled controls include RUI-060, RUI-063, RUI-064, RUI-F302, RUI-F303.
- Synced and audio-following mod sources run off time or misread input (RUI-024, RUI-025, RUI-067 to RUI-070).
- Factory presets with modulation or gating that does nothing (RUI-061, RUI-062).

**Not looked at.** 27 low findings are UNVERIFIED (RUI-071 to RUI-086, RUI-F106, F107, F209 to F213, F306 to F309); RUI-051 is PLAUSIBLE. Several areas were only read; most measurements drove DSP classes or the engine, not the plugin in a host. Not covered, among others: CPU cost of parameter pushes, voice stealing under dense arp playing, Gradus's slide handling, factory arp presets against the arp defects, unchanged parts of the editor layout, value text in custom views and most November regression-test bodies.

## 2. Statistics

| Severity | CONFIRMED | PLAUSIBLE | UNVERIFIED | Total |
|---|---|---|---|---|
| critical | 1 | 0 | 0 | 1 |
| high | 16 | 0 | 0 | 16 |
| medium | 65 | 0 | 0 | 65 |
| low | 6 | 1 | 27 | 34 |

Refuted: 1. CONFIRMED = the verifier agreed; PLAUSIBLE = the verifiers disagreed or could not settle it; UNVERIFIED = nobody checked it (the low findings, by design, and anything the agent ceiling cut off).

## 3. Scope

This audit covers what the audit of 2026-11-16 (`specs/ruinae-audit/`) did not: the published literature, new measurements, code changed since commit 536d8af3, and whether that audit's critical, high and medium fixes still hold. Left out because a permanent check guards it: allocation in `process()`, the state and preset paths, block size and sample rate (the rows in `plugins/ruinae/tests/block_rate_baseline.txt` are known), editor windows and zoom, compiler warnings, fast-math and portability. Left out by choice: documentation drift, duplicated code and general code quality.

```text

changed-arp
  read: dsp/include/krate/dsp/processors/arpeggiator_core.h, dsp/include/krate/dsp/processors/arpeggiator_core.cpp, dsp/include/krate/dsp/core/musical_step_clock.h, dsp/include/krate/dsp/core/transport_sync.h, plugins/ruinae/src/processor/processor_midi.cpp (diff), plugins/ruinae/src/processor/processor.cpp (lines 170-640), plugins/ruinae/src/processor/processor_params.cpp (arp parts), plugins/ruinae/src/processor/processor_state.cpp (lines 60-160), plugins/ruinae/src/parameters/arpeggiator_params.h (diff), plugins/shared/src/parameters/arp_params_common.h (diff)
  not checked: All numbers come from a harness around ArpeggiatorCore that copies renderArpSlice's sync and call pattern and the ledger rule of routeArpSlideBatch; the plugin itself was not built or run.; Voice stealing in RuinaeEngine when chords, ratchets and long gates need more than 16 notes: the engine's voice allocator was not read.; How Gradus handles slide events after the core (MidiNoteDelay and audition voice) was not read; statements about Gradus rest on the shared core.; Speed curves: the code was read, no drift run was made; Ruinae has no speed-curve parameters.; The factory arp presets were not searched for combinations that trigger these defects.
changed-editor
  read: plugins/ruinae/src/controller/controller.cpp, plugins/ruinae/src/controller/controller_view_sync.cpp, plugins/ruinae/src/controller/controller_verify_view.cpp, plugins/ruinae/src/controller/controller_mod_matrix.cpp (diff), plugins/ruinae/src/controller/controller_presets.cpp, plugins/ruinae/src/controller/controller_settings.cpp, plugins/ruinae/src/controller/controller_arp.cpp (diff), plugins/ruinae/src/controller/controller_adsr.cpp (diff), plugins/ruinae/src/controller/editor_views.h, plugins/ruinae/src/controller/view_sync_rules.h, plugins/ruinae/resources/editor.uidesc (diff only)
  not checked: control-tags, menu/segment entries and parameter/control coverage of the unchanged parts of editor.uidesc; pushGlobalRouteSlot and ring-indicator arc maths (unchanged); headless reproduction of finding 1 (established by code reading and computed patterns)
changed-effects
  read: plugins/ruinae/src/engine/ruinae_effects_chain.h, plugins/ruinae/src/processor/processor_params.cpp, dsp/include/krate/dsp/effects/spectral_delay.h, dsp/include/krate/dsp/effects/digital_delay.h, dsp/include/krate/dsp/effects/ping_pong_delay.h, dsp/include/krate/dsp/effects/tape_delay.h, dsp/include/krate/dsp/effects/fdn_reverb.h, dsp/include/krate/dsp/effects/reverb.h, dsp/include/krate/dsp/systems/feedback_network.h, dsp/include/krate/dsp/systems/flexible_feedback_network.h, dsp/include/krate/dsp/systems/harmonizer_engine.h, dsp/include/krate/dsp/systems/tap_manager.h, dsp/include/krate/dsp/processors/pitch_shift_processor.h, dsp/include/krate/dsp/primitives/reference_latency_pad.h, dsp/include/krate/dsp/processors/phaser.h, dsp/include/krate/dsp/primitives/dc_blocker.h
  not checked: granular_distortion.h and spectral_distortion.h: their changes since 536d8af3 were not read (only the tilt pivot of spectral_distortion.h was seen); granular_delay.h, flanger.h and chorus.h have no changes since 536d8af3 and were not read; granular_delay.h only ran as part of the chain probes; crossfading_delay_line.h changed by 465 lines but is not in the list of this area and was not read; Harmonizer: the wet signal is late against the undelayed dry one in Granular and Phase Vocoder mode while the chain reports no latency; not measured and not reported, it may be accepted; Digital delay era switch away from 44.1 kHz, and the phase jump when the spectral freeze drift wraps: suspected from the code, not measured, not reported; The probes drove RuinaeEffectsChain directly, not the whole Processor; timings are from a shared 4-core Linux machine
changed-parameters
  read: plugins/ruinae/src/processor/processor_params.cpp, plugins/ruinae/src/processor/processor_midi.cpp (onControlTick), plugins/ruinae/src/processor/processor.cpp (setActive, resetPlayingState), plugins/ruinae/src/processor/processor_state.cpp (diff), plugins/ruinae/src/parameters/component_state.h, plugins/ruinae/src/parameters/ packs: diffs; registration, handler and apply-to-controller round trip and defaults compared by a compiled probe over all pack-registered IDs, plugins/ruinae/src/controller/controller_presets.cpp (applyStateToParams), plugins/shared/src/parameters/arp_params_common.h (diff), dsp/include/krate/dsp/systems/modulation_engine.h (setRouting, getModulationOffset), dsp/include/krate/dsp/effects/spectral_delay.h (new spread direction and curve entries, by grep), tools/ruinae_preset_format.h (pack field coverage, by script)
  not checked: Display text against DSP units for each continuous parameter (controller_param_display.cpp is unchanged since 536d8af3); tools/ruinae_preset_generator.cpp factory definition values; UI-only and output parameters that controller.cpp registers itself (no DSP use checked); The finding is from code reading; no processor test was run
changed-process
  read: plugins/ruinae/src/processor/processor.cpp, plugins/ruinae/src/processor/processor.h (from line 269, in part), plugins/ruinae/src/processor/processor_midi.cpp, plugins/ruinae/src/processor/processor_params.cpp, plugins/ruinae/src/processor/processor_messaging.cpp, plugins/ruinae/src/processor/processor_state.cpp, plugins/shared/src/processor/block_slicer.h, plugins/shared/src/processor/block_automation.h (from line 130), plugins/shared/src/processor/block_event_cursor.h, plugins/shared/src/processor/host_transport.h, plugins/shared/src/processor/process_bus.h, dsp/include/krate/dsp/processors/arpeggiator_core.h and .cpp (only the parts the process path depends on), plugins/ruinae/src/engine/ruinae_engine.h and ruinae_effects_chain.h (only the setters a parameter push calls)
  not checked: Nothing was built, run or measured: a repository hook blocks builds and test runs on an unchanged source tree. Every finding rests on the code read and on hand calculation.; The CPU cost of a full parameter push on every 64-sample tick while Filter Cutoff is automated.; Whether every engine and voice setter keeps its effect when it is pushed once instead of on every block: the modulation type, delay, reverb, harmonizer, LFO, chaos, sample and hold, random, rungler and trance gate setters were read, the per-voice filter and distortion setters were not.; Bypass: plugin_ids.h has only the per-slot mod matrix bypass, so there was no plugin bypass to check.
changed-voice
  read: plugins/ruinae/src/engine/ruinae_voice.h, plugins/ruinae/src/engine/ruinae_engine.h, plugins/ruinae/src/processor/processor_params.cpp, dsp/include/krate/dsp/core/control_clock.h, dsp/include/krate/dsp/core/musical_step_clock.h, dsp/include/krate/dsp/primitives/smoother.h, dsp/include/krate/dsp/primitives/adsr_envelope.h, dsp/include/krate/dsp/primitives/polyblep_oscillator.h, dsp/include/krate/dsp/primitives/ladder_filter.h, dsp/include/krate/dsp/primitives/svf.h, dsp/include/krate/dsp/primitives/lfo.h, dsp/include/krate/dsp/processors/mono_handler.h, dsp/include/krate/dsp/processors/trance_gate.h, dsp/include/krate/dsp/processors/self_oscillating_filter.h, dsp/include/krate/dsp/systems/oscillator_adapters.h, dsp/include/krate/dsp/systems/selectable_oscillator.h, dsp/include/krate/dsp/systems/modulation_engine.h
  not checked: For the 13 dsp headers the diffs since 536d8af3 and the functions around them were read, not the unchanged rest of each file; Oscillator type changes while a voice sounds: read only in RuinaeVoice::setOscAType / setOscBType, no click measurement; Envelopes at zero and extreme times: the double-precision change was read, no measurement; Ladder after the zero-delay change: only boundedness was measured (saw input, resonance 0 to 4, cutoff 20 Hz to 19.8 kHz, 44.1 and 192 kHz: no peak above 2.5); the self-oscillation pitch correction was not; Voice allocator behaviour when every slot is in use and a voice waits for its cell tick
followup-1
  read: dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/systems/voice_mod_router.h, dsp/include/krate/dsp/processors/note_processor.h, plugins/ruinae/src/engine/ruinae_engine.h, plugins/ruinae/src/engine/ruinae_voice.h, plugins/ruinae/src/processor/processor_midi.cpp, plugins/ruinae/src/parameters/settings_params.h, dsp/include/krate/dsp/primitives/adsr_envelope.h
  not checked: All numbers come from a harness around RuinaeEngine (48 kHz, default sound unless stated); the processor and the plugin in a host were not run.; Unison paths of VoiceAllocator: read, but Ruinae never sets a unison count, so they were not exercised.; Poly / Mono switches during a fade or a tail: read only, not part of the random note runs.; note_processor.h at its extremes (bend range 24, tuning 400 and 480 Hz): read only; oscillator behaviour above Nyquist for the highest notes was not measured.; Whether clearing or retargeting a smoothed voice route while a note sounds gives an audible step: read (the smoother restarts from 0), not measured.
followup-2
  read: dsp/include/krate/dsp/effects/granular_delay.h, dsp/include/krate/dsp/systems/granular_engine.h, dsp/include/krate/dsp/processors/grain_processor.h, dsp/include/krate/dsp/processors/grain_scheduler.h, dsp/include/krate/dsp/primitives/grain_pool.h, dsp/include/krate/dsp/core/grain_envelope.h, dsp/include/krate/dsp/primitives/delay_line.h
  not checked: plugins/ruinae/src/engine/ruinae_effects_chain.h, plugins/ruinae/src/parameters/delay_params.h and plugins/ruinae/src/parameters/dropdown_mappings.h: only the granular parts were read. All granular setters match the parameter ranges and the displayed units.; Grain stealing cannot happen in the parameter range: at most 57 of 64 grains were active at 100 g/s, 500 ms and Jitter 100 %.; Sample rates other than 44.1 kHz were not measured.; The presets were not rendered through the whole Processor; Vowel Ghost was checked on the effects chain with its delay values.; Iterum's use of the same granular engine was not checked.
followup-3
  read: plugins/ruinae/src/controller/controller_param_display.cpp, plugins/ruinae/src/controller/controller.cpp, plugins/ruinae/src/plugin_ids.h, plugins/ruinae/src/parameters/*.h, plugins/ruinae/src/processor/processor_params.cpp, plugins/ruinae/src/engine/ruinae_voice.h, plugins/ruinae/src/engine/ruinae_engine.h, plugins/ruinae/resources/editor.uidesc, plugins/shared/src/ui/arc_knob.h, plugins/shared/src/ui/mod_matrix_types.h, plugins/shared/src/ui/oscillator_type_selector.h, plugins/shared/src/ui/lfo_shape_selector.h, plugins/shared/src/parameters/arp_params_common.h, dsp/include/krate/dsp/systems/oscillator_adapters.h, dsp/include/krate/dsp/processors/additive_oscillator.h, dsp/include/krate/dsp/primitives/waveshaper.h, dsp/include/krate/dsp/effects/tape_delay.h, plugins/iterum/src/controller/controller.cpp, plugins/disrumpo/src/controller/controller.cpp, extern/vst3sdk/public.sdk/source/vst/vstparameters.cpp, specs/ruinae-audit-2/probes/audit2_audibility-params.csv
  not checked: No harness was compiled or run: a repository hook blocks builds on a docs-only change set, so the typed round trip is judged from the Ruinae and SDK source, not measured per parameter; The value text that custom views draw themselves (XY morph pad, ADSR display, mod matrix grid); The Hall reverb's own clamps of pre-delay and modulation rate; Whether the editor greys out the Resonance knob for the Formant filter
followup-4
  read: dsp/include/krate/dsp/primitives/wavefolder.h, dsp/include/krate/dsp/core/wavefold_math.h, dsp/include/krate/dsp/processors/wavefolder_processor.h, dsp/include/krate/dsp/processors/phase_distortion_oscillator.h, dsp/include/krate/dsp/processors/formant_oscillator.h, dsp/include/krate/dsp/core/filter_tables.h
  not checked: Resonant PD waveforms with a window (ResSaw, ResTri, ResTrap): neither phase distortion paper describes this method, so their windows are only checked against the code's own spec; the original source is Ishibashi's Casio patent US 4658691, which was not supplied; The fixed 3 ms attack and 20 ms grain of the formant oscillator: the spec says they match Csound's FOF, but the supplied page holds only the formant table; BLAMP paper: unreachable, polyBlamp4 left alone as instructed
lit-filters
  read: dsp/include/krate/dsp/primitives/ladder_filter.h, dsp/include/krate/dsp/primitives/svf.h, dsp/include/krate/dsp/primitives/comb_filter.h, dsp/include/krate/dsp/processors/formant_filter.h, dsp/include/krate/dsp/core/filter_tables.h, dsp/include/krate/dsp/processors/self_oscillating_filter.h, dsp/include/krate/dsp/processors/envelope_filter.h, dsp/include/krate/dsp/processors/tape_saturator.h, plugins/ruinae/src/engine/ruinae_voice.h
  not checked: Huovilainen 2004 itself (DAFx-04): known only through Yeh's thesis; Jaffe and Smith 1983 (Computer Music Journal, JSTOR 3680063): not opened; the comb finding rests on Smith's online book; csound.com is blocked by the network settings; the formant table was read from the Csound manual's official source on GitHub instead; arXiv 2104.04376 (stability of the nonlinear Moog filter) and arXiv 2111.05592 (Lazzarini and Timoney) were downloaded but not read; the code uses neither structure; The large-signal response of the ladder against a finely integrated reference (only its level drop was measured); Clicks and energy of the trapezoidal SVF under audio-rate cutoff modulation, and aliasing of the tape and SVF Drive saturators; All numbers were measured on the DSP classes alone, not through the whole Ruinae voice; the preset cents are derived from the preset values; The Jiles-Atherton equation was checked by derivation against the paper's form; the solvers were not compared with each other numerically
lit-oscillators
  read: dsp/include/krate/dsp/core/polyblep.h, dsp/include/krate/dsp/primitives/polyblep_oscillator.h, dsp/include/krate/dsp/primitives/minblep_table.h, dsp/include/krate/dsp/processors/sync_oscillator.h, dsp/include/krate/dsp/processors/phase_distortion_oscillator.h, dsp/include/krate/dsp/primitives/wavetable_oscillator.h, dsp/include/krate/dsp/primitives/wavetable_generator.h, dsp/include/krate/dsp/core/wavetable_data.h, dsp/include/krate/dsp/processors/additive_oscillator.h, dsp/include/krate/dsp/processors/formant_oscillator.h, dsp/include/krate/dsp/primitives/wavefolder.h, dsp/include/krate/dsp/processors/ring_modulator.h, dsp/include/krate/dsp/systems/oscillator_adapters.h, plugins/ruinae/src/engine/ruinae_voice.h (distortion section only)
  not checked: Formant oscillator levels against a published vowel table: the frequencies and bandwidths look like the bass-voice table of the Csound manual (csound.com, MiscFormants), but that host is blocked, so nothing was compared. The code gives every vowel the same five levels (1, 0.8, 0.5, 0.3, 0.2), which its spec states on purpose.; Esqueda, Valimaki, Bilbao, 'Rounding Corners with BLAMP', DAFx-16: host core.ac.uk blocked, abstract only. The coefficients of polyBlamp4 in core/polyblep.h, which cite its Table 1, were not compared with it.; Esqueda, Pontynen, Parker, Bilbao, 'Virtual Analog Models of the Lockhart and Serge Wavefolders', 2017: hosts core.ac.uk and acris.aalto.fi blocked, abstract only.; Lazzarini, Timoney, Pekonen, Valimaki, 'Adaptive Phase Distortion Synthesis', DAFx-09, and the DAFx-11 vector phaseshaping paper: host mural.maynoothuniversity.ie blocked.; Brandt, 'Hard sync without aliasing', ICMC 2001, and the papers of Parker and Bilbao on antiderivative antialiasing: read only second-hand.; wavefolder_processor.h: the voice uses the Wavefolder primitive, not this class, so it was not read.; tape_saturator.h: only the Simple model was measured, with a sine (aliasing -60 dB or better at drive 1, C6); the Hysteresis model and a saw input were not.; ring_modulator.h: read, its aliasing was not measured.; additive_oscillator.h: read; its stretch law n f0 sqrt(1 + B n^2) is the usual stiff-string form, but no paper was opened for it, and the output was not measured.; Hard and phase-advance sync at sync amounts between 0 and 1: measured, but the output is not periodic there, so aliasing could not be separated from wanted partials.; All measurements are at 44.1 kHz on the DSP classes with a Linux GCC -O2 build; the Ruinae voice itself was not rendered, and no proposed fix was built into the repository. The numbers for the fixes come from separate models.
lit-reverb-modfx
  read: dsp/include/krate/dsp/effects/reverb.h, dsp/include/krate/dsp/effects/fdn_reverb.h, dsp/include/krate/dsp/processors/phaser.h, dsp/include/krate/dsp/processors/flanger.h, dsp/include/krate/dsp/processors/chorus.h, dsp/include/krate/dsp/primitives/one_pole_allpass.h (process), plugins/ruinae/src/engine/ruinae_effects_chain.h (modulation and reverb slots, by search), plugins/ruinae/src/parameters/modulation_effect_params.h, plugins/ruinae/src/parameters/reverb_params.h (defaults and hall migration, by search)
  not checked: Schlecht and Habets, 'On Lossless Feedback Delay Networks' (arxiv.org/pdf/1606.07729): downloaded but not studied; the Hall's loop was shown lossless by measurement instead (Freeze without modulation holds within 0.1 dB for 60 s); DAFx-25 attenuation filter paper (arxiv.org/pdf/2511.20380): downloaded and searched only; the Hall's treble decay between DC and Nyquist was not compared with its filter designs; Schroeder 1962 and Schroeder and Logan 1961 on mode density: known only through Smith and Dattorro; Phaser: allpass polarity, notch count, sweep law and feedback sign were compared by reading only, without a measurement; no deviation found; The measurements used the DSP classes alone, compiled from the repository headers, not the whole plugin
lit-spectral
  read: dsp/include/krate/dsp/primitives/stft.h (window pairs: Hann x Hann at 75 % and sqrt-Hann x sqrt-Hann at 50 % sum to a constant; unity passthrough -119.9 dB), dsp/include/krate/dsp/processors/pitch_shift_processor.cpp, dsp/include/krate/dsp/processors/pitch_shift_processor.h (the four shifters, Impl forwards), dsp/include/krate/dsp/processors/formant_preserver.h (cepstral order 1.5 ms against Roebel and Rodet eq. (6): adequate to about 400 Hz), dsp/include/krate/dsp/systems/harmonizer_engine.h (process path, setters), dsp/include/krate/dsp/processors/spectral_morph_filter.h, dsp/include/krate/dsp/processors/spectral_freeze_oscillator.h (partial mode: exact phase advance per hop, no defect found), dsp/include/krate/dsp/processors/spectral_distortion.h (frame processing; no synthesis window, but measured hop-edge curvature at most 1.9x the median and 99.5 % of the energy on the partials, so not reported), dsp/include/krate/dsp/effects/spectral_delay.h (setters, process, freeze, output stage), dsp/include/krate/dsp/core/ring_splice_search.h (interface)
  not checked: Transient smearing of the phase vocoder: setPhaseReset is never enabled by the harmonizer, and the smear of the 93 ms frame was not measured; Comparison of the phase-gradient integration of Prusa and Holighaus 2022 with a corrected region shift; only the introduction was read; Spectral delay diffusion and stereo phase walk against the literature; Spectral distortion modes Log / Bark / ERB, random, gradient and temporal phase, which Ruinae does not expose; All measurements were made at 44.1 kHz on the DSP classes, not through the whole plugin
measured
  read: specs/ruinae-audit-2/probes/audit2_accuracy-results.txt, specs/ruinae-audit-2/probes/audit2_audibility-results.txt, specs/ruinae-audit-2/probes/audit2_audibility-params.csv, specs/ruinae-audit-2/probes/audit2_audibility-preset_check.csv, specs/ruinae-audit-2/probes/audit2_audibility-harmonizer_check.csv, dsp/include/krate/dsp/primitives/one_pole_allpass.h, dsp/include/krate/dsp/processors/phaser.h, dsp/include/krate/dsp/processors/ring_modulator.h, dsp/include/krate/dsp/processors/particle_oscillator.h, dsp/include/krate/dsp/processors/chaos_oscillator.h, dsp/include/krate/dsp/systems/selectable_oscillator.h, dsp/include/krate/dsp/systems/oscillator_adapters.h, dsp/include/krate/dsp/systems/character_processor.h, dsp/include/krate/dsp/effects/tape_delay.h, dsp/tests/unit/processors/phaser_test.cpp, plugins/ruinae/src/engine/ruinae_voice.h, plugins/ruinae/src/processor/processor.cpp, plugins/ruinae/src/processor/processor_midi.cpp, plugins/ruinae/src/processor/processor_params.cpp, plugins/ruinae/src/parameters/osc_params.h, plugins/ruinae/MANUAL.md, tools/ruinae_preset_generator.cpp
  not checked: The results were read from the probes' files; no probe was run again and no fix was tried.; Measured groups whose cause another hunter of this audit already reports were not repeated here. The measurements agree with these findings: lit-filters (shelf mix and corner, gain types doubled at 24 dB, comb damping pitch, self-oscillating pitch and knee), lit-oscillators (Phase Distortion aliasing, Sync Reverse, wavefolder aliasing, PolyBLEP treble droop and triangle), lit-reverb-modfx (Hall bass decay, Freeze with Mod Depth, chorus level by voice count, flanger treble), lit-spectral (Phase Vocoder level and sidebands, Pitch Sync tuning, Formant Preserve outside Phase Vocoder, Spectral Morph at full B).; Pads/Choir and Experimental/Vox_Automata: the harmonizer's wet signal lies 24 to 31 dB under the dry one. Taken as a result of the Phase Vocoder finding in lit-spectral; not measured again with that defect repaired.; No finding for: the ladder peak 23 to 32 cents below the cutoff (the ideal ladder's own peak lies 22.5 cents below it); sidebands and peak offsets of the Simple and Granular pitch modes up to +12 semitones (unsynchronised splices, documented as audible artifacts for Simple); spectral delay residuals (R-160, documented); reverb tails reported longer than needed.; The Duffing attractor is 15 dB quieter than the other chaos attractors (-21.3 dB RMS). Oscillator level differences are stated as intended, and the cause in its output scaling was not traced.; Delay Limiter, Spectral Delay Diffusion, Splice and Splice Intensity measure as barely audible under a sounding chord; whether they are audible on exposed echoes was not checked.; 141 preset sections (mostly single mod routes) fall under the audibility bar in the probe's one render; they were not checked one by one, and aftertouch routes and repeated transients were not exercised by the probe.
mod-sources
  read: dsp/include/krate/dsp/systems/modulation_engine.h, dsp/include/krate/dsp/processors/rungler.h, dsp/include/krate/dsp/processors/chaos_mod_source.h, dsp/include/krate/dsp/processors/sample_hold_source.h, dsp/include/krate/dsp/processors/random_source.h, dsp/include/krate/dsp/processors/pitch_follower_source.h, dsp/include/krate/dsp/processors/transient_detector.h, dsp/include/krate/dsp/processors/envelope_follower.h, dsp/include/krate/dsp/primitives/pitch_detector.h, dsp/include/krate/dsp/core/modulation_curves.h, plugins/ruinae/src/engine/ruinae_engine.h (modulation setters, processBlock, cell evaluation, output stage, note-on), plugins/ruinae/src/processor/processor_params.cpp (mod source sections), plugins/ruinae/src/parameters/macro_params.h, plugins/ruinae/src/parameters/rungler_params.h, plugins/ruinae/src/parameters/chaos_mod_params.h, plugins/ruinae/src/parameters/sample_hold_params.h, plugins/ruinae/src/parameters/random_params.h, plugins/ruinae/src/parameters/env_follower_params.h, plugins/ruinae/src/parameters/pitch_follower_params.h, plugins/ruinae/src/parameters/transient_params.h
  not checked: The numbers come from the DSP classes and ModulationEngine driven directly, not from a render through the Ruinae Processor; Envelope Follower and Transient were read but not measured on a real Ruinae patch or a sidechain signal; a 0.3-peak saw gives the Envelope Follower 0.22 at Sensitivity 50 % and 0.43 at 100 %; An Envelope Follower to Master Volume loop was judged from the clamps in the code (offset +-1, gain limits, soft limiter), not rendered; Macro minimum, maximum and curve have engine setters but no Ruinae parameter; the defaults 0, 1 and linear make them neutral, so nothing is reported; Global LFO internals and the LFO retrigger on arp notes; Chaos coupling (Ruinae has no parameter for it) and the Chua, Henon and Aizawa models (not selectable in Ruinae)
november-medium
  read: specs/ruinae-audit/fix-plan.md, plugins/ruinae/src/engine/ruinae_voice.h, plugins/ruinae/src/engine/ruinae_engine.h, plugins/ruinae/src/engine/ruinae_effects_chain.h, plugins/ruinae/src/processor/processor.cpp, plugins/ruinae/src/processor/processor_midi.cpp, plugins/ruinae/src/processor/processor_params.cpp, dsp/include/krate/dsp/effects/fdn_reverb.h
  not checked: Holds (code read where changed since 536d8af3, else named test or untouched file; no tests were run): R-002 R-009 R-012 R-013 R-019 R-020 R-021 R-022 R-023 R-024 R-032 R-033 R-035 R-042 R-044 R-045 R-046 R-047 R-048 R-049 R-050 R-058 R-059 R-060 R-061 R-071 R-072 R-073 R-081 R-083 R-084 R-085 R-086 R-087 R-088 R-092 R-093 R-094 R-117 R-120 R-136 R-143 R-146 R-150 R-152 R-168 R-169 R-176 R-177 R-181 R-182 R-183 R-189 R-190 R-194 R-197 R-198 R-214 R-218 R-220 (new patches: per-line gain is the whole loop gain, the clamp to 1 no longer binds); Left out as other plugins: R-201 R-203 R-204 R-207 R-208. Left out as guarded scope (cached views, state paths): R-130 R-123 R-212; Bodies of the named regression tests were not read one by one (only searched for by name, and R-117's assertions listed), so a weakened assertion inside a test that keeps its name would not be seen
november-serious
  read: specs/ruinae-audit/fix-plan.md (critical/high rows, rulings, close-out), plugins/ruinae/src/processor/processor.cpp (diff and reset, arp, slide, render paths), plugins/ruinae/src/processor/processor_midi.cpp (diff and note paths), plugins/ruinae/src/processor/processor_params.cpp (arp mode change, MIDI controllers, voice/osc, trance gate, arp apply), plugins/ruinae/src/engine/ruinae_engine.h (diff, legato dispatch), plugins/ruinae/src/engine/ruinae_voice.h (diff), plugins/ruinae/src/engine/ruinae_effects_chain.h (diff, reset, reverb crossfade), dsp/include/krate/dsp/processors/arpeggiator_core.cpp and .h (strum and slide emission), plugins/ruinae/tests/unit/factory_preset_audio_test.cpp (known failures and ring list)
  not checked: Hold (by code read in today's paths, or by a named regression test that still exists): R-001 R-003 R-008 R-010 R-011 R-016 R-017 R-018 R-027 R-029 R-030 R-031 R-038 R-039 R-040 R-041 R-043 R-054 R-055 R-056 R-057 R-064 R-065 R-066 R-067 R-068 R-069 R-070 R-082 R-091 R-113 R-114 R-115 R-116 R-118 R-119 R-121 R-124 R-134 R-135 R-140 R-141 R-142 R-147 R-148 R-175 R-195 R-196 R-199 R-211 R-213; R-079 R-080 R-129 R-131 R-193 (cached view pointers): out of scope, guarded by the editor-window checks; No tests were built or run; assertion bodies of most named regression tests were not re-read

```

## 4. Measurements

- [audit2_accuracy-0_harness.csv](probes/audit2_accuracy-0_harness.csv)
- [audit2_accuracy-A_additive_formant.csv](probes/audit2_accuracy-A_additive_formant.csv)
- [audit2_accuracy-A_distortions.csv](probes/audit2_accuracy-A_distortions.csv)
- [audit2_accuracy-A_pd1.csv](probes/audit2_accuracy-A_pd1.csv)
- [audit2_accuracy-A_pd2.csv](probes/audit2_accuracy-A_pd2.csv)
- [audit2_accuracy-A_polyblep.csv](probes/audit2_accuracy-A_polyblep.csv)
- [audit2_accuracy-A_sync0.csv](probes/audit2_accuracy-A_sync0.csv)
- [audit2_accuracy-A_sync1.csv](probes/audit2_accuracy-A_sync1.csv)
- [audit2_accuracy-A_sync2.csv](probes/audit2_accuracy-A_sync2.csv)
- [audit2_accuracy-A_wavetable.csv](probes/audit2_accuracy-A_wavetable.csv)
- [audit2_accuracy-B_comb.csv](probes/audit2_accuracy-B_comb.csv)
- [audit2_accuracy-B_keytrack_formant.csv](probes/audit2_accuracy-B_keytrack_formant.csv)
- [audit2_accuracy-B_ladder.csv](probes/audit2_accuracy-B_ladder.csv)
- [audit2_accuracy-B_selfosc_env.csv](probes/audit2_accuracy-B_selfosc_env.csv)
- [audit2_accuracy-B_svf-bp.csv](probes/audit2_accuracy-B_svf-bp.csv)
- [audit2_accuracy-B_svf-gain-types.csv](probes/audit2_accuracy-B_svf-gain-types.csv)
- [audit2_accuracy-B_svf-hp.csv](probes/audit2_accuracy-B_svf-hp.csv)
- [audit2_accuracy-B_svf-lp.csv](probes/audit2_accuracy-B_svf-lp.csv)
- [audit2_accuracy-B_svf-notch.csv](probes/audit2_accuracy-B_svf-notch.csv)
- [audit2_accuracy-C_buildup_level.csv](probes/audit2_accuracy-C_buildup_level.csv)
- [audit2_accuracy-C_freeze_hall.csv](probes/audit2_accuracy-C_freeze_hall.csv)
- [audit2_accuracy-C_freeze_plate.csv](probes/audit2_accuracy-C_freeze_plate.csv)
- [audit2_accuracy-C_t60_hall_a.csv](probes/audit2_accuracy-C_t60_hall_a.csv)
- [audit2_accuracy-C_t60_hall_b.csv](probes/audit2_accuracy-C_t60_hall_b.csv)
- [audit2_accuracy-C_t60_plate_a.csv](probes/audit2_accuracy-C_t60_plate_a.csv)
- [audit2_accuracy-C_t60_plate_b.csv](probes/audit2_accuracy-C_t60_plate_b.csv)
- [audit2_accuracy-D_range_level_notches.csv](probes/audit2_accuracy-D_range_level_notches.csv)
- [audit2_accuracy-D_rate_chorus.csv](probes/audit2_accuracy-D_rate_chorus.csv)
- [audit2_accuracy-D_rate_flanger.csv](probes/audit2_accuracy-D_rate_flanger.csv)
- [audit2_accuracy-D_rate_phaser.csv](probes/audit2_accuracy-D_rate_phaser.csv)
- [audit2_accuracy-E_harm_granular.csv](probes/audit2_accuracy-E_harm_granular.csv)
- [audit2_accuracy-E_harm_phasevocoder.csv](probes/audit2_accuracy-E_harm_phasevocoder.csv)
- [audit2_accuracy-E_harm_pitchsync.csv](probes/audit2_accuracy-E_harm_pitchsync.csv)
- [audit2_accuracy-E_harm_simple.csv](probes/audit2_accuracy-E_harm_simple.csv)
- [audit2_accuracy-E_neutral.csv](probes/audit2_accuracy-E_neutral.csv)
- [audit2_accuracy-E_spectral_freeze.csv](probes/audit2_accuracy-E_spectral_freeze.csv)
- [audit2_accuracy-results.txt](probes/audit2_accuracy-results.txt)
- [audit2_accuracy.cpp.txt](probes/audit2_accuracy.cpp.txt)
- [audit2_audibility-dest_matrix.csv](probes/audit2_audibility-dest_matrix.csv)
- [audit2_audibility-harmonizer_check.csv](probes/audit2_audibility-harmonizer_check.csv)
- [audit2_audibility-params.csv](probes/audit2_audibility-params.csv)
- [audit2_audibility-preset_check.csv](probes/audit2_audibility-preset_check.csv)
- [audit2_audibility-preset_features.csv](probes/audit2_audibility-preset_features.csv)
- [audit2_audibility-preset_pairs.csv](probes/audit2_audibility-preset_pairs.csv)
- [audit2_audibility-preset_sections.csv](probes/audit2_audibility-preset_sections.csv)
- [audit2_audibility-results.txt](probes/audit2_audibility-results.txt)
- [audit2_audibility.cpp.txt](probes/audit2_audibility.cpp.txt)

## 5. Findings

### Critical

#### RUI-001 — Scale Quantize Input: releasing an out-of-scale key never stops the arp

**Severity:** critical | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:345-408`

**Problem.** noteOn stores the QUANTIZED pitch in heldNotes_, noteOff removes the RAW pitch. For a key that is not in the scale the raw pitch is not in the buffer, HeldNoteBuffer::noteOff returns silently and the quantized note stays held. Ruinae passes the raw pitch on both paths (processor_midi.cpp onNoteOn / onNoteOff). The code is older than commit 536d8af3; the earlier audit does not mention it.

**Consequence.** With Scale Quantize Input on and any scale other than Chromatic, pressing and releasing one out-of-scale key leaves the arp playing for ever with latch Off and no key held. It ends only when the quantized pitch itself is played and released, or on a transport stop or a preset load. Out-of-scale keys are the reason the option exists. Gradus Live mode uses the same noteOn / noteOff.

**Evidence.** noteOn: `effectiveNote = ...scaleHarmonizer_.quantizeToScale(...)`; `heldNotes_.noteOn(effectiveNote, velocity);`  noteOff, LatchMode::Off: `heldNotes_.noteOff(note);`  held_note_buffer.h:155 `if (entryIdx == size_) { return;  // Not found`. Measured on the core (C Major, key 61 held 1 s, then released, 1/16 at 120 BPM): 32 NoteOns in the 4 s after the release, expected 0.

**Suggested fix.** arpeggiator_core.h, ArpeggiatorCore: add `std::array<uint8_t, 128> keyToHeldNote_` filled with 0xFF (not down) by reset(). noteOn: after effectiveNote is known, `if (note < 128) keyToHeldNote_[note] = effectiveNote;`. noteOff: `const uint8_t effective = (note < 128 && keyToHeldNote_[note] != 0xFF) ? keyToHeldNote_[note] : note;`, clear the entry, and call heldNotes_.noteOff(effective) in the Latch Off and the Sequencer branches only when no other entry of keyToHeldNote_ still holds `effective` (two keys can quantize to one note). Storing the mapping at note-on also covers a scale, root or Quantize change while the key is down. Gradus changes in the same way.

**Failing test.** TEST_CASE("ArpeggiatorCore: QuantizeInput_ReleaseOfAnOutOfScaleKey_StopsTheArp", "[processors][arpeggiator_core][arpeggiator][scale-mode][quantize-input]") in dsp/tests/unit/processors/arpeggiator_core_scalechord_test.cpp: setScaleType(Major), setRootNote(0), setScaleQuantizeInput(true), latch Off; noteOn(61), run 1 s, noteOff(61), run 4 s. Assert heldNotes().empty(), zero NoteOns after the release and as many NoteOffs as NoteOns. Section 2: hold 60 and 61 (both become 60), release 61: the arp goes on; release 60: it stops. Section 3: switch Quantize off while 61 is held, release 61: it stops.

**Verification.** Round 1, confirmed: arpeggiator_core.h:363-371 stores the quantized pitch in heldNotes_, but noteOff removes the raw pitch (line 398), and HeldNoteBuffer::noteOff returns silently when the pitch is not found, so the buffer never empties and needsDisableNoteOff_ is not set. Ruinae passes the raw key on both paths (processor_midi.cpp:214 and 236); its arpCoreKeysOpen_ ledger only gates the call and does not map pitches, and physicalKeysHeld_ is read only for Latch Hold (line 408), so nothing else clears the note. My own probe of the core (C Major, 1/16 at 120 BPM, latch Off) gave 33 NoteOns in the 4 s after releasing key 61 with Quantize on, against 0 for key 60 and 0 for key 61 with Quantize off. The option is off by default, but five factory presets turn it on with a non-Chromatic scale and leave latch at its default Off (tools/ruinae_preset_generator.cpp:1653, 1721, 1814, 1895, 1972), so one out-of-scale key in those presets hangs the arp. No ruling or comment documents this as intended, and the existing quantize-input tests found (arpeggiator_core_scalechord_test.cpp:247-310) check only the note-on.

### High

#### RUI-002 — Opening the editor (or loading state with it open) rewrites muted trance-gate steps when Euclidean is on

**Severity:** high (reported as critical) | **Verdict:** CONFIRMED | **Hunter:** changed-editor | **At:** `plugins/ruinae/src/controller/controller_verify_view.cpp:88-132`

**Problem.** verifyView wires the StepPatternEditor parameter callback first, then syncs through the user-edit setters setEuclideanEnabled, setEuclideanHits and setEuclideanRotation. Each regenerates the pattern with whatever is not yet synced (first hits=4 rotation=0, then the real hits with rotation 0) and sets every level-0 hit step to 1.0, sending it to the controller and host. syncWindow (controller_view_sync.cpp:533-538) does the same after a state load.

**Consequence.** A saved Euclidean gate with silent rests (what Regen produces, or hand-muted steps) loses them just by opening the editor or rebuilding the Seq page. Example E(5,8,1), pattern .x.xx.xx: the temporary E(4,8,0)=x.x.x.x. and E(5,8,0)=x.x.xx.x cover all three rests 0, 2 and 5, so the gate stops gating and the project is changed.

**Evidence.** step_pattern_editor.h:243-246 'if (enabled) { regenerateEuclideanPattern(); applyEuclideanPattern(); }'; 1091-1094 'if (stepLevels_[idx] <= 0.0f) { stepLevels_[idx] = 1.0f; notifyStepChange(i, 1.0f);'; 1155 'int euclideanHits_ = 4;'; verify_view.cpp:88-92 callback does setParamNormalized + performEdit before line 119. Patterns computed with EuclideanPattern::generate.

**Suggested fix.** plugins/shared/src/ui/step_pattern_editor.h: add setEuclideanState(bool enabled, int hits, int rotation) that stores the three fields (same clamps), regenerates euclideanPattern_ for the dot markers and setDirty(), and never calls applyEuclideanPattern or notifies. Use it in Ruinae verifyView (lines 113-132) and syncWindow (controller_view_sync.cpp:532-538) instead of the three setters. Keep the three setters in showParameter so that turning the Euclidean toggle, Hits or Rotation still writes the pattern; but make showParameter not rewrite levels for a value equal to the current one (already so). Check Gradus or other callers of the setters for the same sync-path use.

**Failing test.** TEST_CASE("Opening the editor keeps muted Euclidean trance-gate steps") in plugins/ruinae/tests/unit/controller/editor_lifecycle_test.cpp: set numSteps=8, step levels {0,1,0,1,1,0,1,1}, Euclidean enabled, hits 5, rotation 1; open the editor and show the SEQ tab; assert all 8 step-level parameters are unchanged and no performEdit was sent for them. Second section: apply the same state with setComponentState while the editor is open and assert the same.

**Verification.** Round 1, confirmed: verifyView wires the callback to setParamNormalized + performEdit (controller_verify_view.cpp:88-92) before it syncs levels, step count, enabled, hits and rotation one by one (100-132); a fresh editor starts at enabled=false, hits=4, rotation=0 (step_pattern_editor.h:1154-1156), so each setter that changes a value runs applyEuclideanPattern, which writes 1.0 to every level-0 step that is a hit in the intermediate pattern and notifies (step_pattern_editor.h:240-270, 1085-1095). syncWindow does the same after a state load, with bulkParamLoad_ already false (controller.cpp:359-363, controller_view_sync.cpp:526-538), when the loaded Euclidean values differ from those shown. Nothing guards it, and the DSP plays only the step levels (processor_params.cpp:697-701), so the gate audibly opens on those rests and the change is saved; no ruling or R id covers it. Replaying the sequence with EuclideanPattern::generate: E(5,8,1) loses 3 of 3 rests, E(5,16,0) 2 of 11, E(5,16,2) 6 of 11, E(4,16,0) and E(8,16,0) none; 218 of 240 hit / rotation settings at 16 steps lose at least one. High rather than critical: it needs Euclidean on plus steps at exactly 0 (Regen, presets such as Alternate, or hand-muted), since steps default to 1.0, and none of the five factory presets with a Euclidean gate (ruinae_preset_generator.cpp:3611, 7505, 7713, 7902, 9451) has a zero step; opening the editor alone is enough only once the Seq tab is built.

#### RUI-003 — Humanized Slide step: keys released or transport stopped before the late NoteOn leaves the previous note hanging

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1224-1262`

**Problem.** Since the deferred queue (BR-071) a slide NoteOn with a positive humanize offset waits up to 20 ms, but the slide branch replaces currentArpNotes_ with the NEW note at once. The old note is ended only by the processor's slide batch, which runs when that NoteOn arrives. emitPanicNoteOffs (last key released), the transport-stop branch and the loop branch call flushDeferredEvents, which drops the deferred NoteOn and releases currentArpNotes_ (the new note, never sounded). Nobody releases the old one. Before the change the NoteOn was clamped into the block, so this is new.

**Consequence.** The previous note hangs on the engine and on the MIDI output (arpEngineOpen_ / arpMidiOutOpen_ stay at 1) after all keys are up, until the arp plays that pitch or a slide again, or the operating mode or preset changes. Gradus shares the core branch.

**Evidence.** `currentArpNotes_[0] = result.notes[0]; currentArpNoteCount_ = 1;` directly after `emitOrDefer(... .sampleOffset = humanizedSampleOffset, .legato = true ...)`; flushDeferredEvents (arpeggiator_core.h:1499): `if (e.type != ArpEvent::Type::NoteOff) continue;`. Measured on the core with Ruinae's ledger rule (all steps Slide, Humanize 100 %, 1/16 at 120 BPM, 2000 release times): 92 of 2000 releases leave a note open. First case, release at sample 27589: `+60L@22050 -64@27589`: 60 never gets a NoteOff, 64 was never struck again.

**Suggested fix.** arpeggiator_core.h / .cpp: add `std::array<uint8_t, 32> slideReplacedNotes_; size_t slideReplacedCount_ = 0;` (cleared in reset()). fireStep, isSlide branches (single note, chord and the ratchet first sub-step): when humanizedSampleOffset + strum offset > samplesProcessed for the first NoteOn of the slide, append the currentArpNotes_ that the slide replaces to slideReplacedNotes_ before overwriting them. emitDueDeferredEvents: set slideReplacedCount_ = 0 when it emits a legato NoteOn (the receiver's slide batch ends them then). flushDeferredEvents: before clearing the queue emit one NoteOff at offset 0 per slideReplacedNotes_ entry that is not in currentArpNotes_, then clear it. releaseArpNote: when it drops an unsounded legato NoteOn, release the slideReplacedNotes_ at the same offset. Ruinae's ledger drops a NoteOff that is not owed, so no extra event reaches the host. Gradus gets the same extra NoteOffs.

**Failing test.** TEST_CASE("ArpeggiatorCore: HumanizedSlide_KeysReleasedBeforeTheLateNoteOn_ReleasesThePreviousNote", "[processors][arpeggiator_core][stuck-notes]") in dsp/tests/unit/processors/arpeggiator_core_perstepmods_test.cpp: modifier lane length 1 = kStepActive | kStepSlide, setHumanize(1), 1/16 tempo sync at 120 BPM and 44.1 kHz, keys 60 and 64, 64-sample calls with syncToMusicalPosition. For release times 22050 + 29 * k (k = 0..1999) cut the call at the release, send both noteOffs and run 1 s. Keep a ledger: a legato NoteOn closes every other pitch, a plain NoteOn opens its pitch, a NoteOff closes it. Assert that the ledger is empty for every k (today 92 are not). Repeat with isPlaying = false in place of the noteOffs.

**Verification.** Round 1, confirmed: In dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1224-1260 the slide branch defers the legato NoteOn (up to 20 ms, :1076-1082) but overwrites currentArpNotes_ with the new note at once and never releases the old one; emitPanicNoteOffs (arpeggiator_core.h:1709), the transport-stop branch (.cpp:69-88) and the loop branch release only currentArpNotes_ and pending or deferred NoteOffs, and flushDeferredEvents (.h:1499) drops the legato NoteOn. In Ruinae the replaced note is ended only by routeArpSlideBatch (plugins/ruinae/src/processor/processor.cpp:287-301), which needs that NoteOn; flushArpLedger runs only on an operating-mode change or after a core reset (processor.cpp:220, 372; processor_params.cpp:440), not on key release or transport stop, so nothing else catches it. An own probe of the core with the ledger rule (1/16 at 120 BPM, 2000 release times) reproduces 92 hangs at Humanize 100 % with every step Slide, the same count for transport stop, and +60@22050 -64@27589 as the first case. It is less frequent at milder settings: 27 of 2000 at Humanize 30 %, 5 of 2000 at 30 % with one Slide step in four, 0 at Humanize 0 (the default). The result is a stuck engine and MIDI-out note until a later slide, a mode change or a reset, but it needs Humanize above 0 plus Slide steps and a release inside the deferral window, hence high and not critical.

#### RUI-005 — Turning Latch off with no key held does not stop the arp

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:499-501`

**Problem.** setLatchMode only stores the mode. The latched notes stay in heldNotes_, and with latch Off only a noteOff for one of those pitches removes it, which never comes because the keys are already up. The core's own specification asks for the opposite. The code is older than commit 536d8af3; the earlier audit does not mention it.

**Consequence.** The user latches a chord, lets go and switches Latch off: the arp goes on for ever. Pressing and releasing another key does not stop it, and arp Off then on resumes the old pattern because setEnabled keeps heldNotes_. Only a transport stop (tempo sync) pauses it; a preset load clears it. Gradus shares the setter.

**Evidence.** `void setLatchMode(LatchMode mode) noexcept { latchMode_ = mode; }`. specs/_archive2_/070-arpeggiator-core/spec.md:154: "Switching from Add to Off with all keys released stops the arp." Measured on the core: Hold -> Off and Add -> Off with no key down each give 32 NoteOns in the next 4 s (expected 0); pressing and releasing key 72 after that, 39 more NoteOns follow.

**Suggested fix.** arpeggiator_core.h, setLatchMode: when `mode == LatchMode::Off && latchMode_ != LatchMode::Off`, remove every held note whose key is not down: with physicalKeysHeld_ == 0 call heldNotes_.clear(); otherwise call heldNotes_.noteOff for each held note that no pressed key maps to (the key table of the Quantize Input fix gives the pressed keys; without it keep a 128-entry pressed flag set in noteOn and cleared in noteOff). Set latchActive_ = false and, when the buffer is then empty and sourceMode_ is not Sequencer, needsDisableNoteOff_ = true so that the sounding note is released. Ruinae calls the setter only on a change (applyArpParams), so no processor change is needed. Gradus gets the same behaviour.

**Failing test.** TEST_CASE("ArpeggiatorCore: LatchSwitchedOff_WithNoKeyHeld_StopsTheArp", "[processors][arpeggiator_core][latch][stuck-notes]") in dsp/tests/unit/processors/arpeggiator_core_core_test.cpp: for Hold and Add: noteOn 60 and 64, run 1 s, noteOff both, run 1 s (the arp still plays), setLatchMode(Off), run 4 s. Assert zero NoteOns after the switch, one NoteOff per NoteOn and heldNotes().empty(). Section 2: 60 still down when Latch goes off: only 60 keeps playing.

**Verification.** Round 1, confirmed: setLatchMode (dsp/include/krate/dsp/processors/arpeggiator_core.h:499-501) only stores the mode; with latch Off a held note leaves heldNotes_ only through noteOff of its own pitch (arpeggiator_core.h:395-403), and those releases were already consumed under Hold / Add. Ruinae's only caller (plugins/ruinae/src/processor/processor_params.cpp:1186-1193) adds no cleanup, nor does Gradus (processor.cpp:979-981), and Processor::onNoteOff drops a release without an open key (processor_midi.cpp:231-237). specs/_archive2_/070-arpeggiator-core/spec.md:154 requires the opposite, and no ruling in specs/ruinae-audit/fix-plan.md covers it. Own probe on the core (1/8 at 120 BPM, keys 60 and 64 released before the switch): Hold -> Off and Add -> Off each give 16 NoteOns in the next 4 s, the full step rate; another 16 after pressing and releasing key 72, and 16 after arp off / on. The finding omits one way out: pressing and releasing each latched pitch again does stop it (0 NoteOns), so the notes are recoverable, which keeps this at high and not critical.

#### RUI-006 — Tape delay self-oscillates at the default Feedback (40 %): three heads each feed back the full amount

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `plugins/ruinae/src/engine/ruinae_effects_chain.h:535-541`

**Problem.** setDelayFeedback() sends the same amount to every delay type. TapeDelay gives that amount to each enabled head (tape_delay.h:641-646) and TapManager sums the heads into one delay line (tap_manager.h:917 feedbackSum += sample * (tap.feedbackAmount * 0.01f), after the head level). The head times are 1.0 / 1.5 / 2.0 x the delay time, so at every multiple of 1 / (0.5 x time) the heads add in phase and the loop gain is 3 x Feedback with the default heads (all on, 0 dB). Above 33 % it exceeds 1. Head levels of +6 dB double it again. The three heads and self-oscillation near 1.2 are intended; a loop that grows at 40 % is not the same thing, and every other type decays at that setting.

**Consequence.** Selecting Tape with the default Feedback 0.4 turns any short note into a drone that builds up to about -1 dBFS RMS and never stops, until the delay is switched off or Feedback is lowered. Through the limiter step in tap_manager.h it also crackles.

**Evidence.** Probe on RuinaeEffectsChain, 48 kHz, 64-sample calls, 0.3 s low-passed noise burst (peak 0.25 before filtering), mix 0.5, default heads. 250 ms, feedback 0.40: RMS -31.6 dB at 1 s, -14.7 at 5 s, -2.4 at 10 s, -1.4 dB at 39 s, peak 1.46. 500 ms, 0.40: -34.3 dB at 1 s, -1.2 dB at 39 s. 250 ms, 0.50: -1.9 dB at 5 s. Feedback 0.33: still decays; one head only, 0.50: -152 dB at 5 s. 440 Hz blip at 0.5: Digital, PingPong and Spectral are at -125 dB after 5 s, Tape at +4.3 dB. Defaults: delay_params.h:25 feedback{0.4f}, :49-56 all three heads enabled at 0.0f dB. All Tape factory presets looked at stay at 0.23-0.29.

**Suggested fix.** ruinae_effects_chain.h: keep the last feedback amount and the three heads' enabled flag and level (setDelayTapeHeadEnabled / setDelayTapeHeadLevel, lines 614-619), and send the tape delay tapeDelay_.setFeedback(amount / max(1, sum of the linear gains of the enabled heads)), recomputed in all three setters. The loop gain then reaches 1 at Feedback 1.0, as in the other types, and up to 1.2 still self-oscillates. Doing it in the chain leaves Iterum's Tape mode alone. SOUND CHANGE, needs a user ruling: existing Tape presets and projects (feedback 0.23-0.29, loop gain 0.69-0.87) would get shorter tails; to keep them, multiply the stored feedback by the same head-gain sum (clamped to 1.2) in tools/ruinae_preset_generator.cpp for delay type 1 and, for states older than a new state version whose delay type is Tape, in the delay state loader.

**Failing test.** TEST_CASE("RuinaeEffectsChain_TapeFeedback_DecaysAtDefault", "[ruinae-fx][delay][tape]") in plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp: Tape via setDelayTypeDirect, delay on, 250 ms, mix 1, three heads on at 0 dB, a 0.3 s noise burst at 48 kHz then silence; for feedback 0.4, 0.5 and 0.8 REQUIRE the RMS at 10-11 s to be at least 6 dB below the RMS at 1-2 s (today it is about 29 dB above at 0.4); SECTION feedback 1.2: REQUIRE the RMS at 10-11 s to be above -40 dBFS (self-oscillation kept).

**Verification.** Round 1, confirmed: processor_params.cpp:899 passes the Feedback value unscaled through ruinae_effects_chain.h:535-541 to TapeDelay, which gives it to every enabled head (tape_delay.h:641-646); tap_manager.h sums the heads after their level into one delay line with no normalisation or filter, and its only guard is a tanh once |feedbackSum| passes 1. With the defaults (delay_params.h:25 feedback 0.4, :49-56 three heads on at 0 dB, ratios 1 / 1.5 / 2) the loop gain is 1.2 wherever the heads add in phase. My own TapeDelay probe (48 kHz, 0.3 s sine at 110 / 262 / 440 Hz, peak 0.25, 100 % wet) agrees: at 0.40 and 250 ms the output rises from -6..-12 dBFS RMS at 2 s to -2.3 dBFS and holds it to 39 s, at 500 ms it reaches -2.3 dBFS by about 20 s, while one head at 0.40 is at -172 dB (250 ms) or -94 dB (500 ms) after 5 s; 0.33 decays slowly and 0.25 normally. It is not intended: MANUAL.md:767 promises runaway only above 100 %, the tape-delay spec (FR-027, SC-007) puts self-oscillation at 100 %, and no ruling in specs/ruinae-audit/fix-plan.md covers it. Selecting Tape with the other delay defaults unchanged is enough to trigger it, and the level stays bounded, so high and not critical.

#### RUI-008 — A falling host tempo is taken for a transport loop: the arp restarts at step 0 in the next block, on every block of a ritardando

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** changed-process | **At:** `plugins/shared/src/processor/host_transport.h:130-137`

**Problem.** HostTransport::looped() predicts where the previous call ended from that call's start tempo alone and reports a loop when the new ppq is more than half a sample below the prediction. VST3 gives only the tempo at the block start. When the tempo falls inside a block (a tempo point that is not on a block boundary, or a downward ramp), the host's true ppq at the next block start is below the prediction, so looped() returns true although the transport ran on continuously. Before the change Ruinae compared with the previous call's START minus 0.01 quarter (536d8af3 processor.cpp: projectTimeMusic < prevProjectTimeMusic_ - 0.01), which a tempo change cannot trigger; this is a regression.

**Consequence.** Processor::render calls arpCore_.notifyTransportLoop(): every sounding arp note gets a NoteOff, lanes, selector and swing go back to step 0 and a step fires at once, off the grid. One tempo drop inside a block restarts the pattern in mid-bar; a ritardando restarts it on every block, a retriggering burst of first notes at the block rate, on the engine and on the MIDI output. Both tempo-synced and free-rate arps are hit. Gradus uses the same class.

**Evidence.** host_transport.h:133-136: prevEnd = prevPpq_ + prevSamples_ / prevSampleRate_ * (prevTempo_ / 60.0); halfSample = 0.5 / ctx_.sampleRate * (ctx_.tempoBPM / 60.0); return ctx_.projectTimeMusic < prevEnd - halfSample. processor.cpp:548-550: if (offset == 0 && slicer_->transport().looped()) arpCore_.notifyTransportLoop(). Calculated (not run), 44.1 kHz: 120 to 90 BPM at sample 256 of a 512 block: prediction 0.023220 ppq, true advance 0.020317, short by 0.0029 ppq against a threshold of 0.000017. Ramp 120 to 60 BPM over 4 beats (22.5 BPM/s): short by 0.0000253 ppq per 512 block and 0.000101 per 1024 block against a threshold of 0.0000227 at 120 BPM, which shrinks as the tempo falls: every block is a 'loop'.

**Suggested fix.** plugins/shared/src/processor/host_transport.h, HostTransport::looped(): predict the end with the slower of the two known tempos: const double slowest = std::min(prevTempo_, ctx_.tempoBPM); const double prevEnd = prevPpq_ + static_cast<double>(prevSamples_) / prevSampleRate_ * (slowest / 60.0); (add #include <algorithm>). Over a step or a monotonic ramp between the two tempos the true advance is never below this, and at constant tempo the result is unchanged, so HostTransport_LoopDetection keeps passing. Update the rule text in the file header.

**Failing test.** TEST_CASE("HostTransport_TempoDropInsideABlockIsNotALoop", "[shared][host-transport]") in plugins/shared/tests/test_host_transport.cpp: at 44.1 kHz with kPlaying, kTempoValid and kProjectTimeMusicValid, call begin() with tempo 120, ppq 8.0, 512 samples, then with tempo 90 and ppq 8.0 + 256/44100*2.0 + 256/44100*1.5; CHECK_FALSE(looped()). Then a linear ramp 120 to 60 BPM over 2.667 s in 1024-sample calls with ppq as the integral of the tempo: CHECK_FALSE(looped()) on every call; a jump back by 4 quarters during the ramp still gives true. Plus TEST_CASE("Ruinae_Arp_TempoDropDoesNotRestartThePattern", "[arp][integration]") in plugins/ruinae/tests/unit/processor/arp_integration_test.cpp: synced 1/8 arp, MIDI Out on, keys 60 64 67 held, the same mid-block drop 120 to 90 in mid-step; the NoteOn pitches keep the Up order across the drop and no NoteOn falls between grid points.

**Verification.** Round 1, confirmed: host_transport.h:130-137 predicts the previous call's end from its start tempo only, and ruinae processor.cpp:548-550 (gradus processor.cpp:338-340 too) passes looped() to notifyTransportLoop() with no other guard; arpeggiator_core.cpp:94-117 then sends the NoteOffs, resets lanes and selector and sets firstStepPending_, so a step fires at offset 0. I compiled the real HostTransport and ArpeggiatorCore (44.1 kHz, synced 1/8, three keys; not the whole Processor): a 120 to 90 BPM step in mid-block gives one false loop, an extra off-grid NoteOn at ppq 2.342 and the pattern restarted. A 120 to 60 BPM ramp over 2.667 s gives a false loop on every ramp block at 512, 1024 and 2048 samples: 244, 130 and 73 NoteOns instead of 15. Limits: a ramp triggers only when it falls faster than about tempo x fs / N^2 (20 BPM/s at 512, 5 at 1024, 1.3 at 2048), so 128 and 256 blocks were clean, a 120 to 110 BPM ramp over 4 s failed only at 2048, and a 0.1 BPM mid-block step did not trigger. The header comment (host_transport.h:33-35, ruling R15) assumes the host cuts blocks at tempo changes; that is an assumption about the host, not a decision to accept restarts, and a host that does cut there is unaffected. The old rule in 536d8af3 (ppq < previous start - 0.01) could not fire on a tempo change, so this is a regression.

#### RUI-011 — SVF High Shelf has a wrong bandpass coefficient (a cut makes a deep notch), and both shelves drift away from the set cutoff with gain

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/primitives/svf.h:647`

**Problem.** HighShelf mixes the bandpass with k*(A*A + A - 1); the published coefficient, rewritten for the high/band/low mix used here, is k*A. In addition g is never scaled by sqrt(A) (high shelf) or 1/sqrt(A) (low shelf), so the half-gain point is not at the cutoff. The same wrong term is in computeMixTargets (line 696), which is the path Ruinae uses because smoothing is on.

**Consequence.** Filter types Hi Shelf and Lo Shelf do not do what the Gain knob says. A high shelf cut of -8.4 dB puts a null of -41 dB at 1.6 x cutoff; -24 dB only cuts 0.4 dB at the cutoff; +24 dB already boosts 8.9 dB a decade below the cutoff and overshoots to +26.8 dB. Above Q 0.7 a cut becomes a boost near the cutoff (low shelf -6 dB at Q 5 gives +8.3 dB at the cutoff, where -3 dB is correct). Ruinae is the only plugin that uses these modes; five factory presets do (generator lines 1854, 2116, 4074, 4423, 4645).

**Evidence.** Code: `m1_ = k_ * (A_ * A_ + A_ - 1.0f);` and `return std::tan(kPi * hz / static_cast<float>(sampleRate_));`. Measured on Krate::DSP::SVF, 48 kHz, fc 1000, Q 0.707, dB at fc x {0.5, 1, 1.6, 2, 4, 8}: HighShelf -8.4 dB: -1.1, -7.2, -41.4, -17.8, -9.9, -8.7; HighShelf -24 dB: 0.5, -0.4, -3.9, -6.0, -12.5, -18.3; LowShelf +24 dB: 23.7, 21.0, 15.3, 11.9, 2.8, 0.2 (the half-gain point of +12 dB is at 2 x fc). The numerator A^2 s^2 + k(A^2+A-1) s + 1 loses its damping at A = 0.618 (-8.4 dB), hence the null at fc/A.

**Suggested fix.** dsp/include/krate/dsp/primitives/svf.h. (1) In updateMixCoefficients (line 647) and computeMixTargets (line 696) use m1 = k * A for HighShelf; LowShelf's m1 = k*A, m2 = A*A is already right. (2) Scale g: add a private helper that returns computeG(cutoffHz_) * s with s = 1/sqrt(A_) for LowShelf, sqrt(A_) for HighShelf and 1 otherwise, and use it in updateCoefficients() and setCutoff(). (3) setGain() and setMode() must refresh g as well as the mix: with smoothing on set gTarget_, with smoothing off call updateCoefficients() and copy g_ to gTarget_. Setters may come before prepare(), so keep prepare() recomputing everything. No other source under dsp/include or plugins/*/src uses the shelf modes. The five factory presets change sound: ask the user whether saved states keep the old curve.

**Failing test.** TEST_CASE("SVF shelves are monotonic with the half-gain point at the cutoff", "[primitives][svf][shelf]") in dsp/tests/unit/primitives/svf_test.cpp: 48 kHz, fc 1000 Hz, Q 0.7071, gains -24, -12, -8.4, -6, 6, 12, 24 dB, LowShelf and HighShelf, smoothing off and on (snapToTarget). Measure the gain with settled sines of amplitude 0.01 at 62.5 Hz to 16 kHz in third octaves. REQUIRE gain at fc = gainDb/2 within 0.2 dB, every reading between 0 and gainDb (margin 0.1 dB), and readings monotonic over frequency (margin 0.05 dB). Today: HighShelf -8.4 dB reads -7.2 dB at fc and -41 dB at 1.6 kHz.

**Sources.** Julius O. Smith III, Digital State-Variable Filters, CCRMA Stanford (https://ccrma.stanford.edu/~jos/svf/svf.pdf), 2026, Table 1: high shelf g x sqrt(A), mix (A^2, k(1-A)A, 1-A^2); low shelf g / sqrt(A), mix (1, k(A-1), A^2-1); note under the table: the corner is scaled so the half-gain point stays at fc. Read in full text.

**Verification.** Round 1, confirmed: svf.h:647 and :696 mix the bandpass with k(A^2+A-1); converting the shelf A^2*in + k(1-A)A*band + (1-A^2)*low to the high/band/low mix gives k*A, so the code is wrong, and computeG (svf.h:490) never scales g by sqrt(A). Ruinae runs this path: ruinae_voice.h:1549 enables smoothing (targets come from computeMixTargets) and :1616-1626 selects both shelf modes with the Gain knob; no ruling or comment makes it intended, and the existing tests only check the plateau a decade away. My own analog evaluation at the default Q 0.707 agrees with the finding: Hi Shelf -8.4 dB reads -7.2 dB at fc and about -40 dB at 1.6 fc (correct -4.2 and -7.2), -24 dB cuts 0.4 dB at fc (correct 12), +24 dB gives +8.9 dB at 0.1 fc and a 26.9 dB peak; the probe rows (audit2_accuracy-results.txt:2226-2239) show the same at +-12 dB. Limits: the plateau gain is right, the Lo Shelf fault is only a corner shifted by sqrt(A) (gain at fc 3.3 dB off at +-12 dB, no wrong shape), and the high-Q sentence is overstated, because a correct shelf at Q 5 and -6 dB also swings from -14.6 to +8.6 dB, only at other frequencies. It needs one of 2 of the 13 filter types and a non-zero gain, but then it is audible at default Q and ordinary gains, and five factory presets use these types (up to 11 to 14 dB off just below the cutoff in the Hi Shelf ones).

#### RUI-013 — Phase Distortion ResSaw / ResTri / ResTrap go silent after the first 1.75 resonant cycles of every period

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/processors/phase_distortion_oscillator.h:595-614`

**Problem.** The three resonant waveforms read the cosine at resonantPhase = resonanceMult * phi, which runs up to 9. lookupCosine() wraps its argument only once (subtracts 1 if >= 1), so from resonanceMult * phi >= 1.75 on the table index is past the end and is clamped to the last table sample, where the cosine-as-shifted-sine table is about 0. The rest of the period is silence instead of the windowed resonance.

**Consequence.** At distortion 1 the resonance sounds for the first 19 % of the period only. ResTri plays at RMS 0.067 instead of 0.409 (-15.7 dB), ResTrap 0.134 instead of 0.577 (-12.7 dB), ResSaw 0.273 instead of 0.410. The sharp resonant peak of a CZ resonant wave is smeared into a short burst, and the cut adds aliasing (ResTri at C6: -22 dB total, -47 dB with a correct wrap). The error is already 26 to 54 % of the signal at distortion 0.5. 11 places in tools/ruinae_preset_generator.cpp select waveform 5, 6 or 7.

**Evidence.** line 599-600 'float cosPhase = normalizedPhase + 0.25f; if (cosPhase >= 1.0f) cosPhase -= 1.0f;' and line 614 'if (intPhase >= tableSize) intPhase = tableSize - 1;' with 'float resonantPhase = resonanceMult * phi;' (line 518, multiplier 9). Measured at 100 Hz, 44.1 kHz, distortion 1: max |output| for phi > 0.2 is 0.0023 (ResSaw), 0.0026 (ResTri), 0.0029 (ResTrap); window * cos(2 pi 9 phi) reaches 1.0 there. RMS error against the ideal: 72 %, 98 %, 97 %.

**Suggested fix.** phase_distortion_oscillator.h, PhaseDistortionOscillator::lookupCosine(): replace the single subtraction by a full wrap, 'float cosPhase = normalizedPhase + 0.25f; cosPhase -= std::floor(cosPhase);' (keep the intPhase clamp for the rounding case cosPhase == 1). The argument is never negative, and the non-resonant waveforms (argument <= 1) stay the same. PRESET-IMPACT: presets that use PD waveforms 5, 6 and 7 get louder (up to about 16 dB for that oscillator) and sound different; ask the user before re-levelling them.

**Failing test.** TEST_CASE("PhaseDistortionOscillator: resonant waveforms resonate over the whole period", "[PhaseDistortionOscillator][resonant]") in dsp/tests/unit/processors/phase_distortion_oscillator_test.cpp: 100 Hz at 44100 Hz, distortion 0.5 and 1.0, for ResonantSaw / ResonantTriangle / ResonantTrapezoid render 4410 samples, compare with (1-d)*cos(2*pi*phi) + d*window(phi)*cos(2*pi*(1+8*d)*phi) computed in double from phi = frac(i*100/44100); REQUIRE RMS error / RMS ideal < 0.01 (today 0.26 to 0.98).

**Sources.** The code's own definition of the method, specs/_archive2_/024-phase-distortion-oscillator/spec.md FR-011 to FR-014: a cosine at fundamental * resonanceMultiplier, amplitude-modulated by a window at the fundamental over phi in [0, 1]; V. Lazzarini, J. Timoney, J. Pekonen, V. Valimaki, 'Adaptive Phase Distortion Synthesis', DAFx-09, 2009: only the search-result abstract was read, the host was blocked; the finding does not depend on it

**Verification.** Round 1, confirmed: phase_distortion_oscillator.h:600 subtracts 1 only once, while the resonant functions (lines 515-587) pass resonanceMult * phi up to 9, so from 1.75 on intPhase is clamped to the last table sample (line 614), which is about 0 in the sine table. Nothing wraps the phase before that: process() wraps only phi, and Ruinae reaches this code directly (selectable_oscillator.h:284-285, oscillator_adapters.h:264-271). My own probe of the class at 100 Hz, 44.1 kHz, distortion 1 gave a maximum of 0.0023 to 0.0029 after that point (ideal 0.78 to 1.0) and a level loss of 3.5 dB (ResSaw), 15.7 dB (ResTri) and 12.7 dB (ResTrap); the finding numbers reproduce. At the distortions the factory presets use (0.4 to 0.7) the level loss is smaller, 0.3 to 5.2 dB, but the waveform error is still 16 to 82 %, and 11 oscillator settings in tools/ruinae_preset_generator.cpp select waveforms 5 to 7. It contradicts FR-011 to FR-014 of specs/_archive2_/024-phase-distortion-oscillator/spec.md (windowed cosine over the whole period), no ruling or comment documents the cut, and the earlier audit does not mention it; three of eight PD waveforms are wrong at every non-zero distortion above about 0.1.

#### RUI-014 — Sync mode Reverse: wrong-sign BLEP on reversed wraps, reversal quantised to whole samples, minBLAMP with wrong sign and a residual that never settles

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/processors/sync_oscillator.h:256-334, 394-400, 457-471`

**Problem.** Four errors add up in SyncMode::Reverse. (1) While the slave runs backwards it crosses the wrap from 0 to 1, so the step is +2 for a saw (and -2 for a square), but computeWrapDiscontinuity() always returns the forward step; the BLEP residual is added with the wrong sign and doubles the error instead of removing it. (2) At a master wrap the slave has already moved one whole sample in the old direction and only the flag is toggled, so the turning point lies on the sample grid although the sub-sample time is known. (3) The slope change is -2*d*inc when turning backwards and +2*d*inc when turning forwards; the code always uses +2*d*inc. (4) The minBLAMP table is the running sum of (minBLEP - 1) and settles at the negative group delay, not at 0, but the residual is cut to 0 after 16 samples, which adds a step of about 2.0 to 2.8 times the BLAMP amplitude.

**Consequence.** Strong inharmonic aliasing at mid-range notes. At master 440.8 Hz, ratio 2, saw slave, 44.1 kHz: worst non-harmonic line -19.8 dBc at 6.2 kHz, aliasing 8.7 dB below the wanted signal. Square: -22.6 dBc at 4.4 kHz. Even the sine slave has lines at -31 dBc at 906 Hz. Switching the BLAMP off altogether measures about the same or better (sine ratio 1: -30.8 dB without, -28.7 dB with).

**Evidence.** line 458-466: 'reversed_ = !reversed_;' ... 'float blampAmplitude = syncAmount_ * 2.0f * derivative * static_cast<float>(slaveInc);' and line 296 'computeWrapDiscontinuity(slaveWaveform_, slavePulseWidth_)' with no direction. minBLAMP table read at 44.1 kHz: sub-sample 0 ends at -2.760, 0.25 at -2.510, 0.5 at -2.260, 0.75 at -2.010, while sampleBlamp() returns 0 from index 16 on ('BLAMP residual has settled to 0.0'). A reference model with the four points corrected measures (aliasing over harmonics): saw ratio 1 -11.6 to -79.4 dB, ratio 2 -8.7 to -41.7 dB, ratio 2.7 -8.4 to -38.4 dB; square ratio 2 -11.2 to -41.3 dB; sine ratio 2 -22.6 to -65.9 dB. Without any BLAMP but with the other corrections sine ratio 2 reaches -53.6 dB.

**Suggested fix.** sync_oscillator.h. process(): in Reverse mode, when the master wraps with offset o (fraction of a sample since the wrap), split the slave step: advance (1-o)*inc in the old direction, toggle reversed_, then advance o*inc in the new direction (inc forward = slaveInc, reversed = slaveInc*(1-2*syncAmount)); stamp a wrap BLEP in each part with its own offset (time since the crossing). computeWrapDiscontinuity() gets the direction: return the negated value when the effective increment is negative. processReverseSync(): slopeChange = derivative(at the turning phase) * (newInc - oldInc), which carries the right sign. Replace addBlamp() for this use by a 2-point polyBLAMP with the output delayed by one sample: sample before the corner += slopeChange*o^3/6, sample after it += slopeChange*(1-o)^3/6 (both relative to the corner lying o samples before the later sample; delay the naive value plus the minBLEP residual by the same sample). If one sample of latency is not wanted, leave the BLAMP out. This also covers the finding about the second edge of the square when the edge stamping is written as one function (phase from, phase to, time). PRESET-IMPACT: one factory preset uses syncMode 1 (ruinae_preset_generator.cpp:8541).

**Failing test.** TEST_CASE("SyncOscillator: reverse sync is alias-suppressed", "[SyncOscillator][reverse][aliasing]") in dsp/tests/unit/processors/sync_oscillator_test.cpp: fs 44100, master f0 = 655 * 44100 / 65536 (440.8 Hz, odd bin so aliases cannot fall on harmonics), syncAmount 1, slave ratio 2.0 and 2.7, Sine / Sawtooth / Square; skip 16384 samples, 65536-point Blackman-Harris FFT; harmonics are multiples of f0/2 (+-6 bins); REQUIRE the strongest other bin below 15 kHz to be <= -40 dBc (today saw -19.8 dBc, square -22.6 dBc, sine -30 dBc).

**Sources.** J. Pekonen, J. Nam, J. O. Smith, J. S. Abel, V. Valimaki, 'On Minimizing the Look-up Table Size in Quasi-Bandlimited Classical Waveform Oscillators', DAFx-10, 2010, section 2 (read): the BLEP residual, table minus unit step, is added to the trivial waveform at each discontinuity, so its sign and time must be those of the actual step; E. Brandt, 'Hard sync without aliasing', ICMC 2001: known only through its description in the paper above; F. Esqueda, V. Valimaki, S. Bilbao, 'Rounding Corners with BLAMP', DAFx-16, 2016: only the search-result abstract was read (the BLAMP residual is the band-limited ramp minus the trivial ramp); the host was blocked

**Verification.** Round 1, confirmed: Traced: sync_oscillator.h:296 stamps computeWrapDiscontinuity() (:394-400, always the forward step) also when reversed_ makes the phase cross 0 to 1, so the step sign is inverted; processReverseSync (:457-471) only toggles the flag after the full-sample slave advance and always uses +2*syncAmount*d*inc, although turning backwards needs the negative sign; minblep_table.h:322-329 cuts the BLAMP residual to 0 after 16 samples while the table ends at -2.760/-2.510/-2.260/-2.010 (read by my probe). The path is live (Sync Mode parameter, oscillator_adapters.h:285-286), and I found no ruling or code comment that makes it intended. My own probe of the unmodified header (440.8 Hz, 44.1 kHz, amount 1, ratio 2) gives worst non-harmonic lines of -19.8 dBc saw, -22.6 dBc square and -31.0 dBc sine, as claimed; the audit probe (audit2_accuracy, 48 kHz, ratio 2) reads -18.4 dB at note 72 against -60.5 dB for Hard sync, so mid and high notes of the whole mode are affected (note 24 is about -48 dB; one factory preset uses the mode). Limits: correcting only the wrap sign moves the saw and square figures by just 1 to 5 dB, so the other corrections are needed too; part of the square's figure is its unstamped 0.5 edge, a separate defect; I did not reproduce the corrected reference model's figures.

#### RUI-016 — The Chorus is mono at its default settings: Voices 2 and Spread 180 give left and right the same taps (side effect of the R-060 fix)

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/processors/chorus.h:352-359`

**Problem.** Voice v runs at LFO phase v * 360 / voices, and the right channel adds the whole Stereo Spread to every voice. When the spread is a multiple of 360 / voices, the right channel's set of phases is only a permutation of the left channel's set. All taps are summed with equal gain, so both channels get the same wet signal. Registered defaults (modulation_effect_params.h: kChorusConfig.defaultStereoSpread = 180, kModEffectDefaults.voices = 2): left {0, 180}, right {180, 360}. The same happens with 3 voices at 120 and 240 degrees, and with 4 voices at 90, 180 and 270 degrees.

**Consequence.** A user who switches the modulation slot to Chorus gets no stereo width from it, and turning Spread from 90 to 180 degrees (the expected maximum) collapses the image to mono. With a mono voice sum the plugin output is exactly mono.

**Evidence.** lfoL_[v].setPhaseOffset(voiceDeg); lfoR_[v].setPhaseOffset(stereoSpread_ + voiceDeg). Measured on the real Chorus (44.1 kHz, identical white noise left and right, mix 1, depth 0.5, 0.5 Hz, triangle): voices 2 / spread 180: max |L-R| = 0.000000, correlation 1.0000; voices 2 / spread 90: side/left -3.0 dB, correlation 0.0003. Voices 4 / spread 90 and 180 and voices 3 / spread 120: side below -151 dB. Voices 1 / spread 180: correlation -0.0007. The existing test 'Chorus stereoSpread=180 produces stereo difference' uses 1 voice only, so it stays green.

**Suggested fix.** dsp/include/krate/dsp/processors/chorus.h, updateVoicePhaseOffsets(): scale the spread to the distance between two voices, so that 180 degrees puts the right taps halfway between the left ones: lfoR_[v].setPhaseOffset(stereoSpread_ / static_cast<float>(voices_) + voiceDeg). setVoices() and setStereoSpread() already call this function. One voice is unchanged; 2 voices at 180 degrees become a 90 degree (quadrature) offset between the channels. Checked on a patched copy: correlation at most 0.01 for every voice count 1 to 4 at 45, 90, 120, 180 and 200 degrees, and spread 0 still gives L = R. No state change is needed. The sound of patches with more than one voice changes: default patches gain width; presets with 3 voices at 200 degrees move from an effective 80 to 67 degrees. Add a CHANGELOG bullet.

**Failing test.** dsp/tests/unit/processors/chorus_test.cpp, TEST_CASE("Chorus spread widens the image at every voice count", "[chorus][stereo]"): for voices 1, 2, 3, 4 and spread 90, 120, 180 degrees, prepare(44100), mix 1, depth 0.5, rate 0.5 Hz, triangle, reset(), then process 6 s of white noise that is identical in both channels. After the first 5000 samples, REQUIRE the correlation between left and right to be below 0.5 and the RMS of 0.5*(L-R) to be above -6 dB relative to the RMS of L. Today voices 2 / 180, voices 3 / 120, voices 4 / 90 and voices 4 / 180 read correlation 1.0. Also REQUIRE L == R at spread 0 for every voice count.

**Sources.** Jon Dattorro, 'Effect Design, Part 2: Delay-Line Modulation and Chorus', J. Audio Eng. Soc. 45(10), 1997, section 6.1 (two chorus circuits whose modulations are 90 degrees apart, each to its own output channel); Julius O. Smith III, 'Physical Audio Signal Processing', W3K Publishing, 2010, section 'Chorus Effect' (each tap should be individually spatialized; in stereo each tap gets its own position)

**Verification.** Round 1, confirmed: chorus.h:352-359 gives voice v the phase v*360/voices on the left and stereoSpread+v*360/voices on the right, and processStereo (lines 306-313, 328-335) sums the taps with equal gain, so a spread that is a multiple of 360/voices only permutes the same taps. The registered defaults are exactly that case (modulation_effect_params.h:71 spread 180, :102 voices 2) and processor_params.cpp:1031-1032 passes them on unchanged; no ruling in specs/ruinae-audit/fix-plan.md covers it. My own probe of the real Chorus with the same setter order (44.1 kHz, identical noise in L and R, default mix 0.5, depth 0.5, 0.5 Hz triangle) gave max |L-R| = 0.000000 for 2 voices / 180 degrees, against side/mid -7.7 dB at 90, 120 and 200 degrees; 3 / 120, 4 / 90 and 4 / 180 are below -150 dB. The chorus.h from before commit 536d8af3 reads -7.7 dB at the default setting, so it is a regression of the R-060 fix. Limits: a stereo input keeps its own width, later delay and reverb can add width, and the 3-voice factory presets (spread 180 or 200) are not affected; but the four Chorus presets in tools/ruinae_preset_generator.cpp that set no voices or spread (lines 9756, 9893, 10075, 10587) run at the default pair, and every user who selects Chorus at its defaults gets no width from it.

#### RUI-017 — Harmonizer Phase Vocoder mode outputs wrong frequencies when shifting down and loses 30-90 % of the energy into sidebands an octave up: peak bins are found by stretching the spectrum

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp:552-634`

**Problem.** Laroche and Dolson move each peak's region of influence rigidly (bins keep their relative amplitude and phase) and rotate the region by the accumulated frequency shift times the hop. This code resamples the whole spectrum instead (srcBin = k / pitchRatio). Shifting down, a peak bin that is not the nearest source of any output bin is never visited in pass 1, so synthPhase_[synthPeakBin] is never advanced; pass 2 then reads that stale value as the rotation angle and the partial's phase does not follow its frequency. Shifting up, one peak maps to several output bins whose phases accumulate independently, the main lobe is widened by the ratio, and the wrapped phases of neighbouring bins (about pi apart) are interpolated linearly.

**Consequence.** In the mode documented as 'excellent quality', used by 9 factory presets: the harmony voice an octave down of E3, E4, A4, E5 and C6 sines has no energy at the wanted pitch (A4 to 220 Hz comes out at 236.9 Hz, -17 dB; E5 comes out 46 dB down); octave up is 5-8 dB too quiet with strong sidebands, a rough, warbling voice. Small up-shifts (+3, +4) are nearly right.

**Evidence.** pitch_shift_processor.cpp:564 `if (!isPeak_[srcBinRounded]) continue; // Skip non-peaks in Pass 1`, :608-614 `synthPeakBin = analysisPeak * pitchRatio + 0.5f ... rotationAngle = synthPhase_[synthPeakBin] - analysisPhaseAtPeak`, :617 `analysisPhaseAtSrc = prevPhase_[srcBin0] * (1.0f - frac) + prevPhase_[srcBin1] * frac`. Measured through HarmonizerEngine (1 voice, Chromatic, 44.1 kHz, sine; share of output energy within 3.5 Hz of the target): -12 st: MIDI 52, 64, 69, 76, 84 all 0 % (45, 57, 60: 100 %); -7 st: MIDI 57 15 %, MIDI 69 29 %; -3 st MIDI 69 9 %; +12 st 11-67 %; +24 st 1-44 %. A scratch copy with the region shift below reads 100 % and a level within 0.9 dB for all 9 shifts x 8 notes, sine and sawtooth.

**Suggested fix.** dsp/include/krate/dsp/processors/pitch_shift_processor.cpp, PhaseVocoderPitchShifter::processFrame, the branch `if (phaseLockingEnabled_ && numPeaks_ > 0)` (both passes): replace by Laroche-Dolson region shifting. Use synthPhase_[k] as the accumulated ROTATION of analysis bin k. (1) For every peak i at bin p: newRot[i] = wrapPhase(synthPhase_[p] + frequency_[p] * (pitchRatio - 1)) (frequency_ is radians per hop); compute all newRot before writing any (new member std::array<float, kMaxPeaksCapacity>, no allocation). (2) Region of peak i = the contiguous bins k with regionPeak_[k] == p. d = frequency_[p] * fftSize_ / (2 pi hopSize_) * (pitchRatio - 1); sh = lround(d); ang = newRot[i] + pi * (d - sh) (the second term keeps the frame centre in phase when sh changes). (3) For each k of the region: synthPhase_[k] = newRot[i]; multiply the complex analysis bin by e^{j ang} and ADD it to synthesis bin t = k + sh; if t < 0 use -t with the conjugate; drop t >= numBins. (4) Delete the magnitude / phase interpolation of both passes. Formant step: for this branch apply the gain while copying, g = clamp(originalEnvelope_[|t|] / max(originalEnvelope_[k], 1e-10), 0.01, 100), and skip Step 3 (extracting the envelope of the shifted spectrum, whose empty bins sit at the log floor, gives +40 dB with this method: measured). On a phase reset (transient) and on reset() the rotation becomes 0, not prevPhase_; the locked-to-basic toggle already re-initialises synthPhase_, add the same for basic-to-locked (set 0). Keep the Hann analysis + Hann synthesis windows at 75 % overlap. CROSS-PLUGIN: shimmer_delay, freeze_mode, pattern_freeze_mode, aether_reverb (Iterum, Seraphis) use the same class; dsp/tests/unit/processors/phase_locking_test.cpp may pin the old per-bin mapping and must be re-read. The sound of the 9 presets changes.

**Failing test.** TEST_CASE("HarmonizerEngine phase vocoder puts the energy at the shifted pitch", "[systems][harmonizer][pitch]") in dsp/tests/unit/systems/harmonizer_engine_test.cpp: 44.1 kHz, PitchMode::PhaseVocoder, Chromatic, 1 voice, processWetOnly with a 0.3 sine at MIDI 45, 52, 57, 60, 64, 69, 76, 84 for intervals -12, -7, -5, -3, +3, +4, +7, +12, +24; render 4 s, Blackman-Harris 65536-point FFT of the end; REQUIRE at least 95 % of the energy within 3.5 Hz of f * 2^(st/12) and the total level within 1.5 dB of the input level (constant-power centre pan allowed for). Today -12 at MIDI 69 reads 0 %.

**Sources.** J. Laroche, M. Dolson, New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects, IEEE WASPAA 1999, sections 3.1 (peaks translated with relative amplitudes and phases preserved), 3.2 (regions of influence), 3.4 (shifting), 3.5 (Z_u = e^{j dw R}, accumulated) - read in full text; Z. Prusa, N. Holighaus, Phase vocoder done right, arXiv 2202.07382 (2022), section I (vertical phase coherence) - text searched, introduction read

**Verification.** Round 1, confirmed: The path is the one used: harmonizer_engine.h:505-553 feeds each voice through processWithSharedAnalysis to processFrame, and phase locking defaults to on (pitch_shift_processor.h:1167) with no production caller that turns it off. pitch_shift_processor.cpp:564 advances synthPhase_ by frequency only for output bins whose rounded source bin is a peak, so an octave down every odd peak bin is skipped; pass 2 (:608-622) then uses synthPhase_[synthPeakBin] as the rotation although only pass 2 itself rewrites it (one detail of the finding is loose: it is not frozen, it advances about pi per hop, which gives (5 + 0.5) * 43.07 = 236.9 Hz for A4, exactly the measured wrong pitch). My own probe through HarmonizerEngine (44.1 kHz, 1 voice, sine, level corrected for the centre pan) reproduces the numbers: -12 st has 0 % of its energy at the target for MIDI 52, 64, 69, 76, 84 (levels -21, -11.3, -17.3, -46.4, -13.5 dB) and 100 % for 45, 57, 60; -7 st MIDI 57 15 %; -3 st MIDI 69 9.6 %; +12 st 11-67 % at -4.7 to -7.7 dB; +3 / +4 / +7 st mostly 80-99 %. The repository probe audit2_accuracy-E_harm_phasevocoder.csv shows the same at 48 kHz (note 57, -12 st: -49 dB). It is neither a ruling nor an R id of the first audit. Nine factory presets select the mode (ruinae_preset_generator.cpp:2305, 3105, 3790, 4027, 4831, 6320, 8088, 8607, 8897), but none shifts an octave down: they use +3rd to +19 st and two small down-shifts, so they suffer from the sidebands and level loss of up-shifts, while the missing pitch hits users who dial in an octave down.

#### RUI-018 — Harmonizer Pitch Sync mode is up to a semitone or more out of tune for C4 to E4 at intervals of +11 semitones and above: the splice search range holds no multiple of the period

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp:232-327`

**Problem.** A splice only keeps a tone in phase when the two taps are a whole number of periods apart. beginSplice searches offsets from minOffset = travel = 0.4 * grain * min(1, |1 - ratio|) to maxOffset = about 0.6 * grain. The grain is two periods but never below 10 ms (441 samples). At ratio >= 2 the range is [176, 265] samples at 44.1 kHz; a period of 133 to 176 samples (250 to 331 Hz) has neither one period nor two in it, so every splice lands off-phase by the same amount and shifts the average pitch.

**Consequence.** Octave-up harmony (the usual use) of any note from C4 to E4 in Pitch Sync mode: C4 -42 cents, C#4 -90, D4 -136, D#4 +67, E4 +15 cents, with no energy at the right pitch. The notes around (B3, F4) are within 3 cents, so a melody goes out of tune on five notes. 7 factory presets use this mode.

**Evidence.** pitch_shift_processor.cpp:235 `crossfadeRate = std::max(1.0f, std::abs(delayChange)) / crossfadeLength`, :282 `beginSplice(target, crossfadeLength * std::min(1.0f, std::abs(delayChange)))`, :318 `minOffset = ceil(max(travel, underGrain))`. Measured through HarmonizerEngine, sine, strongest output partial against the target / energy share at the target, +12 st: MIDI 60 -42 c / 0 %, 61 -90 c / 0 %, 62 -136 c / 0 %, 63 +67 c / 0 %, 64 +15 c / 0 %, all others between 50 and 78 within 3 c / 100 %. Same five notes at +14, +16, +19, +24 (D4 -209 c); three of them at +11. Sawtooth input: C4 +12 also 510.7 Hz for 523.3 Hz. With the fix below every note 50-78 is within 4 cents at +10 to +24.

**Suggested fix.** dsp/include/krate/dsp/processors/pitch_shift_processor.cpp: make the fade travel at most 0.28 of the grain, so that the searched range spans more than a factor of two and always holds a multiple of the period. processGranularSample line 235: `const float crossfadeRate = std::max(1.0f, std::abs(delayChange) / 0.7f) / crossfadeLength;` and line 282: `beginSplice(target, crossfadeLength * std::min(0.7f, std::abs(delayChange)) + std::abs(delayChange) + 1.0f);` (the added |delayChange| + 1 covers the last, rounded-up fade step; without it the delay drifts to its end and the input pitch comes out at +24). Put 0.7f in a named constant with that reason. Nothing changes for |1 - ratio| <= 0.7 except the one or two samples of margin. Verified in a scratch build.

**Failing test.** TEST_CASE("HarmonizerEngine PitchSync is in tune for every note at an octave and above", "[systems][harmonizer][pitch-sync]") in dsp/tests/unit/systems/harmonizer_engine_test.cpp: 44.1 and 48 kHz, PitchMode::PitchSync, Chromatic, 1 voice, processWetOnly, 0.3 sine at every MIDI note 50 to 78, intervals +11, +12, +16, +19, +24; 4 s render, strongest bin of a 65536-point Blackman-Harris FFT of the end; REQUIRE within 8 cents of f * 2^(st/12). Today MIDI 62 at +12 reads -136 cents.

**Verification.** Round 1, confirmed: Traced: the grain is floored at 10 ms (pitch_shift_processor.h:645, :795), the fade is 0.4 of it and the splice fires at delay <= 1 + 0.4 * grain (pitch_shift_processor.cpp:232-282), so at ratio >= 2 beginSplice (:318-319) searches only about 177 to 265 samples at 44.1 kHz; periods of 133 to 176 samples (MIDI 60 to 64) have no multiple in it, and nothing else corrects the splice. Ruinae reaches this path through harmonizer_engine.h:422-445 (processWithSharedPitch). I measured it with my own harness on HarmonizerEngine (1 s window, notes 50 to 78, sine and 20-partial saw): at +12 st and 44.1 kHz, MIDI 60/61/62/63/64 read -42/-90/-138/+65/+15 cents with the target frequency 43 dB or more below the peak, the same for saw; at 48 kHz -38/-80/-108/+65/+12 cents for the sine; up to -210 cents at +24; all other notes are within 5 cents, +7 st is clean, and +10 st is clean except +10 cents on MIDI 64 at 48 kHz. No comment, ruling or earlier R id covers it. The preset count overstates the reach: of the 7 PitchSync presets four use only -12 st and one +7 st; only Cathedral Organ (+12) and the C-major scalic one at tools/ruinae_preset_generator.cpp:4540-4551 (octave and tenth) reach the bad range, and the mode is not the default (harmonizer_params.h:25). An octave-up harmony off by up to 1.4 semitones in the middle of the keyboard still merits high.

#### RUI-019 — Spectral delay Freeze retunes the held sound: the frozen phases do not advance, so every partial jumps to a multiple of sample rate / hop (86 Hz at the default size)

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/effects/spectral_delay.h:1345-1377`

**Problem.** On Freeze the magnitudes and phases of one frame are stored and the same spectrum is overlap-added at every hop; only a common drift of 0.01 rad per frame (driftPerFrame_) is added. A signal made of identical frames every R samples is periodic in R, so it can hold only multiples of fs / R. A phase vocoder must advance each bin's synthesis phase by its instantaneous frequency times R.

**Consequence.** Freezing a chord or note in the Spectral delay gives a buzzing comb on 86.1 Hz (172 Hz at FFT 512, 43 Hz at 2048, 21.5 Hz at 4096), not the held sound: A3 (220 Hz) becomes 258 + 172 Hz, A4 becomes 431 Hz (-37 cents), whatever was played. Iterum's and Seraphis's spectral freeze use the same code.

**Evidence.** spectral_delay.h:1370 `freezePhaseDrift_ += driftPerFrame_;`, :1515-1531 frozenPhaseL = stored phase + drift * binFactor, then `outPhaseL = frozenPhaseL`; kPhaseDriftRate = 0.01f. Measured (44.1 kHz, feedback, spread, diffusion, width 0, freeze after 1 s; share of output energy within 3.5 Hz of the input partials; strongest output): FFT 1024: sine 220 0.0 % (258.4 and 172.3 Hz), sine 440 0.0 % (430.7 Hz), saw 220 1.6 %; FFT 4096: sine 440 0.0 % (430.7 / 452.2 Hz), saw 440 21.8 %. With the phase advance below: 97.8 to 100 % at FFT 1024, 2048 and 4096, 94 to 99.8 % at 512.

**Suggested fix.** dsp/include/krate/dsp/effects/spectral_delay.h, beginSpectralFrame: keep the phase of the previous input frame per bin (two float vectors per channel, prevInputPhase and frozenAdvance, sized for the largest reserved FFT in prepare() and cleared with the other spectral state in reset / size switch). When freeze is entered (`if (freezing && !wasFrozen_)`), besides storing the spectrum compute per bin e = 2 pi bin hopSize_ / fftSize_ and frozenAdvance = e + wrap(phase - prevInputPhase - e). On every later frame while frozen (from the first one, during the crossfade too, and during the fade back out) add frozenAdvance to the stored frozen phase and wrap it. Update prevInputPhase at the end of every frame from inputL / inputR. All bins of one partial get the same advance, so the lobe stays coherent; keep the slow drift on top. In the crossfade (lines 1523-1533) blend delayed and frozen bins as complex values, not magnitudes with the delayed phase that switches to the frozen phase at 0.99. CROSS-PLUGIN: Iterum approval_tests and Seraphis; presets saved with Freeze on change.

**Failing test.** TEST_CASE("SpectralDelay freeze holds the pitch of the frozen sound", "[effects][spectral-delay][freeze]") in dsp/tests/unit/effects/spectral_delay_test.cpp: 44.1 kHz, FFT 1024, 2048, 4096, base delay 100 ms, spread / feedback / diffusion / width 0, mix 1; 1 s of a 0.3 sine at 220, 440 and 1000 Hz, then setFreezeEnabled(true) and 3 s more; 65536-point Blackman-Harris FFT of the end; REQUIRE at least 90 % of the energy within 3.5 Hz of the sine. Today 0.0 %.

**Sources.** J. Laroche, M. Dolson, New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects, IEEE WASPAA 1999, section 3.1 and 3.5 (peak phases must advance by frequency times the hop for successive frames to add coherently) - read in full text

**Verification.** Round 1, confirmed: dsp/include/krate/dsp/effects/spectral_delay.h:1347-1356 stores one input frame, and :1509-1533 re-emits its magnitude and phase every hop; the only phase motion is the common drift of 0.01 rad per frame times 1 to 1.5 (:1370, :1519, :1675), so no bin advances by its frequency times the hop and the output is nearly periodic in one hop. The path is live: processor_params.cpp:952 to ruinae_effects_chain.h:695-696 to setFreezeEnabled, with no other handling of the frozen phase. I reproduced it with my own probe (44.1 kHz, feedback, spread, diffusion and width 0, freeze after 1 s): before the freeze 100 % of the energy is at the input sine, after it 0 to 2.2 % within 3.5 Hz at all four FFT sizes; at FFT 1024 220 Hz becomes 258.5 Hz, 440 becomes 431.0 and 1000 becomes 1034 Hz. I found no ruling in specs/ruinae-audit/fix-plan.md and no comment that accepts the retuning; the comments only describe the slow drift against static resonance. Freeze is off by default and no factory preset in tools/ruinae_preset_generator.cpp turns it on, but every pitched use of the switch is audibly out of tune, by 37 cents to several semitones at the default size.

#### RUI-020 — Spectral Morph at the OSC B end does not play OSC B: the mixer always uses OSC A's phases, and the morph filter has no synthesis window

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/spectral_morph_filter.h:131-140, 800`

**Problem.** phaseSource_ defaults to PhaseSource::A and Ruinae never calls setPhaseSource, so at every Mix position the output bins carry the blended magnitudes with OSC A's phases. Frame-to-frame phase advance, which sets the frequency of a partial, is then A's in bins where only B has energy. The edited frames are overlap-added with a Hann analysis window only, so what does not fit between frames steps at every hop (512 samples).

**Consequence.** With the oscillators at different pitches (Tune, octave, an interval) in Spectral Morph mode, turning the pad to OSC B gives a rough sound with an 86 Hz hop buzz and clicks instead of OSC B: with A at 220 Hz and B at 329.6 Hz or 55 Hz, 79 to 93 % of a sawtooth's energy is not on any partial of B. 17 factory presets use the mode. With both oscillators at the same pitch the effect is small.

**Evidence.** spectral_morph_filter.h:800 `PhaseSource phaseSource_ = PhaseSource::A;`, no setPhaseSource call in plugins/ruinae/src (grep), :140 `overlapAdd_.prepare(fftSize, hopSize_, WindowType::Hann);` (applySynthesisWindow defaults to false). MANUAL.md section XY Morph Pad: X blends between OSC A (left) and OSC B (right). Measured at FFT 1024, 44.1 kHz, morph 1.0, A 220 Hz: null against B +1.8 dB (sine 329.6), +3.0 dB (saw 329.6), +2.0 dB (saw 55); energy on B's partials 0.0 % / 21 % / 6.7 %; curvature at the hop edge 434x the median (sine). With PhaseSource::Blend: null -119.9 dB, 100 %. At morph 0.5 Blend alone still has hop-edge curvature 41x (sine 220 / 329.6); with sqrt-Hann on both sides 1.0x, and 99.5 to 99.9 % of the energy on partials of A or B (phase A: 53 to 66 %).

**Suggested fix.** (1) plugins/ruinae/src/engine/ruinae_voice.h, where spectralMorph_ is created and prepared (line 162-165): call spectralMorph_->setPhaseSource(PhaseSource::Blend). Blend takes the angle of the complex cross-fade, so morph 0 is exactly A and morph 1 exactly B. (2) dsp/include/krate/dsp/processors/spectral_morph_filter.h prepare(): stftA_ and stftB_ with WindowType::SqrtHann, overlapAdd_.prepare(fftSize, hopSize_, WindowType::SqrtHann, 9.0f, true), the same pair the user ruled for the spectral delay (T1.20a, 50 % overlap kept); an unedited frame still reconstructs (null -119.9 dB measured). PRESET-IMPACT: the 17 Spectral Morph presets and user patches with detuned or transposed oscillators change sound (cleaner): ask the user whether states older than the next version keep phase A (then phase source becomes a state-gated flag) before applying (1). Existing spectral_morph_filter_test.cpp cases that pin Hann-only values need re-reading.

**Failing test.** TEST_CASE("RuinaeVoice: Spectral Morph at the OSC B end plays OSC B", "[ruinae-voice][spectral-morph]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: both oscillators PolyBLEP saw, OSC B tuned +7 semitones, filter open, no distortion, MixMode::SpectralMorph, mix position 1, note A3, 3 s; 65536-point FFT of the end; REQUIRE at least 95 % of the energy within 3.5 Hz of the partials of 220 * 2^(7/12). Today about 21 %. And TEST_CASE("SpectralMorphFilter has no hop-edge steps with two different tones", "[processors][spectral-morph]") in dsp/tests/unit/processors/spectral_morph_filter_test.cpp: FFT 1024, Blend, morph 0.5, sines 220 and 329.63 Hz; mean |second difference| per sample position modulo 512; REQUIRE max / median < 2 (today 41).

**Sources.** J. O. Smith, Spectral Audio Signal Processing, Weighted Overlap Add (ccrma.stanford.edu/~jos/sasp/Weighted_Overlap_Add.html): the synthesis window fades out spectral error at the frame boundaries, suppressing audible discontinuities; output windows are advised with spectral modification - page opened; J. Laroche, M. Dolson, New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects, IEEE WASPAA 1999, section 3.1 (peak phases must be consistent from one frame to the next with the frequency of the peak) - read in full text

**Verification.** Round 1, confirmed: Traced: ruinae_voice.h:162-165 creates and prepares the filter without setPhaseSource (no caller in any plugin's src), so spectral_morph_filter.h:800 keeps PhaseSource::A, processSpectralFrame (:531-540) writes A's phase into every bin at every morph amount, and ruinae_voice.h:586-597 is the path in Spectral Morph mode; ruinae_voice.h:942 and MANUAL.md promise 1.0 = OSC B only. Phase A is the documented default of the library block (specs/_archive_/080-spectral-morph-filter/spec.md:167), but I found no ruling or comment that chooses it for Ruinae. My own simulation (saws, FFT 1024, hop 512, morph 1, A 220 Hz) gives 20.9 % of the energy on B's partials at +7 st, 6.7 % at -24 st, 18.8 % at -12 st and 64 % at +20 cents, with nulls of +1.7 to +3.0 dB, and 100 % with Blend; the in-plugin probe also fails at the B end (audit2_accuracy-results.txt:4442, 4490: residual 0 dB, saw C3 -3.8 dB) while the A end nulls below -118 dB. Limits: unison is exact and a saw B at +12 st nearly so (null -37 dB), and the '17 factory presets' are mostly unison, +12 st or noise-like at positions 0.3 to 0.5, so the damage is mainly in user patches that go to the right of the pad. The missing synthesis window is a minor part: with Blend at morph 0.5 my saws show hop-edge curvature of only 1.3 to 2.2x against 1.1 to 1.6x with sqrt-Hann (I did not re-measure the 41x and 434x sine figures).

#### RUI-021 — Phaser sweeps the wrong end of the spectrum: the allpass coefficient has the wrong sign, so a 1 kHz centre puts the notch at 23 kHz

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/phaser.h:503`

**Problem.** Each stage runs y = a*x + x1 - a*y1, i.e. H(z) = (a + z^-1) / (1 + a z^-1), whose -90 degree point lies at f only for a = (t - 1) / (t + 1), t = tan(pi f / fs). OnePoleAllpass::coeffFromFrequency (one_pole_allpass.h:227) returns (1 - t) / (1 + t), the negative of that, so every stage breaks at fs/2 - f. The Phaser uses that value unchanged at lines 503, 588 and 612.

**Consequence.** The notches sit near Nyquist, where they are inaudible, for every centre frequency below about 5 kHz. The Phaser therefore sounds like a +3.5 dB (Mix 50 %) to +6 dB (Mix 100 %) level boost; Rate, Spread and Sync are barely audible. Twelve factory presets select the Phaser: Sync Screamer, Reese, Sidechain Sync, Velvet Strings, Anvil Ring, Swarm Sub, Phase Bass, Attractor Storm, Harmony Gate, Phase Pulse, Polymeter Pulse, PWM Strut.

**Evidence.** Code: `const float a = (1.0f - t) / (1.0f + t);` with `const float output = a_ * input + z1_ - a_ * y1_;`. Measured through the real Processor, 2 stages, depth 0, mix 1: centre 300 / 1000 / 3000 / 10000 Hz gives the notch at 23700 / 23000 / 21000 / 14000 Hz at 48 kHz and 21750 / 21050 / 19050 / 12050 Hz at 44.1 kHz, exactly fs/2 - centre. With centre 1 kHz, 2 to 12 stages show no notch in the audible band. Centre 1 kHz, depth 1 sweeps 12.7 to 23.9 kHz instead of 7 octaves. Changing Rate over its whole range moves the sound by 0.05 dB level and 0.38 dB band distance (audibility probe, mix 0.5, depth 1).

**Suggested fix.** dsp/include/krate/dsp/processors/phaser.h only: add a private static helper `stageCoefficient(float hz, double sampleRate)` that returns `-OnePoleAllpass::coeffFromFrequency(hz, sampleRate)` with a comment giving the transfer function, and use it at lines 503, 588 and 612. Do NOT change OnePoleAllpass itself in this task: waveguide_resonator.h and karplus_strong.h (Innexus and others) set their dispersion filters through setFrequency and are tuned around today's sign. Ruinae is the only plugin that includes phaser.h. PRESET-IMPACT: the 12 presets named above start to phase audibly and their level drops, so ask the user before regenerating or retuning them; the block-rate reference fingerprint of cases with the Phaser will move. The existing case 'Phaser - Sweep range covers sufficient octaves' (phaser_test.cpp:1554) passes without testing anything today: its notch search stops at 18 kHz and falls back to its first bin when it finds no notch; make it REQUIRE that a notch was found.

**Failing test.** TEST_CASE("Phaser - two-stage notch sits at the centre frequency", "[Phaser]") in dsp/tests/unit/processors/phaser_test.cpp: for sample rates 44100, 48000 and 96000 and centres 300, 1000 and 3000 Hz: Phaser with setNumStages(2), setDepth(0), setFeedback(0), setMix(1), setCenterFrequency(centre); settle 1 s of silence, feed a sine at the centre for 1 s, measure the RMS of the last 0.25 s against the input and REQUIRE <= -20 dB; feed a sine at 20 kHz and REQUIRE >= 0 dB. Today the centre reads about +6 dB.

**Verification.** Round 1, confirmed: one_pole_allpass.h:144 runs y = a*x + x1 - a*y1, whose -90 degree point is at f only for a = (t-1)/(t+1), but coeffFromFrequency (line 227) returns (1-t)/(1+t); Phaser::processStereo passes that value unchanged to every stage (phaser.h:588 and 612, mono 503), and ruinae_effects_chain.h:1566 calls processStereo with no correction in between. My own impulse-response probe of the real Phaser header (48 kHz, depth 0, feedback 0, mix 1) put the 2-stage notch at 23695 / 22995 / 20995 / 13995 Hz for centres 300 / 1000 / 3000 / 10000 Hz and read +6.02 dB at a 1 kHz centre, which matches the audit probe (audit2_accuracy-results.txt:3629-3640). At the default 1 kHz centre the response is flat within about 0.2 dB up to 10 kHz with 4 stages, so the default and the factory presets get mostly a level boost instead of a sweep. Two limits: with 12 stages the lowest notch at a 1 kHz centre is 16.9 kHz (not strictly outside the audible band), and centres near 10 kHz do give audible notches (7.6 kHz with 4 stages, 2.6 kHz with 12). Neither the rulings table nor the earlier audit mentions it, and the existing sweep test (phaser_test.cpp:1554) searches only to 18 kHz and falls back to its first bin.

#### RUI-022 — OSC A / B Phase knob does nothing: notes never start at a set phase

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:266-345`

**Problem.** The Phase parameter (ids 104 and 204) is reduced to a two-value PhaseMode (processor_params.cpp:575-585), and SelectableOscillator reads phaseMode_ only inside setType(), to decide whether a type switch resets the oscillator. RuinaeVoice::noteOn resets the filter, distortion and DC blocker of an idle voice but never the oscillators or their phase.

**Consequence.** A knob on the main page of both oscillators, shown as a percentage and described in MANUAL.md as 'Starting phase of the oscillator waveform on each note' (0-360 degrees), never changes the sound. Every note starts wherever the free-running oscillator happens to be, so bass and pluck attacks differ from note to note. Eight presets author it for a repeatable attack: Sub Bass, Reese, Sync Fist, Vocal Bass, Gut String, Echo Bass, Auto Wah, Massive.

**Evidence.** selectable_oscillator.h:163 `if (phaseMode_ == PhaseMode::Reset && type != OscType::SpectralFreeze) { active_->reset(); }` is the only reader of phaseMode_. Audibility probe, polyphony 1, repeated notes, values 0 to 1: ids 104 and 204 bit-identical at every value.

**Suggested fix.** Needs a user ruling first, because every preset's attack changes: (A, matches the manual) Phase is the start phase, or (B) keep free-running oscillators and remove the knob from the editor and manual. For A: add `virtual void setStartPhase(double cycles) noexcept {}` to OscillatorSlot (dsp/include/krate/dsp/systems/oscillator_slot.h); implement it in OscillatorAdapter (oscillator_adapters.h) for the types that have resetPhase(double) (PolyBlepOscillator and WavetableOscillator do; check Phase Distortion, Sync and Additive), a no-op for noise, chaos, particle, formant and spectral freeze; forward it from SelectableOscillator. In RuinaeVoice store oscAStartPhase_ / oscBStartPhase_ (0..1, replacing setOscAPhaseMode / setOscBPhaseMode through ruinae_engine.h and processor_params.cpp:575-585) and apply them in noteOn inside the existing `if (!isActive())` block only, so a sounding voice never clicks. Keep setType's reset as the fixed behaviour. Show 0-360 degrees in osc_params.h:586-591. States saved before the change need a ruling too: a version gate that keeps them free-running.

**Failing test.** TEST_CASE("OSC Phase sets the start phase of a note", "[ruinae-voice][osc-params]") in plugins/ruinae/tests/unit/vst/voice_osc_param_test.cpp: one RuinaeVoice, OSC A PolyBLEP sine, mix fully A, filter open, amp attack at its minimum. Play a note, release it, process until the voice is idle, play the same note again: with Phase 0 REQUIRE the first 256 samples of both notes to agree within 1e-4. Then set Phase 0.25 and REQUIRE the first 256 samples to differ from the Phase 0 render by more than 0.1 at some sample. Both fail today.

**Verification.** Round 1, confirmed: processor_params.cpp:575-576 and 584-585 reduce ids 104 / 204 to PhaseMode at a 0.5 threshold, and the only reader of phaseMode_ is SelectableOscillator::setType (selectable_oscillator.h:163), after its same-type early return; RuinaeVoice::noteOn resets filter, distortion, DC blocker and morph of an idle voice (ruinae_voice.h:279-290) but not oscA_ / oscB_, whose only reset is the full voice reset (229-230). So the value never sets a note's start phase: a never-used or hard-stolen voice starts at phase 0 and a reused voice continues from the phase where it stopped rendering. The finding overstates one point: the knob does choose between reset and keep when the oscillator type is switched, which is what the old 041 spec FR-005 describes, but the editor knob (editor.uidesc:3832, 3927), the percent display (osc_params.h:586-591) and MANUAL.md:93 (0-360 degrees, on each note) present a start phase. The probe context is polyphony 1 with repeated notes (audit2_audibility.cpp.txt:613-621) and its results are bit-identical at 0, 0.25, 0.5, 0.75 and 1 for both ids (audit2_audibility-results.txt:301, 336). I found no ruling that makes this intended: R8 / BR-246 in the block-rate audit only fixed when a reused voice stops, and the generator authors phase for repeatable attacks (e.g. ruinae_preset_generator.cpp:2717, 5754, 5907, 6216); the audible loss is attack consistency only, but it is a dead main-page knob on both oscillators.

#### RUI-023 — Particle oscillator: Spawn Mode Burst is silent, nothing ever triggers a burst

**Severity:** high | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/particle_oscillator.h:491-495`

**Problem.** In Burst mode handleSpawn() returns at once and particles appear only through triggerBurst(). No code outside the DSP unit tests calls triggerBurst(): the oscillator adapter, the voice and the engine have no path to it on note-on.

**Consequence.** Choosing Burst in the editor menu of either oscillator mutes that oscillator. Two factory presets ship with it: Swarm Sub (Bass), whose main OSC A particle layer is missing so only the sine sub plays, and Granular Fog (Textures), whose OSC B layer is missing.

**Evidence.** particle_oscillator.h: `if (spawnMode_ == SpawnMode::Burst) { return; }` and `Burst = 2 ///< Manual trigger only via triggerBurst()`; grep for triggerBurst in dsp/include and plugins finds only the definition. Measured: id 131 and id 231 at 0 / 0.5 / 1.0 give -7.7 / -8.1 / -200 dB RMS. Generator: tools/ruinae_preset_generator.cpp:6043 (Swarm Sub, `s.oscA.particleSpawnMode = 2; // Burst`) and :3154 (Granular Fog, OSC B).

**Suggested fix.** Trigger one burst per note: add `virtual void noteOn() noexcept {}` to OscillatorSlot (dsp/include/krate/dsp/systems/oscillator_slot.h), override it in OscillatorAdapter (oscillator_adapters.h) for ParticleOscillator with osc_.triggerBurst() (a no-op in the other spawn modes), forward it from SelectableOscillator to active_, and call oscA_ / oscB_.noteOn() in RuinaeVoice::noteOn (plugins/ruinae/src/engine/ruinae_voice.h) after updateOscFrequencies(). One burst lasts one particle lifetime, so a held note then falls silent; a repeating burst (spawn `density` particles together every lifetime, counted down in handleSpawn with the interval the lifetime gives) matches the presets' comment 'rhythmic grain clusters' better. Ask the user which; the repeating form needs only handleSpawn plus a reset of its counter at note-on. All particles of a burst start in phase with their envelope, so check the peak level. PRESET-IMPACT: Swarm Sub and Granular Fog gain a layer and need a level check.

**Failing test.** TEST_CASE("Particle Burst mode sounds on every note", "[ruinae-voice][particle]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: RuinaeVoice with OSC A = Particle, ParticleSpawnMode = Burst (2), density 16, lifetime 100 ms, mix fully A, filter open; noteOn(220, 1), render 100 ms and REQUIRE RMS > 1e-3; release, process until idle, noteOn again and REQUIRE the same. Today both renders are silent.

**Verification.** Round 1, confirmed: ParticleOscillator::handleSpawn returns at once in Burst mode (dsp/include/krate/dsp/processors/particle_oscillator.h:492-495), and the only other caller of spawnParticle is triggerBurst (:285-294), which a repo-wide grep finds called only in dsp/tests/unit/processors/particle_oscillator_test.cpp. OscillatorAdapter forwards only setSpawnMode for the parameter (dsp/include/krate/dsp/systems/oscillator_adapters.h:351-352), and the value reaches it through processor_params.cpp:66 from a menu that offers Burst (plugins/ruinae/src/parameters/dropdown_mappings.h:550-555), so the oscillator has no particles and outputs zero. The stored probe agrees: audit2_audibility-params.csv rows 131 and 231 read -7.7 / -8.1 / -200 dB for Regular / Random / Burst. The generator sets Burst in Swarm Sub OSC A (tools/ruinae_preset_generator.cpp:6043) and Granular Fog OSC B (:3154), and also in a third preset the finding omits, Particle Storm OSC A (:8744), so three factory presets lose a layer although their other oscillator still sounds. The archived spec 028 (FR-008a) makes the explicit trigger a deliberate DSP API, but no ruling in specs/ruinae-audit/fix-plan.md accepts a plugin that never calls it.

### Medium

#### RUI-004 — Tempo-synced arp with Swing and Retrigger Beat loses or misplaces the downbeat in about 1 bar of 11 (R-066 / R-068 incomplete)

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1262-1302`

**Problem.** At a transport start or loop restartStepClock() puts edge 0 on the current sample with no fraction. With swing, syncSwingPair keeps that clock when it is within 2 samples of the host grid, so its edges stay a fraction of a sample off for ever. detectBarBoundary rounds the bar line from the host ppq. The two then often round to neighbouring samples. Bar line one sample BEFORE the step: the BarBoundary branch re-lengthens the ending short step to the long half and sets swingStepCounter_ = 1, and the next host sync moves the clock past the downbeat. Bar line one sample AFTER the step: the downbeat plays the old lane step and the reset comes after it. Without swing syncToPpq re-anchors after a restart and the two agree.

**Consequence.** With Swing above 0 and Retrigger = Beat the first step of a bar is missing, or the pattern runs one step late for the whole bar. Gradus syncs the same core the same way, so it is affected and its event timing changes by up to 1 sample with the fix.

**Evidence.** `if (clockNextEven == gridNextEven && apart <= kDrift) return;  // the same onset next` and `if (sampleCounter_ + gridNext <= kDrift) return;`. Measured at 70..180 BPM, play start on bar 1..8 rounded to the sample, 31 bars each: swing 0: 0 of 888 starts affected; swing 20 and 50: 656 of 888 starts at 44.1 kHz (2298 of 27528 bars) and 758 of 888 at 48 kHz (2759 bars). 128 BPM, swing 50, start at bar 1: no step at all at ppq 8.0 (the steps go 7.875 -> 8.375). 130 BPM: ppq 8.0 plays lane step 16 (v42) and step 0 comes at 8.375.

**Suggested fix.** arpeggiator_core.h: add `bool clockOnGrid_ = false;`, set false in reset() and restartStepClock(). In syncSwingPair: (1) the same-onset test returns only when `apart == 0 || clockOnGrid_` (set clockOnGrid_ = true before returning); otherwise fall through and adopt the grid. (2) the branch `sampleCounter_ + gridNext <= kDrift`: when `gridNext == 0 && !clockOnGrid_` do `stepClock_ = grid; stepEdgeFired_ = true; clockOnGrid_ = true;` before the return. (3) set clockOnGrid_ = true where the grid is adopted. Tried on a scratch copy of the core: all 888 starts at both rates and every swing give 0 lost downbeats. One case is left: 128 BPM at 44.1 kHz (a bar is exactly 82687.5 samples) started at ppq 3.99999 still loses 99 of 198 bars, because the summed swing halves break the .5 tie differently from llround(k x bar). Close it by re-anchoring the clock on the host grid's pair edge whenever a pair starts on a host-synced call.

**Failing test.** TEST_CASE("ArpeggiatorCore: RetriggerBeat_WithSwing_PlaysStepZeroOnEveryBarLine", "[processors][arpeggiator_core][swing][retrigger]") in dsp/tests/unit/processors/arpeggiator_core_step_clock_test.cpp: tempo sync 1/16, Retrigger Beat, velocity lane length 5 with step 0 = 1.0 and the rest 0.3, key 60 velocity 100, 256-sample calls, each with syncToMusicalPosition(ppq). For bpm in {95, 110, 128, 130}, swing in {20, 50}, start bar k in 1..8 with ppq0 = round(4 k spb) / spb and spb = 60 / bpm x 44100: run 32 bars. Assert exactly one NoteOn with velocity 100 within 1 sample of every bar line. Red today: 130 BPM, swing 50, k = 1 misses 12 of 31.

**Verification.** Round 1, confirmed: restartStepClock (arpeggiator_core.h:1234) puts edge 0 on the integer sample, and syncSwingPair returns early at :1286 / :1289 without adopting the host grid's fraction, while detectBarBoundary (:1308) rounds the bar from ppq 0; when the bar falls one sample before the step, arpeggiator_core.cpp:337-350 re-lengthens the ending step and sets swingStepCounter_ = 1, which swallows the downbeat. Ruinae reaches this path on every host-synced slice (processor_midi.cpp:151), and nothing guards it. My own driver on the unmodified core reproduced the numbers at 64- and 256-sample calls: 70-180 BPM, starts on ppq 4-32, swing 20 and 50 give 656/888 starts and 2298/27528 bars bad at 44.1 kHz (309 with no step, 1989 with the wrong lane step) and 758/888 and 2759 at 48 kHz; swing 0 with sample-rounded ppq gives 0. 128 BPM skips ppq 8.0 (7.875 to 8.375) and 130 BPM plays the old lane step there, as claimed. Medium, not high: it needs Retrigger Beat plus swing (the two generator presets that set arp.retrigger = 2 are at lines 572 and 1435 of tools/ruinae_preset_generator.cpp; the first has swing 0 and no swing is set in the part of the second I read), a key held from the play edge, a start away from ppq 0 (0 of 3441 bars bad from ppq 0) and a tempo with a fractional bar length (90, 100, 120 and 125 BPM are clean; 110, 124, 130 and 174 lose 6-13 % of downbeats). The transport-loop case uses the same restart but I did not measure it.

#### RUI-007 — Re-targeting or removing a mod route to an arp destination leaves the running arp at the old modulated value

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** changed-parameters | **At:** `plugins/ruinae/src/processor/processor_params.cpp:800-806`

**Problem.** arpModRouted_ is computed only from the new route destinations. When the last arp route is re-targeted or removed, onParamsDelivered calls applyArpModOffsets while ModulationEngine::modOffsets_ still holds the old offset (setRouting does not clear it; it is recomputed only when the engine renders), and because arpModRouted_ is now false onControlTick (processor_midi.cpp:78) never re-applies the zero offset.

**Consequence.** With the arp running, its rate, gate, octave range, swing or spice stays at the modulated value after the route is gone, until some unrelated parameter is changed.

**Evidence.** processor_params.cpp: `arpRouted = arpRouted || (dst >= RuinaeModDest::ArpRate && dst <= RuinaeModDest::ArpSpice); ... arpModRouted_ = arpRouted;` processor_midi.cpp:78: `if (callArpOpMode_ != kArpOff && arpModRouted_) { applyArpModOffsets(); }` modulation_engine.h setRouting writes routings_ and smoothers only; getModulationOffset returns modOffsets_[destParamId].

**Suggested fix.** plugins/ruinae/src/processor/processor_params.cpp, Processor::applyModRoutingParams: keep the controller-tick re-apply on while any arp offset is still non-zero, e.g. `arpModRouted_ = arpRouted || engine_.getGlobalModOffset(RuinaeModDest::ArpRate) != 0.0f || ...ArpGateLength... || ...ArpOctaveRange... || ...ArpSwing... || ...ArpSpice... != 0.0f;`. onControlTick then applies the zero offsets after the engine's next modulation cell.

**Failing test.** TEST_CASE("Removing an arp rate route returns the running arp to its base rate", "[arp_mod]") in plugins/ruinae/tests/unit/processor/arp_mod_integration_test.cpp: free-rate arp at 4 Hz, Macro 1 = 1 routed to ArpRate (global dest index 10) amount +1; process until notes run at 6 Hz; change slot 0 destination to Global Filter Cutoff (index 0) and send no other parameter; after a settling block, assert the note-on spacing is sampleRate / 4 (within one 64-sample tick).

**Also reported as.** changed-process: Moving a mod-matrix slot away from an arp destination leaves the arp on the last modulation offset. The arp reads its modulation offsets in onParamsDelivered and, only while arpModRouted_ is true, at every controller tick. When a slot's destination changes from an arp destination to another one and no other slot targets the arp, applyModRoutingParams sets arpModRouted_ = false at once. applyArpModOffsets in the same onParamsDelivered still reads the offset the engine computed in its last cell, because setRouting does not touch modOffsets_; the engine zeroes it only in the next cell, and by then no tick reads it any more. Before the change the offsets were read on every block, so this healed by itself. Fix proposed there: processor_params.cpp, applyModRoutingParams: when arpModRouted_ goes from true to false, set a new member arpModSettle_ = true. wantsControlTick() and onControlTick() (processor.h, processor_midi.cpp) treat arpModSettle_ like arpModRouted_. onControlTick clears it after an applyArpModOffsets that ran once the engine has advanced a full cell since the change: a delivery can sit on a tick itself, so skip the tick at the position of the change, or count two ticks.

**Verification.** Round 1, confirmed: Traced in the source, not run. applyModRoutingParams sets arpModRouted_ = false from the new destinations (processor_params.cpp:783-806), then the same onParamsDelivered calls applyArpModOffsets (processor_params.cpp:473), which reads modOffsets_; setRouting (modulation_engine.h:441) leaves that array alone and only evaluateRoutings in the next rendered cell zeroes it. After that onControlTick and wantsControlTick are gated off (processor_midi.cpp:78, processor.h:316), and block_slicer.h:327 calls onParamsDelivered only on a delivery or a push request, so the stale offset stays on the arp. Both editor actions reach it: re-targeting sends the destination, and removing a route shifts the slots and pushes the empty slot's default destination 0 (mod_matrix_grid.h:198, controller_mod_matrix.cpp:233-275). At full offset the free rate stays up to 1.5x or 0.5x, gate +/-100 points, octave range up to +3, swing +/-50 points, spice +/-1. Medium, not high: it needs a live edit of the last arp route, any later parameter delivery (a knob, automation, a removal burst split over two blocks) heals it, bypass, amount 0 or source None alone keep the destination and so the tick, and a full preset load clears the offsets through engine_.reset (processor.cpp:209).

#### RUI-009 — Two arp Slide steps in one engine slice are routed as one chord batch and the first note hangs (R-113 / R-028 incomplete)

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** changed-process | **At:** `plugins/ruinae/src/processor/processor.cpp:250-257`

**Problem.** routeArpSlideBatch defines a Slide step as the run of neighbouring legato NoteOns in arpEvents_, without looking at sampleOffset. Between two consecutive Slide steps the core emits nothing (it suppresses the gate NoteOffs), so when both steps fall into one arpCore_.processBlock call they are neighbours and count as one batch, although their samples differ. The fix text of T1.8 asked for legato NoteOns with the SAME sampleOffset; the code never checks it. Slices go up to kMaxSliceSamples = 2048 samples, and the step is shorter than that at 1/64 (1378 samples at 120 BPM, 44.1 kHz), 1/64T (919) and the free rate above about 21.5 Hz.

**Consequence.** The second Slide note is sent with legatoContinues = true, so the engine may not take the voice of the first: it starts a fresh voice instead of gliding. The first note stays in slideBatchNotes_, so it is not released at the second. The core tracks only the second note, so no later NoteOff of its own comes for the first: it sounds on, also after all keys are released, on the engine and on the MIDI output, until a later Slide batch, a mode change or a preset load clears it. A 64-sample host block plays the same pattern correctly, so the result depends on the host buffer.

**Evidence.** processor.cpp:252-257: isSlide(k) returns arpEvents_[k].type == NoteOn && arpEvents_[k].legato; const bool first = index == 0 || !isSlide(index - 1); const bool last = index + 1 >= count || !isSlide(index + 1); line 267: engine_.noteOn(evt.note, evt.velocity, true, !first); the release loop skips 'if (slideBatchNotes_[p]) continue'. arpeggiator_core.cpp: if (isSlide) { cancelPendingNoteOffsForCurrentNotes(); // Do NOT emit noteOffs ... currentArpNotes_[0] = result.notes[0]; currentArpNoteCount_ = 1; }. ruinae_engine.h dispatchPolyLegatoNoteOn: batch = continuesBatch ? legatoBatchSerial_ : legatoSerial_ and a voice with legatoStamp_[i] == batch is skipped.

**Suggested fix.** plugins/ruinae/src/processor/processor.cpp, Processor::routeArpSlideBatch: make a neighbour part of the batch only at the same sample: const auto inBatch = [&](size_t k) { return arpEvents_[k].type == Krate::DSP::ArpEvent::Type::NoteOn && arpEvents_[k].legato && arpEvents_[k].sampleOffset == arpEvents_[index].sampleOffset; }; first = index == 0 || !inBatch(index - 1); last = index + 1 >= count || !inBatch(index + 1). All notes of one chord step share one sample in Ruinae: humanize moves the whole step and nothing in plugins/ruinae/src or plugins/shared/src calls setStrumTime. Correct the strum comment there and the batch text in processor.h.

**Failing test.** TEST_CASE("ArpMidiOut_TwoSlidesInOneBlock_NoHangingNote", "[arp][integration][stuck-notes]") in plugins/ruinae/tests/unit/processor/arp_integration_test.cpp: 44.1 kHz, operating mode MIDI, MIDI Out on, tempo sync off, free rate 50 Hz (882 samples per step), modifier lane length 3 = Active, Active|Slide, Active|Slide, keys 60 64 67 held for 2 s, then released, then 1 s more. Render with 2048-sample and with 64-sample blocks. Assert that the lists of MIDI output events (type, pitch, absolute sample) are equal, that every pitch has as many NoteOffs as NoteOns after the release, and that no engine voice is active at the end.

**Verification.** Round 1, confirmed: Traced in the source, not run. processor.cpp:252-257 forms the batch from neighbouring legato NoteOns only and never compares sampleOffset, although T1.8 in specs/ruinae-audit/fix-plan.md asked for 'the same sampleOffset'; between two consecutive Slide steps the core emits nothing (arpeggiator_core.cpp:1131 suppresses the gate, 1224-1262 sends only the legato NoteOn and tracks only the new note), and renderArpSlice (processor_midi.cpp:163-172) passes all events of a slice of up to 2048 samples as one list. The second note is therefore sent with continuesBatch = true, dispatchPolyLegatoNoteOn (ruinae_engine.h:1861-1868) skips the voice stamped by the first and starts a fresh one, and the release loop at processor.cpp:291-301 keeps the first pitch, which the core no longer tracks, so neither a later step nor the key release (arpeggiator_core.cpp:146-152) ends it on the engine or the MIDI output; only a later Slide batch or a flush does. Nothing guards it: the slicer cuts only at events, steps, pending curves and the 2048 cap (block_slicer.h:349-378), plus 64-sample ticks when an arp modulation route is active. Medium instead of high, because it needs consecutive Slide steps and two steps in one slice: at 44.1 kHz the free rate stops at 50 Hz (882 samples) and 1/64T at 120 BPM is 919 samples, so host buffers of 512 or less are safe except at extreme synced tempos or rate modulation, and the 1/16 to 1/32 rates are safe at 120 BPM even at 2048.

#### RUI-010 — The first cell of every note runs with the previous note's Distortion Drive and Gate Depth modulation: a soft note after a hard one starts with a loud burst

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:495-530`

**Problem.** processBlock takes heldDriveOffset_, heldGateDepthOffset_ and the heldSpectral* offsets from modRouter_.getOffset() at the grid tick, before the per-sample loop computes the router for the new note. Only the two OSC pitch offsets are guarded by routerRanSinceNoteOn_. noteOn() clears neither the held values nor the router's offsets_, and a note that starts between ticks keeps the held values of an even older tick. So up to 64 samples (32 in Mono) of a new note use the offsets the voice ended its last note with; on a voice's very first note they are 0 and the modulation is missing. Before the block-rate work the drive and depth were read after the loop of the same call, so this is a regression.

**Consequence.** With a Velocity -> Distortion Drive voice route, a soft note that lands on a voice whose last note was hard is driven at the hard note's drive for 1.5 ms and enters the tape stage's state, which rings on for several cells: an audible crack at the attack. Key Track, Voice LFO and Aftertouch routes to Drive and Gate Depth, and routes to OSC Level, Morph and Tilt in Spectral Morph mode, have the same wrong first cell.

**Evidence.** ruinae_voice.h:501 `heldDriveOffset_ = modRouter_.getOffset(VoiceModDest::DistortionDrive) * ...` runs under `if (atTick)` with no routerRanSinceNoteOn_ test, and :751 applies it to the note's first samples. Measured with RuinaeVoice at 44.1 kHz, TapeSaturator, base drive 0, route Velocity -> DistortionDrive amount 1, scale 1, amp velocity amount 0, amp attack 10 ms: a note at velocity 0.1 has RMS 0.0128 / 0.0291 / 0.0386 in its first three 64-sample cells when the previous note on the voice was also 0.1, and 0.9997 / 1.1660 / 0.5531 when the previous note was 1.0 (the voice was idle in between). That is 38 dB too loud in the first cell.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_voice.h. (1) Move the code that fills heldGateValue_, heldDriveOffset_, heldGateDepthOffset_, heldSpectralOscALevel_, heldSpectralOscBLevel_, heldSpectralMorphOffset_ and heldSpectralTiltOffset_ at the tick into a private `void takeHeldOffsets() noexcept` and call it there, unchanged. (2) At the very end of noteOn(), after `(*tranceGate_).reset();`, compute the router once for the new note and take the values: `const float keyTrack = noteFrequency_ > 0.0f ? (frequencyToMidiNote(noteFrequency_) - 60.0f) / 60.0f : 0.0f; modRouter_.computeOffsets(ampEnv_.getOutput(), filterEnv_.getOutput(), modEnv_.getOutput(), 0.0f, getGateValue(), velocity_, keyTrack, aftertouch_); takeHeldOffsets();`. This covers a note that starts at a tick (the tick reads the same fresh offsets_) and one that starts between ticks. Leave routerRanSinceNoteOn_ and the OSC pitch rule as they are. computeOffsets advances the route smoothers by one sample at the note-on's absolute sample, so it stays independent of the host block size. Compare the block-rate reference fingerprint before and after; only presets with voice routes to these destinations may change.

**Failing test.** TEST_CASE("RuinaeVoice: a note's first cell uses its own drive modulation, not the previous note's", "[ruinae-voice][modulation]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: prepare(44100, 512), filter cutoff 20000, TapeSaturator, drive 0, setModRoute(0, Velocity -> DistortionDrive, amount 1), setModRouteScale(DistortionDrive, 1), setAmpVelocityAmount(0), amp attack 10 ms, amp release 5 ms. Render note A (velocity 0.1 in voice 1, 1.0 in voice 2) for 50 blocks of 64, noteOff, 200 blocks, then noteOn(440, 0.1) and three blocks of 64. CHECK that the RMS of each of the three blocks in voice 2 is within 3 dB of voice 1 (today 0.9997 against 0.0128 in the first). Repeat with the second noteOn placed between ticks (a 64-sample cell split 20 + 44 with processBlock(out, n, phase, 64)).

**Verification.** Round 1, confirmed: Traced and reproduced: at a tick ruinae_voice.h:501-518 takes the drive, gate-depth and spectral offsets with no routerRanSinceNoteOn_ test (only OSC pitch has it, :484), noteOn (:266-397) clears neither them nor the router, and :750 applies the old drive to the new note; T3.17 rules a one-interval lag, not values of another note. My RuinaeVoice probe gives the finding's numbers (0.9997 against 0.0128 RMS in the first cell, Tape, drive 0, amount 1), and 0.826 against 0.0115 for a note that starts mid-cell. Medium, not high: the burst needs Tape Saturator with a strong route; with drive, mix, route amount and attack as in the factory preset Stab Machine (ruinae_preset_generator.cpp:1935-1954) a velocity 0.3 or 0.5 note after a velocity 1.0 note is 8.6 or 6.5 dB too loud for about 3 ms, while the Chaos, Wavefolder and Granular types, at drive 0.3 and amount 0.5, showed no burst (Wavefolder's first cell is 8.5 dB too quiet). The suggested fix is incomplete: noteOn resets the distortion first (:281), and TapeSaturator::reset snaps its 5 ms drive smoother to the previous note's drive (tape_saturator.h:186), so with the drive part of the fix in a scratch copy the first cell still reads 0.405 against 0.0128 (30 dB) and the proposed 3 dB test stays red; the new drive must also be set before that reset or snap.

#### RUI-012 — Self-Oscillating filter sounds up to 70 cents sharp at every resonance below maximum

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/processors/self_oscillating_filter.h:689-694`

**Problem.** The cutoff is raised by a fixed 4.16 % (70.5 cents), which is the flattening of the ladder at feedback k = 5 only. The flattening depends on k: none at the oscillation threshold k = 4, 28 cents at k = 4.3, 70 cents at k = 5. The Resonance knob moves k from 3.6 to 5, so the correction is only right at the end of the knob.

**Consequence.** The ringing tone is out of tune with the other oscillator and with the note, and its pitch falls by up to 68 cents while Resonance is turned up. A factory preset with cutoff 440 Hz, key tracking 1 and resonance 18 (tools/ruinae_preset_generator.cpp:5320) rings about 54 cents sharp; the presets at resonance 20 and 25 about 42 and 17 cents sharp.

**Evidence.** Code: `constexpr float compensation = 1.0416f; float compensatedFreq = targetOscFreq * compensation;`. Measured on SelfOscillatingFilter at 48 kHz, no input, pitch error at 440 Hz for normalized resonance 0.93 / 0.94 / 0.95 / 0.97 / 1.0: +68.4 / +54.5 / +42.4 / +22.3 / +0.1 cents, the same within 5 cents from 110 Hz to 7 kHz. Ruinae's remapResonanceForSelfOsc maps Q 10..30 to 0.9..1.0, so these are Q 16, 18, 20, 24, 30. LadderFilter alone, 1000 Hz: k = 4.0 gives -0.2 cents.

**Suggested fix.** dsp/include/krate/dsp/processors/self_oscillating_filter.h: make the compensation depend on k. Add a member pitchCompensation_, computed in prepare() and setResonance() from k = mapResonanceToFilter(resonance_): d = max(0, k - 4); cents = 105.5 * d - 35 * d * d; pitchCompensation_ = 2^(cents / 1200). Use it in calculateCompensatedCutoff() instead of 1.0416f. This fits the measured offsets within about 1 cent (k 4.16: 16, 4.3: 28.3, 4.58: 48.5, 5.0: 70.5 cents) and leaves the cutoff uncorrected below the oscillation threshold. Update the comment above the function. Self-Osc presets below full resonance move down in pitch: tell the user.

**Failing test.** TEST_CASE("SelfOscillatingFilter is in tune at every oscillating resonance", "[processors][self-osc]") in dsp/tests/unit/processors/self_oscillating_filter_tests.cpp: 44.1 and 96 kHz, external input 0, setFrequency 110, 440, 1760 Hz, setResonance 0.94, 0.95, 0.97, 1.0, reset, run 3 s, measure the pitch from interpolated zero crossings of the last second. REQUIRE abs(error) <= 5 cents. Today it reads +54, +42, +22, 0 cents.

**Sources.** Tim Stilson and Julius O. Smith, Analyzing the Moog VCF with Considerations for Digital Implementation, ICMC 1996 (https://ccrma.stanford.edu/~stilti/papers/moogvcf.pdf), section on the Moog VCF, eq. (1): at feedback k = 4 the poles reach the imaginary axis at the corner frequency, so the oscillation pitch is the cutoff. The amount of flattening above k = 4 is my own measurement, not from the paper.

**Verification.** Round 1, confirmed: self_oscillating_filter.h:689-694 multiplies every target frequency by 1.0416, and its own comment says the value was derived for k = 5.0 only, while mapResonanceToFilter (711-727) runs k from 3.6 to 5; the voice reaches it through setCutoffModulated (ruinae_voice.h:1777) and remapResonanceForSelfOsc (1817, 2097-2107), and nothing corrects it later. My own probe of SelfOscillatingFilter at 160 / 440 / 800 Hz, 44.1 and 96 kHz, no input, reads about +68 to +72 cents at Q 16, +54.5 at Q 18, +42.5 at Q 20, +18 at Q 25 and 0 at Q 30; white-noise input at external mix 0.4 leaves it at +53 to +62, +44 to +47 and +18 to +21 cents for Q 18, 20 and 25. The repository probe agrees through the full plugin (audit2_accuracy-B_selfosc_env.csv: +54.2 cents at 440 Hz, resonance 0.60; 0.06 at 1.00), and its key-track rows that read 0 cents do not contradict it. No ruling in specs/ruinae-audit/fix-plan.md covers the pitch, and the R-008 / R-020 / R-091 fix (T1.17) is about keeping the oscillation alive. Medium, not high: it affects one of 13 filter types, below full resonance only, and the user sets the cutoff freely; of the three factory presets that use the type (tools/ruinae_preset_generator.cpp:5320, 6724, 8130) only Self Osc Ping (440 Hz, full key tracking, Q 18) is tuned to a semitone, and it rings a quarter tone sharp. Title nuance: below about Q 15.7 (k = 4) there is no sustained tone, so the error applies to the ringing range Q 16 to 30.

#### RUI-015 — Wavefolder distortion runs at the host rate with no oversampling or antiderivative antialiasing

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:2032-2034`

**Problem.** The voice calls the Wavefolder primitive directly with a fold amount up to 10. The primitive states that it does no antialiasing and that the processor layer handles it ('No internal oversampling: Handled by processor layer'), but nothing in the voice does. The Triangle and Sine folders create harmonics far above Nyquist that fold back.

**Consequence.** Inharmonic tones below and between the harmonics with any bright oscillator. PolyBLEP saw at C6 (1046 Hz), 44.1 kHz: Triangle drive 0.5 has aliasing 13.4 dB below the signal, with a line at -26 dBc below the fundamental; Triangle drive 1 -12.7 dB and -30.5 dBc; Sine drive 0.5 -14.1 dB and -29.7 dBc. At C4 it is still about -19 dB in total. A sine input into Triangle at drive 1, C6, gives a line at -20.8 dBc at 894 Hz. 17 places in the preset generator select the Wavefolder.

**Evidence.** 'case RuinaeDistortionType::Wavefolder: distWavefolder_.processBlock(buffer, numSamples);' and 'distWavefolder_.setFoldAmount(drive * 10.0f);' (line 1997). First-order ADAA measured on the same saw at C6: Triangle fold 5 -13.4 to -23.1 dB total and -26.2 to -53.7 dBc below f0; Triangle fold 10 -30.5 to -40.9 dBc; Sine fold 5 -14.1 to -22.0 dB and -29.7 to -42.1 dBc; harmonics 1 to 3 change by less than 1 dB at fold 5.

**Suggested fix.** ruinae_voice.h: give the voice's Wavefolder path first-order ADAA with its own state x1 (previous input), set to 0 in resetActiveDistortion(). For each sample y = (F1(x) - F1(x1)) / (x - x1), and y = f((x + x1) / 2) when |x - x1| < 1e-5; compute F1 in double. Sine, gain g >= 0.001: F1(x) = -cos(g x) / g. Triangle, threshold t = 1/g, p = fmod(|x| + t, 4t): F1 = 0.5*(p - t)^2 for p < 2t, otherwise t^2 - 0.5*(3t - p)^2. Keep Lockhart and fold amount < 0.001 on the present path. Evaluate F1(x1) with the current fold amount, because the drive can move per block. First-order ADAA delays the wet signal by half a sample; at a Mix between 0 and 1 that is at most a 2.4 dB dip at 20 kHz against the dry signal, so delay the dry by the same two-point average or accept it. Put the function next to WavefoldMath so that the shared Wavefolder, which other plugins use, does not change.

**Failing test.** TEST_CASE("RuinaeVoice: Wavefolder aliasing is suppressed", "[ruinae-voice][distortion][aliasing]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp (place it beside the existing voice distortion tests): Osc A PolyBLEP saw at f0 = 1555 * 44100 / 65536 (1046.4 Hz), filter open, distortion Wavefolder, drive 0.5, mix 1, fold type Triangle and Sine, sustained note; 65536-point Blackman-Harris FFT after the attack; REQUIRE the strongest bin between 30 Hz and f0 - 7 bins to be <= -38 dBc (today -26 dBc Triangle, -30 dBc Sine; ADAA1 measured -54 and -42 dBc).

**Sources.** J. Chowdhury, 'Practical Considerations for Antiderivative Anti-Aliasing' (notebook, not peer-reviewed, read): first-order formula y[n] = (F1(x[n]) - F1(x[n-1])) / (x[n] - x[n-1]) and the midpoint fallback below a tolerance; J. Parker, V. Zavalishin, E. Le Bivic, 'Reducing the aliasing of nonlinear waveshaping using continuous-time convolution', DAFx-16, 2016, and S. Bilbao, F. Esqueda, J. Parker, V. Valimaki, 'Antiderivative antialiasing for memoryless nonlinearities', IEEE Signal Processing Letters, 2017: named by that notebook, known only through it

**Verification.** Round 1, confirmed: The used path folds at the host rate: plugins/ruinae/src/engine/ruinae_voice.h:1997 sets fold = drive * 10 and :2033 calls Wavefolder::processBlock, a memoryless per-sample map (dsp/include/krate/dsp/primitives/wavefolder.h:217-222) that leaves oversampling to the processor layer (:81, specs/DST-ROADMAP.md:18-21); nothing in Step 5 (ruinae_voice.h:757-792) does it, and neither the rulings table nor the R-list covers it. An own probe with the real PolyBlepOscillator and Wavefolder headers reproduces the numbers at C6, 44.1 kHz, without a filter: saw into Triangle drive 0.5 -13.4 dB total and -26.2 dB below f0, Triangle drive 1 -12.7 / -30.5, Sine drive 0.5 -14.1 / -29.7, sine into Triangle drive 1 -20.8 at 894 Hz (raw saw: -42.1 total); these lines are relative to the strongest partial, not the fundamental as 'dBc' suggests. The impact is narrower than claimed: the voice filter sits before the folder, and a saw through a 2-pole low-pass at 1.8 kHz into Sine drive 0.45 (Foldbeast settings) aliases at -89 dB total, at 4 kHz into Sine drive 0.5 at -33 dB total with the worst line below 12 kHz at -58 dB; a sine into the Sine fold at drive 1 is clean (-120 dB). Of the 17 generator places only 2 use Triangle (drive 0.35 and 0.15), 9 use Sine and 6 use Lockhart, which the finding does not measure and which is at -26 dB total and -46 dB below f0 at C6. So it is audible for bright sources with an open filter (the filter default is 20 kHz) from about C5 up, mainly with Triangle, and mostly inaudible in the filtered factory presets I modelled: medium, like the other aliasing findings RUI-046 and RUI-050.

#### RUI-024 — Pitch Follower cannot follow notes below F3 or above B5: it maps them to wrong values or holds the last one

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/pitch_follower_source.h:55`

**Problem.** PitchFollowerSource::prepare uses PitchDetector's default rate-derived window (256 samples at 44.1 kHz), whose lag search covers only 173 to 1000 Hz. The source's own range is Min 20-500 Hz, Max 200-5000 Hz, default 80-2000 Hz, so the bottom octave and the top octave of the default range are never detected. A period outside the search range is either not found (the last value is held) or read as a harmonic or as the octave below.

**Consequence.** A route from Pitch Follower does nothing or jumps to a wrong place for every bass and low-mid note. A held C2 saw (65.4 Hz) drives the route as if about 620 to 680 Hz were played; A2 gives 0 from a fresh start; C6 and above read one octave low. Four factory presets route this source (tools/ruinae_preset_generator.cpp:3090, 3773, 8889, 9559).

**Evidence.** pitch_follower_source.h:55 `detector_.prepare(sampleRate);` and pitch_detector.h: `static constexpr std::size_t kDefaultWindowSize = 256;`, `kMaxFrequency = 1000.0f`, comment `the default 256 samples cannot see a pitch below 173 Hz at 44.1 kHz`. Measured with PitchFollowerSource (default 80-2000 Hz, confidence 0.5, 50 ms, 44.1 kHz; 96 kHz is the same): saw 65.4 Hz expected 0.000, got 0.720-0.741; saw 110 Hz expected 0.099, got 0.000; sine 146.8 Hz expected 0.189, got 0.000; saw 146.8 Hz got 0.257-0.286; 1046.5 Hz expected 0.799, got 0.583 (523.3 Hz detected); 1760 Hz expected 0.960, got 0.745 (880 Hz detected). 220 to 880 Hz is correct.

**Suggested fix.** 1) dsp/include/krate/dsp/primitives/pitch_detector.h, PitchDetector::prepare: add a third parameter `float maxFrequency = kMaxFrequency` and compute minLag_ = sampleRate_ / maxFrequency; all other users keep the default. 2) pitch_follower_source.h, PitchFollowerSource::prepare: call `detector_.prepare(sampleRate, static_cast<std::size_t>(referenceScaledSamples(1024.0, sampleRate)), kMaxMaxHz)` (1024 samples = 23 ms at 44.1 kHz in time at every rate; include krate/dsp/core/rate_reference.h). Measured with a 1024 / 2048 sample window and a 5000 Hz upper limit at 44.1 / 96 kHz: 110 Hz to 2500 Hz, sine and saw, all within 2 Hz with confidence 0.71 or more; 65.4 Hz is right at 44.1 kHz (65.4-66.9 Hz). PitchDetector's default window must stay (the harmonizer and the block-rate audit's 173-1000 Hz reference use it). This changes the sound of the four presets above and of Disrumpo routes that use the source: ask the user for the ruling first, then refresh the affected reference fingerprints.

**Failing test.** TEST_CASE("PitchFollowerSource follows notes across its default range", "[processors][pitch_follower]") in dsp/tests/unit/processors/pitch_follower_source_test.cpp: for 110, 146.83, 220, 440, 1046.5 and 1760 Hz, sine and band-limited saw at amplitude 0.3, at 44.1, 48, 96 and 192 kHz, push 1 s in 64-sample blocks with default settings and CHECK getCurrentValue() == Approx(log2(f / 80) / log2(2000 / 80)).margin(0.02). Today 110, 146.83, 1046.5 and 1760 Hz fail.

**Verification.** Round 1, confirmed: pitch_follower_source.h:55 uses the rate-derived default window, and pitch_detector.h:107-124 then limits the lag search to 1000 Hz at the top and about 173 Hz at the bottom; updateTarget (pitch_follower_source.h:132-140) holds the last value when confidence fails, and the engine feeds the rendered output straight in (ruinae_engine.h:892-897, modulation_engine.h:326). My own probe at 44.1 and 96 kHz (default 80-2000 Hz) agrees on the core: 110 Hz reads 0.000 (expected 0.099), a 146.8 Hz saw 0.25-0.28 (expected 0.189), 1046.5 Hz 0.583 (expected 0.799, 523 Hz detected), 1760 Hz 0.745 (expected 0.960), while 220-880 Hz is right to about 0.007; a naive saw at C2 or A2 played after C5 stays at 0.583 instead of 0.000 / 0.099. The claimed 0.720-0.741 for a 65.4 Hz saw did not reproduce (0.000 from a fresh start with band-limited and naive saws), and that figure would mean about 810-870 Hz, not the 620-680 Hz in the text. No user ruling covers it: specs/block-rate-audit/tasks/T5.30.md chose 173-1000 Hz at every rate only to keep the 44.1 kHz render, which does not match the 80-2000 Hz default range of the source. Medium, not high: it is one optional source, wrong only outside about F3-B5, and from a fresh start the low-note error is at most about 0.1 of the route; the large errors need a preceding higher note or notes above B5.

#### RUI-025 — Chaos (Lorenz) blows up and restarts 20 to 200 times a second from speed 5x, the top quarter of the Rate knob and 1/16 sync at 120 BPM

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/chaos_mod_source.h:251-260`

**Problem.** updateAttractor takes one forward-Euler step of dt = baseDt_ * speed per control tick. For Lorenz (baseDt 0.005) the step is unstable from speed 5 (dt 0.025): the state passes the 10x safe bound, checkAndResetIfDiverged re-seeds it at (1,1,1), and this repeats for ever. Rossler (baseDt 0.01) does the same from about speed 12. The Ruinae knob and the tempo sync both go to 20.

**Consequence.** In the top 23 % of the Chaos Rate knob (normalized 0.77 and up), and with Sync at 1/16 above 75 BPM or 1/8 from 150 BPM, Chaos is no longer a chaotic curve but a hard-stepping loop of blow-up and restart. The offset jumps by more than 1.0 of its +-1 range in one 64-sample cell, which is heard as crackle on cutoff, morph or volume; at speed 20 it is one-sided (0.05 to 0.99).

**Evidence.** chaos_mod_source.h:253 `float dt = baseDt_ * effectiveSpeed;` and checkAndResetIfDiverged `++divergenceResetCount_; resetModelState();`. Measured at 44.1 kHz with getDivergenceResetCount() over 60 s: Lorenz speed 4.0 and 4.9: 0 resets; 5: 1215; 6: 3180; 8: 4863; 10: 6360; 20: 11811. Largest change between ticks 0.295 at speed 4, 1.273 at 5, 1.414 at 10. Range at speed 20: 0.050 to 0.988. Rossler: 0 at 11, 241 at 12, 384 at 15, 607 at 20. Tempo sync 1/16 at 120 BPM (speed 8): 810 resets in 10 s.

**Suggested fix.** chaos_mod_source.h, ChaosModSource::updateAttractor: keep one output per tick but split the Euler step. Add a per-model maxDt_ set in updateModelParams (Lorenz 0.0245f, Rossler 0.1f; the other models unlimited, which keeps them as they are) and run `const int n = std::max(1, static_cast<int>(std::ceil(dt / maxDt_)));` sub-steps of dt / n, with the coupling kick applied once before them. Speeds up to 4.9 (Lorenz) and 10 (Rossler) give n = 1 and stay bit-identical, as ruling T5.29 (a) of specs/block-rate-audit wants for the tick. No factory preset uses a rate above 3.0 or Chaos Sync. Checked with a stand-alone Lorenz in sub-steps of 0.02: speed 8 and 20 stay in -0.80 to 0.82 for 60 s without a restart; Rossler in sub-steps of 0.05 stays in -0.75 to 0.86 at speed 20.

**Failing test.** TEST_CASE("ChaosModSource never restarts within its speed range", "[processors][chaos]") in dsp/tests/unit/processors/chaos_mod_source_test.cpp: for Lorenz and Rossler, speeds 1, 4, 5, 8, 12 and 20, coupling 0, at 44.1 and 96 kHz, run 60 s with processBlock(64) and CHECK getDivergenceResetCount() == 0, minimum < -0.5 and maximum > 0.5; a second SECTION sets tempo sync 1/16 at 120 BPM and checks the same. Today Lorenz fails from speed 5 and Rossler at 12 and 20.

**Verification.** Round 1, confirmed: chaos_mod_source.h:251-260 takes one Euler step of baseDt_ * speed, and checkAndResetIfDiverged re-seeds the state; Ruinae reaches this with speeds up to 20 through chaos_mod_params.h:19-20 (speed 5 is normalized 0.77) and through sync at processor_params.cpp:768-773, with no smaller step or limit in between. My own run of the real header reproduced the numbers (Lorenz 0 resets in 60 s at 4.9, 1215 at 5, 4863 at 8 or at 1/16 and 120 BPM, 11812 at 20; Rossler 0 at 11, 241 at 12, 607 at 20), the same with -ffast-math. Above the limit the output is an exactly repeating loop of 7 to 34 cells of 64 samples (about 20 to 100 Hz) with a mean of up to +0.44 at speed 20, where a sub-stepped Lorenz does not repeat and has a mean of 0. T5.29 of the block-rate audit noted that speed 5 is degenerate but only fixed rate parity, so no ruling makes this intended. The crackle claim is partly overstated: cells already step by 0.86 at speed 4.9, and a correct Lorenz at speed 20 still steps by more than 0.5 about 92 times a second (295 today), so the fix restores the chaotic motion but not smoothness. Medium, because the offset stays bounded, the default rate is 1x, no generator preset goes above 3x, and it needs a Chaos route with the top 23 % of the knob or a fast sync (1/16 from 75 BPM, the default 1/8 from 150 BPM).

#### RUI-027 — Arp Rate modulation in tempo sync, and tempo automation, double or drop single steps (R-049 incomplete)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.h:1243-1253`

**Problem.** Without swing, applyHostSync calls stepClock_.syncToPpq, which re-anchors whenever the step length changes: every 64 samples with a route to Arp Rate, every host block under tempo automation. The new grid is rounded afresh, so an onset the clock fired on the last sample of the previous slice can land on this slice's first sample (stepEdgeFired_ is false by then: it fires again), and an onset due now can land one sample in the past (it is lost). syncSwingPair has guards for both cases, this path has none.

**Consequence.** Two pattern steps on the same or the next sample, or a hole of one step, and the pattern is shifted by one step from there on. Gradus has the same under tempo automation.

**Evidence.** `stepClock_.syncToPpq(clockPpq, quartersPerStep, syncTempoBPM_);` with no guard. Measured on the core, 10 min of 1/16 at 120 BPM, 64-sample slices: rate scale 1 +/- 0.5, 0.5 Hz LFO: 18 doubled steps; 2 Hz: 14 doubled and 5 missing; 1 +/- 0.125, 2 Hz: 8 and 7; no modulation: 0. Tempo ramp 100 -> 160 BPM in 5 min, 64-sample blocks: 6 doubled, 4 missing.

**Suggested fix.** applyHostSync, unswung path: sync a COPY of stepClock_ (`MusicalStepClock grid = stepClock_; grid.syncToPpq(...)`) and, when the arp is not idle and both clocks have a step length, apply the swing path's rules before adopting it. With gridNext = grid.samplesToNextStep(), sinceGrid = gridNext == 0 ? 0 : grid.currentStepSamples() - gridNext, clockNext = samplesUntilNextStep(), kDrift = 2: if clockNext > kDrift and sampleCounter_ + gridNext <= kDrift, the onset was just fired: adopt the grid with stepEdgeFired_ = true when gridNext == 0, else keep the old clock for this call; if gridNext > kDrift and clockNext + sinceGrid <= kDrift, keep the old clock so that the due step fires. Otherwise stepClock_ = grid. Tried on a scratch copy: every unswung case above gives 0 doubled, 0 missing and the expected count. The swung path still shows 3 doubled and 3 missing in 10 min at +/- 0.5 and 0.5 Hz; check it with the same test.

**Failing test.** TEST_CASE("ArpeggiatorCore: SyncedRateModulation_NeverDoublesOrDropsAStep", "[processors][arpeggiator_core][tempo-sync]") in dsp/tests/unit/processors/arpeggiator_core_step_clock_test.cpp: 1/16 at 120 BPM, 44.1 kHz, 64-sample calls with syncToMusicalPosition, setRateScale(1 + 0.5 sin(2 pi 2 t)) before each, 600 s. Assert that no two NoteOns are closer than 100 samples, and that the NoteOn count is within 1 of the scaled ppq x 4.

**Verification.** Round 1, confirmed: The unswung path of applyHostSync calls stepClock_.syncToPpq with none of syncSwingPair's just-fired or just-due guards (arpeggiator_core.h:1243-1253 against 1262-1297), and a changed step length always re-anchors and re-rounds (musical_step_clock.h:88-101), while processor_params.cpp:1387 feeds a modulated rate scale. My own core probe, 10 min of 1/16 at 120 BPM in 64-sample calls, gave 18 doubled and 17 missing steps at 1 +/- 0.5 and 0.5 Hz, 14 and 15 at 2 Hz, 6 and 7 on a 100 to 160 BPM ramp, and 0 and 0 unmodulated. It needs an Arp Rate route or tempo automation, and R-049's fix did not cover it.

#### RUI-028 — Retrigger (Beat or Note) in front of a Tie or Slide step leaves the held note without a NoteOff

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:1126-1131`

**Problem.** A step followed by a Tie or Slide step schedules no gate NoteOff, and a tie cancels it. A bar line (Retrigger Beat) or a new key (Retrigger Note) then calls resetLanes(), which clears tieActive_ and moves the modifier lane to step 0. If step 0 is a plain step, the release of tied notes (`if (tieActive_)`) is skipped and the single-note path keeps other pitches sounding, so the old note has no pending NoteOff at all.

**Consequence.** The note sounds on over the following steps until the arp strikes the same pitch again, a later rest, tie or slide clears it, or all keys are up. It also holds one of the 16 voices. Gradus shares it.

**Evidence.** `bool suppressGateNoteOff = nextStepIsTie || nextStepIsSlide;`, resetLanes(): `tieActive_ = false;`, fireStep: `if (tieActive_) { ... releaseArpNote ...`. Measured at 1/16, 120 BPM, gate 50 %: Retrigger Beat with a Tie on lane step 17: longest note 22050 samples (4 steps; a gate is 2756); Retrigger Note with a Tie on step 5 and a key added mid-step: 38587 samples (7 steps).

**Suggested fix.** arpeggiator_core: add `bool releaseSustainedAtNextStep_`. Set it in noteOn (Retrigger Note) and in the BarBoundary branch, before resetLanes(), when a currentArpNotes_ entry has no pending NoteOff. In fireStep, before the isSlide evaluation, when it is set and the new step is not a Tie or Slide, release every currentArpNotes_ entry that has no pending NoteOff with releaseArpNote, as the tie-chain end does, and clear the flag. Clear it in reset() and emitPanicNoteOffs. Gradus changes too.

**Failing test.** TEST_CASE("ArpeggiatorCore: RetriggerBeforeATieStep_ReleasesTheSustainedNote", "[processors][arpeggiator_core][stuck-notes]") in dsp/tests/unit/processors/arpeggiator_core_perstepmods_test.cpp: modifier lane length 32, step 16 = Active | Tie, the rest Active, Retrigger Beat, 1/16, gate 50 %, keys 60 / 64 / 67, 4 octaves, 8 s with host sync. Assert that no note lasts longer than one step plus 1 sample.

**Verification.** Round 1, confirmed: A following Tie/Slide step suppresses the gate NoteOff (arpeggiator_core.cpp:1128-1131); resetLanes() on a bar boundary (:323) or Retrigger Note clears tieActive_ without releasing anything (arpeggiator_core.h:1865-1870), and the single-note path releases only the same pitch (cpp:1346-1355). With several notes or octaves the old pitch sounds until the cycle restrikes it, a rest/tie/slide releases it, or the keys are lifted; it is bounded, not permanent.

#### RUI-029 — Gate above 100 % cuts ratcheted notes short instead of overlapping them (R-067 incomplete)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:435-500`

**Problem.** fireSubStep strikes the same pitch again without cancelling the pending NoteOff of the previous sub-step and without a NoteOff before the NoteOn. With a gate above 100 % that NoteOff fires inside the new sub-step and ends it. It also takes the pitch out of currentArpNotes_, so the next step does not find the remaining pending NoteOff and is cut in the same way. R-067 fixed the step-to-step re-strike only.

**Consequence.** Ratchets with a gate of 101 to 200 % have gaps where a longer gate should be continuous, and the MIDI output sends two NoteOns in a row for one pitch. Gradus shares it.

**Evidence.** The single note branch of fireSubStep writes the NoteOn with no cancelPendingNoteOffsFor(ratchetNote_). Measured with ratchet 2, gate 150 %, one key, 1/16 at 120 BPM: `+60@0 +60@2756 -60@4134 +60@5513 -60@6890 +60@8269 -60@9647`: the sub-step struck at 2756 ends at 4134, half its length, and the one struck at 5513 ends at 6890.

**Suggested fix.** fireSubStep, before the NoteOns: for each ratcheted note, if cancelPendingNoteOffsFor(note) returns true or the note is in currentArpNotes_, call releaseArpNote(note, sampleOffset, ...), as the single-note path of fireStep does. In the ratchet and chord replace branches of fireStep also cancel the pending NoteOffs of the notes about to be struck, not only those in currentArpNotes_. Gradus ratchets change in the same way.

**Failing test.** TEST_CASE("Ratchet 2 at 150% gate: a sub-step sounds until the next strike", "[processors][arpeggiator_core][ratchet]") in dsp/tests/unit/processors/arpeggiator_core_ratcheting_test.cpp: one key, ratchet 2 on every step, gate 150 %. Assert that NoteOn and NoteOff strictly alternate for the pitch and that every note lasts its whole sub-step (+/- 1 sample).

**Verification.** Round 1, confirmed: fireSubStep emits the NoteOn without cancelling or releasing the previous sub-step's pending NoteOff (arpeggiator_core.cpp:455-470), and the ratchet gate is subDuration*gate%/100 with no clamp (arpeggiator_core.h:1382-1391). Above 100% the earlier NoteOff fires inside the new sub-step and removes the pitch from currentArpNotes_ (h:1535), so later strikes are cut too; the R-067 fix covers only the non-ratchet single-note path (cpp:1346).

#### RUI-030 — Condition lane speed other than 1x breaks First and the A:B conditions

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-arp | **At:** `dsp/include/krate/dsp/processors/arpeggiator_core.cpp:726`

**Problem.** A lane cycle is detected as `conditionLane_.currentStep() == 0` after the speed-based advance. Below 1x the lane stays on step 0 for several arp steps and each of them counts as a completed cycle; above 1x a wrap that jumps over step 0 is not counted.

**Consequence.** At 0.5x loopCount_ already goes up on the first arp step, so First is over after one step and 1:2, 2:2 and the other ratios fire in the wrong cycles. Gradus shares it.

**Evidence.** `const bool conditionLaneWrapped = (conditionLane_.currentStep() == 0);`. Measured with First on all 4 lane steps: 4 NoteOns at 1x (right), 1 at 0.5x (one cycle is 8 arp steps, so 8 expected).

**Suggested fix.** fireStep: let the advanceLaneBySpeed call for lane 5 report whether a lane.advance() in it wrapped (new step <= previous step) and use that as conditionLaneWrapped. Do the same in advanceLaneDefensive at line 1413. At 1x nothing changes. Gradus changes in the same way.

**Failing test.** TEST_CASE("LoopCount_ConditionLaneHalfSpeed_CountsWholeCycles", "[processors][arpeggiator_core][condition]") in dsp/tests/unit/processors/arpeggiator_core_conditional_test.cpp: condition lane length 4, all First, setLaneSpeed(5, 0.5f), 32 steps. Assert 8 NoteOns, all in steps 0 to 7. With Ratio_1_2 on all steps assert NoteOns in steps 0-7 and 16-23 only.

**Verification.** Round 1, confirmed: conditionLaneWrapped is conditionLane_.currentStep()==0 after the speed-accumulator advance (arpeggiator_core.cpp:641-643, 726). Below 1x the lane stays on step 0 without advancing and loopCount_ increments again, so First ends early and A:B ratios count the wrong cycles; above 1x a wrap that passes step 0 within one call is missed. The same test is used at :1413.

#### RUI-031 — Trance-gate Euclidean parameters act on the sound only through an open editor

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-editor | **At:** `plugins/ruinae/src/processor/processor_params.cpp:696-700`

**Problem.** The processor applies only the 32 step levels; the gate's Euclidean enabled, hits and rotation are never used by the DSP. Only the StepPatternEditor turns them into levels, and it only raises level-0 hit steps to 1.0, leaving rests as they are (step_pattern_editor.h:1085-1103).

**Consequence.** Automating them with the editor closed does nothing; on the default all-1.0 pattern the toggle and knobs never change the sound until Regen. The factory preset 'Choppy Texture' declares an E(5,8) gate but sets no step levels, so it does not gate in that pattern.

**Evidence.** processor_params.cpp:696-699 'engine_.setTranceGateStep(i, tranceGateParams_.stepLevels[...])' is the only pattern path; tools/ruinae_preset_generator.cpp:3609-3611 sets euclideanEnabled=1, hits=5, rotation=1 with no stepLevels.

**Suggested fix.** Decide whether the DSP should mask levels by the Euclidean pattern when enabled (processor_params.cpp, send level 0 for rests) or the preset generator should write the regenerated levels for Euclidean presets (tools/ruinae_preset_generator.cpp, Choppy Texture). The first changes the sound of saved projects and needs a user ruling.

**Failing test.** TEST_CASE("Factory preset Euclidean gates have silent rests") in plugins/ruinae/tests/unit/preset_definition test: every factory preset with trance gate Euclidean enabled has level 0 on at least one rest step of E(hits,numSteps,rotation).

**Verification.** Round 1, confirmed: The processor sends only the step levels to the engine (processor_params.cpp:695-699) and never reads the gate Euclidean fields, so ids 608-610 act only when an open StepPatternEditor rewrites levels. applyEuclideanPattern (plugins/shared/src/ui/step_pattern_editor.h) only raises level-0 hits and deliberately keeps rest levels, so on the all-1.0 default nothing changes until Regen; ghost-note retention does not make automatable parameters work with the editor closed.

#### RUI-032 — Tape delay feedback limiter jumps from 1.0 to 0.76 at its threshold, so a hot loop crackles

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `dsp/include/krate/dsp/systems/tap_manager.h:921-923`

**Problem.** The limiter applies tanh to the whole feedback sum, but only once the sum is above 1. tanh(1) = 0.762, so the transfer curve is not continuous: a feedback sample of 0.999 is written as 0.999, one of 1.001 as 0.762. Every crossing writes a 0.24 step into the delay line, which then recirculates.

**Consequence.** As soon as the tape feedback passes full scale (feedback above 1, several heads, or a loud input) the repeats turn into broadband crackle instead of soft saturation.

**Evidence.** if (std::abs(feedbackSum) > 1.0f) { feedbackSum = softLimit(feedbackSum); } with softLimit returning std::tanh(sample) (:415-418). Probe, 48 kHz, Tape 500 ms, feedback 0.5, three heads, mix 0.5: largest step between neighbouring samples 1.14 in a signal that peaks at 1.38 and was fed a low-passed noise burst.

**Suggested fix.** tap_manager.h, processing loop: replace the branch by a curve that is continuous and keeps the slope at the knee, for example linear up to a threshold t = 0.75 and sign(x) * (t + (1 - t) * tanh((|x| - t) / (1 - t))) above it. Shared with Iterum (Tape and MultiTap): run node tools/header-consumers.js and check Iterum's approval tests.

**Failing test.** TEST_CASE("TapManager feedback limiter is continuous", "[systems][tap-manager]") in dsp/tests/unit/systems/tap_manager_test.cpp: one tap, 100 % feedback, 10 ms, fed a slow ramp so that the feedback sum rises through 1.0 (0.9 to 1.1); REQUIRE that the recirculated output is monotonic and that no step between neighbouring samples exceeds 1.5 x the ramp's own step.

**Verification.** Round 1, confirmed: tap_manager.h:921-923 applies std::tanh only when |feedbackSum| > 1, so the written value drops from 1.0 to 0.76 at the threshold. Ruinae's Tape delay runs this loop per sample (tape_delay.h:648). It needs a hot loop (loud input, several heads or feedback near or above 1), which is a normal self-oscillation setting.

#### RUI-033 — Delay type switch: the second echo of the new type starts with a click

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `plugins/ruinae/src/engine/ruinae_effects_chain.h:1144-1178`

**Problem.** When a type switch starts, the incoming delay is cleared and then fed the running input from one sample to the next, so its line holds a hard edge wherever the waveform happened to be. The crossfade starts exactly when that edge reaches the output and hides it there. The same edge has also gone back through the feedback path, and it returns one delay time later, after the 30 ms crossfade is over, at Feedback x the input's level.

**Consequence.** Changing the delay type to Digital or PingPong while a sound plays gives a click two delay times after the change (and quieter ones after that). Switching the whole delay on does not do this.

**Evidence.** std::memcpy(crossfadeOutL_.data(), l, seg * sizeof(float)); is fed to processDelayTypeOrSilence(incomingDelayType_, incomingClean, ...) with no fade-in. Probe, 48 kHz, 220 Hz sine at 0.25, delay 300 ms, feedback 0.5, mix 1: after Spectral -> Digital the largest step is 0.080 at +605.4 ms against 0.0144 in steady state; PingPong 0.068 at +602.7 ms. The same happens from Digital, PingPong and Granular. Enabling the slot instead: largest step 0.013.

**Suggested fix.** ruinae_effects_chain.h, the preWarming_ branch of the delay slot: once incomingClean is true, multiply the copy in crossfadeOutL_/R_ by a ramp from 0 to 1 over the first 5 ms of the pre-warm (position = preWarmElapsed_ + i, which already counts only clean samples) before it is given to the incoming delay.

**Failing test.** TEST_CASE("RuinaeEffectsChain_DelayTypeSwitch_NoClickInSecondEcho", "[ruinae-fx][delay][click]") in plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp: 220 Hz sine at 0.25, 300 ms, feedback 0.5, mix 1, switch at 4 s to Digital and to PingPong; REQUIRE the largest step between neighbouring samples from the switch to +2 s to be at most 1.5 x the larger steady-state step before and after.

**Verification.** Round 1, confirmed: ruinae_effects_chain.h:1154-1165 feeds the cleared incoming delay the running input with no fade-in, and the pre-warm length equals the delay time (528-531), so the input edge reaches the output where the crossfade starts and its feedback repeat arrives one delay time later at full wet gain. The repeat is about Feedback x the input value at the switch (at most 0.125 in the quoted setup), so loudness depends on phase; the 0.080 step was not re-measured and no probe source for it was found.

#### RUI-034 — Harmonizer, Phase Vocoder mode: unmuting a voice plays a burst of old audio with a click (R-178 / R-180 incomplete)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `dsp/include/krate/dsp/systems/harmonizer_engine.h:532-548`

**Problem.** A voice at level -60 dB is not rendered: in Phase Vocoder mode no frame is added to its overlap-add buffer and none is pulled from it, so the buffer keeps the frames from before the mute. When the level comes back up (5 ms ramp) these samples are played first, at full level, and end in a step where the first new frame begins. A voice removed with Num Voices and added again keeps old audio in the same way (setNumVoices leaves it on purpose, line 617), softened by its 100 ms fade.

**Consequence.** Raising a harmony voice from -60 dB gives up to about 80 ms of sound from before the mute, however long ago that was, with a click in it, also when nothing is being played.

**Evidence.** if (!voice.rendered) continue; (line 534) skips the synthesis and accumulateOrAdvance / advanceMutedVoice never empties the buffer. Probe, 44.1 kHz, one voice at +7 st, 220 Hz sine until 3 s, muted from 2 s to 5 s, silent input at the unmute: -14.7 dB RMS in the first 10 ms (the level of the playing voice), audible for 80 ms, largest step 0.148 at +15.9 ms against 0.016 in steady state. The other three pitch modes stay silent. Voice count 2 -> 1 -> 2: peaks of 0.044 (Simple), 0.021 (Granular), 0.029 (Phase Vocoder) out of silence.

**Suggested fix.** harmonizer_engine.h, updateVoiceRenderState(): when a voice goes from rendered to not rendered, and the mode is PhaseVocoder or the voice was dropped by setNumVoices, call voice.pitchShifter.reset() and voice.pitchShifter.snapParameters() and clear voice.delayLine, so it comes back empty; its first new frame is windowed and brings no hard edge in Phase Vocoder mode. For a re-added voice in the Simple mode check that the refill edge stays below the existing click bound. Correct the comment at line 617.

**Failing test.** TEST_CASE("HarmonizerEngine unmuted voice never replays old audio", "[systems][harmonizer][click]") in dsp/tests/unit/systems/harmonizer_engine_test.cpp: every pitch mode, one voice +7, 220 Hz sine for 3 s then silence, level to -60 dB at 2 s and back to 0 dB at 5 s; REQUIRE the output peak after 5 s to be below 1e-4. SECTION with two voices: Num Voices 2 -> 1 at 2 s and back to 2 at 5 s, same bound.

**Verification.** Round 1, confirmed: A muted Phase Vocoder voice is neither synthesized nor pulled (harmonizer_engine.h:534, :561) and advanceMutedVoice (:979-990) leaves its overlap-add buffer untouched. My probe against libKrateDSP (one voice +7, muted 2-5 s, input silent from 3 s) read peak 0.29 out of silence after the unmute, audible for 80 ms, with a largest step of 0.148 against 0.016 in steady state.

#### RUI-035 — Spectral delay FFT Size change clears the whole delay memory twice inside one process() call (R-004 incomplete)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `dsp/include/krate/dsp/effects/spectral_delay.h:424-426`

**Problem.** Once the wet signal has faded out, process() calls reset(), which applies the new size (applyFFTSize fills both delay rings with zeros, lines 829-830) and then clears the same rings again without a limit. The bounded, spread-out clear that the audit fix added is used for a type switch and an engine reset, not here.

**Consequence.** One audio call takes several times its deadline at high sample rates and small buffers, so changing Delay FFT Size while the delay runs can cause a dropout.

**Evidence.** if (requestedFFTSize_ != configuredFFTSize_ && wetSwitchGain_ <= 0.0f) { reset(); }. Probe (Release, 64-sample calls, three runs, longest call around the change to 4096): 2.76-2.94 ms at 192 kHz (deadline 0.33 ms), 1.33-1.49 ms at 96 kHz (0.67 ms), 0.66-0.70 ms at 48 kHz (1.33 ms); an average call takes 0.006 ms.

**Suggested fix.** spectral_delay.h: in process(), when the fade-out is done, start the incremental reset with the new size and keep the wet signal silent while continueIncrementalReset() runs with a budget per sample (as RuinaeEffectsChain does with kDelayClearSamplesPerSample), then fade in; take the two std::fill_n calls out of applyFFTSize() and let its callers clear the region once (prepare() / reset() in full, the running switch in steps). The budget must be counted per sample so the result does not depend on the block size.

**Failing test.** TEST_CASE("SpectralDelay FFT size change clears its lines in bounded steps", "[effects][spectral-delay]") in dsp/tests/unit/effects/spectral_delay_test.cpp: add a counter for tests of the ring samples cleared per process() call; prepare at 192 kHz, 5 s, run 64-sample calls, change 1024 -> 4096; REQUIRE at most 64 x the per-sample budget in any call, and the output to equal a delay prepared at 4096 once the switch is done.

**Verification.** Round 1, confirmed: process() calls reset() on a pending size (spectral_delay.h:424); startIncrementalReset() runs applyFFTSize(), which fill_n-zeroes both ring regions (829-830), then zeroes the cursor, and reset() clears the same regions again with an unlimited budget (311-314, 376-390). ruinae_effects_chain.h:673 reaches this from the FFT Size parameter, and only the delay-type switch uses the bounded path (1400). The millisecond timings were not re-run, but about 31 MB of writes at 192 kHz follows from the ring size.

#### RUI-037 — Hall reverb: Width and Pre-Delay changes jump without smoothing and click

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `dsp/include/krate/dsp/effects/fdn_reverb.h:598-602`

**Problem.** setParamsInternal() writes width_ and preDelaySamples_ straight from the parameters and processBlock() uses them as they are, so a change takes effect from one sample to the next. The Plate smooths both. The chain fades the mix outside the reverb, but not these two.

**Consequence.** Turning or automating Reverb Width or Pre-Delay with the Hall selected gives a click or zipper noise at each step; the same movement on the Plate has no step at the change for Width.

**Evidence.** width_ = std::clamp(params.width, 0.0f, 1.0f); and preDelaySamples_ = preDelayMs * 0.001f * sampleRate_. Probe, 48 kHz, sine at 0.25, wet only. Width 1 -> 0 on the Hall: step of 0.118 on the sample of the change (steady 0.007); the curvature (second difference) is 0.120 against 0.009 on the Plate, and for 1 -> 0.9 it is 0.0122 against 0.0009. Pre-Delay 0 -> 5 ms on the Hall: step 0.053 at +3.1 ms against 0.0004 in steady state (233 Hz).

**Suggested fix.** fdn_reverb.h: give width and pre-delay a OnePoleSmoother each, as in reverb.h (preDelaySmoother_, configured in prepare(), snapped there and in reset()), advanced once per sample in the inner loop of processBlock() so the result does not depend on the block size. For the pre-delay a short crossfade between the old and the new tap avoids the pitch sweep that a fast glide makes.

**Failing test.** TEST_CASE("FDNReverb width and pre-delay changes do not step", "[effects][fdn_reverb][click]") in dsp/tests/unit/effects/fdn_reverb_test.cpp: 220 Hz and 233 Hz sine at 0.25, mix 1, mod depth 0, settled for 4 s; change width 1 -> 0 and, in another SECTION, pre-delay 0 -> 5 ms; REQUIRE the largest step between neighbouring samples in the next 100 ms to be at most 2 x the steady-state step.

**Verification.** Round 1, confirmed: fdn_reverb.h setParamsInternal assigns width_ and preDelaySamples_ directly and processBlock only snapshots them per 16 samples; ruinae_effects_chain.h:731-734 passes the parameters straight through. My probe (48 kHz, wet): Width 1 to 0 steps 0.088 (steady 0.007), 1 to 0.9 steps 0.014, Pre-Delay 0 to 5 ms steps 0.050 (steady 0.0004). The Plate smooths both (reverb.h:466-471), although it also shows a smaller excess over steady state in the same test.

#### RUI-038 — A Trance Gate rate slowed by modulation runs at the base rate while any parameter is automated, and one knob move skips a gate step

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `plugins/ruinae/src/engine/ruinae_engine.h:1246-1258`

**Problem.** Every parameter delivery runs applyParamsToEngine, whose setTranceGateParams writes the unmodulated base rate into every voice's gate; processBlockPoly / processBlockMono write base + AllVoice offset again a moment later. That was harmless while the gate only compared a counter in process(). Since the gate runs on MusicalStepClock, updateStepDuration acts at once: setStepSamples with the shorter base step puts the clock past an edge and `currentStep_ + crossed` advances the pattern. Writing the longer step back does not undo it.

**Consequence.** Trance Gate with Tempo Sync off and a global route with a negative offset to Trance Gate Rate (an LFO, a macro): touching or automating any parameter of the plugin makes the gate jump ahead. During continuous automation (one delivery per 64 samples) the modulation of the rate is lost completely.

**Evidence.** ruinae_engine.h:1251 `for (auto& voice : voices_) { voice.setTranceGateParams(params); }` and trance_gate.h:495 `const std::uint64_t crossed = stepClock_.stepIndex() - indexBefore;`. Measured with RuinaeEngine at 44.1 kHz, 16 steps, base 8 Hz, Macro 1 -> AllVoiceTranceGateRate amount -0.12 (-6 Hz, so 2 Hz), 4 s, blocks of 64: 7 steps with the params set once (right for 2 Hz), 31 steps with the same params set again before each block (the 8 Hz base).

**Suggested fix.** plugins/ruinae/src/engine/ruinae_engine.h: add `[[nodiscard]] float modulatedGateRate() const noexcept { return std::clamp(baseTranceGateRateHz_ + heldMod_.voiceTranceGate * 50.0f, 0.1f, 100.0f); }`. In setTranceGateParams, after storing the base, copy the params, set `p.rateHz = modulatedGateRate()` and pass the copy to the voices. In setTranceGateRate pass modulatedGateRate() to the voices instead of baseTranceGateRateHz_. heldMod_ is zero after prepare() and reset(), so without a route nothing changes, and the per-piece write then finds the same rate (setStepSamples is a no-op for an equal length).

**Failing test.** TEST_CASE("RuinaeEngine: re-applying the trance gate params does not advance a gate slowed by modulation", "[ruinae-engine][trance-gate]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: prepare(44100, 512), tempoSync false, rateHz 8, numSteps 16, perVoice false, gate enabled, Macro1 -> AllVoiceTranceGateRate amount -0.12, macro value 1, noteOn(60, 100). Render 4 s in blocks of 64 counting changes of getTranceGateCurrentStep(), once with setTranceGateParams called once and once with the same call before every block. CHECK both counts are equal and 7 or 8 (today 7 and 31).

**Verification.** Round 1, confirmed: onParamsDelivered runs applyParamsToEngine and so setTranceGateParams (processor_params.cpp:693, ruinae_engine.h:1246-1251), which writes the base rate into every voice gate; trance_gate.h:493-499 then adds any steps the shorter length crosses, and MusicalStepClock::setStepSamples re-anchors at the new index, so the later modulated write (ruinae_engine.h:2322-2329) does not undo it. It requires an unsynced gate with a negative global route to its rate plus ongoing parameter changes.

#### RUI-039 — Turning Distortion Mix up from 0 during a note replays the spectral distortion's old buffer

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:1226-1229`

**Problem.** processBlock skips the whole distortion stage while distortionMix_ is 0, so the distortion's buffers, distPad_ and the dry delay line freeze. setDistortionMix only stores the value; unlike setDistortionType it does not reset the stage when it starts to run again. The frozen samples, however old, are played first.

**Consequence.** On a held note with Spectral distortion, automating the mix to 0 and back plays a burst of sound from the moment the mix reached 0, whatever the note does now. Granular and Tape state is frozen in the same way.

**Evidence.** ruinae_voice.h `if (distortionType_ != RuinaeDistortionType::Clean && distortionMix_ > 0.0f) {` is the only place the stage runs; setDistortionMix is `distortionMix_ = std::clamp(mix, 0.0f, 1.0f);`. Measured with RuinaeVoice at 44.1 kHz, SpectralDistortion, drive 0.5: play 300 ms, mix to 0 and both OSC levels to 0, 5 s of digital silence (RMS 0.000000), mix to 1: RMS 0.90, peak 3.33 in the first 46 ms although both oscillator levels are 0.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_voice.h, setDistortionMix: compute the clamped value first; if the old distortionMix_ is 0, the new one is above 0 and ampEnv_.isActive(), call resetActiveDistortion() before storing it (it already clears the spectral stage, distPad_ and spectralDryDelay_). An idle voice needs nothing: noteOn() resets the stage.

**Failing test.** TEST_CASE("RuinaeVoice: raising the distortion mix from 0 does not replay old audio", "[ruinae-voice][distortion]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: SpectralDistortion, drive 0.5, mix 1, noteOn(440, 1), 300 ms; setDistortionMix(0), both OSC levels 0, 1 s; setDistortionMix(1), 60 ms. CHECK the peak of the last 60 ms is below 1e-3 (today 3.33).

**Verification.** Round 1, confirmed: ruinae_voice.h:758 skips the whole distortion stage at mix 0 and setDistortionMix (1226-1229) only stores the value; resets happen only on type change or idle note-on, so the frozen spectral buffers, distPad_ and dry delay play when the mix rises again on a sounding voice. The burst lasts about the stage latency and is loud only for a jump in mix (a slow ramp flushes it at low wet).

#### RUI-040 — R-017 incomplete: switching the mixer to Spectral Morph during a note replays the morph filter's old audio

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:932-938`

**Problem.** In Crossfade mode spectralMorph_ and morphPad_ do not run, so their STFT history, output FIFO and pad freeze. Both are reset only at an idle note-on. setMixMode changes the mode on a sounding voice without a reset, so the morph filter first plays what it held when it last ran, which can be from seconds ago.

**Consequence.** Automating or clicking Mix Mode Crossfade -> Spectral Morph on a held note plays a burst of about 20 to 40 ms of sound from the last time the voice was in Spectral Morph mode.

**Evidence.** setMixMode is `if (mode != mixMode_ && !ampEnv_.isActive()) vcaGainDelayPending_ = 0; mixMode_ = mode;`. Measured with RuinaeVoice at 44.1 kHz: 300 ms in Spectral Morph, switch to Crossfade with both OSC levels 0, 5 s of digital silence (RMS 0.000000), switch back: RMS 0.50, peak 1.01 in the first 46 ms although both oscillator levels are 0.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_voice.h, setMixMode: when mode == MixMode::SpectralMorph, mixMode_ differs and ampEnv_.isActive(), call (*spectralMorph_).reset() and morphPad_.reset() before storing the mode. Only sounding voices pay the FFT reset; an idle voice is reset by noteOn().

**Failing test.** TEST_CASE("RuinaeVoice: switching to Spectral Morph on a sounding voice does not replay old audio", "[ruinae-voice][spectral-morph]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: Spectral Morph, noteOn(440, 1), 300 ms; CrossfadeMix, both OSC levels 0, 1 s; SpectralMorph, 60 ms. CHECK the peak of the last 60 ms is below 1e-3 (today 1.01).

**Verification.** Round 1, confirmed: spectralMorph_ and morphPad_ run only in SpectralMorph mode (ruinae_voice.h:556-599) and setMixMode (932-937) does not reset them; only prepare or an idle note-on does. Switching Crossfade to Spectral Morph on a sounding voice therefore first outputs the frozen STFT and pad content, a burst of roughly the morph latency.

#### RUI-041 — Pitch bend is ignored during a Poly arp Slide and the pitch jumps by the whole bend when the slide ends

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:526-543`

**Problem.** glideToFrequency stores the source and target in Hz, with the bend of that moment. While the glide runs, processBlock overwrites the bent pitch the engine sets before every piece (getFrequency with the current bend) with heldGlideFreq_, computed from those fixed values. When the glide ends, the engine's pitch takes over at once. Mono is right: it multiplies the glide by monoPitchScale().

**Consequence.** Moving the pitch wheel during a slide (Slide Time up to hundreds of ms) does nothing, then the note jumps by the full bend in one cell.

**Evidence.** ruinae_voice.h:541 `noteFrequency_ = heldGlideFreq_;`. Measured with RuinaeEngine in Poly at 44.1 kHz, Slide Time 500 ms, bend range 12, legato note 69 -> 70 and bend set to +1 at the slide's start: 445.9 Hz at 0.10 s, 464.8 Hz at 0.46 s, 932.3 Hz at 0.52 s.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_voice.h, setFrequency: while a glide runs (portamentoProgress_ < 1, portamentoTimeMs_ > 0, portamentoTargetFreq_ > 0) and freq > 0 and freq != portamentoTargetFreq_, compute ratio = freq / portamentoTargetFreq_, multiply portamentoSourceFreq_ and heldGlideFreq_ by it and set portamentoTargetFreq_ = freq. The engine calls setFrequency before every piece and the bend changes only at cell starts, so the glide follows it in step with the other voices.

**Failing test.** TEST_CASE("RuinaeEngine: pitch bend moves a Poly slide", "[ruinae-engine][controllers]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: PolyBLEP on OSC A, mix 0, setSlideTime(500), setPitchBendRange(12), noteOn(69, 100), 200 blocks of 64, noteOn(70, 100, true), setPitchBend(1), 500 ms more. CHECK voice 0's pitch (zero crossings) at 0.25 s is within 20 cents of 2 x 453.7 Hz and that it changes by less than 50 cents between 0.46 s and 0.52 s (today 453.7 Hz and a jump of 1205 cents).

**Verification.** Round 1, confirmed: The engine writes the bent pitch before every piece (ruinae_engine.h:2396-2401), but while a glide runs ruinae_voice.h:530-541 overwrites noteFrequency_ with heldGlideFreq_, built from the source and target fixed at glideToFrequency time (ruinae_voice.h:380-394). When progress reaches 1 the engine's setFrequency takes over, so a wheel move made during a Poly slide arrives as one step. I traced this but did not re-run the Hz figures; it needs the wheel to move during a slide.

#### RUI-042 — The Self-Oscillating filter's Glide never lands: after the set time it has covered only 63 % of the way

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** changed-voice | **At:** `dsp/include/krate/dsp/processors/self_oscillating_filter.h:494-503`

**Problem.** RuinaeVoice calls setCutoffModulated for every sample, and it calls frequencyRamp_.retarget() each time. retarget() restarts the sample count even for an unchanged target, so each sample moves 1/N of the remaining distance. The linear, sample-counted glide BR-248 meant to install becomes an exponential approach with the Glide time as its time constant.

**Consequence.** The Self-Osc Glide knob sounds about four to five times as long as it says: with 500 ms the filter tone is still 7 semitones flat after 500 ms and out of tune for more than 2 s.

**Evidence.** self_oscillating_filter.h setCutoffModulated: `frequencyRamp_.retarget(frequency_);` and smoother.h retarget: `start_ = current(); target_ = target; n_ = 0;`. Measured at 44.1 kHz, glide 500 ms, 200 -> 2000 Hz, setCutoffModulated(2000) per sample: 1337.8 Hz at 0.5 s, 1756.4 at 1 s, 1967.0 at 2 s, 1995.5 at 3 s.

**Suggested fix.** self_oscillating_filter.h, setCutoffModulated: after the clamp, call frequencyRamp_.retarget(frequency_) only if static_cast<double>(frequency_) != frequencyRamp_.target(). Compare with the ramp's target, not with the old frequency_: noteOn() retargets the ramp to the MIDI pitch without changing frequency_. A cutoff that moves every sample (envelope, LFO) still restarts the ramp, as today.

**Failing test.** TEST_CASE("SelfOscillatingFilter glide lands in the set time when the cutoff is written per sample", "[processors][self-osc]") in dsp/tests/unit/processors/self_oscillating_filter_tests.cpp: resonance 1, glide 0, setCutoffModulated(200), one process(0); glide 500 ms; 22050 samples of setCutoffModulated(2000) + process(0) at 44.1 kHz. CHECK getGlideFrequency() is within 1 Hz of 2000 (today 1337.8) and within 5 Hz of 1100 at the half-way sample.

**Verification.** Round 1, confirmed: ruinae_voice.h:728 calls setActiveFilterCutoff per sample, reaching setCutoffModulated (:1777), which always calls frequencyRamp_.retarget (self_oscillating_filter.h:500); retarget restarts the count (smoother.h:557-561), so with duration N each sample covers 1/N of the rest, an exponential with tau equal to the Glide time (63% at that time, 99% at about 4.6 times). It applies whenever the cutoff changes with Glide above 0 on the Self-Oscillating filter.

#### RUI-044 — Comb Damping flattens the comb's pitch: the loop filter's delay is not taken off the delay line

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:2128-2131`

**Problem.** The delay is set to exactly one period of the cutoff, but the one-pole damping filter in the feedback loop adds a phase delay of about d / (1 - d) samples, so the loop is longer than one period.

**Consequence.** Turning Damping up lowers the pitch of a key-tracked comb, more so for high notes, so the keyboard is no longer in tune with itself. About 20 factory comb presets use Damping 0.2 to 0.55, several with key tracking 1.

**Evidence.** Code: `combDirectDelay_ = static_cast<float>(delayMs * 0.001 * sampleRate_);` with `damped = (1.0f - damping_) * delayed + damping_ * dampingState_` in FeedbackComb::process. Measured on FeedbackComb, 48 kHz, feedback 0.9, peak of the fundamental tooth: Damping 0.5: -4 / -16 / -60 cents at 110 / 440 / 1760 Hz; 0.7: -10 / -36 / -128; 0.9: -36 / -128 / -318; Damping 0: 0 cents.

**Suggested fix.** ruinae_voice.h, setCombDelayTarget: subtract the phase delay of the damping filter at the wanted frequency, w = 2 pi f / fs, p = atan2(d sin w, 1 - d cos w) / w, from combDirectDelay_ (not below 1 sample). Recompute it when Damping changes (setFilterCombDamping). Keep FeedbackComb unchanged, because other users set its delay themselves. Presets with Damping above 0 change pitch slightly: tell the user.

**Failing test.** TEST_CASE("RuinaeVoice: comb stays in tune at every Damping", "[ruinae-voice][filter][comb]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: comb filter, high resonance, cutoffs 110, 440, 1760 Hz, Damping 0, 0.5, 0.7; find the first tooth of the response; REQUIRE within 5 cents of the cutoff.

**Sources.** Julius O. Smith III, Physical Audio Signal Processing, CCRMA online book, page Damping Filter Design (https://ccrma.stanford.edu/~jos/pasp/Damping_Filter_Design.html): the phase response of the loop filter can only be neglected if tuning is unaffected, otherwise the tuning filter must compensate for it; page The Extended Karplus-Strong Algorithm, string-tuning allpass H_eta. David A. Jaffe and Julius O. Smith, Extensions of the Karplus-Strong Plucked-String Algorithm, Computer Music Journal 7(2), 1983, is the original source; I could not open it, only second-hand descriptions.

**Verification.** Round 1, confirmed: setCombDelayTarget sets the delay to one full period (ruinae_voice.h:2128-2131) and FeedbackComb::process adds a one-pole low-pass inside the loop (comb_filter.h:346-347) whose phase delay, about d/(1-d) samples, is not subtracted anywhere. probes/audit2_accuracy-B_comb.csv agrees (44.1 kHz, Damping 0.5: about -13 to -18 cents at 440 Hz, -30 to -44 cents at 1000 Hz, against near 0 at Damping 0 and resonance 1). Factory presets use Damping up to 0.55.

#### RUI-045 — Formant filter drops the formant amplitudes of its own source table, so U, O and I are far too bright

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/processors/formant_filter.h:515`

**Problem.** Each formant's level is its Q (`bandGain_[i] = q`). Q grows with frequency at a roughly constant bandwidth, so the third formant is always the loudest. The Csound bass table, which filter_tables.h names as its source, gives an amplitude per formant; FormantData has no field for it and nothing says it was left out.

**Consequence.** The vowels lose their identity: on a saw (about -6 dB per octave) the 2400 Hz formant of U sits about 22 dB above its published level relative to F1, O about 11 dB, and F2 of I about 26 dB. A and E are within about 6 dB. U and O sound nasal and bright instead of dark and rounded.

**Evidence.** Code: `output += formants_[i].process(input) * bandGain_[i];`. Measured filter gain at F1 / F2 / F3 in dB, 48 kHz: A 20.1 / 23.5 / 26.0, I 12.4 / 25.8 / 26.1, O 20.1 / 19.5 / 26.0, U 19.0 / 17.6 / 26.0. Published levels: A 0 / -7 / -9, I 0 / -30 / -16, O 0 / -11 / -21, U 0 / -20 / -32. The saw figures subtract 6 dB per octave from F1 to the formant (calculated, not measured).

**Suggested fix.** Add amp1..amp5 (dB) to FormantData in dsp/include/krate/dsp/core/filter_tables.h with the bass values of the Csound table, interpolate them like the bandwidths in FormantFilter::calculateTargetFormants, and use the smoothed gain for each band in place of (or blended with) the plain Q gain. The published levels include the falling spectrum of the voice source, so add back about 6 dB per octave above F1 when the input is a saw-like oscillator. This changes every Formant filter preset: ask the user first, and keep the old levels for saved states.

**Failing test.** TEST_CASE("FormantFilter: U and O are darker than A and E", "[processors][formant]") in dsp/tests/unit/processors/formant_filter_test.cpp: gain at F3 minus gain at F1 for each vowel, REQUIRE the U and O values to be at least 10 dB below the A value (today U is 1 dB above A).

**Sources.** Barry Vercoe et al., The Canonical Csound Reference Manual, appendix Formant Values, tables bass a / e / i / o / u (read from the official manual source, https://raw.githubusercontent.com/csound/manual/master/misc/formants.xml), amp (dB) rows.

**Verification.** Round 1, confirmed: Each band's only gain is its Q (formant_filter.h, bandGain_[i] = q) and FormantData has no amplitude field (filter_tables.h:54-64), although the table names Csound as its source. My settled impulse probe at 48 kHz reproduced the finding's gains exactly (U 19.0/17.6/26.0, I 12.4/25.8/26.1, O 20.1/19.5/26.0 dB at F1/F2/F3), so F3 of U is louder than F1 where the published table puts it far below. The Q gain is commented as intentional, but I found nothing that records dropping the amplitudes; the dB excess depends on the published values, which I did not re-read at the source.

#### RUI-046 — Ladder Drive aliases: the tanh in each pole runs at the host rate without oversampling

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:1563`

**Problem.** The voice runs the nonlinear ladder at 1x oversampling. At Drive 0 this is clean, but Drive up to 24 dB pushes the input far into the tanh, and the harmonics above half the sample rate fold back.

**Consequence.** High notes with Ladder Drive get inharmonic tones that move against the note. For a saw at 2093 Hz the strongest single alias is -36 dBc at 12 dB Drive and -29 dBc at 24 dB.

**Evidence.** Code: `filterLadder_->setOversamplingFactor(1);  // 1x for per-sample processing path`. Measured on LadderFilter, 48 kHz, cutoff 8 kHz, resonance 0, band-limited saw of amplitude about 0.5, sum of all non-harmonic lines from 20 Hz to 16 kHz against the harmonics, Drive 0 / 12 / 24 dB: 523 Hz: -64 / -39 / -33 dB; 1047 Hz: -60 / -35 / -29 dB; 2093 Hz: -58 / -31 / -24 dB. Factory presets use up to 8 dB.

**Suggested fix.** LadderFilter::process (per-sample path) in dsp/include/krate/dsp/primitives/ladder_filter.h: run the nonlinear step twice per sample on a linearly or half-band interpolated input and decimate with a short half-band filter, only while Drive is above 0 (crossfaded), or use an antiderivative-antialiased tanh at the ladder input. Check the CPU budget for 16 voices, and that Drive 0 stays bit-identical.

**Failing test.** TEST_CASE("LadderFilter per-sample drive keeps aliasing low", "[primitives][ladder]") in the ladder filter tests under dsp/tests/unit/primitives: the saw at 1047 Hz above with 12 dB Drive, REQUIRE non-harmonic energy at least 50 dB below the harmonics (today 35 dB).

**Sources.** David T. Yeh, Digital Implementation of Musical Distortion Circuits by Analysis and Simulation, PhD thesis, Stanford University, 2009, section 1.5.1 Aliasing suppression by oversampling and Figure 1.1 (https://ccrma.stanford.edu/~dtyeh/papers/DavidYehThesisdoublesided.pdf).; Antti Huovilainen, Non-Linear Digital Implementation of the Moog Ladder Filter, DAFx 2004: read only through Yeh's thesis, chapter 3.

**Verification.** Round 1, confirmed: The voice uses the per-sample LadderFilter::process (ruinae_voice.h:1563), which applies driveGain_ and the nonlinear tanh stages at the host rate (ladder_filter.h:347-379); the iterations only repeat the same input and are not oversampling. My own standalone probe (48 kHz, cutoff 8 kHz, saw 0.5) gave alias-to-harmonic energy at 1047 Hz of -52 dB at Drive 0, -37 at 8 dB, -33 at 12 dB and -29 at 24 dB, and a strongest alias of -33 dBc at 2093 Hz with 12 dB, close to the finding's figures.

#### RUI-047 — Tape distortion, Hysteresis model: Saturation works as a volume control and mutes the voice at 0

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/processors/tape_saturator.h:546`

**Problem.** The output is Saturation times the normalized magnetisation, so Saturation 0 gives silence. The setter's own description says `0=linear, 1=full saturation`, and the Simple model does pass the signal unchanged at 0.

**Consequence.** With Distortion Type Tape and Model Hysteresis, turning Saturation down makes the voice quieter and finally silent instead of cleaner; switching the model from Simple at a low Saturation drops the level by up to 28 dB and more.

**Evidence.** Code: `return kHysteresisOutputGain * sat * m_;`. Measured with a 200 Hz sine of 0.354 RMS, drive 0 dB: Saturation 0: Simple 0.353, Hysteresis 0; Saturation 0.05: 0.352 and 0.0142; Saturation 0.5: 0.343 and 0.142.

**Suggested fix.** processSampleHysteresis: blend as the Simple model does, `x * (1 - sat) + kHysteresisOutputGain * m_ * sat` (x without the bias offset), or scale the drive with Saturation and keep the output level. Disrumpo shares this class and one Ruinae preset (generator line 3481) uses the model, so ask the user and keep old states as they are.

**Failing test.** TEST_CASE("TapeSaturator Hysteresis passes the signal at Saturation 0", "[processors][tape]") in dsp/tests/unit/processors/tape_saturator_test.cpp: the sine above at Saturation 0, REQUIRE output RMS within 1 dB of the input.

**Verification.** Round 1, confirmed: processSampleHysteresis returns sat*m_ with Ms_eff also scaled by sat (dsp/include/krate/dsp/processors/tape_saturator.h:525,546), so Saturation 0 is silence, and Ruinae passes the knob straight through (ruinae_voice.h:1310-1313, :2036). The file header (:30-31) states this output law, but it contradicts the setter's '0=linear' (:246) and the 062 spec edge case 'saturation 0.0: linear operation'. A factory preset uses the model (tools/ruinae_preset_generator.cpp:3481, also 6534), so any fix needs the old sound kept.

#### RUI-048 — Sync oscillator never band-limits the second edge of Square and Pulse slaves

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/processors/sync_oscillator.h:254-302`

**Problem.** process() stamps a minBLEP when the slave phase wraps and at a sync reset only. The falling edge of the Square at phase 0.5 and of the Pulse at the pulse width is a full step of height 2 that gets no correction, although the file header says that all discontinuities go through the minBLEP residual.

**Consequence.** Half of the steps alias as in a naive oscillator. Hard sync, master 440.8 Hz, 44.1 kHz: Square ratio 2 aliasing -20.8 dB in total (saw -40.7 dB), with lines below the fundamental at -39.9 dBc (saw -125.8 dBc); Pulse 0.3 ratio 2.7 -18.0 dB and -32.5 dBc. Even at ratio 1, where sync does nothing, Square reads -23.9 dB.

**Evidence.** 'if (slaveWrapped) { ... residual_.addBlep(wrapOffset, wrapDiscontinuity); }' is the only non-sync BLEP; evaluateWaveform() returns '(phase < 0.5f) ? 1.0f : -1.0f'. A model that also stamps the middle edge measures -45.4 dB (Square ratio 2), -36.9 dB (ratio 2.7) and -43.6 dB (Pulse ratio 2). The existing test SC-012 cannot see it: master 300 Hz divides 44100 Hz exactly, so every alias lands on a harmonic.

**Suggested fix.** sync_oscillator.h process(): after the slave advance, for Square (edge 0.5) and Pulse (edge slavePulseWidth_) test whether the edge was crossed in this sample; if so residual_.addBlep((phase - edge) / |inc|, -2) for forward motion, +2 for reversed motion. In Hard and PhaseAdvance mode with a master wrap in the same sample, stamp only edges crossed before the reset (evaluate the phase at the wrap time), and those between the reset phase and the new phase.

**Failing test.** TEST_CASE("SyncOscillator: both edges of square and pulse slaves are band-limited", "[SyncOscillator][aliasing]") in dsp/tests/unit/processors/sync_oscillator_test.cpp: master 655 * 44100 / 65536 Hz, ratio 1.0, 2.0 and 2.7, Hard sync, Square and Pulse 0.3; 65536-point Blackman-Harris FFT; REQUIRE the strongest bin between 30 Hz and the fundamental to be <= -80 dBc (today -32 to -46 dBc; the corrected model reads below -120 dBc).

**Sources.** J. Pekonen and others, 'On Minimizing the Look-up Table Size in Quasi-Bandlimited Classical Waveform Oscillators', DAFx-10, 2010, section 2 (read): the residual is added 'at each discontinuity'; T. Stilson, J. Smith, 'Alias-Free Digital Synthesis of Classic Analog Waveforms', ICMC 1996, rectangle generation (read): a rectangle needs a band-limited impulse for the up and for the down transition

**Verification.** Round 1, confirmed: sync_oscillator.h:276-302 stamps a minBLEP only on slave phase wrap, and the other stamps are in the sync handlers, so the mid-cycle falling edge of Square and the pulse-width edge of Pulse are naive steps evaluated at :340. The slave waveform is a user parameter (processor_params.cpp:52, oscillator_adapters.h:282-283) and the earlier audit has no entry for it; the exact dB figures were not re-measured.

#### RUI-049 — PD HalfSine and ResSaw jump once or twice per period with no band-limited step

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/processors/phase_distortion_oscillator.h:474-496, 507-530`

**Problem.** HalfSine's distorted phase is meant to be reflected at phi = 0.5, and the comment says 'At phi=0.5, phiDistorted=0.5', but the formula 1 - (phi - 0.5) * 2 gives 1.0 there. The output jumps by 1 - cos(pi d) at phi = 0.5 and by 1 - cos(2 pi d) at the wrap. ResSaw jumps by d at every wrap, because its window goes from 0 back to 1. Neither step is corrected.

**Consequence.** HalfSine at C4 has aliasing only 21 dB below the signal at distortion 0.5; at C6 -15.1 dB, with a line below the fundamental at -28.4 dBc. ResSaw at C6, distortion 1, keeps -17.9 dB even with its phase wrap repaired.

**Evidence.** line 478 '// At phi=0.5, phiDistorted=0.5', line 488 'phiDistorted = 1.0f - (phi - 0.5f) * 2.0f;'. With a 4-point PolyBLEP of the exact step heights: HalfSine C6 d = 0.5 -15.1 to -40.9 dB, d = 1 -17.1 to -43.6 dB; ResSaw C6 d = 1 -17.9 to -36.0 dB, C4 -24.4 to -49.8 dB; harmonics 1 to 5 of HalfSine change by less than 1.5 dB, so the sound is kept.

**Suggested fix.** phase_distortion_oscillator.h: keep the transfer functions and add polyBlep4 (core/polyblep.h) with dt = phase increment: in computeHalfSineOutput() add (1 - cos(pi d)) * polyBlep4(frac(phi + 0.5), dt) + (1 - cos(2 pi d)) * polyBlep4(phi, dt); in computeResonantSaw() add d * polyBlep4(phi, dt) on both paths. Cache the two cosines in setDistortion(). Correct the comment at line 478. Do it after the phase-wrap fix.

**Failing test.** TEST_CASE("PhaseDistortionOscillator: HalfSine and ResonantSaw steps are band-limited", "[PhaseDistortionOscillator][aliasing]") in dsp/tests/unit/processors/phase_distortion_oscillator_test.cpp: f0 = 1555 * 44100 / 65536, distortion 0.5 and 1.0; 65536-point Blackman-Harris FFT; REQUIRE the strongest bin between 30 Hz and f0 to be <= -55 dBc (today HalfSine -28 and -33 dBc).

**Sources.** J. Pekonen and others, DAFx-10, 2010, section 2 (read): each discontinuity needs a BLEP residual scaled to it

**Verification.** Round 1, confirmed: computeHalfSinePhase returns 1 - (phi - 0.5) * 2, which is 1.0 and not 0.5 at phi = 0.5 (phase_distortion_oscillator.h:474-496), so the output steps by 1 - cos(pi d) there and by 1 - cos(2 pi d) at the wrap; computeResonantSaw's window 1 - phi restarts at every wrap, and neither has a BLEP. A direct evaluation of the formula at f0 = 1046 Hz found HalfSine's strongest line below the fundamental at -27 dBc (d = 0.5) and -31 dBc (d = 1), close to the finding's figures. The spec's claim that non-resonant waveforms have no discontinuities (specs/_archive2_ phase-distortion spec.md:223) is wrong for HalfSine.

#### RUI-050 — PD Saw and Square at high distortion alias because the phase knee does not widen with pitch

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/processors/phase_distortion_oscillator.h:389-470`

**Problem.** At distortion 1 half a cosine is squeezed into d = 0.01 of the period at every pitch. Above about 440 Hz that is less than one sample, so the waveform is a naive saw or square. The class comment promises 'Automatic mipmap anti-aliasing via internal WavetableOscillator', but lookupCosine() always reads level 0, and a single cosine has nothing to band-limit anyway.

**Consequence.** Saw (the default PD waveform) at distortion 1, 44.1 kHz: aliasing -25.8 dB at C5, -19.8 dB at C6 and -15.2 dB at C7, with a line below the fundamental at -36.5 dBc (C6) and -29.4 dBc (C7). Square is the same within 3 dB.

**Evidence.** 'float d = 0.5f - (distortion_ * 0.49f);' has no pitch term; 'const float* table = cosineTable_.getLevel(0);'. With a floor d >= 3 * dt: Saw C6 -19.8 to -46.8 dB, C7 -15.2 to -43.9 dB, C5 -25.8 to -49.7 dB; harmonics 1 to 5 at C6 change by at most 1.1 dB.

**Suggested fix.** phase_distortion_oscillator.h computeSawPhase() and computeSquarePhase() (and computePulsePhase() for its duty): d = max(d, min(0.5, 3 * frequency_ / min(sampleRate_, 44100))). The 44100 cap keeps the same waveform at every host rate. At low notes (below 147 Hz for d = 0.01) nothing changes.

**Failing test.** TEST_CASE("PhaseDistortionOscillator: saw and square knees are band-limited at high pitch", "[PhaseDistortionOscillator][aliasing]") in dsp/tests/unit/processors/phase_distortion_oscillator_test.cpp: f0 = 1555 and 3111 * 44100 / 65536, distortion 1, Saw and Square; 65536-point Blackman-Harris FFT; REQUIRE the strongest bin between 30 Hz and f0 to be <= -50 dBc (today -27 to -37 dBc; the floor measures -57 dBc or better).

**Sources.** T. Stilson, J. Smith, 'Alias-Free Digital Synthesis of Classic Analog Waveforms', ICMC 1996 (read): a waveform with steps must be band-limited before sampling; V. Lazzarini and others, 'Adaptive Phase Distortion Synthesis', DAFx-09, 2009: not read beyond the abstract in a search result, host blocked; the 3 * dt floor is this audit's own measurement

**Verification.** Round 1, confirmed: phase_distortion_oscillator.h:391 and :411 set d = 0.5 - 0.49*distortion with no pitch term, and the adapter at selectable_oscillator.h:284-285 uses this oscillator. My own probe at distortion 1, 44.1 kHz reproduces the aliasing: Saw -25.8 / -19.8 / -15.3 dB at C5 / C6 / C7, worst line below f0 -36.5 / -29.4 dBc at C6 / C7, and Square about the same. It needs a high distortion setting and high notes.

#### RUI-052 — The Hall's bass decays 2 to 5 times faster than Size asks for: a 40 Hz DC blocker in the loop is not counted in the decay (R-220 fix incomplete)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/effects/fdn_reverb.h:231-232`

**Problem.** Each of the eight loops runs a first-order high-pass with R = 1 - 250 / fs, which is a -3 dB point of 250 / (2 pi) = 39.8 Hz. One pass lasts about 15 ms, so the filter acts about 66 times per second. Its small loss above 40 Hz multiplies: 0.42 dB per pass at 125 Hz is 28 dB/s, and 0.1 dB per pass at 250 Hz is 7 dB/s, while a 10 s tail may only lose 6 dB/s. Jot's rule gives each delay line a total gain of -60 dB * M * T / T60(f), so every filter in the loop counts. The R-220 fix compensates only the filter's passband gain of 2 / (1 + R) and its test measures the broadband T60 only. The Plate uses a 5 Hz blocker that acts once per half-loop and has no such loss.

**Consequence.** The Hall tail turns thin: on long settings everything below about 500 Hz dies first and the last seconds hold only mids and highs. The Damping control cannot explain or correct this, because it acts on the treble only. The factory Hall presets (Size 0.03 to 0.12) lose about 30 percent of the decay at 125 Hz.

**Evidence.** dcBlockR_ = 1.0f - (250.0f / static_cast<float>(sampleRate)); Measured on the real FDNReverb (48 kHz, 200 ms noise burst, Damping 0, Mod Depth 0, T60 from the Schroeder integral -5 to -25 dB per octave band). Size 1.0 (target 10 s): 63 Hz 2.07 s, 125 Hz 3.67 s, 250 Hz 5.78 s, 500 Hz 7.77 s, 1 kHz 9.30 s, 4 kHz 9.90 s. Size 0.5 (target 5.25 s): 63 Hz 1.46 s, 125 Hz 2.46 s, 250 Hz 3.64 s, 4 kHz 5.21 s. Size 0.12 (target 1.64 s): 63 Hz 0.67 s, 125 Hz 1.18 s. The same header with a 5 Hz blocker: Size 1.0 gives 7.86 / 9.41 / 9.77 / 9.82 s at 63 / 125 / 250 / 500 Hz; Size 0.5 gives 4.58 / 5.11 / 5.14 / 5.18 s.

**Suggested fix.** dsp/include/krate/dsp/effects/fdn_reverb.h, prepare(): set the blocker to 5 Hz as the Plate does, dcBlockR_ = 1.0f - static_cast<float>(2.0 * std::numbers::pi * 5.0 / sampleRate). The (1 + R) / 2 normalisation in setParamsInternal() follows by itself. Keep the existing test 'FDNReverb: DC blocker removes DC offset from reverb tail at multiple sample rates' green and correct its comment. This lengthens the bass tail of existing Hall patches, which T6.10 tuned to keep their old sound, so ask the user first: change all patches, or keep 40 Hz for states written before the new state version.

**Failing test.** dsp/tests/unit/effects/fdn_reverb_test.cpp, TEST_CASE("FDNReverb: octave T60 at 125 Hz to 1 kHz follows Size at damping 0", "[effects][fdn][fdn_reverb]"): Size 0.5 and 1.0 at 44.1 and 48 kHz, 200 ms noise burst, T60 with TestUtils::makeOctaveBand and schroederT60; REQUIRE each of the 125, 250, 500 and 1000 Hz octaves to be within 15 percent of 0.5 + 9.5 * size. Today 125 Hz reads 2.46 s against 5.25 s and 3.67 s against 10 s.

**Sources.** Julius O. Smith III, 'Physical Audio Signal Processing', W3K Publishing, 2010, section 'Delay-Line Damping Filter Design' (20 log10 |H_i| = -60 M_i T / T60(w), credited there to Jot); Julius O. Smith III, 'Physical Audio Signal Processing', W3K Publishing, 2010, section 'Achieving Desired Reverberation Times'

**Verification.** Round 1, confirmed: dcBlockR_ = 1 - 250/fs (fdn_reverb.h prepare) acts on every pass of every line, and setParamsInternal compensates only its passband gain (1+R)/2. My probe at damping 0 reads T60 at 125 Hz of 2.75 s at Size 0.5 (target 5.25) and 4.53 s at Size 1 (target 10), and 2.20 / 3.91 s at 63 Hz. The '~40 Hz' comment documents the corner, not its effect on the decay.

#### RUI-053 — The Hall has far too few resonances for the decay times it now offers: single notes ring or vanish in the tail

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/effects/fdn_reverb.h:93`

**Problem.** The eight lines are 3.1 to 16.6 ms long. Together with the in-loop diffuser delays the network holds 5794 samples at 48 kHz (0.121 s), which is 0.12 modes per Hz, or one resonance every 8.3 Hz. Schroeder's rule M >= 0.15 * T60 * fs needs 0.15 s of delay per second of T60, so this network is dense enough only up to T60 = 0.8 s. Size now sets T60 from 0.5 to 10 s (R-220), so at Size 0.5 (5.25 s) the network is 6.5 times and at Size 1 12 times too short. Above that limit the response is a set of separate narrow peaks.

**Consequence.** With Mod Depth 0 (the default) the Hall sounds metallic and its level depends strongly on the note: one key leaves a loud ringing tail and its neighbour almost none. Notes a semitone apart can differ by more than 30 dB in reverb level.

**Evidence.** kRefDelays[8] = {149, 193, 241, 307, 389, 491, 631, 797}; the diffuser delays add 2556 samples and each of the 40 reads one sample. Measured transfer function of the real class (44.1 kHz, Damping 0.3, 200 to 400 Hz, 0.25 Hz grid). Standard deviation of |H| in dB: Hall 8.8 at Size 0.12, 10.1 at Size 0.5 and 10.4 at Size 1, against 5.57 for a dense (Rayleigh) reverb; Plate 5.1, 5.8 and 7.1 at Size 0, 0.5 and 1. Wet level of the 12 semitones from 200 Hz at Hall Size 0.5: -2, 1, -5, -13, -23, -9, -2, -35, 0, -3, -8, +11 dB relative to the mean power; Plate Size 0.5: -8 to +3 dB.

**Suggested fix.** Needs a user ruling, because it changes the sound of every Hall patch. dsp/include/krate/dsp/effects/fdn_reverb.h: lengthen kRefDelays to mutually prime lengths of about 30 to 100 ms (sum about 0.5 s, dense enough to T60 = 3.5 s), raise the 20 ms clamp in prepare() to match, and keep the short diffuser steps for echo density; or go to 16 lines. Keep the old table for states older than the new state version. A smaller step without a new topology is to run a small fixed line modulation at Mod Depth 0, which smears the peaks.

**Failing test.** dsp/tests/unit/effects/fdn_reverb_test.cpp, TEST_CASE("FDNReverb: the response is dense enough at long decay times", "[effects][fdn][fdn_reverb]"): 20 s impulse response at Size 0.5, Damping 0.3, mix 1, 44.1 kHz; |H| from 200 to 400 Hz on a 0.25 Hz grid; REQUIRE the standard deviation of 20 log10 |H| to be at most 7 dB. Today it reads 10.05 dB; the Plate reads 5.82 dB.

**Sources.** Julius O. Smith III, 'Physical Audio Signal Processing', W3K Publishing, 2010, section 'Mode Density Requirement' (M >= 0.15 T60 fs, after Schroeder and Logan, whose own papers were not opened); Jon Dattorro, 'Effect Design, Part 1: Reverberator and Other Filters', J. Audio Eng. Soc. 45(9), 1997, sections 1.1 and 1.5 (eigentone density, and the caveat that it is not a hard and fast rule)

**Verification.** Round 1, confirmed: kRefDelays (149..797 at 48 kHz, fdn_reverb.h:93) plus four short diffuser steps give about 0.12 s of loop delay, while Size asks for up to 10 s, far past Schroeder's 0.15*T60 rule. My probe reads a standard deviation of |H| from 200 to 400 Hz of 8.8 / 10.1 / 10.4 dB at Size 0.12 / 0.5 / 1 against 5.65 dB for the Plate, with semitone levels down to -36 dB of the mean. I found no decision accepting this.

#### RUI-054 — Reverb Freeze does not sustain when Mod Depth is above 0: the interpolated reads drain the treble on every pass

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/effects/fdn_reverb.h:363-364`

**Problem.** Freeze bypasses damping, decay gain and DC blocker so that the loop is lossless, but the tank modulation keeps running. The modulated delays are then read at fractional positions with a cubic interpolator, which is a low-pass (about -0.5 dB at 10 kHz halfway between two samples at 48 kHz). In the Hall four of the eight lines pay this loss about 66 times per second; in the Plate the two modulated tank allpasses do (reverb.h lines 757 and 797). Dattorro recommends allpass interpolation for these taps, because its gain is 1 at all frequencies.

**Consequence.** A frozen reverb goes dull within seconds as soon as Mod Depth is not 0, although the manual says that the tail 'sustains indefinitely'. The amount hardly depends on Mod Depth: 15 percent already gives nearly the full loss. Outside Freeze the same loss shortens the Hall's treble decay: at Size 0.5 and Damping 0, Mod Depth 10 percent cuts the 12 kHz T60 from 5.21 to 3.07 s.

**Evidence.** if (lfoExcursionPerChannel_[i] != 0.0f) { delReads[i] = delayBufReadCubic(i, delayF); } runs in Freeze too. Measured level change from 1 s to 10 s / 60 s after Freeze (48 kHz, 2 s of noise, 0.5 Hz). Hall, Mod Depth 0.15: 4 kHz -2.3 / -9.3 dB, 8 kHz -12.9 / -28.0 dB, 12 kHz -20.9 / -35.5 dB. Plate, Mod Depth 0.15: 8 kHz -2.7 / -10.3 dB, 12 kHz -8.2 / -23.7 dB. With Mod Depth 0 both hold every band within 0.1 dB for 60 s.

**Suggested fix.** While frozen, fade the modulation out, so that the reads land on whole samples and the loop is exactly lossless. reverb.h setParams(): modDepthSmoother_.setTarget(freeze_ ? 0.0f : modDepth); processOneSample() already skips the LFO below 0.0001. fdn_reverb.h: lfoMaxExcursion_ has no smoother, so ramp an excursion scale to exactly 0 over about 50 ms when freeze_ turns on and back to 1 when it turns off, multiply it into lfoExcursionPerChannel_, and advance it per sample so the render stays independent of the block size. Ask the user first: a frozen tail then stands still. The alternative that keeps the movement is an allpass-interpolated read of the modulated lines.

**Failing test.** dsp/tests/unit/effects/fdn_reverb_test.cpp and reverb_test.cpp, TEST_CASE("Freeze holds the treble with modulation on", "[effects][freeze]"): 48 kHz, Size 0.6, Damping 0.3, Mod Depth 0.5, Mod Rate 0.5 Hz, 2 s of noise, then Freeze and silence; REQUIRE the 8 kHz octave RMS at 9.5 to 10.5 s to be within 1 dB of the RMS at 0.5 to 1.5 s. Today the Hall reads -13.2 dB and the Plate -3.0 dB.

**Sources.** Jon Dattorro, 'Effect Design, Part 1: Reverberator and Other Filters', J. Audio Eng. Soc. 45(9), 1997, sections 1.3.2 (sound held in the tank indefinitely) and 1.3.7 (linear or, better, allpass interpolation of the modulated taps); Jon Dattorro, 'Effect Design, Part 2: Delay-Line Modulation and Chorus', J. Audio Eng. Soc. 45(10), 1997, section 4.3 (an interpolator is a time-varying low-pass filter)

**Verification.** Round 1, confirmed: Freeze bypasses damping and the DC blockers in fdn_reverb.h processBlock, but the LFO keeps running and reads with non-zero excursion use delayBufReadCubic (line 363). My probe, 1 s to 10 s after Freeze at depth 0.15: Hall 8 kHz -12.5 dB and 12 kHz -17 dB, Plate -2.7 and -8 dB; depth 0 holds 0.0 dB. MANUAL.md:931 says the tail sustains indefinitely; the default depth is 0.

#### RUI-055 — The reverb Diffusion knob does nothing when the type is Hall, and the Hall has no input diffusion at all

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/effects/fdn_reverb.h:536`

**Problem.** FDNReverb reads ReverbParams::diffusion only to store the last finite value; no coefficient depends on it. The four Hadamard diffuser steps sit inside the feedback loop, behind the output taps, although the class comment draws them before the loop. So the input enters the eight lines undiffused, and the first pass reaches the output as four single echoes per channel between 3 and 17 ms. Dattorro places the input diffusers in front of the tank for this reason: otherwise the recirculation can be heard as cyclic events, mainly on percussive sounds.

**Consequence.** The knob stays visible and automatable for the Hall, and the manual promises 'Density of early reflections', but moving it changes nothing. Several factory Hall presets set it to 0.8 to 0.9 without effect.

**Evidence.** keepFinite(params.diffusion, appliedParams_.diffusion); is the only use of diffusion in the processing code of fdn_reverb.h (a search finds one more hit, a comment at line 173). In processBlock() the output is summed from delReads[] (step 11), which are read before the diffuser (step 6). editor.uidesc places ReverbDiffusion without regard to the reverb type.

**Suggested fix.** User ruling between two options. (a) Wire it: in fdn_reverb.h processBlock(), send preDelayed through four series allpasses before fdnApplyFeedbackSIMD, with the Plate's input lengths (142, 107, 379, 277 at 29761 Hz, scaled) and coefficients 0.75 * diffusion and 0.625 * diffusion, smoothed; buffers sized in prepare(); states older than the new version keep the undiffused input. (b) Disable or hide the knob while the type is Hall and say so in the manual. Correct the class comment in both cases.

**Failing test.** For option (a): dsp/tests/unit/effects/fdn_reverb_test.cpp, TEST_CASE("FDNReverb: Diffusion changes the early response", "[effects][fdn][fdn_reverb]"): impulse responses at diffusion 0 and 1, all else equal; REQUIRE the largest absolute difference in the first 50 ms to be above 0.01 and the peak of the first 20 ms to be lower at diffusion 1. Today the two renders are bit-identical.

**Sources.** Jon Dattorro, 'Effect Design, Part 1: Reverberator and Other Filters', J. Audio Eng. Soc. 45(9), 1997, section 1.3.1 and Fig. 1

**Verification.** Round 1, confirmed: fdn_reverb.h uses params.diffusion only in keepFinite (line 536), and my probe renders at diffusion 0 and 1 are bit-identical; the diffuser steps sit inside the loop behind the output taps. I found no controller gating of the knob for the Hall, MANUAL.md:930 promises an effect, and specs/_archive_/125-dual-reverb/spec.md scenario 4 and FR-027 say diffusion applies to both types.

#### RUI-056 — Mixer Spectral Shift copies bins without a phase correction: one tone comes out as a cluster spaced 86 Hz apart, with a step at every hop (R-182 made the knob reach this code)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/spectral_morph_filter.h:688-712, 736-755`

**Problem.** applySpectralShift moves magnitude and phase of bin round(k / ratio) to bin k. The phase still advances by the old frequency per hop, so the shifted partial lands on old frequency + n * fs / hop, not on the shifted frequency; duplicate or dropped bins also deform the lobe.

**Consequence.** Shift in semitones gives neither the pitch shift of the formula nor the fixed frequency offset the manual describes, but tones tied to the 86 Hz hop rate, the same for every note, with clicks when shifting down: 220 Hz at -12 gives 133.9 and 47.8 Hz, at +7 gives 306.2 and 392.3 Hz.

**Evidence.** spectral_morph_filter.h:702 `shiftedPhases_[outBin] = spectrum.getPhase(srcBin);`. Measured, FFT 1024, 44.1 kHz, share of energy within 3.5 Hz of the shifted partials: sine 220 and 440 at -12, -5, +7, +12: 0.0 %; saw 0.3 to 4.8 %; +3: 0 to 80 %. Hop-edge curvature 1632x the median at -12 (sine 220). A scratch version with a peak-region shift and rotation plus sqrt-Hann windows reads 96.7 to 100 % at all ten settings, curvature 1.0 to 1.3x.

**Suggested fix.** Ask the user first: MANUAL.md calls the control 'not pitch-shifting, inharmonic, metallic', so the present character may be wanted; then the synthesis window of the Spectral Morph finding (which cuts the steps to 1.4-25x) is the whole fix. Otherwise in SpectralMorphFilter::applySpectralShift: find the local maxima of the magnitude, give each the bins up to the midpoint to the next one, take w = e + wrap(phase - previousPhase - e) at the peak (e = 2 pi peak hop / N), accumulate rotation += w * (ratio - 1) per region (looked up at the peak bin in the previous frame's per-bin rotation), move the region by sh = lround(d) bins, d = w N / (2 pi hop) * (ratio - 1), and multiply it by e^{j (rotation + pi (d - sh))}, adding into the output bins. Pre-allocate previousPhase, rotation and two accumulators in prepare(); clear them in reset().

**Failing test.** TEST_CASE("SpectralMorphFilter spectral shift moves a tone to the shifted frequency", "[processors][spectral-morph]") in dsp/tests/unit/processors/spectral_morph_filter_test.cpp: FFT 1024, 44.1 kHz, morph 0, sine 220 and 440, shifts -12, -5, +3, +7, +12; REQUIRE at least 95 % of the energy within 3.5 Hz of f * 2^(st/12).

**Sources.** J. Laroche, M. Dolson, New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects, IEEE WASPAA 1999, section 3.5 (region multiplied by Z_u = e^{j dw R}, accumulated from frame to frame) - read in full text

**Verification.** Round 1, confirmed: spectral_morph_filter.h:697-703 copies magnitude and phase from bin round(k/ratio) with no phase accumulation, so a tone keeps its old per-hop advance and lands on f + n*fs/hop (220 Hz at -12 gives 133.9 / 47.8 Hz, which the arithmetic reproduces). MANUAL.md:224 promises a fixed-amount shift with metallic character, which this is not either, so the user should decide whether the present sound is wanted; it needs Spectral Morph mode and a nonzero Shift.

#### RUI-057 — Formant Preserve in Phase Vocoder mode lowers the harmony by 4 to 9 dB: it divides by an envelope measured on the stretched spectrum

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp:663-687`

**Problem.** The correction is originalEnvelope / envelope(shifted magnitudes). The cepstral envelope is a mean of the log spectrum, and the stretched spectrum has wider lobes (shifting up) or an empty top at the log floor (shifting down), so its mean differs for reasons that have nothing to do with formants. Transposing the one measured envelope gives the gain without a second estimate.

**Consequence.** Switching Formant Preserve on changes the level of the harmony voices: at +7 and +12 semitones they drop 4 to 9 dB for A2 and A3 (25 dB for F5 at +12).

**Evidence.** pitch_shift_processor.cpp:666 `formantPreserver_.extractEnvelope(shiftedMagnitude_.data(), shiftedEnvelope_.data());`. Measured on a three-formant harmonic tone, power of the partials to 4 kHz against the true envelope, off / on: 110 Hz +7: -1.4 / -5.9 dB; +12: -6.0 / -12.6 dB; 220 Hz +12: -3.0 / -10.5 dB; 698 Hz +12: +0.2 / -24.9 dB. With gain = E(target bin) / E(source bin) inside the region shift of the Phase Vocoder finding: 110 Hz +7 -0.3 dB, +12 -1.5 dB, 220 Hz +7 0.0 dB, mean error per partial under 1 dB for 110 and 220 Hz. The 1.5 ms cepstral order itself is adequate to about 400 Hz.

**Suggested fix.** Do it with the Phase Vocoder finding: in PhaseVocoderPitchShifter::processFrame apply clamp(originalEnvelope_[target] / max(originalEnvelope_[source], 1e-10), 0.01, 100) to every copied bin, and drop shiftedEnvelope_ for the locked path.

**Failing test.** TEST_CASE("Formant preservation keeps the level of the shifted voice", "[processors][pitch][formant]") in dsp/tests/unit/processors/pitch_shift_processor_test.cpp: PhaseVocoder, harmonic tone at 110 and 220 Hz with amplitudes from a fixed three-resonance envelope, shifts -7, +7, +12, formant preserve on; REQUIRE the summed power of the shifted partials below 4 kHz within 3 dB of the envelope sampled at their frequencies.

**Sources.** A. Roebel, X. Rodet, Efficient spectral envelope estimation and its application to pitch shifting and envelope preservation, DAFx 2005, section 4 and eq. (6) (cepstral order P <= R / (2 dF)), and the discussion of the cepstrum as the mean-square fit of the log spectrum - full text, relevant sections read

**Verification.** Round 1, confirmed: pitch_shift_processor.cpp:664-682 divides originalEnvelope_ by a cepstral envelope re-measured on the stretched magnitudes. My probe (three-formant harmonic tone, Phase Vocoder) gives, off / on: 110 Hz +7 -2.0 / -6.8 dB, +12 -5.6 / -13.2 dB; 220 Hz +12 -4.2 / -12.3 dB; 698 Hz +12 -3.1 / -28.4 dB. Downward shifts of 7 semitones are barely affected, and it needs Phase Vocoder mode with Formant Preserve on.

#### RUI-058 — Simple and Granular pitch modes leak the unshifted note above +12 semitones: the outgoing tap reaches the end of its range in the middle of the fade

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp:42-48, 136-140`

**Problem.** The crossfade lasts crossfadeLength samples while the outgoing tap moves ratio - 1 samples per sample and has only crossfadeLength samples left. Above ratio 2 it hits the clamp at minDelay_ and then replays the input at its original pitch for the rest of the fade. PitchSyncGranularShifter was corrected for this (`Above one octave up ... shorten the fade`), these two were not.

**Consequence.** A harmony voice set to +16 to +24 semitones (or a scalic interval above an octave) in the default Simple mode, or in Granular, carries the played note at -27 to -6 dB in bursts; for some notes at +24 the played note is the loudest partial of the harmony voice.

**Evidence.** pitch_shift_processor.cpp:45 `const float crossfadeRate = 1.0f / crossfadeLength;` (Simple) and :139 (Granular), against :235 `std::max(1.0f, std::abs(delayChange)) / crossfadeLength` (PitchSync). Measured level of the input frequency in the output re input, Granular / Simple / PitchSync: +12 -70 / -48 / -60 dB; +16 -33 / -27 / -60; +19 -21 / -18 / -60; +24 -6 / -10 / -60. Granular +24 of E3: strongest partial 164.9 Hz (the input).

**Suggested fix.** dsp/include/krate/dsp/processors/pitch_shift_processor.cpp: SimplePitchShifter::process advance crossfadePhase_ by crossfadeRate * std::max(1.0f, std::abs(delayChange)) (delayChange changes per sample there); GranularPitchShifter::process `crossfadeRate = std::max(1.0f, std::abs(delayChange)) / crossfadeLength`. Ratios up to 2 are unchanged. CROSS-PLUGIN: Iterum and Seraphis users of the shifter.

**Failing test.** TEST_CASE("Simple and Granular shifters do not leak the unshifted input above an octave", "[processors][pitch]") in dsp/tests/unit/processors/pitch_shift_processor_test.cpp: 0.5 sine at 164.81, 220 and 440 Hz, +16, +19, +24 semitones; REQUIRE the output amplitude at the input frequency below -35 dB re input. Today -6 dB at +24.

**Verification.** Round 1, confirmed: pitch_shift_processor.cpp:45 and :139 use a fade rate of 1/crossfadeLength while the tap moves ratio-1 samples per sample with only crossfadeLength left, and the clamp at :103 parks it at minDelay_; PitchSync scales the rate at :235. My probe reproduces the input-frequency leak: Simple -27 / -18 / -10 dB and Granular -33 / -21 / -6 dB at +16 / +19 / +24, against below -46 dB at +12. It affects only intervals above an octave.

#### RUI-059 — Formant Preserve does nothing in Simple, Granular and Pitch Sync modes, although the manual has no such limit and presets rely on it

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.h:1445-1449`

**Problem.** setFormantPreserve reaches only phaseVocoderShifter; no time-domain shifter has any formant processing, while the header says the setting works in Granular and PhaseVocoder modes and Ruinae shows the toggle in every mode.

**Consequence.** In three of the four modes, the default Simple included, the toggle has no effect. The factory presets that set it with Granular or Pitch Sync ('keeps the vowel intact under transposition') get the plain shifted formants.

**Evidence.** pitch_shift_processor.h:1448 `pImpl_->phaseVocoderShifter.setFormantPreserve(enable);` is the only forward; header comment 'Only effective in Granular and PhaseVocoder modes'; tools/ruinae_preset_generator.cpp:2617-2618, 4543-4544, 6601-6602 set it with modes 1 and 3; MANUAL.md: 'When enabled, preserves vocal formants during pitch shifting'.

**Suggested fix.** Ruinae editor: dim the Formant Preserve toggle unless Pitch Mode is Phase Vocoder (a visibility / enable watcher on kHarmonizerPitchShiftModeId in the controller, per window), say so in MANUAL.md and the parameter tooltip, and correct the header comment. Do not switch the affected presets to Phase Vocoder without the user's word: it adds 116 ms of latency to the harmony.

**Failing test.** TEST_CASE("Formant Preserve is enabled only in Phase Vocoder mode", "[controller][harmonizer]") in the Ruinae controller tests: open the editor, set Pitch Mode to each of the 4 values, REQUIRE the toggle's mouse-enabled state equals (mode == 2).

**Verification.** Round 1, confirmed: pitch_shift_processor.h:1445-1449 forwards the setting only to the phase-vocoder shifter, although the comment at :260 names Granular too. I found no mode-dependent dimming of the toggle in the controller or at editor.uidesc:3028, and MANUAL.md:893 states no mode limit. Factory presets set it with Granular or PitchSync (ruinae_preset_generator.cpp:2617-2618, 4543-4544, 6601-6602), where it does nothing.

#### RUI-060 — Spectral Tilt (the vertical axis of the morph pad and a mod destination) does nothing in Crossfade mode, the default; 32 factory presets route modulation to it there

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:556-594`

**Problem.** mixTilt_, the per-voice tilt offset and the engine's all-voice tilt reach only spectralMorph_->setSpectralTilt(), inside the `mixMode_ == MixMode::SpectralMorph` branch. The crossfade path has no tilt, and neither the editor nor the manual says that the axis and the destination depend on the mode.

**Consequence.** In the default mixer mode, moving the pad up or down or routing a source to Spectral Tilt is silent. 34 authored routes in 32 presets are dead: Rusted Circuit, Glitch Step, Frozen Time, Grain Scatter, Chaos Machine, 3x5x7 Evolving, Particle Storm, Dreamscape, Ferric Storm, Additive Sub, Glass Shimmer, Dorian Cascade, Folded Scream, Velocity Canvas, Half Time Crush, Vox Automata (3 routes), Spectral Chop, Bitrot, Aurora Bell, Regal Fanfare, Grain Reactor, Spectral Slide, Euclidean Bells, Arp Tilt Cascade, Inharmonic Bells, Chaos Wind, Benjolin Drift, Living Harmonics, Dark Matter, Warm Analog, Ratchet Bell, Spectral Wash.

**Evidence.** `if (mixMode_ == MixMode::SpectralMorph && spectralMorph_) { ... spectralMorph_->setSpectralTilt(std::clamp(mixTilt_ + heldSpectralTiltOffset_, -12.0f, 12.0f));`; mixTilt_ has no other reader. Setting each of the 34 routes back to default leaves the preset render bit-identical.

**Suggested fix.** User ruling: (A) make tilt work in Crossfade too, with a first-order tilt (a low and a high shelf around 1 kHz) on the mix in RuinaeVoice::processBlock that is skipped bit-exactly at 0 dB/oct, its gain updated on the grid tick like heldSpectralTiltOffset_; this changes the 32 presets and any project with a non-zero tilt, so it needs a state-version gate. (B) leave the DSP, dim the pad's vertical axis and the destination in Crossfade mode, state the limit in MANUAL.md, and re-route or drop the 34 routes in tools/ruinae_preset_generator.cpp.

**Failing test.** For A: TEST_CASE("Spectral Tilt is audible in Crossfade mode", "[integration][mixer]") in plugins/ruinae/tests/integration/param_flow_test.cpp: saw C3, mixer mode Crossfade, kMixerTiltId 0.0 against 1.0; REQUIRE the spectral centroid to rise by more than 20 %. For B: a generator-side case in plugins/ruinae/tests/unit/factory_preset_audio_test.cpp that REQUIREs no preset in Crossfade mode to hold an active route to Spectral Tilt.

**Verification.** Round 1, confirmed: mixTilt_ is read only inside the SpectralMorph branch (ruinae_voice.h:556-594) and the default mode is CrossfadeMix (ruinae_voice.h:2218), so the XY pad's vertical axis (editor.uidesc:3859-3861) and the tilt destinations are silent by default. plugins/ruinae/MANUAL.md:215 describes the axis with no mode limit, and I found no decision saying otherwise. A script over tools/ruinae_preset_generator.cpp also found 32 presets that use tilt without selecting Spectral Morph.

#### RUI-061 — Twelve arpeggiator presets modulate from Arp Pitch while their arp runs in MIDI mode, where that source never moves

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/ruinae_preset_generator.cpp:106`

**Problem.** The Arp Pitch source is fed only when the operating mode is Mod or MIDI+Mod (the modSource flag of Processor::applyArpEvent, processor.cpp:317). The generator's arp helper sets operatingMode = 1 (MIDI), and these presets never raise it to 3, although they define Arp Pitch routes.

**Consequence.** 16 routes are dead, among them the named idea of the preset in several cases: Acid Line 303, Ring Sequence, Vapor Arp, 3x5x7 Evolving, Arp Chaos Matrix (3 routes), Arp FX Depth (2), Spectral Ratchet, Arp Morph Sequence (2), Pulse Climb, Swing Vox, Ratchet Bell, Sync Ratchet.

**Evidence.** `s.arp.operatingMode = enabled ? 1 : 0;` (generator:106) and `if (modSource) { engine_.setExternalSourceValue(0, static_cast<float>(evt.note) / 127.0f); }` (processor.cpp:317). Setting each route to default leaves the render bit-identical (audibility probe, 4 s arp line plus 1 s release).

**Suggested fix.** tools/ruinae_preset_generator.cpp: set s.arp.operatingMode = 3 (MIDI+Mod) in the 12 presets and regenerate them. PRESET-IMPACT: their filter, morph, effect mix and arp feel start to follow the line, so ask the user and re-check levels and the MIDI goldens (Arp Chaos Matrix also modulates gate length and swing, Arp FX Depth modulates Spice). Routes of Vapor Arp, Spectral Ratchet, Ratchet Bell and the second one of Arp Morph Sequence aim at Spectral Tilt and also depend on the mixer mode.

**Failing test.** TEST_CASE("Factory presets with an Arp Pitch route run the arp in a mode that feeds it", "[presets]") in plugins/ruinae/tests/unit/factory_preset_audio_test.cpp: for every factory preset, load the state; if any mod-matrix slot with a non-zero amount has source Arp Pitch, REQUIRE the arp operating mode to be Mod or MIDI+Mod.

**Verification.** Round 1, confirmed: setArpEnabled sets operatingMode=1 (tools/ruinae_preset_generator.cpp:105-106) and the Arp Pitch source is fed only in Mod or MIDI+Mod (processor.cpp:443 and 317). None of the 12 named presets raises the mode (generator lines 9064, 9179, 9249 set 1), so their 16 Arp Pitch routes stay at 0.

#### RUI-062 — Four factory presets with a Euclidean trance gate do not gate: the generator sets hits and rotation but leaves all steps at 1.0

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `tools/ruinae_preset_generator.cpp:3611-3613`

**Problem.** The processor plays only the 32 step levels and never reads the gate's Euclidean parameters; Choppy Texture, Euclidean Bells, Modulation Maze and Rossler Riot set euclideanEnabled, hits and rotation without writing a level for any rest.

**Consequence.** The gate is switched on and never closes, so the rhythm these presets are built on (E(5,8), E(7,16), E(5,16), E(5,8)) is missing.

**Evidence.** `s.tranceGate.euclideanEnabled = 1; s.tranceGate.euclideanHits = 5; // E(5,8)` with no step levels; switching the whole trance gate off leaves all four renders bit-identical. Ids 608, 609 and 610 are bit-identical at every value.

**Suggested fix.** tools/ruinae_preset_generator.cpp: add a helper setGateEuclidean(s, hits, steps, rotation) that sets the three fields and writes stepLevels from EuclideanPattern::generate (1.0 on hits, 0.0 on rests), and use it in the four presets; regenerate and check their levels. Should the user prefer that the processor applies the Euclidean parameters itself, this generator change is not needed. PRESET-IMPACT: ask first.

**Failing test.** TEST_CASE("Factory presets with a Euclidean trance gate have closed steps", "[presets][trance-gate]") in plugins/ruinae/tests/unit/factory_preset_audio_test.cpp: for every factory preset with the trance gate and its Euclidean switch on and hits < steps, REQUIRE the number of steps with level 0 among the first numSteps to equal steps - hits.

**Verification.** Round 1, confirmed: Choppy Texture (tools/ruinae_preset_generator.cpp:3605-3613), Euclidean Bells, Modulation Maze and Rossler Riot set the Euclidean fields but write no stepLevels, so every step stays 1.0 and the processor plays only levels (processor_params.cpp:695-699): the enabled gate never closes. Fractal Grid writes its own non-zero levels and is not counted; opening the editor would not silence rests either, because the view preserves them.

#### RUI-063 — Chaos oscillator: the Coupling knob has no effect because the oscillator gets no input to couple to

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/chaos_oscillator.h:525`

**Problem.** Coupling only scales an external input sample, and the adapter renders with osc_.processBlock(output, numSamples), so that input is always 0.

**Consequence.** The OSC A and OSC B Coupling knobs (ids 126 and 226) are on the panel and automatable but silent; MANUAL.md promises 'How tightly the chaos output is coupled to the oscillator frequency'. 16 factory presets set them, for instance Chaos Garden, Chaos Machine, Lorenz Choir, Rossler Riot and Xenoform.

**Evidence.** `float couplingForce = coupling_ * externalInput;` and oscillator_adapters.h:433 `osc_.processBlock(output, numSamples);`. Measured with oscillator type Chaos: both ids bit-identical at every value.

**Suggested fix.** User ruling: (A) give the adapter's ChaosOscillator a sine at the note frequency as its external input whenever Coupling is above 0 (bit-exact at 0), which is what the manual describes and pulls the orbit towards the note; scale it per attractor so that 1.0 stays stable; the 16 presets change. (B) remove the knob from both Chaos templates in editor.uidesc and from the manual, and keep the parameter id for old states.

**Failing test.** For A: TEST_CASE("Chaos Coupling changes the sound", "[ruinae-voice][osc-params]") in plugins/ruinae/tests/unit/vst/voice_osc_param_test.cpp: OSC A Chaos, note A2, render 1 s with Coupling 0 and with 1; REQUIRE a maximum sample difference above 0.01, all samples finite and the peak below 2.

**Verification.** Round 1, confirmed: coupling_ only multiplies the external input (chaos_oscillator.h:525), which processBlock sets to 0 when extInput is null (chaos_oscillator.h:436-441), and the adapter calls osc_.processBlock(output, numSamples) (oscillator_adapters.h:433). My probe gave a maximum difference of exactly 0 between Coupling 0 and 1. The DSP spec intends an external input (specs/_archive2_/026-chaos-attractor-oscillator/spec.md:223-226), yet plugins/ruinae/MANUAL.md:158 presents the knob as audible.

#### RUI-064 — Ring modulator Stereo Spread does nothing: the voice runs the ring modulator in mono

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:2039`

**Problem.** Spread offsets the right channel's carrier and is audible only in RingModulator's stereo path; the voice is mono and always calls the one-buffer processBlock.

**Consequence.** A knob on the Ring Mod panel (id 564) with the manual text 'Stereo decorrelation between left and right channels' is silent. Ten presets set it: Glass Shimmer, Vox Automata, Formant Sea, Xenoform, Clangourous, Anvil Ring, Ferric Storm, Ring Pulse, Fractal Grid, Glossolalia.

**Evidence.** `ringMod_->processBlock(buffer, numSamples);` is the only process call on ringMod_. Measured with distortion type 6, drive 0.6: id 564 bit-identical at every value, L/R correlation unchanged.

**Suggested fix.** User ruling: (A) remove the knob from the Ring Mod template in editor.uidesc and the manual row, keeping the parameter id for old states; (B) use it across voices: offset each voice's carrier by +spread or -spread for alternate voice indices, which widens chords through the existing voice pan without a stereo voice path. A fully stereo voice from the distortion on would double the cost of the DC blocker, gate and VCA stages.

**Failing test.** For B: TEST_CASE("Ring Stereo Spread detunes the carriers of neighbouring voices", "[ruinae-engine][distortion]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: two voices, ring modulator in note-track mode, voice pan spread 1; REQUIRE spread 1 to lower the L/R correlation against spread 0. For A: an editor.uidesc check that no control uses tag DistortionRingStereoSpread.

**Verification.** Round 1, confirmed: The voice calls only the mono processBlock (plugins/ruinae/src/engine/ruinae_voice.h:2039), which first resets the carrier target to the unspread frequency (dsp/include/krate/dsp/processors/ring_modulator.h, mono processBlock), overriding the -spread target setStereoSpread set, so the knob is inert in both Free and NoteTrack modes. Only the stereo overload uses the offset; the control is shown (editor.uidesc:1530), plugins/ruinae/MANUAL.md:436 promises decorrelation, and 10 generator presets set it.

#### RUI-065 — Ring modulator's sine carrier is renormalised as a circle although its orbit is an ellipse, which adds tones 28 to 43 dB below the signal

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/processors/ring_modulator.h:450-457`

**Problem.** The magic-circle recursion s += e*c, c -= e*s keeps s^2 + c^2 + e*s*c constant, not s^2 + c^2. Every 1024 samples the code divides by sqrt(s^2 + c^2), whose value depends on where on the ellipse the phasor happens to be, so the carrier's amplitude steps about 47 times a second and the step grows with the carrier frequency.

**Consequence.** The default Sine carrier gets false inharmonic partials close to each ring-mod product, heard as roughness on high notes; the error is largest exactly where the tone is otherwise clean.

**Evidence.** `const float r = std::sqrt(s * s + c * c); if (r > 0.0f) { s /= r; c /= r; }`. Measured, sine input, note-track ratio 2, 48 kHz: worst off-grid line -43.4 dB (C4, at 277 Hz), -32.1 dB (C6, 1032 Hz), -27.8 dB (C7, 6260 Hz) relative to the strongest partial, the same at drive 0.25 and 0.75. The saw carrier of the same set-up reads -55 dB.

**Suggested fix.** ring_modulator.h, tickSineCarrier: use the recursion's own invariant, r2 = s * s + c * c + epsilon * s * c (positive for epsilon < 2), and divide by sqrt(r2). The start state s = 0, c = 1 already has r2 = 1. Changes the sound only by removing the steps; Ruinae is the only plugin that uses the class.

**Failing test.** TEST_CASE("RingModulator sine carrier has constant amplitude", "[ring_modulator]") in dsp/tests/unit/processors/ring_modulator_test.cpp: 48 kHz, carrier sine 4186 Hz in free mode, amplitude 1, input constant 1.0, 2 s. Skip 4096 samples, take 32768 samples with a Blackman-Harris window and REQUIRE every spectral line farther than 10 Hz from the carrier to be at least 70 dB below it.

**Verification.** Round 1, confirmed: ring_modulator.h:446-457 runs s+=e*c, c-=e*s (updated s), whose invariant is s^2+c^2+e*s*c, yet every 1024 samples it divides by sqrt(s^2+c^2), so the carrier amplitude steps by up to about e/4 (under 1% at 277 Hz, far more at several kHz) about 47 times a second. The probe results (audit2_accuracy-results.txt:276-286) read -43.4 / -32.1 / -27.8 dB for the Sine carrier, consistent with that size, and neither the code nor the earlier audit addresses it.

#### RUI-066 — Tape delay Wear is inaudible: its wow and flutter change the level by at most 1.3 % and never the pitch

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** measured | **At:** `dsp/include/krate/dsp/systems/character_processor.h:715-725`

**Problem.** Wow and flutter are applied as a gain, 1 + wow*0.02 + flutter*0.01, and TapeDelay limits the depths to Wear*0.5 and Wear*0.3. Full Wear is therefore a tremolo of +-1 % plus +-0.3 % and some hiss; tape speed variation should move the delay time and so the pitch of the echoes.

**Consequence.** The Wear knob (id 1627) does nothing a listener can hear while a note sounds. 19 presets author it for movement, for instance Foldbeast ('wow/flutter grime on the tail'), Attractor Storm, Dub Chamber, Tape Shuffle and Degauss Drift. Iterum's Tape mode uses the same code.

**Evidence.** `const float wow = wowLfo_.process() * wowDepth_ * 0.02f; // Max 2% variation ... // Apply wow/flutter modulation to amplitude (simplified) ... buffer[i] *= tapeModulation_[i];` and tape_delay.h:832 `character_.setTapeWowDepth(wear_ * 0.5f);`. Measured, Tape delay mix 0.5, feedback 0.5, Wear 0 to 1: level 0.002 dB, centroid 0.01 %, band distance 0.02 dB, envelope depth 0.0008, peak pitch 0.0 cents.

**Suggested fix.** User ruling first (it changes 19 Ruinae presets and Iterum's Tape mode): in TapeDelay::process (tape_delay.h, the per-sample loops that read motor_.process()) multiply currentDelayMs by 1 + m, where m is a wow LFO at currentWowRate_ plus a flutter LFO at about 6 Hz, with the time depth chosen so that full Wear gives about +-15 cents of wow and +-5 cents of flutter (cents = 1731 * 2 pi * rate * m * delay seconds, so divide by rate and delay time), and leave the amplitude part as it is. Wear 0 must stay bit-exact. Keep motor inertia and the head clamp at maxDelayMs_.

**Failing test.** TEST_CASE("TapeDelay Wear modulates the pitch of the echo", "[tape-delay][wear]") in dsp/tests/unit/effects/tape_delay_test.cpp: 48 kHz, one head, mix 1, feedback 0, motor speed 300 ms, 1 kHz sine for 4 s; track the instantaneous frequency of the output over the last 3 s. REQUIRE a peak deviation above 5 cents at Wear 1 and below 0.1 cents at Wear 0.

**Verification.** Round 1, confirmed: processTape only multiplies the buffer by 1 + wow*0.02 + flutter*0.01 (character_processor.h:715-725) with depths wear*0.5 and wear*0.3 (tape_delay.h:832-833), so about +-1.3 % gain, and the head times come from motor_.process() alone (:631-638). Spec 024 (User Story 2) requires audible pitch wobble from Wear. The probe row for id 1627 reads 0.02 dB band distance and 0.0 cents; Wear still raises the hiss level.

#### RUI-067 — Chaos Sync does not follow the note value: 1/4 at 120 BPM swings 16 times a second (Lorenz) or 4.9 times (Rossler) instead of 2

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/chaos_mod_source.h:244-249`

**Problem.** updateTempoSyncSpeed computes the note's rate in Hz and uses that number as the attractor's speed multiplier. Speed 1 is not one swing per second: it is about 7.6 swings per second for Lorenz and 2.4 for Rossler.

**Consequence.** With Sync on and a Note Value shown, the modulation runs about 8 times (Lorenz) or 2.4 times (Rossler) too fast, and the two types disagree with each other at the same note value.

**Evidence.** `tempoSyncSpeed_ = beatsPerSecond / beatsPerNote;` then `float effectiveSpeed = tempoSync_ ? tempoSyncSpeed_ : speed_;`. Measured maxima per second of the output at 44.1 kHz: Lorenz speed 1: 7.58, speed 2: 16.09; Rossler speed 1: 2.40, speed 2: 4.93. 1/4 at 120 BPM sets speed 2.

**Suggested fix.** chaos_mod_source.h, updateTempoSyncSpeed: divide by the model's mean swing rate at speed 1 (new per-model member set in updateModelParams: Lorenz 7.6, Rossler 2.4, other models 1) before the clamp, lower the clamp's floor for the synced speed so slow notes still fit, and call it from setModel. Saved projects with Chaos Sync on change speed, so ask the user for a ruling first; no factory preset uses Chaos Sync. Disrumpo shares the source.

**Failing test.** TEST_CASE("ChaosModSource synced swings once per note value on average", "[processors][chaos]") in dsp/tests/unit/processors/chaos_mod_source_test.cpp: tempo sync 1/4 at 120 BPM, count local maxima over 60 s for Lorenz and Rossler, CHECK the mean rate is 2.0 per second within 15 %.

**Verification.** Round 1, confirmed: updateTempoSyncSpeed stores the note rate in Hz and updateAttractor uses it directly as the attractor speed multiplier (chaos_mod_source.h:244-253), and speed 1 is not 1 Hz. My probe at 1/4 and 120 BPM counted 16.08 maxima per second for Lorenz and 4.93 for Rossler (7.58 and 2.40 at speed 1), against a note rate of 2. I saw no spec defining Sync as a bare speed multiplier, and the UI pairs it with a Note Value (specs/_archive2_/053-mod-source-dropdown/spec.md:89).

#### RUI-068 — Synced Sample & Hold and Random never align to the beat: their clock ignores transport start and song position

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/systems/modulation_engine.h:279-282`

**Problem.** On transport start the engine retriggers only LFO 1 and LFO 2. Ruinae's Sync for S&H and Random only converts the note value into a rate in Hz; the phase keeps the value it had from free running before playback (and stands still while the source is not routed). Nothing reads projectTimeMusic.

**Consequence.** With S&H Sync at 1/4 or 1/8 the steps fall at a fixed but arbitrary distance from the beat, a different one each time playback starts. The three factory presets made for tempo-locked steps (tools/ruinae_preset_generator.cpp:732, 794, 1514) step off the grid.

**Evidence.** `if (ctx.isPlaying && !wasPlaying_) { lfo1_.retrigger(); lfo2_.retrigger(); }` and processor_params.cpp:532-533 `float rateHz = (delayMs > 0.0f) ? (1000.0f / delayMs) : 4.0f; engine_.setSampleHoldRate(rateHz);`. Measured with ModulationEngine, S&H at 2 Hz (1/4 at 120 BPM, one beat = 22050 samples): first step after play at sample 22080 with no idle time before, 17024 after 5000 idle samples, 13056 after 9000.

**Suggested fix.** Add setPhase(double) to SampleHoldSource and RandomSource and a synced note length in beats to ModulationEngine (setSampleHoldSyncBeats / setRandomSyncBeats, 0 = free; forwarded by RuinaeEngine and set in Processor::applyTempoDependentParams). In processPiece, when a length is set and ctx.isPlaying turns true (or the song position jumps) with ctx.projectTimeMusicValid, set the phase to frac(projectTimeMusic / beats); without a valid position set it to 0. Free-rate mode and Disrumpo stay as they are.

**Failing test.** TEST_CASE("Synced Sample and Hold steps on the beat after transport start", "[integration][modmatrix]") in plugins/ruinae/tests/integration/mod_source_pipeline_test.cpp: S&H Sync 1/4 at 120 BPM routed to Global Filter Cutoff, run 0, 5000 and 9000 idle samples with the transport stopped, start it at ppq 0, CHECK each of the first four changes of getGlobalModOffset lies within 128 samples of a multiple of 22050; the same for Random.

**Verification.** Round 1, confirmed: Transport start retriggers only lfo1_ and lfo2_ (modulation_engine.h:278-283), and Sync for S&H and Random is only a note-to-Hz conversion (processor_params.cpp:525-552). SampleHoldSource keeps its free-running phase_ and advances it only while routed (sample_hold_source.h:72-79, modulation_engine.h:335-337), so synced steps land at an arbitrary offset from the beat.

#### RUI-069 — Synced S&H and Random run off tempo at long and very short note values because the rate is clamped to 0.1-50 Hz

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/sample_hold_source.h:127`

**Problem.** The synced rate goes through the same clamp as the free Rate knob. Any note value longer than 10 s (4/1 below 96 BPM, 4/1 dotted below 144 BPM) plays at 0.1 Hz and 1/64 triplet above 125 BPM at 50 Hz. Chaos Sync has the same kind of clamp at 0.05 to 20.

**Consequence.** S&H or Random synced to 4/1 at 90 BPM steps every 10.0 s instead of 10.67 s and drifts by one beat per step.

**Evidence.** `void setRate(float hz) noexcept { rate_ = std::clamp(hz, kMinRate, kMaxRate); }` with `kMinRate = 0.1f`, `kMaxRate = 50.0f`; random_source.h setRate is the same. Processor::applyTempoDependentParams passes `1000.0f / delayMs`; 4/1 = 16 beats at 90 BPM = 10667 ms = 0.094 Hz.

**Suggested fix.** sample_hold_source.h and random_source.h: widen the clamp in setRate to 0.005-200 Hz. The free Rate parameter is already limited to 0.1-50 Hz by sampleHoldRateFromNormalized and the state loader, so only synced rates change. Check Disrumpo's own rate mapping, which calls the same setter.

**Failing test.** TEST_CASE("Sample and Hold synced to 4/1 at 90 BPM steps every 16 beats", "[integration][modmatrix]") in plugins/ruinae/tests/integration/mod_source_pipeline_test.cpp: set S&H Sync with note value 4/1 at 90 BPM, render 35 s, CHECK the distance between changes of the routed offset is 10.667 s within 5 ms.

**Verification.** Round 1, confirmed: processor_params.cpp:523-548 passes 1000/delayMs to setSampleHoldRate / setRandomRate, which clamp to [0.1, 50] Hz (sample_hold_source.h:127, random_source.h:129). The dropdown offers 4/1T, 4/1 and 4/1D (note_value.h:175-177), so 4/1 at 90 BPM runs at 0.1 Hz (10.0 s) instead of 10.667 s; only extreme note values are affected.

#### RUI-070 — Pitch Follower Confidence below 30 % takes the detector's 'nothing found' default of 50 Hz for a detected pitch

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/pitch_follower_source.h:132-138`

**Problem.** PitchDetector reports its default period (50 Hz) whenever the best correlation is below its own fixed 0.3 threshold. updateTarget only compares the confidence with the user's threshold, so with Confidence at 0 to 30 % those default readings count as a real 50 Hz note.

**Consequence.** Lowering Confidence to track weaker pitches makes the output dip towards 0 on exactly those pitches, and at 0 % the route falls to its bottom at every silence instead of holding the last note.

**Evidence.** `if (conf >= confidenceThreshold_ && freq > 0.0f) { lastValidValue_ = hzToModValue(freq); }` and pitch_detector.h `// No valid pitch detected - use default  detectedPeriod_ = defaultPeriod_;`. Measured: 440 Hz for 0.5 s then silence: value 0.530 then 0.000 at Confidence 0, held at 0.547 at 0.1, 0.2 and 0.5. Held 185 Hz sine (expected 0.260): 0.125-0.190 at Confidence 0, 0.175-0.253 at 0.2, 0.260-0.261 at 0.5.

**Suggested fix.** pitch_follower_source.h, updateTarget: require `detector_.isPitchValid() && conf >= confidenceThreshold_`, so a default reading never becomes the target.

**Failing test.** TEST_CASE("PitchFollowerSource at confidence 0 holds the last pitch in silence", "[processors][pitch_follower]") in dsp/tests/unit/processors/pitch_follower_source_test.cpp: confidence 0, 440 Hz for 0.5 s, silence for 0.5 s, CHECK getCurrentValue() == Approx(0.53).margin(0.05). Today it reads 0.000.

**Verification.** Round 1, confirmed: pitch_follower_source.h:136 gates only on the user's threshold, while pitch_detector.h:274 accepts a period only at a correlation of 0.3 or more and otherwise reports the default period. My probe: at Confidence 0, a 440 Hz tone reads 0.530 and falls to 0.000 in silence; at 0.2 and 0.5 it holds 0.529. It only occurs with Confidence set below the 0.3 threshold, not at the default 0.5.

#### RUI-F101 — Trance Gate runs out of step between voices when the first sounding voice itself is retriggered or stolen

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `plugins/ruinae/src/engine/ruinae_engine.h:1754-1787`

**Problem.** dispatchPolyNoteOn picks the gate sync source before allocation as the lowest-index active voice. When the allocator then gives the new note that same voice (same-note retrigger, or a steal of it), the source equals the target and the sync is skipped, although other voices still sound. voice.noteOn() has reset that voice's gate to step 0. finishHardSteal has the same test for a Hard steal. The next note then syncs to the restarted voice, so it joins the wrong phase too.

**Consequence.** With the gate at a free rate, or tempo-synced while the transport is stopped, repeating the lowest-slot note of a held chord, or stealing its voice with a full pool, splits the chord into two gate patterns with a constant offset. With Tempo Sync on and the transport running, the host position realigns the voices.

**Evidence.** Code: `if (voices_[i].isActive()) { syncSourceVoice = static_cast<int>(i); break; }` and `if (syncSourceVoice >= 0 && std::cmp_not_equal(syncSourceVoice, event.voiceIndex))`. Harness at 48 kHz, 8 Hz, 16 steps, 3-note chord at step 3 with 4000 samples to the next step: after noteOff(60) / noteOn(60) voice 0 is at step 0 with 5744 samples left, voices 1 and 2 at step 3 with 3680 left. Retriggering 64 next moves voice 1 to step 0 as well, voice 2 stays at step 3. A Hard and a Soft steal of voice 0 with polyphony 3 give the same split.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_engine.h, dispatchPolyNoteOn: choose the source per NoteOn event, as the first active voice whose index is not event.voiceIndex and that is not itself in a Hard-steal fade; store that index in steal.syncSource for a queued note. If only the target voice sounds, leave the gate restarted as today.

**Failing test.** TEST_CASE("RuinaeEngine: a retriggered or stolen first voice keeps the chord's trance gate phase", "[ruinae-engine][trance-gate]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: gate on, tempoSync false, 8 Hz, 16 steps; hold 60, 64, 67 for 20000 samples; noteOff(60), render 64, noteOn(60), render 256; REQUIRE getVoice(0).getTranceGateCurrentStep() == getVoice(1).getTranceGateCurrentStep(). Sections: Hard and Soft steal of voice 0 with polyphony 3.

**Verification.** Round 1, confirmed: ruinae_engine.h:1755-1761 takes the first active voice as gate source before allocation, and :1782-1786 (and :1840 for a Hard steal) skips the sync when that voice is also the target, although RuinaeVoice::noteOn always resets its gate (ruinae_voice.h:352). The host realignment at ruinae_engine.h:831 needs a playing transport, and TranceGate::syncToMusicalPosition returns early without tempoSync, so free-rate or stopped-transport chords stay split.

#### RUI-F102 — MPE: the expression sent with a note-on is lost when the note steals a voice in Hard mode (the default)

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `plugins/ruinae/src/engine/ruinae_engine.h:1825-1846`

**Problem.** During the 2 ms Hard-steal fade the queued note's noteId is already stamped on the fading voice, so setNoteExpression applies the new note's tuning, volume and brightness to the victim. finishHardSteal then calls voices_[i].reset() and noteOn(), both of which set the expression back to neutral, and restores only the noteId and the key.

**Consequence.** With a full pool, a note whose tuning, volume or brightness expression arrives with its note-on (or up to 2 ms later) plays untuned, at neutral volume and brightness, until the host sends another value. The fading victim also takes the new note's tuning for the 2 ms.

**Evidence.** Code: `voices_[i].reset(); voices_[i].noteOn(noteProcessor_.getFrequency(note), steal.velocity); voices_[i].setNoteId(noteId); voices_[i].setMidiNote(midiNote);`. Harness, polyphony 1, noteOn(64, 100, id 2) over a held note, then tuning +12 st, volume value 0.1 and brightness 0.9 for id 2, render 4800 samples: Hard gives tuning 0.0, volume 1.0, brightness 0.5; Soft gives 12.0, 0.4, 0.9.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_engine.h: add expression tuning, volume and brightness (neutral defaults 0, 1, 0.5) to HardStealFade. In setNoteExpression, when hardSteals_[i].remaining > 0 for the voice that holds the noteId, store the value there and leave the fading voice alone (look the voice up by noteId without requiring isActive() in that case). In the NoteOn branch of dispatchPolyNoteOn that queues a note, set the three fields to neutral. In finishHardSteal apply them with setExpressionTuning / Volume / Brightness after noteOn().

**Failing test.** TEST_CASE("MPE: expression sent with a note-on survives a Hard steal", "[integration][mpe][noteid]") in plugins/ruinae/tests/integration/mpe_test.cpp: polyphony 1, Hard; noteOn(60, id 1), render, noteOn(60 + 4, id 2) with tuning +12 st at the same sample, render 200 ms; REQUIRE the measured pitch is that of note 76 within 1 %, as with Soft.

**Verification.** Round 1, confirmed: The queued note's id is stamped on the still-active fading voice (ruinae_engine.h:248-253), so setNoteExpression (:304-306) applies to the victim, and finishHardSteal calls reset() and noteOn(), which neutralise the expression and restore only id and key (:1835-1839). Expressions apply at the next 64-sample tick (processor_midi.cpp:92-103), which lands inside the 2 ms fade for one sent with the note-on; it needs a full pool in Hard mode.

#### RUI-F103 — A smoothed voice route starts each note from the value of the last note that voice played

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/voice_mod_router.h:96-99`

**Problem.** The per-route smoother state is cleared only by prepare() and RuinaeVoice::reset(). RuinaeVoice::noteOn() resets the filter, distortion, levels and LFO of an idle voice, but never calls resetSmoothing(). A note on a reused voice therefore glides from the previous note's Velocity, Key Track or envelope contribution. On a fresh voice the same route glides from 0. This is separate from RUI-010 (held offsets of the first cell): it lasts for the whole smoothing time and is there with that fixed.

**Consequence.** With Smooth above 0 on a per-voice Velocity or Key Track route, equal notes sound different depending on what the allocated voice played before, for up to about 100 ms after the attack. No factory preset sets Smooth on a voice route, so this affects user patches.

**Evidence.** Code in the router: `state = detail::flushDenormal(contribution + coefficients_[i] * (state - contribution));`; the only caller of resetSmoothing() is RuinaeVoice::reset() (ruinae_voice.h:246). Harness, Velocity -> Osc A Pitch, amount 1, Smooth 100 ms, one voice, each note after 500 ms of silence: velocity 1 on a fresh voice gives +0.01 st after 128 samples; velocity 1 after a velocity 127 note gives +22.6 st after 128 samples, +19.3 st after 10 ms and +2.8 st after 100 ms (target +0.19 st).

**Suggested fix.** dsp/include/krate/dsp/systems/voice_mod_router.h: add a flag set by a new snapSmoothingOnNextCompute(), which makes the next computeOffsets() set state = contribution for every active route. plugins/ruinae/src/engine/ruinae_voice.h, noteOn(): call it inside the `if (!isActive())` block, where the level smoothers also snap. A sounding voice keeps its state.

**Failing test.** TEST_CASE("RuinaeVoice: a smoothed voice route does not carry the previous note's value", "[ruinae-voice][modmatrix]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: Velocity -> OscAPitch, amount 1, smoothMs 100; play velocity 1.0, release until !isActive(), then noteOn with velocity 1/127 and render 128 samples; REQUIRE the OSC A pitch offset is within 0.5 st of its steady value.

**Verification.** Round 1, confirmed: The router's smoothed_ state is cleared only by prepare(), route changes and RuinaeVoice::reset() (ruinae_voice.h:246); noteOn() (:266-355) never calls resetSmoothing, and the engine calls voice.reset() only on engine reset and after a Hard steal, not when a voice ends. A reused idle voice therefore glides from its last note's contribution, audible only with Smooth above 0 on a per-voice route.

#### RUI-F104 — Changing Polyphony while notes sound moves every voice's pan in one sample and clicks

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `plugins/ruinae/src/engine/ruinae_engine.h:2114-2134`

**Problem.** setPolyphony calls recalculatePanPositions, which writes new normalized positions for all voices at once: the held ones spread over the new count, and the released excess voices jump to the centre. Only the spread amount is smoothed; the position itself is not. The R-033 test for a click-free reduction runs at Spread 0, where every voice is in the centre.

**Consequence.** With Stereo Spread above 0, turning or automating Polyphony during a chord or a tail gives a click and throws the sounding voices to other places in the image.

**Evidence.** Code: `voiceNormalizedPositions_[i] = normalizedPos; voicePanPositions_[i] = 0.5f + (normalizedPos - 0.5f) * stereoSpread_;`. Harness, PolyBLEP oscillator, filter 300 Hz, Spread 100 %, one held note in slot 1, Polyphony 8 to 2: largest sample step in the left channel 0.0103 before and 0.5726 at the change (ratio 55.6), and the left channel goes from peak 0.60 to 0. At Spread 0 the ratio is 1.0.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_engine.h: on a polyphony change keep the pan position of every voice that still renders and give the new position to a voice when its next note starts (in dispatchPolyNoteOn for an idle voice and in finishHardSteal). Keep the full recalculation for setStereoSpread, using each voice's own normalized position, and for voices that do not render.

**Failing test.** TEST_CASE("RuinaeEngine: a polyphony change does not move sounding voices", "[ruinae-engine][poly]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: Spread 1, polyphony 8, one held note in slot 1, setPolyphony(2); REQUIRE the largest sample-to-sample step in the 128 samples after the change is at most 1.5 times the largest step before it, in both channels.

**Verification.** Round 1, confirmed: setPolyphony calls recalculatePanPositions (ruinae_engine.h:350, 2114-2134), which rewrites voicePanPositions_ for all slots at once, and rendering reads it directly while Spread is not gliding (:2366), so sounding voices jump in one sample. It needs Spread above 0 and a Polyphony change while notes or tails sound; slot 0 stays put, so 'every voice' is slightly overstated.

#### RUI-F201 — Granular delay drops whole notes when Pitch is not 0 or Freeze is on: overlapping grains start on a fixed clock and cancel each other

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/granular_engine.h:296-303`

**Problem.** With Jitter 0 and Position Spray 0 (the defaults) every grain starts exactly 1/Density after the last one, at the same delay. For a grain whose playback rate differs from the write advance (Pitch not 0, or any frozen grain), consecutive grains then play the same partial with a fixed phase offset of f * (rate - writeAdvance) / Density cycles. Where that is near half a cycle, or any value that sums to zero over the overlap, the grains cancel. The gain 1 / max(1, envelopeSum) assumes that grains add in phase, so nothing makes up for it.

**Consequence.** As soon as Grain Size * Density is above about 2, the echo level depends on which note is played: at 200 ms and 20 g/s with Pitch +12 one semitone comes back at -0.1 dB and another at -71 dB. Chords lose notes, and each partial of a rich sound is hit differently. Freeze at Pitch 0 does the same. Raising Density or Grain Size, the normal way to smooth a granular delay, makes it worse. The factory preset Origami Cloud (Pitch +12, 120 ms, 20 g/s, no spray, no jitter) is affected by up to 6 dB.

**Evidence.** Code: 'effectivePositionMs += positionSpray_ * positionMs * rng_.nextUnipolar();' runs only if positionSpray_ > 0, and the scheduler adds 'interonsetSamples_' unchanged at jitter 0. Measured on GranularDelay alone, 44.1 kHz, delay 500 ms, feedback 0, 100 % wet, sine notes A3 to G#4, wet level against input in dB. Size 200 ms, density 20, pitch +12: -0.1 -12.6 -12.7 -0.7 -1.9 -10.2 -24.6 -35.0 -28.3 -71.5 -18.2 -5.3. Pitch -12: -82.3 to -0.6. Pitch +7: -35.1 to -0.9. Pitch +1: -12.6 to -0.2. Pitch 0 frozen: the same numbers as pitch +12. Size 500: down to -89.5. Size 120: -0.1 to -5.8. With about 20 ms of random start position (Position Spray 0.04 at 500 ms) the spread is only -3.3 to -4.8 dB for pitch +1, +12 and frozen; with Jitter 100 % it is -3.5 to -5.0 dB.

**Suggested fix.** granular_engine.h, GranularEngine::triggerNewGrain: after effectivePitch is quantized and 'reverse' is drawn, decide whether the grain is coherent: effectivePitch == 0 && !reverse && !frozen_ && positionSpray_ == 0. If it is not coherent, add a random start offset of 0 to 20 ms (20.0f * rng_.nextUnipolar(), further into the past only) to effectivePositionMs before the conversion to samples. Leave coherent grains untouched, so Pitch 0 stays at unity with an exact echo time. The remaining even loss of about 4 dB is the normalisation, see the finding about the level falling with Density; change both together. granular_filter.h has its own copy of this engine, and Iterum uses GranularEngine too: run both suites.

**Failing test.** TEST_CASE("GranularDelay: a pitched or frozen note keeps its level on every semitone", "[effects][granular-delay]") in dsp/tests/unit/effects/granular_delay_test.cpp: 44.1 kHz, delay 500 ms, size 200 ms, density 20, feedback 0, wet 1, jitter 0, spray 0. For pitch +12, -12, +7, +1, and pitch 0 with Freeze set at 3 s, play sines at the 12 semitones from 220 Hz for 8 s and take the wet RMS over seconds 4 to 8. REQUIRE that the spread between the loudest and the quietest semitone is below 4 dB (today 12 to 80 dB). Also REQUIRE that pitch 0 without Freeze stays within 0.2 dB of the input.

**Verification.** Round 1, confirmed: The mechanism is real on the used path: Ruinae defaults Jitter and Position Spray to 0 (delay_params.h:65, 68), GrainScheduler::process then adds interonsetSamples_ unchanged, triggerNewGrain uses the same position for every grain (granular_engine.h:299-303), and processGrain moves the read position by writeAdvance - playbackRate, so consecutive grains of a pitched or frozen read differ by a fixed phase; the gain 1/max(1, envelopeSum) in GranularEngine::process is right only for in-phase grains, and no comment or ruling I found documents the cancellation as intended. My own probe of GranularDelay (44.1 kHz, 500 ms, feedback 0, wet 1, sines A3 to G#4) reproduces the numbers: 200 ms / 20 g/s at +12 gives 0.0 to -71.5 dB, Freeze at pitch 0 the same, pitch 0 unfrozen 0.0 dB on every note, and Position Spray 0.04 or Jitter 30 % cuts the spread to 1.5 to 1.9 dB. The impact is narrower than high: the default 100 ms / 10 g/s (overlap 1) shows no note dependence at +12 or frozen (an even -4.3 dB), overlap 2 gives only a 3 dB spread, and deep nulls need an overlap of about 3 to 4 or more with both randomisers near 0. The nulls are deep for sine-like notes only: a 20-harmonic saw at 200 ms / 20 g/s spreads 8 dB, and the Origami Cloud settings (120 ms, 20 g/s, +12, ruinae_preset_generator.cpp:6947-6949) spread 5.7 dB for sines and 3.5 dB for a saw, at 30 % delay mix. It is an audible defect at raised Size x Density, not at the defaults or as lost notes in the named factory preset, hence medium.

#### RUI-F202 — Granular delay with Pitch and Feedback above 100 % ends in constant DC near full scale: its feedback loop has no DC blocker

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/effects/granular_delay.h:241-260`

**Problem.** Each pass through the loop shifts every partial in pitch, so the energy moves out of the audible range or decorrelates, but DC stays DC, and overlapping grains add it in phase at unity gain. With loop gain above 1 the DC part therefore wins and grows until the two tanh stages hold it. The other feedback path of this code base, FeedbackNetwork, runs a 10 Hz DC blocker in the loop (feedback_network.h:131-132, 239); GranularDelay has none.

**Consequence.** The intended self-oscillation turns into an inaudible constant offset: the wet signal goes silent, while up to 0.94 of DC times the mix goes on to the reverb and the limiter and takes the headroom from every later note, until Feedback is turned down.

**Evidence.** Code: 'feedbackL_ = limitedWetL;' then 'std::tanh(feedbackL_ * feedback * 0.5f) * 2.0f' is added to the input, with no high-pass between them. Measured, delay 250 ms, size 100 ms, density 20, one 3 s sine note of 261.6 Hz without any DC, mean / RMS over 1 s. Pitch -12, feedback 1.2: 0.251 / 0.285 at 5 s, 0.924 / 0.924 at 10 s, 0.944 / 0.944 from 20 s on. Pitch +7, feedback 1.2: 0.756 / 0.758 at 10 s, 0.944 / 0.944 at 20 s. Pitch -12, feedback 1.05: 0.416 / 0.418 at 30 s, 0.526 / 0.526 at 60 s. At pitch +12 and at pitch 0 it stays AC.

**Suggested fix.** granular_delay.h: add two DCBlocker members (krate/dsp/primitives/dc_blocker.h), prepare them at 10 Hz in prepare(), reset them in startIncrementalReset(), and store the blocked signal for the loop only: feedbackL_ = dcBlockerL_.process(limitedWetL), and the same for R. The audible wet output of the first echo stays unchanged.

**Failing test.** TEST_CASE("GranularDelay: pitched self-oscillation does not turn into DC", "[effects][granular-delay]") in dsp/tests/unit/effects/granular_delay_test.cpp: delay 250 ms, size 100 ms, density 20, feedback 1.2, pitch -12 and +7, 3 s of a 261.6 Hz sine at 0.5, then silence to 21 s. REQUIRE |mean| over the last second < 0.02 (today 0.944).

**Verification.** Round 1, confirmed: granular_delay.h:245-260 feeds the limited wet back with no high-pass, and grep finds no DC blocker in ruinae_effects_chain.h or ruinae_engine.h after the delay. My probe (sine burst, delay 250 ms, size 100, density 20) at feedback 1.2 ended in DC: mean/RMS 0.749/0.753 at pitch -12, -0.759/0.764 at +7 and 0.776/0.780 at +12 (so +12 is not immune). At feedback 1.05 the DC did not take over within 21 s, so the defect needs pitched grains and feedback near the top of the range.

#### RUI-F203 — A granular delay that is loaded, reset or switched to while Freeze is on stays silent: it freezes an empty buffer

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/granular_engine.h:103`

**Problem.** startIncrementalReset() clears the line and then snaps the freeze crossfade to 1 when frozen_ is set. From then on process() never writes, so there is nothing to play until the user turns Freeze off. If Freeze is set just after the reset, only the 50 ms fade is recorded, which is before the first note.

**Consequence.** The factory preset Vowel Ghost, whose comment calls the frozen granular cloud 'this patch's spatial identity', never plays any delay and only loses 30 % of its dry signal to the mix. Every project or preset saved with Freeze on opens that way, and so does a switch from Granular to another delay type and back, or a host that deactivates and reactivates the plugin.

**Evidence.** Code: 'freezeCrossfade_.snapTo(frozen_ ? 1.0f : 0.0f);' and 'const bool writes = (freezeAmount < 1.0f) || !frozen_;'. Preset: 's.delay.granularFreeze = 1;  // frozen grain cloud' (tools/ruinae_preset_generator.cpp:6633). Measured on RuinaeEffectsChain with that preset's delay values, mix 100 %, a 220 Hz sine at 0.5 for 10 s: wet RMS 0.000000 with Freeze on, whether it is set before or after the reset, and 0.251 with Freeze off. GranularDelay alone: 0.267 frozen with content, 0.000000 after reset() while frozen.

**Suggested fix.** granular_engine.h: add a state 'freeze armed'. In startIncrementalReset(), if frozen_ is set, snap the crossfade to 0 and arm it. setFreeze(true) on a line that has recorded nothing audible since its reset also arms instead of fading. While armed, process() keeps writing; at the first input sample above about -80 dBFS it starts a count of positionMs_ + grainSizeMs_ * max(1, playback rate) in samples, limited to the line length, and then starts the normal 50 ms freeze crossfade. setFreeze(false) clears the state. Freeze on a line with content stays as it is. The preset then plays what its comment says.

**Failing test.** TEST_CASE("RuinaeEffectsChain: Granular delay loaded with Freeze on captures the first notes", "[ruinae-fx][delay][granular]") in plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp: prepare at 44.1 kHz, reset, setDelayTypeDirect(Granular), enable the delay, time 500 ms, mix 1, size 140, density 14, setDelayGranularFreeze(true); feed 2 s of a 220 Hz sine, then silence. REQUIRE wet RMS over seconds 3 to 5 > 0.05 (today 0.0).

**Verification.** Round 1, confirmed: granular_engine.h:103 snaps the freeze crossfade to 1 when frozen_, and the write path (`writes` / `freezeAmount < 1.0f`) then never records; my probe with Freeze set before reset reads wet RMS 0.000000. Setting Freeze just after a reset only records the 50 ms fade before any note. The factory preset Vowel Ghost sets granularFreeze=1 (tools/ruinae_preset_generator.cpp:6633), so on a fresh load its delay is silent; a line that already holds audio would freeze that instead.

#### RUI-F205 — Granular Pitch stops working on long delays: grains that reach past the 5 s line play at the original pitch, or hold one sample when frozen

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/processors/grain_processor.h:143-145`

**Problem.** Position Spray can set a start position of up to twice the delay time, and a grain pitched down or reversed moves further back as it plays, but the line is prepared for 5 s and nothing limits the start position to it. Past the end, readLinear clamps the delay to a constant: while recording, that is playback at rate 1, so the grain sounds at the original pitch; while frozen, it holds one sample.

**Consequence.** With a 3 to 5 s delay (a slow synced note) and Position Spray, many of the grains ignore Pitch, and at 5 s Pitch -12 has no effect at all. Frozen reverse grains near the end turn into thumps with a large DC part.

**Evidence.** Code: 'const auto delaySamples = static_cast<float>(std::max(0.0, grain.readPosition));' has no upper bound; delay_line.h readLinear clamps to maxDelaySamples_; 'effectivePositionMs += positionSpray_ * positionMs * rng_.nextUnipolar()' (granular_engine.h:302). Measured, 440 Hz sine at 0.5, size 200, density 20, level at the unshifted 440 Hz, which should be empty: delay 2000, spray 100 %, pitch +12: -181 dB. Delay 3000, spray 100 %: -15.8 dB. Delay 4000, spray 100 %: -8.6 dB, against -38.4 dB at the shifted 880 Hz. Delay 5000, no spray, pitch -12: -6.2 dB at 440 Hz and -184 dB at 220 Hz. Frozen, delay 4800, size 500, reverse: mean of the output -0.16 to -0.22.

**Suggested fix.** granular_engine.h and grain_processor.h: pass the line length (delayL_.maxDelaySamples()) in GrainParams and, in initializeGrain, limit the start position to lineLength - max(0, grainSizeSamples * (writeAdvance - signedRate)), so that no grain leaves the line while it plays. Apply this after the floor for forward grains. Alternatively prepare the line longer than the 5 s setting, at the cost of memory.

**Failing test.** TEST_CASE("GranularDelay: grains keep their pitch at the longest delay", "[effects][granular-delay]") in dsp/tests/unit/effects/granular_delay_test.cpp: prepare(44100, 5), 440 Hz sine, size 200, density 20, jitter 1; (delay 5000, spray 0, pitch -12) and (delay 4000, spray 1, pitch +12). REQUIRE the level at 440 Hz over seconds 11 to 20 below -50 dB (today -6.2 and -8.6 dB).

**Verification.** Round 1, confirmed: granular_engine.h:302 adds spray on top of the position with no clamp to the 5 s line, initializeGrain has no upper bound, and DelayLine::readLinear clamps to maxDelaySamples_ (delay_line.h:397). My probe reproduces it: 3 s with full spray at +12 gives -16.0 dB unshifted 440 Hz (shifted -25.2), and 5 s at -12 gives -6.2 dB unshifted with no shifted tone. It needs delays above about 2.5 s with spray, or close to 5 s with down or reverse pitch.

#### RUI-F207 — Granular delay gets quieter as Density or Grain Size rises once Position or Pitch Spray is on

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/granular_engine.h:250-257`

**Problem.** The gain 1 / max(1, envelopeSum) is right only for grains that play the same audio in phase. Sprayed, pitched or reversed grains are uncorrelated and add in power, so dividing by the sum of the envelopes loses 10 * log10(overlap) dB or more.

**Consequence.** Density and Grain Size act as a volume control: a dense sprayed cloud, the usual reason to choose this delay, is up to 17 dB quieter than the plain echo. The loss applies on every feedback pass as well, so Feedback at 100 % dies away.

**Evidence.** Code: 'const float targetGain = 1.0f / std::max(1.0f, envelopeSum);'. Measured wet level of white noise against the input. Position Spray 100 %, size 500: -4.1 dB at 5 g/s, -7.0 at 10, -10.0 at 20, -13.9 at 50, -16.9 at 100. Size 100: -3.1 at 20 g/s and -9.9 at 100. Pitch Spray 30 %: the same within 0.2 dB. Without spray: 0.0 dB at every density with an overlap of 1 or more.

**Suggested fix.** granular_engine.h, process(): mark each grain coherent or not when it is triggered (coherent = pitch 0, forward, not frozen, no spray) and add up C = sum of envelope * amplitude over the coherent grains and P = sum of (envelope * amplitude)^2 over the others. Use targetGain = 1 / max(1, sqrt(C * C + P)). Plain echoes keep unity, sprayed clouds keep their power, and the level lost to Texture (-4.3 dB at 100 %) comes back once the overlap is above 1. It changes the level of the presets with spray, so the master gains of those presets need a check. Do it together with the finding about cancelling grains.

**Failing test.** TEST_CASE("GranularDelay: sprayed grains keep their level at every density", "[effects][granular-delay][level]") in dsp/tests/unit/effects/granular_delay_test.cpp: white noise, delay 500 ms, size 500 ms, Position Spray 1, density 10, 20, 50 and 100. REQUIRE the wet RMS within 2 dB of the input at each density (today -7.0 to -16.9 dB).

**Verification.** Round 1, confirmed: granular_engine.h process() sets gain = 1/max(1, sum of envelopes), and triggerNewGrain gives each grain its own delay or pitch under Position or Pitch Spray, so uncorrelated grains add in power and lose level once the mean overlap (density * size / 2) exceeds 1; Ruinae reaches this with delay type Granular (ruinae_effects_chain.h setDelayGranular*). The code comment justifies the law only for grains reading the same audio, and no ruling covers the sprayed case. No loss at the defaults (10 g/s, 100 ms, overlap 0.5); the quoted 14-17 dB needs size 500 ms at 50-100 g/s, which agrees with the power-sum estimate of about -15 dB.

#### RUI-F208 — Granular Pitch up folds the treble back as inharmonic tones: grains are read faster without a low-pass

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/processors/grain_processor.h:143-145`

**Problem.** A grain pitched up reads the line at 2 to 4 times the speed with plain linear interpolation. Everything above 11 kHz (+12) or 5.5 kHz (+24) passes the Nyquist frequency and folds back at almost full level.

**Consequence.** Bright high notes through the octave-up setting, which four factory presets use, gain tones that are not in the harmonic series, and the feedback shifts and folds them again on each pass.

**Evidence.** Code: 'delayBufferL.readLinear(delaySamples)' with the position moving by writeAdvance - playbackRate. Measured, 1760 Hz saw with 12 harmonics, pitch +12, size 200, density 20, jitter 50 %: folded harmonics at 19460 Hz -16.3, 15940 Hz -17.8, 12420 Hz -19.5, 8900 Hz -18.5, 5380 Hz -22.1 and 1860 Hz -21.8 dB against the 3520 Hz fundamental. An 8 kHz sine at pitch +24 returns at -4.8 dB, and all of it is the 12.1 kHz alias.

**Suggested fix.** granular_engine.h: keep a second pair of delay lines with the input low-passed for the octave-up range (cutoff about 0.45 * sampleRate / 2) and a third pair for two octaves up, written together with the main pair; a grain reads the pair that fits its playback rate. A cheaper form is one low-pass per channel on the feedback and input, with the cutoff set from the largest active rate. Measure the cost first.

**Failing test.** TEST_CASE("GranularDelay: pitch up does not fold the treble", "[effects][granular-delay][aliasing]") in dsp/tests/unit/effects/granular_delay_test.cpp: 1760 Hz saw with 12 harmonics, pitch +12, size 200, density 20, jitter 0.5. REQUIRE the energy within 15 Hz of 5380 Hz and of 8900 Hz below -40 dB against 3520 Hz (today -22.1 and -18.5 dB).

**Verification.** Round 1, confirmed: grain_processor.h processGrain reads both lines with readLinear at playbackRate = semitonesToRatio(pitch), and neither granular_engine.h nor granular_delay.h low-passes the input or feedback, so content above Nyquist/rate folds back nearly unattenuated. The cited aliases check out arithmetically (3520*7 folds to 19460 Hz, 3520*11 to 5380 Hz) at about the level of the source harmonics, and the octave-up Granular setting appears in four factory presets (ruinae_preset_generator.cpp:2149, 3921, 4216, 6949). It is audible mainly on bright high material with pitch up.

#### RUI-F301 — Typing a value into a host's parameter field sets almost every continuous parameter to its minimum or maximum

**Severity:** medium (reported as high) | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/controller/controller_param_display.cpp:130-136`

**Problem.** getParamStringByValue converts to physical units per pack, but getParamValueByString only forwards to the SDK default. The continuous parameters are registered as base Parameter, whose fromString is a bare scanFloat into the normalized value: no unit, no range, no curve. So '440 Hz' parses as 440 and clamps to 1.0, '-6.0 dB' clamps to 0.0, '50%' parses as 50 and clamps to 1.0. Affected packs: global (Master Gain, Width, Spread), OSC A and B, mixer (Position, Shift), filter, distortion, trance gate (Rate, Depth, Attack, Release, Phase Offset), amp / filter / mod envelopes, LFO 1 and 2, voice LFO, chaos mod, mod matrix (Amount, Smooth), global filter, delay, reverb, phaser, flanger, chorus, harmonizer, mono (Portamento), macros, rungler, settings (Pitch Bend Range, Tuning Reference), env follower, S&H, random, pitch follower, transient, arp (Free Rate, Gate Length, Swing, Slide Time, Spice, Humanize, Ratchet Swing). Trance-gate and arp step levels are RangeParameters of 0..1 shown in percent, so '50%' also becomes 100%. Mixer Tilt and the lists (exact entry text) parse correctly.

**Consequence.** A user who types a cutoff, time, level or percentage in the host's value field, or a host or controller that round-trips the text, gets the minimum or maximum instead of the typed value. Typing '50%' for a level or a feedback gives 100%.

**Evidence.** controller_param_display.cpp:134-135 '// Use default implementation for now / return EditControllerEx1::getParamValueByString(id, string, valueNormalized);'; vstparameters.cpp Parameter::fromString 'return wrapper.scanFloat (normValue);'. Disrumpo has the same defect: disrumpo/src/controller/controller.cpp:728-733 forwards to the SDK default. Iterum (iterum/src/controller/controller.cpp:537-567) parses only kGainId (dB) and the MultiTap parameters and uses the SDK default for the rest. Established by reading the code, not by running it.

**Suggested fix.** controller_param_display.cpp, Controller::getParamValueByString: for a parameter that is not a list, parse the leading number and its unit (k, s / ms, %, dB, st, ct, Hz, x), then invert the same formatter. Either add one parse*Param per pack next to its format*Param, using the existing *ToNormalized helpers, or bisect over getParamStringByValue, which is monotonic for these parameters. Clamp to 0..1, return kResultFalse for text with no number, and keep the SDK path for StringListParameter. A shared helper can serve Iterum and Disrumpo.

**Failing test.** TEST_CASE("Displayed parameter text parses back to the same value", "[controller][display]") in plugins/ruinae/tests/unit/controller_display_test.cpp: for every registered non-list parameter and v in {0, 0.25, 0.5, 0.75, 1}, feed getParamStringByValue(v) to getParamValueByString and require that the result displays the same text. Plus: '50%' for OSC A Level gives 0.5 and '-6 dB' for Master Gain displays -6.0 dB.

**Verification.** Round 1, confirmed: plugins/ruinae/src/controller/controller_param_display.cpp:130-136 only forwards to EditController::getParamValueByString (vsteditcontroller.cpp:101-112), which calls Parameter::fromString, a bare scanFloat into the normalized value (vstparameters.cpp:105-109); the continuous parameters are added through addParameter(title, units, ...) and so are base Parameters (global_params.h:92-124, filter_params.h:214-273, delay_params.h:360), while the formatters print dB, Hz, % and st (global_params.h:137-167, filter_params.h:289-325). So '-6.0 dB' for Master Gain returns -6 and '40%' for Delay Feedback returns 40, which Parameter::setNormalized clamps to 0 (silence) and 1 (feedback 1.2); nothing guards it, and neither the code comment ('for now') nor the earlier audit's fix plan documents it as a decision. The wording overstates slightly: the controller returns the unclamped number, and text whose number lies between 0 and 1 ('0.5 Hz') is taken as a normalized value rather than an end stop. Severity is medium, not high: only a host that offers typed values or round-trips text calls this path, editor.uidesc has no CTextEdit, the wrong value is visible at once and can be undone, and knobs, automation and state are unaffected. Traced by reading the code, not by running it.

#### RUI-F302 — Spectral Distortion's Spectral Curve menu names six of its nine curves wrongly: 'Hard Clip' plays a soft quintic, 'Diode' plays the hard clip

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/distortion_params.h:189-194`

**Problem.** The list is Tanh, Atan, Cubic, Hard Clip, Sine Fold, Tube, Diode, Fuzz, Bit Reduce. The voice casts the index straight to WaveshapeType, which is Tanh, Atan, Cubic, Quintic, ReciprocalSqrt, Erf, HardClip, Diode, Tube. Entries 3 to 8 therefore play Quintic, Reciprocal Sqrt, Erf, Hard Clip, Diode and Tube.

**Consequence.** The user picks Hard Clip and gets a soft saturation, picks Diode and gets the hard clip, picks Tube and gets Erf. Sine Fold, Fuzz and Bit Reduce do not exist in the DSP at all. The factory-preset generator was written against the wrong names too (tools/ruinae_preset_generator.cpp:3837 'spectralCurve = 8; // BitReduce').

**Evidence.** distortion_params.h:191-193 '{STR16("Tanh"), STR16("Atan"), STR16("Cubic"), STR16("Hard Clip"), STR16("Sine Fold"), STR16("Tube"), STR16("Diode"), STR16("Fuzz"), STR16("Bit Reduce")}'; ruinae_voice.h:1260 'setSaturationCurve(static_cast<WaveshapeType>(std::clamp(curve, 0, 8)))'; waveshaper.h:251-262 switch: Quintic, ReciprocalSqrt, Erf, HardClip, Diode, Tube.

**Suggested fix.** distortion_params.h, registration of kDistortionSpectralCurveId: rename entries 3 to 8 to Quintic, Reciprocal Sqrt, Erf, Hard Clip, Diode, Tube. Presets and projects store the index, so their sound stays the same. Do not reorder the DSP mapping.

**Failing test.** TEST_CASE("Spectral Curve menu names match WaveshapeType", "[controller][display]") in plugins/ruinae/tests/unit/controller_display_test.cpp: for each index i, the text of getParamStringByValue(kDistortionSpectralCurveId, i / 8.0) equals the name expected for static_cast<WaveshapeType>(i).

**Verification.** Round 1, confirmed: The menu at distortion_params.h:189-194 lists Tanh, Atan, Cubic, Hard Clip, Sine Fold, Tube, Diode, Fuzz, Bit Reduce, and ruinae_voice.h:1260 casts the index straight to WaveshapeType (waveshaper.h:50-60), so entries 3-8 play Quintic, ReciprocalSqrt, Erf, HardClip, Diode, Tube. The COptionMenu (editor.uidesc:1427) is bound to that parameter with no remapping found, and no ruling covers it. The effect is wrong labels on six of nine choices in the Spectral distortion; the sound of saved states is unaffected.

#### RUI-F303 — Additive oscillator Inharmonicity does nothing above 10 %: the knob shows 0 to 100 % and the DSP clamps at 0.1

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/osc_params.h:320-324`

**Problem.** The handler stores the normalized value 0..1 and the adapter passes it on unscaled, but AdditiveOscillator::setInharmonicity clamps the coefficient to kMaxInharmonicity = 0.1. Everything from 10 % to 100 % is the same sound, in both oscillators.

**Consequence.** Nine tenths of the knob is dead and the useful range is squeezed into the first tenth. Automation above 10 % has no effect, and factory presets set to 0.12 to 0.55 all play 0.1.

**Evidence.** osc_params.h:321-322 'params.additiveInharm.store(static_cast<float>(value)'; additive_oscillator.h:91 kMaxInharmonicity = 0.1f and :338 clamp(B, 0.0f, kMaxInharmonicity). Measured in specs/ruinae-audit-2/probes/audit2_audibility-params.csv, id 123: knob 0.25, 0.50, 0.75 and 1.00 all read -7.6 dB / 7117 Hz, knob 0 reads -7.4 dB / 3821 Hz; id 223 is the same.

**Suggested fix.** osc_params.h: make the parameter cover the DSP range 0..0.1 (handler value * 0.1, applyToController value / 0.1, load clamp kAdditiveInharm.hi = 0.1, formatter unchanged as percent of the range). State stores the plain coefficient, so old values above 0.1 clamp to what they already play and saved sounds do not change. Recorded host automation is the exception: it is normalized and will read a tenth of its old coefficient.

**Failing test.** TEST_CASE("Additive Inharmonicity is effective over its whole range", "[ruinae-voice][osc-params]") in plugins/ruinae/tests/unit/vst/voice_osc_param_test.cpp: render the Additive type through the parameter handler at 0.25, 0.5, 0.75 and 1.0 and require the frequency of a high partial to rise at every step.

**Verification.** Round 1, confirmed: processor_params.cpp:58 passes the 0..1 value unscaled, oscillator_adapters.h:311-316 forwards it, and additive_oscillator.h:338 clamps to 0.1, while osc_params.h:610 shows 0-100 percent. The probe rows 123 and 223 read identically from 0.25 to 1.0. Nine tenths of the knob is dead, and generator presets authored at 0.12-0.55 all play 0.1.

#### RUI-F305 — OSC Tune shows whole semitones but plays the fractions, so a knob reading '+0 st' can be up to half a semitone out of tune

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/osc_params.h:225-229`

**Problem.** Tune is a continuous parameter: the handler stores value * 48 - 24 unrounded and the voice uses the float. The formatter prints it with '%+.0f st', although cents have their own Detune knob.

**Consequence.** A mouse drag or automation that stops between semitones leaves the oscillator up to 50 cents off while the display shows an exact semitone. Example: normalized 0.51 displays '+0 st' and plays +48 cents.

**Evidence.** osc_params.h:227 'std::clamp(static_cast<float>(value * 48.0 - 24.0), -24.0f, 24.0f)'; :576 'snprintf(text, sizeof(text), "%+.0f st", value * 48.0 - 24.0)'; ruinae_voice.h setOscATuneSemitones 'oscATuneSemitones_ = std::clamp(semitones, -48.0f, 48.0f);' with no rounding.

**Suggested fix.** osc_params.h, formatOscParam, case kOscTuneOffset: print two decimals when the value is not a whole semitone. That keeps every saved sound. Rounding the handler to whole semitones would also match the display but would change existing automation glides.

**Failing test.** TEST_CASE("OSC Tune display shows the fraction that plays", "[controller][display]") in plugins/ruinae/tests/unit/controller_display_test.cpp: the text for normalized 0.51 is not '+0 st' and contains 0.48; the text for 0.5 is still '+0 st'.

**Verification.** Round 1, confirmed: The Tune parameter is continuous (osc_params.h:434), stored unrounded (225-229) and used as a float in pitch (ruinae_voice.h:884-886 and 2057), while osc_params.h:576 prints '%+.0f st'. The ArcKnob popup takes this text through getParamStringByValue (arc_knob.h:404, controller_param_display.cpp:57-60), so a dragged knob can show a whole semitone while up to 50 cents off. Double-click returns to exactly 0, and no documented decision asks for continuous tune with an integer display.

#### RUI-F401 — Phase Distortion Pulse is not a pulse: it is the Square waveform with softer edges and always a 50 % duty cycle

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-4 | **At:** `dsp/include/krate/dsp/processors/phase_distortion_oscillator.h:433-457`

**Problem.** computePulsePhase() is the same four-segment function as computeSquarePhase(); only the constant differs (0.45 instead of 0.49). 'duty' sets the length of both edges, not the time the wave spends high: the wave goes down during duty, stays low until phase 0.5, goes up during duty and stays high until 1. It is high for half the period at every distortion. The class comment and FR-008 promise a 'variable-width pulse' that narrows from 50 % to 5 %.

**Consequence.** PD Waveform Pulse gives no new sound: distortion x is sample for sample Square at distortion 0.918 x. It has odd harmonics only, so the thin, nasal pulse tone with even harmonics that the name promises can't be reached, and modulating PD Distortion gives no pulse-width movement. Two factory presets select Pulse.

**Evidence.** 'float duty = 0.5f - (distortion_ * 0.45f);' then 'if (phi < duty) ... else if (phi < 0.5f) phiPrime = 0.5f; else if (phi < 0.5f + duty)'. Measured at 100 Hz, 44.1 kHz: max |Pulse(d) - Square(0.45 d / 0.49)| = 0 for d = 0.25, 0.5 and 1; the output is above 0 for 50 % of the period each time; harmonics 1 to 4 at d = 1 are 0 / -160 / -9.7 / -161 dB. The published PD pulse with d = 0.05 has 0 / 0 / -0.1 / -0.2 dB. The two existing Pulse tests only check that THD is above 10 % and 0.5 %, which a square passes.

**Suggested fix.** phase_distortion_oscillator.h, computePulsePhase(): use the two-segment function of VPS equation (6), with dist = distortion_, v = 0.5 + 0.5 dist, w = 0.5 - 0.45 dist: phi' = v phi / w for phi < w, otherwise v + (1 - v)(phi - w) / (1 - w). It is a sine at 0 and the paper's pulse p = (0.05, 1) at 1, with no jump in between. Subtract the mean in computePulseOutput(), because a pulse has a large DC part (0.95 at dist 1): mean = w S / (2 pi v) - (1 - w) S / (2 pi (1 - v)) with S = sin(2 pi v), and 1 - w at v = 1; cache it when distortion or the knee changes. The first segment holds up to a full cosine cycle, so the knee floor of RUI-050 must be 6 v dt here, not 3 dt (full pulse at C6: aliasing -11.8 dB without a floor, -41.8 dB with 6 dt). PRESET-IMPACT: 'Binary Rain' (tools/ruinae_preset_generator.cpp line 7116) and the preset at line 7926 change, and the pulse is quieter than the square (RMS 0.27 at dist 1), so ask the user first. The alternative is to leave the sound and rename the entry.

**Failing test.** TEST_CASE("PhaseDistortionOscillator: Pulse narrows with distortion and has even harmonics", "[PhaseDistortionOscillator][Pulse]") in dsp/tests/unit/processors/phase_distortion_oscillator_test.cpp: f0 = 149 * 44100 / 65536, distortion 1, 65536-point Blackman-Harris FFT; REQUIRE harmonic 2 to be within 3 dB of harmonic 1 (today 160 dB below), and REQUIRE the output of Pulse at distortion 1 to differ from Square at distortion 0.45 / 0.49 by more than 0.1 at some sample (today 0).

**Sources.** J. Kleimola, V. Lazzarini, J. Timoney, V. Valimaki, 'Vector Phaseshaping Synthesis', DAFx-11, 2011, equation (6), section 3 ('When v = 1 ... d controls the duty width of the produced waveform'), Fig. 3, Table 1 row (< 0.5, 1) 'pulse-like'; The same paper, section 3.4 and Fig. 6: the four-segment function with points (0.1, 0.5), (0.5, 0.5), (0.6, 1) is the square-like wave

**Verification.** Round 1, confirmed: computePulsePhase() and computeSquarePhase() (lines 410-450) are the same function with 0.45 in place of 0.49. Recomputed: Pulse(x) minus Square(0.45 x / 0.49) is exactly 0 over a period for x = 0.25, 0.5 and 1; harmonics 1 to 4 at full distortion are 0 / below -240 / -9.7 / below -240 dB, and the two-segment function of the paper gives 0 / 0 / -0.1 / -0.2 dB. The formula for the mean in the suggested fix was checked at dist 0.5. FR-008 of spec 024 asks for both a duty cycle from 50 to 5 % and a function that follows the Square pattern, which exclude each other, so the user decides.

#### RUI-F402 — Formant oscillator: one fixed set of formant levels for all vowels makes I, O and U much brighter than the table it is based on

**Severity:** medium | **Verdict:** CONFIRMED | **Hunter:** followup-4 | **At:** `dsp/include/krate/dsp/processors/formant_oscillator.h:81-87`

**Problem.** The 25 frequencies and 25 bandwidths are exactly the Csound bass table, but the table's level per formant and vowel is replaced by 1, 0.8, 0.5, 0.3, 0.2 (0 / -1.9 / -6.0 / -10.5 / -14.0 dB) for every vowel. The spec chose this on purpose (FR-006), so this is a decision for the user, not a coding error.

**Consequence.** The second formant of I is 28 dB too loud and that of U 18 dB; the third formant of U is 26 dB and that of O 15 dB too loud. I, O and U lose the dark, closed character that separates them from A and E, so the vowels sound more alike and nasal. A is nearly right, E is 10 dB too strong at F2.

**Evidence.** 'kDefaultFormantAmplitudes = { 1.0f, 0.8f, 0.5f, 0.3f, 0.2f }', applied in applyVowelPreset() and interpolateVowels(). Table, dB: A 0/-7/-9/-9/-20, E 0/-12/-9/-12/-18, I 0/-30/-16/-22/-28, O 0/-11/-21/-20/-40, U 0/-20/-32/-28/-36. Measured at 110 Hz, energy above 1.5 kHz relative to the whole, today and with the table's levels: A -8.0 and -8.4 dB, E -2.8 and -6.5, I -2.9 and -15.2, O -8.6 and -19.5, U -8.6 and -29.4. Spectral centroid of U 690 Hz against 341 Hz, of I 1183 Hz against 312 Hz.

**Suggested fix.** Ask the user. If the vowels should follow the table: add 'std::array<float, 5> amplitudes' (linear, 10^(dB/20)) to FormantData5 with the bass rows above, use it in applyVowelPreset(), and interpolate it in dB in interpolateVowels(). Unlike the formant filter (RUI-045), the oscillator makes the whole spectrum itself, so the levels apply as they are, with no 6 dB per octave correction. PRESET-IMPACT: every preset with a Formant oscillator gets darker and 1.5 to 3 dB quieter at 110 Hz; a blend between the two level sets keeps the old sound reachable.

**Failing test.** TEST_CASE("FormantOscillator: U is darker than A", "[FormantOscillator][vowel]") in dsp/tests/unit/processors/formant_oscillator_test.cpp: 110 Hz, 44100 Hz, 65536-point FFT after 20000 samples; REQUIRE the energy share above 1.5 kHz of U to be at least 10 dB below that of A (today 0.6 dB, with the table 21 dB). Only after the user's ruling.

**Sources.** The Canonical Csound Reference Manual, Appendix D, Tables D.6 to D.10 (bass a, e, i, o, u), rows freq, amp (dB) and bw

**Verification.** Round 1, confirmed: Read side by side: the 25 frequencies and bandwidths in formant_oscillator.h:57-77 equal Csound tables D.6 to D.10, and the levels quoted in the evidence are those of the tables, while the code uses one fixed set for all vowels. FR-006 of the oscillator spec chose that set on purpose, so this is a choice for the user, like RUI-045 for the filter.

### Low

#### RUI-036 — Delay type switch waits for the unclamped synced time, up to 36 s, although every delay stops at 5 s

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** changed-effects | **At:** `plugins/ruinae/src/engine/ruinae_effects_chain.h:505-506`

**Problem.** setDelayTime() stores the time as it comes from the tempo sync, without the 5 s limit that every delay type applies, and preWarmTotalSamples() (528-531) uses that stored value as the length of the pre-warm before a type switch. Long note values at slow tempos go far beyond 5 s (2/1 dotted: 6 s at 120 BPM, 12 s at 60, 36 s at 20).

**Consequence.** After choosing another delay type the old one keeps playing for up to 36 s, and the switch looks broken; only 5 s are needed.

**Evidence.** currentDelayTimeMs_ = ms; while the delays are prepared with kMaxDelayMs = 5000.0f (line 92). Probe, Digital -> Tape: done after 5.03 s at 5000 ms, 12.03 s at 12000 ms, 36.03 s at 36000 ms.

**Suggested fix.** ruinae_effects_chain.h, setDelayTime(): currentDelayTimeMs_ = std::min(ms, kMaxDelayMs);

**Failing test.** TEST_CASE("RuinaeEffectsChain_DelayTypeSwitch_BoundedByMaxDelay", "[ruinae-fx][delay]") in plugins/ruinae/tests/unit/ruinae_effects_chain_test.cpp: setDelayTime(36000) before every 64-sample call, switch Digital -> Tape; REQUIRE getActiveDelayType() == Tape within 5.1 s of processed audio.

**Verification.** Round 1, confirmed: setDelayTime stores the raw ms (ruinae_effects_chain.h:505-506), processor_params.cpp:521-524 passes dropdownToDelayMs unclamped (note_value.h noteToDelayMs clamps tempo only), and preWarmTotalSamples (528-531) uses it while the delays are prepared with kMaxDelayMs = 5000 (line 92). It needs a synced note longer than 5 s (for example 2/1D or 4/1 at 120 BPM or slower) and only delays the type switch, up to 36 s.

#### RUI-043 — Peak and shelf gain is applied twice when the SVF Slope is 24 dB

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** lit-filters | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:1846-1848`

**Problem.** With svfSlopeStages_ = 2 the signal runs through two SVF stages that both carry the full svfGainDb_, so Peak, Low Shelf and High Shelf boost or cut by twice the set gain. The editor shows the slope switch only for LP, HP, BP and Notch, so a slope left at 24 dB there stays active and unseen in the shelf and peak views.

**Consequence.** After using 24 dB slope on a low-pass and switching the type to a shelf, Gain +24 dB gives +48 dB and -12 dB gives -24 dB, with no control on screen that explains it.

**Evidence.** Code: `float out = filterSvf_.process(input); if (svfSlopeStages_ >= 2) out = filterSvf2_.process(out);` and setFilterSvfGain: `filterSvf_.setGain(svfGainDb_); filterSvf2_.setGain(svfGainDb_);`. Measured with two SVF stages in series as the voice uses them: HighShelf +24 dB reads +48.0 dB at 16 kHz.

**Suggested fix.** plugins/ruinae/src/engine/ruinae_voice.h: in processFilter run the second stage only for the modes that have a slope (LP, HP, BP, Notch), i.e. skip it for SVF_Peak, SVF_LowShelf and SVF_HighShelf (decide with the user about SVF_Allpass, whose editor view also has no slope switch); or keep both stages and give each half the dB gain.

**Failing test.** TEST_CASE("RuinaeVoice: peak and shelf gain does not depend on the SVF slope", "[ruinae-voice][filter]") in plugins/ruinae/tests/unit/ruinae_voice_test.cpp: types Peak, LowShelf, HighShelf at gain +12 dB, compare the output level in the boosted band for slope 1 and 2, REQUIRE a difference below 0.5 dB (today 12 dB).

**Verification.** Round 1, confirmed: Both stages get svfGainDb_ (ruinae_voice.h:1120-1121) and run in series at slope 2 (ruinae_voice.h:1846-1848), so peak and shelf gain is doubled. The finding's claim that no control shows this is false: the Allpass, Peak, LowShelf and HighShelf templates all contain the FilterSvfSlope menu (plugins/ruinae/resources/editor.uidesc:1195, 1212, 1235, 1258). What remains is a Gain knob whose dB reading is half the applied gain while the visible Slope menu says 24 dB.

#### RUI-051 — The 'Lockhart' wavefolder does not fold: its curve is a one-sided saturator

**Severity:** low (reported as medium) | **Verdict:** PLAUSIBLE | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/primitives/wavefolder.h:276-286`

**Problem.** The function is tanh(W(exp(g x))) minus a constant. exp, the Lambert W and tanh all rise monotonically, so the output never turns back, whatever the drive. It is an asymmetric soft clipper, while a wavefolder, as the manual describes it ('Folds the waveform back on itself when it exceeds a threshold'), is not monotonic.

**Consequence.** Fold Type Lockhart gives no folding harmonics: a sine at drive 1 has only the falling series of a square wave (h3 10.5 dB and h5 16.8 dB below h1), while Triangle and Sine at the same drive move the energy to higher harmonics. Raising Drive makes it clip harder, not fold more. At least 6 presets in the generator select it.

**Evidence.** 'const float expValue = std::exp(scaled); const float w = WavefoldMath::lambertW(expValue); return FastMath::fastTanh(w) - kLockhartDcOffset;'. Output at fold 10 for x = -1, -0.5, -0.25, 0, 0.25, 0.5, 1: -0.514, -0.507, -0.438, -0.001, 0.440, 0.486, 0.486.

**Suggested fix.** Needs a ruling, because it changes presets and the primitive is shared (other plugins offer Lockhart too): either add a Ruinae fold type that implements the published Lockhart model (a linear term minus a Lambert-W term, odd-symmetric; take the equation from the paper below) and keep the present curve for old states, or rename the present type and correct the manual.

**Failing test.** TEST_CASE("Wavefolder: Lockhart folds", "[wavefolder][lockhart]") in dsp/tests/unit/primitives/wavefolder_test.cpp: at fold amount 10 sweep x from 0 to 1 in 1000 steps; REQUIRE that the output decreases over at least one interval by more than 0.1 (today it never decreases). Only after the ruling.

**Sources.** F. Esqueda, H. Pontynen, J. Parker, S. Bilbao, 'Virtual Analog Models of the Lockhart and Serge Wavefolders', Applied Sciences 7(12), 1328, 2017: abstract level only, through search results; the hosts tried were blocked, so the equation must be taken from the paper before a fix

**Verification.** Round 1, plausible: applyLockhart is tanh(W(exp(g*x))) minus a constant (wavefolder.h:276-286), which is monotonic, so it never folds, while MANUAL.md:410 says the wavefolder folds back. However, specs/_archive_/057-wavefolder/spec.md (line 12, FR-018, FR-021) deliberately prescribes this exact formula with soft saturation, so whether it is a defect or only a naming/manual problem needs a ruling. The cited paper was not checked.

#### RUI-071 — Euclidean step writes reach the host without beginEdit / endEdit

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** changed-editor | **At:** `plugins/shared/src/ui/step_pattern_editor.h:281-293`

**Problem.** regenerateEuclidean and applyEuclideanPattern call notifyStepChange without notifyBeginEdit / notifyEndEdit, unlike applyPreset.

**Consequence.** Hosts may not record or undo these step changes; a fix must keep the Regen button writing all steps.

**Evidence.** step_pattern_editor.h:288-289 'stepLevels_[...] = level; notifyStepChange(i, level);'

**Suggested fix.** Wrap each notifyStepChange in notifyBeginEdit(i) / notifyEndEdit(i).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-072 — A new delay type chosen during the 30 ms crossfade ends that crossfade in one sample

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** changed-effects | **At:** `plugins/ruinae/src/engine/ruinae_effects_chain.h:445-448`

**Problem.** setDelayType() calls completeCrossfade() in the middle of a fade, where the modulation and reverb slots reverse or wait.

**Consequence.** Two quick type changes that land inside the fade can click.

**Evidence.** if (crossfading_) { // FR-012: Fast-track current crossfade completeCrossfade(); }

**Suggested fix.** ruinae_effects_chain.h, setDelayType(): reverse the fade when the old type is chosen again, and hold any other type until the fade is done.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-073 — Without a usable output the slicer cuts down to single samples while a controller value is pending

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** changed-process | **At:** `plugins/shared/src/processor/block_slicer.h:361-365`

**Problem.** Ruinae runs the slicer with needsAudioOut false, but the controller clock is the engine's and stands still when renderEngineRange renders nothing, so a tick in mid-cell never arrives.

**Consequence.** A pending cutoff, pitch bend or mod wheel point cuts every call without an output bus into slices of 64 minus phase samples (1 at worst) and is not applied until audio runs again.

**Evidence.** block_slicer.h:364: end = std::min(end, p + detail::samplesToTickAfter(*controller)); processor.cpp setupProcessing: .controller = {.clock = &engine_.modCellClock(), .slicerAdvances = false}; processor_midi.cpp renderEngineRange: if (!callRenders_ || length == 0) return.

**Suggested fix.** In Processor::renderEngineRange advance engine_.modCellClock() by length when callTotal_ > 0 and callRenders_ is false.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-074 — Hysteresis model has no AC bias, so quiet signals lose about 10 dB against loud ones

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/processors/tape_saturator.h:535-546`

**Problem.** The model follows Chowdhury's equations but leaves out the high-frequency bias signal that linearises the dead zone, and the file header does not say so.

**Consequence.** Soft notes and decay tails fade faster than they should on real tape.

**Evidence.** Gain at 200 Hz, Saturation 1, drive 0 dB: -11.8 dB at input 0.001, -8.5 at 0.1, -2.1 at 1.0; third harmonic -20 dB at input 0.3.

**Suggested fix.** Document it as a simplification, or raise the reversible part (ja_c_) for a more linear low-level response.

**Sources.** Jatin Chowdhury, Real-Time Physical Modelling for Analog Tape Machines, DAFx-19, 2019, section 3.3 Tape Bias, eq. (28), and section 4.2, the remark on the deadzone when the bias gain is lowered (https://ccrma.stanford.edu/~jatin/420/tape/TapeModel_DAFx.pdf).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-075 — SVF Peak: boost and cut are not mirror images

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-filters | **At:** `dsp/include/krate/dsp/primitives/svf.h:611`

**Problem.** The bell keeps k = 1/Q, while the published form uses k = 1/(Q A).

**Consequence.** A +24 dB boost is far wider than a -24 dB cut at the same Resonance.

**Evidence.** Q 0.707, fc 1000: +24 dB reads +20.7 dB at 2 kHz, -24 dB reads -2.7 dB there.

**Suggested fix.** Use k = 1/(q_ * A_) for Peak wherever k is set, including setGain and setMode; the mix k*A*A stays. Do it with the shelf fix.

**Sources.** Julius O. Smith III, Digital State-Variable Filters, CCRMA Stanford, 2026, Table 1, row Bell: k = 1/(QA), mix (1, k(A^2 - 1), 0).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-076 — Self-Oscillating filter does not ring between Q 10 and about Q 16, where the remap says it does

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-filters | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:2097-2107`

**Problem.** The comment says Q >= 10 rings, but the internal feedback only passes the threshold k = 4 at normalized 0.929, which is Q 15.7.

**Consequence.** A stretch of about a fifth of the Resonance knob that should oscillate only decays.

**Evidence.** SelfOscillatingFilter with no input, 440 Hz: resonance 0.91 leaves 3e-8 RMS after 2 s, 0.93 leaves 0.046, 1.0 leaves 0.61.

**Suggested fix.** Map Q 10 to normalized 0.93 and Q 30 to 1.0 in remapResonanceForSelfOsc, or correct the comment.

**Sources.** Tim Stilson and Julius O. Smith, Analyzing the Moog VCF with Considerations for Digital Implementation, ICMC 1996, eq. (1) and the text after it: oscillation starts at k = 4.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-077 — PolyBLEP triangle is a row of exponential arcs, 1.4 dB low, and its level moves with pitch

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/primitives/polyblep_oscillator.h:277-284`

**Problem.** The integrator leak is 4 f0 / fs, a pole at 0.64 f0, where the literature uses a leak far below the audio band.

**Consequence.** The fundamental is 1.4 dB low at C4 and 0.6 dB low at C8, and the third harmonic is 1.3 dB too strong relative to it.

**Evidence.** 'float leak = 1.0f - (4.0f * effectiveFreq / sampleRate_);' measured h1 -3.2 dB at 262 Hz and -2.4 dB at 4186 Hz, ideal 8/pi^2 = -1.8 dB.

**Suggested fix.** Generate the naive triangle and add 4-point polyBlamp4 corners instead of integrating, or accept it, because it changes presets.

**Sources.** J. Nam, V. Valimaki, J. S. Abel, J. O. Smith, 'Alias-Free Virtual Analog Oscillators Using a Feedback Delay Loop', DAFx-09, 2009, section on square and triangular waveforms (read): integrate the square and scale by 4 f0 / fs; J. Pekonen and others, DAFx-10, 2010, equation 9 (read): leak c = 0.9992, 0.5 dB attenuation at 20 Hz; T. Stilson, J. Smith, ICMC 1996, 'Leaky Integrators' (read): the leak attenuates the lowest harmonics

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-078 — PolyBLEP saw and square lose 3 dB at 10 kHz and 7 dB at 15 kHz with no compensation

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/core/polyblep.h:80-150`

**Problem.** The 4-point polynomial BLEP has a falling passband, and no equaliser follows it.

**Consequence.** The classic waveforms sound slightly duller than the wavetable and sync saws.

**Evidence.** Saw at 441 Hz against the ideal 2/(pi k): -0.7 dB at 4.8 kHz, -3.1 dB at 10.1 kHz, -6.9 dB at 15 kHz, -12.4 dB at 19.8 kHz.

**Suggested fix.** An optional first-order high shelf after the oscillator; it changes presets, so ask first.

**Sources.** J. Pekonen and others, DAFx-10, 2010, section 4.1 (read): the amplitude drop of the higher components can be corrected with a post-processing equalising filter, which is not necessary for small drops

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-079 — Wavetable saw drops harmonics above about 8 to 11 kHz and its level rises with pitch

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-oscillators | **At:** `dsp/include/krate/dsp/primitives/wavetable_oscillator.h:148-176`

**Problem.** The mipmap pick adds one whole level, so up to an octave below Nyquist is missing, and generateLevels() normalises every level to the same peak.

**Consequence.** At 2093 Hz the fifth harmonic is 7 dB low and everything above it is gone; the fundamental rises from -5.7 dB at 65 Hz to -3.2 dB at 4186 Hz and -1.3 dB at 8 kHz.

**Evidence.** 'fracLevel += 1.0f;' and 'normalizeToPeak(buffer.data(), kDefaultTableSize);' (wavetable_generator.h); harmonics measured at 2093 Hz: -4.3, -10.4, -13.9, -16.4, -26.8 dB.

**Suggested fix.** Scale every level by the level-0 factor, and store more levels per octave if the top octave matters.

**Sources.** This audit's own measurement against the harmonic series 1/k of an ideal band-limited saw (T. Stilson, J. Smith, ICMC 1996, read)

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-080 — The Chorus wet signal gets up to 6 dB quieter as Voices goes up

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/processors/chorus.h:262`

**Problem.** The taps are averaged with 1 / voices, but taps at different delays add in power, so the sum needs 1 / sqrt(voices) to keep its level.

**Consequence.** More voices make the chorus weaker at the same Mix setting instead of thicker.

**Evidence.** voiceScale = 1.0f / voices_; measured wet level with white noise: -0.9, -3.9, -5.6 and -6.9 dB for 1, 2, 3 and 4 voices.

**Suggested fix.** chorus.h processStereo(): scale the output by 1 / sqrt(voices) but keep 1 / voices in the feedback path for stability; this changes presets, so ask first.

**Sources.** Own measurement; for taps on one delay line as independent voices: Julius O. Smith III, 'Physical Audio Signal Processing', 2010, section 'Chorus Effect'

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-081 — The Flanger's linear interpolation dulls its resonance in the treble

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/processors/flanger.h:335`

**Problem.** The modulated tap is read with linear interpolation, also inside the feedback loop, while the Chorus reads the same kind of line with the cubic read.

**Consequence.** At 44.1 kHz the comb crests at 10 kHz are 1.8 dB too low at feedback 0.7 and 2.9 dB too low at 0.9.

**Evidence.** delayL_.readLinear(delaySamplesL); crest at 10 kHz, mix 0.5, feedback 0.9: 8.3 dB at 44.1 kHz against 11.2 dB at 176.4 kHz; 10.5 dB with readCubic at 44.1 kHz.

**Suggested fix.** flanger.h processStereo(): use readCubic for both taps (lines 335 and 362), as chorus.h does.

**Sources.** Jon Dattorro, 'Effect Design, Part 2: Delay-Line Modulation and Chorus', J. Audio Eng. Soc. 45(10), 1997, section 6.1 (the low-pass effect of linear interpolation is undesirable for a good flanger)

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-082 — The Plate's last output tap has the wrong sign in both channels

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-reverb-modfx | **At:** `dsp/include/krate/dsp/effects/reverb.h:88-94`

**Problem.** Dattorro's Table 2 subtracts the seventh tap (node33_39[1066] left, node59_63[121] right); the code adds it, and it also gives the input diffusers and decay diffusion 2 the same coefficient sign as decay diffusion 1, where Fig. 1 uses opposite signs.

**Consequence.** The response differs from the published plate by at most 0.6 dB per octave band and 0.1 in left / right correlation (sign only), so the character stays the same.

**Evidence.** kLeftTapSigns[7] and kRightTapSigns[7] end in +1.0f; the paper has YL = accumulator - 0.6 x node33_39[1066] and YR = accumulator - 0.6 x node59_63[121].

**Suggested fix.** Correct the comment ('Table 2') or set the seventh sign to -1.0f at the next change that alters the Plate's sound anyway.

**Sources.** Jon Dattorro, 'Effect Design, Part 1: Reverberator and Other Filters', J. Audio Eng. Soc. 45(9), 1997, Table 2, Fig. 1 and section 1.3.3

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-083 — Pitch Sync splices at whole-sample offsets, so shifted notes are up to 3 to 4 cents off

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** lit-spectral | **At:** `dsp/include/krate/dsp/processors/pitch_shift_processor.cpp:324-325`

**Problem.** beginSplice uses the integer offset of the best match, up to half a sample from the true period multiple, at every splice.

**Consequence.** A harmony voice at +12 is 0 to 3 cents off depending on the note, and high notes at +24 get weak sidebands.

**Evidence.** `const float offset = static_cast<float>(match.offset);`; measured +12: MIDI 52 -3 cents, 57 +3 cents.

**Suggested fix.** Refine the offset with a parabola through the correlation at offset - 1, offset and offset + 1; the taps already read with interpolation.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-084 — Four factory presets carry a ring modulator or an LFO that is set up but never heard

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** measured | **At:** `tools/ruinae_preset_generator.cpp:7125-7129`

**Problem.** Binary Rain and Wobble choose the Ring Modulator and a mix of 0.35 / 0.3 but leave Drive at 0, which is neutral; Lorenz Choir (LFO 2) and Glossolalia (LFO 1) set an LFO that no route uses.

**Consequence.** The authored ring-mod colour and LFO movement are missing.

**Evidence.** Setting the section to default leaves the render bit-identical for both distortion cases; `s.distortion.type = 6; ... s.distortion.mix = 0.35f;` has no drive line.

**Suggested fix.** Set a Drive above 0 in the two ring-mod presets and route or remove the two LFOs, by ear with the user.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-085 — Rungler in Loop Mode can go dead when Bits is lowered

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/rungler.h:216-222`

**Problem.** setRunglerBits cuts the register without checking for all zeros, and Loop Mode then recycles the zeros for ever.

**Consequence.** The Rungler output is constant until Loop Mode is switched off.

**Evidence.** `registerState_ &= registerMask_;` has no zero check, unlike prepare() and reset(); going from 8 to 4 bits in Loop Mode gave a constant output in 22 of 200 runs.

**Suggested fix.** rungler.h setRunglerBits: after the mask, `if (registerState_ == 0) registerState_ = 1;` only when the bit count changed.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-086 — Random and Sample & Hold output 0 for their whole first period

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** mod-sources | **At:** `dsp/include/krate/dsp/processors/random_source.h:57-62`

**Problem.** reset() sets the held value to 0 and the first value is drawn only when the phase first wraps.

**Consequence.** After activation a slow setting does nothing at first: 10 s at 0.1 Hz, one bar at 1/1.

**Evidence.** RandomSource::prepare draws `currentTarget_ = rng_.nextFloat();` but ModulationEngine::prepare then calls resetSources(), whose random_.reset() sets `currentTarget_ = 0.0f;`.

**Suggested fix.** random_source.h and sample_hold_source.h reset(): draw the first value from the restarted generator and snap the smoother to it.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F105 — After a Poly slide the allocator keeps the old note's age and velocity, so Oldest and Lowest Velocity steal the newest note

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/voice_allocator.h:415-419`

**Problem.** setVoiceNote changes only the slot's note. dispatchPolyLegatoNoteOn updates the engine's own noteOnTimestamps_, but the allocator's timestamp and velocity, which findVictimOldest and findVictimLowestVelocity compare, stay those of the note the voice first started with.

**Consequence.** With arp Slide steps and a full pool (long releases, low polyphony), the voice that has just slid counts as the oldest or the softest one: its note or tail is cut although older or softer voices are there.

**Evidence.** Code: setVoiceNote only does `voices_[voiceIndex].note.store(static_cast<int8_t>(note), ...)`. Harness, polyphony 3, Oldest, release 2 s: 60 held, 40 and 43 played and released, then 60 slides to 72 and 72 is released last. The next note takes the slot of 72 (slots 72 40 43 become 50 40 43) instead of 40, the oldest. Slid with velocity 127 from a note of velocity 10, the allocator slot still holds velocity 10.

**Suggested fix.** dsp/include/krate/dsp/systems/voice_allocator.h: add a method that retargets an active slot (note, velocity, timestamp = ++timestamp_, frequency) and call it from dispatchPolyLegatoNoteOn in plugins/ruinae/src/engine/ruinae_engine.h instead of setVoiceNote. Should the slid voice keep its first velocity in the sound, pass the sounding velocity instead of the new one. Leave setVoiceNote unchanged for other callers.

**Failing test.** TEST_CASE("RuinaeEngine: a slid voice counts as the newest for Oldest stealing", "[ruinae-engine][legato][steal]") in plugins/ruinae/tests/unit/ruinae_engine_test.cpp: the sequence above with polyphony 3; REQUIRE after noteOn(50) that voice 0 is still in its release and voice 1 was taken.

**Verification.** Round 1, confirmed: setVoiceNote (voice_allocator.h:415-419) stores only the note, so after dispatchPolyLegatoNoteOn the allocator's age is still that of the first note-on, unlike the engine's noteOnTimestamps_. The velocity half is not a defect, since the glided voice keeps sounding with its first velocity; the age half is a debatable definition of Oldest that only matters with a full pool after arp slides.

#### RUI-F106 — An allocator slot stays Releasing when its voice ends outside the normal render path

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `plugins/ruinae/src/engine/ruinae_engine.h:2435-2439`

**Problem.** voiceFinished is sent only if the voice needed rendering at the start of the piece, so it is missed when setMixMode clears a draining voice's pending gain between pieces, or when a queued note starts and ends in the piece that finishes a Hard-steal fade whose victim had already ended.

**Consequence.** The slot counts as sounding until it is used again, so getActiveVoiceCount never reaches 0 and the output silence flags are never set.

**Evidence.** Harness: switching Spectral Morph to Crossfade 1300 to 2400 samples after a note-off leaks the slot in 23 of 23 trials; a 1 ms note over a tail that ends inside the fade leaks it in 1 of 163 timings. Random note runs (144 runs, polyphony 1, 2, 4, 16) leaked none and left no hanging voice.

**Suggested fix.** ruinae_engine.h, processBlockPoly: drop the wasActive condition and call voiceFinished for every slot whose voice does not need rendering and has no fade; the allocator already ignores slots that are not Releasing.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F107 — A slide to a note whose old tail still sounds leaves two slots with that note, and the next note-on retriggers the tail

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-1 | **At:** `dsp/include/krate/dsp/systems/voice_allocator.h:238-243`

**Problem.** findVoicePlayingNote returns the first slot with the note, Releasing or Active, so the released tail is gated again beside the held voice.

**Consequence.** If the same note comes again before the slid one is released, it sounds on two voices at once; one note-off ends both, so nothing hangs.

**Evidence.** Harness: 64 released with a 3 s release, 60 slides to 64, then noteOn(64): 2 gated voices on 64 instead of 1.

**Suggested fix.** voice_allocator.h, findVoicePlayingNote: prefer an Active slot with the note over a Releasing one.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F204 — Granular delay echoes are off the set or synced time for pitched and reversed grains, by up to the grain size and more

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/processors/grain_processor.h:93-105`

**Problem.** The set delay is used as the read position at the start of the grain, and nothing accounts for how far the read point moves while the grain plays. The loudest part of the grain, its centre, is therefore late by half the grain size times (1 + rate) for a reverse grain and early by half the grain size times (rate - 1) for a pitched-up one. The floor for pitched-up forward grains then overrides the Delay Time completely.

**Consequence.** Synced echoes land off the beat: at 1/8 and 120 BPM with 100 ms grains, 100 % Reverse is a further 100 ms late and Pitch +12 is 50 ms early. At Pitch +24 with 500 ms grains the echo sits at 750 ms for any Delay Time below 1.5 s, so the Delay Time knob does nothing.

**Evidence.** Code: 'grain.readPosition = params.positionSamples;' and 'std::max<double>(grain.readPosition, grainSizeSamples * (grain.playbackRate - writeAdvance))'. Measured energy centroid of a 5 ms noise burst, mean of 24 burst phases, set delay 250 ms, density 20. Size 100: pitch 0 252 ms, pitch +12 202, pitch +24 152, pitch 0 reverse 352, pitch +12 reverse 403. Size 500: pitch -12 377, pitch 0 reverse 752, pitch +12 reverse 1002, pitch +24 753. Set 500 ms, size 500: pitch 0 502, pitch +12 252, pitch +24 753.

**Suggested fix.** grain_processor.h, initializeGrain: centre the grain on the set delay. Start at positionSamples + 0.5 * grainSizeSamples * (signedRate - writeAdvance), where signedRate is negative for reverse; then apply the existing floor for forward grains (start >= grainSizeSamples * (rate - writeAdvance)) and a floor of 0 for reverse grains. Forward pitch 0 is unchanged. This moves the echoes of the presets with pitched or reversed grains, so it needs the user's ruling and a listening check; Iterum uses the same class.

**Failing test.** TEST_CASE("GranularDelay: pitched and reversed echoes are centred on the set delay", "[effects][granular-delay][timing]") in dsp/tests/unit/effects/granular_delay_test.cpp: 5 ms noise burst, 24 burst phases, size 100 ms, density 20, set delay 500 ms, pitch -12 / 0 / +12 with reverse 0 and 1. REQUIRE the energy centroid within 10 ms of 502 ms (today 452 for +12 and 602 for reverse at pitch 0).

**Verification.** Round 1, confirmed: grain_processor.h:93-105 uses the set delay as the grain start position, and my centroid probe reproduces the offsets at set 250 ms, size 100: pitch +12 199 ms, reverse 344 ms, pitch +24 150 ms. Start-of-grain position is a conventional granular design and the floor for pitched-up grains is a causality limit (commented in the code), so the large +24 / 500 ms case cannot be removed by centring. What remains is an offset of about half a grain on synced echoes with pitched or reversed grains.

#### RUI-F206 — Changing the granular Envelope clicks: the shared table is rewritten under the grains that are playing

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/processors/grain_processor.h:65-69`

**Problem.** setEnvelopeType regenerates the one envelope table that all sounding grains read, so every active grain jumps to the new curve's value at its current phase within one sample. The engine's comment says 'Set envelope type for new grains', and GrainParams::envelopeType is never read.

**Consequence.** Each change of the Envelope menu, by hand or by automation, makes a loud click in the delay, which the feedback then repeats.

**Evidence.** Code: 'if (type != currentEnvelopeType_) { regenerateEnvelope(type); }'. Measured, 110 Hz sine at 0.5, size 200, density 10, worst of 40 switch moments: one-sample step 0.413 for Hann to Trapezoid, Linear or Exponential, 0.176 to Sine, 0.146 to Blackman, 0.227 back to Hann. The largest second difference is 0.433 against 0.0001 in the steady signal.

**Suggested fix.** grain_processor.h: generate the six tables once in prepare() and keep them; add a uint8_t envelopeType to Grain (grain_pool.h), set it in initializeGrain from params.envelopeType, and have processGrain and envelopeValue look up the table of the grain's own type. setEnvelopeType then only stores the type for new grains. Check that granular_filter.h, which has its own table, still builds.

**Failing test.** TEST_CASE("GranularDelay: changing the envelope does not click", "[effects][granular-delay][click]") in dsp/tests/unit/effects/granular_delay_test.cpp: 110 Hz sine at 0.5, size 200, density 10, switch Hann to each other type and back at 40 moments 223 samples apart. REQUIRE the largest sample-to-sample step in the 5 ms after the switch < 0.02 (today up to 0.413).

**Verification.** Round 1, confirmed: grain_processor.h:65-69 regenerates the single envelope table that processGrain and envelopeValue read for every active grain, and GrainParams::envelopeType is never used by initializeGrain. My probe measured one-sample steps of 0.15 to 0.43 on a switch from Hann against 0.008 in the steady signal. It only happens when the Envelope menu is changed while the granular delay is sounding.

#### RUI-F209 — Granular Width jumps without smoothing

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/effects/granular_delay.h:272-277`

**Problem.** stereoWidth_ is applied as set, with no smoother, unlike feedback and mix.

**Consequence.** Moving or automating Gr Width clicks on wide material.

**Evidence.** Left-only 110 Hz sine at 0.5, width 1 to 0: one-sample step 0.245, against 0.0078 in the steady signal.

**Suggested fix.** granular_delay.h: run the width through a OnePoleSmoother like dryWetSmoother_.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F210 — Granular Freeze shifts every sounding grain by one sample when recording stops and starts

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/systems/granular_engine.h:213-239`

**Problem.** The read position is advanced with the write flag of the current sample, but the write it has to follow happens in the next one, so the grains repeat or skip one sample at each change.

**Consequence.** A small tick 50 ms after Freeze is pressed, strongest on high partials.

**Evidence.** 1 kHz sine at 0.5: largest second difference 0.0694 exactly 50.00 ms after Freeze, 0.0095 in the steady signal.

**Suggested fix.** granular_engine.h: add this sample's write advance to the grains' read positions before they read, instead of after.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F211 — The Exponential grain envelope does not end at zero

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/core/grain_envelope.h:144-150`

**Problem.** The release is exp(-4t) without the normalisation that the attack has, so it ends at 0.0187; the other five types start and end at zero.

**Consequence.** Every Exponential grain ends with a step of -35 dB, audible as ticking on sparse, pure sounds.

**Evidence.** Last table value 0.01868. A constant input of 0.5 ends each grain with a step of 0.00935, against 0.0002 for Linear.

**Suggested fix.** grain_envelope.h, generate(): release = (exp(-4t) - exp(-4)) / (1 - exp(-4)), with t running to exactly 1 at the last entry; it is shared with the particle oscillator and Iterum.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F212 — The granular wet path saturates at normal level even with Feedback at 0

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/effects/granular_delay.h:255-267`

**Problem.** 2 * tanh(x / 2) is applied to the output and not only to the feedback, and no control turns it off.

**Consequence.** Loud chords come back slightly compressed and distorted.

**Evidence.** 1 kHz sine, feedback 0: third harmonic -45.8 dB at amplitude 0.5, -34.1 dB at 1.0 (level -0.52 dB), -23.5 dB at 2.0.

**Suggested fix.** granular_delay.h, processCore: mix the unlimited wetL / wetR to the output and keep the tanh in the feedback path only, if the later limiter is enough.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F213 — Raising granular Density from a low value takes up to one second to act

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-2 | **At:** `dsp/include/krate/dsp/processors/grain_scheduler.h:48-51`

**Problem.** setDensity changes only the next interval; the wait that is already running keeps its old length.

**Consequence.** After a jump from 1 to 100 g/s the delay stays silent for the rest of the old interval.

**Evidence.** Density set to 100 at 2 ms: the next grains came at 1000.0, 1010.0 and 1020.0 ms.

**Suggested fix.** grain_scheduler.h, setDensity: scale samplesUntilNextGrain_ by the ratio of the new to the old interval.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F304 — Additive oscillator Tilt shows up to +24 dB/oct but the DSP stops at +12: the top quarter of the knob is dead

**Severity:** low (reported as medium) | **Verdict:** CONFIRMED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/osc_params.h:315-319`

**Problem.** Handler, formatter and load clamp use -24..+24 dB/oct, but AdditiveOscillator::setSpectralTilt clamps to kMaxSpectralTilt = +12.

**Consequence.** From knob position 0.75 up, the display counts from +12.0 to +24.0 dB/oct while the sound stays at +12. Automation there does nothing.

**Evidence.** osc_params.h:317 'static_cast<float>(value * 48.0 - 24.0)' and :628 '"%+.1f dB/oct", value * 48.0 - 24.0'; additive_oscillator.h:88 kMaxSpectralTilt = 12, :323 'std::clamp(tiltDb, kMinSpectralTilt, kMaxSpectralTilt)'. Measured in audit2_audibility-params.csv, id 122: 0.75 and 1.00 both read -7.4 dB / 3067 Hz; id 222 is the same.

**Suggested fix.** osc_params.h: map the parameter to -24..+12 dB/oct in handleOscParamChange, formatOscParam, the registration default, the applyToController conversion and OscLoad::kAdditiveTilt.hi. State stores dB/oct, so saved sounds stay the same; recorded host automation is normalized and will shift.

**Failing test.** TEST_CASE("Additive Tilt display equals the tilt the DSP uses", "[ruinae-voice][osc-params]") in plugins/ruinae/tests/unit/vst/voice_osc_param_test.cpp: the spectral centroid at 1.0 is higher than at 0.75.

**Verification.** Round 1, confirmed: osc_params.h:315-319 and 752 map -24..+24 dB/oct, but additive_oscillator.h:88 and 323 clamp at +12 (oscillator_adapters.h:579 agrees). The top quarter of the knob is therefore dead while the display counts to +24; probe rows 122 and 222 read the same at 0.75 and 1.0. It only affects the extreme bright end of one oscillator type, and no factory preset found in the grep uses more than +12.

#### RUI-F306 — Filter Resonance does nothing for the Formant filter type while its knob still shows a Q value

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/engine/ruinae_voice.h:1807-1809`

**Problem.** The Formant case of the resonance setter is an empty break.

**Consequence.** The Resonance knob and modulation routes to it have no effect with the Formant filter.

**Evidence.** ruinae_voice.h:1807-1809 'case RuinaeFilterType::Formant: // FormantFilter doesn't have a direct resonance parameter break;'

**Suggested fix.** Map Q to FormantFilter::setBandwidthScale with the default Q giving scale 1.0 (this changes presets with another Q), or grey the knob out for this type.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F307 — Distortion Character (id 502) is offered to hosts for automation but nothing reads it

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/distortion_params.h:169`

**Problem.** The parameter is registered kCanAutomate and formatted in percent, but the voice only stores it.

**Consequence.** Hosts list a distortion control that never changes the sound.

**Evidence.** plugin_ids.h:272 'kDistortionCharacterId = 502, // 0-1 (DEAD CODE - reserved for backward compat)'; audit2_audibility-params.csv id 502 reads -23.5 dB / 861 Hz at all five values.

**Suggested fix.** distortion_params.h:169: register it with kIsHidden and without kCanAutomate; keep the id and the state field.

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F308 — Tape delay plays 20 ms for every Delay Time shown from 1 to 20 ms

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-3 | **At:** `dsp/include/krate/dsp/effects/tape_delay.h:340`

**Problem.** TapeDelay clamps the time to kMinDelayMs = 20 while the shared Delay Time parameter starts at 1 ms.

**Consequence.** With the Tape type the bottom of the Time knob is dead and the display is wrong there.

**Evidence.** tape_delay.h:340 'ms = std::clamp(ms, kMinDelayMs, maxDelayMs_);' with kMinDelayMs 20 at line 179.

**Suggested fix.** Show the clamped time for the Tape type, or lower kMinDelayMs if the heads allow it (check Iterum's Tape mode first).

**Verification.** None: nobody checked this finding. Write its failing test first.

#### RUI-F309 — List parameters automated between two entries can show one entry and play the next

**Severity:** low | **Verdict:** UNVERIFIED | **Hunter:** followup-3 | **At:** `plugins/ruinae/src/parameters/osc_params.h:220-224`

**Problem.** The handlers round value * steps, but StringListParameter displays min(steps, int(value * (steps + 1))), so the two differ for values that are not exactly on a step.

**Consequence.** A ramped automation lane or an unquantized controller can show PolyBLEP while Wavetable plays (OSC Type at 0.06).

**Evidence.** osc_params.h:222 'static_cast<int>(value * (kOscTypeCount - 1) + 0.5)'; futils.h:96 'Min<int32> (numSteps, int32 (norm * (numSteps + 1)))'.

**Suggested fix.** Use the SDK's FromNormalized mapping in the list handlers; on-step values are unchanged.

**Verification.** None: nobody checked this finding. Write its failing test first.

## Appendix A — Refuted findings

| ID | Title | File | Why |
|---|---|---|---|
| RUI-026 | R-028 incomplete: a strummed chord Slide step collapses to one note when its notes fall in different slices | plugins/ruinae/src/processor/processor.cpp:250-300 | Round 2, refuted: The batching in plugins/ruinae/src/processor/processor.cpp:250-300 does infer a Slide step from adjacent legato NoteOns in one arpEvents_ span, but Ruinae has no Strum control, so the trigger cannot occur. The only non-test callers of setStrumTime / setStrumDirection are in plugins/gradus/src/processor/processor.cpp:1117-1118; the Ruinae source never calls them, and plugins/ruinae/src/plugin_ids.h:1223-1230 and parameters/arpeggiator_params.h:180-183 state that the strum IDs 3388-3390 are not declared, registered, processed, saved or loaded. The core's strumTimeMs_ therefore stays at its 0.0f default (dsp/include/krate/dsp/processors/arpeggiator_core.h:2020) and prepareStrumOffsets returns with every offset 0 (line 1598). All notes of a chord Slide then carry the same humanizedSampleOffset (arpeggiator_core.cpp:1231-1242): they are written at once or deferred with equal samplesRemaining and emitted together in insertion order by emitDueDeferredEvents, so Humanize does not split them either. The proposed failing test sets a Strum Time that Ruinae does not have; at most this is a latent trap if strum is ever added to Ruinae. |

## Appendix B — Gaps the critic named

- **Poly voice allocation, stealing and the per-voice mod router** (dsp/include/krate/dsp/systems/voice_allocator.h, dsp/include/krate/dsp/systems/voice_mod_router.h, dsp/include/krate/dsp/processors/note_processor.h, plugins/ruinae/src/engine/ruinae_engine.h (lines 150-375, 1745-2110, 2340-2445)): No hunter read voice_allocator.h, voice_mod_router.h or note_processor.h. Both changed-voice and changed-arp list allocator behaviour with a full pool as not checked. A slot that never returns to Idle, a wrong steal victim or a note-off that reaches the wrong voice means a hanging note, lost polyphony or a cut note in every patch with chords, long releases or a dense arp.
- **Granular delay, the one delay type nobody read** (dsp/include/krate/dsp/effects/granular_delay.h, dsp/include/krate/dsp/systems/granular_engine.h, dsp/include/krate/dsp/processors/grain_processor.h, dsp/include/krate/dsp/processors/grain_scheduler.h, dsp/include/krate/dsp/primitives/grain_pool.h, plugins/ruinae/src/engine/ruinae_effects_chain.h (lines 500-540, 625-670, 1330-1340)): changed-effects skipped granular_delay.h because it has no changes, and no hunter lists granular_engine.h, grain_processor.h, grain_scheduler.h or grain_pool.h, although three of them did change since 536d8af3. It is one of five delay types with twelve parameters of its own; defects are clicks, echoes at the wrong time or pitch, and controls that do nothing.
- **Displayed and typed parameter values against what the DSP uses** (plugins/ruinae/src/controller/controller_param_display.cpp, the format* and handle*ParamChange functions in plugins/ruinae/src/parameters/*.h, plugins/ruinae/src/parameters/dropdown_mappings.h, plugins/ruinae/src/processor/processor_params.cpp, plugins/ruinae/resources/editor.uidesc (control-tags, menus and segments)): changed-parameters and changed-editor both state that they did not check display text against DSP units or the unchanged menus and control-tags. Controller::getParamValueByString only calls the SDK default, while the display shows Hz, ms and dB, so a value typed in a host's parameter field looks likely to be read as a normalized number and jump to the maximum. A display or menu that names another value than the one heard misleads every user of that control.
